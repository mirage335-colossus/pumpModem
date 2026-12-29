"""Generate pass-specific offline inputs and adapters from the nighttime study."""
from pathlib import Path
import sys
import shutil
import subprocess

here = Path(__file__).resolve().parent
source = here.parent / "to108-20261229"
dest = Path(sys.argv[1]).resolve()
dest.mkdir(parents=True, exist_ok=False)
shutil.copytree(source / "offline", dest / "offline")
shutil.copytree(source / "matrix", dest / "matrix")
shutil.copyfile(source / "marker.cpp", dest / "marker.cpp")

def adapt(rel, name, changes):
    code = (source/rel).read_text()
    for before, after in changes:
        if before not in code:
            raise ValueError(f"Expected {before!r} in {rel}")
        code = code.replace(before,after)
    (dest/name).write_text(code)
adapt('matrix/replay.cpp','matrix/replay.cpp',[('1798517373.44','1798565757.44')])
adapt('matrix/render.cpp','matrix/render.cpp',[('start>=1798517250.&&stop<1798517520.&&end<1798517900.', 'start>=1798565740.&&stop<1798565850.&&end<1798566180.')])
adapt('matrix/forecast.cpp','matrix/forecast.cpp',[('1798516809.', '1798565197.')])
adapt('offline/source/cw/check.cpp','offline/source/cw/check.cpp',[
    ('{0,-180,180}','{0,(e.name=="GRID"?-235:-180),260}'),('controls +/-180s','controls -180s (-235s GRID) and +260s'),
    ('{"GRID",1798517295.19,145925000.},{"LOW",1798517316.92,145930000.},{"DATA",1798517429.96,145925000.},{"SHIFT",1798517690.48,145910000.}',
     '{"LOW",1798565700.92,145930000.},{"HIGH",1798565722.92,145921000.},{"CENTER",1798565744.92,145925000.},{"DATA",1798565813.96,145925000.},{"GRID",1798565906.69,145925000.}')])
adapt('offline/source/waterfall/rank.cpp','offline/source/waterfall/rank.cpp',[
    ('1798517306.440','1798565690.440'),('1798517280','1798565440'),('1798517750','1798566100'),
    ('1798517373.440..1798517429.760','1798565757.440..1798565813.760'),
    ('(LOW only)','(LOW, HIGH, CENTER)'),('m<1;', 'm<3;'),('{14.,0.},1','{-140.,260.},2'),('{11.,0.},1','{-140.,260.},2'),
    ('{150.,220.},2','{-205.,205.},2')])
adapt('offline/source/view/plot.py','offline/source/view/plot.py',[
    ('1798517373.44,1798517429.76','1798565757.44,1798565813.76'),
    ('The single executed long marker pair.','The three planned marker pairs.'),
    ('(1798517306.44,145930000,"LOW")','(1798565690.44,145930000,"LOW"),(1798565712.44,145921000,"HIGH"),(1798565734.44,145925000,"CENTER")')])

for rel, changes in {
    'project.cpp': [('station!="NM-beacon"', 'station!="NM-beacon"&&station!="NTX-a"&&station!="NTX-b"&&station!="NTX-c"&&station!="NTX-d"&&station!="FW-e"')],
    'markers.cpp': [('1798517306.440','1798565690.440')],
    'dial_model.inc': [('data-live.log','station-live.log'),('1798517373.44','1798565757.44')],
    'partial.cpp': [('if(off!=0&&abs(off)!=20500)throw runtime_error("unexpected offset");',
                     'constexpr array<int,10> allowed={0,-20500,20500,-33500,-25000,-69500,-49500,40500,61500,79500};\n'
                     ' if(find(allowed.begin(),allowed.end(),off)==allowed.end())throw runtime_error("unqualified receive-channel offset");')],
}.items():
    adapt('offline/source/'+rel, 'offline/source/'+rel, changes)

src = dest / 'offline/source'
subprocess.run(['patch','--batch','--fuzz=0','-p1','-i',str(here / 'grid.patch')], cwd=src, check=True)
shutil.copyfile(here / 'stationary.cpp', src / 'stationary.cpp')
shutil.copyfile(here / 'slot.cpp', src / 'slot.cpp')
shutil.copyfile(here / 'paired.cpp', src / 'beacon/paired.cpp')
adapt('offline/source/beacon/search.cpp', 'offline/source/beacon/paired-base.inc',
      [('int main(int argc,char**argv)', 'int previous_beacon_entry(int argc,char**argv)')])
# Keep day measurements reproducible without changing production search defaults.
grid = src / "grid-search/search.cpp"
narrow = grid.read_text()
probe = "constexpr array<double,5> shifts{-0.20,-0.10,0.,0.10,0.20};"
if probe not in narrow:
    raise ValueError("survey timing grid changed")
(src / "grid-search/wide.cpp").write_text(narrow.replace(
    probe, "array<double,21> shifts{}; for(int i=0;i<21;++i)shifts[i]=(i-10)/10.;"))
replay = (dest / "matrix/replay.cpp").read_text()
for target in (src, dest / "matrix"):
    shutil.copyfile(here / "clock.hpp", target / "clock.hpp")
# In these variants the epoch still comes from the unmodified packet cursors.
# Stretch the NM samples around sample zero, then project or search the word.
for name, before, after in [
    ("project", "    return capture;", """    if (station != "NM") throw std::runtime_error("NM clock case only");
    rescale_capture(capture.audio,1./1.000770);
    return capture;"""),
    ("partial", "  if(first<0||first+wave.size()>a.size())", """  if(cap!="NM-wide-1")throw runtime_error("NM clock case only");
  rescale_capture(a,1./1.000770);
  if(first<0||first+wave.size()>a.size())"""),
]:
    original=(src / (name+".cpp")).read_text()
    if original.count(before)!=1:
        raise ValueError(name+" clock hook changed")
    (src / (name+"-clock.cpp")).write_text('#include "clock.hpp"\n'+original.replace(before,after))
clock = '#include "clock.hpp"\n'+replay.replace(" if(mix)for", """ if(!synthetic)throw runtime_error("synthetic control only");
 rescale_capture(x,1.000770);
 rescale_capture(x,1./1.000770);
 cout << "control only: input coordinate ratio 1.000770 then reciprocal" << endl;
 if(mix)for""")
(dest / "matrix/clock.cpp").write_text(clock)
build = dest / "matrix/build-tools.sh"
build.write_text(build.read_text().replace("in replay render forecast;", "in replay render forecast clock;"))
