# Legacy Morse reception

The native Morse receiver measures the selected audio carrier in overlapping
10 ms Hann windows every 5 ms. Neighboring frequencies supply a local noise
comparison. The operator should tune the carrier to the received tone.
An audible tone 60 Hz away from the selected carrier failed the focused
tuned-receiver check. The spectrum browser discovers and selects carriers
separately.

## Acoustic timing

Room reflections can keep tonal energy above a sensitive envelope threshold
after key-up. That lengthens marks and shortens the following gaps. The
[retained path review](../_ref/decoder-Morse_code/Astra-6.3/03-radio-path.md)
explains why these paired errors can come from the channel and detector.
Its [implementation comparison](../_ref/decoder-Morse_code/Astra-6.3/07-implementation-options.md)
recommends testing additive edge delays alongside clock variation.

The receiver now compares two envelope thresholds using the same coherent
measurements. The higher threshold rejects room tails. The lower threshold
can preserve a carrier weakened by destructive interference. Startup fitting
uses mark lengths of one or three dots and gap lengths of one, three or
seven dots. A shared edge offset extends marks and shortens gaps. The
offset ranges from a 10 ms shortening to an extension of 85 percent of a dot.
The selected timing model runs alone after acquisition. Each candidate holds
at most 128 transitions. An incomplete startup gap supplies a lower bound,
and startup waiting is bounded. No expected words or callsigns enter decoding.

A nominal 20 WPM preference resolves some competing envelope interpretations.
It can matter for short or repetitive material whose speed is ambiguous.
Independent ideal fixtures cover 8–50 WPM, including dash-first starts.
That coverage does not establish every hand-sent rhythm. The
[2026 TEMPO study](https://doi.org/10.1088/2634-4386/ae84f7) measures substantial
variation in off-air recordings. Its event benchmark does not qualify this
acoustic detector or make fixed 1-to-3 mark timing universal.

Merely raising the old gate from 9 to 30 percent of recent peak power fixed
selected ringing cases but failed strongly cancelling echoes. A low gate
with offset fitting recovered cancellation but could merge real gaps in
decaying room echoes. Comparing both interpretations addresses those
opposing cases. Pulses shorter than 15 ms cannot become valid dots through
offset correction. This preserves rejection in the existing noise fixture.

## Checks on 18 December 2026

The deterministic native regression includes direct playback, a 40 ms echo
at gain 0.8, an opposite-phase echo at gain 0.8, and eight 16 ms spaced echoes
whose amplitudes decay by 0.72 per reflection. It retains delayed tails and
continuous Gaussian noise after the final letter. Short letters, repetitive
letters, callsigns and a pangram exercise the actual transmitter and receiver.
Separate cases cover mild gain change, an adjacent tone, noise preceding a
message, the last E and an unkeyed neighboring carrier. These are constructed
audio cases and supply no measured room sensitivity.

A separate native diagnostic reused the existing measured ALC257 room
response from `src/fast/room_calibration.hpp`, converting its 48 kHz FIR to
8000 Hz with the shared native resampler and preserving its tail. Both
receivers decoded `HELLO WORLD` and `CQ TEST 73` through that retained response
with fixed added Gaussian noise. The older FIR alone did not reproduce the
physical failure below. It remains evidence for its measured path and does
not describe every later microphone or room state. Legacy production has no
dependency on that Fast-specific fixture.

Three short physical tests used the local Ryzen 5 PRO 5650U laptop's default
ALC257 speakers and internal microphone at the existing 95 percent speaker
and 32 percent microphone settings. Two native Legacy Session instances ran
transmission and reception. The same logical 8000 Hz capture was then fed
to the original and revised receivers. At most 20 seconds of PCM existed in
memory, was cleared after comparison, and was never saved.

| Application transmit gain | Message | Original receiver | Revised receiver |
| --- | --- | --- | --- |
| 0.18 | `HELLO WORLD` | `TTTT T TTT TTT  T  TT TTT TT` | Exact |
| 0.18 | `CQ TEST 73` | Exact | Exact |
| 0.07 | `HELLO WORLD E` | Exact | Exact, including final E |

The first recording contained 81,200 samples and reached absolute PCM peak
0.500641. The other two contained 73,600 and 84,600 samples. The final test
selected the higher gate with a 60 ms dot and a minus 5 ms edge offset.
Its timing residual was approximately 0.000001 against 0.106458 for the lower
gate. Those scores compare this detector's explanations and are not calibrated
probabilities. ALSA printed default-device fallback warnings, while playback
and capture completed successfully.

Separate live repeats used two native Session processes with the browser
observing the same input as the tuned receiver. Both displayed `CQ TEST 73`
at gain 0.07 and `HELLO WORLD` at 0.18. That second capture reached full
scale. In a final test with the selectable **10%** TX volume, **1500 Hz**
and **Normal** squelch, both paths copied `HELLO WORLD` exactly. The
browser estimated 1501 Hz and the 82,600-sample input peaked at 0.547791.
This is a useful starting level on this laptop. The application's general
100% default was left unchanged. Full-volume speaker playback was not
tested because the quieter setting had already reached full scale.

The expanded native Morse test passed in 0.328 seconds wall time and 0.327
seconds user CPU time in one local optimized run. This small test is not a
complete multi-modem capacity measurement. The three physical transmissions
establish this local correction on that occasion. Different rooms, echoes
that erase a full gap, clipping, microphone processing, frequency error and
competing stations can still prevent correct copy. The fixed room regressions
and these observations do not establish universal Morse compatibility.
