# LASARsat receive-only CW investigation

The [chronological tuning experiment](passive-tuning.md) reuses the two
retained recordings below. It freezes the first arc's result, scores the
second, tests restart and repeats the experiment with six older TLEs.

On 21 December 2026 UTC, a single IC-7100 and a fixed vertical antenna were used for a receive-only observation in Central Texas. The recording covered approximately **04:23:07.711339–04:30:42 UTC**. The radio was tuned for the predicted LASARsat downlink. A direct USB CI-V controller recorded tuning changes and restored the original state after the sweep. No transmission was made.

The signal followed a plausible Doppler trajectory with a local frequency correction near **+290 Hz**. The original narrowband analysis produced a first identifier of `DE OK0LSR` with a −38 dBFS amplitude gate. A −34 dBFS gate produced `DE OK0LSA N I S3 FROM LASARSAT AR`. These are separate decoder outputs. The second differs in the identifier and includes uncertain characters. They should never be joined into a single supposedly certain message.

The observed peak reached roughly 40 dB above the local FFT-bin median in the screening analysis. That contrast depends on FFT resolution, windowing and the median band. It is **not** a measured signal-to-noise ratio over the receiver bandwidth. The plausible trajectory and recognizable text support a LASARsat association, while a single station and a fitted offset leave other explanations possible. The observation supplies no evidence of a linear transponder, a working uplink, or two-way communication.

## Mission and frequency sources

- The [mission team](https://lasar.io/lasarsat/) identifies LASARsat, NORAD 62391, and describes its 436.925 MHz GFSK 9600 bit/s AX.25 service. It lists the callsign OK0LSR.
- The [IARU coordination record](https://iaru.amsat-uk.org/formal_detail.php?serialnum=987) includes a CW beacon and digital downlink on 436.925 MHz. Coordination describes a planned service and frequency, and does not certify current operation.
- The [SatNOGS database](https://db.satnogs.org/satellite/62391/) lists the CW beacon and the GFSK entries. Its reception status and decoded-data counts are separate from this observation. The [CW transmitter record](https://db.satnogs.org/transmitter-reviewed-suggestions/9343) provides the record's provenance.

The [AMSAT element file](https://www.amsat.org/tle/current/nasabare.txt) used for this observation contained the following elements. The live file changes with time. The exact pair is pinned in the replay program.

```text
1 62391U 24247Q   26354.52184953  .00029583  00000-0  33963-3 0  9991
2 62391  44.9688 284.6956 0008027 123.5467 236.6196 15.61534853112285
```

## Bounded replay

The [25-second recording](measurements/261221_042424.wav) is an 8 kHz, mono, signed 16-bit PCM excerpt from the radio's 48 kHz USB audio. Its SHA-256 is `ba2f9a697926963c75919597cc9b7fcc362b5d9cb19946b7ded6118f37c17e3a`. It begins at approximately 04:24:24.001339 UTC according to the recorder's sample-time anchor. Absolute audio latency and radio frequency were not independently calibrated. The complete recording and original logs are not retained.

The [native replay](calculations/lasarsat-replay.cpp) uses the public Cedar Park city preset, the pinned elements and the recorded dial changes within the excerpt. It mixes the predicted audio trajectory plus a **fitted** 290 Hz correction, estimates a coherent amplitude in each 10 ms block, applies the selected gate and feeds a synthesized 700 Hz tone into Data Pump's existing Legacy Morse receiver. This is a conditional replay using prior information. It is not a blind search. The public preset and converted audio differ from the original full-rate, site-specific processing, so individual characters can differ.

From the repository root, after building the native development libraries, run

```sh
g++ -std=c++20 -O2 -Iinclude _ref/satellite/Astra-6.3/calculations/lasarsat-replay.cpp \
  -Lbuild/dev -ldatapump_satellite -ldatapump_legacy -ldatapump_legacy_ftx \
  -ldatapump_legacy_sqi -o /tmp/lasarsat-replay
/tmp/lasarsat-replay _ref/satellite/Astra-6.3/measurements/261221_042424.wav -38
/tmp/lasarsat-replay _ref/satellite/Astra-6.3/measurements/261221_042424.wav -34
```

The public-preset replay yielded `DE OK0LSR E AEEE EEETT EEN ROM LASARSAT AR` at −38 dBFS and `DE OK0LSE N I EE3 FROM LASARSAT AR` at −34 dBFS. The differing letters illustrate gate and trajectory sensitivity. The optional last argument changes the frequency correction in Hz. These results do not justify merging characters, asserting exact telemetry content or fitting a new orbit from this pass. Independent passes and an independently calibrated frequency reference would help distinguish a spacecraft signal from a coincident signal and local receiver error.

## Held-out pass, 06:02 UTC

On a later pass peaking at **13.7°**, the receiver tracked 436.925 MHz
using predicted shifts updated every three seconds. The [updated profile](ic-7100.md#processing-before-the-usb-tap)
disabled the four receive processing switches. The earlier observation's
+290 Hz correction, applied with the station location, again supported
`DE OK0LSR` in the 48 kHz capture. A 50 ms running coherent average
at both −38 and −36 dBFS recovered that prefix. At +288 Hz a 40 ms average
at those levels also recovered it. The remaining characters varied. This
is useful cross-pass evidence for the identity and tuning neighborhood.
The time interval and smoothing were selected after looking at this pass.
It is not a blind detection rate or a controlled comparison of DSP settings.

The [second 25 s excerpt](measurements/261221_060243.wav) starts at
06:02:22.999841 UTC by the sample anchor, rounded to the next second in
the filename. Its SHA-256 is
`de2a373fde3bde1a7cbbf09836882ce052fdde948be4726fe02e4ecb3de3bf9f`.
The signed mono 48 kHz source was resampled by six with libsamplerate's
best-quality sinc converter, quantized to 16 bits and stored at 8 kHz.
Use the same compilation command above. The final argument is the
number of 10 ms complex amplitudes in a trailing coherent average. Each
block's carrier phase follows the predicted frequency and recorded dial.
A tuning step may interrupt phase continuity in the **radio**.

```sh
sample=_ref/satellite/Astra-6.3/measurements/261221_060243.wav
for hz in $(seq 242 4 338)
do
    /tmp/lasarsat-replay "$sample" -36 "$hz" later 4 |
        awk -v f="$hz" 'NR==1 {print $NF, f}'
done | sort -nr
/tmp/lasarsat-replay "$sample" -36 306 later 4
/tmp/lasarsat-replay "$sample" -38 306 later 4
/tmp/lasarsat-replay "$sample" -36 290 later 4
/tmp/lasarsat-replay "$sample" -36 306 later 1
```

With the **public city preset**, the original +290 Hz and 40 ms
combination gated 412 blocks at −36 dBFS and lost the identifier.
A bounded sweep selected +306 Hz by the largest gated count, 692,
before comparing text at the winning setting. Both 40 ms gates then
produced `DE OK0LSR DT 73` followed by inconsistent text. The 10 ms
control did not recover that intact prefix. Many overlapping windows
contain the same samples and the residual search uses the same excerpt.
The difference between +290 and +306 Hz illustrates why changing the
assumed location while retaining a tightly fitted correction can fail.
It does not establish a 16 Hz spacecraft drift. Treat receiver error, site
error, frequency model and satellite oscillator as competing causes.
