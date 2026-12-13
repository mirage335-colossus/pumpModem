#!/usr/bin/env python3
"""Census of the drift value in public WSPR-2 spots (wspr.live mirror of wsprnet.org).

Measurement on community data, not a model. Every WSPR-2 decode carries an
integer "drift": the decoder's best-fitting linear frequency change across the
162-symbol transmission (110.592 s). See README.md for how the decoder forms
and truncates it and for the selection effects.

A spot's drift is the sum of the transmitter's drift, the receiver's drift, any
common Doppler change and estimation error. The census separates the two ends:

  * transmitter side: for each transmission (time slot, transmitter, band) heard
    by at least MIN_PEERS receivers, the median drift across receivers;
  * receiver side: for each receive interval (time slot, receiver, band) with at
    least MIN_PEERS decoded transmitters, the median drift across transmitters.

Medians whose low and high definitions differ (ties straddling two integers)
are counted separately as "ambiguous" instead of being forced to one side.

Queries are aggregate-only, filtered by band and time as the service asks, run
one at a time with a pause, and cached in results/raw/ so a rerun does not
query again. Only SQL text is sent; nothing about this project or its users.

Run:  python3 -I wspr_drift_census.py
"""
import json
import os
import time
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
RAW = os.path.join(HERE, "results", "raw")
ENDPOINT = "https://db1.wspr.live/?query="
PAUSE_SECONDS = 1.0
MIN_PEERS = 5          # receivers per transmission, or transmitters per receive interval
MIN_EVENTS = 20        # qualifying events for a station to enter the per-station table

# One week from each season of 2026 (UTC), chosen before looking at any drift data.
WINDOWS = [
    ("2026-01", "2026-01-12 00:00:00", "2026-01-19 00:00:00"),
    ("2026-04", "2026-04-13 00:00:00", "2026-04-20 00:00:00"),
    ("2026-07", "2026-07-13 00:00:00", "2026-07-20 00:00:00"),
    ("2026-10", "2026-10-12 00:00:00", "2026-10-19 00:00:00"),
]
# wspr.live band code -> dial frequency in Hz (the service's bands table).
BANDS = {
    -1: 136000, 0: 474200, 1: 1836600, 3: 3568600, 5: 5287200, 7: 7038600,
    10: 10138700, 14: 14095600, 18: 18104600, 21: 21094600, 24: 24924600,
    28: 28124600, 50: 50293000, 144: 144489000,
}


def where(band, start, stop):
    return (f"band = {band} AND time >= '{start}' AND time < '{stop}' AND code = 1")


def spot_query(band, start, stop):
    return (f"SELECT drift, count() AS spots FROM wspr.rx WHERE {where(band, start, stop)} "
            "GROUP BY drift ORDER BY drift")


def events(side, band, start, stop):
    return ("SELECT time, {side}_sign AS station, quantileExactLow(0.5)(drift) AS lo, "
            "quantileExactHigh(0.5)(drift) AS hi, count() AS peers "
            "FROM wspr.rx WHERE {where} GROUP BY time, {side}_sign HAVING peers >= {peers}"
            ).format(side=side, where=where(band, start, stop), peers=MIN_PEERS)


def median_query(side, band, start, stop):
    return ("SELECT if(lo = hi, toInt32(lo), 99) AS median_drift, count() AS events, "
            "uniqExact(station) AS stations FROM ({events}) GROUP BY median_drift ORDER BY median_drift"
            ).format(events=events(side, band, start, stop))


def station_query(side, band, start, stop):
    return ("SELECT count() AS stations, sum(c) AS events, "
            "sum(fnz = 0) AS never, sum(fnz >= 0.01) AS ge1pct, sum(fnz >= 0.1) AS ge10pct, "
            "sum(fnz >= 0.5) AS ge50pct, sum(fnz >= 0.9) AS ge90pct, "
            "sum(mx >= 1) AS max_ge1, sum(mx >= 2) AS max_ge2, sum(mx >= 3) AS max_ge3, sum(mx >= 4) AS max_ge4, "
            "quantilesExact(0.5, 0.75, 0.9, 0.95, 0.99)(mean_abs) AS mean_abs_q "
            "FROM (SELECT station, count() AS c, avg(lo != 0) AS fnz, avg(abs(lo)) AS mean_abs, "
            "max(abs(lo)) AS mx FROM ({events}) WHERE lo = hi GROUP BY station HAVING c >= {minimum})"
            ).format(events=events(side, band, start, stop), minimum=MIN_EVENTS)


def fetch(name, sql):
    path = os.path.join(RAW, name + ".json")
    if os.path.exists(path):
        return json.load(open(path))
    url = ENDPOINT + urllib.parse.quote_plus(sql + " FORMAT JSON")
    started = time.time()
    with urllib.request.urlopen(url, timeout=180) as response:
        body = json.loads(response.read().decode("utf-8"))
    record = {
        "name": name,
        "sql": sql,
        "retrieved_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "elapsed_seconds": round(time.time() - started, 3),
        "rows_read": body.get("statistics", {}).get("rows_read"),
        "data": body["data"],
    }
    with open(path, "w") as handle:
        json.dump(record, handle, indent=1)
    time.sleep(PAUSE_SECONDS)
    return record


def main():
    os.makedirs(RAW, exist_ok=True)
    for label, start, stop in WINDOWS:
        for band in BANDS:
            tag = f"{label}_band{band}"
            fetch(f"spots_{tag}", spot_query(band, start, stop))
            for side in ("tx", "rx"):
                fetch(f"median_{side}_{tag}", median_query(side, band, start, stop))
                fetch(f"stations_{side}_{tag}", station_query(side, band, start, stop))
            print("done", tag, flush=True)


if __name__ == "__main__":
    main()
