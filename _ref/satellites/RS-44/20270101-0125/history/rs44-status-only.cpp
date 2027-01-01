#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <initializer_list>
int main(int n,char **v){
 Display*d=XOpenDisplay(nullptr);if(!d||n!=2)return 2;Window w=0x2400005,root=DefaultRootWindow(d),child;char *name=nullptr;
 if(!XFetchName(d,w,&name)||strcmp(name,"Data Pump")!=0)return 3;
 XWindowAttributes a{};if(!XGetWindowAttributes(d,w,&a)||a.map_state!=IsViewable||a.width!=1920||a.height!=1000)return 4;
 Atom type;int format;unsigned long nitems,after;unsigned char*pid=nullptr;
 if(XGetWindowProperty(d,w,XInternAtom(d,"_NET_WM_PID",False),0,1,False,XA_CARDINAL,&type,&format,&nitems,&after,&pid)!=Success||nitems!=1||!pid||*(unsigned long*)pid!=2551181)return 5;
 int count=atoi(v[1]);if(!count||abs(count)>14)return 6;
 int rx,ry;XTranslateCoordinates(d,w,root,1620,739,&rx,&ry,&child);
 for(int k=0;k<abs(count);++k)for(int type:{ButtonPress,ButtonRelease}){
 XEvent e{};auto& b=e.xbutton;b.type=type;b.display=d;b.window=w;b.root=root;b.x=1620;b.y=739;b.x_root=rx;b.y_root=ry;
 b.button=count>0?Button5:Button4;b.same_screen=True;b.state=0;
 XSendEvent(d,w,False,type==ButtonPress?ButtonPressMask:ButtonReleaseMask,&e);XSync(d,False);usleep(40000);}
 XCloseDisplay(d);
}
