"""No radio, service or privilege required. Exercise the real setup CLI on fake sysfs."""

from contextlib import redirect_stderr, redirect_stdout
import importlib.util
from io import StringIO
import os
from pathlib import Path
import stat
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch


SCRIPT = Path(__file__).resolve().parents[1] / "tools/ic7100_usb_access.py"
spec = importlib.util.spec_from_file_location("usb_access", SCRIPT)
access = importlib.util.module_from_spec(spec)
spec.loader.exec_module(access)


@unittest.skipUnless(sys.platform.startswith("linux"), "Linux udev setup")
class UsbAccess(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.usb = root / "devices/usb1/1-1"
        tty = self.usb / "1-1:1.0/ttyUSB2/tty/ttyUSB2"
        tty.mkdir(parents=True)
        (tty / "dev").write_text("188:2\n")
        (root / "dev/char").mkdir(parents=True)
        (root / "dev/char/188:2").symlink_to(tty)
        (self.usb / "idVendor").write_text("10c4\n")
        (self.usb / "idProduct").write_text("ea60\n")
        (self.usb / "serial").write_text("IC-7100 12345678 A\n")
        self.device = "/dev/ttyUSB2"
        self.info = SimpleNamespace(st_mode=stat.S_IFCHR, st_rdev=os.makedev(188, 2),
                                    st_dev=1, st_ino=3)
        self.rules = root / "rules.d"
        self.rules.mkdir()
        self.path = self.rules / "99-datapump-ic7100-12345678-1001.rules"
        self.run = self.start(patch.object(access.subprocess, "run"))
        self.start(patch.object(access, "SYS", root))
        self.start(patch.object(access, "RULES", self.rules))
        self.start(patch.object(Path, "lstat", return_value=self.info))
        self.start(patch.object(os, "getuid", return_value=1001))
        self.start(patch.object(os, "geteuid", return_value=1001))
        self.start(patch.object(os, "access", return_value=True))

    def start(self, mock):
        self.addCleanup(mock.stop)
        return mock.start()

    def invoke(self, *args):
        with redirect_stdout(StringIO()) as out, redirect_stderr(StringIO()):
            access.main([*args, self.device])
            return out.getvalue()

    def test_default_is_inspection_only(self):
        preview = self.invoke()
        self.assertEqual(preview, self.invoke("--dry-run"))
        self.assertIn('ATTRS{idVendor}=="10c4", ATTRS{idProduct}=="ea60"', preview)
        self.assertIn('ATTRS{serial}=="IC-7100 12345678 A"', preview)
        self.assertIn('RUN+="/usr/bin/setfacl -m u:1001:rw -- $devnode"', preview)
        self.assertNotIn("ttyUSB2", preview)
        self.run.assert_not_called()
        self.assertFalse(self.path.exists())

    def test_explicit_install_uses_preview_and_exclusive_creation(self):
        (self.usb / "serial").write_text("IC-7100_12345678_A\n")
        preview = self.invoke("--dry-run")
        self.invoke("--install")
        write, reload_rules = self.run.call_args_list
        self.assertEqual(write.args[0][:5], ["/usr/bin/sudo", "-n", "-u", "root", "--"])
        self.assertIn(f"of={self.path}", write.args[0])
        self.assertIn("conv=excl,fsync", write.args[0])
        self.assertEqual(write.kwargs["input"].decode(), preview.split("\n", 1)[1])
        self.assertEqual(reload_rules.args[0], access.SUDO + ["/usr/bin/udevadm",
                                                            "control", "--reload-rules"])

    def test_rejects_existing_rule_including_dangling_link(self):
        self.path.symlink_to(self.rules / "missing")
        with self.assertRaises(SystemExit):
            self.invoke("--install")
        self.run.assert_not_called()

    def test_no_root_or_other_account_and_no_abbreviated_install(self):
        for uid, euid in ((0, 0), (1001, 0)):
            with patch.object(os, "getuid", return_value=uid), \
                    patch.object(os, "geteuid", return_value=euid), self.assertRaises(SystemExit):
                self.invoke("--install")
        for args in (("--inst",), ("--install", "--dry-run"), ("--install", "--uid", "123")):
            with self.assertRaises(SystemExit):
                self.invoke(*args)
        self.run.assert_not_called()

    def test_failed_privilege_request_does_not_reload_rules(self):
        self.run.side_effect = access.subprocess.CalledProcessError(1, "sudo")
        with self.assertRaises(SystemExit):
            self.invoke("--install")
        self.run.assert_called_once()

    def test_rejects_wrong_port_and_untrusted_attributes(self):
        for name, value in (("serial", "IC-7100 12345678 B"), ("serial", "IC-7100 * A"),
                            ("serial", 'IC-7100 12"\n A'), ("idVendor", "1234"),
                            ("idProduct", "1234")):
            attr = self.usb / name
            before = attr.read_text()
            attr.write_text(value + "\n")
            with self.subTest(name=name, value=value), self.assertRaises(SystemExit):
                self.invoke("--install")
            attr.write_text(before)
        self.info.st_mode = stat.S_IFLNK
        with self.assertRaises(SystemExit):
            self.invoke("--install")
        self.run.assert_not_called()


if __name__ == "__main__":
    unittest.main()
