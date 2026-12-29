#!/usr/bin/env python3
"""Rank identical pass-wide translation intercepts, averaging each physical site once."""
import csv
import sys, gzip
from collections import defaultdict
from pathlib import Path

def blocks(path):
    with (gzip.open(path, 'rt') if path.suffix == '.gz' else path.open()) as f:
        lines = f.read().splitlines()
    i=0
    while i<len(lines):
        if not lines[i].startswith("# model="):
            i+=1;continue
        model=lines[i].removeprefix("# model=")
        try: tolerance=float(model.rsplit("tolerance_hz=",1)[1])
        except (ValueError,IndexError): i+=1;continue
        mode=model.split()[0]
        i+=1
        while i<len(lines) and not lines[i].startswith("intercept_hz"):
            i+=1
        if i==len(lines):break
        reader=csv.DictReader(lines[i:],delimiter="\t")
        table={}
        for row in reader:
            try: table[float(row["intercept_hz"])]=float(row["difference_db"])
            except (ValueError,KeyError,TypeError): break
        yield mode,tolerance,table
        i+=1
        while i<len(lines) and not lines[i].startswith("# model="): i+=1

root=Path(sys.argv[1])
joined=defaultdict(lambda:defaultdict(dict))
for p in sorted(root.glob("*.tsv*")):
    channel=p.name.split(".")[0]
    if "--main" in sys.argv[2:] and channel not in ("FW", "NM", "NTX"): continue
    site=channel.split("-",1)[0]
    if site not in {"FW","NM","NTX"}: continue
    for mode,tol,table in blocks(p):
        for offset,score in table.items():
            joined[mode,tol,offset][site][channel]=score

w=csv.writer(sys.stdout,delimiter="\t",lineterminator="\n")
w.writerow(["model","tolerance_hz","intercept_hz","distinct_sites","site_FW_dB","site_NM_dB","site_NTX_dB","mean_across_sites_dB","channel_scores"])
for (mode,tol,offset),sites in sorted(joined.items()):
    if len(sites)<2: continue
    site_scores={site:sum(ch.values())/len(ch) for site,ch in sites.items()}
    mean=sum(site_scores.values())/len(site_scores)
    parts=";".join(f"{site}:{','.join(f'{name}={score:.2f}' for name,score in sorted(ch.items()))}" for site,ch in sorted(sites.items()))
    w.writerow([mode,f"{tol:g}",f"{offset:.2f}",len(sites),*(f"{site_scores.get(site,float('nan')):.2f}" for site in ("FW","NM","NTX")),f"{mean:.2f}",parts])
