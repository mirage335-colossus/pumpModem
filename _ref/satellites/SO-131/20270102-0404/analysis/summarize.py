"""Pool exported native aperture powers. Never read the recording or rank a waveform."""
from pathlib import Path
import csv,math,sys
out=Path(sys.argv[1])
db=lambda v:10*math.log10(v) if v>0 else math.nan
fields=['noise_m600','noise_m300','noise_p300','noise_p600']
def summarize(tag,rows,width,selection):
    signals=[float(r['signal_plus_noise']) for r in rows]
    n=[math.fsum(float(r[key]) for r in rows)/len(rows) for key in fields]
    c=math.fsum(signals)/len(rows)
    noise=math.fsum(n)/len(n)
    wrong=math.fsum(float(r['wrong_plus_noise']) for r in rows)
    wrong_b=math.fsum(float(r['wrong_noise']) for r in rows)
    return [tag,selection,width,len(rows),len({r['index'] for r in rows}),c,noise,min(n),max(n),
            db(c/noise-1),db(c/max(n)-1),db(c/min(n)-1),db(c/noise-1)-db(2500/width),
            db(wrong/wrong_b),db(c/noise)]
headers=['site','segment','width_Hz','windows','tones','signal_plus_noise','mean_noise','min_flank_mean','max_flank_mean','excess_SNR_dB','min_excess_SNR_dB','max_excess_SNR_dB','equiv_2500_dB','wrong_contrast_dB','contrast_dB']
with (out/'summary.tsv').open('w') as f,(out/'AR-tones.tsv').open('w') as g:
    for stream in [f,g]: print(*headers,sep='\t',file=stream)
    for site in ['AR','WV','FL']:
        for offset in ['','-before','-after']:
            tag=site+offset
            with (out/(tag+'-historical.tsv')).open() as data: rows=list(csv.DictReader(data,delimiter='\t'))
            for width in [62.5,187.5]:
                source=[r for r in rows if float(r['width_hz'])==width]
                for start,end,label in [(0,128,'all'),(0,96,'first96'),(96,128,'last32'),(0,32,'q1'),(32,64,'q2'),(64,96,'q3')]:
                    part=[r for r in source if start<=int(r['index'])<end]
                    if part: print(*summarize(tag,part,width,label),sep='\t',file=f)
                if tag=='AR':
                    for index in range(128):
                        part=[r for r in source if int(r['index'])==index]
                        if part: print(*summarize(tag,part,width,index),sep='\t',file=g)
