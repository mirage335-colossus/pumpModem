"""Compare the same AO-73 visits using archived powers and native planner quotes."""
import csv
import sys
from collections import defaultdict
from pathlib import Path
from statistics import fmean

archive = Path(__file__).resolve().parents[1] / "20270102-1043"
sys.path.insert(0, str(archive / "strength"))
from pooled import db, linear, stats


def visits(site, track="fine"):
    grouped = defaultdict(list)
    with (archive / "strength" / track / (site + "-drift-series.csv")).open() as stream:
        for row in csv.DictReader(stream):
            if row["valid"] == "1":
                grouped[int(row["tone_index"])].append(row)
    return dict(grouped)


def distances(site):
    with (archive / "orbit/stations" / (site + "39444.orbit.tsv")).open() as stream:
        ranges = {int(row["unix_utc"]): float(row["range_km"])
                  for row in csv.DictReader(stream, delimiter="\t")}
    result = []
    for i in range(224):
        t = 1798887088.128 + (i + .5) * 1.28
        second = int(t)
        fraction = t - second
        result.append((1-fraction)*ranges[second] + fraction*ranges[second+1])
    return result


def quotes(path):
    model = {"FW": [], "NM": []}
    with path.open() as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            values = model[row["site"]]
            assert abs(float(row["mid_s"]) - 1.28*(len(values)+.5)) < 1.e-6
            values.append(linear(row["combined_cn0_dbhz"]))
    assert len(model["FW"]) == len(model["NM"]) == 224
    # Eight 5-point visit means must give the original 40-point mean.
    with (archive / "margins/planner/bins.tsv").open() as stream:
        rows = [r for r in csv.DictReader(stream, delimiter="\t") if r["site"] == "FW"]
    assert len(rows) == 28
    for j, row in enumerate(rows):
        level = db(fmean(model["FW"][8*j:8*j+8]))
        assert abs(level-float(row["combined_cn0_dbhz"])) < .000011
    return model


def signed_ratio(rows):
    return sum(linear(r["signal_plus_noise48_dbfs"]) for r in rows) / sum(
        linear(r["noise_48hz_dbfs"]) for r in rows) - 1


def both(fw, nm, indices):
    # Independently reject a missing or duplicate match. Never interpolate audio.
    paired = []
    for i in indices:
        for n in nm[i]:
            candidates = [f for f in fw[i]
                          if abs(float(f["relative_s"])-float(n["relative_s"])) <= .0625]
            if len(candidates) == 1:
                paired.append((candidates[0], n))
    assert len({f["utc"] for f, n in paired}) == len(paired)
    return paired


def compare(name, fw, nm, indices, model, ranges, table):
    def pool(data):
        return stats([r for i in indices for r in data[i]])
    f, n = pool(fw), pool(nm)
    pairs = both(fw, nm, indices)
    fp, np = (stats(group) for group in zip(*pairs))
    assert f[1] == n[1] == len(indices)
    levels = [db(fmean(model[s][i] for i in indices)) for s in ("FW","NM")]
    free = [db(fmean(1/ranges[s][i]**2 for i in indices)) for s in ("FW","NM")]
    ahead = [0,0,0]
    for i in indices:
        a, b = signed_ratio(fw[i]), signed_ratio(nm[i])
        ahead[0 if a > max(0,b) else 1 if b > max(0,a) else 2] += 1
    row = [name,len(indices),f[0],n[0],f[5],n[5],n[5]-f[5],n[3]-f[3],
           len(pairs),fp[1],np[5]-fp[5],*ahead,
           sum(ranges["NM"][i] > ranges["FW"][i] for i in indices),
           free[1]-free[0],*levels,levels[1]-levels[0]]
    table.writerow([f"{x:.5f}" if isinstance(x,float) else x for x in row])


def main(path):
    table = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    table.writerow("scope visits fw_windows nm_windows fw_48_db nm_48_db delta_48_db delta_20_db pairs paired_visits paired_delta_48_db fw_higher nm_higher unresolved nm_farther range_delta_db fw_model_dbhz nm_model_dbhz model_delta_db".split())
    model = quotes(path)
    ranges = {s: distances(s) for s in model}
    for track in ("fine",""):
        fw = visits("FW",track)
        assert set(fw) == set(range(224))
        nm = {}
        for site, size in (("NM3",42),("NM4",42),("NM5",82)):
            portion = visits(site,track)
            assert len(portion) == size and not nm.keys() & portion.keys()
            if track:
                compare(site,fw,portion,sorted(portion),model,ranges,table)
            nm.update(portion)
        indices = sorted(nm)
        compare("fine_all" if track else "coarse_all",fw,nm,indices,model,ranges,table)
        if track:
            consistent = [i for i in indices if all(len(site[i]) >= 4 and
                          all(abs(float(r["opposite_track_delta_hz"])) <= 12 for r in site[i])
                          for site in (fw,nm))]
            compare("both_tracks_agree",fw,nm,consistent,model,ranges,table)
            favored = [i for i in indices if model["FW"][i] >= model["NM"][i]]
            compare("model_favors_fw",fw,nm,favored,model,ranges,table)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
