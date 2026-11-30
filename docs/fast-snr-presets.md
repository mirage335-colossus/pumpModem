# Fast expected-SNR and symbol-rate controls

The **Expected SNR** dropdown selects a local waveform profile, subject to the
shared channel-compatibility rule. This guide preserves legacy QAM SNR/rate
selection evidence; diffuse QAM presets described below are historical and
are not currently valid under nonzero spread. The supported FSK catalog now
contains two 31.25-symbol/s modes. The finite-window compatibility calculation
and native detector are implemented. Auto selects only a mode admitted by the
calculation and the conservative expected-SNR screen. **Symbol rate** allows an explicit
timing override for modes that support it. No measurement, negotiation
or change during a transmission is performed. Configure both peers with matching
resolved waveform settings and declarations. Manual rate, QAM, LDPC or depth changes make the SNR
selector **Manual**. Switching channel profiles restores the selected channel's
default SNR and its corresponding waveform settings. Speakers/mic · short is the
initial GUI channel; output routing selections remain retained.

Expected SNR remains a transmitter/receiver configuration assumption, not a
measurement of a live room or a feedback control. The GUI's separate measured
signal-SNR value is published during or after an eligible loopback test when its pre-test noise
baseline is comparable to the decoded payload observation. It reports the
reference bandwidth and observation age; it is omitted when the baseline,
occupied-band resolution, quietness or clipping checks do not support a
comparison. Ordinary Live and software Simulation do not produce a calibrated
physical SNR value.

## Reference bandwidth

| Channel | Default assumption | Menu range | Original reference bandwidth |
| --- | ---: | ---: | ---: |
| Audio cable | 36 dB | 65 to 25 dB | 18,000 Hz |
| Speakers/microphone | 3 dB | 13 to −27 dB | 17,500 Hz |
| Speakers/mic · short | −6 dB | 13 to −27 dB | 17,500 Hz |
| IC-7100 SSB | 20 dB | 20 to −20 dB | 2,400 Hz |
| IC-7100 FM | 20 dB | 20 to −20 dB | 2,400 Hz |

Menus include the endpoints and notable 3/10 dB values. For example, acoustic
offers 13, 10, 6, 3, 0, −3, −6, −10, −13, −16, −20, −23, −26 and −27 dB.
The default assumptions are 36 dB for an audio cable, 3 dB for
speakers/microphone and −6 dB for speakers/mic · short. The earlier 65/13 dB
settings remain available; these values are operating assumptions, not measurements of ambient room noise. The original information-equivalent metric
must not be mistaken for independently measured band-integrated SNR.

The user-authorized weak presets may narrow bandwidth. SNR remains referenced
to **total received signal power divided by noise power in the original band**.
With flat noise density and unchanged total signal power, selecting a band
`B_selected` from `B_reference` gives

```
SNR_selected_dB = SNR_reference_dB + 10 log10(B_reference / B_selected)
```

Negative menu values therefore do not imply negative SNR at a narrow QAM
decision point. A real speaker or radio may have different gain and noise in
the selected band; movement, resonances, fading, distortion and interferers
can invalidate this white-noise model. The UI displays both bandwidths.

## Current diffuse-channel rule

Every nonzero configured or injected delay/Doppler spread is treated as
diffuse. QAM, phase, amplitude and OFDM configurations are invalid with any
nonzero spread or nonzero synthetic selective-AM percentage. This rejection
must occur before waveform generation, source access or a channel trial; a
sparse simulated path does not grant an exception. Acoustic profiles with
spread and AM set to None retain their acoustic receiver protections.

The supported catalog contains `4-31.25spacing_31.25rate-FSK` and
`2-62.5spacing_31.25rate-FSK`. Both run at 31.25 symbols/s, with a 32 ms
symbol. The narrowed catalog reflects the processing cost and coherent-SNR
tradeoffs of the other geometries. The finite-window calculation determines
configuration admission. Its result is a conservative expected-energy
engineering boundary, not a BER guarantee or evidence of successful
communication. Earlier four-OFF schedule checks passed clean fixed-interval
plain/typed receiver roundtrips for all seven former modes, three strict timing
cases and source-codec controls; seed-461 stationary/interior white/colored and
terminal-noise-rise controls also completed on actual quiet. Those controls do
not qualify either current mode. The weak episodes
retain bit errors/erasures and are not coded-transfer qualification. A fresh
137-sample-prefix noisy 16-wide case initially failed timing by 343 samples
because the local window excluded the true origin; the matched union-window
repair now passes that input at 17 samples. Clean zero-prefix and noisy
7679-sample-prefix controls also pass within 31 samples. All results remain
bounded; their exact provenance and earlier
failures are retained in the [native compatibility record](../_ref/algorithms-fastModem/fast-fsk-compatibility.md).
The four-OFF schedule uses 4 OFF + 8 sync + up to 16 DATA symbols per group.
At 31.25 symbols/s, the fixed interval has 1,792 symbols (57.344 s) for the
four-tone mode and 3,584 symbols (114.688 s) for the two-tone mode. The
18-symbol preamble adds 0.576 s. These are schedule calculations, not measured
airtime or service qualification. Physical completion still requires six
seconds of scored quiet. The current tail budget reserves one quarantine group,
two OFF-reference rebuild groups, four two-group quiet scoring units and two
extra units for interrupted scoring. This gives 13.44 s before clock and support
guards. Former
throughput, timing and alarm figures
below apply to the prior geometries and do not establish the current modes;
the current alarm dimensions and physical-completion timing require the revised
geometry checks. Earlier N=3220 and N=5004 values were for the prior 4- and
64-tone modes. These are schedule and alarm-budget figures;
No four-OFF diffuse or HF condition is qualified by these controls. Hardware
and complete-receiver capacity remain unqualified. The clean timing cases and
matched union-window timing cases pass the 31-sample component bound; broader
clock/CFO timing remains open.
The independent Doppler/delay dropdown orders **HF typical 0.5Hz 1ms**,
**HF common 1Hz 2ms**, then **HF moderate 10Hz 6ms**. HF common 1Hz 2ms is the
SSB default. The published 10 Hz / 3 ms high-latitude-moderate comparison
point is no longer a Fast preset. FT8 is a protocol, not a propagation label;
its decoder results do not transfer to Fast. See [channel models](channel-models.md) and the
[diffuse-FSK research record](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md).

All QAM SNR, baud, sensitivity and spread-admission figures in the remainder of
this document are historical results for the stated older waveform and source
geometry. They remain useful for that clean-channel implementation history,
but do not authorize nonzero-spread QAM after this rule.

## Selection and limits

Acoustic capacity single-carrier presets transmit public training and recurring
pilot words; these remain receiver protections for clean acoustic operation.
Speakers/microphone and Speakers/mic · short default to **None 0Hz 0ms** for
Doppler/delay and **None** for selective AM. IC-7100 SSB defaults to
**HF common 1Hz 2ms** with selective AM set to **None**. The separate
selective-AM dropdown retains its existing None, slow, fast and Each percentage
choices. In the historical calculation at the then-current
20 dB IC-7100 SSB default with 10 Hz / 3 ms diffuse bounds, 100 ppm, 0.5 degree
phase assumptions and zero RF shift, the earlier partial-Gram calculation
selected 4-62.5spacing_6.25rate-FSK with J=2,
rank 10, R≈0.783 and C≈0.100. An earlier shared-reference Auto calculation
selected 16-62.5spacing_6.25rate-FSK with J=1/rank 6 at RF 0 and 30 MHz.
An intermediate work-cap preflight then proposed 4-wide FSK at the RF 30 MHz,
48 kHz point, but the final frozen cap rejects that tuple before PCM. Neither
calculation establishes admitted RF30 reception. The
older 20.5 dB rejection is for a different converted route and is not the
current public gate. Public FSK v2 binds immutable nominal `wireFs` and a 44.1 kHz
minimum native hardware rate; native capture retains its actual `actualFs`
and does not rewrite it to `wireFs`. Raw 44.1/48/96 kHz reference routes support
20 ms/J=1 in the current pure check; converted 48 kHz supports only 5 ms/J=2.
See [Fast mode](fast-mode.md) for the peer/WAV sample-rate contract.
The shared FSK service screen requires known C/N0 of at least
`20 + 10 log10(2400) = 53.8021124 dB Hz`; 16-epsilon closure is only a
floating-point boundary allowance. Numeric Expected SNR is converted using
its reference bandwidth, and known simulation/explicit GUI SNR declarations
are rejected before source access below the floor. Unknown live/manual SNR is
not invented. This is an engineering support boundary, not a universal
sensitivity guarantee. The recorded 20.5 dB rejection is historical evidence for
a converted-48-kHz/rank-one alternative route, not the current raw-wire public
default (`local-evidence/fast-fsk-ordered-auto-hf-check.txt`). Preserve the
route-specific negative result without treating it as today's admission gate.
Later synthetic channel-probe runs at this nominal point recovered exact text
and physical quiet for RF 0 and 30 MHz. RF 30 MHz incurred a 76.944-second
receiver push against a roughly one-second live FIFO, so this is not a
real-time pass. See [current validation](validation.md#fast-channel-defaults-and-receiver-consolidation--29-november-2026).
For actual unknown input, the −10 dB four-wide case acquired but retained a
3,840-tick timing hull against a 961-tick radius, emitted no DATA and did not
complete; the clean unknown-input 256-tone control passes. Synthetic ideal-ON
results are conditional historical research evidence, do not transfer to
unknown PCM, and are not exposed through an operating input-model opt-in.
The −10 dB unknown-input point is unsupported and outside the intended cheap
synchronous scope; it is not a promised weak-signal campaign. A prior RF 30 MHz
diffuse trial used 16-wide FSK and incurred a 76.944-second receiver push; it
does not qualify either current catalog mode. The former RF30 4-wide check
failed the one-second push budget (1.874422377 s maximum push, 1.958 s receiver
work) under the old geometry. Its old `2^17` cap decision is not a current-mode
measurement. The former 7.074 MHz, 20 dB Auto 4-wide point passed one modeled
two-interval service smoke under that geometry, not hardware or broad service
qualification; see [validation](validation.md#fast-channel-defaults-and-receiver-consolidation--29-november-2026).

The previously measured QAM marker geometry and decoder limits below describe
the legacy implementation. They do not establish current diffuse-channel
admission, physical absence safety or complete-receiver CPU capacity.

The former QAM SSB capacity format used sixteen-symbol fine pilots per sixteen
payload symbols and a fixed 256-symbol public marker every interval. Its v6
profile identity binds the marker length and cadence. The first 64 marker
symbols retain the independent acquisition aperture. Native marker-contract
and radio regressions have exercised the new geometry, including the extended
transmitted public word. Focused native public/keyed legacy-QAM roundtrips on the former HF test
setting and fixed acoustic continuation controls passed. These do not qualify
diffuse-FSK reception. These bounded checks do not
establish general fading reception, safe absence decisions or complete-receiver
CPU capacity.

The public interval-callback constructor delegates to the canonical Fast
receiver dispatch and shares its acquisition and demodulation selection. Only
the typed feedback path can provide a validated coding receipt. The single-carrier
receiver's acquisition strategies and supported configurations are under active
implementation; current changes do not qualify reception across rates, bandwidths,
constellations or channel conditions. OFDM retains its waveform-specific receiver
for its distinct block geometry and pilots. Reception remains local and does not
negotiate or change the transmitted format.

The following receiver-admission figures are historical QAM implementation
checks, superseded by the diffuse-channel rule above. Under the former policy,
shared admission checked public constructors and some modeled single carriers
against Doppler-width and recurring-marker bounds. Previous geometry checks
also bounded marker observations and source support for a 25-tap bank, and
allowed separate sparse-only cases. Those checks and their menu pass counts do
not qualify the required FSK detector or permit QAM under nonzero diffuse
spread.

The following lower-setting comparisons are historical square-QAM/LDPC results
using estimated 50 MB source throughput and their stated cycle, marker, pilot
and padding overhead. A clean declaration permits clean-channel waveform
selection; any nonzero spread still invalidates QAM, phase, amplitude and OFDM.
Injected effects must pass the same preflight as declared expectations before a
simulation or loopback waveform is generated.

The separate [short acoustic profile](fast-acoustic-short.md) now prioritizes a
10-second minimum transmission duration for small sources. The −6 dB clean
single-carrier preset uses QPSK, rate-2/3 QC LDPC and depth one at 920.146 baud.
Its first-source framing carries salt and protected source in one coding cycle;
the 60-byte keyed estimate is 10.4222 seconds, including 6.25 seconds of scored
quiet. Native public/keyed `fox` fixtures (56 encoded XZ bytes) exercised the
same one-interval duration. These cases establish current configuration
behavior, not acoustic sensitivity. Larger sources require more cycles.

Higher-SNR Auto choices normally target 10–10.5 seconds for small sources. At
−10 dB, the clean preset uses 366.317 baud; its 60-byte keyed estimate is
18.2977 seconds. Thus the minimum is a base duration policy, not a
promise that all Expected SNR settings or messages finish in ten seconds.
The historical clean-channel short OFDM profile used 6–16 public training
blocks to meet the same minimum. The chosen block count was fixed locally and
independent of received length. These results do not permit OFDM with nonzero
spread.
The ten-second floor applies to automatic short selection; explicit manual
waveforms retain their configured geometry. Reserving 32 bytes in every v5
short coding cycle makes the first source immediately available to the code,
at the cost of smaller later source areas and more cycles for larger files.

Earlier short-profile studies used a 231.130-baud fade cap, different source
framing and two-cycle bootstrap. Their 32.67-second −6 dB `fox` estimate and
roughly 40-second −10 dB half-keyed estimate are retained as historical results,
not current-default timings. Other earlier 10.5- and 12.5-second values were
selection heuristics. The history and its limitations are in the
[short-profile record](fast-acoustic-short.md).

The earlier two-cycle 920-baud −6 dB geometry passed its original GUI cases but
failed the joint noise/HF-worst/65%-AM case. A 9 dB margin at 461 baud passed only the
original case and failed holdouts; an 8 dB margin at 580 baud failed, as did a
diagnostic 1/2-rate, depth-two 920-baud preset. Those prototypes were removed.
A later 231-baud iteration's stock gates passed three fixed joint −6 dB cases
at rate 2/3 and three fixed joint −10 dB cases at rate 1/2. This does not establish joint HF-worst
performance below −10 dB. Calibrated flat/echo checks at −13/−16 and earlier-
geometry physical tests at measured strong signal levels remain separate
evidence; they do not qualify weak acoustic reception. The scoped API, GUI and
simulation contract checks passed 3/3 in that iteration. Ordinary Live `fox`
and default public/keyed text and binary loopback GUI checks passed over the actual speakers
and microphone at measured strong signal levels. An earlier −10 dB-preset
physical alignment failure remains unexplained; those later passes do not
establish its cause or qualify actual weak acoustic sensitivity.
The [validation record](validation.md) gives exact cases and limits.

The compact acoustic-short delay/Doppler receiver path covers QPSK at 48 kHz
from 180 baud to below 800 baud, with up to ±100 Hz frequency offset. A separate
coherent acquisition extension covers targeted reference-AWGN at about 90 baud;
this does not lower the delay/Doppler floor or qualify physical HF-worst
reception. Higher-SNR Auto geometry is under diagnosis. Explicit manual settings
keep their configured geometry.
At slower baud rates the receiver resolves long-startup CFO phase aliases with
the public repeated 64-symbol sequence. This acquisition change preserves the
independent marker check and does not change the presets.
The local presets never use measured link SNR to adjust transmit power or
symbol rate; both peers must use matching settings. Use the current
transmission estimate for the selected waveform and actual source. Historical
920- and 231-baud timings refer to different source-framing revisions and must
not be substituted for the current estimate.

Low-order decoder thresholds use the archived
[LDPC/QAM margin analysis](fast-acoustic-margin-targets.md); higher-order
thresholds use Gaussian capacity plus a 2.5 dB implementation/shaping allowance.
The sampled radio 64-QAM 3/4 result requires a larger allowance. A further
3 dB engineering allowance is used when selecting reduced-SNR modes. These
are modeled settings, not statistical error-rate or whole-file guarantees.
The nominal FM selection was based on sampled 18/20 dB results; those earlier
four-pilot-word results do not qualify its revised sixteen-pilot waveform.
SSB uses the scoped manual channel qualification described above.

A production-decoder check caught a failure that the capacity approximation
missed: 1,048,576-QAM with LDPC 1/2 failed all four screened frames at 36 dB,
even though its calculated bit information exceeded the code rate. Auto
therefore restricts rate 1/2 to QPSK and 16-QAM; denser half-rate combinations
remain available manually. This is one reason an information bound alone is
insufficient to select a practical mode. The replacement at 36 dB is
4096-QAM/LDPC 7/9, passing four frames with about 3.46% lower estimated
throughput. All corrected cable menu settings passed four production-code
AWGN frames each. The [104-frame screen and exact sources](https://github.com/mirage335-colossus/pumpModem/blob/5b343de5ac5a3e33ac404b796c9ade0ba90d9409/docs/validation-data/fast/wire-snr-screen-20260921/README.md)
include deliberate failed candidates and additional nearby points; these
decoder tests do not constitute full acoustic or cable waveform trials.

Synchronization imposes an additional floor. Ordinary narrow single-carrier
selection retains a conservative **13 dB selected-band target** inherited from
the earlier exact-marker receiver. The short acoustic acquisition model's **6 dB
target** remains a baseline assumption. A prior fade-capped short preset added
margin to that baseline: about 12 dB selected-band SNR at −6 dB reference and
8 dB at −10 dB; those values do not describe the current clean default.
These are selection assumptions, not measured sensitivity limits for the
revised receiver. Independent acquisition evidence remains required even when
LDPC payload symbols could decode at lower SNR. OFDM acquisition has 256
independently checked marker signs with at most 16 disagreements; its selection
floor is **6 dB**. After
acquisition, maintenance at the established block ordinal permits at most
32 disagreements with the same residual-energy guard. Tracking fits still
exclude the current verification tones, and maintenance does not search a new
boundary. The conditional independent-fair-sign probabilities are approximately
`2^-172.84` per acquisition check and `2^-120.36` per maintenance check, not
receiver-wide guarantees. The [integrity analysis](fast-capacity-integrity.md)
distinguishes these from the unchanged accepted-byte integrity bound.

Acoustic presets first consider narrower OFDM. The current FFT and independent
marker design require at least 512 active bins and a 1 kHz configured band.
Below that supported geometry the selector uses a narrow single carrier near
1.8 kHz. Its output amplitude is normalized to preserve the nominal OFDM
average PCM power. Radio keeps its 1.5 kHz carrier. These restrictions cause a sizable
throughput drop at the OFDM-to-single-carrier transition. Acquisition and marker
geometry constrain this transition in addition to payload error correction.

Each OFDM candidate now halves its interleave depth until its known-channel
refresh interval fits the nominal 13-block, 9.984-second interval, or depth
one is reached. This happens before candidates are compared for throughput.
The nominal Auto 13 dB setting is unchanged. Compared with the previous
depth-eight settings, the affected menu points are:

| Expected SNR | New depth | Refresh interval | Estimated public 50 MB throughput loss |
| --- | ---: | ---: | ---: |
| 6 dB | 4 | 9.984 s | 3.88% |
| 3 dB | 2 | 9.984 s | 7.87% |
| 0 dB | 1 | 10.752 s | 13.84% |

These costs use the exact unencrypted 50,000,000-byte transmission estimate,
including framing and end silence; they are not measured goodput. Still
narrower depth-one presets can exceed ten seconds between refreshes. Manual
depth eight remains available. Restart both peers with the updated application
and reselect matching Auto settings: an older running application retains its
old profiles, and depth is part of the matching wire geometry. The associated
receiver change expands pilot-only timing tracking from ±6 to ±24 samples,
retaining a 0.15-sample search grid. The
[OFDM recovery diagnosis](fast-acoustic-ofdm-recovery.md) records the evidence
and remaining limitations.

Extremely weak presets reach roughly 1–2 symbols/s. Their 2,048-symbol
single-carrier preamble alone can last many minutes, and the 64,800-bit LDPC
frames make even tiny sources slow. Airtime estimates include this cost and
actual silence long enough to finish complete absence observations. EOF and
cancellation still do not complete reception. This is a consequence of the
existing bulk-file code, not hidden short-message latency.

Narrow carriers also require correspondingly precise frequency alignment.
The presets do not add a wide RF frequency search; a radio offset harmless to
the nominal 2.4 kHz waveform can prevent acquisition at one or two baud.

## Manual timing and CLI

Single-carrier choices report symbols/s, including the exact fractional
nominal rates and lower rates down to one symbol/s. OFDM choices report
symbols/s **per tone**, plus block duration; they select FFT size while
preserving the current cyclic prefix and passband. Invalid combinations are
omitted. Changing symbol rate retains QAM, coding rate and depth. An SSB
change outside the fixed short-frame geometry selects the 64,800-bit frame.
Matching explicit settings preserve the short frame, and the Fast details
show the resulting frame size and estimated rate.

With an automatic SNR selection, rate **Auto** uses that preset's timing.
With manual settings, it restores channel-default timing for the current
waveform and retains manual coding. Expected-SNR selection always restores
the entire preset. For reproducible command-line use:

```
pump fast-info --profile acoustic --expected-snr -10 --estimate-bytes 100000
pump fast-info --profile ssb --expected-snr 10 --estimate-bytes 50000000
pump fast-info --profile wire --expected-snr 40 --qam 4096
```

Explicit CLI values override the preset independently of argument order.
`--expected-snr` requires capacity format. `--format classic` preserves the
earlier waveforms. The JSON report gives `expected_snr_db`,
`snr_reference_bandwidth_hz`, `selected_band_snr_db_assumed`,
`reference_band_shannon_capacity_bps` and `snr_preset_unmodified`.

Other capacity single carriers use the v4 profile context, including the
sixteen-symbol pilot-word revision and selected LDPC rate. SSB capacity now
uses v6 to bind the 256-symbol marker length and every-interval cadence; the
acoustic-short first-source format remains v5. Update both peers to matching
profile contexts and settings. Acoustic OFDM and classic identities are
unchanged.

## Verification

Preset regressions cover the entire menu span, valid bandwidths, modeled
throughput below the reference Shannon limit, the SSB short-to-long frame
boundary, public training/pilot geometry, exact nominal settings and rate IDs,
overrides, and invalid inputs. Shared
GUI tests cover channel retention, active-transfer controls, mode isolation
and layout. Sampled radio tests and their limitations are recorded in the
[radio profile study](fast-radio-capacity.md). Low-rate DSP tests exercise
streamed audio without allocating a full long recording, including exact
interval recovery and absence completion. In the earlier low-rate validation,
clean 5/15-baud waveforms recovered exact interval bits. A radio −10 dB reference-SNR fixture
uses 16-QAM at 10.935 baud in a 12.0285 Hz band: a complete 64,800-bit LDPC
frame recovers exact source bytes in nine decoding iterations despite raw
bit errors. The same full-band white-noise density continues throughout the
real trailing silence, and EOF does not complete reception. That run processes
1,837.68 seconds of sampled 48 kHz audio with about 1.32 MB of RX workspace.
It tests one corrected frame, not a complete file or a success probability.
Those historical measurements do not qualify the revised receiver or changed
capacity waveform. A canonical acoustic echo continuation regression also
exposed premature completion with an earlier raw-marker cutoff. The revised
geometry-normalized criterion has passed that fixed regression and its matched
one-path control; configuration checks and source-integrity bounds remain
separate from this bounded DSP evidence. Current checks and remaining live-test limits belong in
the [validation record](validation.md). The earlier
[integration logs](https://github.com/mirage335-colossus/pumpModem/blob/5b343de5ac5a3e33ac404b796c9ade0ba90d9409/docs/validation-data/fast/snr-presets-20260921/README.md)
record their source-specific Fast/GUI and native checks.

The reported premature completion at acoustic −10 dB was subsequently
reproduced on a physical speaker/microphone link and corrected. A failed pilot
no longer prevents later good pilots from restoring reception; the narrow
acoustic fallback's unintended 10 dB output-power increase was also removed.
See the [diagnosis and measured comparisons](fast-acoustic-low-snr-recovery.md).

Subsequent [physical cable level calibration](fast-cable-level-calibration.md)
retained amplitude 0.30 for cable and radio single-carrier profiles. Their
settled output power already stays constant as bandwidth narrows; no extra
bandwidth-dependent attenuation was justified by the connected cable tests.
The radio audio waveform was tested through that cable, not through an IC-7100.
