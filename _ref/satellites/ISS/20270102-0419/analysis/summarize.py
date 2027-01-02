"""Tabulate native aperture powers without any access to web audio or receiver inputs."""
from pathlib import Path
import csv, math, sys
out=Path(sys.argv[1])
sites=[line.split()[0] for line in Path(__file__).with_name('sites.tsv').read_text().splitlines() if line]
db=lambda x:10*math.log10(x) if x>0 else math.nan
fields=['noise_m312','noise_m187','noise_p187','noise_p312']
def summary(data):
    c=math.fsum(float(r['signal_plus_noise']) for r in data)/len(data)
    b=[math.fsum(float(r[key]) for r in data)/len(data) for key in fields]
    n=math.fsum(b)/4
    wrong=math.fsum(float(r['wrong_plus_noise']) for r in data)
    wrong_n=math.fsum(float(r['wrong_noise']) for r in data)
    return [len(data),c,n,min(b),max(b),db(c/n-1),db(c/max(b)-1),db(c/min(b)-1),db(c/n),db(wrong/wrong_n)]
columns=['site','fit','primary_pass','window','width_Hz','n','signal_plus_noise','mean_noise','min_flank','max_flank','excess_SNR_dB','min_excess_dB','max_excess_dB','contrast_dB','wrong_contrast_dB']
with (out/'summary.tsv').open('w') as f,(out/'time-course.tsv').open('w') as g:
    for stream in (f,g):print(*columns,sep='\t',file=stream)
    for site in sites:
        for suffix in ('','-before','-after'):
            tag=site+suffix
            report=out/(tag+'-fit.txt')
            if not report.exists(): continue
            accepted=int('accepted=1' in report.read_text().splitlines())
            for name in ('series','historical'):
                with (out/(tag+'-'+name+'.tsv')).open() as data:rows=list(csv.DictReader(data,delimiter='\t'))
                for width in (112.5,187.5):
                    source=[r for r in rows if float(r['width_hz'])==width]
                    for label,start,stop in [('all',0,640),('first480',0,480),('last160',480,640),
                                              ('q1',0,160),('q2',160,320),('q3',320,480),('guarded_late',0,640)]:
                        if label=='guarded_late' and name!='series':continue
                        part=[r for r in source if start<=int(r['index'])<stop and
                              (label!='guarded_late' or r['late']=='1')]
                        if part:print(tag,name,accepted,label,width,*summary(part),sep='\t',file=f)
                    if width==112.5 and not suffix:
                        for start in range(0,640,10):
                            part=[r for r in source if start<=int(r['index'])<start+10]
                            if part: print(tag,name,accepted,start,width,*summary(part),sep='\t',file=g)
