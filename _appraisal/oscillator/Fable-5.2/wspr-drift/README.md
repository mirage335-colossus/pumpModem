# WSPR drift census

12 December 2026 · measurement on community-reported data · [results](results/summary.md)

Every WSPR-2 decode reported to wsprnet.org carries a small integer called drift. Amateur stations
worldwide report tens of millions of such decodes a week from ordinary equipment in ordinary rooms,
sheds, vehicles and masts. This census asks what that field says about how fast real transmitters and
receivers change frequency over a two-minute transmission. It is the only evidence in this pass that
samples thousands of stations instead of one bench unit, and it has strong selection effects, listed
below. It does not measure any of the six named reference classes separately.

## What the drift number is

Read from the decoder source (`lib/wsprd/wsprd.c` of WSJT-X, by K9AN and K1JT; the master branch of
the [official repository](https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c),
read on 12 December 2026, with a public mirror agreeing in every line that mentions drift):

- The decoder fits a **linear** frequency change across the 162-symbol signal, with the deviation
  running from −drift/2 at the first symbol to +drift/2 at the last. The signal lasts
  162 × 8192 / 12000 = 110.592 s. A drift of 1 is therefore 1 Hz across 110.592 s, or 9.04 mHz/s.
  User guides label the column Hz per minute; by this reading 1 unit is 0.54 Hz/min. This pass uses
  the reading from the source and states the difference here so that a reader can rescale.
- The first two decoding passes search integer values from −4 to +4, then try ±0.5 around the best
  one. The third pass does not search drift at all, so a signal found only there reports zero.
- The value is printed after truncation toward zero. A reported magnitude of at least *k* therefore
  needs a fitted magnitude of at least *k*; with fitted values on a 0.5 grid, that corresponds to a
  true change of roughly *k* − 0.25 Hz or more. The tables use that threshold.
- A signal that changes by more than about 4.5 Hz in 110.6 s, or whose change is far from linear, is
  outside the search. It is usually not decoded and never reported with its true drift.

Other decoders report to the same database. In the October week on 14 MHz, spots came in roughly
equal thirds from wsprdaemon, from WSJT-X-style version strings, and from other software (UberSDR,
KiwiSDR, web-888, SparkSDR, CWSL_DIGI and others; `results/raw/context_version_strings_*.json`).
Each family reported nonzero drift for 10–19% of its spots, so none of them simply reports zero, but
this pass did not read the other decoders' sources and cannot say that they share the rule above.

## Method

`wspr_drift_census.py` sends aggregate SQL to the public ClickHouse mirror at wspr.live, one query at
a time, filtered by band and time. It sampled one week in each season of 2026 (12–18 January,
13–19 April, 13–19 July, 12–18 October), fixed before any drift value was looked at, on fourteen
bands from 136 kHz to 144 MHz, WSPR-2 only. That is 176 million spots.

A spot's drift is the transmitter's drift plus the receiver's drift plus any change in path Doppler
plus estimation error. To separate the two ends:

- **Transmitter side.** For each transmission heard by at least five receivers, take the median
  drift across receivers. Receiver drifts and path effects differ between receivers and fall out of
  the median; the transmitter's own drift is common to all of them.
- **Receiver side.** For each two-minute interval in which one receiver decoded at least five
  transmitters, take the median across transmitters. Here the receiver's drift is the common part.

Where the low and high medians differ, the event is counted as ambiguous and left out of the shares
(0–1.5% of events). `summarize_census.py` builds the tables. Query text, retrieval time and returned
rows are kept in `results/raw/`, one file per query; the scripts reuse them and do not query again.

Conversions to fractional rate divide by the carrier (dial frequency plus 1500 Hz). They describe the
**carrier**, which is what a receiver has to follow. They describe the reference oscillator only when
the whole carrier is synthesised from one reference. A station that reaches 475 kHz through a
transverter from a 28 MHz radio drifts by the hertz of its 28 MHz stage, so its carrier-referred
fractional rate at 475 kHz is some sixty times its oscillator's. The 136 and 475 kHz rows should be
read with that in mind.

## Results

Shares of events, pooled over the four weeks ([full tables](results/summary.md)):

| Band | Threshold for a nonzero report (carrier-referred) | Transmitter side nonzero | Receiver side nonzero | Transmitter side at the top bin (≥4) and its threshold |
| --- | ---: | ---: | ---: | ---: |
| 3.5 MHz | 1.9 ppb/s | 1.69% of 367,278 | 0.066% of 1,163,315 | 0.216% ≥ 9.5 ppb/s |
| 7 MHz | 0.96 ppb/s | 4.08% of 1,213,286 | 0.309% of 4,382,637 | 0.114% ≥ 4.8 ppb/s |
| 10 MHz | 0.67 ppb/s | 8.18% of 773,578 | 0.567% of 2,361,400 | 0.877% ≥ 3.3 ppb/s |
| 14 MHz | 0.48 ppb/s | 9.33% of 1,442,036 | 1.18% of 3,641,347 | 0.677% ≥ 2.4 ppb/s |
| 21 MHz | 0.32 ppb/s | 11.56% of 327,022 | 1.60% of 560,410 | 0.554% ≥ 1.6 ppb/s |
| 28 MHz | 0.24 ppb/s | 15.35% of 224,473 | 2.62% of 238,388 | 0.895% ≥ 1.2 ppb/s |

What these support:

1. **Transmitting moves the frequency far more often than receiving.** From 1.8 to 28 MHz the share
   of transmissions with a nonzero transmitter-side drift is about five to twenty-five times the
   share of receive intervals with a nonzero receiver-side drift (5.9 times on 28 MHz, 7.9 on
   14 MHz, 26 on 3.5 MHz). The transmitter-side drift is mostly downward on 7–18 MHz and 28 MHz
   (7.1% negative against 2.2% positive on 14 MHz) and near balance on 21 and 24 MHz. Heating after
   key-down would give a consistent sign in many designs; the census has no temperature data and
   does not prove that cause.
2. **Most stations are quiet and a minority drift habitually.** On 14 MHz, 59% of transmitter
   station-weeks never showed a nonzero median, 21% showed one in at least a tenth of their
   transmissions, 9.6% in at least half and 4.8% in at least nine tenths. 6.5% reached the top bin
   at least once. The spread between stations is wider than the spread within one station.
3. **Receivers in steady operation are mostly within a fraction of a ppb per second, with a tail.**
   On 14 MHz, 98.8% of receive intervals were below the 0.48 ppb/s threshold; 0.17% reached
   1.1 ppb/s, 0.042% reached 1.8 ppb/s and 0.013% reached 2.4 ppb/s. Among receiver station-weeks,
   5.3% were nonzero in at least a tenth of their intervals and 2.8% reached the top bin at least
   once. The receiver population mixes GPS-corrected SDRs, TCXO transceivers and plain crystals, and
   the census cannot tell them apart.
4. **Rates of several ppb per second occur during transmission.** On 3.5 MHz, where the search limit
   is highest among busy bands, 0.55% of transmissions changed at 4.4 ppb/s or more and 0.22% at
   9.5 ppb/s or more (search limit 11.4 ppb/s). On 14 MHz and above the decoder cannot see such
   rates at all, so their absence there says nothing.
5. **The shares do not collapse onto one curve of fractional rate** ([table 5](results/summary.md#5-exceedance-against-fractional-rate-all-bands-together)).
   At about 1 ppb/s the transmitter-side share is 4.1% from the 7 MHz first bin, 3.3% from the
   14 MHz second bin, 1.6% from the 21 MHz third bin and 0.9% from the 28 MHz fourth bin. Higher
   reported magnitudes are under-represented. The decoder's limits and the different equipment on
   each band both push that way, and the census cannot apportion them.
6. **Winter weeks show more receiver-side drift than summer and autumn weeks** on 7–21 MHz (14 MHz:
   1.69% in January against 0.96% in July and 1.08% in October). One week per season cannot
   establish a seasonal effect; heating cycles in northern-hemisphere homes are one candidate
   explanation that a longer sample could test.

## Limits

- **Censored above.** Anything faster than the search limit (2.9 ppb/s on 14 MHz, 1.45 ppb/s on
  28 MHz) is missing. The shares at the top bin are lower bounds, and the census cannot supply a
  worst case.
- **Survivorship.** Operators see their own drift on the reporting sites and many fix it. Stations
  that drift too much to be decoded do not appear. The population is biased toward working
  equipment.
- **A linear fit over 110.6 s.** A change that happens in ten seconds and then stops is reported as
  a much smaller two-minute slope, if at all. The census says nothing about rates over windows
  shorter than the signal.
- **Coarse.** The value is an integer. On 14 MHz, "zero" means anything below about 0.48 ppb/s.
- **Peers required.** An event needs five peers, which favours strong transmitters and
  well-placed receivers.
- **Mixed, unlabelled equipment.** Transmitters include GPS-disciplined beacons, TCXO transceivers
  and plain-crystal kits. The census is evidence about the amateur population, and no row of it
  can be assigned to one of the modem's reference classes.
- **One duty pattern.** WSPR transmits for 110.6 s and typically rests for several times that. A
  transmitter held on for an hour, or keyed in short bursts, heats differently.
- **Data quality.** The database is the raw community record and contains duplicates and false
  decodes; medians over five or more peers reduce their effect but do not remove it.
- **Not checked.** Individual stations were not examined, the result was not compared against a
  station with known hardware, and no uncertainty interval allows for the clustering of events by
  station. The per-station tables show how concentrated the drifting events are.

## Reproduction and terms

```bash
python3 -I wspr_drift_census.py
```

```bash
python3 -I summarize_census.py
```

The first command reuses `results/raw/` and sends nothing if every result is present. Delete a file
there to fetch it again; a new retrieval can differ slightly because the database is still receiving
late reports. The 280 census queries of this run scanned 911 million rows and took about ten
minutes with a one-second pause between queries; three further context queries (software versions
and station counts for the October week) are stored beside them.

The service at [wspr.live](https://wspr.live/) is run by volunteers. Its notice allows use for
research and projects on condition that the results are accessible free of charge to everyone, and
forbids commercial use. It asks that queries be filtered by band and time and kept fast. Anyone
extending this census should keep to those terms, and the project should check them before
distributing these tables anywhere that is not freely accessible.

A longer sample, a per-station study that follows named stations with known hardware (for example
stations that publish their transmitter type), and the FST4W modes with their longer signals would
each remove one of the limits above. None was attempted here.
