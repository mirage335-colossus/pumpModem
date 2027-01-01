import ctypes as c, sys
from pathlib import Path
r=c.CDLL('librsvg-2.so.2')
def fn(n,ret,*args):
 f=getattr(r,n);f.restype=ret;f.argtypes=args;return f
ptr=c.c_void_p; char=c.c_char_p
src=Path(sys.argv[1])
h=fn('rsvg_handle_new_from_file',ptr,char,ptr)(bytes(src),None)
assert h
pix=fn('rsvg_handle_get_pixbuf',ptr,ptr)(h)
assert pix
assert fn('gdk_pixbuf_save',c.c_int,ptr,char,char,ptr,ptr)(pix,bytes(src.with_suffix('.png')),b'png',None,None)
