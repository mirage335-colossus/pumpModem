import ctypes as c
import os
import re
import subprocess
import sys
import time

assert re.fullmatch(r':[0-9]+', os.environ['DISPLAY'])
x = c.CDLL('libX11.so.6')
t = c.CDLL('libXtst.so.6')
x.XOpenDisplay.restype = c.c_void_p
d = c.c_void_p(x.XOpenDisplay(None))
assert d.value
for a in sys.argv[1:]:
    if a.startswith('key:'):
        key = x.XKeysymToKeycode(d, x.XStringToKeysym(a[4:].encode()))
        t.XTestFakeKeyEvent(d, key, 1, 0)
        t.XTestFakeKeyEvent(d, key, 0, 0)
    elif a.startswith('type:'):
        for ch in a[5:]:
            keysym = {'/':'slash', '-':'minus', '_':'underscore', '.':'period', ' ':'space'}.get(ch,ch)
            key = x.XKeysymToKeycode(d, x.XStringToKeysym(keysym.encode()))
            shift = ch.isupper() or ch == '_'
            shift_key = x.XKeysymToKeycode(d, x.XStringToKeysym(b'Shift_L'))
            if shift: t.XTestFakeKeyEvent(d, shift_key, 1, 0)
            t.XTestFakeKeyEvent(d, key, 1, 0)
            t.XTestFakeKeyEvent(d, key, 0, 0)
            if shift: t.XTestFakeKeyEvent(d, shift_key, 0, 0)
    elif a.startswith('sleep:'):
        time.sleep(float(a[6:]))
    elif a.startswith('shot:'):
        subprocess.run(['import','-window','root',a[5:]], check=True)
    else:
        i,j = map(int,a.split(','))
        t.XTestFakeMotionEvent(d,0,i,j,0)
        x.XFlush(d)
        time.sleep(.04)
        t.XTestFakeButtonEvent(d,1,1,0)
        t.XTestFakeButtonEvent(d,1,0,0)
    x.XFlush(d)
    time.sleep(.15)
