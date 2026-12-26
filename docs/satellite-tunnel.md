# Satellite Tunnel

Choose **Satellite Tunnel** immediately after Fast Modem. The **Satellite**
page starts in **Simulation**. It uses the entered station coordinates and
the local orbital catalog without opening the radio. There is no Console.
Choose **Developer mode** to add **Live / Test**.

## Operating procedure

1. Choose the same relay, group channel, key and rate divider at both ends.
   The initial channel is **0**. A custom channel consists of one to five
   lowercase ASCII letters or one to five digits. Leading zeros matter.
   **Suggest** draws a number from 10000 through 99999. This group selector
   separates the keys used on air. Anyone with the same keyfile can try other
   channels. It gives no routing, personal addressing or access control.
2. Start with **5×**, 0 dBi receive gain, 13 dB reserve, no indoor loss
   and **HF Best**. **None** removes the two-path spread. Enter the loss on
   the path *from* the spacecraft. Auto uses the fastest eligible divider
   with the requested downlink reserve. With HF Best it starts at 5× when
   division is supported because strong two-path signals can defeat the
   faster synchronous modes. With None it starts at 1×. Manual rate choices
   remain available. Its planning allowance is 12 dB above
   the nominal rate in dB-Hz, before reserve. This is a heuristic. Stations
   with different assumptions can make different choices. Match the displayed
   rate explicitly if necessary.
3. Try **Transmit** with a short draft. A successful simulation shows the
   reconstructed message in the received list. **Transmit noise** constructs
   one transmission with a random data stripe. It leaves the outer framing
   intact. Simulation exercises the receiver even on the ordinary page.
4. For live work select **IC-7100 USB**. **Listen/stop** uses paired 48 kHz
   USB audio and Doppler-corrected FM data mode. Automatic target selection
   is for listening. Choose a specific active service for transmission.
   Verify your callsign, station, frequencies, authorization, RF power,
   deviation, and relay availability. **Max** requests 100% RF POWER.
   The setting is fixed. Neither the RF percentage nor audio volume measures
   radiated power. **Approved live** must be checked before each send.
   Review the displayed UTC window. **Cancel** disarms a send.
5. **Live / Test** enables monitoring of delayed replies. Each exchange
   releases PTT and listens on the downlink. A locally completed playback
   gives no delivery assurance. An ordinary live send blanks decoding during
   its expected reply intervals, including the final one. FEC can complete
   before the final stripe. Other traffic overlapping those intervals can
   also be missed. There is no sent-message matching cache, automatic reply,
   delivery-driven retry or network service.

Use only traffic and power authorized for the operator, service and relay.
In the US, [47 CFR 97.113(a)(4)](https://www.law.cornell.edu/cfr/text/47/97.113)
restricts amateur traffic encoded to obscure its meaning. Neither a public key
setting nor the approval control establishes permission. The digital uplink
must be received successfully by the relay before any of the downlink
processing helps. Tests assume that acceptance. A rejected or colliding uplink
can lose the entire transmission.

## Relay profiles and observations

| Service | RF up and down | Operating constraint |
|---|---|---|
| [ISS ARISS](https://www.ariss.org/contact-the-iss.html) | 145.825 or 437.825 MHz | ARISS path. Verify which service is actually active. Both entries share one orbit. |
| [SONATE-2](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/) | 145.825 MHz | DP0SNX path. The operators announce individual half-duplex activation windows. |
| [AO-129 ERMINAZ-2U](https://www.amsat.org/ans-340-amsat-news-service-weekly-bulletins/) | 435.900 MHz | Track only. This service uses a different 9600 bit/s CCSDS format. The suite explains the unavailable cases. |

The [Erminaz ground terminal](https://community.libre.space/t/erminaz-2-digipeaters/15503)
converts addresses and payloads to a custom transfer format. Its one-byte
length fields and text handling give insufficient evidence for transparent
regeneration of these fixed analog codewords. Enabling that radio path
requires its own waveform, tested regeneration model, verified length limits
and payload-only acquisition. No terrestrial digipeater with verified regional
coverage and return behavior was included. The Tunnel catalog is independent
of Matrix and Legacy. Geometric visibility and the horizon footprint do not
establish activation or successful coverage.

Use [offline updates](matrix-satellite.md#import-and-save-local-predictions)
to refresh the local predictions. Live TX checks the age of the elements and
requires an update for uncorrected elements over seven days old. A change in
published elements while waiting disarms the plan. Outside protected pass
centers the receiver can visit narrow direct beacons in USB-D for up to 24 s
per visit. Candidates include SONATE-2 CW, RS-44, AO-7 and FO-29 when visible.
ISS can reuse compatible observations from the shared predictions directory.
Intermittent packet service alone does not establish a stable Doppler reference.
Only validated motion and later-pass evidence can qualify a timing correction.
The Screensaver file-saving preference controls automatic observation writes.
Bounded numeric `.tunnelobs` snapshots are tied to the parent elements, receiver
and station. They can disclose the station location and observation times.
No indefinite orbit-maintenance guarantee follows from these checks.

## One-way format and file handling

Only [the Tunnel transmitter](../src/tunnel/transmit.cpp) generates the
outer APRS UI transmission. It uses APZDP1, one configured path, an
[experimental APRS information field](https://www.aprs.org/doc/APRS101.PDF#page=97)
beginning with `{{D`, FCS, bit stuffing, NRZI and continuous-phase
1200/2200 Hz Bell 202 audio. A third-party [IGate](https://www.aprs-is.net/igating.aspx)
may publish the outer transmission, including the callsign and time, at its
own discretion. Data Pump has no network or packet receiver. Even simulated
regeneration creates a new waveform from locally known symbols, with different
flags and path state. No AX.25 address, control, length, flag or FCS is decoded.

The [native receiver](../src/tunnel/receiver.cpp) correlates internal training
and a protected stripe identity in bounded raw audio. The first five profiles
use 16 training characters and 40 identity characters. The 100× profile
uses 48 training characters and 80 identity characters. It tests the identity
with the phase learned from the training signal. It searches audio offsets
during acquisition to avoid cancellation over the 320 ms training interval. Both line polarities
are tested. Public identities select only local fixed stripe slots.
The receiver uses a four-second rolling history, bounded candidate searches
and physical discontinuities between captures. Known content and channel
timing never authorize a transmission.

Each 600-byte record carries four copies of a fresh random 16-byte
initialization. Each byte needs a unique leading vote after erasure removal.
Two identical readings can outvote two different errors. A tie rejects
the record. The remaining 536 bytes use the existing Serpent and AES cascade
with independent cipher roots and a dedicated group-and-initialization
context. Reed–Solomon parity, the integrity tag, timestamp, message metadata,
content and any signature are all within the encrypted portion. The clock
does not select a keystream. UTC describes the source message and does not
establish replay protection. Decoder storage is fixed before it sees any
message metadata. A record has 288 source bytes and 64 parity symbols of
16 bits each. Twice the number of unknown symbol errors plus the number of
known symbol erasures must be at most 64 for guaranteed inner correction.
The initialization is voted separately. Even one missing coordinate across
all four copies prevents delivery. One signed record fits 88 source bytes.
Doubling the earlier 32-symbol repair budget costs about 22% more records
for long files. Signed messages of 89–152 bytes now need two records.

**AMATEUR zeros** provides no confidentiality. The same Fast signing bundles,
public companions and named private keyring entries can be used here. With
a private signing keyring, **AMATEUR signing** also permits public traffic
verified with the public companion. A standalone verification key cannot sign.
Only verified SQIsign-I v3.0 (2026) under the selected trusted key enables
**Save selected**. Symmetric integrity alone cannot confer that permission.
The message limit is 65,536 source bytes, with a 200-byte signature when
signed. Received content stays in the bounded inbox until eviction, clearing
or exit. Saving requires an explicit choice of item and a new destination.
**Clear received** revokes a pending export. Nothing is copied automatically.

## Tone duration and interruption tolerance

The relay always regenerates native 1,200 baud AX.25. Stuffing and NRZI
constrain uninterrupted tone lengths. In the 5×, 10× and 100× profiles the
printable characters `<` and `{` each encode one bit. They hold opposite
tones for five native intervals (4.167 ms), avoid stuffing and end in the
same line state they started in. A two-state coherent sequence detector uses
the phase carried through those transitions. Each 5× stripe sends one row.
At 10× and 100× the receiver coherently combines two and fifteen rows
respectively, testing both possible row phases and matching the decoded
row parity to the phase between repeats. The 1×–3× profiles use a
32-character alphabet and a cheaper synchronous decision path. The listed
rates are nominal dividing ratios. Framing, coding, turnarounds and any
repetitions reduce delivered throughput.

| Divider | Nominal Hz | Bytes per stripe | Exchanges per 600-byte record |
|---|---:|---:|---:|
| 1× | 1200 | 120 | 5 |
| 2× | 600 | 60 | 10 |
| 3× | 400 | 40 | 15 |
| 5× | 240 | 24 | 25 |
| 10× | 120 | 12 | 50 |
| 100× | 12 | 1 | 600 |

**Pass use** defaults to **Auto**. It schedules two sweeps at 1× through
10× and three at 100×, using the resolved rate even when the divider is
also Auto. The rate line shows the planned count before transmission.
The extra sweep at 100× costs 50% more airtime than two sweeps. It gives
the receiver another opportunity to replace missing or unreliable bytes.
Choose **2 sweeps** or **3 sweeps** to override this policy.
**Shortest** asks for one sweep. Transmit noise
always sends one exchange. The percentage presets prefer complete extra
sweeps centered on culmination. When an entire train cannot fit,
the sender can stop between exchanges, retaining the original sealed data
and cursor only in memory. A later pass requires another explicit approval
and **Transmit**. Cancel or leaving the modem discards pending work.
An equipment failure can leave the last transmission uncertain. Check the
radio before resuming. A receiver should keep listening with matching
settings across passes. Changing the key, channel, divider or source can
discard its partial reception.

Neighboring source cells alternate across four public slots. A second 5×
sweep shifts the body by half a stripe so a dropout at the same point
damages different bytes. The receiver restores both bytes and confidence
to their original positions. At 100× the two bytes of each error-correction
symbol travel in adjacent exchanges. Each sweep permutes those pairs and
alternates their internal order to spread periodic outages. A simplex
gap discards incomplete PCM while retaining previous stripe evidence.
The joiner retains bounded alternatives for fresh data, latest observations
and confidence-weighted votes. A single disagreement cannot discard an
entire previous sweep. Only intact messages are delivered. Authentication
requires an independently verified signature.

## Simulation and evidence

The developer suites exercise the six dividers at ten downlink losses from
110 to 200 dB. Five pass-use projections share each measured waveform trial.
**Test to fail** can extend a successful edge. The log separates exact
stripe recovery, timing, CPU cost and tracked buffers from the modeled pass
budgets. A separate erasure calculation combines surviving exchanges over
complete sweeps of one record. It checks each initialization coordinate
and counts missing 16-bit symbols against the parity budget. It assumes
all surviving bytes are correct and excludes incomplete final sweeps.
The suite uses equivalent post-FM audio, an illustrative transition
near 40 dB-Hz, 0.1 Hz / 0.5 ms HF Best or None, and deterministic example
fades and outages. SONATE-2 uses 0.5 W, a 36 s fade and a 6% outage every
157 s. ISS uses an assumed 1 W, a 90 s fade and a 4% outage every 180 s.
These are simulation inputs. Spacecraft attitude, discriminator behavior,
local interference, RF output, relay timing and actual service are unmeasured.
The waterfall uses the CPU. The CPU/GPU plots report resource activity.
This implementation has no qualified GPU demodulator.

Run the native checks with `./build.sh test tunnel`.
`build/dev/test_tunnel_gui --all` additionally runs the developer grid.
`build/dev/test_tunnel_sensitivity --all` compares complete protected messages
with an optimistic binary FSK receiver at 1200 divided by the selected
divider. Both sides get equal source power, duration, noise density and
outage timeline. The FSK reference knows exact timing and pays no sync cost.
Tunnel receives regenerated audio windows with zero frequency error in
this comparison. Use `--stream-outage` in place of `--all` for the 5× and
100× streaming test with variable noise guards, arbitrary input chunks and
a simplex interruption before every reply. Add `--normal-search` to that
test to search ±3 Hz with automatic CPU allocation. Use `--sweeps 3` to
measure the longer train against the same duration of slow FSK. The test
defaults to two sweeps, one worker and a zero-width frequency search.
`--ebn0` selects the test point relative to the nominal divided rate,
before coding overhead.
`--first-trial 1` changes both noise and initial outage phase. The wall
limit is 110 s or 300 s for the normal search. A timeout is incomplete
coverage. The default fixture is fresh. Supply the same `--fixture PATH`
to compare identical
protected records across runs.
Keep any temporary comparison record only for paired development runs and
remove it when those comparisons finish.

### What changed under interruptions

These engineering comparisons use native generated audio. A full two-sweep
record occupies about 93.4 s of downlink audio at 5× or 2,242 s at 100×,
before the time for uplinks and relay turnarounds. The 100× test spans
more audio than an ordinary single LEO pass. Retaining partial reception
between passes matters.

* At 5× a 120 ms blackout in the same data position on every reply at
  34 dB-Hz defeated two identical data layouts despite 50 detections.
  Shifting the second layout by half a stripe recovered the same message
  in the matched experiment. At 100×, rotating a fixed order still lost
  the record in a 12 dB periodic-outage example. Permuting pairs of bytes
  between sweeps recovered it.
* At 100× a longer pilot alone still failed at 9 dB. Carrying the pilot
  phase into stripe identification recovered the example. Extending the
  identity from 40 to 80 characters at the expense of five data repeats
  helped at 6 dB. An interrupted example still had at least 28 missing
  and 11 wrong inner symbols. That costs 50 repair symbols. The 64-symbol
  code covers this mix, tested separately from acquisition.
* At 2× an interrupted run had enough remaining parity but two distinct
  erroneous readings blocked an agreeing pair in the initialization.
  Reweighting each stripe by its mean confidence failed to recover that
  record. The unique leading byte rule recovered it. The decoder still
  rejects two equally supported values and a wrong record integrity tag.
* The developer HF Best grid gave 19 exact stripes out of 60 waveform
  trials for each ISS service and 20 of 60 for SONATE-2. It deliberately
  includes losses past the failure point. Its 1,200 planning rows include
  300 unavailable AO-129 rows. These are neither independent messages nor
  measured probabilities. Strong two-path audio sometimes defeated even
  the fast profiles. A trial equalizer helped one 2× example but worsened
  a 3× example from 6 to 40 wrong bytes out of 40 and left a 1× failure
  unchanged. This is why HF Best Auto favors the slower profiles.

### Complete-message comparison

Each row compares six dividers in noise alone and again with the signal
absent for 17% of every 17.3 s. Noise continues during each outage. The
operator's downlink-loss setting and RF SNR are different quantities from
the nominal post-FM audio Eb/N0 used here. At 6 dB this gives 29.80 dB-Hz
at 5× and 16.79 dB-Hz at 100×. The FSK reference uses the same encrypted
record, parity and integrity checks. It combines across cyclic repetitions
while Tunnel searches the full regenerated audio for the payload.

| Nominal Eb/N0 | Trial and ciphertext SHA-256 prefix | Tunnel complete | Known-timing FSK complete |
|---|---|---:|---:|
| 9 dB | 0, `c1111c1b67c5` | 12/12 | 12/12 |
| 6 dB | 0, same record | 12/12 | 12/12 |
| 6 dB | 1, `1d617eb3d03a`, fresh initialization and changed noise and outage phase | 12/12 | 12/12 |

The streaming test also recovered both 5× and 100× at 6 dB with the
same outage pattern, the frequency search fixed at zero and a four-second
history bound checked on every input chunk. It took 24 and 912 stripe
detections respectively to recover the message. Detections can include
duplicates and errors. These bounded examples establish recovery in the
specified cases. They cannot establish equal sensitivity over a range of
RF conditions, oscillator errors or unknown relay behavior.

### Normal frequency search

The normal receiver searches ±3 Hz even when the test audio has no offset.
With automatic CPU allocation, both 5× and 100× recovered the interrupted
9 dB example in two sweeps. At 6 dB, 5× still completed but 100× **failed
with two sweeps**. The extra frequency hypotheses matter at low signal
levels. After 963 detections, the confidence-weighted reconstruction
had 59 erased and 13 wrong inner symbols, costing 85 checks against a
budget of 64. It also lacked a correct initialization vote at one position.
Keeping only the latest observations cost 127 checks. These diagnostic
counts compare against the original *after* reception. The decoder has
no access to the original.

On the same record and channel, the third sweep recovered the message
after 1,170 detections. The initialization was then correct and 42 erasures
plus 11 errors used the full 64-symbol budget. A fresh encrypted record
(`eea23481fdc0`, trial 1) with changed noise and outage phase also
completed after 1,307 detections. The known-timing FSK reference recovered
both records in the same allocated three-sweep airtime. These two examples
at the lower test point motivated the 100× Auto setting. A complete
three-sweep 100× train takes about 56 minutes of downlink audio per record
before any gaps. A long interruption, inadequate coverage over subsequent
passes or a lost relay uplink can still prevent delivery.
