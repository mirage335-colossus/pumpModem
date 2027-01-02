"""Group archived AO-73 measurements. No waveform generation, search or decoding."""
import csv
import math
import sys
from dataclasses import dataclass
from pathlib import Path

ao = Path(__file__).resolve().parents[1]
source = ao.parents[1] / "satellite/Astra-6.3/measurements"
paired = ao / "receiver-comparison"
sys.path.insert(0, str(paired))
import jan2


def records(path, delimiter=","):
    with path.open() as f:
        return list(csv.DictReader((line for line in f if not line.startswith("#")), delimiter=delimiter))


@dataclass(frozen=True)
class Power:
    windows: int
    total: float
    noise: float

    @classmethod
    def december(cls, r):
        return cls(1, float(r["center"]), (float(r["minus250"]) + float(r["plus250"])) / 2)

    @classmethod
    def january(cls, rows):
        def power(column):
            return math.fsum(jan2.linear(r[column]) for r in rows)
        return cls(len(rows), power("signal_plus_noise48_dbfs"), power("noise_48hz_dbfs"))


@dataclass(frozen=True)
class Visit:
    index: int
    offset: float
    fw: Power
    nm: Power | None
    segment: str
    elevation: float | None = None
    line_distance: float | None = None


def december():
    fw = records(paired / "fw-tones.csv")
    nm = [r for r in records(source / "ao73-power-sweep-20261228/comparison/data-tones.csv")
          if r["opening_unix"] == "1798496535.552"]
    assert len(fw) == len(nm) == 96
    for i, (f, n) in enumerate(zip(fw, nm)):
        assert f["opening_unix"] == n["opening_unix"]
        assert int(f["tone_index"]) == int(n["tone_index"]) == i
        assert f["tone_offset_hz"] == n["tone_offset_hz"]
        yield Visit(i, float(f["tone_offset_hz"]), Power.december(f), Power.december(n), "NM")


def january():
    fw = jan2.visits("FW")
    nm = {}
    for site, count in (("NM3", 42), ("NM4", 42), ("NM5", 82)):
        fragment = jan2.visits(site)
        assert len(fragment) == count and not nm.keys() & fragment.keys()
        nm.update({i: (Power.january(rows), site) for i, rows in fragment.items()})
    strength = jan2.archive / "strength"
    visits = [r for r in records(strength / "fine/visits.csv") if r["site"] == "FW"]
    tones = records(strength / "observed-tones.tsv", "\t")
    assert len(visits) == len(tones) == 224 and set(fw) == set(range(224)) >= nm.keys()
    for i, (visit, tone) in enumerate(zip(visits, tones)):
        assert i == int(visit["visit"]) and visit["rf_offset_hz"] == tone["rf_offset_hz"]
        # drift.inc writes the fitted center including the residual to expected_audio_hz.
        distance = min(abs(145947000 + float(r["expected_audio_hz"]) - 145962904) for r in fw[i])
        power, segment = nm.get(i, (None, "gap"))
        yield Visit(i, float(tone["rf_offset_hz"]), Power.january(fw[i]), power, segment,
                    float(visit["rx_el_deg"]), distance)


def pooled(values):
    total = math.fsum(p.total for p in values)
    noise = math.fsum(p.noise for p in values)
    assert total > 0 and noise > 0
    return jan2.db((total - noise) / noise)


def summarize(out, day, width, visits):
    common = [v for v in visits if v.nm is not None]
    assert len(common) == (96 if width == 100 else 166)
    assert all(-1000 <= v.offset < 1000 and v.offset % 62.5 == 0 for v in visits)

    def group(label, subset):
        fw = pooled([v.fw for v in subset])
        nm = pooled([v.nm for v in subset])
        out.writerow([day, width, label, len(subset), len({v.offset for v in subset}),
                      sum(v.fw.windows for v in subset), sum(v.nm.windows for v in subset),
                      *(f"{x:.5f}" if math.isfinite(x) else "NA" for x in (fw, nm, nm-fw))])
        return fw, nm

    f, n = group("all", common)
    anchors = (3.62402, 15.14200) if width == 100 else (1.84387, 13.87175)
    assert abs(f-anchors[0]) < .000006 and abs(n-anchors[1]) < .000006
    for k in range(25):
        lo = -1000 + 62.5*k
        if k % 8 == 0:
            group(f"band_{lo:g}", [v for v in common if lo <= v.offset < lo+500])
        group(f"omit_{lo:g}", [v for v in common if not lo <= v.offset < lo+500])
    if width == 48:
        for low, high in ((0, 30), (30, 50), (50, 70), (70, 90), (0, 50)):
            group(f"el_{low}_{high}", [v for v in common if low <= v.elevation < high])
        for guard in (250, 500, 1000):
            keep = [v for v in common if v.line_distance > guard]
            group(f"clear_{guard}", keep)
            group(f"clear_{guard}_el_below_50", [v for v in keep if v.elevation < 50])


def ranks(out):
    # These diagnostic tables are whitespace-delimited even though their suffix is .tsv.
    directory = source / "ao73-sonate2-20261229/evidence"
    orbits = {}
    for station in ("FW", "NY", "NTX"):
        file = directory.parent / "captures" / (station + "39444.orbit.tsv")
        orbits[station] = {int(r["unix_utc"]): r for r in records(file, "\t")}

    def geometry(site, t, field):
        second = int(t)
        fraction = t - second
        rows = orbits["NY" if site in ("NY2", "NY3") else site]
        return (1-fraction)*float(rows[second][field]) + fraction*float(rows[second+1][field])

    paths = sorted(directory.glob("search-*/*.tsv"))
    assert len(paths) == 17
    for path in paths:
        epoch = path.parent.name.removeprefix("search-")
        head, *body = path.read_text().splitlines()
        rows = [row.split() for row in body]
        assert float(head.split()[0]) == float(epoch)
        assert [int(r[0]) for r in rows] == list(range(1, 1025))
        assert {int(r[1]) for r in rows} == set(range(1024))
        assert all(float(a[2]) >= float(b[2]) for a, b in zip(rows, rows[1:]))
        target = next(r for r in rows if r[1] == "1004")
        t = float(epoch)
        el = geometry(path.stem, t, "el_deg")
        distance = geometry(path.stem, t, "range_km")
        baseline = epoch == "1798538035.200"
        fw_range = geometry("FW", t, "range_km")
        advantage = "NA" if baseline else f"{20*math.log10(fw_range/distance):.5f}"
        out.writerow([epoch, "baseline" if baseline else "call", path.stem,
                      *target, rows[0][1], rows[0][2], f"{el:.4f}", f"{distance:.4f}", advantage])


def main(output):
    output.mkdir(parents=True, exist_ok=True)
    with (output / "visits.tsv").open("w") as raw, (output / "groups.tsv").open("w") as grouped:
        detail = csv.writer(raw, delimiter="\t", lineterminator="\n")
        table = csv.writer(grouped, delimiter="\t", lineterminator="\n")
        detail.writerow("date visit offset_hz fw_el_deg fw_min_line_distance_hz fw_windows fw_total fw_noise nm_segment nm_windows nm_total nm_noise".split())
        table.writerow("date width_hz group visits offsets fw_windows nm_windows fw_snr_db nm_snr_db nm_minus_fw_db".split())
        for day, width, visits in (("2026-12-28", 100, list(december())), ("2027-01-02", 48, list(january()))):
            for v in visits:
                def powers(p):
                    return [p.windows, p.total, p.noise] if p else [0, "NA", "NA"]
                detail.writerow([day, v.index, v.offset, v.elevation if v.elevation is not None else "NA",
                                 f"{v.line_distance:.4f}" if v.line_distance is not None else "NA",
                                 *powers(v.fw), v.segment, *powers(v.nm)])
            summarize(table, day, width, visits)
    with (output / "dec29-ranks.tsv").open("w") as result:
        out = csv.writer(result, delimiter="\t", lineterminator="\n")
        out.writerow("opening_unix kind site rank word score df_from_projection_hz dt_s top_word top_score rx_el_deg range_km range_only_advantage_vs_fw_db".split())
        ranks(out)


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("Use python3 -B compare.py OUTPUT_DIRECTORY with assertions enabled")
    main(Path(sys.argv[1]))
