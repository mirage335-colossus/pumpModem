import sys,time
sizes={l.split()[0][3:]:tuple(map(int,l.split()[1:])) for l in open('gray/sizes.txt')}
for l in open('obs.txt'):
    a=l.rstrip().split('\t'); i=a[0]
    if a[6]!='145910000' or i not in sizes: continue
    w,h=sizes[i]
    if not(700<w<900 and h>1400): continue
    d=open(f'gray/wf_{i}.rgb','rb').read()
    dark=lambda x,y:max(d[3*(y*w+x)],d[3*(y*w+x)+1],d[3*(y*w+x)+2])<30
    xs=[x for x in range(w) if sum(dark(x,y) for y in range(0,h,8))>h/8*.7]; x0=xs[0]+2;x1=[x for x in xs if x-xs[0]>300][0]-2
    ys=[y for y in range(h) if sum(dark(x,y) for x in range(x0,x1,8))>(x1-x0)/8*.8]; y0=ys[0]+2;y1=ys[-1]-2
    W=x1-x0;H=y1-y0;k=48/W;t0,t1=float(a[1]),float(a[2]);dt=(t1-t0)/H
    X=lambda f:int((f+24)/k)+x0
    L=lambda x,y:(lambda j:.299*d[j]+.587*d[j+1]+.114*d[j+2])(3*(y*w+x))
    n=max(1,round(4/dt)); A,B=X(-6),X(6); hits=[]
    S={}
    rows=[]
    for y in range(y1-1,y0-1,-1):
        r=[L(x,y) for x in range(A,B)];m=sorted(r)[len(r)//2];rows.append([max(-25,min(25,u-m)) for u in r])
    c=len(rows[0]);acc=[0]*c;allz=[]
    for t,r in enumerate(rows):
        for j in range(c):
            acc[j]+=r[j]-(rows[t-n][j] if t>=n else 0)
        if t>=n and t%max(1,n//4)==0: allz.append((t,acc[:]))
    vals=sorted(v for _,q in allz for v in q);m=vals[len(vals)//2];sg=(vals[int(.84*len(vals))]-m) or 1
    for t,q in allz:
        for j in range(X(-.5)-A,X(.5)-A+1):
            z=(q[j]-m)/sg
            if z>5: hits.append((t,j,z))
    out=[];last=-99
    for t,j,z in hits:
        if t-last>n: out.append([t,t,z,j])
        else:
            out[-1][1]=t
            if z>out[-1][2]:out[-1][2]=z;out[-1][3]=j
        last=t
    print(i,time.strftime('%m-%d %H:%M',time.gmtime(t0)),'bursts within +-0.5 kHz (z>5, 4 s sums):',[(time.strftime('%H:%M:%S',time.gmtime(t0+(s-n)*dt)),time.strftime('%H:%M:%S',time.gmtime(t0+e*dt)),round(z,1),round((j+A-x0+.5)*k-24,2)) for s,e,z,j in out if True][:9])
