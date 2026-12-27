"""Offline end-to-end checks with tiny, versioned executables and a disposable key."""
import hashlib
import io
import json
from pathlib import Path
import platform
import shutil
import subprocess as sp
import sys
import tempfile
import time
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packaging"))
import launcher
import release


class PackageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.arch = {"aarch64": "arm64", "x86_64": "x64", "i686": "i686"}[platform.machine()]
        cls.scratch = tempfile.TemporaryDirectory(prefix="frameorec-packages-")
        cls.base = Path(cls.scratch.name).resolve()
        cls.feed = cls.base / "updates"
        cls.key, cls.pub = cls.base / "test.key", cls.base / "test.pub"
        sp.run(["openssl", "genpkey", "-algorithm", "Ed25519", "-out", cls.key], check=True)
        sp.run(["openssl", "pkey", "-in", cls.key, "-pubout", "-out", cls.pub], check=True)
        cls.name = launcher.NAMES[cls.arch]
        stage = cls.base / "stage" / cls.arch
        for name in launcher.FILES:
            path = stage / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(name)
        for ver in ("0.1.9", "0.1.10", "0.2.0"):
            code = '''
                #include <cstdio>
                #include <cstring>
                #include <cerrno>
                #include <sys/wait.h>
                int main(int argc, char **argv) {
                    if(argc==2 && !strcmp(argv[1],"--self-test")) return FAIL_TEST;
                    if(argc==2 && !strcmp(argv[1],"--left")) {
                        // Only the recorder's own workers may be children after exec.
                        if(waitpid(-1, nullptr, WNOHANG) != -1 || errno != ECHILD) return 7;
                    }
                    puts("FrameORec NUMBER");
                    return 0;
                }'''.replace("NUMBER", ver).replace("FAIL_TEST", "1" if ver == "0.2.0" else "0")
            sp.run(["c++", "-x", "c++", "-", "-o", stage / "frameorec"],
                   input=code, text=True, check=True)
            shutil.copyfile(stage / "frameorec", stage / "libopenvr_api.so")
            release.publish(stage.parent, cls.feed, ver, [cls.arch], "off", cls.key, cls.pub)
        cls.first = cls.feed / "v0.1.9" / cls.name

    @classmethod
    def tearDownClass(cls):
        cls.scratch.cleanup()

    def setUp(self):
        self.home = self.base / self._testMethodName
        self.prefix = self.home / "Путь с пробелами"
        self.app = self.prefix / "frameorec"
        self.channel = self.home / "releases"
        self.point("0.1.10")

    def point(self, ver):
        location = self.channel / ("v" + ver)
        if not location.exists():
            shutil.copytree(self.feed / ("v" + ver), location)
        for f in ("latest.json", "latest.sig"):
            shutil.copyfile(location / f, self.channel / f)

    def invoke(self, *args, ok=True):
        result = sp.run(args, capture_output=True, timeout=30, text=True)
        self.assertEqual(result.returncode == 0, ok, f"exit {result.returncode}: {result.stderr}{result.stdout}")
        return result.stdout.strip()

    def install(self, path=None, **kw):
        return self.invoke(sys.executable, "-I", path or self.first, "--prefix", self.prefix,
                           "--no-register", "--source", self.channel, **kw)

    def test_signed_upgrade_rollback_uninstall(self):
        self.install()
        self.install()
        custom = self.prefix / "saved.mkv"
        custom.write_bytes(b"untouched")
        self.invoke(self.app, "--update")
        self.assertEqual(self.invoke(self.app, "--version"), "FrameORec 0.1.10")
        self.install(ok=False)
        self.invoke(self.app, "--rollback")
        self.assertEqual(self.invoke(self.app, "--source"), "off")
        self.assertEqual(self.invoke(self.app, "--version"), "FrameORec 0.1.9")
        self.invoke(self.app, "--uninstall")
        self.assertFalse(self.app.exists())
        self.assertEqual(custom.read_bytes(), b"untouched")

    def test_background_and_running_version(self):
        self.install()
        self.assertEqual(self.invoke(self.app, "--left"), "FrameORec 0.1.9")
        for _ in range(100):
            if (self.prefix / "previous").is_symlink():
                break
            time.sleep(.05)
        self.assertEqual(self.invoke(self.app, "--version"), "FrameORec 0.1.10")
        self.assertEqual(self.invoke(self.prefix / "previous/frameorec"), "FrameORec 0.1.9")
        stamp = (self.prefix / "last-check").stat().st_mtime_ns
        self.invoke(self.app, "--right")
        self.assertEqual((self.prefix / "last-check").stat().st_mtime_ns, stamp)

    def test_bad_signature_hash_and_failed_self_test(self):
        self.install()
        (self.channel / "latest.sig").write_bytes(b"x" * 64)
        self.invoke(self.app, "--update", ok=False)
        self.point("0.1.10")
        pkg = self.channel / "v0.1.10" / self.name
        blob = bytearray(pkg.read_bytes())
        blob[50] ^= 1
        pkg.write_bytes(blob)
        self.invoke(self.app, "--update", ok=False)
        self.point("0.2.0")
        self.invoke(self.app, "--update", ok=False)
        self.assertEqual(self.invoke(self.app, "--version"), "FrameORec 0.1.9")
        self.assertFalse((self.prefix / "previous").exists())

    def test_legacy_and_foreign_files(self):
        self.prefix.mkdir()
        original = b"previous executable"
        self.app.write_bytes(original)
        self.install(ok=False)
        self.assertEqual(self.app.read_bytes(), original)
        (self.prefix / launcher.MANIFEST).write_text(launcher.MANIFEST)
        self.install()
        self.invoke(self.app, "--uninstall")
        self.assertEqual(self.app.read_bytes(), original)

    def test_wrong_architecture_and_unsafe_paths(self):
        with zipfile.ZipFile(self.first) as z:
            files = {name: z.read(name) for name in z.namelist()}
        bad = self.home / "bad.pyz"
        tag = json.loads(files["package.json"])
        tag["arch"] = "x64" if self.arch == "arm64" else "arm64"
        original = files["package.json"]
        files["package.json"] = json.dumps(tag).encode()
        bad.write_bytes(release.zip_data(files, True))
        self.install(bad, ok=False)
        files["package.json"] = original
        files["payload/../extra"] = b"unexpected"
        bad.write_bytes(release.zip_data(files, True))
        self.install(bad, ok=False)
        self.assertFalse(self.app.exists())

    def test_windows_bundle(self):
        blob = b"fixture"
        with zipfile.ZipFile(io.BytesIO(release.windows_bundle(blob))) as z:
            self.assertEqual(z.read(launcher.NAMES["arm64"]), blob)
            cmd = z.read("Install.cmd")
            self.assertIn(hashlib.sha256(blob).hexdigest().encode(), cmd)
            self.assertNotIn(b"@SHA256@", cmd)
            self.assertIn(b"\r\n", cmd)
        self.assertIn(b"v0.1.10\\FrameORec-SteamFrame-arm64.pyz", release.windows_cmd(blob, "v0.1.10\\"))


if __name__ == "__main__":
    unittest.main()
