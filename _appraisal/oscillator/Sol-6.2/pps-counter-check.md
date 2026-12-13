# Apparent slew in a public GPS-gated counter trace

This is a small reanalysis of existing observations from one Arduino Due
microcontroller timing chain in Plochingen, Germany. The archive's
primary purpose is mains-frequency measurement. In its raw TLV data,
type-1 records give the number of local nominal 42 MHz timer ticks
between GPS 1 PPS events. The GPS measurement is used for calibration
during later processing. An increment in the counter readout combines
the local oscillator, PPS edge timing and capture electronics. The
archive does not map those contributions individually or log the
oscillator's temperature or enclosure events. [Duerr, Mains Frequency,
CC BY 4.0, version 2022-week38to44](https://doi.org/10.5281/zenodo.7315426),
[Acquisition hardware and TLV record definitions](https://github.com/duerrfk/mainsfrequency#recording-raw-data-records-tlv-files)

## Method and access

Use only bytes 0–2,097,151 of `data-raw-2022week38.tlv`. The file starts
at a TLV record boundary. The full weekly file is about 124 MB.
The first 7,200 consecutive record positions are partitioned into two nominal
one-hour blocks, with estimates at 1, 5, 30 and 300 s. Consecutive groups
of g measurements give two adjacent g-second average frequencies.
Take the magnitude of their difference and divide by g. For example,
at g = 1, a difference of one count is 1/42 ppm/s, about 0.02381 ppm/s.
Slide the pair of gates by one record to detect excursions. The
windows overlap and their percentiles describe these blocks alone.

From the repository root, the bounded retrieval and check are

```sh
trace=_appraisal/oscillator/Sol-6.2/.duerr-week38-prefix.tlv
curl --fail --silent --show-error --max-time 30 --max-filesize 2097152 \
  --range 0-2097151 --output "$trace" --write-out '%{http_code} %{size_download}\n' \
  https://zenodo.org/records/7315426/files/data-raw-2022week38.tlv
sha256sum "$trace"
python3 -B _appraisal/oscillator/Sol-6.2/pps_counter_check.py "$trace"
```

The observed HTTP result was `206 2097152` with range
`0–2097151` of 123,848,516 bytes. The exact prefix SHA256 is
`62846a30f995bf877055b8998e800d63ae63295340f5a2b2032fd2f595a02c96`.
The first host stamp was 2022-09-20 00:00:00.816680 UTC. The prefix
contained 8,779 type-1 records and the recorded host span was
8,777.472 s, close to their nominal first-to-last span of 8,778 s.
Host stamps are approximate and the agreement is a coarse acquisition check.
The bounds refer to record positions at nominal spacing.

The initial analysis rejected the prefix after finding counts more
than 0.5% from nominal. Examination showed ten such counts in five
adjacent pairs, ranging from about 37.8 to 46.2 million. They appear
at roughly 1,537-record intervals. This pattern warrants a check of
the PPS capture and timing path before any oscillator interpretation.
The recovered analysis treats those ten records as invalid and omits
any comparison touching one, preserving record positions and filling
no gaps. This threshold flags gross outliers in the acquired gate
counts. Plausible smaller errors and ambiguous short spikes remain
in the results.

## Observed statistics

| Block | Gate, s | Usable comparisons | Median, ppm/s | 95th percentile, ppm/s | Max, ppm/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 1 | 3,593 | 0.02381 | 0.23810 | 8.5714 |
| 1 | 5 | 3,569 | 0.00095238 | 0.0095238 | 0.34190 |
| 1 | 30 | 3,419 | 0.000079365 | 0.00050265 | 0.010873 |
| 1 | 300 | 1,799 | 0.0000082011 | 0.000089709 | 0.00017011 |
| 2 | 1 | 3,593 | 0.02381 | 0.047619 | 0.64286 |
| 2 | 5 | 3,569 | 0.00095238 | 0.0057143 | 0.026667 |
| 2 | 30 | 3,419 | 0.000079365 | 0.00029101 | 0.00071429 |
| 2 | 300 | 1,799 | 0.0000042328 | 0.0000089947 | 0.000012434 |

The maximum one-second comparison in the first hour touches a
single gate of 41,998,940 ticks, flanked by two gates of 41,999,300
ticks. The apparent 8.57 ppm/s excursion and its immediate return
are retained because the reported channels cannot attribute it
to a real change of the crystal. The 1 s medians of both blocks
sit at one count difference. The much smaller reported 300 s
maxima reflect a different observable after averaging. A bench
test intending to validate the modem's rates must resolve the
chosen gate, distinguish capture faults from frequency changes,
and test smaller excursions using a traceable phase/frequency setup.

This analysis estimates apparent finite-gate rates for one microcontroller
installation. The possible influence of PPS timing, missing temperature
telemetry and no instruments observing the oscillator independently
prevent extraction of a crystal derivative bound. It does not measure
a typical PC audio clock, a compensated RF oscillator, a CB or ATS
receiver, or a disciplined 10 MHz output. Do not use its maximum as a
Matrix default. The raw prefix is re-obtainable from the cited archive
and can be removed once the calculation and checksum are verified.
