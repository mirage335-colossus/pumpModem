# AO-73 held-out tone power across matched bandwidths

This test asks whether the previous received tone-to-local-noise estimate
is stable when the matched spectral aperture grows from 12 to 128 Hz.
It does not turn measured received power into a decoder margin, absolute
RF power, or a separate uplink/downlink loss. FFT windows, station AGC
and analog bandwidth are unchanged. Only the bandwidth used to sum
native FFT power is varied.

The probe applies the same 250 ms Hann-windowed FFT and opposite-parity
tone coordinates as [the archived held-out analysis](../../strength/README.md).
Every width sees the same eligible sample window at every coordinate.
The two estimators use four fixed sidebands, averaged before estimating
background power. One set is centered at ±160 and ±320 Hz. The other
uses ±240 and ±400 Hz. The probe also prints the prior fixed 20 Hz and
48 Hz estimates, which must equal the archived values to printed
precision. Width-sweep values use their own common sideband estimators.
Any substantial disagreement between alternative sideband sets, or trend
with aperture width, indicates that local spectral interference, changing
coverage or the wanted tone's swept energy affects the answer.

Each output row pools powers in the linear domain over the same 1,290
overlapping quarter-second Hann windows. `snr_db` is
10 log10((C−N)/N), where C is summed in-band power and N is the mean
per-window sideband estimate, both then pooled. Negative excess is kept
in the numerator. The logs therefore print `nan` when total signal
excess is nonpositive. `apparent_cn0_dbhz` adds 10 log10(aperture Hz).
It equals received carrier-to-noise-density ratio only if the entire
wanted tone is captured, the receiver noise is flat across the
aperture and reference flanks, and the frequencies are otherwise free
of interference. The two sideband sets test one part of this assumption.
The 20 Hz and 48 Hz measures differ by about 1.28 dB after normalization.
That difference remains material evidence of aperture- and tracking-
dependent apparent energy. No width is independently established as
the full wanted signal.

The FFT has 4 Hz bins and power is normalized by the Hann-window energy.
The Hann equivalent noise bandwidth is 6 Hz, while a sum of adjacent
4 Hz density estimates covers the requested digital aperture. The same
6 Hz window ENBW must not be multiplied by the number of summed bins.
All widths are multiples of 4 Hz. A registered finite aperture can still
miss signal energy outside its edge. Flattening the noise spectrum over
2.5 kHz gives a separate display normalization.

## Reproduce

First restore the Fort Worth input with [prepare.sh](../noise/prepare.sh)
using the scratch path in the [noise instructions](../noise/README.md).
Run these commands at the repository root. Compare the final table with
[summary.tsv](summary.tsv).

```sh
a=_ref/satellites/AO-73/20270102-1043/margins/aperture
b=local-evidence/ao73-margin/aperture/build
bash "$a/build.sh" "$b"
bash "$a/run.sh" "$b/paired-aperture" \
  _ref/satellites/AO-73/20270102-1043/strength/fine/FW-drift \
  local-evidence/ao73-margin/aperture/FW-fine.txt
bash "$a/run.sh" "$b/paired-aperture" \
  _ref/satellites/AO-73/20270102-1043/strength/fine/late31-fw-drift \
  local-evidence/ao73-margin/aperture/FW-late31.txt
python3 -B "$a/summarize.py" "$b/../FW-fine.txt" "$b/../FW-late31.txt" \
  | cmp - "$a/summary.tsv"
```

## Result on the held-out Fort Worth pass

Both alternative sideband sets gave nearly the same apparent C/N0 on the
active message. The results were 15.63–15.66 dB-Hz at 12 Hz,
17.21–17.26 at 20 Hz,
18.51–18.55 at 48 Hz, and 18.62–18.63 at 64 Hz. They plateaued at
18.70–18.72 dB-Hz by 96 Hz and changed by less than 0.02 dB at 128 Hz.
Under this estimator, the 20 Hz and 48 Hz apertures under-count apparent
integrated tone energy relative to the wide plateau by about 1.4 dB and
0.2 dB. Widening the aperture also admits
background power, and the result depends on the local-sideband estimate.
The equivalent 2.5 kHz flat-noise figures at 96–128 Hz are about
−15.27 dB. This bandwidth normalization gives no decoder threshold.

The matched late31 fine control also used 1,289 held-out coordinates.
Its full-word 20 Hz excess was nonpositive and its 48 Hz estimate was
−23.80 dB, matching the fine secondary-track analysis. At wider apertures,
one fixed sideband set developed positive excess while the other remained
nonpositive through 48 Hz. At 96–128 Hz they differed by 1.7–2.4 dB in
apparent C/N0. Thus a wide-aperture rise can also appear on a known
non-message coordinate set when local spectral noise varies. The active
message's sideband convergence is useful evidence about measured signal
energy, but it does not prove full tone capture or a decoder margin.

For provenance, the older primary-track late31 prefix (without `fine/`)
gives −23.65 dB and −15.67 dB at 20/48 Hz. Those are also retained in the
parent strength archive, but they are not the matched secondary-track
control used here. The frequency fits differ. The active pass and control
in this sweep both use `strength/fine/` prefixes.

The complete compact output is retained in `summary.tsv`. Raw logs are
temporary under ignored `local-evidence/ao73-margin/aperture/` and can be
reproduced with the commands above.

## Limits

This is one received AO-73 pass, one Fort Worth receiver and a retrospective
known-tone method. The opposite-parity fitting sees the full word and is
therefore not the public decoder's real-time acquisition. Adjacent windows
overlap in samples and do not provide 1,290 independent trials. The S16
recording retains AGC and the fixed web receiver's filtering. There is no
calibrated dBm measurement, spectrum-analyzer trace at the radio, or
unfiltered IF. The receiver bandwidth sweep diagnoses how much measured
signal energy appears in selected bins. It cannot alone locate the
decoder's threshold or explain any spacecraft, terrain, antenna, SWR,
transmitter-drive or receive-filter cause.
