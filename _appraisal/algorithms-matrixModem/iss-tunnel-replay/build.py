"""Build the offline ISS experiment with the GUI test's libraries (Linux, Ninja, GNU ld)."""
from pathlib import Path
import re
import shlex
import subprocess

src = Path(__file__).resolve().parent
root = src.parents[2]
build = root / "build/dev"
output = root / "local-evidence/iss-replay"
output.mkdir(parents=True, exist_ok=True)
target = "test_tunnel_gui"
commands = subprocess.check_output(["ninja", "-t", "commands", target], cwd=build, text=True)
args = shlex.split(commands.splitlines()[-1])
args = [a for a in args[2:args.index("&&", 3)] if not a.startswith("-Wl,--dependency-file=")]
i = args.index(f"CMakeFiles/{target}.dir/tests/{target}.cpp.o")
args[i:i+1] = ["-std=c++20", "-O3", "-ffp-contract=off", "-I../..", "-I../../include",
               "-I../../tests", "-I../../src", str(src / "replay.cpp")]
args[args.index("-o")+1] = str(output / "probe")
symbol = re.search(r'^#define SYMBOL "([^"]+)"', (src / "replay.cpp").read_text(), re.M)
args.append("-Wl,--wrap=" + symbol.group(1))
subprocess.run(args, cwd=build, check=True)
