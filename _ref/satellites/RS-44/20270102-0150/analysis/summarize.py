"""Pool native frozen-fit window powers in linear units, including negative excess."""
import csv, math
from pathlib import Path
here=Path(__file__).resolve().parent
print("site","selection","bw_Hz","valid_windows","signal_plus_noise","noise","excess_SNR_dB","equiv_2500_dB","equiv_CN0_dBHz",sep="\t")
for tag in ["LV2","AR"]:
    with (here/(tag+"-series.csv")).open() as f:
        rows=list(csv.DictReader(f))
    if not all(r["alignment_consistent"]=="1" for r in rows):
        raise ValueError("unqualified site")
    for phase in ("all","untouched_late"):
        for width,prefix in [(20,"frozen"),(48,"frozen48")]:
            selected=[r for r in rows if r[prefix+"_valid"]=="1" and (phase=="all" or phase==r["measurement_phase"])]
            def mean_power(name):
                return math.fsum(10**(float(r[prefix+"_"+name])/10) for r in selected)/len(selected)
            c=mean_power("signal_plus_noise_dbfs")
            n=mean_power(f"noise_{width}hz_dbfs")
            snr=10*math.log10((c-n)/n) if c>n else math.nan
            print(tag,phase,width,len(selected),f"{c:.10g}",f"{n:.10g}",f"{snr:.4f}",
                  f"{snr-10*math.log10(2500/width):.4f}",f"{snr+10*math.log10(width):.4f}",sep="\t")
