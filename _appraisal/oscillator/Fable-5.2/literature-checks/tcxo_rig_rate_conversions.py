#!/usr/bin/env python3
"""Arithmetic behind the [derived] rows of review-tcxo-amateur-transceivers.md.

Each entry converts a published "Hz change at a stated carrier over a stated window" into a
fractional change (ppb) and a secant rate (ppb/s and Hz/s at the measured carrier).  A secant
over a window is only a LOWER bound on the peak instantaneous rate inside that window.
Nothing here is a project measurement; the inputs are quoted from the sources named in the
review (same labels).  Stdlib only:  python3 -I tcxo_rig_rate_conversions.py
"""

ROWS = [
    # label, carrier_Hz, delta_Hz, window_s, note
    ("AB4OJ IC-9700 Table 21, 0->15 s key-down (fan starts)", 1241.1e6, 20 - 2, 15, "RX error on 1241.1 MHz while TX 75 W on 432.1 MHz; FW 1.10 with REF IN connected"),
    ("AB4OJ IC-9700 Table 21, 15->30 s", 1241.1e6, 30 - 20, 15, ""),
    ("AB4OJ IC-9700 Table 21, 45->60 s (fan off)", 1241.1e6, 9 - 30, 15, ""),
    ("AB4OJ IC-9700 Table 21, 75->90 s", 1241.1e6, 2 - 8, 15, ""),
    ("AB4OJ IC-9700 run 1, fan-start jump", 1241.1e6, 1.7 - (-0.6), 1, "step; window not stated, 1 s used only to show the size in ppb"),
    ("AB4OJ IC-9700 run 1, +3 -> -5 Hz with fan running", 1241.1e6, -8, 10, "window 'about 10 sec.' is approximate"),
    ("AB4OJ IC-9700 run 1, -5 -> +6 Hz 15 s after unkeying", 1241.1e6, 11, 15, ""),
    ("AB4OJ IC-9700 Table 22, unsynced offset at 144.1 MHz", 144.1e6, 12.0, 1, "static offset after 1 h warm-up, not a rate"),
    ("AB4OJ IC-9700 Table 22, synced, 144.1 MHz over 30 min", 144.1e6, 0.15, 1800, "REF IN discipline active"),
    ("ARRL Lab IC-9700 Fig. A, 1296 MHz, 2->3 min", 1296e6, 18 - 11, 60, "read from figure; 15 s TX/15 s RX at full power, FW 1.11, no external reference"),
    ("ARRL Lab IC-9700 Fig. A, 1296 MHz, 0->12 min total", 1296e6, 35, 720, "read from figure"),
    ("ARRL Lab IC-9700 Fig. A, 432 MHz, first minute", 432e6, 7, 60, "read from figure"),
    ("ARRL Lab IC-9700 Fig. A, 432 MHz, 0->17 min total", 432e6, 17, 1020, "read from figure"),
    ("ARRL Lab IC-9700 Fig. A, 144 MHz, 0->20 min total", 144e6, 5, 1200, "read from figure"),
    ("ARRL Lab IC-9700, within one 15 s TX during warm-up, 23 cm", 1296e6, 2, 15, "text: max 2 Hz per transmission"),
    ("ARRL Lab IC-9700, within one 15 s TX after warm-up, 23 cm", 1296e6, 1, 15, "text: 1 Hz or less"),
    ("VK7HH IC-705 WSPR on 432 MHz", 432e6, 2, 110.6, "2 Hz over one WSPR transmission (110.6 s); power not stated"),
    ("G0MJI IC-7300 WSPR drift -2 on 70 MHz (if Hz per transmission)", 70e6, -2, 110.6, "WSPR drift is an integer; unit ambiguity, see next row"),
    ("G0MJI IC-7300 WSPR drift -2 on 70 MHz (if Hz per minute)", 70e6, -2, 60, ""),
    ("G0MJI IC-7300 WSPR drift -1 on 50 MHz (if Hz per transmission)", 50e6, -1, 110.6, "quantised to 1 Hz"),
    ("G0MJI IC-7300 WSPR drift -1 on 14 MHz (if Hz per transmission)", 14e6, -1, 110.6, "quantised to 1 Hz; upper-bound character"),
    ("ON7EQ IC-746PRO+QH-4, end of each 1 min RX period", 144e6, -10, 60, "2 m EME context; carrier not stated explicitly; crystal+heater, not a TCXO"),
    ("ON7EQ IC-746PRO+QH-4, during 1 min TX (upper value)", 144e6, 3, 60, "'less than 2 or 3 Hz'"),
    ("W7IUV IC-746 stock, 2 min key-down", 144e6, 100, 120, "non-TCXO crystal; 'as much as'"),
    ("W7IUV IC-746 with TCXO option, 20 Hz, if within 20 s", 144e6, 20, 20, "window NOT stated by W7IUV; 10-20 s taken from N6GN's description of the IC-746/IC-910 TCXO chirp"),
    ("W7IUV IC-746 with TCXO option, 30 Hz, if within 10 s", 144e6, 30, 10, "same caveat; upper end"),
    ("W7CE IC-746 stock+insulation, 15 Hz in first 15 s", 144e6, 15, 15, "'most of' 15-20 Hz in the first 15 s, 60 W"),
    ("W7CE IC-746 stock+insulation, 20 Hz in first 15 s", 144e6, 20, 15, ""),
    ("W7IUV TS-2000 during TX, 2 Hz (window assumed 30 s)", 144e6, 2, 30, "window not stated; WSJT 30 s sequence assumed"),
    ("KO4BB FT-1000MP MkV Field TCXO, first 30 min", 14e6, 2, 1800, "'a couple of Hz', from memory"),
    ("KO4BB FT-1000MP MkV Field TCXO, 30->60 min", 14e6, 0.5, 1800, "'much less than 0.5 Hz' -> upper bound"),
    ("G3ZIL QDX RX shift after two FST4W-300 TX cycles (initial slope)", 10e6, -(0.75 - 0.2), 230, "exponential recovery, tau 230 s; initial slope = amplitude/tau"),
    ("G3ZIL QDX RX shift, size", 10e6, 0.75, 1, "excursion, not a rate"),
    ("N6GN 2 m station day/night", 144e6, 50, 12 * 3600, "'as much as 50 Hz'; half-day window assumed"),
    ("PA2S IC-7100 (on file), minutes 5->10 after switch-on", 430e6, 30, 300, "as summarised in the project brief; page not re-opened (TLS certificate expired)"),
    ("OZ7BQ KX3, 25->52 C at 50 MHz, with 1 C/min heating", 50e6, 50, 27 * 60, "temperature coefficient source; 1 C per 1-2 min is Elecraft's calibration heating rate"),
    ("OZ7BQ KX3 hysteresis 25 Hz at 50 MHz", 50e6, 25, 1, "hysteresis size, not a rate"),
    ("NZ0I Fox FOX924B TCXO jumps, 10 Hz at 112 MHz", 112e6, 10, 1, "jump size by ear, not a rate"),
    ("NZ0I Abracon ASTX-H11 TCXO, <100 Hz at 144.42 MHz, hot/cold shock", 144.42e6, 100, 3, "upper bound; 'a few seconds' taken as 3 s"),
]

TCXO_SLOPES = [
    # label, ppb_per_C
    ("Sensors 22, 3135 chamber TCXO (on file)", 3.5),
    ("SiT5186 +/-0.5 ppm grade, typical (MEMS)", 15.0),
    ("Rakon RPT7050D minimum spec'd grade", 20.0),
    ("Rakon RST2520A / RPT7050D maximum", 100.0),
]
RAMPS_C_PER_MIN = [0.02, 0.1, 0.5, 1.0, 2.0, 5.0]


def main():
    print("%-66s %9s %9s %10s %9s" % ("source row", "ppb", "ppb/s", "Hz/s", "window_s"))
    for label, fc, dhz, win, note in ROWS:
        ppb = dhz / fc * 1e9
        print("%-66s %+9.2f %+9.3f %+10.4f %9.1f  %s" % (label, ppb, ppb / win, dhz / win, win, note))

    print("\nTCXO slope x temperature ramp at the crystal -> rate (ppb/s), single oscillator")
    print("%-48s" % "slope" + "".join("%10s" % ("%.2f C/min" % r) for r in RAMPS_C_PER_MIN))
    for label, s in TCXO_SLOPES:
        print("%-48s" % ("%s (%g ppb/C)" % (label, s)) + "".join("%10.3f" % (s * r / 60.0) for r in RAMPS_C_PER_MIN))

    print("\nProject allowances (pairwise) for reference")
    for name, ppb_s in (("steady room", 0.33), ("indoor HVAC", 1.0), ("rapid thermal change", 8.3)):
        print("  %-22s %5.2f ppb/s = %.4f Hz/s at 30 MHz = %.3f Hz/s at 432 MHz = %6.1f ppb per 5 min"
              % (name, ppb_s, ppb_s * 30e6 / 1e9, ppb_s * 432e6 / 1e9, ppb_s * 300))


if __name__ == "__main__":
    main()
