# Short HF control after the RS-44 pass

**Cedar Park, 22 December 2026 UTC.** The IC-7100 monitored fixed USB-D
dials using the same USB sound card. No HF transmission, Doppler
correction, network audio or report submission was used. Three complete
15 s FT8 slots per band were selected by clock, with 250 ms of audio
on both sides. Counts here are per decoded burst in those windows.

| Dial | First slot | Native ordinary | Native intensive | WSJT-X |
|---|---|---:|---:|---:|
| 28.074 MHz | 16:03:30 | 0 | 0 | 0 |
| 14.074 MHz | 16:04:45 | 72 | 73 | 130 |

Every native 20 m event matched the text, slot and audio frequency
within 5 Hz of a WSJT-X result. **57 additional events** appeared only
in WSJT-X. Its three results marked with an `a` suffix are all among
those 57. Even excluding these leaves 54 differences. Of 13 WSJT-X
events at −18 dB or weaker, Data Pump matched two, both at −18 dB.
The weakest WSJT-X result was −24 dB. These are that decoder's
estimates. The native level calculation could fit 65 bursts, but zero
passed the [pre-existing level screen](../../../hf-ft8-replay.md#interpreting-weak-levels).
Crowding and variable nearby noise make this a useful interference
test and a poor absolute sensitivity measurement.

Intensive search recovered one extra event at 16:05:15 near 2,456 Hz.
The text was `CQ DX SP3SLA JO83`, also found by WSJT-X at −16 dB.
Its native fit had an overlapping neighbor. The extra result and other
responses with distant locators support long-distance 20 m propagation
to this receiver. Reported grids are not verified station positions.
No individual path or local ionospheric parameter can be inferred
uniquely. No decode on 10 m over 45 s cannot establish a closed band.
The station used a 10 m vertical with unknown performance on 20 m.

The [native events](14074000-events.csv) and [comparison rows](wsjtx.csv)
keep the two estimators and denominators separate. WSJT-X produced
48, 37 and 45 messages in successive slots. The native intensive run
produced 25, 24 and 24. Three events were tagged as a second pass
internally, but only one was new relative to ordinary reception.
These counts describe this recording and these processing options.
The external decoder was given slot boundaries and a period, while
the native receiver searched the entire clip without a slot prior.
The applications also differ in signal subtraction, candidate search
and use of previous results. The comparison cannot attribute the gap
to any one stage or predict a dB penalty for Matrix FSK.

## Replay and timing

The [retained 20 m recording](14074000.f32) is 364,000 mono float32
little-endian samples at 8 kHz, starting at zero-based sample 45,234
of the capture. Its SHA-256 is
`fbd693c0a8ef1e4d81050536251a205010daead59ab17f10cfe36f45a119b178`.
Keep this input to test the unresolved crowded-channel differences
against the same samples. The silent-result 10 m excerpt started at
sample 46,328, SHA-256
`5906f4741bc6862805d389098bbe345cb425cc91fd12a728e67542e744220c9e`,
and is not retained. Window offsets treat a USB callback timestamp
as the end of its block. Buffering adds timing uncertainty.

Use [the existing native comparison](../../../calculations/hf-ft8-replay.cpp)
and [build instructions](../../../hf-ft8-replay.md) on the retained file.
The CPU Legacy archive hash was unchanged from the earlier sweep.
The event table is the program's stderr. The comparison was repeated
with an additional diagnostic at the start of the nonempty hit loop
logging the first sample, frequency, ordinary/intensive flags and text
for matching. The second run reproduced the same event table.

For independent replay, split out 120,000 samples per slot from
indices 2,000, 122,000 and 242,000. Use a fresh native
`audio::Resampler(8000,12000)` with flush per slot and
`modem::write_wav` to write 180,000 PCM16 samples at 12 kHz.
Name the files `261222_160445.wav`, `261222_160500.wav` and
`261222_160515.wav`. The original comparison included the three
preceding 10 m slots in the same invocation. Those produced zero
messages. Repeating the run with only the three 20 m slots in a fresh
directory reproduced all 130 decoded lines exactly. Use the same
[WSJT-X 2.7.0 executable](../jo97/README.md)
with an empty writable directory and input files in chronological order.

```sh
OMP_NUM_THREADS=1 jt9 --ft8 -p 15 -w 0 -m 1 -d 3 -a . -t . -L 200 -H 3100 *.wav
```

For comparison, normalize whitespace, separate any trailing decoder
annotation and assign native events to the nearest slot start.
Each WSJT-X text occurred only once per slot here. Preserve unmatched
results in both directions and count a later repeat separately.
