# Cedar Park on 30 m · 29 December 2026 UTC

The IC-7100 transmitted the public Matrix FSK word `ab3pi` eleven times.
Thirty-five complete remote recordings survive, including weak signals,
strong interference and failed decodes. **The decisive comparison was
within the same recording.** In Virginia, four 640 ms sections recovered
both 2.56 s tone transmissions under a matched search. A single coherent
sum over the entire tone recovered one. This led to a new receiver
without changing the transmitted phases.

[Replay from Git](replay.md) · [Radio settings and playback](timing/runs.tsv) ·
[Sites and arrival estimates](timing/arrivals.tsv) · [PCM hashes](recordings.tsv) ·
[Checksums](SHA256SUMS) · [IC-7100 IF response](if/README.md) ·
[Receiver results](../../../../docs/validation.md#coherent-sections-on-30-m)

## What went over the air

AB3PI used the Cedar Park, Texas IC-7100, a vertical intended for 10 m,
USB-D on 10.131200 MHz, USB MOD 44/255 and a −12 dB playback mixer.
The modem supplied 48 ksample/s SSB audio with a 1,550 Hz reference,
16 compact positions spaced 31.25 Hz apart, approximately 10.132250
to 10.132719 MHz RF. Each transmission carried one 10-bit dictionary
word (1004), public amateur key, ordinal zero and FEC channel zero.
A separate Morse identification followed 350 ms of silence. The
receiver searched all 1,024 words and scored the following physical
interval for quiet. Morse identification supplied no decoder input.

The sites recorded actual over-the-air audio. The decodes below used
offline receivers with a known profile, ordinal and approximate arrival.
There was no end-to-end test of live GUI discovery or remote acknowledgement.
The PTT, return to receive, meter readings and restoration times are in
[the station traces](meters/). RF and Po are raw 0–255 controls and
indications. Drive is the digital amplitude relative to the first four
runs. The station lacked a calibrated RF power or path-loss measurement.

| Run | Playback UTC | DATA s | Copies × tone s | RF / peak Po | Drive | Original native outcome |
|---|---|---:|---|---|---:|---|
| first | 09:33:09.565 | 16.384 | 8 × 0.064 | 255 / 62 | 1 | Neither Ohio nor Virginia |
| second | 09:35:05.689 | 40.960 | 4 × 0.320 | 255 / 62 | 1 | W7PUA ranked 1004 first in a separate search only |
| third | 09:40:28.878 | 81.920 | 8 × 0.320 | 255 / 63 | 1 | [W7PUA](air/third-or2.flac) completed |
| fourth | 09:45:40.249 | 163.840 | 8 × 0.640 | 255 / 63 | 1 | [KK6PR](air/fourth-kk.flac) completed |
| live | 10:28:33.817 | 163.840 | 8 × 0.640 | 102 / 56 | 0.5 | [W7PUA](air/live-or2.flac) completed. [KK6PR](air/live-kk.flac) needed the experimental search |
| deeper | 10:35:13.561 | 327.680 | 16 × 0.640 | 46 / 0 | 0.25 | Neither Oregon site. RF output uncertain |
| intermediate | 10:47:34.563 | 327.680 | 16 × 0.640 | 77 / 26 | 0.375 | Neither site. [KK6PR](air/intermediate-kk.flac) ranked 1004 first below cutoff |
| A | 11:53:36.700 | 163.840 | 8 × 0.640 | 102 / 58 | 0.5 | No delivery. Virginia was added later |
| B | 12:00:40.051 | 163.840 | 2 × 2.560 | 102 / 59 | 0.5 | [K1RA](air/B-va.flac) missed |
| B2 | 12:07:45.516 | 163.840 | 2 × 2.560 | 102 / 58 | 0.5 | [K1RA](air/B2-va.flac) completed |
| A2 | 12:14:48.301 | 163.840 | 8 × 0.640 | 102 / 54 | 0.5 | [K1RA](air/A2-va.flac) completed |

All 35 streams reported zero sequence gaps. W7PUA reported 1, 4, 10 and
3 overload flags on fourth, live, deeper and intermediate respectively.
California reported 14 on A. The other complete streams reported none.
W7PUA and KK6PR were unavailable for the final series. A [local FT8
survey](local/ft30.txt) motivated adding K1RA in Warrenton, Virginia.
[Ohio disconnected](timing/B-oh-incomplete.txt) before B and
[Utah returned no samples](timing/intermediate-ut-unavailable.txt) on
intermediate. Unavailable sites count separately from received misses.
The earlier [28 December campaign](../cedar-park-hf-20261228/README.md)
used different runs and sites, even where the playback bytes match.

## What changed in the receiver

| Same Virginia recordings | B | B2 | A2 |
|---|---|---|---|
| [Field-day native narrow carrier trials](analysis/paired/native.txt) | Miss | −1.5 Hz only | Six centres, −2 to +0.5 Hz |
| [Experimental full tone, matched cutoff](analysis/paired/matched.txt) | Miss, 7.81 | 8.58 | 13.93 |
| Experimental four sections, matched cutoff | 12.43 | 13.46 | Already 640 ms |
| [Single ±10.2 Hz search](../../../../docs/validation.md#coherent-sections-on-30-m), short looks → sections | Miss → 11.05 | Miss → 10.67 | 9.66 → 18.13 |
| [Guarded IC-7100 search](../../../../docs/validation.md#scheduled-hf-receiver-checks), broad power → blend | Miss → 10.69 | Miss → 10.64 | Miss → 18.03 |

The experimental matched B trials used 49 carrier centres and an 8.5
threshold in both arms. The [earlier 6.5 experiment](analysis/paired/search.txt)
also accepted B on the full tone. Scores are detector statistics.
Equal numeric cutoffs do not establish equal false-alarm rates. In the
native B miss, the largest [sampled acquisition peak](analysis/paired/snapshots.txt)
was 8.4996 against 8.5. Its payload was unknown. Turning off interference
suppression did not restore B. This supported improving how the receiver
combines evidence while preserving the admission checks.

Commit `8bcf52ee625a33ebd49747916e03e498b1c4fbb7` introduced coherent
sections. Commit `db0941c9` used the actual frequency-grid count, retained
broad evidence for bounded carrier motion and added longer integration
where the declared path permits. Both zero and 0.05 Hz/s guarded searches
recovered all three Virginia recordings. The ordinary section search
already recovered all three. The other twelve recordings in the final
series yielded no additional deliveries. These were replays of existing
samples, with no new transmission.

## Lessons for HF and related receivers

1. **Hold the received samples fixed.** The first wide short-look replay
   missed all 12 initial captures. Full-tone integration delivered the two
   Oregon calls even at zero applied carrier correction. A 129-start scan
   per site on third did not rescue short looks. At longer tone durations
   full-tone coherence became fragile. Use the known tone boundaries,
   then allow for residual carrier, slew, propagation spread and oscillator
   phase noise. The [duration study](../../../algorithms-matrixModem/fsk-hf-section-length.md)
   includes cases where a longer interval lost deliveries.
2. **Separate the scheduled phase from the propagation path.** The keyed
   quarter-turns are predictable. The received phase on each frequency
   can still differ. Retain the power detector for multipath and timing
   uncertainty. The [cross-tone phase retry](../../../../docs/matrix-modem.md#using-scheduled-phase-across-coded-tones)
   is specific to tightly bounded, exact starts. The field recoveries
   above used sections, without an exact start. Four fixed-profile
   transmitter comparisons matched byte for byte. No interception
   probability was measured.
3. **Count a message only after physical completion.** The experimental
   threshold was chosen after seeing live and frozen for later tests.
   On intermediate, KK6PR's leading candidate scored 5.79 against 6.5.
   Pooling estimates raised it only to 5.83. On B+B2, even the right
   [combined leader](analysis/paired/paired.txt) at +6 dB added background
   scored only 6.21. Combining those repeats used twice the DATA energy
   and depended on identical addressing and waveform. Preserve the misses,
   quiet tails, shifted-time controls and trials that produced wrong leaders.
4. **Test intermediate interference strengths.** A stationary line could
   spoil acquisition below the point where the guard engaged. A more
   aggressive filter recovered many weak cases and lost a strong one.
   Compare both directions on the same inputs, including long wanted
   tones that can resemble persistent interference. See the [stress
   results and IF response](if/README.md). A receiver's nominal passband
   can substantially overstate the usable weak-signal bandwidth.
5. **Keep clock, sensitivity and link-budget claims separate.** Distant
   receivers mix transmitter error, local tuning, sampling error and
   ionospheric motion. The [two-site offset check](analysis/deep/recheck-air.txt)
   helped an experimental KK6PR decode. It cannot isolate the transmitter.
   A disciplined reference cannot remove path Doppler. The longest
   [simulated results](analysis/deep/methods.md#full-simulated-propagation)
   used assumed power, noise and channels. They do not measure live
   2 mW performance.

For a receiver change, record the profile, address, actual rates, tested
time and frequency ranges, work, memory, candidate and runner-up, input
gaps and scored quiet. Compare the same files before and after, then
use independent observations to estimate reliability. A site, time shift
or noise mixture reusing the same transmission is not an independent
trial. A new completion on a historical miss warrants checking the word,
ordinal, arrival and quiet evidence before updating the result.
