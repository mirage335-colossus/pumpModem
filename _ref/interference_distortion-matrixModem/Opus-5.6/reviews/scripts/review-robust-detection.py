#!/usr/bin/env python3
"""Theoretical reference values for review-robust-detection.md.

Standard library only: python3 -I review-robust-detection.py
All values are THEORETICAL (derived or simulated from the stated model); none is
a measurement of the modem.

Model.  One cell = energy x of one complex transform bin, clean noise mean 1, so
x ~ Exp(1).  A fraction eps of cells also holds interference of interferer-to-
noise ratio rho:  "noise" type: x ~ Exp(mean 1+rho);  "tone" type: noncentral,
f(x) = exp(-x-rho) I0(2 sqrt(rho x)).  A weak wanted tone of per-cell signal-to-
noise ratio lam and random phase changes any circular density by
   f(x|lam) = f(x) + lam * d/dx( x f'(x) ) + O(lam^2).
For a score g summed over N cells:  slope m = d/dlam E g,  variance V = Var g,
efficacy = m^2/V,  required lam ~ 1/sqrt(N * efficacy), so
   loss in dB of signal power = 5 log10(efficacy_ref / efficacy).
Reference: x itself in clean noise, efficacy 1.
"""
import math, random

def dB5(e): return abs(-5*math.log10(e)) if e > 0 else float('inf')

def i0e(z):  # exp(-z) I0(z)
    if z < 20:
        s = t = 1.0; k = 1; q = z*z/4
        while t > 1e-17*s:
            t *= q/(k*k); s += t; k += 1
        return s*math.exp(-z)
    s = t = 1.0
    for k in range(1, 14):
        t *= (2*k-1)**2/(8*z*k); s += t
    return s/math.sqrt(2*math.pi*z)

def f_tone(x, r): return math.exp(-(math.sqrt(x)-math.sqrt(r))**2)*i0e(2*math.sqrt(r*x))

class Mix:
    """Mixed cell density tabulated on t = sqrt(x)."""
    def __init__(s, eps, rho, kind):
        s.eps, s.rho, s.kind = eps, rho, kind
        V = 1+rho
        tmax = max(7.5, math.sqrt(rho)+7) if kind == 'tone' else math.sqrt(36*V)
        s.h = h = 0.004; n = int(tmax/h)+1
        s.t = [(i+0.5)*h for i in range(n)]
        s.x = [t*t for t in s.t]
        s.f = [s.pdf(x) for x in s.x]
        s.w = [fi*2*t*h for fi, t in zip(s.f, s.t)]
        c = 0; s.F = []
        for w in s.w: s.F.append(c+w/2); c += w
        s.mass = c
    def pdf(s, x):
        g = f_tone(x, s.rho) if s.kind == 'tone' else math.exp(-x/(1+s.rho))/(1+s.rho)
        return (1-s.eps)*math.exp(-x)+s.eps*g
    def dpdf(s, x):
        d = 1e-4*max(x, 1e-2); return (s.pdf(x+d)-s.pdf(x-d))/(2*d)
    def cdf(s, c):
        i = min(int(math.sqrt(c)/s.h), len(s.F)-1); return s.F[i]+s.f[i]*(c-s.x[i])
    def var(s, g):
        m = sum(w*g(x) for w, x in zip(s.w, s.x)); return sum(w*(g(x)-m)**2 for w, x in zip(s.w, s.x))
    # efficacies ------------------------------------------------------------
    def linear(s):
        e, r = s.eps, s.rho
        v = 1+2*e*r+(2*e-e*e)*r*r if s.kind == 'noise' else 1+2*e*r+e*(1-e)*r*r
        return 1/v
    def clip(s, c):
        m = s.cdf(c)-c*s.pdf(c); return m*m/s.var(lambda x: min(x, c))
    def blank(s, c, b=1.0):
        m = s.cdf(c)-c*s.pdf(c)-(b-c)*c*s.dpdf(c)
        return m*m/s.var(lambda x: x if x < c else b)
    def bit(s, c):
        m = -c*s.dpdf(c); p = 1-s.cdf(c); return m*m/(p*(1-p))
    def log(s):
        m = s.pdf(1e-12); return m*m/s.var(math.log)
    def rank(s):
        m = 0.5*sum(w*f for w, f in zip(s.w, s.f)); return 12*m*m
    def lo(s):  # locally optimum, density known
        e, r = s.eps, s.rho; tot = 0
        for x, f, w in zip(s.x, s.f, s.w):
            if s.kind == 'noise':
                V = 1+r; q = (1-e)*(x-1)*math.exp(-x)+e*(x/V-1)/V**2*math.exp(-x/V)
            else:
                d = 0.02*max(math.sqrt(x), 0.05)
                if x < 2*d: d = x/2.5
                p = lambda y: y*(f_tone(y+d/2, r)-f_tone(max(y-d/2, 0), r))/d
                q = (1-e)*(x-1)*math.exp(-x)+e*(p(x+d/2)-p(x-d/2))/d
            if f > 1e-300: tot += w*(q/f)**2
        return tot
    def known(s):  # state of every cell known, optimum weights
        e, r = s.eps, s.rho
        return (1-e)+e/((1+r)**2 if s.kind == 'noise' else (1+2*r))

def best(fn, cs):
    v = [(fn(c), c) for c in cs]; return max(v)

print("A. CLEAN Gaussian noise: efficiency of a score relative to the energy sum")
print("   (energy sum = locally optimum, efficiency 1). loss = 5log10(1/eff).")
def clean(name, eff): print(f"   {name:46s} eff {eff:6.4f}  loss {dB5(eff):5.2f} dB")
for c in (0.5, 1, 1.5, 2, 3, 4, 5, 6, 8):
    E = math.exp(-c); clean(f"clip each cell at {c:g} x mean noise", (1-(1+c)*E)**2/(1-2*c*E-E*E))
def bl(c, b):
    E = math.exp(-c); m = 1-E-c*E+(b-c)*c*E
    mu = 1-E*(1+c)+b*E; m2 = 2-E*(c*c+2*c+2)+b*b*E
    return m*m/(m2-mu*mu)
for c in (3, 4, 5, 6, 8): clean(f"blank above {c:g} (replace by the mean, 1)", bl(c, 1.0))
c = max((c/1000 for c in range(500, 3000)), key=lambda c: c*c/(math.exp(c)-1))
clean(f"1-bit threshold at best level {c:.2f}", c*c/(math.exp(c)-1))
clean("log energy (product combining)", 6/math.pi**2)
clean("envelope (square root of energy)", (math.sqrt(math.pi)/4)**2/(1-math.pi/4))
clean("rank (Mann-Whitney), large reference", 0.75)
clean("rank squared", (2*(1/4-1/9))**2/(1/5-1/9))
clean("Savage (exponential) scores", 1.0)
# normal scores: g = Phi^-1(F); slope = E[x g'(x)] = int x e^-x e^-x/phi(g) dx
def Phi(z): return 0.5*math.erfc(-z/math.sqrt(2))
m = 0; h = 0.001; z = -8
while z < 8:
    q = 0.5*math.erfc(z/math.sqrt(2)); m += -math.log(q)*q*h; z += h
clean("normal scores", m*m)
for M in (16, 32, 64): clean(f"self-normalised x/sum over M={M} cells", (M-1)/(M+1))
clean("row-centred energy only, M=32 (own mean removed)", 1-1/32)

print("\nA2. Same scores after K looks are summed inside a tone (x ~ Gamma(K))")
print("   clip at mean + z standard deviations of the K-look sum")
def gammaeff(K, g):
    h = 0.002*max(1, math.sqrt(K)/2); n = int((K+14*math.sqrt(K)+30)/h); m = v = mu = 0; pts = []
    for i in range(n):
        x = (i+.5)*h; w = math.exp((K-1)*math.log(x)-x-math.lgamma(K))*h; pts.append((x, w))
    mu = sum(w*g(x) for x, w in pts); cov = sum(w*g(x)*(x-K) for x, w in pts); v = sum(w*(g(x)-mu)**2 for x, w in pts)
    return cov*cov/(v*K)
for K in (1, 2, 4, 8, 16):
    r = [dB5(gammaeff(K, lambda x, c=K+z*math.sqrt(K): min(x, c))) for z in (1, 2, 3, 4)]
    print(f"   K={K:2d}  z=1,2,3,4: "+"  ".join(f"{a:4.2f}" for a in r)+f" dB   log: {dB5(gammaeff(K, math.log)):.2f} dB")

print("\nA3. Pre-transform (time-sample) limiter, complex Gaussian noise, weak signal")
print("   Huber limiter, Borio-Li-Closas 2018 eq. (24); T in units of per-quadrature sigma")
for T in (0.01, 0.5, 1, 1.345, 2, 3):
    E = math.exp(-T*T/2); L = (1-E+T*math.sqrt(math.pi/8)*math.erfc(T/math.sqrt(2)))**2/(1-E)
    print(f"   T={T:5.3f}: SNR factor {L:.4f} = {10*math.log10(L):6.2f} dB")

print("\nB. Loss in dB (signal power) against clean energy sum, large-N (Gaussian) limit")
print("   linear = plain sum; clip*/blank* = best threshold for that row; clip3 = fixed 3;")
print("   known = cell state known, its energy weighted by slope/variance; LO = locally optimum,")
print("   density known (for a steady tone of known level LO also uses the ring x ~ rho, so it can beat known).")
print("   Threshold grid ends at c = 9.8; entries marked (9.8) are at that limit.")
eps_list = (1/64, 4/64, 16/64)
for kind in ('tone', 'noise'):
    print(f"  interferer type: {kind}")
    print("   eps    INR  linear  clip3  clip*(c)     blank*(c)    1bit*  log    rank   LO     known")
    for eps in eps_list:
        for idb in (0, 5, 10, 15, 20, 25, 30, 40):
            m = Mix(eps, 10**(idb/10), kind)
            cs = [0.6+0.2*i for i in range(48)]
            a, ca = best(m.clip, cs[::2]); b, cb = best(m.blank, cs[2::2]); q, cq = best(m.bit, cs[2:20:2])
            print(f"   {eps:.3f} {idb:4d} {dB5(m.linear()):7.2f} {dB5(m.clip(3)):6.2f} {dB5(a):6.2f} ({ca:3.1f}) {dB5(b):6.2f} ({cb:3.1f}) {dB5(q):6.2f} {dB5(m.log()):6.2f} {dB5(m.rank()):6.2f} {dB5(m.lo()):6.2f} {dB5(m.known()):6.2f}")

print("\nC. Worst duty at fixed AVERAGE interference power P = eps*rho (noise type).")
print("   Loss in dB against clean; full-band Gaussian interference loses 10log10(1+P).")
for P in (0.1, 1, 10):
    print(f"   P={P:g}: full band {10*math.log10(1+P):.2f} dB")
    for eps in (1, 1/2, 1/4, 1/8, 1/16, 1/64, 1/256):
        m = Mix(eps, P/eps, 'noise')
        a, ca = best(m.clip, [0.6+0.4*i for i in range(60)])
        print(f"      eps={eps:7.4f} linear {dB5(m.linear()):6.2f}  clip3 {dB5(m.clip(3)):5.2f}  clip* {dB5(a):5.2f} (c={ca:4.1f})  rank {dB5(m.rank()):5.2f}  known {dB5(m.known()):5.2f}")

print("\nD. Finite word: N cells, steady tone in 1 of M=64 positions, false alarm 1e-6,")
print("   50% detection. Exact mixture over the number of hits + Lugannani-Rice tail.")
def Q(z): return 0.5*math.erfc(z/math.sqrt(2))
def lr_tail(t, N, D):  # P(S>t), S = noncentral gamma, N cells, total noncentrality D
    mean, var = N+D, N+2*D
    if abs(t-mean) < 1e-6*mean: t = mean*(1+1e-6)
    lo, hi = -50.0, 1-1e-12
    for _ in range(200):
        s = (lo+hi)/2
        if N/(1-s)+D/(1-s)**2 > t: hi = s
        else: lo = s
    K = -N*math.log(1-s)+D*s/(1-s); K2 = N/(1-s)**2+2*D/(1-s)**3
    r = math.copysign(math.sqrt(max(2*(s*t-K), 0)), s); u = s*math.sqrt(K2)
    if abs(r) < 1e-4: return Q((t-mean)/math.sqrt(var))
    return Q(r)+math.exp(-r*r/2)/math.sqrt(2*math.pi)*(1/u-1/r)
def binom(N, p): return [math.exp(math.lgamma(N+1)-math.lgamma(k+1)-math.lgamma(N-k+1)+k*math.log(p)+(N-k)*math.log(1-p)) for k in range(min(N, 80)+1)]
def tail(t, N, p, rho, extra=0.0):
    return sum(w*lr_tail(t, N, k*rho+extra) for k, w in enumerate(binom(N, p)) if w > 1e-13)
def bis(fn, lo, hi):
    for _ in range(70):
        mid = (lo+hi)/2
        if fn(mid): lo = mid
        else: hi = mid
    return (lo+hi)/2
for N in (40, 160, 640):
    t0 = bis(lambda t: lr_tail(t, N, 0) > 1e-6, N, 10*N+100)
    l0 = bis(lambda l: lr_tail(t0, N, N*l) < .5, 0, 50)
    print(f"   N={N}: clean per-tone SNR needed {10*math.log10(l0):.2f} dB")
    for idb in (10, 20, 25, 30, 40):
        rho = 10**(idb/10)
        t = bis(lambda t: tail(t, N, 1/64, rho) > 1e-6, N, N*(10+rho))
        l = bis(lambda l: tail(t, N, 1/64, rho, N*l) < .5, 0, 100+rho*2)
        v = 1+2*rho/64+(1/64)*(63/64)*rho**2
        print(f"      INR {idb:2d} dB: needed {10*math.log10(l):6.2f} dB, loss {10*math.log10(l/l0):6.2f} dB; large-N formula {5*math.log10(v):6.2f} dB; mean hits {N/64:.1f}")

print("\nD2. Same word with each cell clipped at c (exact convolution by FFT)")
def fft(a, inv=False):
    n = len(a); j = 0; a = a[:]
    for i in range(1, n):
        b = n >> 1
        while j & b: j ^= b; b >>= 1
        j |= b
        if i < j: a[i], a[j] = a[j], a[i]
    L = 2
    while L <= n:
        ang = 2*math.pi/L*(1 if inv else -1); H = L//2
        ws = [complex(math.cos(ang*k), math.sin(ang*k)) for k in range(H)]
        for i in range(0, n, L):
            for k in range(H):
                u = a[i+k]; v = a[i+k+H]*ws[k]; a[i+k] = u+v; a[i+k+H] = u-v
        L <<= 1
    return [x/n for x in a] if inv else a
def cell_cdf(x, rho):  # noncentral energy cdf
    if x <= 0: return 0.0
    if rho == 0: return 1-math.exp(-x)
    if rho > 60 and x < 12: return 0.0
    n = max(20, int(x/0.01)); h = x/n
    return h*sum(f_tone((i+.5)*h, rho) for i in range(n))
def clipped_pmf(c, d, lam, eps, rho):
    # signal cell: with prob 1-eps clean+lam; eps: interferer (signal ignored there: clipped)
    n = int(round(c/d)); q = []; prev = 0
    for i in range(n):
        F = (1-eps)*cell_cdf((i+.5)*d, lam)+eps*cell_cdf((i+.5)*d, rho); q.append(F-prev); prev = F
    q.append(1-prev); return q
def nfold(p, N, size):
    a = fft([complex(x) for x in p]+[0j]*(size-len(p))); b = []
    for z in a:
        r = 1+0j; e = N; w = z
        while e:
            if e & 1: r *= w
            w *= w; e >>= 1
        b.append(r)
    return [z.real for z in fft(b, True)]
def quant(p, q):
    s = 0
    for i in range(len(p)-1, -1, -1):
        s += p[i]
        if s > q: return i+1
def sf(p, i): return sum(p[i:])
N = 160
for c in (2.0, 3.0, 4.0):
    d = 0.05; size = 1 << 14
    out = []
    for eps, rho in ((0, 0), (1/64, 316.2), (4/64, 316.2)):
        i = quant(nfold(clipped_pmf(c, d, 0, eps, rho), N, size), 1e-6)
        lo, hi = 0.05, 4.0
        for _ in range(9):
            mid = math.sqrt(lo*hi)
            if sf(nfold(clipped_pmf(c, d, mid, eps, rho), N, size), i) < .5: lo = mid
            else: hi = mid
        out.append(10*math.log10(math.sqrt(lo*hi)))
    print(f"   N={N}, clip {c:g}: needed {out[0]:6.2f} dB clean; {out[1]:6.2f} dB with 25 dB tone in 1/64; {out[2]:6.2f} dB in 4/64")

print("\nE. Row scaling with one interferer in a row of M cells (row centred on its own")
print("   mean, divided by its own standard deviation).  std of a QUIET cell after scaling,")
print("   largest value the interfered cell can take, and loss if the scores are then")
print("   rounded to a step (illustrative steps, not the modem's formats).")
def round_loss(M, rho, step, off):
    sd = math.sqrt(1+2*rho/M+rho*rho*(M-1)/M**2); mu = 1+rho/M
    lo = int(math.floor(-mu/(step*sd)))-2; cs = []; j = lo
    while len(cs) < 6000:
        c = mu+(j+off)*step*sd; j += 1
        if c > 60: break
        if c > 0: cs.append(c)
    if not cs: return 99.0
    m = sum(c*math.exp(-c) for c in cs); g1 = sum(math.exp(-c) for c in cs)
    g2 = sum((2*k+1)*math.exp(-c) for k, c in enumerate(cs)); v = g2-g1*g1
    return min(99.0, dB5(m*m/v)) if v > 0 and m > 0 else 99.0
print("   Each entry: smallest..largest loss in dB over 16 positions of the rounding boundary")
print("   (99 = nothing left).  M cells per row, one steady tone of the given INR in the row.")
print("   M   INR   quiet std  max |z|  " + "".join(f"{'step '+n:>14s}" for n in ("1/16", "1/8", "1/4", "1/2", "1")))
for M in (32, 64):
    for idb in (-99, 10, 15, 20, 25, 30, 40):
        rho = 10**(idb/10); sd = math.sqrt(1+2*rho/M+rho*rho*(M-1)/M**2); r = ""
        for st in (1/16, 1/8, 1/4, 1/2, 1):
            v = [round_loss(M, rho, st, (i+.5)/16) for i in range(16)]; r += f"{f'{min(v):.2f}..{max(v):.2f}':>14s}"
        print(f"   {M:2d} {('none' if idb < 0 else idb)!s:>5}   {1/sd:7.4f}   {math.sqrt(M-1):5.2f}   "+r)

print("\nF. Constant false-alarm rate threshold losses, exponential cells, single test, Pfa 1e-6")
print("   ADT = E(T Z); loss = 10log10(ADT / 13.816).  Formulas: CA Pfa=(1+T/N)^-N;")
print("   OS Pfa = prod_{i<k}(N-i)/(N-i+T).  J = strong interferers in the N reference cells.")
def os_pfa(N, k, T):
    p = 1.0
    for i in range(k): p *= (N-i)/(N-i+T)
    return p
def os_mean(N, k): return sum(1/(N-i) for i in range(k))
ideal = math.log(1e6)
for N in (8, 16, 24, 32, 64):
    Tca = N*(1e6**(1/N)-1); k = round(0.75*N); Tos = bis(lambda T: os_pfa(N, k, T) > 1e-6, 0, 1e7)
    s = f"   N={N:2d}: CA loss {10*math.log10(Tca/ideal):5.2f} dB; OS k={k:2d} loss {10*math.log10(Tos*os_mean(N, k)/ideal):5.2f} dB"
    for J in (1, 2, 4):
        if k <= N-J: s += f"; OS J={J}: {10*math.log10(Tos*os_mean(N-J, k)/ideal):5.2f}"
    s += f"; CA with one 20 dB interferer {10*math.log10(Tca*(1+100/N)/ideal):5.2f}"
    print(s)
print("   Noise normalisation of each summed cell by a mean of K clean reference cells")
print("   (errors independent between cells): efficiency (K-2)/K")
for K in (4, 8, 16, 32, 64, 128): print(f"      K={K:3d}: {dB5((K-2)/K):.2f} dB")

print("\nG. Noise-uncertainty wall of an absolute energy test, Tandra (2.8): rho - 1/rho")
for x in (0.01, 0.1, 0.5, 1, 2, 3):
    r = 10**(x/10); print(f"   +-{x:g} dB: wall {10*math.log10(r-1/r):6.2f} dB")
print("   Keyed contrast test, unknown position-to-position level spread delta (rms, dB): variance 1+2d^2, no wall")
for x in (0.5, 1, 2, 3):
    d = x*math.log(10)/10; print(f"   {x:g} dB rms: loss {5*math.log10(1+2*d*d):.2f} dB (first order in d)")

print("\nH. Monte Carlo check of table B (tone, eps 1/64, 25 dB), 160 cells, seed 1, 8000 words")
rng = random.Random(1); N = 160; rho = 10**2.5; T = 8000
def cell(l, hit):
    a = complex(rng.gauss(0, math.sqrt(.5)), rng.gauss(0, math.sqrt(.5)))
    if l: p = rng.random()*2*math.pi; a += math.sqrt(l)*complex(math.cos(p), math.sin(p))
    if hit: p = rng.random()*2*math.pi; a += math.sqrt(rho)*complex(math.cos(p), math.sin(p))
    return abs(a)**2
for nm, g, lam, th in (("linear", lambda x: x, 2.0, 15.95), ("clip 3", lambda x: min(x, 3), .2, .42), ("log", lambda x: math.log(x+1e-12), .2, 1.82)):
    r = []
    for l in (0, lam):
        v = [sum(g(cell(l, rng.random() < 1/64)) for _ in range(N)) for _ in range(T)]
        mu = sum(v)/T; r.append((mu, sum((a-mu)**2 for a in v)/T))
    d = (r[1][0]-r[0][0])/math.sqrt(r[0][1])/math.sqrt(N)/lam; se = math.sqrt(2/T)/math.sqrt(N)/lam
    print(f"   {nm:7s}: loss {-10*math.log10(d):6.2f} dB (statistical error about {4.34*se/d:.2f} dB, test tone {10*math.log10(lam):.0f} dB) against {th:.2f} dB in table B")

print("\nI. Exact keyed-position null, conditional on ONE received score matrix")
print("   160 rows x 64 positions, steady 25 dB tone in one column; wrong key = one uniform")
print("   position per row.  CGF K(s) = sum_rows ln( mean_f exp(s a_tf) ), Lugannani-Rice tail,")
print("   against 200000 random keys (seed 2) on the same matrix.")
rng = random.Random(2); N = 160; M = 64
A = [[cell(0, f == 20) for f in range(M)] for _ in range(N)]
def cgf(B, s):
    K = K1 = K2 = 0
    for row in B:
        mx = max(s*a for a in row); w = [math.exp(s*a-mx) for a in row]; W = sum(w)
        m = sum(x*a for x, a in zip(w, row))/W
        K += mx+math.log(W/M); K1 += m; K2 += sum(x*(a-m)**2 for x, a in zip(w, row))/W
    return K, K1, K2
def keyed_tail(B, t):
    lo, hi = 0.0, 1.0
    while cgf(B, hi)[1] < t: hi *= 2
    for _ in range(45):
        s = (lo+hi)/2
        if cgf(B, s)[1] < t: lo = s
        else: hi = s
    K, K1, K2 = cgf(B, s); r = math.sqrt(max(2*(s*t-K), 1e-12)); u = s*math.sqrt(K2)
    return Q(r)+math.exp(-r*r/2)/math.sqrt(2*math.pi)*(1/u-1/r)
for nm, B in (("raw energy", A), ("clipped at 3", [[min(a, 3) for a in row] for row in A]), ("column divided by its own mean", None)):
    if B is None:
        cm = [sum(A[t][f] for t in range(N))/N for f in range(M)]; B = [[a/c for a, c in zip(row, cm)] for row in A]
    mu = sum(sum(row)/M for row in B); var = sum(sum(a*a for a in row)/M-(sum(row)/M)**2 for row in B); sd = math.sqrt(var)
    S = sorted((sum(row[int(rng.random()*M)] for row in B) for _ in range(200000)), reverse=True)
    print(f"   {nm}: null standard deviation {sd:.1f} (ideal clean value {math.sqrt(N):.1f})")
    for k in (2000, 200, 20):
        t = (S[k-1]+S[k])/2
        print(f"      keys above threshold {k/200000:.0e}: saddle-point {keyed_tail(B, t):.2e}, Gaussian formula {Q((t-mu)/sd):.2e}")
