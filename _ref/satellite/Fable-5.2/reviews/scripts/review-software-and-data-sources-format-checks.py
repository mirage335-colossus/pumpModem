#!/usr/bin/env python3
"""Small reproducible checks for review-software-and-data-sources.md.

[derived].  Stdlib only; run as:  python3 -I <this file>

1. TLE modulo-10 checksum applied to sample lines fetched on 2026-12-17
   (CelesTrak CATNR=7530 FORMAT=tle; SatNOGS DB tle endpoint, NORAD 101095),
   including an Alpha-5 line, and Alpha-5 decoding.
2. Which characters of sample TLE / OMM-KVN / CelesTrak-CSV text fall outside
   the repository's received-text presentation set (docs/security.md:
   ASCII letters and digits, comma, period, at sign, space, hyphen,
   underscore, slash, equals, LF).
3. Footprint (horizon circle) diameter for three altitudes, spherical Earth.
4. Rough timing scales for eclipse prediction.
5. Translation sums implied by one circulated SatPC32 Doppler.SQF file
   (gist "SatPC32 Files used by 2M0SQL", last active 2018-11-30).
The sample element data are public catalogue data; they are examples of
format only and are stale as orbital data.
"""
import math
import string

SAMPLES_TLE = {
    "CelesTrak AO-7 line 1": "1 07530U 74089B   26351.54166867 -.00000040  00000+0  38755-4 0  9999",
    "CelesTrak AO-7 line 2": "2 07530 101.9849   6.6584 0012396 140.7981  27.3286 12.53701050383498",
    "SatNOGS AO-7 line 1":   "1 07530U 74089B   26351.54166867 -.00000040  00000-0  38755-4 0  9990",
    "SatNOGS 101095 line 1 (Alpha-5)": "1 A1095U 26227CH  26351.47165888  .00009400  00000-0  44795-3 0  9993",
    "SatNOGS 101095 line 2 (Alpha-5)": "2 A1095  97.4388  59.7335 0003876 198.3499 161.7596 15.19323287 11643",
}

SAMPLE_KVN = """CCSDS_OMM_VERS = 2.0
OBJECT_NAME    = ERMINAZ-2V (AO-130)
OBJECT_ID      = 2026-227CH
CENTER_NAME    = EARTH
REF_FRAME      = TEME
TIME_SYSTEM    = UTC
MEAN_ELEMENT_THEORY = SGP/SGP4
EPOCH          = 2026-12-17T11:19:11.327232
MEAN_MOTION    = 15.19323287
ECCENTRICITY   = .00038761
INCLINATION    = 97.4388
RA_OF_ASC_NODE = 59.7335
ARG_OF_PERICENTER = 198.3499
MEAN_ANOMALY   = 161.7596
EPHEMERIS_TYPE = 0
CLASSIFICATION_TYPE = U
NORAD_CAT_ID   = 101095
ELEMENT_SET_NO = 999
REV_AT_EPOCH   = 1164
BSTAR          = .44794735E-3
MEAN_MOTION_DOT = .94E-4
MEAN_MOTION_DDOT = 0
"""

SAMPLE_CSV = (
    "OBJECT_NAME,OBJECT_ID,EPOCH,MEAN_MOTION,ECCENTRICITY,INCLINATION,RA_OF_ASC_NODE,"
    "ARG_OF_PERICENTER,MEAN_ANOMALY,EPHEMERIS_TYPE,CLASSIFICATION_TYPE,NORAD_CAT_ID,"
    "ELEMENT_SET_NO,REV_AT_EPOCH,BSTAR,MEAN_MOTION_DOT,MEAN_MOTION_DDOT\n"
    "OSCAR 7 (AO-7),1974-089B,2026-12-17T13:00:00.173088,12.53701050,.0012396,101.9849,"
    "6.6584,140.7981,27.3286,0,U,7530,999,38349,.38755E-4,-.4E-6,0\n"
)

ALLOWED = set(string.ascii_letters + string.digits + ",.@ -_/=\n")


def tle_checksum(line):
    """Digits add their value, '-' adds 1, everything else adds 0 (CelesTrak tle-fmt)."""
    total = 0
    for ch in line[:68]:
        if ch.isdigit():
            total += int(ch)
        elif ch == "-":
            total += 1
    return total % 10


def alpha5_decode(field):
    """Space-Track Alpha-5: leading letter A..Z without I and O = 10..33."""
    if field[0].isdigit() or field[0] == " ":
        return int(field)
    letters = "ABCDEFGHJKLMNPQRSTUVWXYZ"
    return (10 + letters.index(field[0])) * 10000 + int(field[1:])


def outside(text):
    return sorted(set(ch for ch in text if ch not in ALLOWED))


def main():
    print("1. TLE checksum and catalogue-number field")
    for name, line in SAMPLES_TLE.items():
        ok = tle_checksum(line) == int(line[68])
        print("   %-34s len=%d computed=%d stated=%s %s  satnum field '%s' -> %d"
              % (name, len(line), tle_checksum(line), line[68], "OK" if ok else "MISMATCH",
                 line[2:7], alpha5_decode(line[2:7])))
    print("   Note: the two AO-7 line-1 copies differ only in the sign character of the")
    print("   unused second-derivative field ('+0' versus '-0'), which changes the checksum.")
    print("   Alpha-5 range: A0000 = %d ... Z9999 = %d" % (alpha5_decode("A0000"), alpha5_decode("Z9999")))

    print("\n2. Characters outside the repository's received-text presentation set")
    for name, text in (("TLE (CelesTrak AO-7, 2 lines)",
                        SAMPLES_TLE["CelesTrak AO-7 line 1"] + "\n" + SAMPLES_TLE["CelesTrak AO-7 line 2"]),
                       ("TLE (SatNOGS Alpha-5, 2 lines)",
                        SAMPLES_TLE["SatNOGS 101095 line 1 (Alpha-5)"] + "\n"
                        + SAMPLES_TLE["SatNOGS 101095 line 2 (Alpha-5)"]),
                       ("OMM KVN (CelesTrak)", SAMPLE_KVN),
                       ("CSV with header (CelesTrak)", SAMPLE_CSV)):
        print("   %-34s %d chars, outside set: %s" % (name, len(text), outside(text) or "none"))

    print("\n3. Footprint (0 deg elevation circle) on a spherical Earth, R = 6378.137 km")
    for h in (400.0, 800.0, 1450.0, 35786.0):
        r = 6378.137
        half = math.acos(r / (r + h))
        print("   altitude %7.0f km: Earth-central half-angle %5.2f deg, diameter %6.0f km, max slant range %6.0f km"
              % (h, math.degrees(half), 2 * r * half, math.sqrt((r + h) ** 2 - r * r)))

    print("\n4. Eclipse timing scales (circular orbit, two-body period)")
    mu = 398600.4418
    for h in (400.0, 800.0, 1450.0):
        a = 6378.137 + h
        period = 2 * math.pi * math.sqrt(a ** 3 / mu)
        per_deg = period / 360.0
        print("   altitude %5.0f km: period %6.0f s; 1 arcmin of Sun-direction error ~ %.2f s of "
              "shadow-entry time; solar diameter 0.53 deg ~ %.1f s of penumbra (central crossing)"
              % (h, period, per_deg / 60.0, 0.53 * per_deg))

    print("\n5. Translation sums in one circulated Doppler.SQF (inverting transponders: down + up)")
    for name, down, up, nom_down, nom_up in (
            ("FO-29", 435850.45, 145951.05, 435850.0, 145950.0),
            ("AO-07 Mode B", 145950.0, 432151.7, 145950.0, 432150.0)):
        print("   %-13s file %.2f + %.2f = %.2f kHz; nominal passband centres %.1f + %.1f = %.1f kHz; "
              "difference %+.2f kHz"
              % (name, down, up, down + up, nom_down, nom_up, nom_down + nom_up,
                 (down + up) - (nom_down + nom_up)))


if __name__ == "__main__":
    main()
