"""Compile the native Data Pump link planner probe and write its forecast table."""
from pathlib import Path
import shlex
import subprocess
import tempfile

root=Path(__file__).resolve().parents[6]
build=root/'build/dev'
source=Path(__file__).with_name('forecast.cpp')
elements=Path(__file__).resolve().parents[2]/'orbit/39444-OMM.kvn'
out=Path('local-evidence/ao73-margin/planner')
out.mkdir(parents=True,exist_ok=True)
command=subprocess.check_output(['ninja','-t','commands','test_satellite_link'],cwd=build,text=True).splitlines()[-1]
link=shlex.split(next(s for s in command.split(' && ') if ' -o test_satellite_link ' in s))
libs=link[link.index('-o')+2:]
with tempfile.TemporaryDirectory(prefix='ao73-margin-',dir=out) as temporary:
    exe=Path(temporary)/'forecast'
    subprocess.run([link[0],'-std=c++20','-O2','-ffp-contract=off','-fno-fast-math',
                    '-I'+str(root/'include'),'-I'+str(root/'src/gui'),
                    '-I'+str(root/'src/gui/matrix'),str(source),'-o',str(exe),*libs],
                   cwd=build,check=True)
    result=subprocess.run([exe,str(elements),out/'bins.tsv'],cwd=root,text=True,stdout=subprocess.PIPE,check=True)
(out/'forecast.tsv').write_text(result.stdout)
print(out/'forecast.tsv')
