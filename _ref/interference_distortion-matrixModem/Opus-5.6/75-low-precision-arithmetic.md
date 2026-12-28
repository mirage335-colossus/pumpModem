# Low-precision arithmetic beside strong interference

27 December 2026 · research note · Opus 5.6 · summary of the
[precision review](reviews/review-low-precision-and-interference.md). Its
figures come from emulated number formats, not from a modem or GPU run

## The short answer

**Low precision did not cause the recorded losses, and it does not have to be
given up.** It does have a limit set by the strongest interferer, and that limit
is predictable. Removing strong lines and pulses once, in FP32, before choosing
the low-precision scale keeps every format inside its limit.

## Where each format gives out

The table shows how far an interferer may stand above the noise in the
**whole sampled band** before rounding error reaches 10% of the noise (0.4 dB
lost) or equals it (3 dB lost). One scale per transform, 256 samples
`[simulated]`:

| Format | 10% | 100% |
|---|---:|---:|
| FP32 | 131 dB | 140 dB |
| FP16 operands, FP32 sums | 62 | 72 |
| FP16 throughout an FFT | 51 | 63 |
| bfloat16 operands, FP32 sums | 44 | 54 |
| INT8 | 36.5 | 47 |
| FP8 E4M3 | 19 | 30 |
| FP8 E5M2 | 13 | 23 |
| INT4 | 8 | 22 |

The limits hardly change with transform length. **A display exaggerates the
problem.** To compare with a line's height above the median bin of a 64 ms
transform, add 28.7 dB. The JO-97 line's 25 dB on a display was −4 to +4 dB on
the scale of this table.

The modem's own history fits. A raw FP16 matrix transform on Blackwell lost a
word when the interferer was 2,769 times the noise RMS (68.8 dB). The emulation
predicts a loss of 1.7 dB there; the recorded score fell by 1.84 dB.

## Three effects that matter more than the averages

1. **A rounded strong line makes false lines, not only a higher floor.** The
   MeerKAT telescope kept FP32 in its FFT because averaging FP16 results
   exposed harmonics near −75 dB. Averaging hides random error and reveals
   these, and the modem averages hundreds of looks. Noise added before rounding
   removes only those made by rounding the input, not those made by rounded
   coefficients or inside the transform. Receiver noise gives the same help until a
   line sets the scale.
2. **Pulses and lines need opposite treatment.** Clip a pulse, then choose the
   scale: INT4 recovers from a useless result to a 0.2 dB loss. Clip a
   **line** and it gets worse than scaling to the total power. A line has to be
   removed in frequency.
3. **Coarse rounding after a row is scaled by its own spread is fragile.** With
   a 25 dB line in a row of 64 positions, all clean cells shrink to 0.025 of
   the row's spread. A step of half a spread then loses a further 1 to 28 dB,
   depending on where the rounding boundary falls `[derived; example steps, not
   the modem's formats]`
   ([robust detection review, 5.5](reviews/review-robust-detection.md)). This
   loss cannot be undone later. The ordinary loss from a line can be.

## The modem's routes today

| Route | Arithmetic | Exposed to a strong line? |
|---|---|---|
| CPU, cuFFT, Vulkan scoring | FP32 | No |
| Vulkan FFT | FP32 | No for ordinary holds. The long-hold route is guarded and goes to the CPU when one bin exceeds 36 dB over the mean noise |
| CUDA fine-phase product | FP16 | Very little: its input is already normalised and clipped |
| CUDA compensated matrix DFT | FP16 value plus FP16 residual | Guarded |
| CUDA bounded matrix DFT | 20-bit values in three INT8 digits | Guarded |
| Vulkan long holds on Tensor Cores | FP16 value plus residual | Guarded |

**So today interference costs these routes speed, not words.** Their guards
send affected rows back to FP32. By the review's restatement of the source,
which was not checked against running code, the matrix routes give up entirely
by about 30 dB, although their arithmetic would tolerate far more. An early
filter would keep more rows on the fast route. That is a capacity argument for
it, separate from sensitivity.

Future single-digit INT8, FP8 or INT4 transforms of raw input **would** be
exposed.

## The order published systems use

Wide words through the transform, then remove or equalise strong channels, then
short words. CHIME and CHORD send 4+4 bits onward after 32-bit transforms. The
uGMRT removes pulses on 8-bit samples before its FFT. Linrad separated strong
and weak signals so that the weak path could run in 16-bit integers, about three
times faster at the time.

This is practice, not proof. No paper found compared the orders under control,
and the Deep Synoptic Array is a counterexample: it flags after 4-bit transport.

Order matters in the other direction too. A filter that lifts every quiet bin
also lifts bins that hold only rounding error, so whitening **after** low
precision can raise that error.

## One low-precision stage is outside the modem

Some web receivers send 4-bit ADPCM audio, including most recordings used in
the field studies. Its step follows total power. At the JO-97 level it costs
about 0.2 dB or less. With a line 20 to 30 dB above **all** the noise it would raise the
floor by 0.4 to 5.5 dB `[simulated, approximate codec table]`, and no later
filter can undo that.
