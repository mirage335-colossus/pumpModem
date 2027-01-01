import time,os
t0=1798767070
with open("../interference/static-notch.wav","rb") as f:
 f.seek(44)
 while time.time()<t0-0.2:time.sleep(.025)
 with open("replay.pcm","wb",buffering=0) as send:
  print('open',time.time(),flush=True)
  i=0
  while data:=f.read(4800):
   if len(data)!=4800:break
   i+=len(data)
   delta=t0+i/96000-time.time()
   if delta>0:time.sleep(delta)
   if i==192000: time.sleep(0.25)  # pre-roll only, allow ALSA timestamp fallback before DATA
   if i%960000==4800:print(i,time.time()-t0-i/96000,flush=True)
   if send.write(data)!=len(data):raise RuntimeError('incomplete')
  print('fed complete blocks',i,time.time(),flush=True)
  time.sleep(160)
