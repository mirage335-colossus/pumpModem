# Does the shape of the modeled IF response matter?

**Yes, for this Virginia recording and the isolated native 80-look
calendar.** With the measured response, both tracked replays missed. A flat
response restored the correct DATA at the same sample bounds as the
raw web recording and allowed the longer recording to complete. The same source audio and the same Doppler-tracking
dial model were used in the two tracked cases.

## Matched experiment

The [converter](../replay/README.md) and [receiver harness](../harness/harness.md)
were unchanged. [The control script](flat.sh) places a private version
of the IF-response CSV at the path the converter opens relative to its
working directory. It preserves all 2,041 frequency knots, from −10,200
through +10,200 Hz in 10 Hz steps, and substitutes 0 dB for each gain.
Both projections retain the original out-of-range zero transmission,
analytic input filter, finite FIR, Doppler trajectory, phase integration,
12 kHz IF and zero modeled RF displacement. No equalization was applied
to the original web recording. The actual measured response file in
the repository was left untouched.

The script checks the ADPCM, packet and orbit prefix digests and the
saved session and capture-map hashes against the original measured trial
for each interval. The two tracked fixtures have identical metadata.
The raw baseline has the original fixed USB center in its map.
The same public 80-look profile was isolated from the six recorded Auto
profiles. Each trial used the two-worker CPU path, zero added noise,
zero UTC shift and zero mixer correction. The harness checks ordinal
878350546 and payload 1004 after reception. It does not supply either
value to the receiver. The reported maximum is a detector statistic,
and a miss need not report the score of the intended word.

Both excerpts start at Unix UTC 1798861840. The early one ends at
1798862179 and includes only packets received before 1798862188. The
full one ends at 1798862408 with cutoff 1798862418. The qualified local
pass end is 1798862392.96432447. The two excerpts use different packet
prefixes and are paired separately. They contain the same transmission
and do not count as independent field trials.

## Observed outcomes

Each maximum is compared to 8.94615268707. Both successful variants
returned exactly one DATA word with the intended ordinal and payload.
The first and end sample fields were 623640 and 2589917 in all four
successful runs. No incomplete-prefix or incomplete-suffix flags were set
on their DATA decisions.

| Interval | Fixed web USB | Tracked, measured curve | Tracked, flat curve |
| --- | --- | --- | --- |
| Early | 10.434205, pending | 6.064610, missed | 10.434211, pending |
| Full | 10.067255, complete | 5.756634, missed | 10.067252, complete |

Each full raw and flat replay emitted its separate closure at sample
4423500 with `pass_end=1`, `no_room=1`, `gui_complete=1`,
`gui_pass_end_complete=1` and `gui_pending=0`. The full replays each
reported one gap at the pass boundary. The early files ended before
that boundary. A pending early word did not count as completion.

The result narrows the discrepancy to sensitivity to the modeled
response, with possible changes to noise estimates, candidate selection
or final scoring. The early flat run also visited the −1664.0625 Hz
scout estimate seen in the measured miss. The presence of this step
alone cannot explain the loss. Neither the local trigger nor the effect
of changing one part of the gain curve was isolated. The default
workspace varied between runs, which were all admitted with two CPU
workers. The flat control preserves the finite filter and its bandwidth.
The measured curve is from a Cedar Park HF sweep and may differ from
the actual VHF hardware. These offline results do not demonstrate
reception with physical IF hardware, the entire Auto bank or a displayed
desktop session.

## Reproduce

From the repository root, supply a writable study directory containing
the converter and harness rebuilt as described in the two guides above.
Use the original ADPCM path with the matching same-stem packet table.
If the retained geometry is elsewhere, set `JO97_GEOMETRY` to that
directory. The script creates and removes a private scratch directory
beside itself. Copy the script to writable scratch if necessary.

```sh
study=local-evidence/jo97-20270102
audio="$study/east/JO97-20270102-VA-1.adpcm"
bash "$study/coherence/flat.sh" "$study" "$audio" early
bash "$study/coherence/flat.sh" "$study" "$audio" full
```

See the [early receipt](flat.log), [full receipt](flat-full.log) and
[matched hashes and outcomes](flat-comparison.tsv). For the two flat
rows a single log contains both conversion and receiver output.
Workspace admission, progress event sample numbers and wall time can
vary with host load. The `word` assertion requires correct DATA. Check
the separate completion flags to distinguish a pending message from
a completed one.

## Ordinary desktop input

The initial scratch PCM was removed once the native check completed.
The [separate export](flat-export.log) repeats only the converter and
verifies the full manifest, time map and audio against the native trial
before publishing the three files. Set a fresh output path to retain this
temporary fixture for the desktop application's saved-pass command.

```sh
JO97_FLAT_EXPORT="$study/coherence/VA-flat" \
    bash "$study/coherence/flat.sh" "$study" "$audio" full
```

The full data contains 27,263,999 samples beginning at source frame
16,296,333. The optional export does not run the receiver. Desktop UI
observations and their limitations are a separate part of the study.
