# JO-97 public receive fixtures, 2 January 2027 UTC

These tools turn a single uninterrupted web radio session into the three
files opened by the GUI's Matrix saved-pass reader. A web receiver supplies
the audio. A numeric displacement additionally models a tracking radio and
its filter. Neither path observes the IC-7100 receive chain during transmission.

## Reproduction

Run from the repository root, with the study's replay files copied to
`local-evidence/jo97-20270102/replay` and the site's paired audio and
packet table available. Set `JO97_GEOMETRY` if `fresh.csv` and the
site's `.orbit` live outside the adjacent `geometry` directory.
`JO97_WORK` changes the destination root. The examples below are short
**pre-pass** conversion checks. Use the packet limits in each conversion
log to reproduce live DATA trials.

```sh
S=local-evidence/jo97-20270102
R=$S/replay
sha256sum -c "$R/inputs-from-repository.sha256"
(cd "$R" && sha256sum -c tools.sha256)
bash "$R/build.sh"
bash "$R/check_plan.sh" | cmp - "$R/session.txt"
export JO97_WORK="$R/check"
bash "$R/prepare.sh" FW "$S/central/FW-JO97-1.s16" 1798861360 1798861390 1798861410 raw
bash "$R/prepare.sh" FW "$S/central/FW-JO97-1.s16" 1798861360 1798861390 1798861410 0
bash "$R/prepare.sh" Ntx "$S/central/Ntx-JO97-1.adpcm" 1798861360 1798861390 1798861410 0
"$R/check_plan" "$JO97_WORK/trials/FW-raw"
```

The six arguments are site, audio path, start UTC, end UTC, exclusive
packet cutoff UTC (Unix seconds) and either `raw` or a signed displacement
in Hz. The same-base `.tsv` records receipt milliseconds, cumulative byte
cursor and dial Hz. Include a packet reaching the cutoff so the selected
prefix is verifiable. Allow at least one second of source context on
both sides of a tracked rendering. Preserve stdout for timing, hash and
gain checks. Each invocation snapshots a fresh packet prefix in its own
temporary directory, then publishes `trials/SITE-VARIANT` by rename.
An existing destination is rejected. Use a different work root for a
different time window with the same site and variant.

## What the receiver gets

The retained `session.txt` was generated with the GUI libraries in
`build/dev` by `check_plan.cpp`. This calls the catalog, `matrix_channel`
and `pass_receive_plans` for the ordinary Auto pass. The Auto setting
uses the default relay gaps and no shared C/N₀ override. The inverting
−6 kHz channel is 435,104,000 Hz up and 145,871,000 Hz down. The public
RF shift is uplink minus 1,775 Hz, or 435,102,225 Hz. The same pair appears
in the 28 December Cedar Park JO-97 experiment. That earlier 61.44 s
transmission does not identify this pass's calendar.

An initial plumbing check borrowed five RS-44 calendars. Comparison with
`src/gui/matrix/controller.cpp` and the compiled JO-97 planner rejected
that list. The retained and rechecked manifest has **six** calendars, in
GUI order. Both `saved_public_pass` and the public planner agree on the
waveform and all serialized geometry, address mode, zero FEC channel,
epoch and channel settings. No payload, preferred ordinal, measured
frequency error, learned offset or fitted timing is supplied.

| Looks | Copies | Blind depth | Word seconds |
| ---: | ---: | ---: | ---: |
| 80 | 6 | 7 | 245.76 |
| 40 | 6 | 8 | 122.88 |
| 20 | 6 | 7 | 61.44 |
| 10 | 6 | 7 | 30.72 |
| 2 | 5 | 6 | 5.12 |
| 1 | 5 | 5 | 2.56 |

The builder uses `matrix_if_plan` for NORAD 43803 with zero additional
prediction uncertainty. The public reference window is ±3,500 Hz with a
−1,700 Hz prior and 1,000 Hz occupied half-span. A live prediction
uncertainty can widen the window. The local qualified end comes from
`fresh.csv` column 9. The untrimmed Doppler model is column 3 of the
site's orbit. The final end-of-file row supplies no quiet evidence.

The receipt-origin estimate uses the first percentile of packet receipt
UTC minus the sample time at the received byte cursor. ADPCM cursors
account for the eight-byte reset in each 1,009-byte block. For S16LE
the frame count is the byte count divided by two. Both are mono at
48,000 samples/s. The p99–p01 spread describes packet jitter and possible
drift. Unknown fixed latency, web filtering, AGC, loss before packet
delivery and remote clock error remain uncontrolled. A continuous output
file alone cannot establish continuous RF reception.

`raw` retains normalized samples in their original order and tracks
predicted USB audio relative to 145,859,000 Hz. A number selects the
archived phase-continuous tracking projection, with RF displacement
applied before the measured IF filter and withheld from receiver tuning.
The projected center is 12,000 Hz plus predicted RF minus commanded dial.
The dial follows Doppler. The centered filters do not shift sample UTC.
The Cedar Park HF filter sweep is a model for this VHF experiment.
A zero shift still includes that projection. A synthetic displacement
adds to whatever residual the live recording already contained.

## Pre-pass validation

The native converter built with Debian GCC 14.2.0. For the FW example,
all 1,439,999 normalized floats exactly reproduced the signed PCM values
beginning at zero-based frame 745,965. The FW tracked projection at
−3,500, −1,700, 0 and +3,500 Hz checked 36 synthetic tones across three
times and three reference offsets. The largest absolute gain error
against the input response table was below 0.00265 dB. This is a filter
implementation check, separate from modem sensitivity. Concurrent FW
raw and tracked jobs reproduced all three files byte for byte. Reuse
of a destination and a premature packet cutoff both failed as intended.
Additional small raw conversions succeeded at IN, VA, FL and WV. The
native FW zero-shift pre-pass smoke returned no DATA or completed GUI
message with the exact six-calendar manifest. These checks precede the
on-air test and do not establish its outcome.

The converter is reproduced by applying `builder.patch` to the earlier
RS-44 builder with zero patch fuzz. The planner check links existing
development libraries and leaves them unchanged. Local binaries and
expanded trial PCM are reproducible scratch files. Keep the raw web
sessions, packet maps, site geometry, input limits, generated public
manifest and validation logs to reproduce the results.
