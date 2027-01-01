import os, sys, time
source=sys.argv[1]
start=float(sys.argv[2])
with open(source,'rb') as f:
    while time.time()<start-0.2: time.sleep(.01)
    with open('replay.pcm','wb',buffering=0) as out:
        i=0
        while block:=f.read(4800):
            if len(block)!=4800: break
            i+=len(block)
            target=start+i/96000
            delay=target-time.time()
            if delay>0: time.sleep(delay)
            n=out.write(block)
            if n!=len(block): raise RuntimeError(f'short FIFO write {n}/{len(block)}')
            if i%960000==4800: print(f'{i} bytes at {time.time():.6f}, lag={time.time()-target:.3f}s',flush=True)
        print(f'fed {i} bytes',flush=True)
        time.sleep(60)
