#!/usr/bin/env python3
"""Preview or install one Linux udev ACL for an attached IC-7100 A port."""

import argparse
import os
from pathlib import Path
import re
import stat
import subprocess
import sys


RULES = Path("/etc/udev/rules.d")
SYS = Path("/sys")
SUDO = ["/usr/bin/sudo", "-n", "-u", "root", "--"]


def attached_serial(device):
    if not re.fullmatch(r"/dev/ttyUSB(?:0|[1-9][0-9]{0,3})", device):
        raise ValueError("Specify a direct device path such as /dev/ttyUSB0")
    port = Path(device)
    info = port.lstat()
    if not stat.S_ISCHR(info.st_mode) or os.major(info.st_rdev) != 188:
        raise ValueError("Expected a USB serial character device")
    dev = f"188:{os.minor(info.st_rdev)}"
    node = (SYS / "dev/char" / dev).resolve(strict=True)
    if ((SYS / "devices") not in node.parents or node.name != port.name or
            (node / "dev").read_text("ascii") != dev + "\n"):
        raise ValueError("USB serial device does not match sysfs")

    # Require all descriptors on the same USB device, as udev does for ATTRS.
    for parent in node.parents:
        if parent == SYS / "devices":
            break
        if not (parent / "idVendor").exists():
            continue
        if ((parent / "idVendor").read_text("ascii") != "10c4\n" or
                (parent / "idProduct").read_text("ascii") != "ea60\n"):
            break
        serial = (parent / "serial").read_text("ascii").removesuffix("\n")
        if (re.fullmatch(r"IC-7100([ _])[0-9]{1,32}\1A", serial) and
                os.path.samestat(info, port.lstat())):
            return serial
        break
    raise ValueError("Expected a connected IC-7100 interface A")


def install(path, rule):
    for program in ("setfacl", "udevadm", "dd", "sudo"):
        if not os.access("/usr/bin/" + program, os.X_OK):
            raise ValueError(f"Missing /usr/bin/{program}")
    for directory in (RULES, Path("/run/udev/rules.d"), Path("/usr/local/lib/udev/rules.d"),
                      Path("/usr/lib/udev/rules.d")):
        other = directory / path.name
        if os.path.lexists(other):
            raise ValueError(f"Existing rule {other} left unchanged")
    # GNU dd uses O_EXCL even if another installer wins the race after the
    # existence check. Feed only the validated, single-line rule over stdin.
    subprocess.run(SUDO + ["/usr/bin/dd", f"of={path}", "iflag=fullblock",
                           "conv=excl,fsync", "status=none"],
                   input=rule.encode("ascii"), check=True, umask=0o022)
    print(f"Created {path}.", flush=True)
    subprocess.run(SUDO + ["/usr/bin/udevadm", "control", "--reload-rules"], check=True)
    print("Reconnect the radio when idle to apply the ACL.")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--dry-run", action="store_true", help="print the rule only (default)")
    action.add_argument("--install", action="store_true", help="create the rule using sudo -n")
    parser.add_argument("device", help="attached IC-7100 A port, e.g. /dev/ttyUSB0")
    args = parser.parse_args(argv)
    if not sys.platform.startswith("linux"):
        parser.error("This setup tool requires Linux")
    uid = os.getuid()
    if uid == 0 or os.geteuid() != uid:
        parser.error("Run as the intended ordinary user, without sudo")
    try:
        serial = attached_serial(args.device)
        path = RULES / f"99-datapump-ic7100-{serial[8:-2]}-{uid}.rules"
        rule = ('ACTION=="add", SUBSYSTEM=="tty", KERNEL=="ttyUSB[0-9]*", '
                'SUBSYSTEMS=="usb", ATTRS{idVendor}=="10c4", ATTRS{idProduct}=="ea60", '
                f'ATTRS{{serial}}=="{serial}", RUN+="/usr/bin/setfacl -m u:{uid}:rw -- $devnode"\n')
        print(f"{path}\n{rule}", end="", flush=True)
        if args.install:
            install(path, rule)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"IC-7100 USB access setup failed. {exc}\n")


if __name__ == "__main__":
    main()
