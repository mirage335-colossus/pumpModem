# TO-108 status and measurements

Labels: **measured here**, **reported** by a named source, or **inferred**.

## Published facts

| Item | Value | Source |
|---|---|---|
| Identity | CAS-6 / TIANQIN-1, call sign BJ1SO, 35 kg, launched 20 December 2019 | [AMSAT][a] |
| Uplink | 435.270–435.290 MHz, LSB or CW | [AMSAT][a] |
| Downlink | 145.935–145.915 MHz, inverted; uplink + downlink = 581.205 MHz | [AMSAT][a] |
| Transponder output | 20 dBm design | [AMSAT-UK][uk] |
| CW beacon | 145.910 MHz, 17 dBm design | [AMSAT-UK][uk19] |
| Telemetry | 145.890 MHz, 4.8 kbit/s GMSK | [AMSAT][a] |

## Reported history

- **20 June 2020.** The operator, Alan Kung BA1DU, reported the antennas
  deployed and the transponder on. Because of "some OBC failures" (onboard
  computer), only carriers were sent on both beacon frequencies ([AMSAT-UK][uk]).
- **June 2020.** The relay ran about 2 s on and 5 s off. Quick contacts were
  completed ([AMSAT-SM][se]).
- **April 2021.** European tests found it on for minutes at a time, still
  intermittent. It was working when the beacon transmitted continuously
  ([AMSAT News Service][ans]).
- **April 2025 and later.** AMSAT pages still give 2 s on and 5 s off, with the
  cause under investigation ([satellite page][a], [linear list][live]).
- **December 2026.** Orbital Radar says TO-108 was heard "today"
  ([page][or]). That claim is weak; see [below](#the-heard-today-reports).

**So unusable telemetry is expected.** It has been reported since the
transponder was first switched on. It says nothing about your receiver.

No source was found that reports a recent change in the relay's translation
frequency. One operator's list gives a +0.8 kHz tuning correction, with an
unclear sign convention ([earlier note](../../../satellite/Astra-6.3/satellite-frequency-stability.md#to-108)).

## Which object is TO-108?

CelesTrak labels **44879** "TIANQIN 1 (CAS-6)" and 44881 "TIANYAN 01".
AMSAT, SatNOGS and the satellite's operator use **44881**. The two pass Cedar
Park more than an hour apart, so a wrong choice would explain total silence.

**Measured here: 44881 is right.** SatNOGS corrects its waterfalls for the
Doppler of 44881. A carrier on that object appears as a vertical line. Across
2020–2024 the beacon is vertical and within about 0.35 kHz of 145.910 MHz at
stations on several continents. A carrier on the other orbit would bend.
The available orbital predictions for 44881 therefore suit this purpose.

## The beacon cycle

**Measured here** from [SatNOGS](https://network.satnogs.org/) waterfalls. The
period is the first strong autocorrelation peak of brightness along the beacon
line. "Strength" is the whole-pass sum in robust standard deviations, so it
compares images, not calibrated power.

| Date | Waterfalls showing it | Strength | Repeat period |
|---|---:|---:|---|
| June 2020 | 6 of 6 | 9–60 | **6.8–7.1 s** |
| April 2021 | 5 of 6 | 11–46 | None clear; long on periods with gaps |
| June 2022 | 5 of 6 | 13–57 | **14.2–14.6 s** |
| June 2024 | 6 of 6 | 12–44 | **20.9–21.3 s** |
| June 2025 | About 5 of 11 | 5–6 | **About 23–24 s**, weak evidence |
| 24–29 December 2026 | 0 of 21 as a steady line; 1 pass with matching bursts | below 5 | About 85 s, one pass |

The June 2020 value matches the reported 2 s on and 5 s off. That agreement
supports the method. The samples were chosen for visible or high passes, so the
counts are not reception probabilities.

![One 2024 pass, showing five restart cycles](figures/restart-cycle-2024-06-05.png)

*5 June 2024, PE0SAT-32, [observation 9648000](https://network.satnogs.org/observations/9648000/).
Time runs upward. The center line is 145.910 MHz.*

Each cycle in that image has the same order:

1. The 145.890 MHz carrier appears and **sweeps upward by about 6 kHz in about
   6 s**, roughly 1 kHz/s.
2. A block shaped like modulated data replaces it, about 145.886–145.896 MHz,
   for 5–9 s.
3. At the same moments a wide, weaker block covers about 145.911–145.933 MHz.
   That overlaps the relay's output band.
4. Everything drops, the beacon briefly breaks up, and the cycle restarts.

![Beacon chopping in 2024, 2021 and 2020](figures/restart-cycles-2024-2021-2020.png)

*Left to right: June 2024, April 2021, June 2020. The sweeps at left are the
145.890 MHz carrier and the vertical line is the beacon.*

**Inferred.** This looks like equipment that powers up, begins its tasks, then
resets. A watchdog, a supply that collapses under load, or a software fault
could all do that. The images cannot separate them. The wide block may be the
relay switching on, or it may be spurious output. If it is the relay, it was
open for only **5–9 s of each 21 s**.

**Two consequences for the relay, neither confirmed:**

- The reported "erratic frequency" may be the carrier settling after each
  restart. The 145.910 beacon stays within one or two 80 Hz pixels while the
  145.890 carrier sweeps. The relay's oscillator could behave like either.
- The 145.890 line was also centered differently by date: near −4 kHz in June
  2020 and +1 kHz in April 2021. Search several kHz around it.

## 27 December 2026: probably heard

![Two stations on the same pass](figures/sofia-2026-12-27.png)

*Left: LZ1GNU, [15754200](https://network.satnogs.org/observations/15754200/).
Right: Hadji Boby, [15754136](https://network.satnogs.org/observations/15754136/).
The images are not aligned in time.*

| Station | Bursts near 145.910 MHz, UTC (4 s sums) | Offset |
|---|---|---|
| LZ1GNU | 08:58:33–43, 08:59:56–09:00:13, 09:01:16–38, 09:02:49–58 | −0.24 to −0.40 kHz |
| Hadji Boby | 09:00:04–08, 09:01:24–40 | −0.24 to −0.40 kHz |

**For:** the listed sites are about 165 km apart. Two bursts agree in time and
offset. LZ1GNU showed −0.12 to −0.27 kHz in June 2025. The spacing is fairly
regular at 80–93 s.

**Also seen:** both images show three short patches about 1.5 kHz wide, near
145.917–145.919 MHz and about 43 s apart. That is inside the relay's output band.
Their source is unknown. They could be another satellite's packets, or something
passing through TO-108.

**Against:** it is one pass. Both stations belong to the same club and may share
a configuration or a local source. No call sign was decoded. The same stations
showed nothing on 27 December at 19:50 or 28 December at 09:11. A single burst
on 24 December at 08:18:02 is weaker support.

Treat it as the best current lead. If it is right, a pass offers roughly **six
to nine openings**, each perhaps 5–20 s long.

## The "heard today" reports

[Observation 15749942](https://network.satnogs.org/observations/15749942/) is
the 28 December report behind "heard today". Its image shows no line on the
satellite's track. Its two decoded files hold 11 and 15 bytes, which is
consistent with a decoder triggering on noise. An observation marked
"with signal" on 26 December shows a sloping line, which is a ground source.

**How to tell them apart:** in a Doppler-corrected waterfall a satellite carrier
is vertical. A fixed ground carrier bends by about 6.8 kHz over a high pass at
145.9 MHz. Most December traces bend.

Four waterfalls centered on 145.925 MHz, from one station in Mexico in November
and December, were inspected by eye. They show only bending traces.

## Earlier attempts from this station

- [27 December](../../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md):
  a 131 s interleaved message at nominal 35 W gave no words at two sites.
- [28 December](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md):
  two 57 s messages gave no words at three sites, and no beacon was confirmed.
- [22 December](../../../satellite/Astra-6.3/jo97-to108-field.md): three FT4
  calls at about 2 W, with no reports.

These are what an opening of 5–20 s in every 85 s would tend to produce. They
do not show that the relay is dead, or that its frequency has moved.

## How the measurement was made

Each image was reduced to brightness, flattened by column and row, and summed
along a track. The [three-track test](calc/waterfall_three_tracks.cpp) compares
44881, 44879 and a ground source. Its 44879 column is valid only for the 2026
images. The [beacon test](calc/waterfall_beacon_test.cpp) looks within
±0.45 kHz, and the [burst test](calc/waterfall_bursts.py) sums 4 s at a time.
Results: [2020–2025](calc/beacon-2020-2025.out.txt),
[December 2026](calc/beacon-december-2026.out.txt).

Limits: 80 Hz and 0.1–0.5 s pixels, color-compressed levels, unknown station
sensitivity, and burst thresholds chosen after seeing the images.

[a]: https://www.amsat.org/two-way-satellites/to-108/
[live]: https://www.amsat.org/live-linear-satellites/
[uk]: https://amsat-uk.org/tag/cas-6/
[uk19]: https://amsat-uk.org/2019/12/19/camsat-cas-6-satellite/
[se]: https://www.amsat.se/2020/06/28/cas-6-to-108/
[ans]: https://www.amsat.org/ans-108-amsat-news-service-weekly-bulletins-for-april-18-2021/
[or]: https://orbitalradar.com/amateur-radio-satellites/to-108
