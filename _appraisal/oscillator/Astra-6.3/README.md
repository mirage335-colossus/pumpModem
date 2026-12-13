# Oscillator appraisal · Astra 6.3

12 December 2026. These are archived calculations and reanalyses of public measurements in support of the [research synthesis](../../../_ref/oscillator/Astra-6.3/README.md). No new hardware was instrumented. No candidate has been fitted to the modem or qualified as a shipping default.

| Question | Artifacts | What was checked |
|---|---|---|
| How fast did temperature change on exposed boards? What did an actual GPSDO pair do at different gates? | [Analysis](observations.py) · [full statistics](observations.txt) · [source fingerprints](inputs.sha256) | All nine temperature CSVs and both phase records. Synthetic checks for a ramp, lag cancellation, a geometric sum, gap handling and units. |
| What do these observations imply under explicit assumptions? | [Calculation](bounds.py) · [output](bounds.txt) · [derivations](../../../_ref/oscillator/Astra-6.3/history.md) | 4,913 interval triples against an independent feasibility recurrence, co-timed conflicts, 201 normalized endpoint separations including both extremal switching times, conversion and sampling examples. |
| When does the native guarded search grow or reject a rate? | [Geometry study](geometry.md) · [C++](geometry.cpp) · [24 cases](geometry.txt) | Current production header geometry. Count estimates agree with every admitted materialized bank. These are work counts, without scoring or timing. |
| What would discriminate between candidate defaults? | [Prospective protocol](protocol.md) | Design only. No hardware trial or receiver benchmark is implied. |

The two observed datasets are convenience samples. Statistics here are descriptive and exploratory. A fraction of overlapping windows is an estimate of **occupied record time** under this sampling scheme. It does not count independent environments, devices, starts or communication attempts. The maxima are sampled extrema without extrapolation to a return period.

## Board temperature

[Elsts et al., *Temperature-Resilient Time Synchronization for the Internet of Things*, IEEE TII, 2018](https://doi.org/10.1109/TII.2017.2778746) describe the equipment and trials in the [open manuscript, sensor description and Figs. 9–11](https://e-archivo.uc3m.es/bitstreams/3ea68863-1b80-4c35-84df-cc387c896d63/download). We used the [authors' data](https://github.com/IRC-SPHERE/elsts2017-temperature-data/tree/2dc0ddc069673ec922438198282136cdae778c1a). The SPES-2 boards use a CC2650, a tuning-fork time reference and an HDC1000 sensor read about once a second. The three non-coordinator sensors in each run experienced indoor conditions, direct outdoor summer sun in light plastic enclosures with wind, clouds and later building shade, or chamber cycling. The June 19 outdoor series is particularly relevant to a device on a sunny surface. The coordinator was sheltered. The firmware's synchronization estimates are refreshed intermittently and are unsuitable as direct observations of instantaneous frequency. Only the temperature CSVs enter this calculation.

**Time scale is inferred.** CSV time tags count slots. A nominal 10 ms agrees with approximately 100–105 slots between readings, about 5.34 and 5.52 million slots over the roughly 15 h room and outdoor records and about 0.93 million over the roughly 155 min chamber record. The authors used [10 ms slots in related CC2650 work](https://user.it.uu.se/~atiel485/tsch-microsecond-sync.pdf#page=6). The archive does not explicitly certify the exact configuration of these runs. For a true slot length d seconds, multiply the printed lags by d/0.010 and the printed rates by 0.010/d. Times in the output refer to nominal minutes after slot zero.

All rows carrying a repeated tag are omitted. Any such deletion, or an adjacent spacing outside 50–160 slots, starts a new segment. That interval admits ordinary timing variation around one read per second and excludes roughly doubled gaps. No estimators span a break. For every possible start we take the nearest tagged endpoint to the target lag within 60 slots, breaking ties earlier. A secant uses the **actual tag difference**. Quantiles of absolute values use nearest rank. Minima and maxima preserve sign and their start tag. Restricting to uninterrupted segments can lose transitions near logging failures. The full file gives row, retained and segment counts.

| Environment, three sensor records each | 60 s median magnitude | 60 s 95th percentile | Largest 60 s magnitude | Largest 300 s magnitude |
|---|---:|---:|---:|---:|
| Indoor | 0.010 | 0.030–0.040 | 0.111–0.131 | 0.026–0.044 |
| Outdoor | 0.130–0.150 | 0.874–1.026 | 3.36–4.40 | 1.25–1.60 |
| Chamber | 0.260–0.281 | 1.365–1.625 | 2.16–2.51 | 1.76–1.97 |

Values are °C/min, ranges across nodes. Outdoor node 3 cooled at up to 11.10, 7.42, 4.40 and 1.60 °C/min averaged over approximately 10, 30, 60 and 300 s. Its largest one-minute drop began near minute 299 and the largest five-minute drop near minute 419. Using one exponential warm-up to connect those extrema would manufacture a trajectory. The long drop agrees in scale with the authors' report of over 8 °C in five minutes during cloud cover. The chamber's larger sustained changes coexist with **smaller** extreme one-minute changes than outdoors.

The sensor's quoted ±0.2 °C accuracy is not a calibrated independent noise distribution for these records. Even granting that bound per endpoint, opposite errors permit about 2.4, 0.4 and 0.08 °C/min error at 10, 60 and 300 s. Stable common bias cancels. Quantization, changing radiation bias and sensor lag can behave differently. The smaller indoor numbers may therefore be below what one can resolve absolutely. No rate in this table is asserted for a resonator, a vehicle cabin or an oscillator's frequency.

## Relative phase

Source [KedasProbe, EEVblog, 20 May 2024, setup and attachment](https://www.eevblog.com/forum/metrology/compare-gpsdo-lbe-1420-vs-mini-vs-ocxo-10mhz/). The posted pair is an LBE-1420 against a Mini at 10 MHz, with a separate common-source floor test. The post describes TinyPFA, 50 Ω and attenuators. TimeLab records specify phase, seconds, unit scale, 10 MHz and 0.05 s nominal spacing. Each contains 72,000 values, roughly one hour. The [previous project analysis](../../../_ref/oscillator/Fable-5.2/reviews/review-gpsdo-tcxo-xo-pairs-and-thermal.md) used this same differential record. This is independent analysis of the same bytes, adding the floor check, gate versus lag separation and phase-coherence calculations. It contributes **one** pair, not an additional replication. File hashes are in the output.

The files provide no per-reading timestamp verification, independent lock logs, simultaneous environmental logs or absolute frequency standard for separating the units. We check for increments of at least half a 10 MHz cycle (50 ns), finding none. This does not exclude integer-cycle slips, dead time, smaller discontinuities, aliasing or preprocessing before export. We do not unwrap, remove a trend, zero the mean or discard large readings. Our sign follows the stored series.

For time error x in seconds, form y in ppb as 10⁹ times the change in x over a gate g divided by g. Then difference y estimates separated by h seconds and divide by h. Slide both estimates by one sample at a time. The thresholds below use strict exceedance. The comparison values 0.1 ppb and 0.05 ppb/s come from the current locked TCXO pair and Indoor HVAC entries. A sample that exceeds either numerical comparator may include measurement noise or phase noise that a receiver accounts for separately.

| g / h (s) | Pair peak abs. offset (ppb) | Pair peak abs. rate (ppb/s) | Same-clock peak abs. rate | Pair rates >0.05 |
|---|---:|---:|---:|---:|
| 0.05 / 0.05 | 0.7761 | 14.033 | 0.5996 | 97.76% |
| 1 / 1 | 0.3827 | 0.39964 | 0.001566 | 56.65% |
| 1 / 10 | 0.3827 | 0.04156 | 0.000111 | 0% |
| 10 / 10 | 0.1407 | 0.01792 | 0.0000154 | 0% |
| 30 / 30 | 0.0701 | 0.002685 | 0.0000019 | 0% |
| 100 / 100 | 0.0468 | 0.000403 | 0.0000003 | 0% |

At 1, 10 and 30 s gates, 23.9455%, 0.7744% and 0% of pair offsets exceeded ±0.1 ppb. The same-clock control alone exceeded 0.05 ppb/s for 69.91% of 50 ms differences and none at 1 s. This is strong evidence against identifying the shortest differences with thermal motion. The floor run bounds neither every error in the pair run nor the individual references' noise. Subtracting maxima would be invalid. The [bounded-error calculation](bounds.txt) explores hypothetical timing errors. At ±10 ps per endpoint the 50 ms peak forces no positive lower bound on continuous slew, while the 1 s peak still requires at least 0.3596 ppb/s **if** all residual variation belongs to the frequency path and the error assumption holds.

### Would these changes matter to a coherent observation?

At a hypothetical perfectly scaled frequency F, form v(t) = exp(2πi F x(t)). For a single interval take −20 log₁₀ of the magnitude of the mean v over the aperture. For a repeat separated by L use v(t+L) times the conjugate of v(t). These are rectangular, discrete, equal-weight phase averages. There is no best-bin search, correction, noise, data modulation, channel, clock realignment or resampling. Zero lag in the file labels a single aperture. Examples for the measured pair follow.

| F | Aperture | Repeat lag | Median / 95th percentile / largest loss (dB) |
|---|---:|---:|---:|
| 30 MHz | 10 s | single | 0.0021 / 0.0100 / 0.0242 |
| 30 MHz | 10 s | 30 s | 0.0039 / 0.0156 / 0.0694 |
| 30 MHz | 300 s | single | 0.335 / 1.386 / 1.741 |
| 30 MHz | 300 s | 600 s | 0.107 / 0.438 / 0.504 |
| 430 MHz | 10 s | single | 0.426 / 2.149 / 6.101 |
| 430 MHz | 10 s | 30 s | 0.801 / 3.419 / 30.237 |

At 30 MHz many one-second estimates exceed the comparator while the 10 s coherence loss stays small in this record. At 430 MHz the same time errors matter much more. A repeat can help by cancelling static frequency offset or hurt by including changes in both intervals. A deep near-null makes a maximum especially sample-sensitive. Frequencies here are hypothetical multipliers of this pair's time error. These are neither measurements on a 430 MHz radio nor actual Matrix detection losses.

## Reproduce

The retained text outputs and hashes document the calculation without redistributing the source datasets. From this directory, using Bash, Python 3.13.5 with its standard library and the public sources below, use an empty inputs directory. Changed source bytes must be investigated before comparing outputs. The attachment needs to remain publicly accessible. A failed fetch or checksum is a reproduction failure. No download is needed for the synthetic checks, theory or [native calculation](geometry.md).

~~~bash
set -eo pipefail
python3 -I observations.py --checks-only
python3 -I bounds.py | diff -u bounds.txt -
mkdir inputs
base=https://raw.githubusercontent.com/IRC-SPHERE/elsts2017-temperature-data/2dc0ddc069673ec922438198282136cdae778c1a
for scope in indoors_08_may_2017 outdoors_19_june_2017 temperature_chamber_2017; do
  for n in 1 2 3; do
    curl -fsSL --max-time 25 "$base/${scope}/${n}F_temp.csv" -o "inputs/${scope}-${n}.csv"
  done
done
curl -fsSL --max-time 25 --max-filesize 1500000 \
  'https://www.eevblog.com/forum/metrology/compare-gpsdo-lbe-1420-vs-mini-vs-ocxo-10mhz/?action=dlattach;attach=2227678' \
  -o inputs/tim.zip
sha256sum -c inputs.sha256
python3 -I observations.py | diff -u observations.txt -
~~~

After a successful comparison delete the ten re-obtainable files listed in the checksum manifest and the empty inputs directory. Keep the scripts, hashes and compact result tables as the reproducible research record. Reductions can differ in the last digit across math libraries. During this study all ten checksums matched and repeating both reductions reproduced the retained output. The geometry check used GCC 14.2.0 and C++20 at source revision a9e6b166de5ec364c3f62fa7448c3748131fdd3c.
