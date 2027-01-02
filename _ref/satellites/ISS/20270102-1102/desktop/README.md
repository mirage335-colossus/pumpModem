# Unmodified desktop receiver

**The normal GUI displayed the five bytes `ab3pi` on the [−18 dB
centered control](single-center.png). It displayed [no received message](single-air.png)
from the Arkansas pass.** The desktop input was reconstructed IF fed
through Manual RX. See the [station record](../README.md) for the real
hardware run. Its receive path during TX was different.

This is **Manual ISS 437.825 MHz** stripe reception. The same desktop
binary also [verified a recorded SONATE-2 page](../../../SONATE-2/20270101-2343/README.md#ordinary-desktop-confirmation-on-2-january)
using **Replay pass** and the scheduled field detector. The identical
text in the ISS controls was generated separately. Only the SONATE-2
example recovered it from a live relay in these two experiments.

## Setup and limits

Each case used the [same executable](../station/binary.sha256) as the live
station, with its own Xvfb screen, fresh application state and a private
ALSA file input. Bubblewrap provided a private device tree, network
namespace and runtime directory. Only receive controls were exercised.
No transceiver, station audio, external sound server or transmission was
needed for these replays. A preliminary unserved FIFO blocked input
reconfiguration. A writer supplying silence from launch resolved that
setup failure. None of the preliminary setup runs counts as a decode.

Choose Satellite Tunnel, Manual, ISS ARISS 437.825, Live audio, channel 0,
AMATEUR zeros and Auto divider. The Manual default was USB-D.
Under Satellite Predictions → Satellite Tunnel, choose RX scan → IF 12 kHz.
Return to Satellite Tunnel and check for free-running 12 kHz IF, disabled
transmit and an empty received list. In Manual mode the map and dial
preview reflect the current desktop clock. They have no role in the
audio correction. The archived orbit was used in preparing the audio.

Use the [reproduction instructions](../REPLAY.md#reproduce) to make the
[original four inputs](pcm.sha256). For the stronger comparison and
[externally corrected input](corrected.sha256), use these additional
commands in the same shell. The two [0 dB checksums](strong.sha256)
correspond to signed 3 kHz offsets with the same gain reference.

```sh
"$probe" continuous "$out/plus0.raw" 0 3000
"$probe" continuous "$out/minus0.raw" 0 -3000
"$probe" shift "$out/desktop/negative.raw" "$out/corrected.raw"
```

The [shift calculation](shift.txt) uses only the ten-second estimate
from the −12 dB negative input. It applies a continuous opposite phase
rotation to all 3,936,000 samples using centered 127-tap Blackman Hilbert
quadrature, zero extension at the ends and nearest integer PCM rounding.
Peak magnitude was 17741 counts. This step takes place **before** the
GUI. A decode on this file would demonstrate retained information and
the benefit of a measured correction. It would not demonstrate automatic
frequency estimation by the ISS desktop receiver.

Feed each raw file once to the default ALSA capture device, 48 kHz mono
signed 16-bit little-endian. The ALSA file plugin used a null slave,
`file "/dev/null"`, a dedicated FIFO as `infile` and raw format. Keep
silence flowing before and after the file. The [input register](feeds.tsv)
records host delivery times. They measure how long the writer took to
supply the data. They do not prove that every sample was processed.
The input rate and sample ordering in the files remain fixed. Slowing
delivery tests decoding separately from real-time throughput. Multiple
GUI processes shared the CPU in the first comparisons. The
[isolated repeats](#one-replay-at-a-time) used normal timing.

## Transport control

At 48 kHz the [ALSA capture loop](../../../../../src/audio.cpp) can request
2400 **samples**, or 4800 bytes in mono S16_LE. Early replays supplied
only 2400 **bytes** at a time. To test this setup independently, the
same private ALSA file plugin fed `arecord -r 48000 -c1 -f S16_LE -t raw
--period-size=2400 --buffer-size=9600 -d 2` from the stronger positive
input beginning at byte 192000. The [byte comparison](transport.tsv)
first diverged at byte 2400 with short writes. Full 4800 and 9600 byte
writes both reproduced the entire 192000 byte input. This finding is
about the particular software sound device and writer.

The [initial field result](first-live.png), [positive control miss](first-positive.png),
[negative queue error](transport-overflow.png), [first corrected queue
error](corrected-overflow.png) and slower short-write results are excluded
from frequency and sensitivity conclusions. The [early waterfall](first-live-input.png)
confirms that having visible audio is insufficient to validate its delivery.
Two early attempts reported an RX backlog exceeding the four-second
limit. The first corrected attempt ended before the writer finished.
Several simultaneous GUI instances, varying delivery rates and the
short-write error confound any inference about normal station capacity.

Center used the successful 9600 byte write size. For the slower field and
signed comparisons, each private ALSA file plugin also wrote a copy of
its captured samples. The [register](feeds.tsv) records where the
**entire original input** was found in each byte stream, including its
two-second silent prefix. The compared hashes exclude surrounding
silence. This checks sound-device delivery without modifying the app.
The GUI sees 48000 samples per second. The feeder deliberately gives
it extra processing time, about 75 ms for each 50 ms field block and
95 ms for each 50 ms synthetic block. There is no sample resampling or
frequency scaling. Neither a completed write nor a final screenshot
alone proves receiver throughput.

## First valid comparisons

| Input | GUI result | Interpretation |
|---|---|---|
| [Arkansas, no injection](live.png) | No message | [Active waterfall](live-input.png), then empty list after the complete feed. |
| [Centered, −18 dB](center.png) | Public unsigned `ab3pi` | 82 s delivered in about 83 s. Same five bytes as the synthetic test record. |
| [+3 kHz, 0 dB](higher.png) | Public unsigned `ab3pi` | No correction. The [waterfall](positive-input.png) and [native check](plus0.txt) also show a successful control. |
| [−3 kHz, 0 dB](lower.png) | No message | No correction. The [native check](minus0.txt) also missed. |
| [−3 kHz, −12 dB after measured external correction](aligned.png) | Public unsigned `ab3pi` | [Displayed while feeding](aligned-input.png). The external step moved the retained energy back to center. |

The matched 0 dB pair shows a directional difference in the actual GUI.
The recentered run shows that a weaker negative-offset signal can survive
the IF capture and reach the GUI after frequency correction. It does
not establish that Manual RX discovers and applies the correction on
its own. In the [paired native controls](../REPLAY.md#controlled-receiver-measurements)
the known offset was either withheld or supplied at the same reference
level. A nominal 0 dB here describes the reference injection relative
to the selected background. It is unrelated to the station's planning
margin or any measured RF SNR on this pass.

The register uses `air`, `higher`, `lower` and `aligned` for the
full-block repeat runs. `center` used a separate feeder and full-size
write control. Its evidence is [the feeder trace](center-feed.log)
and decoded GUI screenshot, without an ALSA readback hash. All 2400
byte rows are retained only as transport diagnostics. The injected audio stayed
in the offline experiment.

## One replay at a time

For the `single-` entries in the [register](feeds.tsv), start each
test with a fresh private desktop after the preceding replay has exited.
Check the executable hash against the live binary before launch. Write
4800 bytes at a time with an absolute monotonic deadline of start time
plus cumulative input bytes divided by 96000. Pad the last short block
with zero if necessary. Continue sending silence and inspect the receive
list six and eleven seconds after the end. The readback comparison locates
the complete source file exactly once in the ALSA copy and compares its
SHA-256 against the separately recorded input checksum. The byte counts
include two seconds of leading quiet and exclude padding.

At the same 0 dB reference, the [positive offset](single-higher.png)
delivered `ab3pi` and the [negative offset](single-lower.png) left the
list empty. Each trial supplied 82 s in 82.002 s and matched all 7,872,000
bytes. Neither showed a queue error. The different outcomes persist with
normal timing and a single replay process.

After the offline measurement and shift, the [−12 dB negative-offset
input](single-aligned.png) delivered `ab3pi` again in the normal GUI.
The transfer took 82.001 s and matched all 7,872,000 bytes. This times
the already corrected input. It excludes measurement and file conversion.

The [centered −18 dB control](single-center.png) again delivered
`ab3pi` in the ordinary receive list. The transfer matched all 7,872,000
bytes in 82.001 s. This repeat supplies the full readback check missing
from the earlier centered test.

Finally, [Arkansas without injection](single-air.png) supplied all
14,009,548 bytes in 145.942 s. The [waterfall during replay](single-air-input.png)
showed an active input. No message appeared. The nominal Doppler
correction and the selected portion of the recording were unchanged.

All five isolated runs reached their final screen without a displayed
backlog error. The two earlier queue failures did not recur under these
conditions. The repeated trials changed both concurrency and delivery,
so they cannot identify a unique cause for those failures. They show
normal-rate behavior on these specific files. A successful readback
alone cannot establish CPU headroom or service during IC-7100 keying.
