# TO-108 daylight pass, 29 December 2026

**No confirmed return of `ab3pi`, matching fragment, beacon opening or usable
frequency correction.** The station played the whole Matrix word, three
pairs of markers and 44 survey tones. Twelve audio channels at three sites
recorded the test. The strongest apparent survey return crossed a persistent
line at Fort Worth during one probe. It gives no reliable reason to retune
the satellite entry.

[Restore and rerun](../../calculations/to108-day-20261229/README.md) ·
[Original inputs](inventory.tsv) · [Stream audit](capture-audit.tsv) ·
[TO-108 research](../../../../satellites/TO-108/README.md) ·
[Earlier eclipse pass](../to108-matrix-20261229/README.md)

## What was tested

The [Terra investigation](../../../../satellites/TO-108/Terra-6.1/README.md)
separates an unknown input filter from a translation error. The
[Opus investigation](../../../../satellites/TO-108/Opus-5.6/README.md)
identifies possible intermittent openings and recommends repeated visits
with concurrent beacon observations. We tested both during illumination.
The [AMSAT listing](https://www.amsat.org/live-linear-satellites/) gives
435.270–435.290 MHz and inverted 145.935–145.915 MHz, with intermittent
operation. The [status snapshot](amsat-reports.json) from the
[720-hour query](https://status.amsat.org/api/v1/reports.php?name=TO-108_%5BU%2Fv%5D&hours=720&limit=100)
contained just one 15 December “Not Heard” observation. Neither source
guarantees reception at any frequency.

All times below are UTC. Local time was CST, six hours earlier. The
[orbital elements](AMSAT-GP.kvn) for 44881 have epoch 05:38:36.522816.
The [predictions](geometry.txt) place Cedar Park rise at 17:30:35, maximum
30.39° at 17:36:37 and set at 17:42:39. Predicted illumination was full.
Fort Worth, Alamogordo and North Texas peaked at 31.51°, 86.42° and
32.76°. See [site coordinates](../to108-matrix-20261229/orbits/sites.tsv)
and [per-second tracks](orbits/). WV and NY were forecast alternatives
only. Doppler uses the Cedar Park uplink and each receiver's own downlink.
All quoted probe frequencies are in the spacecraft frame. Actual dial
values differ because of Doppler and sideband audio.

| Start | Executed waveform | Evidence |
|---|---|---|
| 17:34:50.440, 17:35:12.440, 17:35:34.440 | 435.275, 435.284 and 435.280 MHz respectively. Each held 4.65 s, paused 280 ms, then stepped up 375 Hz for 5.35 s. Each ended with Morse AB3PI. | [Schedule](timeline.tsv) and [station readbacks](station-live.log) show three verified TX/RX cycles, 684,640 PCM frames each. |
| 17:35:57.440 | 435.280 MHz center, expected 145.925 MHz. Matrix DATA continued through 17:36:53.760, followed by a gap and Morse ID through 17:36:57.743. | [Plan](plan.txt), [tone reference](reference.tsv) and [exact PCM](station/bank/MATRIX.s16). Host playback began at 17:35:57.422. All 2,894,560 frames were submitted. RX was verified at 17:36:57.918 and release at 17:36:58.920. |
| 17:37:23.440 | 11 points from 435.205 to 435.355 MHz, 15 kHz apart. Four half-second transmissions per point and one matched silent visit. Ended with Morse AB3PI. | [Survey plan](grid-plan.txt), [waveform schedule](grid-timeline.tsv) and [execution log](grid-live.log) show all 44 tones and ID drained. RX at 17:38:30.524. Release and mixer restoration at 17:38:31.583. |

Survey slot `j` starts at Unix time `1798565843.440 + 1.15*j`. Apply
`[0,-2,1,-3,2,-1,3,-5,4,-4,5]` times 15 kHz to 435.280 MHz, repeating
every 11 slots. Revisits were 12.65 s apart, or 25.30 s across the blank
cycle. Short openings can fall between every visit to a given frequency.
Slots 22–32 omitted tone audio while in the keyed survey
sequence. These are matched blanks, with no independent proof of RF
silence. Slot 55 is the ID. Only the center survey point falls inside
the published input band. The earlier marker pairs tested additional
in-band points. This discrete survey leaves gaps and covers 150 kHz of
span. No continuous 430–450 MHz sweep was made.

The IC-7100 used LSB-D, RF 255/255 (nominal 35 W UHF maximum), USB 44
and paired PCM 120/128 (−8 dB). The [first unkeyed check](preflight-serial.log)
rejected the device suffix. The [paired check](unkeyed.log) then passed.
The four main drains returned −11 with ALSA state 1 (SETUP), full frame
counts and confirmed RX. The station recognized that terminal state.
During DATA, 67 raw Po samples ranged from 102 to 197, median 174, ALC
55–77. There were 265 dial acknowledgments, largest interval 411 ms.
The meters and host timestamps cannot establish radiated power, antenna
gain, distortion, precise RF timing or acceptance aboard TO-108. No local
RF reference was captured.

The [forecast](forecast.txt) could not meet the normal 13 dB reserve
with the assumed 0 dBi model. Relaxing the target to 0 dB gave 4.80 dB
modeled minimum margin to FW at the chosen start. NM's 9.43 dB estimate
used a proposed start 5.12 s later. Both are estimates. The actual word
used Public Amateur, FEC 0, address 702564749, payload 1004, 31.25 baud,
62.5 Hz tone spacing, 55 copies and 1,760 placements in 56.32 s. The
interleaved depth was five. The later survey overlaps two of the five
prospective quiet slots through 17:41:35.360. Replays retained those
samples and all IDs.

## What was recorded

The [monitors, audio and timing](captures/) preserve 48 kHz mono USB with
requested passband 90–23,000 Hz above each Doppler-tracked dial. Each main
channel used 145.913500 MHz. Additional nominal dials were as follows.

| Site | Other dials in MHz | Audio format |
|---|---|---|
| FW, Ham Encounters | 145.880, .893, .934, .993 | signed 16-bit little-endian PCM |
| NM, KD5OH | 145.888500 | OpenWebRX IMA ADPCM |
| NTX, KWolf | 145.844, .864, .954, .975 | OpenWebRX IMA ADPCM |

Together these audio windows span approximately **145.84409–146.016 MHz**
during DATA and the survey. Only the middle has three-site redundancy.
The five outer extensions began during LOW. [NM-high](captures/NM-high.monitor)
received server backoff and recorded zero bytes. The three main streams
continued beyond set until 17:46:10. [NTX](captures/NTX-wide.monitor)
confirmed restoration of its original 40 m profile. Each recorder logged
its scheduled end and final byte count. WebSocket close codes include
1006, so the [cursor audit](capture-audit.tsv) is important. The maximum
packet interarrival time was 2.299 s at NM-wide. Packet arrival and tuning
acknowledgments do not timestamp the actual RF samples.

The three main channels also have 4,096-bin display spectra. FW and NTX
cover 2.048 MHz each and NM 3.2 MHz. Auxiliary channels have no waterfall
data. Display power lacks coherent phase. The separate audio windows cannot
reconstruct wideband complex RF. See the [FW](analysis/FW-pass.png),
[NM](analysis/NM-pass.png) and [NTX](analysis/NTX-pass.png) audio spectra
around the markers and Matrix word.

## Findings

**Word and fragments.** Native 400 s replays at the nominal frequency gave
zero decisions and zero receiver input gaps at [FW](analysis/FW.final.native),
[NM](analysis/NM.final.native) and [NTX](analysis/NTX.final.native).
That counter measures the native replay input only. A [synthetic control](analysis/synthetic.log)
and a [strong injected control on recorded NM audio](analysis/NM-injection.log)
both recovered word 1004 and completed. The latter used a +10 dB increment
over the synthetic reference, +281.25 Hz, +96 ms and 2 s on in each 7 s.
It shows a working processing path for that injection. It gives no
calibrated sensitivity or proof of a real signal.

The [tone search](analysis/word/README.md) tested either sense, 32, 64,
128 and 1,760 tones, ±1 s lag, nominal and logged tuning, and off-time
comparisons. Early nominal and dial-corrected inverting peaks were −4.625
and −8.344 kHz. With the [complete packet histories](analysis/word/closed/pool-results.txt)
the chosen neighborhoods moved to −3.078 and +7.313 kHz. Both fell below
their corresponding earlier control maximum. The packet-derived start
estimates changed by milliseconds with additional data. Neither maximum
is stable enough to select a new tuning. Fourteen additional 115 s native
replays at selected inverting frequencies and lags produced zero decisions.
Short [drift](analysis/NM.0.drift.tsv)
searches included ±2 kHz/s and 0.512–2.048 s segments. The [2-in-7 search](analysis/FW.0.gate.tsv)
favored +7,700, +6,025 and −9,850 Hz at FW, NM and NTX respectively.
FW and NM both had higher maxima off-time. The five Morse ID searches
also selected different frequencies across sites. No common timed pattern
survived these comparisons.

**Timing sensitivity.** The [packet clocks](analysis/timing/packets.tsv)
at NM-wide and NM-beacon showed apparent slopes of +766 and +761 ppm.
FW and NTX were within 4 ppm. Treating the NM trend as a sample-rate
error would shift timing by about 43 ms in one word, longer than a
32 ms tone. A growing transport queue could give a similar result. The
[fixed-line fit](analysis/timing/NM-145929167.txt) suggested a 0.40 s
overall delay adjustment for one NM line, with substantial variation
across time and other lines. Site lag disagreement alone cannot settle
whether TO-108 relayed a signal.

Widening the NM survey search from ±0.2 s to ±1 s retained the same
strongest 20 Hz main-site sum, 581.160850 MHz, now +4.67 dB. The published
sum gave −0.03 dB. A separate ±3 s lag search of NM found 4.6031 for the
best inverted word, below the 4.6510 and 4.6825 control maxima. A
[770 ppm correction](../../calculations/to108-day-20261229/README.md#check-the-new-mexico-timing-hypothesis)
put the top inverted contrast at +1,359 Hz and 4.5170, close to the
earlier control's 4.4669. The [compressed and corrected injection](analysis/timing/control.log)
decoded the full message. The [400 s corrected replay](analysis/timing/affine.0.native)
and six 115 s offset checks yielded zero decisions. The two additional
zero-correction comparisons also produced none. These tests establish
no reliable NM timing calibration.

**Markers.** A plausible inversion would move the second branch down
375 Hz at a common translation. The strongest [paired rankings](analysis/markers/on-air/)
disagreed across sites. The same four [FW](analysis/markers/FW-stationary-0.txt)
and [NM](analysis/markers/NM-stationary-0.txt) lines persisted around
145.931951, 145.931383, 145.929167 and 145.929857 MHz during both branches,
the 280 ms gap and off-time checks at −90, +235 and +260 s. Each gap
contains only one 100 ms analysis window. Independent offset fitting can
repeatedly select the same fixed lines. Count neither high spectral
contrast nor an individually optimized step as relay evidence.

**Survey.** For inversion, let the downlink equal the intercept minus the
uplink. With the published 581.205 MHz sum the initial three-main-channel
mean active-minus-blank contrast was +0.73 dB at ±20 Hz. The complete
recordings gave +0.80 dB at ±20 Hz and +0.05 dB at ±100 Hz. These are
averages of selected local spectral contrasts, with correlated trials.
They do not measure link gain.

The initial maximum at 581.160850 MHz was +5.16 dB over 6,916 three-site
intercepts. The complete-file result was +5.04 dB. Only 435.235 MHz
mapped into the three main windows under this hypothesis. Inspect
[slots 3, 14, 25, 36 and 47](analysis/grid/closed/FW.581160850.inspect.tsv).
The strong first visit crossed a fixed [FW line](analysis/FW.slot.tsv)
near 145.924026 MHz. In all 68 consecutive 125 ms windows surrounding
slot 3 and all 68 around blank slot 25, the strongest local peak was within
25 Hz of that ground frequency. The predicted line moved. The other visits
lacked a common switched response. Pooling the wider channels by physical
site reduced the initial contrast to +1.40 dB. Those channels often test
different uplinks and cannot independently confirm that same probe.

The other high sums near 581.288575 and 581.289000 MHz selected only
435.355 MHz in the main windows. [NM](analysis/grid/closed/NM.581288575.slot.tsv)
and [FW](analysis/grid/closed/FW.581289000.slot.tsv) showed strong
near-stationary features through the blank while the predicted RF moved.
The [rank tables](analysis/grid/) include both inversion senses, where a
single visible uplink cannot distinguish them. The two display searches
preferred unrelated offsets, [−125 kHz](analysis/FW-NM.rank) and
[+70 kHz](analysis/FW-NTX.rank), by only 0.48 and 0.24 dB respectively.

**Beacon and power state.** The [two-site analysis](analysis/beacon/final.log)
found no qualifying burst near 145.910 MHz in 4,074 paired windows or near
145.918 MHz in 4,622. The [145.890 MHz pair](analysis/beacon/paired.log)
also had none in 3,694 windows. The check required at least 12 dB at both
sites over at least 2 s, within 150 Hz in corrected frequency. The
[separate sweep test](analysis/beacon/145890-drift.tsv) found no qualifying
+1 kHz/s track. Short, weak or atypical openings remain possible.

## Lessons for the next receiver implementation

Retain per-site packet cursors, calibration uncertainty and actual dial
histories. Freeze the sample time origin for repeatable rankings. Keep
off-time windows at both fixed ground frequencies and Doppler-following
frequencies, and require consistent timing before combining sites. Compare
distinct uplinks at one common intercept before changing the catalog.
A local timestamped RF sample would separate station timing and audio-path
errors from web-receiver delay. A contemporaneous known working relay would
help calibrate that detection path.

The pass cannot separate satellite downtime, an untested input or output,
insufficient two-hop signal, antenna pattern or polarization, station
frequency or timing error, and missed acquisition. Illumination alone did
not produce a confirmed return. The [147 original inputs](inventory.tsv)
total 695,096,982 bytes. Keep the full recordings as research measurements
because the timing, interference and translation questions remain open.
A list of peaks cannot support a different synchronization model or
remeasure a fragment.
