import math,random
# Link figures (free space, 0 dBi ground and spacecraft antennas)
def fspl(f,d): return 32.45+20*math.log10(f)+20*math.log10(d)
print("range km | up FSPL | down FSPL | beacon 17dBm C/N0 (Fa 10/16 dB) | relayed 35W C/N0 | 5W C/N0 | relay out dBm(35W)")
G=109
for d,e in((710,'59 deg'),(1077,'31'),(1434,'20'),(1943,'10'),(2351,'5')):
    u=fspl(435.28,d);dn=fspl(145.92,d); r=[]
    for Fa in(10,16):
        N0=-174+Fa; r.append(17-dn-N0)
    out=lambda P:min(20,P-u+G); 
    # uplink noise 600 K at spacecraft input
    def cn(P,Fa):
        N0u=-198.6+10*math.log10(600); cu=P-u-N0u; cd=out(P)-dn-(-174+Fa); return -10*math.log10(10**(-cu/10)+10**(-cd/10))
    print(f"{d} ({e}) {u:.1f} {dn:.1f} {r[0]:.1f}/{r[1]:.1f}  {cn(45.44,10):.1f}/{cn(45.44,16):.1f}  {cn(37,10):.1f}/{cn(37,16):.1f}  {out(45.44):.1f}")
# noncoherent detection: K blocks of T s, square-law sum, M bins searched, Pfa total 1e-3, Pd 0.9
def gq(K,x): # P(Gamma(K)>x)
    s=0;t=math.exp(-x) if x<700 else 0
    lt=-x; 
    for k in range(K):
        s+=math.exp(-x+k*math.log(x)-math.lgamma(k+1))
    return s
def thr(K,p):
    a,b=K*1.0,K+60+20*math.sqrt(K)
    for _ in range(80):
        m=(a+b)/2
        if gq(K,m)>p:a=m
        else:b=m
    return a
def pd(K,x,lam): # noncentral: Poisson mixture, lam = total E/N0
    s=0
    for j in range(int(lam+12*math.sqrt(lam)+30)):
        s+=math.exp(-lam+j*math.log(lam)-math.lgamma(j+1))*gq(K+j,x)
        
    return s
def need(K,M,pf=1e-3,p=.9):
    x=thr(K,pf/M);a,b=.5,2000
    for _ in range(40):
        m=(a+b)/2
        if pd(K,x,m)<p:a=m
        else:b=m
    return 10*math.log10(a)
print("\nTotal E/N0 (dB) needed, Pfa 1e-3 over search, Pd 0.9; C/N0 = E/N0 - 10log(on-time)")
for name,K,T,B in(('one 0.5 s tone',1,.5,50e3),('one 2 s tone',1,2,50e3),('5 x 0.5 s visits',5,.5,50e3),('60 s as 0.5 s blocks',120,.5,50e3),('60 s as 2 s blocks',30,2,50e3),('60 s, +-500 Hz only',30,2,1e3)):
    M=B*T; e=need(K,int(M)); print(f"{name:24s} bins {int(M):6d} E/N0 {e:5.1f} dB  C/N0 on-state {e-10*math.log10(K*T):5.1f} dB-Hz  with 2/7 duty (long runs) {e-10*math.log10(K*T*2/7):5.1f}")
# coverage of a 2 s on / 5 s off relay by n visits of length d spaced by P
print("\nVisits needed so every phase of a 2 on/5 off cycle fully contains at least one visit; period uncertain 6.5-7.5 s")
def worst(d,n,P,cyc):
    w=1
    for i in range(700):
        ph=i/700*cyc
        if not any(((ph+k*P)%cyc)+d<=2*cyc/7 for k in range(n)): return False
    return True
for d in(.25,.5,1.0):
    best=None
    for n in range(2,40):
        ok=[P/20 for P in range(int(20*max(d,.3)),600) if all(worst(d,n,P/20,c) for c in(6.5,6.75,7,7.25,7.5))]
        if ok: best=(n,ok[:4]);break
    print(d,'s visits:',best,'on-air per frequency',best and best[0]*d,'s')
