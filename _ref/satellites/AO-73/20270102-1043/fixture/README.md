# AO-73 multi-site inputs for the ordinary GUI

The six saved passes reproduce the Fort Worth (FW), Dallas (DAL),
Blumenort (MB) and Loveland (LV) web recordings from 2 January 2027 UTC.
The [packet limits](slices.tsv) keep the entire scheduled word in each
recording. The [receipts](receipts/) describe conversion and input checks.
They do not establish that the application decoded a message.

## Reproduce the saved passes

Use Bash from the repository root with the development libraries from the
study revision available under `build/dev`. The measured IC-7100 response,
archived RS-44 source and shared native components are checked against
[the input hashes](inputs-from-repository.sha256). The native converter
builds from that source and [the AO-73 changes](tools/builder.patch) with
zero patch fuzz. Python only selects whole packets, copies files, computes
hashes and launches the native code. All generated files stay in scratch.

```bash
set -euo pipefail
R=_ref/satellites/AO-73/20270102-1043
A=$R/fixture
mkdir -p local-evidence
F=$(mktemp -d local-evidence/ao73-replay.XXXXXXXX)
cp -R "$A/tools" "$A/slices.tsv" "$F/"
sha256sum -c "$A/inputs-from-repository.sha256"
(cd "$A" && sha256sum -c tools.sha256)
bash "$F/tools/restore.sh" "$R/web" "$F/web"
bash "$F/tools/build.sh"
bash "$F/tools/check_plan.sh" | cmp - "$F/tools/session.txt"
export AO73_GEOMETRY="$F/geometry" AO73_WORK="$F/live" AO73_WEB="$F/web"
bash "$F/tools/geometry.sh" "$R/orbit" FW DAL MB LV
cmp "$F/geometry/fresh.csv" "$A/fresh.csv"
for site in FW DAL MB LV; do bash "$F/tools/run.sh" "$site" raw; done
for site in FW DAL; do bash "$F/tools/run.sh" "$site" 0; done
(cd "$AO73_WORK/trials" && sha256sum -c "$OLDPWD/$A/captures.sha256")
```

Open the generated `live/trials/FW-raw/capture.tsv` in the GUI's Matrix
saved-pass control. Keep `session.txt` and `capture.f32le` beside it. The
other five cases use the same naming convention. The build here used
Debian GCC 14.2.0 on x86-64. A different compiler or math library can
change the projected floating-point samples. Keep the original packet
streams and their indexes for exact comparison. Expanded PCM, local
executables and temporary packet prefixes can be discarded after replay.

For an extra frequency displacement, supply signed Hz as the second
argument of `tools/run.sh`, for example `+5000`. Existing outputs are
refused. A new work root allows a separate trial. For a different time
window use `tools/prepare.sh SITE AUDIO START END CUTOFF raw|SHIFT_HZ`
with Unix seconds and the same environment as above. Preserve its output
and run `tools/check_plan DIRECTORY [ORIGINAL_WEB_AUDIO]`. Supply the
optional original only for a raw trial.

## Public receiver settings

The [planner check](tools/check_plan.cpp) uses `matrix_channel` and
`pass_receive_plans` from the application. The inverting channel lies
2 kHz above the 435.140 MHz uplink center. This gives 435.142 MHz up,
145.958 MHz down and a 1,775 Hz audio reference. The public session
declares AO-73/scheduled, UTC addressing, amateur FEC channel zero and
an RF shift of 435,140,225 Hz. It excludes keys and payloads. All five
Auto calendars are preserved in the original order.

| Looks | Copies | Blind limit | Word duration (s) |
| ---: | ---: | ---: | ---: |
| 80 | 7 | 7 | 286.720 |
| 40 | 6 | 8 | 122.880 |
| 20 | 6 | 7 | 61.440 |
| 10 | 6 | 7 | 30.720 |
| 2 | 3 | 5 | 3.072 |

No received word, ordinal, timing fit, frequency fit, learned correction
or shortened calendar goes into the receiver. The time slice and orbit
use the dates of the experiment. The panel's nominal pass evaluation
time is used only to find the applicable orbit crossing and uncertainty.
A five-mile site radius and zero-degree horizon reproduce the physical
boundary rule. The last possible reception is set time plus end-time
uncertainty plus three seconds. The [individual boundaries](fresh.csv)
remain distinct. The MB geometry places about the last 75 s of the
on-air word after that site's qualified boundary. All recordings retain
the real later samples. End of file supplies no invented quiet evidence.

## Clock, tuning and signal path

All four receivers used fixed USB at 145.947 MHz, 48 ksample/s mono.
Packets are selected by an exclusive receipt cutoff with a subsequent
packet required as evidence. The first percentile of receipt UTC minus
the duration at each cumulative cursor estimates frame zero. S16LE
uses two bytes per frame. ADPCM uses two samples per encoded byte after
each eight-byte header in a 1,009-byte block. No additional latency is
subtracted for the GUI trials. The 99th minus 1st percentile range
describes packet timing variability. It cannot bound a fixed offset
between remote RF time and local packet arrival. The separate analysis
may apply a different latency assumption.

[Native orbit generation](tools/geometry.cpp) uses the archived
[OMM](../orbit/39444-OMM.kvn), site locations and production
`pass_uncertainty` and `ao73_acquisition_prior_hz` calls at one-second
intervals. Nominal received RF is 145,958,000 Hz times
`1 − range_rate_km_s / 299792.458`. The builder interpolates that RF
and carries its slope in the tuning map. Each uncertainty and thermal
sample applies through the next whole-second boundary. The untrimmed
Auto `matrix_if_plan` places its search 5,300 Hz above the prediction.
During the selected interval the thermal prior is +1,000 Hz from the
prediction, hence −4,300 Hz relative to that search center. The half
search span is 5,800 Hz plus the modeled uncertainty, capped at 6,000 Hz.
The separate occupied half-span is 1,000 Hz. Zero receiver trim, no
learned value and no receiver oscillator correction are assumed.

* **Raw** keeps the web audio in order at its original dial. The tuning
  map follows the shifted search center relative to that dial. The
  [callback check](tools/verify_audio.hpp) reads the saved pass with
  the production capture reader and compares every normalized float
  against its original source index. ADPCM uses the shared native field
  decoder. This tests fidelity to the available web stream. Its nominal
  90–23,000 Hz filter can miss the highest positive offsets on approach.
* **Numeric** models a tracking transceiver. Zero selects the same model
  with no additional displacement. The dial follows geometric Doppler
  via the public IF planner. The phase-continuous mixer moves the recorded
  spectrum before the modeled IF filter, with no hint about that shift in
  the receiver settings. The physical IF center is 12,000 Hz plus the
  shifted RF model minus the commanded dial. The converter checks test
  tones against the measured response independently of the saved PCM.

The filter model uses a prior Cedar Park HF sweep. It cannot establish
the actual VHF response, CAT command timing, transceiver behavior or
remote AGC gain. Modeled offsets shift recorded noise and interference
too. No projection can recover RF lost before web capture. These
experiments assess reception from the available signal and selected
modeled impairments. They cannot demonstrate simultaneous local radio
reception while the simplex station was transmitting.

## Conversion checks and limits

An initial pre-pass adaptation of the JO-97 converter left the raw
mixer at nominal and assumed no extra prediction error. That convention
would place the AO-73 raw mixer 5,300 Hz too low. The revised converter
uses the same shifted search reference in both paths. The early scratch
test was excluded. Every retained trial uses the corrected version.
Compiling the orbit helper also required the local application's full
static link set. The two shorter link attempts failed before any checks
ran.

The archived source patch reproduced both 30-second FW outputs byte for
byte after rebuilding in a fresh directory. The public manifest, all four
site orbit and acquisition tables, and qualified endpoints also reproduced
exactly from the archived OMM. Each of the four 30-second raw checks read
1,439,999 normalized samples and matched the web source sample by sample.
The FW and DAL checks used 1798886920–1798886950 with packet cutoff
1798886960. MB and LV used 1798887015–1798887045 with cutoff 1798887055.
These pre-transmission inputs check conversion and timing only.

## Why New Mexico has no continuous replay

The New Mexico ADPCM stream was reconnecting during the scheduled
transmission. The three overlapping sessions (NM-AO73-3, -4 and -5)
cover roughly 66, 62 and 106 seconds of its 286.72 seconds. There are
two gaps of about 23 seconds between these intervals, plus missing
opening samples. The [web archive](../web/west/) preserves the separate
recordings. No single session spans the word. The production
`ReceiveBank::discontinuity` in `src/matrix/audio.cpp` restarts the
Auto calendars and clears their date history. Concatenating the files
as a continuous recording or filling the intervening time with invented
quiet would misrepresent what the receiver observed. No GUI completion
or margin is attributed to this site.

## Checks on the full recordings

The production reader reproduced every normalized web sample from
the original indexed frames across the four raw inputs. The two
projected inputs passed the same clock, manifest and tuning checks
without applying a sample identity comparison to intentionally
filtered data. The largest callback time-grid error was 0.24 µs.
That figure describes internal consistency, separate from uncertainty
in remote reception time.

| Site | Raw samples compared | Packet p99−p01 (ms) | Audio after qualified set (s) | Search radius (Hz) |
| --- | ---: | ---: | ---: | ---: |
| [FW](receipts/FW-raw.log) | 26,687,999 | 102.5 | 10.811 | 5,802–5,867 |
| [DAL](receipts/DAL-raw.log) | 26,687,999 | 124.5 | 9.512 | 5,802–5,867 |
| [MB](receipts/MB-raw.log) | 26,687,999 | 183.0 | 271.503 | 5,802–5,830 |
| [LV](receipts/LV-raw.log) | 20,783,999 | 105.5 | 10.138 | 5,806–5,834 |

The [FW projection](receipts/FW-0.log) modeled dial frequencies from
145,960,354 to 145,967,115 Hz. The [DAL projection](receipts/DAL-0.log)
modeled 145,960,352 to 145,967,123 Hz. The maximum absolute deviation
from the input filter curve in 16 supported test-tone checks was
0.00262 dB. Two additional high-side checks on approach were outside
the web-input test band. The filter check cannot qualify the modem's
sensitivity or fill that missing band.

An independent build reproduced the full LV recording and receipt
byte for byte. All 18 saved-pass files matched the [case hashes](captures.sha256).
Additional checks rejected a changed dial, a premature cutoff and reuse
of an existing trial directory.

Restoring the final split web recordings and packet maps with
`tools/restore.sh` reproduced all eight original files byte for byte.

The input journals have no missing frame or marked gap. During replay,
`src/matrix/audio.cpp` orders an explicit pass-end event behind the
remaining real pre-set samples, then calls `break_tuning` to reset the
stream. A native diagnostic can count one input interruption at that
transition even with an uninterrupted source.

## Matched flat-response control

The single-calendar native diagnostic recovered the word from the
full FW raw input and an additional −2 kHz tracking projection. The
zero-displacement measured-response projection missed the native
threshold, scoring 8.806511 against 8.908463.
The additional [matched control](receipts/FW-flat.log)
tests whether replacing the filter curve alone changes the result under
the same projection. This is an exploratory comparison selected after
the miss, with no independent probability estimate.

Run the following after the six cases above.

```bash
bash "$F/tools/flat.sh"
(cd "$AO73_WORK/trials" && sha256sum -c "$OLDPWD/$A/flat.sha256")
```

The [control script](tools/flat.sh) sets the measured response to
0 dB at each original knot from −10,200 to +10,200 Hz. The response
remains zero in voltage outside that support. It reuses the same native
projector with no added displacement. The web input, motion, analytic
input filter, IF filter length and window, dial history, public Auto
calendars and pass boundary are unchanged. The two packet-prefix hashes
and the two orbit and acquisition hashes match. The public session and
capture journal compare byte for byte. The projected PCM differs as
expected. The [three control hashes](flat.sha256) cover the additional
output separately from the original six cases.

With the flat table the single-calendar native diagnostic recovered
the transmitted word at 10.292754 against the same 8.908463 cutoff,
with no missing prefix or suffix and qualified pass-end completion.
The difference of 1.486243 is a detector score difference. It cannot be read as dB. Only
the response table changed in the paired input generation. The filter
can affect the wanted signal, interference, noise and the acquisition
decision. This comparison cannot separate those effects or establish
the physical response of an actual radio on this downlink. The desktop
test separately exercises the complete five-calendar bank.
