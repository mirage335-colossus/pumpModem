"""Pool measured native powers. Sum signed excess before computing decibels."""
import csv
import math
from pathlib import Path
import sys

def emit(*args):
    print(*args, sep="\t")

emit("site","selection","bw_Hz","valid_windows","distinct_tones","signal_plus_noise","noise",
     "excess_SNR_dB","equiv_2500_dB","equiv_CN0_dBHz")
tracked="--tracked" in sys.argv
for series in map(Path, sys.argv[2 if tracked else 1:]):
    with series.open() as source:
        rows=list(csv.DictReader(source))
    if not rows or not all(r["alignment_consistent"]=="1" for r in rows):
        continue  # The fit reports retain all rejected sites.
    for phase in ("all", "late_diagnostic" if tracked else "untouched_late"):
        for width,prefix in ([(20,"")] if tracked else [(20,"frozen_"),(48,"frozen48_")]):
            selected=[r for r in rows if r[prefix+"valid"]=="1"
                      and (phase=="all" or r["measurement_phase"]=="untouched_late")]
            if not selected:
                continue
            def mean_power(name):
                return math.fsum(10**(float(r[prefix+name])/10) for r in selected)/len(selected)
            c=mean_power("signal_plus_noise_dbfs")
            n=mean_power(f"noise_{width}hz_dbfs")
            snr=10*math.log10((c-n)/n) if c>n else math.nan
            emit(series.name.removesuffix("-series.csv"),phase,width,len(selected),
                 len({r["tone_index"] for r in selected}),f"{c:.10g}",f"{n:.10g}",f"{snr:.4f}",
                 f"{snr-10*math.log10(2500/width):.4f}",f"{snr+10*math.log10(width):.4f}")
