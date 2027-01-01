#!/usr/bin/env python3
"""Aggregate measured spectral powers. This script performs no audio processing."""
import csv, math, sys
from collections import defaultdict
if len(sys.argv) not in (3,4,5):
    raise SystemExit('usage aggregate.py input-series.csv output-buckets.csv [bucket_seconds] [frozen|frozen48]')
width=float(sys.argv[3]) if len(sys.argv)>=4 else 1.0
mode=sys.argv[4] if len(sys.argv)==5 else 'adaptive'
if not (0.125 <= width <= 60) or mode not in ('adaptive','frozen','frozen48'):
    raise SystemExit('invalid bucket width or measurement mode')
noise_bw=48 if mode=='frozen48' else 20
prefix={'adaptive':'','frozen':'frozen_','frozen48':'frozen48_'}[mode]
valid_field='frozen48_valid' if mode=='frozen48' else 'frozen_valid' if mode=='frozen' else 'valid'
center_field=prefix+'signal_plus_noise_dbfs'
noise_field=prefix+f'noise_{noise_bw}hz_dbfs'
buckets=defaultdict(list)
for row in csv.DictReader(open(sys.argv[1])):
    if row[valid_field]!='1':
        continue
    buckets[math.floor(float(row['utc'])/width)*width].append(row)
fields=['utc','window_seconds','valid_windows','alignment_consistent','measurement_mode','noise_bandwidth_hz','signal_plus_noise','noise_reference','signed_excess','contrast_db','snr_reference_db','snr_2500hz_db','residual_hz','noise_20hz_flank_asymmetry_db']
with open(sys.argv[2],'w',newline='') as f:
    out=csv.DictWriter(f,fieldnames=fields)
    out.writeheader()
    for t,rows in sorted(buckets.items()):
        count=len(rows)
        c=sum(10**(float(r[center_field])/10) for r in rows)/count
        b=sum(10**(float(r[noise_field])/10) for r in rows)/count
        s=c-b
        snr=10*math.log10(s/b) if s>0 and b>0 else ''
        out.writerow(dict(utc=t+width*.5,window_seconds=width,valid_windows=count,
            alignment_consistent=int(all(r['alignment_consistent']=='1' for r in rows)),measurement_mode=mode,noise_bandwidth_hz=noise_bw,
            signal_plus_noise=c,noise_reference=b,signed_excess=s,
            contrast_db=10*math.log10(c/b),snr_reference_db=snr,
            snr_2500hz_db=snr-10*math.log10(2500/noise_bw) if snr!='' else '',
            residual_hz=sum(float(r['residual_hz']) for r in rows)/count,
            noise_20hz_flank_asymmetry_db=sum(float(r['left_right_noise_db']) for r in rows)/count))
