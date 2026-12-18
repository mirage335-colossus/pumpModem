# Can an omnidirectional page be weak enough to share?

The key measurement is **how much of the noise at the intended receiver comes from the spacecraft**. If that contribution is tiny, a signal buried in the spacecraft's own noise can be far deeper under the listener's local noise. An operator with a better antenna may see that same signal clearly. This chapter calculates the trade, then examines the limits of the calculation. No actual EIRP, permitted loading or reliable Matrix threshold for an amateur satellite is inferred.

## Define the power planes

Use $C$ for mean wanted DATA power while active, $N_0$ for effective noise power density in W/Hz at a stated plane, and $X=C/N_0$ in Hz. $10\log_{10}X$ relative to 1 Hz is in dB-Hz. In bandwidth $B$ with flat noise and all the wanted power inside, $C/N$ in dB is $X_{\rm dBHz}-10\log_{10}(B/\mathrm{Hz})$. Energy over an active duration $T$ gives $E/N_0$ in dB equal to $X_{\rm dBHz}+10\log_{10}(T/\mathrm{s})$ at constant power. A 5.12 s word at 18 dB-Hz has 25.09 dB total $E/N_0$ before channel and receiver losses. One 160 ms tone contributes 10.04 dB. The corresponding 2,500 Hz reference SNR is −15.98 dB. Those are three descriptions of the same ideal signal. A noise-bandwidth label is essential.

Source power, effective isotropic radiated power (EIRP), transponder input power, per-signal transponder output and the ground receiver's measured power are different. Use realized gain in the direction of the ray. Include feed, polarization, pointing, body, site and propagation losses once each. Refer receive noise and gain to the same plane, including feeder attenuation and its thermal contribution. In an example with gain in dBi and equivalent system noise temperature in K, $G/T=G-10\log_{10}(T_{\rm sys}/\mathrm{K})$ in dB/K.

The free-space term is $L=20\log_{10}(4\pi \rho f/c)$ dB, following [ITU-R P.525-5](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.525-5-202411-I%21%21PDF-E.pdf). The one-leg equation is

$$
X_{\rm dBHz}=\mathrm{EIRP}_{\rm dBW}-L-L_{\rm other}+(G/T)_{\rm dB/K}+228.60 .
$$

The constant is $-10\log_{10}k$ in the indicated units, using $k=1.380649\times10^{-23}$ J/K. For the uplink use the spacecraft receive $G/T$. For the downlink use **that user's allocated output EIRP** toward B and B's $G/T$. The satellite's total rated PEP is not available independently to each user. A transparent transponder is an active relay. Adding two free-space losses to the terrestrial transmitter power without modeling its gain or output allocation gives the wrong result.

### A sensitivity calculation, not a power recommendation

Assume $G/T=-30$ dB/K, 3 dB additional loss and an arbitrary uplink goal of 25 dB-Hz. These synthetic constants allow anyone to substitute a measured value. The two frequency columns are alternative uplinks with the **same** assumed $G/T$, which need not hold in flight. See the [theoretical calculations](calculations/limits.py) and [output](calculations/limits.txt).

| Slant range | Loss at 145.965 MHz | EIRP for the example | Loss at 435.640 MHz | EIRP for the example |
|---|---:|---:|---:|---:|
| 500 km | 129.71 dB | 0.082 mW | 139.21 dB | 0.726 mW |
| 1,350 km | 138.34 dB | 0.594 mW | 147.84 dB | 5.29 mW |
| 3,000 km | 145.28 dB | 2.94 mW | 154.77 dB | 26.1 mW |

The arithmetic can produce remarkably small numbers. The example fixes the **uplink** SNR and says nothing about satellite gain, the downlink or complete decoding. A 15 dB pattern loss relative to the assumed gain and 10 dB higher system temperature in dB terms together cost a factor of 316 in required power if otherwise unchanged. A null or cut-off path can invalidate that reasoning entirely. More drive can reduce the service available to others. The [IC-7100 power controls](ic-7100.md) do not by themselves establish calibrated milliwatt operation. Actual mean power, PEP, leakage and unwanted outputs with the chosen audio drive and any external attenuation require measurement into a suitable load.

## A test using the observed noise pedestal

Call the transponder input wanted power $C_u$ and its equivalent input noise density $N_u$. Let $g$ include the small-signal power transfer through the payload and downlink to a receiver plane. Let $N_g$ be independent noise added at the ground, with propagation noise included consistently. Assume unity frequency-scale magnitude across a narrow band, flat common gain over the signal, and independent additive noise. Then

$$
X_{\rm end}=\frac{g C_u}{g N_u+N_g},\qquad
\frac{1}{X_{\rm end}}=\frac{1}{X_u}+\frac{1}{X_d},\qquad
X_u=\frac{C_u}{N_u},\quad X_d=\frac{g C_u}{N_g}.
$$

The [ITU satellite handbook, third edition, §2.3.4.1, equation 34 and §2.3.4.3](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-42-2002-PDF-E.pdf#page=105) derives the inverse sum. Use linear ratios. Two equally good legs lose 3.01 dB relative to either alone. A downlink $C/N_0$ measured against **total** noise already includes the forwarded contribution. Do not add the uplink noise to it again. For frequency-selective distortion, clipping, gain memory or correlated interference, build a signal-level model and compare with measurements before treating the residual as independent noise.

Define $r=gN_u/N_g$ at B. Ignoring other traffic, a calibrated observation of power density inside and outside the repeated band would ideally show a step $10\log_{10}(1+r)$ dB. At $r=-20$ dB that step is just 0.043 dB. Subtract in linear power and retain measurement uncertainty. A change in receive filter shape, AGC or local interference can be larger than the step. Bound an undetected pedestal with an uncertainty interval instead of declaring it zero. A matched off-state measurement or a calibrated comparison receiver is preferable to two unmatched channels.

For desired end value $X_*$ the required uplink is $X_u=X_*(1+1/r)$. The following **conditional values** take $X_*=18$ dB-Hz as a round trial point. It is not an accepted detector threshold. For any alternative target add the change in dB to each result. The last three columns compare active DATA power to *forwarded transponder noise alone* integrated in three different bandwidths. They assume equal gain at signal and reference and no Helper, cover or traffic.

| Forwarded / ground noise density at B | Required uplink dB-Hz | Relative to 2,200 Hz | Relative to 6.25 Hz | Relative to 60 kHz |
|---:|---:|---:|---:|---:|
| −20 dB | 38.04 | +4.62 dB | +30.08 dB | −9.74 dB |
| −10 dB | 28.41 | −5.01 dB | +20.46 dB | −19.37 dB |
| 0 dB | 21.01 | −12.41 dB | +13.05 dB | −26.77 dB |
| +10 dB | 18.41 | −15.01 dB | +10.46 dB | −29.37 dB |

A single active tone can stand above one matched bin's noise while the total signal sits far below the noise integrated over the shared passband. The 6.25 Hz column uses an ideal aligned 160 ms rectangular coherent observation. It does not assert that a 6.25 Hz brick-wall filter collects every sidelobe, or that a listener knows the hopping pattern. The 60 kHz column is a ratio to integrated noise, **not a fraction of available spacecraft power**. A narrow CW listener, a wideband spectrum display and the payload amplifier can all give different answers to “noticeable.”

There is a useful falsification test. Suppose an operator supplies an allowed *active* signal-to-pedestal ratio $a$ in a stated reference bandwidth $B$ and at a stated operating point. Then $X_u\le aB$ and $X_{\rm end}\le aBr/(1+r)$ in linear units. If $X_*\ge aB$, no finite improvement of ground reception reaches that target at that limit. Otherwise the receiver needs $r\ge X_*/(aB-X_*)$. For illustration only, −15 dB in 2,200 Hz gives $aB=69.57$ Hz. An 18 dB-Hz target is 63.10 Hz and requires $r$ about 9.75, or **+9.9 dB**. A 0 dB pedestal ratio would miss it by about 2.6 dB. This hypothetical limit is neither a regulation nor a universal human audibility threshold. Change the reference plane, detector, allowable ratio or receiver target and the answer changes. This is why measuring both $r$ and the receiver threshold is so valuable.

## What actual observations support

* **Spacecraft-side interference is real.** [Quintana-Diaz et al., *Advances in Space Research*, 2022](https://doi.org/10.1016/j.asr.2021.10.017), [institutional record](https://nottingham-repository.worktribe.com/output/7108530/detection-of-radio-interference-in-the-uhf-amateur-radio-band-with-the-serpens-satellite), studied Serpens. The 24 ms sustained-interference statistic reached −70 dBm over Europe and North America against ground-station signal expectations no higher than −80 dBm. It is a maximum-minimum measure, not median occupancy or a calibrated Matrix noise floor. [Their LUME-1 study, §§4–7](https://www.mdpi.com/2072-4292/13/16/3252) resolves pulsed and narrowband interference near 435 MHz. It is complementary evidence of time structure without an absolute in-orbit power calibration. Neither maps the exact 145 MHz input of RS-44. A clean downlink at B does not prove a clean uplink over the entire footprint.
* **Digital self-reception is possible under some conditions.** [Estévez's 2017 FO-29 analysis](https://destevez.net/2017/11/first-ft8-test-through-fo-29/) reports integrated recorded energy values of 107.52 and 107.78 dB for FT8 and beacon in his processing units. These are comparable energies integrated over the recording, not equal peak powers or absolute dBm. The relative duty cycles, antenna, successful intervals, changing transmitter setting and after-the-fact processing matter. That record supplies no blinded comparison of neighboring traffic with and without the signal. The [operating restriction](operating-boundaries.md) rules this spacecraft out as a digital test recommendation.
* **Shared gain affects separated signals.** A [three-week QO-100 wideband analysis](https://destevez.net/2023/04/measuring-the-qo-100-wb-transponder-power-budget/) shows a Sunday interval in which the beacon changes by up to 2 dB as other signals appear and disappear. The author estimates the transfer curve under assumptions about receiver gain and stability. This is a ground observer's analysis of a roughly 9 MHz microwave GEO payload. It supports a mechanism. It does not supply a coefficient for a 60 kHz LEO transponder. The [AO-7 engineering account](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf) describes a different coupling through limited supply power.
* **Low-density sounding has precedent with infrastructure.** [ESA's SS-IOTS project description](https://resilience.esa.int/archives/projects/ss-iots-spread-spectrum-orbit-test-system) sets out the objective of measuring gain, group delay and operating point while commercial traffic continues. The archive describes a development objective with specialized coordinated equipment. It supplies no validated amateur LEO interference limit, no authority to probe, and no guarantee that a narrow SSB channel has enough time-bandwidth product. Reusing the return of an otherwise permitted ordinary transmission is a lower-airtime candidate.

## Simultaneous users, frequency occupancy and overload

The [current channel definition](../../../docs/matrix-modem.md#frequency-and-fec-channels) uses keyed schedules. Different labels can reduce accidental decoding. They do not reserve spectrum, orthogonalize every tone or provide interference cancellation. The power from another user can also change the statistics of bins expected to be quiet. The [MFSK interference literature](matrix-receiver.md) supports testing nonorthogonal interferers with explicit spacing and fading assumptions.

For a transparent benchmark only, let each of $m$ equally audible interferers independently select a uniform tone from 352 perfectly aligned bins on every slot. The chance of at least one exact hit on a chosen slot is $1-(351/352)^m$. Across 32 independent slots it is $1-(351/352)^{32m}$. For one interferer the results are 0.28% and 8.70%. For five they are 1.41% and 36.57%. For twenty they are 5.53% and 83.81%. See [calculated values](calculations/limits.txt). A collision is not necessarily a word failure. Near-far effects, correlated schedules, unaligned words, off-grid leakage, other modes, common moving Doppler and finite dynamic range can dominate this toy model. One loud user can desensitize the entire passband with no exact hit.

For genuinely noise-like added interference $I$ in a victim's detector bandwidth, the increase in its noise level is $10\log_{10}(1+I/N)$. An $I/N$ of −10 dB gives 0.414 dB, −6 dB gives 0.973 dB. This does not evaluate an audible moving tone or a clipped PA. Compare these observables separately.

| Plane | What to record | A result that would refute negligible impact |
|---|---|---|
| Transmitter and satellite input | Conducted mean and peak power, occupied spectrum including transitions, optional pilots, Auxiliary, noise, ID, sidebands and tuning error | Exits agreed interval, raises the reference signal above operator limit or creates broad splatter |
| Shared satellite output | Gain and noise-pedestal change, beacon/other calibrated reference change, intermodulation, compression and recovery, power and temperature where available | Reproducible loss or distortion to other signals, including outside the nominated slice |
| Other users | Matched SSB listening comparisons with level held constant, CW copy error, decoder success, waterfall detectability by bandwidth and integration time | Perceptible interference or material service loss under the agreed criterion even when average wideband power looks low |
| Service over time | Channel-time including retries and identification, coactivity, offered load, duty and missed opportunities | Acceptable single word becomes unacceptable under repeat attempts, long messages or many stations |

These comparisons can start offline using a calibrated emulator and paired traffic. Vary signal on/off in randomized order, preserving the same unrelated traffic, receiver settings and path realizations. Keep failed or saturated intervals in the data. Predeclare what constitutes material interference with operators before drawing conclusions. Absence of complaints, especially when a listener cannot identify an intermittent signal, is weak evidence. A permitted low-power experiment, if one were ever arranged, would still need downlink monitoring, a stop procedure and independent checks of power and emission. Improving reception, reducing extraneous energy or waiting for a better common window are alternatives to increasing uplink power.
