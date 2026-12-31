import time,os
t0=1798715515
with open("receiver.s16","rb") as f:
 while time.time()<t0-0.2:time.sleep(.025)
 with open("replay.pcm","wb",buffering=0) as send:
  print('open',time.time(),flush=True)
  i=0
  while data:=f.read(4800):
   if len(data)!=4800:break
   i+=len(data)
   delta=t0+i/96000+(15 if i>27840000 else 0)-time.time()
   if delta>0:time.sleep(delta)
   if i%960000==4800:print(i,time.time()-t0-i/96000-(15 if i>27840000 else 0),flush=True)
   if send.write(data)!=len(data):raise RuntimeError('incomplete')
  print('fed complete blocks',i,time.time(),flush=True)
  time.sleep(45)
