# Quartz dynamics and environmental exposure

[Review overview](README.md) · [Device and output evidence](hardware-evidence.md) ·
[Measurement plan](../../../_appraisal/oscillator/Sol-6.2/measurement-plan.md)

## Frequency and temperature have different histories

Let y(t) = (f(t) − f₀)/f₀. A local equilibrium curve g(T) for one oscillator
predicts dy/dt = g′(T) dT/dt if the relevant part of the oscillator is at T
and changes slowly enough for equilibrium to apply. AT-cut quartz commonly
has a cubic-like static curve whose slope varies with operating point and
cut angle. A low-frequency tuning-fork crystal commonly has a parabolic
curve with a turnover near room temperature. Curvature, turnover and the
load used in the oscillator circuit matter. Across a turnover, steady
heating can produce opposite frequency slopes before and after it. Across
a large excursion, a fixed ppm/°C number can misrepresent both sign and
magnitude. [IEC quartz crystal guidance, 2025](https://www.iteh.eu/catalog/standards/iec/cb2e50c0-d18a-4773-8abe-3d495b1fd940/iec-60122-2-2025),
[Epson FC2012AN tuning-fork specification](https://download.epsondevice.com/td/pdf/td_xtal_32khz/FC2012AN_X1A0001710005_en.pdf)

The usual measurement of static stability holds each temperature until
settling. IEC 62884-1 also describes a continuous 0.5 °C/min test when the
product does not specify otherwise, and calls for a draught shield where
airflow changes the power dissipated. This is a repeatable test stimulus.
A board in a radio, vehicle or computer may see a different temperature
trajectory and a different internal gradient. [IEC 62884-1:2017,
frequency-temperature test](https://standards.iteh.ai/catalog/standards/iec/075b289a-28fd-424b-9c08-732b49445fe9/iec-62884-1-2017)

Dynamic stress can contribute to frequency even if the quasi-static
coefficient is near zero. Walls and Gagnepain give examples for 5 MHz
resonators in terms of ΔT in kelvins from turnover and dT/dt in K/s.
The representative fractional dynamic coefficients in their AT- and
SC-cut formulas are approximately −10⁻⁵ and +10⁻⁷ seconds per kelvin,
respectively, multiplying dT/dt. Their fitted SC-cut example used
±4 °C sinusoidal excitations at roughly 0.9 and 1.8 mHz and gave a
coefficient of about 3×10⁻⁷ s/K. The two values attributed to SC-cut
devices refer to different examples. A term proportional to dT/dt is
part of the **frequency** error. Its contribution to frequency slew
in the simplified model scales with d²T/dt², so a ramp onset or stop
can be important even if the ramp itself looks mild. The formulas
describe precision resonator examples. The choice of cut, overtone,
mounting, thermal path and drive can change the response. [Walls and
Gagnepain, IEEE TUFFC, 1992](https://tf.nist.gov/general/pdf/1168.pdf)

A temperature sensor placed near a crystal can lead or lag the resonator.
Different regions of the resonator can heat at different rates. One
controlled quartz crystal microbalance experiment compared a uniformly
heated crystal with the same sensing arrangement under local electrode
heating. At about 100 °C the reported frequency difference was about
1.6 kHz. Its geometry, heating and sensing load are specific to the QCM.
The result establishes a limitation of representing the temperature field
by one sensor or its mean. Thermomechanical analyses of packaged AT-cut
resonators likewise relate frequency deviation to mounting stress from
thermal expansion mismatch. [Magni et al., Sensors, 2022](https://doi.org/10.3390/s22197256),
[Yong, Patel and Tanaka, IEEE Ultrasonics Symposium, 2006, public abstract](https://doi.org/10.1109/ULTSYM.2006.150)

Thermal hysteresis can persist at the same sensor temperature on different
heating and cooling paths. Wang and Wu tested ten nominal 10 MHz AT-cut
samples in a 25→80→−40→80 °C protocol and reported an average hysteresis
of roughly 700 ppb. Turning points mattered in their experiments. Ramp
speed had little effect on the reported hysteresis center in the tested
conditions, while differential sensor and crystal lag produces a separate
rate-dependent error. Those findings support using thermal history when
fitting TCXO residuals and keeping hysteresis distinct from mere delay.
They do not identify a 700 ppb step, a transient slew, or a value for all
compensated oscillators. [Wang and Wu, Sensors, 2020, §§2–4](https://doi.org/10.3390/s20236812)

An oven usually attenuates ambient change after warm-up. It adds a heater,
controller and thermal poles, which can produce overshoot, cycling and
retrace after an outage. An older NIST treatment illustrates this with an
assumed 1,000-fold thermal isolation and 100 s thermal constant, giving
an internal 1 mK response to a 1 °C exterior step. That is a calculated
example. An IEEE tutorial shows two oven examples reaching oven temperature
in about six minutes. Its AT-cut frequency trace continues recovering
after that point while the SC-cut example settles at about the same time
as the oven. Cuts, packages and controller designs change that relationship.
[Walls and Vig, fundamental limits, 1995](https://tf.nist.gov/general/pdf/581.pdf#page=7),
[IEEE quartz frequency standards tutorial, Fig. 22](https://ieee-uffc.org/files/ieeeuffcorg/2021-12/Introquartzfrequencystandards.pdf)

Activity dips create narrow temperature regions of abnormal frequency
sensitivity or amplitude. Coupling to another resonant mode can change
the local slope sign or interrupt oscillation. Drive level and load can
move the affected regions. For a receiver, a frequency step, phase jump
or interruption needs separate handling from continuous bounded slew.
The IEEE test guidance emphasizes separating thermal transients from
equilibrium behavior. Settling can take minutes to hours in non-SC-cut
examples. One linear transfer function can miss history and nonlinear
interactions. [IEEE Std 1193 Working Group 3 report](https://tf.nist.gov/general/pdf/975.pdf),
[IEEE quartz frequency standards tutorial](https://ieee-uffc.org/files/ieeeuffcorg/2021-12/Introquartzfrequencystandards.pdf)

## Environmental mechanisms and their scales

| Exposure | What the evidence supports | What to log for a modem |
| --- | --- | --- |
| Settled room and ordinary HVAC | A GPS-referenced PC timing experiment observed about 1 °C peak-to-peak near its oscillator on an approximately 30-minute cycle. The host's measured PLL response suppressed the effect and its temperature fit was local. NIST found computer clock environmental perturbations on scales of thousands of seconds, with network jitter important at short scales. | Room and local incoming air, enclosure and board temperature, HVAC state, firmware and synchronization logs. A direct draft is distinct from a gradual room cycle. |
| Fan starts, electronics load, TX duty, airflow | An oscillator vendor tested a fan 6 inches from several oscillator designs, including 5-minute on/off cycles. Fan exposure degraded stability at some averaging times and improved it at others, depending on oscillator model and exposure. Laptop audio and IC-7100 bench traces likewise show slope changes around fan or TX events. | Fan command and speed, direction and location of airflow, case orientation, TX power and keying, nearby processor and power state, supply voltage. Measure electronics load and temperature separately. |
| Parked vehicles, hot cabin, move into shade | Horak et al. describe large solar heating in closed parked cabins, typical internal excess of 20–35 K in cited measurements, and a common scale of tens of minutes after ventilation stops. Their model predicts different times of peak heating under different insulation. Al-Khulaifi et al. sampled ten white sedans under different parking conditions on one day and report cabin air around 35–50 °C and hottest exterior points around 38–54 °C. | Time since parking, local irradiance and shade, window state, humidity, vent flow, equipment placement and package temperature. A dashboard enclosure, footwell and sunlit outside case see different forcing. The studies measured cabin or vehicle conditions. |
| Cloud edges and sun/shade transitions | Radiative input can change quickly while enclosure and crystal temperatures respond with thermal inertia. A 2024 vehicle roof PV study used 1–3 s samples totaling about 60 h. Its steady-state temperature models became more predictive when averaged over about 1,000–1,500 s or longer. The PV laminate and mounting differ from a radio. | Irradiance near and in the plane of the device, surface and internal temperatures, airflow and shade events. A weather station several kilometres away or an hourly forecast can miss a local radiative transition. |
| Humidity, dew and pressure | Wallis's four 5 MHz precision quartz units responded differently to a large RH step. In some the shift was of order 10⁻⁹ for an RH change normalized to 100 percentage points, with time constants of days. The mechanism can involve thermal conductance, package stress and circuit parasitics. Ordinary humidity changes and condensation are physically different regimes. | RH with local temperature and dew-point margin, package type, pressure where relevant, and enclosure state. Mark condensation or instability as a separate event. |
| Storage, restart, supply and mechanical load | Slow aging, post-power-cycle retrace, circuit load and voltage, shock/vibration, mounting or orientation changes can all move frequency. Warm-up often includes multiple time constants. Vehicle vibration can create faster modulation without a monotone drift. Large out-of-rating temperature excursions can change the operating mechanism and cause loss of lock or output. | Power-off duration and storage, repeated starts, voltage/current, mechanical state and motion, lock or clipping flags. Keep over-limit failures and equipment operating limits visible. |

Sources for the exposure rows, in order.

1. [PC HVAC experiment](https://www.ijs.si/time/temp-compensation/),
   [NIST computer clock analysis, 2020](https://pmc.ncbi.nlm.nih.gov/articles/PMC9017020/).
2. [Microchip/Vectron fan tests, pp. 9–13](https://www.microchip.com/content/dam/mchp/documents/VOP/ApplicationNotes/ApplicationNotes/Environmental%20Influences%20on%20Quartz%20Oscillator%20Short%20Term%20Stability.pdf#page=9),
   [DL4YHF audio measurements](https://www.qsl.net/dl4yhf/speclab/frqcalib.htm#soundcard_drift_tests),
   [PA2S IC-7100 traces](https://www.dx.nl/?p=1200).
3. [Horak et al., Theoretical and Applied Climatology, 2017](https://doi.org/10.1007/s00704-016-1861-3),
   [Al-Khulaifi et al., Frontiers, 2022](https://doi.org/10.3389/fbuil.2022.1041305).
4. [Patel et al., Progress in Photovoltaics, 2024](https://doi.org/10.1002/pip.3832),
   [cloud irradiance and module response, 2023](https://doi.org/10.5194/amt-16-4975-2023).
5. [Wallis, Frequency Control Symposium, 1988](https://tf.nist.gov/general/pdf/786.pdf).
6. [Mścichowski et al., Sensors, 2026, §§3–7](https://doi.org/10.3390/s26175425),
   [SiTime over-temperature tests, vendor evidence](https://www.sitime.com/support/resource-library/application-notes/an10063-tcxo-and-ocxo-stability-degradation).

The 2026 review distinguishes thermal gradients, lag, hysteresis and
self-heating and finds inconsistent application of comparable test methods.
Pressure and humidity data are particularly sparse. The older IEEE/NIST
review likewise reports dependence on specimen and history. These sources
support testing distinct mechanisms and their interactions. A room
temperature ramp is an incomplete proxy for the worst local gradient or
electrical event. [Mścichowski et al., 2026, §§3.5, 6–7](https://doi.org/10.3390/s26175425),
[Walls and Gagnepain, 1992](https://doi.org/10.1109/58.139120)

For a bounded stress study, describe the hardware, permitted temperature
and humidity range, minimum equilibration or power-off time, and whether
TX, fan transitions and controller mode changes are in scope. A severe
in-range warm-up or gradient is useful for testing a continuous receiver
model. A brownout, reference disconnect, converter reset or condensation
event can instead require reacquisition or a gap. A maximum from any
finite set of these trials is an observed maximum for that test.
