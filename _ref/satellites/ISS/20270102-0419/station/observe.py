from pathlib import Path
import time, subprocess, datetime, threading, re
start,end,finish=1798864355,1798864377,1798864460
def boundary(t): return min(abs(t-start),abs(t-end))
def window():
    while time.time()<finish:
        now=time.time()
        stamp=datetime.datetime.fromtimestamp(now,datetime.timezone.utc).strftime('%H%M%S')
        title=subprocess.run(["xprop","-id","0x2400005","WM_NAME","_NET_WM_PID"],stdout=subprocess.PIPE,text=True,timeout=5)
        if 'Data Pump' not in title.stdout or '1590660' not in title.stdout: print('Stopped observing window',stamp,title.stdout[:130],flush=True);return
        subprocess.run(['import','-silent','-window','0x2400005',stamp+'.png'],timeout=10)
        print(stamp,flush=True)
        time.sleep(1.3 if boundary(now)<19 else (min(24,boundary(now)-15)))
threading.Thread(target=window,daemon=True).start()
path=Path('/proc/asound/CODEC/pcm0p/sub0')
fields=['state','owner_pid','hw_ptr','appl_ptr','delay','avail','avail_max','trigger_time']
last=0
with open('alsa.tsv','x',buffering=1) as f:
    print('unix_s','mono_s',*fields,'pcm_left',sep='\t',file=f)
    while time.time()<finish:
        now=time.time()
        stamp=time.monotonic()
        status=(path/'status').read_text().strip()
        row={k.strip():v.strip() for k,v in (a.split(':',1) for a in status.splitlines() if ':' in a)}
        if not row: row['state']=status
        if 'hw_ptr' in row and not Path('playback-params.txt').exists():
            Path('playback-params.txt').write_text(str(now)+'\n'+status+'\n'+(path/'hw_params').read_text()+'\n'+(path/'sw_params').read_text())
        left=''
        if now-last>=1:
            s=subprocess.run(['amixer','-c','CODEC','get','PCM'],stdout=subprocess.PIPE,text=True,timeout=3).stdout
            left=next((line.strip().split('Playback ')[-1] for line in s.splitlines() if 'Front Left: Playback ' in line),'')
            last=now
        print('%.6f'%now,'%.6f'%stamp,*(row.get(k,'') for k in fields),left,file=f,sep='\t')
        time.sleep(.055 if boundary(now)<15 else .7)
