# AO-73 spacecraft-output evidence for the 2 January 2027 word

## Question and result

Could reduced AO-73 spacecraft output explain the modest SNR measured by the
remote receivers? It remains a possible contributor, but this pass does not
measure transponder output or establish that spacecraft power was low. The
available housekeeping is sparse, shared-PA instrumentation. It has neither a
transponder-state flag nor a calibrated output measurement attributable to the
Matrix word. The observed word was recovered remotely despite weak wide-aperture
SNR. One usable path cannot establish a large reserve.

Available evidence cuts both ways. The operator documented general spacecraft
power issues in 2022, which makes degraded electrical performance plausible in
principle. In this pass, every unique PA sample says the PA data were valid, and
the archived warehouse-mapped forward-power proxy rose during the word (median
158.5 mW during versus 43.3 mW before). However, it had already spiked to
206.9 mW 53 seconds before actual DATA, the PA is shared by beacon and
transponder, and no sampled transmitter output is tied to the Matrix signal.
There is not enough evidence to infer a low-power mode, a low-output command,
or a causal spacecraft-side loss.

## What was sampled, and when

The station record gives the actual DATA opening as **2027-01-02 10:51:28.128
UTC** and playback end as **10:56:14.848 UTC**. The full word spans 286.72 s.
Housekeeping `createdDate` is the warehouse ground-receipt time for the
spacecraft frame. It is useful for approximate alignment. `satelliteTime` is
not usable here because it disagrees with the ground time by days. A warehouse
poll ran about every 25 seconds, while the as-flown telemetry format sends PA
housekeeping every 5 seconds. The archive contains 32 successful requests but
only **24 unique frames**, spaced 20–35 seconds apart. After 10:56:20 the
warehouse returned one cached frame repeatedly. Thus most 5-second PA samples
were never retained in this capture.

`align.py` reproducibly pairs each measured 10.24 s receiver bin with the
nearest unique frame by UTC. The check covers 308 rows across all receiver
sites. Nearest-frame absolute offsets have a median of **5.960 s**, maximum
**11.952 s**. The nearest frame gives context only. The PA power throughout
the bin is unknown. Each aligned row also retains both
original JSON power fields. Run the following from the repository root.

```sh
python3 _ref/satellites/AO-73/20270102-1043/margins/spacecraft/align.py
```

Compare the output in `local-evidence/ao73-margin/spacecraft/` with
[the 24 distinct frames](frames.tsv) and the [bin alignment](aligned.csv).
The latter repeats frames across sites and bins. Use only the distinct
frames for spacecraft statistics. The radio-board RSSI and Doppler are
[command receiver readings](../../telemetry/README.md). Neither measures
the Matrix input to the linear transponder.

At the common 148.48 s audio bin (UTC 10:53:56.608), the nearest
frame was received at 10:53:55, 1.608 s earlier. All three steady remote sites
showed a coincident reduction. In 48 Hz the values were Fort Worth −6.63 dB,
Loveland −4.69 dB, Blumenort −5.44 dB. The nearest PA raw fields were
`txRevPwr=169.4` and `txFwdPwr=32.0` mW. Even if the website's displayed
forward-power mapping is applied, that measurement is not itself a downlink
signal-strength sample. The coincident timing does not establish a spacecraft
power dip. Other common or receiver-specific effects remain possible.

For context, the archived warehouse display mapping gives 12 pre-window frames
(10:46:50–10:51:25) a forward proxy of 39.0 / 43.3 / 206.9 mW (min/median/max),
and 11 in-word frames (10:51:55–10:55:55) 43.2 / 158.5 / 293.7 mW. Median PA
current moved from 41.3 to 76.2 mA. The pre-window peak shows why that increase
cannot be treated as a TX-start signature. The only post-word unique frame is
at 10:56:20. It cannot establish a sustained post-word change. The existing
[telemetry record](../../telemetry/README.md) contains source provenance and
more detailed limits.

## Field meaning and spacecraft context

The [final as-flown FUNcube-1 telemetry specification](https://funcube.org.uk/wp-content/uploads/2010/11/funcube-1-downlink-data-spec_ver1-as_flown.pdf#page=8)
lists reverse PA power before forward PA power in its five-second housekeeping
sequence. The saved JSON preserves `paDTO.txRevPwr` and `paDTO.txFwdPwr`. The
telemetry README records that the warehouse UI displayed forward from
`txRevPwr` and reverse from `txFwdPwr`. Because those conventions conflict by
name, the tables preserve raw keys alongside the UI interpretation. The PA document says this board amplifies both
beacon and transponder signals and senses supply current, temperature, forward
and reverse RF power. These aggregate readings cannot establish Matrix-signal
EIRP, transponder gain or received carrier power.

The operator's [2022 update](https://funcube.org.uk/2022/01/01/welcome-to-2022/)
reported apparent power problems. Battery voltage was
not returning to earlier levels after high-temperature sunlight, with increased
resistance in the charging path suspected. It does not report a reduced PA
setting or a low-output condition on this 2027 pass. All 24 unique captured
frames on this pass report eclipse, no safe mode and valid EPS, RF and PA data.
That rules out an explicit invalid-PA flag in the retained samples, but it does
not prove normal RF output. No explicit `satelliteMode` or `transponderState`
was present.

The [AMSAT AO-73 profile](https://www.amsat.org/two-way-satellites/ao-73-funcube-1/)
quotes nominal transponder output. The [operator's PA board
page](https://funcube.org.uk/space-segment/pa-board/) describes shared beacon /
transponder amplification and station uplink guidance. Neither source supplies
a calibrated receive reference for the test's link budget.

## Comparison and limits

The 31 December 2026 AO-73 pass is a useful same-satellite comparison only at
the observation level. Its Fort Worth recording yielded a word and measured
+3.20 dB in the 20 Hz audio aperture and +0.52 dB in the 48 Hz aperture. No
calibrated PA watts, antenna SWR loss, or radiated power were archived for that
pass. It cannot serve as an output-power baseline. Differences between its
geometry, receive audio, signal path and actual word also prevent treating the
two SNRs as a controlled before/after experiment. No comparable archived
high-rate AO-73 PA telemetry was found in the supplied pass evidence.

The 2 January fine SNR values are known-pattern audio measurements and depend
on receiver, aperture, fitting and tracking. They are not dBm, absolute
spacecraft EIRP, or a direct measure of uplink quality. One local simplex
transmitter and remote receivers cannot separate uplink loss, satellite
transponder gain/output, downlink propagation, vertical-antenna elevation
pattern, nearby terrain, polarization, remote antenna/AGC/filter response, or
recording gain. The station's changed antenna orientation and possibly higher
SWR (operator-reported after the pass) are plausible ground-side factors, but
no calibrated SWR or transmitted RF-power trace exists to quantify their
contribution. SWR alone would not yield realized radiated power without the
radio's foldback behavior, feedline loss, antenna pattern and direction.

**Reduced spacecraft output remains possible.** Ground-side and propagation
losses also fit the observations. The rising aggregate PA proxy during the word weakens a
simple claim that its shared PA was steadily at low output, but does not test
actual transponder gain or distinguish beacon traffic from relayed users.

A discriminating follow-up would retain the five-second raw telemetry stream
without polling loss, time-align it to more than one independent calibrated
receiver, and record calibrated station forward/reflected power, antenna
orientation and a repeated pass with the prior geometry. Those measurements
would still need a calibrated receive chain or a controlled reference to
separate spacecraft output from path and antenna variation.

## References

* [FUNcube-1 as-flown downlink data specification](https://funcube.org.uk/wp-content/uploads/2010/11/funcube-1-downlink-data-spec_ver1-as_flown.pdf)
* [FUNcube PA board description](https://funcube.org.uk/space-segment/pa-board/)
* [FUNcube operator update, 1 January 2022](https://funcube.org.uk/2022/01/01/welcome-to-2022/)
* [AMSAT AO-73 / FUNcube-1 profile](https://www.amsat.org/two-way-satellites/ao-73-funcube-1/)
* [2 January telemetry provenance and samples](../../telemetry/README.md)
* [2 January analog signal measurements](../../strength/README.md)
* [Station playback and radio record](../../station/README.md)
* [31 December AO-73 comparison](../../../20261231-1107/README.md)
