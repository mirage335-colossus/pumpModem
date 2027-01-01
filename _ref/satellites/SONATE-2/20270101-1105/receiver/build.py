"""Link the offline comparison to the configured production libraries."""
import pathlib
import shlex
import subprocess
import sys

source = pathlib.Path(__file__).resolve().parent
build = pathlib.Path("build/dev").resolve()
target = "test_tunnel_sonate_schedule"
link = subprocess.check_output(["ninja", "-t", "commands", target], cwd=build, text=True)
args = shlex.split(link.splitlines()[-1])
args = [s for s in args[2:args.index("&&", 3)] if not s.startswith("-Wl,--dependency-file=")]
i = args.index(f"CMakeFiles/{target}.dir/tests/{target}.cpp.o")
args[i:i+1] = ["-std=c++20", "-O3", "-ffp-contract=off", "-I../..", "-I../../include", "-I../../src",
               str(source / "compare.cpp")]
args[args.index("-o") + 1] = str(pathlib.Path(sys.argv[1]).resolve())
subprocess.run(args, cwd=build, check=True)
