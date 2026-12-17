#!/usr/bin/env python3
"""60-seqp_log_summary.py -- aggregate summary of the HamSCI 2017 Solar Eclipse
QSO Party (SEQP) submitted logs (Zenodo doi:10.5281/zenodo.2483022, file
log_files.tar.bz2, CC BY 4.0).

Purpose: quantify how much CW contest-log "ground truth" (who worked whom, when,
on which frequency) exists alongside the openly licensed 2017-08-21 wideband
I/Q recordings in the same Zenodo community, for the data inventory in
research_notes/60-data-sources-and-datasets.md.  Prints counts only; no
callsigns or QSO rows are printed.

Stdlib only.  Run with an isolated interpreter on the untrusted download:
    python3 -I 60-seqp_log_summary.py /path/to/log_files.tar.bz2
"""
import collections
import sys
import tarfile


def band_of(khz):
    edges = [(1800, 2000, "160m"), (3500, 4000, "80m"), (7000, 7300, "40m"),
             (10100, 10150, "30m"), (14000, 14350, "20m"), (18068, 18168, "17m"),
             (21000, 21450, "15m"), (24890, 24990, "12m"), (28000, 29700, "10m"),
             (50000, 54000, "6m")]
    for lo, hi, name in edges:
        if lo <= khz <= hi:
            return name
    return "other/unparsed"


def main(path):
    t = tarfile.open(path, "r:bz2")
    members = [m for m in t.getmembers() if m.isfile()]
    ext = collections.Counter(m.name.rsplit(".", 1)[-1].lower() for m in members)
    modes = collections.Counter()
    time_len = collections.Counter()
    cw_band = collections.Counter()
    cw_hour = collections.Counter()
    cw_freq_resolution = collections.Counter()
    logs_with_cw = 0
    cw_per_log = []
    for m in members:
        data = t.extractfile(m).read().decode("latin-1", "replace")
        q = [l for l in data.splitlines() if l.upper().startswith("QSO:")]
        n_cw = 0
        for line in q:
            f = line.split()
            if len(f) < 5:
                continue
            mode = f[2].upper()
            modes[mode] += 1
            time_len[len(f[4])] += 1
            if mode != "CW":
                continue
            n_cw += 1
            try:
                khz = float(f[1])
                cw_band[band_of(khz)] += 1
                cw_freq_resolution["has-decimal" if "." in f[1] else "integer-kHz"] += 1
            except ValueError:
                cw_band["other/unparsed"] += 1
            if len(f[4]) == 4 and f[4].isdigit():
                cw_hour[f[4][:2]] += 1
        if n_cw:
            logs_with_cw += 1
            cw_per_log.append(n_cw)
    cw_per_log.sort()
    print("files in archive:", len(members), dict(ext.most_common()))
    print("QSO lines by mode:", dict(modes.most_common()))
    print("time-field lengths (4 = HHMM, minute resolution):", dict(time_len.most_common()))
    print("logs containing >=1 CW QSO:", logs_with_cw)
    if cw_per_log:
        n = len(cw_per_log)
        print("CW QSOs per CW log: median=%d, p90=%d, max=%d" % (
            cw_per_log[n // 2], cw_per_log[int(0.9 * (n - 1))], cw_per_log[-1]))
    print("CW QSO lines by band:", dict(cw_band.most_common()))
    print("CW frequency field resolution:", dict(cw_freq_resolution))
    print("CW QSO lines by UTC hour (2017-08-21):", dict(sorted(cw_hour.items())))


if __name__ == "__main__":
    main(sys.argv[1])
