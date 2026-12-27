#!/usr/bin/python3 -I
"""FrameORec zipapp installer and per-user launcher. Standard library only."""
import argparse
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess as sp
import sys
import tempfile
import time
import zipfile

NAMES = {"arm64": "FrameORec-SteamFrame-arm64.pyz", "x64": "FrameORec-Linux-x64.pyz",
         "i686": "FrameORec-Linux-i686.pyz"}
MANIFEST = "frameorec.vrmanifest"
LIMIT = 32 * 1024 * 1024
LAUNCHER = "current/launcher.py"
FILES = ["frameorec", MANIFEST, "libopenvr_api.so", "ui/frameorec-white.png", "ui/type.bin",
         "engine/capture.py", "engine/mirror.py", "licenses/FrameCommander-LICENSE.txt",
         "licenses/OpenVR.txt", "licenses/Inter.txt"]
FILES += [f"fit/{page}{suffix}.tga" for suffix in ("", "_en", "_de")
          for page in ("angles", "arm", "placement", "marks")]


def set_root(path):
    global ROOT, BIN, CURRENT, PREVIOUS, VERSIONS, SOURCE, STAMP
    ROOT = path.expanduser().resolve()
    BIN = ROOT / "frameorec"
    CURRENT = ROOT / "current"
    PREVIOUS = ROOT / "previous"
    VERSIONS = ROOT / "versions"
    SOURCE = ROOT / "source.txt"
    STAMP = ROOT / "last-check"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def version(value):
    require(isinstance(value, str) and re.fullmatch(r"(?:0|[1-9]\d{0,7})(?:\.(?:0|[1-9]\d{0,7})){2}", value, re.ASCII),
            "Expected a stable version X.Y.Z")
    return tuple(map(int, value.split(".")))


def source(value):
    if value == "off" or re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9-]*/[a-zA-Z0-9_][a-zA-Z0-9_.-]*", value):
        return value
    require(Path(value).is_absolute() and not any(c in value for c in "\r\n\0"),
            "Use an absolute releases directory, GitHub OWNER/REPO or off")
    return value


def read_source():
    return source(SOURCE.read_text().strip()) if SOURCE.exists() else "off"


def fetch(channel, name, tag="latest", limit=65536):
    # Paths and filenames come from trusted constants and validated version numbers.
    if channel.startswith("/"):
        folder = Path(channel) if tag == "latest" else Path(channel) / tag
        stream = (folder / name).open("rb")
    else:
        import urllib.request as web

        class HTTPSOnly(web.HTTPRedirectHandler):
            def redirect_request(self, req, fp, code, msg, headers, url):
                require(url.startswith("https://"), "Insecure redirect")
                return super().redirect_request(req, fp, code, msg, headers, url)

        subpath = "latest/download" if tag == "latest" else "download/" + tag
        url = f"https://github.com/{channel}/releases/{subpath}/{name}"
        stream = web.build_opener(HTTPSOnly()).open(url, timeout=12)
    with stream:
        data = stream.read(limit + 1)
    require(0 < len(data) <= limit, f"Unexpected size of {name}")
    return data


def signed_index(channel, public_key):
    raw = fetch(channel, "latest.json")
    sig = fetch(channel, "latest.sig", limit=64)
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)
        (base / "data").write_bytes(raw)
        (base / "signature").write_bytes(sig)
        (base / "key").write_bytes(public_key)
        result = sp.run(["openssl", "pkeyutl", "-verify", "-pubin", "-inkey", "key", "-rawin",
                         "-in", "data", "-sigfile", "signature"], cwd=base,
                        capture_output=True, timeout=8)
        require(result.returncode == 0, "Invalid release signature")
    index = json.loads(raw)
    require(index["app"] == "FrameORec" and index["schema"] == 1, "Unknown release index")
    version(index["version"])
    return index


@contextlib.contextmanager
def locked():
    import fcntl
    ROOT.mkdir(mode=0o700, parents=True, exist_ok=True)
    fd = os.open(ROOT, os.O_DIRECTORY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


def atomic(path, data=None, target=None):
    with tempfile.TemporaryDirectory(dir=ROOT) as folder:
        item = Path(folder) / "new"
        if target is not None:
            item.symlink_to(target)
        else:
            item.write_bytes(data)
        item.replace(path)


def set_source(channel):
    atomic(SOURCE, source(channel).encode())
    STAMP.unlink(missing_ok=True)


def metadata(folder):
    return json.loads((folder / "package.json").read_bytes())


def self_test(folder, info):
    binary = folder / "frameorec"
    output = sp.check_output([binary, "--version"], text=True, timeout=10).strip()
    require(output == "FrameORec " + info["version"], "Binary version mismatch")
    sp.run([binary, "--self-test"], check=True, stdout=sp.DEVNULL, timeout=30)


def check_arch(arch):
    cpu = platform.machine().lower()
    allowed = {"arm64": ("aarch64", "arm64"), "x64": ("amd64", "x86_64"),
               "i686": ("i386", "i486", "i586", "i686", "amd64", "x86_64")}
    require(arch in NAMES and cpu in allowed[arch], f"Package {arch} cannot run on {cpu}")


def unpack(blob, expected=None):
    # Never extract arbitrary names, symlinks or archive-supplied permissions.
    with zipfile.ZipFile(io.BytesIO(blob)) as z:
        names = {f"payload/{name}": name for name in FILES}
        names.update({"__main__.py": "launcher.py", "release.pub": "release.pub",
                      "package.json": "package.json"})
        require(sorted(z.namelist()) == sorted(names) and
                sum(i.file_size for i in z.infolist()) < LIMIT, "Unexpected package contents")
        info = json.loads(z.read("package.json"))
        ver, arch = info["version"], info["arch"]
        version(ver)
        check_arch(arch)
        require(info["app"] == "FrameORec" and info["schema"] == 1, "Incorrect package")
        key = z.read("release.pub")
        if expected:
            require((ver, arch, key) == expected, "Unexpected version, architecture or signing key")
        VERSIONS.mkdir(exist_ok=True)
        require(not VERSIONS.is_symlink(), "Invalid versions path")
        dest = VERSIONS / f"{ver}-{arch}"
        digest = hashlib.sha256(blob).hexdigest()
        if dest.exists():
            require(not dest.is_symlink() and (dest / "digest").read_text() == digest,
                    "Version already installed with different contents")
            self_test(dest, info)
            return dest
        with tempfile.TemporaryDirectory(dir=VERSIONS) as temp:
            stage = Path(temp)
            for entry, name in names.items():
                file = stage / name
                file.parent.mkdir(exist_ok=True)
                file.write_bytes(z.read(entry))
            (stage / "digest").write_text(digest)
            for name in ("frameorec", "launcher.py"):
                (stage / name).chmod(0o700)
            self_test(stage, info)
            stage.rename(dest)
        return dest


def activate(folder):
    if CURRENT.is_symlink() and CURRENT.resolve() != folder:
        atomic(PREVIOUS, target=os.readlink(CURRENT))
    atomic(CURRENT, target=folder.relative_to(ROOT))


def install(path, options):
    with locked():
        require(path.stat().st_size <= LIMIT, "Package too large")
        if not CURRENT.is_symlink() and not BIN.exists():
            require(not any(item.name != "versions" for item in ROOT.iterdir()),
                    "Choose an empty directory for a new installation")
        blob = path.read_bytes()
        new = unpack(blob)
        info = metadata(new)
        if CURRENT.is_symlink():
            require(version(info["version"]) >= version(metadata(CURRENT)["version"]),
                    "Use --rollback to switch to an older release")
            require((CURRENT / "release.pub").read_bytes() == (new / "release.pub").read_bytes(),
                    "Signing key differs from the installed release")
        elif BIN.exists() or BIN.is_symlink():
            # A pre-package installation keeps its original executable and resources.
            require(not BIN.is_symlink() and (ROOT / MANIFEST).read_bytes() == (new / MANIFEST).read_bytes(),
                    "Unknown existing installation, please move it first")
            backup = ROOT / "frameorec.pre-package"
            require(not backup.is_symlink() and (not backup.exists() or backup.samefile(BIN)),
                    "Previous executable backup already exists")
            if not backup.exists():
                os.link(BIN, backup)
        channel = options.source
        if channel is None and not SOURCE.exists():
            channel = info["source"]
            # A complete local release tree can update itself without a network.
            parent = path.resolve().parent
            if parent.name == "v" + info["version"] and (parent.parent / "latest.json").is_file():
                channel = str(parent.parent)
        if channel is not None:
            set_source(channel)
        atomic(ROOT / MANIFEST, (new / MANIFEST).read_bytes())
        activate(new)
        atomic(BIN, target=LAUNCHER)
    print(f"FrameORec {info['version']} installed: {BIN}", flush=True)
    print("Updates:", read_source(), flush=True)
    dependencies()
    if not options.no_register:
        os.environ.setdefault("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}")
        os.environ.setdefault("DISPLAY", ":0")
        result = sp.run([BIN, "--autostart", "on"], timeout=45)
        if result.returncode:
            print(f"Start SteamVR and retry registration: {BIN} --autostart on", file=sys.stderr)
            return 2
        print("Restart SteamVR to open FrameORec.")
    return 0


def update(background=False):
    channel = read_source()
    if channel == "off":
        print("Updates disabled. Use --source /path/to/releases or --source OWNER/REPO.")
        return
    active = CURRENT.resolve()
    key = (active / "release.pub").read_bytes()
    installed = metadata(active)
    arch = installed["arch"]
    idx = signed_index(channel, key)
    ver = idx["version"]
    if version(ver) <= version(installed["version"]):
        print(f"FrameORec {installed['version']} is up to date.")
        return
    item = idx["packages"][arch]
    size = item["size"]
    require(isinstance(size, int) and 0 < size < LIMIT and item["name"] == NAMES[arch],
            "Unexpected package descriptor")
    blob = fetch(channel, NAMES[arch], tag="v" + ver, limit=size)
    require(len(blob) == size and hashlib.sha256(blob).hexdigest() == item["sha256"],
            "Package checksum mismatch")
    with locked():
        require(CURRENT.resolve() == active and read_source() == channel, "Installation changed, retry")
        if background:
            os.nice(10)
        # The running overlay and capture worker use their own immutable release paths.
        new = unpack(blob, (ver, arch, key))
        activate(new)
        STAMP.touch()
    print(f"FrameORec {ver} ready for the next SteamVR launch.")


def auto_check():
    if read_source() == "off" or (STAMP.exists() and 0 <= time.time() - STAMP.stat().st_mtime < 86400):
        return
    STAMP.touch()
    with (ROOT / "update.log").open("wb") as log:
        # The launcher execs the native overlay, which only waits for capture
        # workers. Reap an intermediate process here so the update checker
        # can finish independently, even during a long SteamVR session.
        child = os.fork()
        if child == 0:
            try:
                sp.Popen([sys.executable, "-I", str(BIN), "--background"],
                         start_new_session=True, stdin=sp.DEVNULL, stdout=log,
                         stderr=log, close_fds=True)
            except BaseException:
                os._exit(1)
            os._exit(0)
        _, status = os.waitpid(child, 0)
        if status:
            STAMP.unlink(missing_ok=True)
            log.write(b"Unable to start update check\n")


def dependencies():
    import ctypes
    missing = [name for name in ("ffmpeg", "ffprobe", "pactl", "parec", "openssl")
               if not shutil.which(name)]
    for name in ("libyuv.so", "libyuv.so.0"):
        try:
            ctypes.CDLL(name)
            break
        except OSError:
            pass
    else:
        missing.append("libyuv")
    if "ffmpeg" not in missing:
        for option, tokens in [("-protocols", ("fd",)), ("-bsfs", ("setts",)),
                               ("-encoders", ("aac", "libx264")), ("-devices", ("pulse",))]:
            result = sp.run(["ffmpeg", "-hide_banner", option], capture_output=True, timeout=10)
            for token in tokens:
                if token.encode() not in result.stdout.split():
                    missing.append("FFmpeg/" + token)
    if missing:
        print("Missing dependencies:", ", ".join(missing), file=sys.stderr)
    else:
        print("Capture dependencies OK.")
    if not all(shutil.which(x) for x in ("v4l2-ctl", "stdbuf")):
        print("Optional Iris tools missing: install v4l2-ctl and stdbuf for hardware encoding.")
    return int(bool(missing))


def uninstall():
    # Keep unrelated files, settings and recordings, including user-selected locations.
    import fcntl
    with locked(), contextlib.ExitStack() as stack:
        require(BIN.is_symlink() and os.readlink(BIN) == LAUNCHER and not VERSIONS.is_symlink(),
                "Not a managed installation")
        folders = []
        for folder in VERSIONS.iterdir():
            if folder.is_symlink() or not (folder / "digest").is_file():
                continue
            info = metadata(folder)
            if folder.name != f"{info['version']}-{info['arch']}":
                continue
            lock = stack.enter_context((folder / "launcher.py").open("rb"))
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                raise ValueError("Close FrameORec before uninstalling")
            folders.append(folder)
        if (ROOT / "registered").exists():
            sp.run([CURRENT / "frameorec", "--autostart", "remove"], timeout=45, check=True)
        for file in (BIN, CURRENT, PREVIOUS, SOURCE, STAMP, ROOT / "registered", ROOT / "update.log"):
            file.unlink(missing_ok=True)
        backup = ROOT / "frameorec.pre-package"
        if backup.exists():
            backup.replace(BIN)
            print("Previous unmanaged executable restored. Autostart is off.")
        else:
            (ROOT / MANIFEST).unlink(missing_ok=True)
        for folder in folders:
            for name in FILES + ["package.json", "launcher.py", "digest", "release.pub"]:
                file = folder / name
                if file.parent.resolve() == file.parent:
                    file.unlink(missing_ok=True)
            for name in ("engine", "fit", "ui", "licenses", ""):
                with contextlib.suppress(OSError):
                    (folder / name).rmdir()
        for folder in (VERSIONS, ROOT):
            with contextlib.suppress(OSError):
                folder.rmdir()
    print("Package removed. Videos and preferences retained.")


def main():
    import fcntl
    os.umask(0o077)
    archive = getattr(__loader__, "archive", None)
    if archive:
        parser = argparse.ArgumentParser(description="Install FrameORec for this Linux user")
        parser.add_argument("--source", type=source, help="Absolute releases directory, OWNER/REPO or off")
        parser.add_argument("--no-register", action="store_true", help="Skip SteamVR registration")
        parser.add_argument("--prefix", type=Path, default=Path.home() / ".local/share/FrameORec",
                            help="Installation directory (use --no-register for portable copies)")
        options = parser.parse_args()
        set_root(options.prefix)
        return install(Path(archive), options)

    launcher = Path(__file__).resolve()
    require(launcher.parent.parent.name == "versions" and (launcher.parent / "digest").is_file(),
            "Use the release .pyz to install FrameORec")
    set_root(launcher.parents[2])

    os.environ["FRAMEOREC_MANIFEST"] = str(ROOT / MANIFEST)
    args = sys.argv[1:]
    if args == ["--uninstall"]:
        uninstall()
    elif args == ["--doctor"]:
        return dependencies()
    elif args == ["--rollback"]:
        with locked():
            require(PREVIOUS.is_symlink() and PREVIOUS.exists(), "No previous release")
            target = PREVIOUS.resolve()
            require(target.parent == VERSIONS, "Invalid release path")
            self_test(target, metadata(target))
            set_source("off")
            activate(target)
        print(f"Next launch: {target.name}. Updates disabled.")
    elif args and args[0] == "--source":
        require(len(args) <= 2, "Expected one update source")
        if len(args) == 2:
            with locked():
                set_source(args[1])
        print(read_source())
    elif args in (["--background"], ["--update"]):
        update(args == ["--background"])
    else:
        # Keep a read lock across exec, so uninstall cannot race an active recording.
        here = launcher.parent
        fd = os.open(here / "launcher.py", os.O_RDONLY)
        fcntl.flock(fd, fcntl.LOCK_SH)
        os.set_inheritable(fd, True)
        app = str(here / "frameorec")
        if args == ["--help"]:
            print("Package: --doctor | --source [off|PATH|OWNER/REPO] | --update | --rollback | --uninstall",
                  flush=True)
        if args in ([], ["--left"], ["--right"]):
            with contextlib.suppress(OSError, ValueError):
                auto_check()
        if args[:1] == ["--autostart"]:
            result = sp.run([app, *args])
            if not result.returncode:
                if args[1:] == ["on"]:
                    (ROOT / "registered").touch()
                elif args[1:] == ["remove"]:
                    (ROOT / "registered").unlink(missing_ok=True)
            return result.returncode
        os.execv(app, [app, *args])
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, KeyError, TypeError, ValueError, sp.SubprocessError, zipfile.BadZipFile) as error:
        print(f"FrameORec: {error}", file=sys.stderr)
        sys.exit(1)
