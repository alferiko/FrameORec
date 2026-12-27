"""Assemble signed, offline-capable releases from CMake install trees."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import subprocess as sp
import tempfile
import zipfile

from launcher import FILES, NAMES, require, source, version

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent
ELF = {"arm64": (2, 183), "x64": (2, 62), "i686": (1, 3)}
WINDOWS = "FrameORec-Install-from-Windows.zip"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def encode(info):
    return (json.dumps(info, indent=2, sort_keys=True) + "\n").encode()


def zip_data(files, executable=False):
    data = io.BytesIO()
    if executable:
        data.write(b"#!/usr/bin/python3 -I\n")
    with zipfile.ZipFile(data, "w") as archive:
        for name, content in sorted(files.items()):
            item = zipfile.ZipInfo(name)
            item.create_system = 3
            item.external_attr = 0o100644 << 16
            archive.writestr(item, content, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    return data.getvalue()


def package(stage, arch, ver, channel, key):
    files = {"__main__.py": (HERE / "launcher.py").read_bytes(),
             "release.pub": key,
             "package.json": encode({"schema": 1, "app": "FrameORec", "version": ver,
                                     "arch": arch, "source": channel})}
    for name in FILES:
        path = stage / name
        require(path.is_file() and not path.is_symlink() and stage.resolve() in path.resolve().parents,
                f"Missing or unsafe file: {path}")
        content = path.read_bytes()
        if name in ("frameorec", "libopenvr_api.so"):
            require(content.startswith(b"\x7fELF") and content[5] == 1 and
                    (content[4], int.from_bytes(content[18:20], "little")) == ELF[arch],
                    f"Wrong architecture in {path}")
        files["payload/" + name] = content
    return zip_data(files, executable=True)


def windows_cmd(blob, relative=""):
    cmd = (HERE / "Install.cmd").read_text().replace("@SHA256@", sha(blob))
    cmd = cmd.replace(NAMES["arm64"], relative + NAMES["arm64"])
    return cmd.replace("\n", "\r\n").encode("ascii")


def windows_bundle(blob):
    return zip_data({"Install.cmd": windows_cmd(blob),
                     NAMES["arm64"]: blob,
                     "README.txt": (HERE / "install.txt").read_bytes()})


def sign(directory, key, public):
    sp.run(["openssl", "pkeyutl", "-sign", "-rawin", "-inkey", key,
            "-in", directory / "latest.json", "-out", directory / "latest.sig"], check=True)
    sp.run(["openssl", "pkeyutl", "-verify", "-rawin", "-pubin", "-inkey", public,
            "-in", directory / "latest.json", "-sigfile", directory / "latest.sig"], check=True)


def publish(stage, output, ver, arches, channel, key, public):
    # Local only. The index is replaced last, and an existing release is immutable.
    version(ver)
    source(channel)
    output.mkdir(parents=True, exist_ok=True)
    target = output / ("v" + ver)
    require(not target.exists(), f"{target} already exists. Bump VERSION or use a clean output directory.")
    index = output / "latest.json"
    if index.exists():
        previous = json.loads(index.read_bytes())
        require(set(previous["packages"]).issubset(arches), "The channel must keep previously shipped platforms")
        require(version(ver) > version(previous["version"]),
                "Refusing to rewind the release channel")
    info = {"schema": 1, "app": "FrameORec", "version": ver, "packages": {}}
    with tempfile.TemporaryDirectory(dir=output) as temp:
        folder = Path(temp) / "assets"
        folder.mkdir()
        for arch in arches:
            blob = package(stage / arch, arch, ver, channel, public.read_bytes().replace(b"\r\n", b"\n"))
            name = NAMES[arch]
            (folder / name).write_bytes(blob)
            info["packages"][arch] = {"name": name, "size": len(blob), "sha256": sha(blob)}
            if arch == "arm64":
                (folder / WINDOWS).write_bytes(windows_bundle(blob))
                (Path(temp) / "Install.cmd").write_bytes(windows_cmd(blob, "v" + ver + "\\"))
        (folder / "latest.json").write_bytes(encode(info))
        sign(folder, key, public)
        sums = "".join(f"{sha(item.read_bytes())}  {item.name}\n" for item in sorted(folder.iterdir()))
        (folder / "SHA256SUMS").write_bytes(sums.encode())
        folder.rename(target)
        if "arm64" in arches:
            (Path(temp) / "Install.cmd").replace(output / "Install.cmd")
        for name in ("latest.sig", "latest.json"):
            file = Path(temp) / name
            file.write_bytes((target / name).read_bytes())
            file.replace(output / name)
    print(target)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--key", type=Path, required=True, help="Local Ed25519 PEM key, outside this checkout")
    ap.add_argument("--stage", type=Path, default=PROJECT / "build/stage")
    ap.add_argument("--output", type=Path, default=PROJECT / "releases")
    ap.add_argument("--arch", nargs="+", choices=list(NAMES), default=list(NAMES))
    ap.add_argument("--repository", default="off", help="GitHub OWNER/REPO for updates on new installations")
    args = ap.parse_args()
    require(PROJECT not in args.key.resolve().parents, "Keep private keys outside the repository")
    publish(args.stage, args.output, (PROJECT / "VERSION").read_text().strip(),
            args.arch, args.repository, args.key, HERE / "release.pub")
