"""Compile the in-process planner probe using the existing Ninja build."""
from collections import Counter, defaultdict
import csv
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

study = Path(__file__).resolve().parent
root = study.parents[2]
build = root / "build/dev"
command = subprocess.check_output(["ninja", "-t", "commands", "test_satellite_link"],
                                  cwd=build, text=True).splitlines()[-1]
link = shlex.split(next(s for s in command.split(" && ") if " -o test_satellite_link " in s))
with tempfile.TemporaryDirectory() as temp:
    exe = Path(temp)/"week"
    subprocess.run([link[0], "-std=c++20", "-O2", "-ffp-contract=off", "-fno-fast-math",
                    "-I"+str(root/"include"), "-I"+str(root/"src/gui"), study/"week.cpp",
                    "-o", exe, *link[link.index("-o")+2:]], cwd=build, check=True)
    data = subprocess.check_output([exe], cwd=root)
    # stdout is suitable for redirecting to a fresh file. Never replace the reference.
    sys.stdout.buffer.write(data)

groups = defaultdict(list)
for row in csv.DictReader(data.decode().splitlines()):
    groups[row["case"], row["words"], row["reserve_dB"]].append(row)
for key, rows in groups.items():
    offers = [r for r in rows if r["data_s"]]
    print(*key, len(rows), "offers", len(offers),
          ">=4", sum(float(r["margin_dB"]) >= 4 for r in offers),
          "half", sum(float(r["area"]) == .5 for r in offers),
          "AR", sum(bool(r["ar_dB"]) for r in offers),
          "DATA", dict(Counter(r["data_s"] for r in offers)), file=sys.stderr)
