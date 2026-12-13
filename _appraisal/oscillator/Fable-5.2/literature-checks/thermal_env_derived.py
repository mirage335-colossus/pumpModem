#!/usr/bin/env python3
# Derived arithmetic for review-thermal-environments.md (stdlib only; run: python3 -I thermal_env_derived.py)
# Every input number is quoted from a source opened for the review; this script only converts
# units and evaluates textbook first-order (single-pole) thermal-lag formulas. Outputs are [derived].
import math

def f2c_delta(df):
    return df * 5.0 / 9.0

def f2c(f):
    return (f - 32.0) * 5.0 / 9.0

print("== 1. Unit conversions of reported rates ==")
rows = [
    ("McLaren 2005 mean cabin rise 3.2 F per 5 min", f2c_delta(3.2) / 5),
    ("McLaren 2005 first 20 min, closed 6.25 F per 5 min", f2c_delta(6.25) / 5),
    ("McLaren 2005 first 20 min, cracked 5.5 F per 5 min", f2c_delta(5.5) / 5),
    ("McLaren 2005 41 F in 60 min (mean over hour)", f2c_delta(41) / 60),
    ("Grundstein 2010 clear-day mean 2.7 C / 5 min", 2.7 / 5),
    ("Grundstein 2010 clear-day max 3.6 C / 5 min", 3.6 / 5),
    ("Grundstein 2010 clear-day max 6.8 C / 10 min", 6.8 / 10),
    ("Grundstein 2010 clear-day max 15.6 C / 30 min", 15.6 / 30),
    ("Grundstein 2010 clear-day max 25.8 C / 60 min", 25.8 / 60),
    ("Grundstein 2010 overcast mean 1.7 C / 5 min", 1.7 / 5),
    ("Grundstein 2010 overcast mean 8.9 C / 60 min", 8.9 / 60),
    ("Grundstein Table 1: King 1981 19 C / 5 min (sensor near roof, sun-exposed?)", 19 / 5),
    ("Grundstein Table 1: Gibbs 1995 7 C / 5 min (sensor on seat)", 7 / 5),
    ("ORNL 2016 Corolla 5a: 138->80 F in 500 s (A/C pull-down)", (f2c(138) - f2c(80)) / (500 / 60)),
    ("ORNL 2016 Corolla 5b: 115->80 F in 230 s", (f2c(115) - f2c(80)) / (230 / 60)),
    ("ORNL 2016 Corolla 8: 138->80 F in 830 s", (f2c(138) - f2c(80)) / (830 / 60)),
    ("ORNL 2016 Corolla 6 city: 136->80 F in 1500 s", (f2c(136) - f2c(80)) / (1500 / 60)),
    ("ORNL 2016 summary: 131->85 F in 8 min (128-134 F start)", (f2c(131) - f2c(85)) / 8),
    ("ORNL 2016 summary: 131->85 F in 12 min", (f2c(131) - f2c(85)) / 12),
    ("NWS Spearfish 1943: +49 F in 2 min (outdoor air, record)", f2c_delta(49) / 2),
    ("NWS Spearfish 1943: -58 F in 27 min", f2c_delta(58) / 27),
    ("NWS Rapid City 1943: +49 F in 20 min", f2c_delta(49) / 20),
    ("CMHC 2005: 18->22 C setback recovery in <=60 min (lower bound of rate)", 4 / 60),
    ("CMHC 2005: 16->22 C recovery in <=120 min (lower bound of rate)", 6 / 120),
    ("Martinec 2001: 1 C p-p per 30 min A/C cycle near PC oscillator (half-cycle mean)", 1.0 / 15),
    ("HotBox 2014: 30->85 C in 20 min (chamber capability)", 55 / 20),
    ("TempLab 2014: first sun on outdoor node (reported)", 1.98),
    ("Vanos 2018: sun-parked cabin heating, minivan (reported)", 0.30),
    ("Vanos 2018: sun-parked cabin heating, economy car (reported)", 0.42),
]
for name, cpm in rows:
    print(f"{name:82s} {cpm:7.3f} C/min = {cpm*60:7.1f} C/h = {cpm/60*1000:7.2f} mK/s")

print()
print("== 2. Specification limits expressed in common units ==")
specs = [
    ("ASHRAE 55: 1.1 C in 15 min (occupied-zone operative temp)", 1.1 / 15),
    ("ASHRAE 55: 2.2 C in 1 h", 2.2 / 60),
    ("ASHRAE TC 9.9 (2011 classes A1-A4): 5 C in any 15 min", 5 / 15),
    ("ASHRAE TC 9.9 (2011 classes A1-A4): 20 C in 1 h", 20 / 60),
    ("ASHRAE TC 9.9 tape: 5 C in 1 h", 5 / 60),
    ("GR-63 (NEBS) operating: 30 C/h", 30 / 60),
    ("GR-487 cabinet internal air (via vendor doc): 30 C/h", 30 / 60),
    ("ETSI EN 300 019-1-3/-1-4 classes 3.1-3.3, 3.6, 3.10-3.12, 4.x: 0.5 C/min (5-min avg)", 0.5),
    ("ETSI EN 300 019-1-3 V2.4.1 classes 3.4, 3.5: 1.0 C/min (5-min avg)", 1.0),
    ("ETSI EN 300 019-1-5 vehicle, gradual change, not engine bay: 5 C/min", 5.0),
    ("ETSI EN 300 019-1-5 vehicle, gradual change, engine bay: 10 C/min", 10.0),
    ("MIL-STD-810H 501.7: chamber ramp not exceeding 3 C/min (to avoid shock)", 3.0),
    ("MIL-STD-810H 503.7: 'sudden change' threshold >10 C within 1 min", 10.0),
    ("IEC 60068-2-14 Nb: low end 1 K/min (per test-lab summary)", 1.0),
    ("IEC 60068-2-14 Nb: high end 15 K/min (per test-lab summary)", 15.0),
]
for name, cpm in specs:
    print(f"{name:88s} {cpm:7.3f} C/min = {cpm*60:7.1f} C/h = {cpm/60*1000:7.2f} mK/s")

print()
print("== 3. Thermostat cycling ramp implied by FSEC-RR-24-91 (23 Florida homes, cooling) ==")
# N = 4*Nmax*X*(1-X); at X=0.5, N = Nmax; t_on = t_off = 30/Nmax minutes
for label, db_f, nmax in [
    ("average deadband 2.33 F, average Nmax 2.5/h", 2.33, 2.5),
    ("average deadband 2.33 F, highest Nmax 4.07/h", 2.33, 4.07),
    ("low deadband 0.8 F, average Nmax 2.5/h", 0.8, 2.5),
    ("typical upper deadband 3 F, average Nmax 2.5/h", 3.0, 2.5),
    ("largest deadband 6.7 F, average Nmax 2.5/h", 6.7, 2.5),
    ("largest deadband 6.7 F, Nmax 1/h", 6.7, 1.0),
]:
    half = 30.0 / nmax
    db_c = f2c_delta(db_f)
    print(f"{label:52s} p-p {db_c:5.2f} C, half-cycle {half:5.1f} min -> mean ramp {db_c/half:6.3f} C/min = {db_c/half*60:5.1f} C/h")

print()
print("== 4. Largest hour-to-hour steps in MIL-STD-810H Tables 501.7-II/-III diurnal cycles ==")
A2_amb = [33,32,32,31,30,30,31,34,37,39,41,42,43,43,43,43,43,42,40,38,36,35,34,33]
A2_ind = [33,32,32,31,30,31,34,38,42,45,51,57,61,63,63,62,60,57,50,44,38,35,34,33]
A1_amb = [35,34,34,33,33,32,33,35,38,41,43,44,47,48,48,49,48,48,46,42,41,39,38,37]
A1_ind = [35,34,34,33,33,33,36,40,44,51,56,63,69,70,71,70,67,63,55,48,41,39,37,35]
for name, cyc in [("A2 ambient", A2_amb), ("A2 induced", A2_ind), ("A1 ambient", A1_amb), ("A1 induced", A1_ind)]:
    d = [cyc[(i + 1) % 24] - cyc[i] for i in range(24)]
    print(f"{name:11s} range {min(cyc)}-{max(cyc)} C; max rise {max(d):+d} C/h ({max(d)/60:.3f} C/min); max fall {min(d):+d} C/h ({min(d)/60:.3f} C/min)")

print()
print("== 5. Single-pole thermal lag (time constant tau): what a board-mounted part sees ==")
print("(a) Triangular air cycle, slope +/-r for half-period H: steady-state peak interior slope = r*tanh(H/(2*tau))")
print("    and interior peak-to-peak = input p-p * [1 - (2*tau/H)*tanh(H/(2*tau))]")
Hs = [2.5, 7.5, 12.0, 15.0, 30.0, 360.0, 720.0]
taus = [1, 3, 10, 30, 60, 180]
print("    slope ratio tanh(H/2tau):")
print("    H[min]\\tau[min] " + " ".join(f"{t:>7d}" for t in taus))
for H in Hs:
    print(f"    {H:13.1f}  " + " ".join(f"{math.tanh(H/(2*t)):7.3f}" for t in taus))
print("    amplitude ratio 1-(2tau/H)tanh(H/2tau):")
for H in Hs:
    print(f"    {H:13.1f}  " + " ".join(f"{1-(2*t/H)*math.tanh(H/(2*t)):7.3f}" for t in taus))
print("(b) Sustained linear ramp of rate r lasting D: interior rate at end = r*(1-exp(-D/tau)); lag = r*tau")
Ds = [5, 15, 30, 60, 240]
print("    D[min]\\tau[min] " + " ".join(f"{t:>7d}" for t in taus))
for D in Ds:
    print(f"    {D:13d}  " + " ".join(f"{1-math.exp(-D/t):7.3f}" for t in taus))
print("(c) Step of dT in surrounding air: peak interior rate = dT/tau (single pole)")
for dT in [5, 10, 20, 30]:
    print(f"    dT={dT:2d} C: " + ", ".join(f"tau={t}min:{dT/t:6.2f} C/min" for t in taus))
print("(d) Two cascaded poles (enclosure air tau1, then component tau2): peak rate for unit step, as fraction of dT per minute")
def peak2(t1, t2):
    if abs(t1 - t2) < 1e-9:
        return math.exp(-1) / t1
    ts = math.log(t1 / t2) * t1 * t2 / (t1 - t2)
    return (math.exp(-ts / t1) - math.exp(-ts / t2)) / (t1 - t2)
for t1 in [3, 10, 30, 60]:
    print(f"    tau1={t1:2d} min: " + ", ".join(f"tau2={t2}:{peak2(t1,t2):6.4f}/min" for t2 in [0.5, 2, 5, 10]))

print()
print("== 6. Time constants implied by TempLab passive cooling of a bare TelosB-class node (room 26 C) ==")
amb = 26.0
segs = [(80, 35, 7), (35, 30, 7), (30, 26.5, 20)]
for a, b, mins in segs:
    tau = mins / math.log((a - amb) / (b - amb))
    print(f"    {a:>4} -> {b:>4} C in {mins:2d} min: effective tau = {tau:5.1f} min (mean rate {abs(a-b)/mins:5.2f} C/min)")
print("    (last segment end point taken as 26.5 C because the text says 'back to 26 C'; tau there is indicative only)")
print("    Barry 2020 PV module fitted tau ~ 10 min; a static-model error of 25 K then implies an initial rate of order 25/10 = 2.5 K/min")

print()
print("== 7. Oscillator-rate figures quoted in handset patents, and frequency-only observations ==")
print(f"    Broadcom EP2672291A1 stipulated budget: 10 ppb/s / 20 ppb/C = {10/20:.2f} C/s = {10/20*60:.0f} C/min implied crystal dT/dt ceiling")
print(f"    Intel/ST-Ericsson US8693969 'typical' 0.15 K/s = {0.15*60:.0f} K/min; with 36 ppb/K^2 curvature -> 0.8 ppb/s^2 (as stated; 36*0.15^2 = {36*0.15**2:.2f})")
print(f"    QRP Labs AN001: up to 4 Hz at 28 MHz within 110.5 s = {4/28e6*1e9:.0f} ppb -> {4/28e6*1e9/110.5:.2f} ppb/s mean")
print(f"    FlexRadio forum: 3-4 Hz at 50 MHz within 47 s = {4/50e6*1e9:.0f} ppb -> {4/50e6*1e9/47:.2f} ppb/s mean")
print(f"    rtl-sdr.com freezer test: 14 ppm in 30 min = {14e3/1800:.1f} ppb/s mean")
print(f"    Generic conversion: 1 ppm/C x 1 C/min = {1e3/60:.1f} ppb/s; 1 ppm/C x 1 C/h = {1e3/3600:.3f} ppb/s")

print()
print("== 8. Remaining derived values quoted in review-thermal-environments.md ==")
# MIL-STD-810H Table 501.7-II (category A2) relative humidity, hours 0100..2400, % RH
A2_rh_amb = [36,38,41,44,44,44,41,34,29,24,21,18,16,15,14,14,14,15,17,20,22,25,28,33]
A2_rh_ind = [36,38,41,44,44,43,32,30,23,17,14,8,6,6,5,6,6,6,10,14,19,25,28,33]
for name, cyc in [("A2 ambient RH", A2_rh_amb), ("A2 induced RH", A2_rh_ind)]:
    d = [cyc[(i + 1) % 24] - cyc[i] for i in range(24)]
    print(f"    {name}: range {min(cyc)}-{max(cyc)} %RH; largest hourly change {max(abs(x) for x in d)} %RH/h")
print(f"    FSEC RH deadband per A/C half cycle: 3.1 %RH / 12 min = {3.1/12:.2f} %RH/min; 7.3 %RH / 12 min = {7.3/12:.2f} %RH/min")
print(f"    McLaren 2005 mean 3.2 F per 5 min = {f2c_delta(3.2):.2f} C per 5 min")
print(f"    Car cabin: 80% of the rise within 30 min -> single-pole tau = 30/ln(5) = {30/math.log(5):.1f} min")
print(f"    Martinec consistency: FSEC average ramp 0.108 C/min x tanh(12/(2*10)) = {0.108*math.tanh(12/20):.3f} C/min (measured 0.067)")
print(f"    Walls (NIST 906, Fig. 13, read from figure): (-22 - 11)e-11 = {(-22-11)*1e-11:.1e} over ~3 days -> {abs((-22-11)*1e-11)/(3*86400):.1e} per second mean")
print(f"    NWS 'pressure falling rapidly': 0.06 inHg/h x 33.8639 hPa/inHg = {0.06*33.8639:.2f} hPa/h")
print("    Step dT with single-pole tau (peak interior rate dT/tau), synthesis-table rows 3, 14, 15:")
for dT in [10, 20, 27, 30, 55, 70]:
    print(f"      dT={dT:2d} C: tau=3 min -> {dT/3:5.1f} C/min; tau=10 min -> {dT/10:4.1f} C/min")
print(f"    Two-pole example: 30 C step, tau1=10 min, tau2=2 min -> {30*peak2(10,2):.1f} C/min peak")
print("    Amplitude / assumed time constant, synthesis-table rows 5 and 7 (assumed tau, not sourced):")
for label, dT, tlo, thi in [("PC load 1.5 C", 1.5, 20, 30), ("PC load 3 C", 3, 20, 30), ("PC load 3 C", 3, 5, 10),
                            ("PC load 5 C", 5, 5, 10), ("PC power-up 11 C", 11, 5, 10), ("radio transmit 25 C", 25, 10, 20)]:
    print(f"      {label:20s} tau {tlo:2d}-{thi:2d} min -> {dT/thi:5.2f} to {dT/tlo:5.2f} C/min initial")
