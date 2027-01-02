#!/usr/bin/env python3
"""Audit AO-73 Texas web packet timing. No audio processing or timing correction."""
import argparse
from datetime import datetime, timezone
from pathlib import Path
from statistics import median

def iso(t):
    return datetime.fromtimestamp(t,timezone.utc).isoformat(timespec='milliseconds').replace('+00:00','Z')

def quant(a,p):
    return sorted(a)[int(p*len(a))]

def sample_count(n,pcm):
    if pcm:
        if n%2: raise ValueError('partial PCM sample')
        return n//2
    blocks,r=divmod(n,1009)
    return 2*(blocks*1001+max(0,r-8))

def source_paths(path):
    choices=[]
    for suffix in ('.s16','.adpcm'):
        source=path.with_suffix(suffix)
        files=[source] if source.exists() else sorted(source.parent.glob(source.name+'.[0-9][0-9]'))
        if files:
            choices.append((source,files))
    if len(choices)!=1:
        raise ValueError(f'expected one raw stream for {path}')
    return choices[0]

def check_adpcm(files):
    # Mirror just the frame-header validity checks in tests/matrix_field_capture.hpp.
    carry=b''
    for file in files:
        with file.open('rb') as handle:
            while data:=handle.read(1009*256):
                data=carry+data
                size=len(data)//1009*1009
                for pos in range(0,size,1009):
                    if data[pos:pos+4]!=b'SYNC' or data[pos+4]>88:
                        raise ValueError(f'bad ADPCM frame in {file}')
                carry=data[size:]
    if len(carry)>=8 and (carry[:4]!=b'SYNC' or carry[4]>88):
        raise ValueError(f'bad final ADPCM frame in {files[-1]}')

def clock_fit(intervals):
    # Fastest decile per 30 s. This includes packet latency and recording host slew.
    centers=[(median(t for t,o in bucket),quant([o for t,o in bucket],.1))
             for bucket in intervals.values() if len(bucket)>=300]
    if len(centers)<2: return len(centers),'NA'
    x=sum(c[0] for c in centers)/len(centers)
    y=sum(c[1] for c in centers)/len(centers)
    return len(centers),'%.2f'%(1.e6*sum((a-x)*(b-y) for a,b in centers)/sum((a-x)**2 for a,b in centers))

def report(path,complete,start,end,show_windows):
    source,files=source_paths(path)
    pcm=source.suffix=='.s16'
    lag=.100 if path.stem.startswith('AO73FW') else .170
    data=path.read_bytes()
    if not complete: data=data[:data.rfind(b'\n')+1]
    arrivals=[]; orig=[]; seconds=[]; gaps=[]; tx_gaps=[]; intervals={}; tx_intervals={}; cursor=0
    for row in data.splitlines():
        ms,n,hz=map(int,row.split(b'\t'))
        if hz!=145947000 or n<=cursor: raise ValueError(f'bad cursor or dial in {path}: {row}')
        t=ms*.001; elapsed=sample_count(n,pcm)/48000; residual=t-elapsed
        if arrivals:
            delta=ms-arrivals[-1]
            if delta<0: raise ValueError(f'backwards packet time in {path}: {row}')
            gaps.append(delta)
            if ms>=1000*start and arrivals[-1]<=1000*end: tx_gaps.append(delta)
        intervals.setdefault(int(elapsed//30),[]).append((elapsed,residual))
        if start<=t<end: tx_intervals.setdefault(int((t-start)//30),[]).append((elapsed,residual))
        arrivals.append(ms);orig.append(residual);seconds.append(elapsed);cursor=n
    size=sum(f.stat().st_size for f in files)
    if size<cursor or (complete and size!=cursor): raise ValueError('unmatched final cursor')
    if not pcm: check_adpcm(files)
    if not orig: return
    p01=quant(orig,.01); t0=p01-lag; t1=t0+seconds[-1]
    if show_windows:
        aligned={}
        for ms,residual in zip(arrivals,orig):
            aligned.setdefault(ms//15000*15,[]).append(residual)
        for t,values in aligned.items():
            p10=quant(values,.10)
            print(source.name,iso(t),len(values),int(arrivals[0]<=t*1000 and arrivals[-1]>=(t+15)*1000),
                  f'{p10:.6f}',f'{(p10-p01)*1000:.3f}',f'{(quant(values,.90)-p10)*1000:.3f}',sep='\t')
        return
    windows,drift=clock_fit(intervals)
    tx_windows,tx_drift=clock_fit(tx_intervals)
    print(source.name,len(arrivals),cursor,iso(arrivals[0]/1000),iso(arrivals[-1]/1000),
          max(gaps,default=0),max(tx_gaps,default='NA'),f'{p01:.6f}',f'{(quant(orig,.99)-p01):.6f}',
          f'{lag:.3f}',f'{t0:.6f}',iso(t0),iso(t1),f'{seconds[-1]:.6f}',windows,drift,
          int(t0<=start and t1>=end),f'{start-t0:.3f}',f'{t1-end:.3f}',tx_windows,tx_drift,sep='\t')

if __name__=='__main__':
    arg=argparse.ArgumentParser()
    arg.add_argument('--partial',action='store_true')
    arg.add_argument('--windows',action='store_true',help='show 15 s windows aligned by packet arrival UTC')
    arg.add_argument('--start',type=float,default=1798887088.128)
    arg.add_argument('--end',type=float,default=1798887374.848)
    opt=arg.parse_args()
    if opt.windows:
        print('audio','start_utc','packets','full_window','p10_unix_s','p10_minus_session_p01_ms',
              'p90_minus_p10_ms',sep='\t')
    else:
        print('audio','packets','bytes','first_arrival_utc','last_arrival_utc','max_gap_ms','tx_max_gap_ms',
              'p01_unix_s','p99_minus_p01_s','assumed_delay_s','estimated_start_unix_s','estimated_start_utc',
              'estimated_end_utc','duration_s','clock_windows','arrival_minus_audio_ppm','covers_tx_bracket',
              'pre_tx_s','post_tx_s','tx_clock_windows','tx_arrival_minus_audio_ppm',sep='\t')
    for path in sorted(Path(__file__).resolve().parent.glob('AO73*.tsv')):
        report(path,not opt.partial,opt.start,opt.end,opt.windows)
