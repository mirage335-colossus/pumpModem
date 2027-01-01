import ctypes as c, sys, time,subprocess, os
assert os.environ['DISPLAY']==':4173'
x=c.CDLL("libX11.so.6"); t=c.CDLL('libXtst.so.6'); x.XOpenDisplay.restype=c.c_void_p
d=c.c_void_p(x.XOpenDisplay(None)); assert d.value
for a in sys.argv[1:]:
 if a.startswith('k'):
  key=x.XKeysymToKeycode(d,x.XStringToKeysym(a[1:].encode()))
  t.XTestFakeKeyEvent(d,key,1,0); t.XTestFakeKeyEvent(d,key,0,0)
 elif a.startswith('s'):time.sleep(float(a[1:]))
 else:
  i,j=map(int,a.split(','));t.XTestFakeMotionEvent(d,0,i,j,0);x.XFlush(d);time.sleep(.04)
  t.XTestFakeButtonEvent(d,1,1,0);t.XTestFakeButtonEvent(d,1,0,0)
 x.XFlush(d);time.sleep(.14)
time.sleep(.22)
subprocess.run(['import','-window','root','-resize','1280x','rx.png'])
