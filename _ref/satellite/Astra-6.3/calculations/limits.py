"""Theoretical checks for signal, link, receiver and scenario chapters.
Standard library only. This is geometry, estimation algebra and link accounting,
without a signal generator or decoder. No hardware values are inferred.
"""
from math import ceil, log, log10, pi, sin, cos, sqrt, asin
from statistics import mean

C = 299792458.0
R = 6371000.0
MU = 3.986004418e14
K = 1.380649e-23
U, D = 145965000, 435640000
db = lambda x: 10*log10(x)
lin = lambda db_value: 10**(db_value/10)


def orbit(h, f):
    r = R+h
    w = sqrt(MU/r**3)
    k = R*r
    def doppler(t):
        length = sqrt(h*h+4*k*sin(w*t/2)**2)
        return -f/C*k*w*sin(w*t)/length
    return w, doppler, -f/C*k*w*w/h


print("THEORETICAL. Circular overhead pass, nonrotating Earth, no impairment.")
print("h km, frequency MHz, one-hop horizon magnitude Hz, zenith slope Hz/s, centered 5.12 s sweep Hz")
for h in (400000, 500000, 800000, 1350000):
    for f in (29450000, U, D):
        w, d, slope = orbit(h, f)
        assert abs((d(.005)-d(-.005))/.01-slope) < 1e-4
        print(f"{h/1000:4.0f} {f/1e6:7.3f} {R*w*f/C:8.1f} {slope:8.2f} {d(-2.56)-d(2.56):8.2f}")

print("Time shift fitted in the presence of unknown frequency offset and drift.")
print("500 km example at 435.64 MHz, independent 1 Hz SD each second. Local linearized.")
print("Center s, span s, n, |slope| Hz/s, conditional time SD ms for known clocks / offset / offset+drift")
_, d, _ = orbit(500000, D)
for center in (0, 60):
    for width in (4, 12, 60, 180):
        t = list(range(-width//2, width//2+1))
        a = [(d(center+i+.005)-d(center+i-.005))/.01 for i in t]
        b = [x-mean(a) for x in a]
        m = sum(x*z for x,z in zip(t,b))/sum(x*x for x in t)
        e = [z-m*x for x,z in zip(t,b)]
        ms = [1000/sqrt(sum(x*x for x in col)) for col in (a,b,e)]
        assert ms[0] <= ms[1]+1e-8 <= ms[2]+2e-8
        print(f"{center:3} {width:3} {len(t):3} {abs(a[width//2]):7.2f}",*(f"{x:10.3f}" for x in ms))

print("One first-order sign test. Approach A 5000 m/s, recession B 3000 m/s.")
du, dd = U*5000/C, -D*3000/C
print(f"U shift {du:+.2f}, D shift {dd:+.2f}, inverting {dd-du:+.2f}, noninverting {dd+du:+.2f} Hz")
print("Standard 352-tone grid, no hopping. Allowed common offset with ideal rectangular audio band.")
for center in (1550,1850):
    lo, hi = center-176*6.25,center+175*6.25
    for a,b in ((100,2900),(300,2700)):
        print(f"Center {center}, tones [{lo:.2f},{hi:.2f}] Hz, filter [{a},{b}], offset [{a-lo:+.2f},{b-hi:+.2f}] Hz")
print("Free-space loss and uplink sensitivity examples. G/T -30 dB/K, 3 dB other loss, desired C/N0 25 dB-Hz.")
for km in (500, 1350, 3000):
    for f in (U,D):
        loss = 2*db(4*pi*km*1000*f/C)
        eirp = 25+loss+3+30+db(K)
        print(f"{km:4} km {f/1e6:7.3f} MHz {loss:6.2f} dB {eirp:+6.2f} dBW {1000*lin(eirp):8.3f} mW EIRP")
print("Forwarded pedestal vs station N0 (dB), source C/N0 needed for 18 dB-Hz at destination,")
print("power relative to pedestal in 2200 Hz, 6.25 Hz and 60000 Hz. Flat gain. Single active tone.")
for x in (-20,-10,0,10,20):
    required = 18+db(1+1/lin(x))
    assert abs(1/(1/lin(required)+1/lin(required+x))-lin(18)) < 1e-8
    print(f"{x:+3} {required:6.2f}", *(f"{required-db(b):+7.2f}" for b in (2200,6.25,60000)))
print("Noise-equivalent addition only. Rise for I/N -20, -10, -6, 0 dB.")
print(*(f"{db(1+lin(x)):.3f}" for x in (-20,-10,-6,0)))
print("Illustrative independent uniform slots. Other active users, probability one or more")
print("co-channel hits on a given slot and at least once across 32 slots, N=352.")
for m in (1,5,20,50):
    print(f"{m:3} {100*(1-(351/352)**m):6.2f}% {100*(1-(351/352)**(32*m)):6.2f}%")
print("Reliable-attempt examples. Success .8 conditional on favorable common state of probability .9.")
for n in (1,2,3,5):
    print(f"{n} attempts, common state {.9*(1-.2**n):.5f}, independently redrawn {1-(1-.9*.8)**n:.5f}")
print("Ideal linear polarization coupling below -20 dB, uniform orientation:",f"{200/pi*asin(.1):.3f}%")
print("Chirp with 100 Hz/s slope, rectangular aperture. Duration, coherent power, loss dB.")
for aperture in (.16, .032, .016, .512):
    def chirp_power(n):
        angle = [pi*100*(aperture*((i+.5)/n-.5))**2 for i in range(n)]
        return mean(map(cos, angle))**2+mean(map(sin, angle))**2
    p = chirp_power(100000)
    assert abs(p-chirp_power(50000)) < 1e-8
    print(f"{aperture:.3f} {p:.8f} {-db(p):.6f}")
print("Synthetic bounds per leg. RF ppm, time s, translation, state, plasma/leg, tuning total in Hz.")
print("Assume 12 and 50 Hz/s leg rates. Last three columns are RF, timing and total bounds in Hz.")
for ppm, dt, trans, state, plasma, tune in ((.02,.02,4,2,.2,.5),(.5,.10,100,20,2,5)):
    rf = (U+D)*ppm/1e6
    timing = (12+50)*dt
    overall = rf+timing+trans+state+2*plasma+tune
    print(ppm,dt,trans,state,plasma,tune,f"{rf:.4f} {timing:.4f} {overall:.4f}")
print("One-sided 95% zero-failure bound. Target, smallest independent trial count, upper bound.")
for target in (.01,.001):
    n = ceil(log(.05)/log(1-target))
    assert (1-target)**n <= .05 < (1-target)**(n-1)
    print(target,n,f"{1-.05**(1/n):.9f}")
print("Controls passed: derivative, nuisance projection, two-hop inverse sum, quadrature, trial counts.")
