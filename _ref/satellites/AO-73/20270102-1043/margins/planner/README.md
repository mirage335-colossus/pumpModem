# Native opening-time link forecast reconstruction

This probe reproduces the AO-73 GUI's broadcast-area reference forecast from the
actual DATA opening (Unix UTC `1798887088.128`) and then evaluates the same
native link model at Cedar Park, Fort Worth and Loveland, Colorado. It uses the
fresh archived AO-73 OMM, the application's public mode catalog, normal Auto TX
power and vertical-antenna installation patterns, typical noise, 0 dBi peer/TX
gain, and the native pass-word energy integration. This reconstruction is conditional. It cannot establish
actual RF performance or which predictions the armed GUI had cached.

`forecast.cpp` calls the production `pass_receive_plans`, `pass_word_plan`,
`satellite_drive_watts`, `satellite_budget`, and the same `detail::PassEnergy`
word accumulator used by the scheduler. The waveform requirement is computed
from the native public AO-73 quote (`reference.cn0_db_hz - reference.margin_db`). The probe verifies that the result is
17.45974 dB-Hz and that the matched calendar is 80 looks × 7 copies × depth 3,
286.72 s, with 2.048 s openings. It adds the one-second AO-73 interruption
allowance via `matrix_interruption`. The waveform integration therefore follows
the application's modeled interrupted word treatment. The sweep samples 286.72⁄1152 s (about 0.249 s)
apart, finer than the scheduler's area-search spacing.

## Reading the table

See the [archived forecast table](forecast.tsv). With the native test target built in `build/dev`, run `python3 _ref/satellites/AO-73/20270102-1043/margins/planner/run.py` from the
repository root. It compiles this small probe against the current native test
link command and writes the reproducible table to ignored
`local-evidence/ao73-margin/planner/forecast.tsv`.

`BCAST50` is the GUI's broadcast 50% area reference, with its downlink geometry
computed from the satellite altitude and that reference fraction. It is not a
physical remote receiver. For each row, `TX_elev_min_deg` and `RX_elev_min_deg`
are minima over the modeled DATA interval. `PEP_W_at_open`, spacecraft input,
carrier EIRP and automatic antenna-pattern losses are at the opening sample.
The `*_CNo_min` columns are the lowest separate leg C/N0 values during the word.
`CNo_combined_word` is the linear-energy integrated word level after the public
tone/interleave placement. `min_instant_margin` is the lowest instantaneous
combined level minus the native waveform requirement. `word_margin` is the
whole-word integrated C/N0 minus that requirement. The user-requested 3 dB
reserve is separate, hence `word_margin_minus_3dBreserve`.

`uplink_path_loss_max_dB` and `downlink_path_loss_max_dB` are the greatest
modeled path losses over the sweep. Auto vertical
installation loss is reported separately at opening. The baseline does not
model local trees, terrain shadowing, feedline/reflection loss, antenna rotation,
uncalibrated radio meter values, or variable spacecraft output. Paired 1 dB and 3 dB
perturbations subtract the selected amount from ground TX gain or relay gain in
the model. Use these for sensitivity checks only. The measured raw SWR
code has no known mapping to either loss. No external amplifier is included.

## Reconstruction result and limit

The broadcast-reference baseline gives 6.70395 dB whole-word margin above the
native 17.45974 dB-Hz waveform requirement, and 3.70395 dB after subtracting the
GUI's 3 dB reserve. Its weakest instantaneous sample is 3.62857 dB above the
waveform requirement. This reproduces the GUI's displayed 6.7 dB planning
minimum. At the same opening and Auto-power assumption, the modeled whole-word
margins are 9.95161 dB at Cedar Park, 9.78011 dB at Fort Worth, and 5.66371 dB
at Loveland, Colorado. The latter is just 2.66371 dB over the
requested reserve. Geometry and antenna-pattern terms explain why these sites
differ. No one result calibrates the web SDRs.

An extra 1 dB loss at the station or in the relay reduces the broadcast word
margin by about 1 dB.
Adding 3 dB to each lowers it to about 0.70 dB, under the 3 dB reserve.
The ground-loss perturbation is a useful conditional bound on the user's
rotated-antenna/higher-SWR hypothesis, but it is not evidence that the real
antenna lost 1 or 3 dB. Station meter maxima are uncalibrated, and there is no
contemporaneous delivered-power, antenna-pattern or spacecraft-EIRP measurement.
The live pass therefore supports neither a measured link-budget correction nor
an attribution to ground SWR versus spacecraft output. It does show the forecast
has little spare room at the low-elevation outer geometry and that a few dB of
real loss would matter.

The live receive evidence in the parent AO-73 record constrains reception
separately from this forward link forecast. The GUI decoded the actual payload
from the Fort Worth recording, while modest injected-noise trials were mixed
(one +0.112 dB and one +0.269 dB trial missed). SDR amplitude/noise bandwidth and
AGC were not calibrated, so those values do not measure residual satellite-link
margin in dB-Hz. Keep planner estimates, observed site decoding, and extra-noise
receiver tests as distinct evidence.

For context, the broadcast reference's maximum modeled total uplink/downlink
path losses across the word are 158.06435/147.87711 dB. Fort Worth's are
158.06435/148.60189 dB. These maxima occur in changing geometry and are not the
losses at the opening sample.

## Does the modeled pattern explain the direction of the difference?

The same build writes [bins.tsv](bins.tsv) for Fort Worth and Loveland.
For each 10.24 s interval it averages 40 midpoint samples of combined C/N0
in linear power. The other columns show arithmetic means of modeled ground
drive in watts and the two separate installation losses in dB. These are
time averages for a shape comparison, separate from the interleaved
whole-word forecast. Neither the audio nor the PA telemetry enters the model.

[compare.py](compare.py) uses the [matched pairs](../sites/rise-set-matches.tsv)
and [center comparison](../sites/window-summary.tsv). Run it from the root
and compare stdout with [changes.tsv](changes.tsv). The reference for the
center is the mean linear power of both neighbors. For every pair the
observation is the change in 48 Hz signal-to-local-noise ratio. Subtracting
the model change cancels constant offsets between a given receiver and the
model. Time-varying discrepancies remain.

| Same elevation at Cedar Park | Setting stronger after downlink range correction | Setting stronger relative to full model | Median observed change minus model |
|---|---:|---:|---:|
| Fort Worth | 9/11 | 5/11 | −0.34 dB |
| Loveland | 8/11 | 8/11 | +4.60 dB |

This tests the sensitivity of the interpretation to a plausible receiver
pattern. Fort Worth is much closer to overhead earlier in the word. Its
modeled receive installation loss reaches 15 dB then falls again. This
alone can materially alter a rise/set comparison. The two receivers do
not show a consistent extra deficit on the rise after the model correction.
The real receive antennas and obstructions differ from the assumed verticals.
The change of sign is a reason to withhold a quantitative TX pattern claim.

At peak Cedar Park elevation the model's TX installation loss is already
near its 15 dB cap on all three adjacent bins. The nominal drive rises
from 20.3 W at opening to 35 W in this part of the model. The GUI record
has no calibrated measurement of that trajectory. The model predicts a
local change of **+0.20 dB at Fort Worth and +0.04 dB at Loveland**, while
the recorded signal ratios change by **−6.34 and −3.34 dB** respectively.
An additional brief common fade, a sharper overhead null or a tracking
problem would merit consideration. No unique explanation follows from
this comparison.
