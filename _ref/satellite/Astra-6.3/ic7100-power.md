# IC-7100 RF power during satellite operation

**22 December update.** The [mean demand model](automatic-demand.md)
revises the LEO targets and floors. The [later RS-44 test](rs44-auto-field.md)
gives raw output indications during FT4 audio at several settings.

The [earlier transponder calculation](transponder-budget.md#how-automatic-drive-is-chosen) records the previous RF targets. For the current distinction between choosing an Auto floor and rounding an RF ceiling, see [the minimum setting](#station-output-at-the-minimum-setting).

21 December 2026 UTC. The user has metered an IC-7100 operating successfully at its one-percent RF POWER setting. That observation motivates the low-percentage path below. It does not calibrate a different radio, band, load or modulation. This extends [the IC-7100 integration study](ic-7100.md) and the [two-leg thermal budget](thermal-model.md).

## Manufacturer information and its limits

Icom's [current USA specifications](https://www.icomjapan.com/lineup/products/131/?open=2) list SSB/CW/RTTY/FM/DV outputs of 2–100 W on HF/50 MHz, 2–50 W on 144 MHz and 2–35 W on 430/440 MHz. The [Basic Manual, section 3-23](https://icomuk.co.uk/files/icom/PDF/productManual/IC-7100_ENG_Paper_0.pdf#page=55) describes independent RF output settings for the HF, 50, 70, 144 and 430 MHz bands. The advertised two-watt lower endpoint is a specification, while the user's one-percent observation is a station-specific measured result. Neither establishes a universal minimum controlled SSB waveform power.

The [Full Manual download page](https://www.icomjapan.com/support/manual/2288/) identifies the manufacturer's full operating reference. Section 20-3 of the Advanced Instructions, also accessible in [the manual viewer](https://www.manualowl.com/m/Icom/IC-7100/Manual/366347?page=360), documents command `14 0A` for reading or setting RF POWER, with a packed decimal range from 0000 to 0255. It identifies endpoints as minimum and maximum. It gives no calibrated watts transfer function. The same command table documents `07 B0` for exchanging the two VFOs. Commands `25` and `26` address the selected and unselected VFO in compatible firmware, as described in the existing integration study. No transmission is needed to set or read these controls.

The radio's power-meter command is a separate relative indication. A correct control-register readback cannot independently establish conducted RF power or linearity. The user's meter result supports permitting one-percent operation on this station, with physical calibration remaining necessary for an accurate limit.

## Implemented control interpretation

The [station selector](../../../src/gui/matrix/satellite_panel.cpp)
and the [power controller](../../../include/datapump/satellite/uplink.hpp)
distinguish a **menu selection** from the **computed drive**. With USB
control, **Auto** enables the full 1–100% range. Numeric choices through
4 W impose a station limit. The earlier menu offered several equivalent
Auto choices above 4 W. The single entry keeps the original 40 W numeric
identifier for the planner and calibration. That identifier represents
the full range only under USB control. Manual dials still uses literal
watts. The former fixed 4 W cap on all USB operation is superseded.

The caller supplies `RigPlan::tx_power_watts` as the literal planned drive after applying the station limit, spacecraft illumination policy and exciter scale. Empty means the power control is left alone. Receive-only plans do not read or change RF POWER. The [uplink policy](../../../include/datapump/satellite/uplink.hpp) maps the actual TX dial to a nominal power scale and rounds the allowed fraction down to whole percentage points with a 1% minimum. An external converter requires using the IC-7100's actual IF transmit band for its control setting, while accounting for the converter separately in the link model.

The [CI-V layer](../../../src/satellite/rig.cpp) converts that chosen whole percentage to the nearest register with `floor((255 × percent + 50) / 100)` and packs the result as two decimal bytes. For example, the raw value for one percent is 3, encoded as `00 03`. The percentage itself is rounded down before encoding. Choosing the nearest raw representation avoids moving below that display step merely because 255 is not divisible by 100. The raw fraction is about 1.176%, which must not be presented as a measured one-percent RF power bound. The display and actual output still depend on the firmware and station. One percent of the nominal band outputs corresponds to 1 W, 0.5 W and 0.35 W for HF/50, 144 and 430 MHz respectively. These watt values are references for planning and calibration. The [Hamlib Icom backend](https://raw.githubusercontent.com/Hamlib/Hamlib/master/rigs/icom/icom.c), inspected on this date, likewise represents normalized controls through the nearest integer code on its 0–255 scale. Its returned normalized level divides the read code by 255. This corroborates the register interpretation, without calibrating the IC-7100's power output or display rounding.

### Station output at the minimum setting

The original policy rejected every target below the nominal 1% output.
A radio setting alone does not describe a lossy antenna system or a
station with external attenuation. A positive **TX power** selection
below that first step now declares the station output expected at 1%.
This needs no separate attenuator entry. The [planner](../../../src/gui/matrix/satellite_link.cpp)
retains the declaration for the budget. The radio receives the minimum
percentage through the usual preflight and readback path.

For example, 2 mW at a nominal 500 mW step corresponds to a factor
of 250 in power, about 24 dB. Substituting 500 mW in the link estimate
would overstate the uplink by that amount. Data Pump does not insert
24 dB of audio attenuation. The operator supplies that assumption
through the declared watts. Count the loss once when specifying
antenna or converter gain. The existing optional audio calibration and
average-power courtesy controls still apply independently.

A closer or higher gain path can call for still less drive. For example,
if the station specifies 100 mW at 1% and the model recommends 70 mW,
the radio stays at 1%, the planner uses the declared 100 mW and the
panel flags the overrun. The difference is advisory. A 1% command
cannot promise 70 mW. Check actual output and the downlink level.

**Before the 22 December change**, Auto and numeric limits at or above
the nominal first step both excluded a path requiring less than that
step. Auto still supplies no evidence of extra attenuation at 1%.

**Current linear LEO behavior.** The [planner](../../../include/datapump/satellite/uplink.hpp)
applies an Auto floor before clipping to the available limits. Positive
net antenna gain reduces the floor. If it reaches at least one exciter
step, the floor rounds **up** to a whole step. This can command more than
the ideal 20% demand calculation. A floor smaller than one step is
inactive. Ordinary drive and upper limits round **down**. A numeric
limit through 4 W disables the Auto floor. For a limit at or above one
step, a modeled request below that step can therefore leave only RX.
The explicit below-step declaration described above is a separate case.

The [planning regression](../../../tests/test_satellite_planning.cpp)
uses an artificial 100 km range to make the boundary visible. For
RS-44 at 0 dBi the calculation gives **2 W with Auto**, **no eligible
drive with a 1 W ceiling**, and **1% with a declared 100 mW**. With
10 dBi net gain even Auto has no eligible drive in this example.
These numbers test policy at a constructed range outside a real RS-44 pass.
The radio layer rejects nonfinite, nonpositive and above-scale
requests. Failing to decode a signal never authorizes increased drive.

## Extended dials

The automatic satellite controller applies one policy across the dial.
The frequency range dropdown filters catalog modes. The [radio](../../../src/satellite/rig.cpp)
accepts a request if it fits the command format, then checks the actual
response and readback. Only **Manual dials** delegates the RF setting
to independent equipment. Console power is a separate fixed declaration.

| Rounded exciter dial | Nominal 100% reference | Nominal 1% |
|---|---:|---:|
| Below 100 MHz | 100 W | 1 W |
| 100 to below 200 MHz | 50 W | 0.5 W |
| 200 MHz and above | 35 W | 0.35 W |

The software extrapolates the published HF/50, 144 and 430 MHz maxima.
These intervals keep the same scale on either side of 144 and 430 MHz.
They are engineering assumptions, particularly in gaps, on 70 MHz,
on extended dials and with other radios. They imply no tuning coverage
or measured conversion from the register to watts. The controller uses 30, 60, 100 and 200 MHz as boundaries between
power groups. It restores the previous setting before borrowing
another group and requires a matching calibration.

For each sampled geometry the [uplink model](../../../include/datapump/satellite/uplink.hpp)
computes the spacecraft illumination target at RF, accounts for net
transmit chain gain and the applicable envelope and Auto floor, then
applies exciter and station limits. For ordinary selections it rounds
down once on the **exciter** scale. A 1.25 W
limit at a 170.1 MHz IF permits at most 2% (nominal 1 W). At closer
range or higher gain the result can be lower. The pass planner keeps
the smallest sampled setting. Doppler crossing a nominal band edge
does not change control ownership. The radio stays at one verified
setting during playback. Courtesy can reduce the waveform's mean power.

On a nominal 50 W exciter, **Auto** permits 100%, as the former **Auto 5W** choice did.
If the planner computes 5 W, the [serial driver](../../../src/satellite/rig.cpp)
requests **10%** (raw 26), and if it computes 50 W it requests **100%**
(raw 255, packed as `02 55`). An ordinary 4 W limit permits 8% on this
exciter and 11% (3.85 W) on a nominal 35 W exciter. Applying the menu
threshold again to a computed drive could turn a modest command into
full output. The controller, simulation, pass forecast and calibration
all use the actual planned drive after selection.

The coverage and transfer calculations cannot bound actual RF from
a modified transmitter. Verify output, spectral purity and converter
gain independently. A 1% command can exceed the declared station output
if assumed losses are absent or change. A successful readback verifies
only the requested control.

## Radio ownership and transitions

The native radio worker retains one open serial owner and the original dials, modes, DATA flags, filters and split setting. To access the split transmitter's band-specific power while receiving, it exchanges the two VFOs, verifies the complete exchanged state, reads the existing power, applies the requested raw level, reads it back, exchanges back and verifies the returned state. It checks RX before exchanging or changing power. At most one TX band's power is borrowed at a time. A band change first restores the prior band's saved level before borrowing the new band's level.

Ordinary Doppler updates change only the dials. The five-second idle verification reads the dials without disturbing reception. Repeated VFO exchanges could break a long incoming word. Power checks are instead made when acquiring or changing a setting, immediately before local output, during recovery and at handoff. A front-panel power change is preserved and reported. The controller does not overwrite it as a new borrowed baseline. A rejected write or mismatched readback makes the state uncertain and disables automatic retry until the session is restarted. When possible, a failed power transaction still returns the exchanged VFOs before reporting failure. A timeout or physical front-panel TX during that transaction can prevent this recovery, requiring operator verification of the actual dials and power.

Before local output starts, `Monitor::begin_transmit(mode, maximum_watts)` requests fresh power and full radio readback from the serial owner, waits for the transaction and checks the matching acknowledged mode, dials and power limit. The successful verification and transmit-state latch share the same mutex, preventing another power transaction from intervening before the caller starts output. It returns whether that state is ready. This operation sends no PTT command. During the interval, same-band frequency tracking continues, while power inspection, VFO exchange, mode changes and power changes are excluded. `Monitor::transmitting(false)` ends that interval. The worker retains its original power snapshot throughout, enabling later restoration. An explicit release without restoration discards that snapshot and leaves the actual power at its current value.

Leaving automatic control restores the borrowed power only while receiving and after checking that the operator has not changed the borrowed radio state. It then restores the original dials and modes. Every control exchange shares the existing bounded deadline. Software cannot make CI-V acknowledgments instantaneous, prevent a front-panel action between commands, or verify RF power using only the register.

## Device-free checks

The native [CI-V tests](../../../tests/test_satellite_rig.cpp) exercise correct split-band selection, one-percent encoding, per-band restoration, exact dial/mode restoration, negative acknowledgments, unchanged power after a claimed acknowledgment, invalid readback, timeout, manual edits and invalid requests. Normal Doppler ticks issue neither power writes nor VFO exchanges. A keyed same-band frequency update succeeds without either operation. Power changes while the transmit interval is active are rejected. Receive-only operation leaves power untouched even when an optional power field is supplied.

The [monitor checks](../../../tests/test_satellite_monitor.cpp) additionally use an injected local byte transport to exercise fresh arming, Doppler updates during the marked transmit interval, absence of power/VFO operations during that interval and retention of the original power snapshot through restoration. A power increase made just before arming is detected and preserved. Missing radio setup, failed USB control and an operator-assumed manual receive dial cannot arm an automatic powered transmission. The native CI-V and monitor suites passed with extended-dial power control. Earlier ASan/UBSan checks covered the original radio control and monitor changes with leak detection disabled. These checks verify native ownership and protocol behavior. No physical USB radio, wattmeter, amplifier, antenna or satellite was exercised for this implementation.

## Calibrated audio must match the RF POWER setting

The Console's calibrated PEP reference describes a measured audio-to-RF relationship at a particular radio power setting. Automatically reusing a reference measured at full radio output after reducing RF POWER can underdrive the intended waveform. Scaling that reference by the percentage alone would assume an unmeasured transfer law.

For live automatic Satellite tracking with Radio calibration enabled, the existing station action is labeled **Apply + PEP**. The pass pane explains whether the calibration reference is confirmed. The operator first measures and enters the Transmission tab's PEP reference at the displayed RF setting, then uses that action to confirm it. Confirmation requires an already acknowledged power context before the action and the identical configured context afterward. Applying a new USB port, band, mode or power setting cannot confirm it in the same action while the new setting remains unverified.

The confirmation records the active satellite mode, actual radio transmit band, nominal percentage, serial device, audio output device, antenna gain, selected power limit and converted PEP reference in watts. A mismatch requires confirmation for the new setting. Ordinary Doppler changes within the same band do not invalidate it. Neither the stored context nor the device identifier is displayed. The native application never infers a new PEP value from the old one. This check applies to calibrated automatic output. Manual radio control and the existing calibration-Off audio path remain available.

The duplex controller regression preserves capture and prevents playback when an unverified automatic setup tries to reuse a Console PEP reference. It also checks that a port or gain change cannot silently affirm that reference. Physical calibration accuracy remains the operator's measurement responsibility.

The binding uses the shared native `satellite_calibration.hpp` implementation. Positive checks confirm a successfully applied, previously verified, unchanged context. Separate cases change the RF context, audio device, antenna gain, power limit or measured PEP and verify that the reference does not transfer. A failed Apply and a missing prior verification cannot confirm it. The complete native duplex fixture passed with these controls and the GUI rejection path. Early private wrapper attempts selected sibling `controller.cpp` files by basename, so they were invalid exact-source comparisons. After selecting the intended Matrix source explicitly, the noise-button fixture also exposed an unrelated disabled-button precondition. The final regression exercises direct Transmit dispatch so that its calibration guard is actually reached, and verifies that no playback starts and the previous receive state is preserved.
