# Clock pair in one laptop

12 December 2026 · measurement on one machine · [results](results/run-2026-12-12.summary.md)

A PC contains at least two independent free-running crystals: the 32.768 kHz tuning-fork crystal of
the real-time clock (RTC) and the megahertz crystal from which the processor's time-stamp counter is
derived. Timing one against the other needs no reference and no hardware, so anyone can repeat it.
This run asks how far and how fast that pair moves in a ThinkPad during ordinary use.

It is one machine on one evening. It shows what can happen, with a measured rate and its
uncertainty. It does not show what is typical, and it does not measure an audio sample clock or a
radio.

## Method

- `rtc_tsc_logger.py` reads `/sys/class/rtc/rtc0/since_epoch` (the `rtc_cmos` driver) and stamps each
  change of the seconds count with `CLOCK_MONOTONIC_RAW`, which the kernel derives from the
  time-stamp counter and never steers. A read that arrives while the RTC is updating blocks until
  the update ends, and an ordinary read takes about 31 µs here, so each second boundary is located
  to a few tens of microseconds. The logger sleeps until 4 ms before each expected boundary and
  then polls; it uses well under one percent of a core. It records every readable `hwmon`
  temperature every ten seconds.
- `analyze_pair.py` splits the series where the boundary phase jumps (the kernel rewrites the RTC
  about every eleven minutes while network time is synchronised, which resets the RTC's divider),
  fits a straight line to each window of 30, 60, 100 and 300 s inside a segment, and reports the
  slope as the pair's fractional offset with its one-sigma uncertainty from the scatter. The rate of
  change is the difference between consecutive windows divided by the spacing of their centres.
- `ntp_state_logger.py` records the kernel's network-time discipline state every ten seconds
  (read-only). It was meant as a coarse third clock to show which crystal moved.
- `cpu_load_step.py` applies a heating step by loading several processor cores for a fixed time and
  stamps its start and stop. It was **not run** in this pass. Ordinary use already swung the
  processor sensor between about 36 and 86 °C, and a deliberate load would have disturbed
  timing-sensitive work running elsewhere on the machine.

The quantity reported is `y = (RTC rate − system rate) / nominal rate`.

## Results

The run covered three hours on the evening of 12 December 2026: 10,775 second boundaries over
10,800 s, split into three segments at RTC rewrites (longest 8,179 s). The processor sensor
(`k10temp:Tctl`) ranged over 36.1–85.5 °C (mean 47.7), the drive over 51.9–64.8 °C and the wireless
card over 38–65 °C. All tables are in the [run summary](results/run-2026-12-12.summary.md); the
figures below are copied from it.

**Offset.** Over 30 s windows `y` ranged from −12.7 to +4.2 ppm (median −1.1): the pair spanned
about 17 ppm in three hours of ordinary use.

**Rate of change between consecutive windows** (ppb/s):

| Window | Timing noise, 1σ | Median | 90th percentile | 99th percentile | Largest (in units of its σ) |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 30 s | 8.8 | 13.3 | 40 | 120 | 139 (13.6σ) |
| 60 s | 1.6 | 8.0 | 28.8 | 60.8 | 65.9 (29σ) |
| 100 s | 0.50 | 6.6 | 24.5 | 41.7 | 47.9 (48σ) |
| 300 s | 0.10 | 4.4 | 12.1 | 26.1 | 26.1 (148σ) |

At 30 s the median is barely above the timing noise, so only the tail of that row is resolved. From
60 s up every row is resolved. The largest rate falls as the window grows, from 139 ppb/s over 30 s
to 26 ppb/s over 300 s, which is what heating events of a minute or two would produce.

**Excursion against time apart** (largest change between two 100 s averages): 4.8 ppm at 100 s
apart, 8.5 ppm at 300 s, 10.1 ppm at 1000 s, 13.8 ppm at 3600 s and 13.0 ppm at 7200 s. As mean
rates these are 48, 28, 10, 3.8 and 1.8 ppb/s. The excursion grows only from 8.5 ppm at 5–10 minutes to 13–14 ppm at one
and two hours: the pair stays inside a band set by the temperature range, so a single rate
charged over a long word would overstate it, as the
[excursion-mask calculation](../excursion-mask/README.md) expects for thermal motion.

**Temperature.** A straight-line fit of `y` on the processor sensor gives −0.545 ppm/°C (correlation
−0.81). Passing the sensor through a first-order lag improves the fit: the best single lag is 240 s
(−0.88 ppm/°C; residual 1.35 ppm rms against a spread of 3.71 ppm), and two paths of 45 s and 600 s
leave 1.09 ppm rms. The best lag changed as the run grew (45–60 s in the first partial check, 450 s
after one hour, 240 s over three hours), so it describes this run loosely and is not a time constant
of any part. For comparison [derived: 2 × 0.034 ppm/°C² × ΔT], a tuning fork 15–25 °C above its
turnover has a slope of −1.0 to −1.7 ppm/°C, and an AT crystal near room temperature 0.2–0.3 ppm/°C.
The measured −0.5 to −0.9 ppm/°C against a sensor that runs hotter than the board is consistent
with the tuning fork moving, but does not show it.

**Network time.** Over 2.83 h of the run the kernel's frequency correction took six values: +8.44,
+8.59, +10.78, +19.97, −27.42 and −16.79 ppm, with offsets of 0.6 to 80 ms at the updates and two
switches into frequency-locked mode. These are the time service reacting to a few samples on a
jittery path at long polling intervals, not the system crystal moving by 47 ppm. As expected, the log
cannot serve as a third clock at this scale and does not say which crystal moved.

**What it shows.** In this one laptop, under ordinary use with no deliberate load, at least one of
two free-running crystals moved at 61–66 ppb/s over 60 s windows (99th percentile and largest),
26 ppb/s over 300 s, and up to 139 ppb/s over 30 s. The literature's load-change figures for desktops and servers
(at most 1.8 ppb/s) are for megahertz crystals, and this run does not show that a sound card's or a
radio's crystal behaves like the real-time-clock tuning fork. It does show that a free-running
crystal inside a computer can see temperature rates far above those of the room around it.

## Limits

- **Pairwise.** Neither crystal is a reference. A change of `y` says the two moved apart; it does
  not say which moved, and it cannot see movement they share.
- **Two different kinds of crystal.** A tuning-fork crystal follows a parabola in temperature, with
  a slope that grows by about 0.07 ppm/°C for each degree above its turnover near 25 °C. A megahertz
  AT-cut crystal typically has a few tenths of a ppm per degree near room temperature. In a warm
  laptop the tuning fork is expected to dominate, and the sign of the changes seen here (the RTC
  slowing relative to the system clock as the machine warms) agrees with that. That is an inference
  from the parts' known behaviour, not something this measurement separates.
- **The temperatures are not crystal temperatures.** The sensors are on the processor, the drive,
  the wireless card and the embedded controller. In this machine the RTC logic is inside the
  processor package's companion logic, and its crystal sits on the board nearby; its temperature
  follows the sensors with an unknown lag and attenuation.
- **The third clock is too coarse.** The time service on this host was polling a public server every
  34 minutes over a path with tens of milliseconds of jitter. That cannot resolve a change of a few
  ppm inside an hour, so it does not settle which crystal moved.
- **Rates below the noise column of the results are not resolved.** With about 20–30 µs of timing
  scatter, a 60 s window resolves the offset to roughly 0.1 ppm and the rate to roughly 2 ppb/s; a
  300 s window to roughly 0.01 ppm and 0.05 ppb/s.
- **One unit, one evening, indoors, on mains power.** No statement about other machines follows.

## Reproduction

```bash
python3 -I rtc_tsc_logger.py --seconds 10800 --out results/run-2026-12-12
```

```bash
python3 -I analyze_pair.py results/run-2026-12-12
```

The logger needs only read access to the RTC's sysfs file. On a machine whose RTC is not `rtc_cmos`
the blocking behaviour that gives the timing resolution may differ; check the scatter column before
trusting a rate.
