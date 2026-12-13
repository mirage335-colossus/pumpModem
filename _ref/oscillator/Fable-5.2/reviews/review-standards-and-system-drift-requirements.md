# Standards and system requirements for the RATE OF CHANGE of oscillator frequency (drift rate, temperature-ramp slope, drift during a transmission)

Review date: 12 December 2026. Scope: what communication, navigation, audio and
timing standards, chipset vendors and system designers specify, assume or
measure for d(Δf/f)/dt, as distinct from static ppm tolerance.

Conventions used throughout:

- Evidence class: **[P]** peer-reviewed, **[S]** standard, regulation or
  standards-body contribution, **[M]** manufacturer datasheet or application
  note (patents are listed here), **[C]** community documentation,
  **[A]** anecdote or forum.
- Status of each number: **REQ** requirement, **ASM** design assumption,
  **SIM** simulation model parameter, **MEAS** measurement, **DS** datasheet
  guarantee (a requirement on a part, not a measurement of typical behaviour).
- 1 ppb/s = 1×10⁻⁹ per second = 1 ns/s². A ppm tolerance is never presented as
  a rate. Every conversion to ppb/s is marked **[derived]** with its arithmetic;
  all of them are reproduced by the stdlib script
  `_appraisal/oscillator/Fable-5.2/literature-checks/standards_drift_rate_conversions.py`
  (output `standards_drift_rate_conversions.out.txt` beside it).
- Source figures describe ONE oscillator (or one end of a link) unless stated.
  The project allowances are PAIRWISE (Tx minus Rx). A worst-case pair of two
  like oscillators drifting in opposite directions is twice the single figure.
- Only sources actually opened are cited. Things known only through another
  opened source are marked "as reported by". The shared web-search budget ran
  out part-way through this review; section 8 lists what was not reached.

## 1. Cellular, LPWAN and short-range radio: what drift rate is specified or assumed?

### Takeaway

Cellular standards state static frequency error over a short observation window
and handle drift structurally, not numerically: NB-IoT and eMTC insert a 40 ms
gap after every 256 ms of uplink so a half-duplex device can re-synchronise,
and no opened 3GPP text gives a ppm/s or Hz/s oscillator figure. The only
explicit LPWAN drift-rate requirements found are Sigfox certification limits of
30 Hz/s (transient) and 20 Hz/s (established), about 22 to 35 ppb/s at the
carrier, and the LoRa demodulator tolerance, which is a total drift over the
packet (about 60 to 110 ppb/s mean-rate equivalent at 868/915 MHz). Semtech's
own measurements show a plain crystal beside the power amplifier drifting 20 to
80 Hz/s at 915 MHz (22 to 87 ppb/s) in the first two seconds of a +15 dBm
transmission; thermal isolation brings that to 10 to 30 Hz/s and a TCXO to
below 20 Hz/s. Bluetooth and DECT "drift rate" limits are synthesiser-pulling
limits five orders of magnitude larger and are not analogues for crystal drift.

### Cited Findings

#### LoRa

- [M][REQ on the receiver, restated] The LoRa demodulator tolerates a total
  frequency change over the packet of Freq_drift_max = BW/(3·2^SF), and 16
  times that when Low Data Rate Optimisation (LDRO) is on, which is mandated
  once the symbol time exceeds 16.38 ms (SF11 and SF12 at 125 kHz). — [Semtech AN1200.37 Rev 1.1, January 2018, section 2.2](https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf)
- [M][REQ, restated] The same tolerance is quoted for the STM32WL as "±40.69 Hz
  after 400 and 700 ms for all spreading factors, and ±162.76 Hz after 2 and
  2.8 seconds for SF11/12" with LDRO. [derived] 40.69 Hz is BW/(3·2^SF) for
  SF10 at 125 kHz and 162.76 Hz is 16× the SF12 value. Mean-rate equivalents,
  assuming linear drift: 40.69/0.4 = 101.7 Hz/s = 111 ppb/s at 915 MHz;
  40.69/0.7 = 58.1 Hz/s = 67 ppb/s at 868 MHz; 162.76/2.0 = 81.4 Hz/s = 94
  ppb/s; 162.76/2.8 = 58.1 Hz/s = 67 ppb/s. These are a total-excursion limit
  re-expressed as a rate, not a stated rate. — [ST AN5646 Rev 2, September 2023, section 6](https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf)
- [M][MEAS] Semtech measured frequency drift over a 2 s transmission at 915
  MHz and 25 °C on its reference designs (crystal NDK NX2016SA, TCXO NDK
  NT2016SA; SX1261 at +15 dBm with LDO and DC-DC supplies; SX1262 at +22 dBm).
  Cause: power-amplifier heat conducted through the PCB to the crystal. The
  SX1262 without thermal insulation "rapidly drifts beyond" Freq_drift_max;
  with insulation it stays inside the limit for 400 to 500 ms and is marginal
  at 1 s, so "for a 1 second transmission, a TCXO is necessary". The longest
  LoRaWAN packet without LDRO is 400 ms (US) or 698 ms (other regions). The
  note also observes that an AT-cut crystal is flattest near 0 °C and 55 °C and
  steepest near 25 °C. The numeric curves exist only as figures 6, 8 and 9. — [Semtech AN1200.37](https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf)
- [P, preprint][MEAS, second-hand reading of the Semtech figures] "Drift rates
  ... between 20 Hz/s and 80 Hz/s are reported for a Semtech reference design
  PCB at 915 MHz, at 25 °C in a +15 dBm transmit operation"; reduced to 10 to
  30 Hz/s by thermal isolation of the oscillator and to below 20 Hz/s with a
  TCXO. [derived] 20/915e6 = 21.9 ppb/s; 80/915e6 = 87.4 ppb/s; 10 and 30 Hz/s
  = 10.9 and 32.8 ppb/s; under 20 Hz/s = under 21.9 ppb/s. — [Hofmann, Storek and Knopp, arXiv:2101.06016 (2021)](https://arxiv.org/abs/2101.06016)
- [P, preprint][REQ derived from the datasheet, then MEAS] Dividing the
  datasheet tolerance by payload duration gives a maximum drift D_max of 93.5,
  224.5, 56.1, 14.0, 4.5 and 5.2 Hz/s for the six LoRa settings studied
  (payloads of 330 to 3277 ms). In a bench test at 830 MHz transmit the
  datasheet predicted 4.5 Hz/s for the slowest setting but "only 2 Hz/s were
  tolerable"; an alternative ultra-narrow-band spread-spectrum waveform
  withstood 10 Hz/s. Residual drift of the test oscillators affected the
  result even at constant temperature in continuous mode. [derived] 2 Hz/s at
  830 MHz = 2.4 ppb/s; 4.5 Hz/s = 5.4 ppb/s; 10 Hz/s = 12.0 ppb/s. — [Hofmann et al., Table I and section V](https://arxiv.org/abs/2101.06016)
- [P, not opened; as reported by Hofmann et al.] Doroshkin et al. (IEEE Access
  7, 2019) reported a maximum allowable drift of 4.94 ppm/s and 0.33 ppm/s at
  434 MHz for SF11 and SF12. Hofmann et al. say these are "higher than"
  specified and "couldn't be confirmed by our measurements". This is a
  direct disagreement between two recent studies. — [Hofmann et al.](https://arxiv.org/abs/2101.06016)

#### Sigfox

- [M, restating a certification requirement][REQ] "The Sigfox certification
  requests a drift minimum ... in a transient of 30 Hz/s during 320 ms for
  RC1, RC3, and RC5; in an established mode of 20 Hz/s during 1.76 s for RC2
  and RC4." The wording ("drift minimum") is ST's; it is read here as the
  maximum drift a device may show. [derived, taking nominal uplink carriers
  of 868.13 MHz and 902.2 MHz, which the note does not itself state; it names
  only the EU868 and US915 bands] 30 Hz/s = 34.6 ppb/s; 20 Hz/s = 22.2 ppb/s. ST's own drift measurement is a
  4 s continuous-wave capture at maximum power (21.89 dBm), −40 to +85 °C,
  and ST says a TCXO is about ten times more accurate than a crystal. — [ST AN5646, section 3.3 and section 6](https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf)
- [S][ASM] The Sigfox uplink is 100 Hz wide at 100 baud (600 Hz and 600 baud
  in some regions); centre-frequency accuracy is "not relevant, provided there
  is no significant frequency drift within an uplink packet transmission". No
  number is given. — [IETF draft-zuniga-lpwan-sigfox-system-description-04, section 5.1.1](https://datatracker.ietf.org/doc/html/draft-zuniga-lpwan-sigfox-system-description-04)
- [M][negative] The Rohde & Schwarz Sigfox device-test note lists "frequency
  drift" among the recommended transmitter tests but gives no limit. — [R&S application note 1MA294](https://scdn.rohde-schwarz.com/ur/pws/dl_downloads/dl_application/application_notes/1ma294/1MA294_3e_Sigfox_Device_Test.PDF)

#### 3GPP: NB-IoT, eMTC, GSM, non-terrestrial IoT

- [S][REQ, structural] NPUSCH: "After transmissions and/or postponements due
  to NPRACH of 256·30720Ts time units, a gap of 40·30720Ts time units shall be
  inserted" (256 ms on, 40 ms off). The same 256 ms / 40 ms gap applies to
  PUSCH for coverage-enhancement Mode B devices, and NPRACH inserts a 40 ms
  gap after 4·64 symbol groups. The specification states no drift number. — [ETSI TS 136 211 V14.2.0, clauses 5.3.4, 10.1.3.6 and 10.1.6.1](https://www.etsi.org/deliver/etsi_ts/136200_136299/136211/14.02.00_60/ts_136211v140200p.pdf)
- [M, patent][ASM] The stated reason for such gaps: a "very low frequency
  error target of ±0.1 ppm" and drift due to "power amplifier self-heating
  during long continuous transmissions"; the patent defines a drift f_drift in
  Hz/s but assigns it no value. — [Sony US10999043B2 (priority 2016)](https://patents.google.com/patent/US10999043B2/en)
- [M, patent][ASM] Uplink repetitions up to 2048 and a power amplifier
  dissipating an order of magnitude more than the rest of the device are the
  motivating conditions; no drift numbers. — [Ericsson US10721053B2 (priority 2016)](https://patents.google.com/patent/US10721053B2/en)
- [S][REQ, static] Base-station frequency error is ±0.05 ppm (wide area), ±0.1
  ppm (medium range and local area) and ±0.25 ppm (home), observed over one
  subframe (1 ms), for E-UTRA and NB-IoT. No rate of change. — [ETSI TS 136 104 V13.7.0, clause 6.5.1](https://www.etsi.org/deliver/etsi_ts/136100_136199/136104/13.07.00_60/ts_136104v130700p.pdf)
- [S][REQ] GSM: base station 0.05 ppm (pico 0.1 ppm); mobile within 0.1 ppm of
  the base-station signal (0.2 ppm for GSM 400). The only rate in the document
  is for the cordless-telephony fixed part: if its Observed Frequency Offset
  exceeds 2 ppm, "the CTS-FP frequency source correction shall have a slope of
  0,1 ppm for 936 TDMA frames, i.e. 4,320 seconds". [derived] 0.1 ppm / 4.32 s
  = 23.1 ppb/s. This is a deliberate correction slew that handsets must
  follow, not thermal drift. — [ETSI TS 145 010 V13.0.0, clauses 5.1, 6.1 and 7.2](https://www.etsi.org/deliver/etsi_ts/145000_145099/145010/13.00.00_60/ts_145010v130000p.pdf)
- [S][SIM, Doppler not oscillator] IoT over non-terrestrial networks:
  maximum Doppler shift and Doppler-shift variation without pre-compensation
  are 0.93 ppm and 0.000 045 ppm/s (GEO), 24 ppm and 0.27 ppm/s (LEO 600 km),
  21 ppm and 0.13 ppm/s (LEO 1200 km). [derived] 0.045, 270 and 130 ppb/s.
  This shows the frequency-rate an NB-IoT link is being designed to track; it
  says nothing about oscillators. — [Draft 3GPP TR 36.763 V0.0.2, Table 6.1-1](https://www.3gpp.org/ftp/tsg_ran/WG1_RL1/TSGR1_104-e/Inbox/drafts/8.15/Draft%20TR%2036.763%20V0.0.2/DRAFT-For%20RAN1-104e-R1-2102256-TR%2036.763%20IoT%20NTN-v002-RAN1-RAN2.doc)

#### Short-range burst radios (negative analogues)

- [S][REQ] Bluetooth LE: centre-frequency deviation within ±150 kHz including
  initial offset and drift; "The frequency drift during any packet shall be
  less than 50 kHz."; "The drift rate shall be less than 400 Hz/µs."
  [derived] 400 Hz/µs at 2.44 GHz = 1.6×10⁸ ppb/s. — [Bluetooth Core Specification 5.4, Vol 6 Part A, section 3.3](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/low-energy-controller/physical-layer-specification.html)
- [M] Test equipment evaluates that limit as the change between payload
  intervals 50 µs apart: ±20 kHz per 50 µs (LE 1M and 2M), ±19.2 kHz per 48 µs
  (Coded). — [Keysight 89600 VSA help, Bluetooth drift rate](https://helpfiles.keysight.com/csg/89600B/Webhelp/Subsystems/bluetoothdemod/content/bluetooth_resultstbldata_driftrate.htm)
- [P][analysis] The BLE drift limit can be read four ways: 400 Hz/µs (0.17
  ppm), 4 kHz per 10 µs (1.7 ppm), 20 kHz per 50 µs (8.3 ppm) or 50 kHz per
  376 µs (21 ppm). IEEE 802.15.4 specifies only a 40 ppm total channel and
  data-rate tolerance, with no drift term. — [Burnett, Wheeler and Lee, 2019 IEEE conference paper](https://people.eecs.berkeley.edu/~pister/publications/2019/BurnettCMOS2019.pdf)
- [S][REQ] DECT: "The maximum rate of change of the centre frequency at both
  the RFP and the PP while transmitting, shall not exceed 15 kHz per slot";
  portable-part carrier within ±50 kHz; reference timer 25 ppm (portable), 5
  or 10 ppm (fixed). [derived] 15 kHz per 416.7 µs at 1.89 GHz = 1.9×10⁷
  ppb/s. — [Final draft ETSI EN 300 175-2 V1.4.2, clauses 4.1.2 and 4.2.2](https://www.etsi.org/deliver/etsi_en/300100_300199/30017502/01.04.02_30/en_30017502v010402v.pdf)

### Inferences

- The 256 ms / 40 ms NB-IoT gap bounds nothing by itself. If one assumes the
  whole ±0.1 ppm budget may be consumed linearly inside one 256 ms burst, the
  implied ceiling is 0.1 ppm / 0.256 s = 390 ppb/s [derived, conditional]. That
  is an upper bound on what the design would tolerate, not an assumption 3GPP
  recorded and not a measurement.
- The three independent LPWAN numbers agree on scale. Semtech's measured 22 to
  87 ppb/s for an un-isolated crystal, the Sigfox limits of 22 to 35 ppb/s and
  the LoRa mean-rate tolerance of 67 to 111 ppb/s all describe a 2.0 × 1.6 mm
  crystal a few millimetres from a 30 to 160 mW power amplifier during the
  first 0.3 to 2 s after key-down. This is the fastest crystal drift documented anywhere
  in this review outside thermal-chamber models. It is only an analogue for a
  desk-top transceiver or a PC: the thermal mass, the distance from the heat
  source and the duty cycle all differ, and the direction of the difference
  (slower but longer-lasting in larger equipment) is an expectation, not
  something these sources show.
- "Below 20 Hz/s with a TCXO" is an upper reading from a graph. It does not
  show that a TCXO beside a PA reaches 22 ppb/s; it shows only that the source
  does not exclude it.
- Bluetooth and DECT limits constrain synthesiser pulling and settling inside
  a burst of under a millisecond. They are 10⁵ to 10⁷ times larger than any
  crystal figure and must not be used as oscillator drift evidence.

### Gaps

- No 3GPP contribution or specification with an explicit self-heating drift
  rate was opened. TR 45.820 (Cellular IoT study) is the likeliest place; its
  archive exceeded the fetch size limit and the PDF mirror returned 403. From
  memory only, and unverified, its link-level assumptions include a random
  frequency drift of the order of ±22.5 Hz/s alongside a ±20 ppm offset; this
  must be confirmed against the document before use.
- TS 36.101 (UE frequency error, 0.1 and 0.2 ppm for NB-IoT) and TS 36.521-1
  were not opened; TR 38.821 and the final TR 36.763 were not opened.
- The Sigfox radio specification itself is behind a login. The two limits come
  from ST's restatement.
- The Semtech SX1261/2 and SX1276 datasheets and AN1200.59 (reference clock
  selection) could not be fetched; the LoRa tolerance formula comes from
  AN1200.37, ST and Hofmann et al.
- Nothing was found for Weightless, DASH7, TETRA, DMR or P25. The Bluetooth
  BR/EDR radio page did not load usable text.

## 2. GNSS receivers and reference-oscillator documentation

### Takeaway

GNSS chipset vendors warn about reference drift rate qualitatively and publish
no number that could be found. u-blox defines the stress as Δf/Δt and says a
fast temperature change at the oscillator can cost phase lock. The numeric
evidence is on the oscillator side: precision MEMS TCXO datasheets specify a
"dynamic frequency change during temperature ramp" of 0.02 to 0.08 ppb/s
maximum at 0.5 °C/min, a ±0.5 ppm GNSS TCXO specifies a 15 ppb/°C slope at the
same ramp (0.125 ppb/s), and a quartz Stratum-3 TCXO allows 100 ppb/°C (0.83
ppb/s at 0.5 °C/min). On the disciplined side, a GNSS timing receiver limits
its own steering of the oscillator to 3 ppb/s.

### Cited Findings

- [M][ASM, qualitative] The receiver tracks only up to "a certain high dynamic
  value, which is defined as Delta frequency / Delta time (Δf/Δt)"; a fast
  temperature change at the oscillator ends "in the worst scenario losing
  phase lock". Thermal isolation is recommended, and self-heating after a
  start from −35 °C increases clock drift during acquisition. No limit value
  is published. — [u-blox UBX-21003407 R03 (2021), section 2.2](https://content.u-blox.com/sites/default/files/NEO-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-21003407.pdf)
- [M][DS] SiT5357 Stratum 3+ grade (±0.1 ppm): frequency slope ΔF/ΔT ±0.9
  typical, ±2 maximum ppb/°C (−20 to 85 °C), ±3.5 maximum (−40 to −20 °C),
  ±3.3 maximum (85 to 105 °C). "Dynamic Frequency Change during Temperature
  Ramp" F_dynamic ±0.008 typical, ±0.02 maximum ppb/s (−20 to 85 °C), ±0.035
  and ±0.028 ppb/s maximum in the outer ranges. Stratum 3 grade (±0.2 to ±0.25
  ppm): ΔF/ΔT ±6.4 typical, ±10 maximum ppb/°C; F_dynamic ±0.05 typical, ±0.08
  maximum ppb/s. Every one of these is specified at a 0.5 °C/min ramp. Other
  rows: 24 h holdover ±0.15 or ±0.28 ppm, one-day ageing ±0.5 typical ±2
  maximum ppb, hysteresis ±10 typical ±20 maximum ppb. [derived check] 2 ppb/°C
  × 0.5 °C/min ÷ 60 = 0.0167 ppb/s, consistent with the 0.02 ppb/s row. — [SiTime SiT5357 datasheet Rev 1.07 (January 2023)](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf)
- [M][DS] SiT5155, a ±0.5 ppm GNSS/GPS TCXO: "±15 ppb/°C frequency slope
  (ΔF/ΔT), 0.5°C/min ramp". [derived] 15 × 0.5 / 60 = 0.125 ppb/s at that
  ramp; 0.25 ppb/s at 1 °C/min. — [SiTime SiT5155 product page](https://www.sitime.com/products/ultrastable-mhz-super-tcxos/super-tcxos/sit5155)
- [M][DS] TXC 7N19471003 (19.44 MHz Stratum-3 quartz TCXO, ±0.25 ppm over −40
  to +105 °C): "Slope over Temperature (ΔF/ΔT) ±0.1 ppm/℃" maximum. [derived]
  100 ppb/°C × 0.5 °C/min ÷ 60 = 0.83 ppb/s; 1.67 ppb/s at 1 °C/min. The same
  sheet prints "Short Term Frequency Stability Tau=1 sec 0.1 ppb/s"; that is a
  one-second stability figure written with a rate unit and is not used as a
  drift rate here. — [TXC 7N19471003 Rev A2](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/5039/7N19471003.pdf)
- [M][vendor comparison] Beyond rated temperature a quartz TCXO's slope rises
  from about 10 ppb/°C (85 to 95 °C) to about 3000 ppb/°C at 125 °C; a MEMS
  part stays under 2 ppb/°C to 105 °C; a quartz OCXO goes from 3 to 30 ppb/°C
  once 4 to 8 °C past its rated range. — [SiTime AN10063](https://www.sitime.com/node/25261)
- [M] GNSS-receiver parts are marketed at 0.3 ppb/°C and ±1 ppb/°C. — [SiTime GNSS application brief](https://www.sitime.com/sites/default/files/pdfs/AppBrief-GNSS-Receivers.pdf)
- [M] Holdover is set by ΔF/ΔT, daily ageing and noise; an OCXO-class part is
  offered at ±0.02 ppb/°C. — [SiTime Epoch platform FAQ](https://www.sitime.com/sites/default/files/pdfs/Epoch-Platform-FAQ.pdf)
- [M][negative] Three other TCXO datasheets give only static stability: the
  Kyocera KT2520 ("±0.5×10⁻⁶ / −30 to +85°C (for GNSS)"), the CTS 579 (±0.28
  ppm over temperature, ±0.37 ppm 24 h holdover) and the Microchip TX-552 (±1
  ppm over −40 to +85 °C, ±1 ppm per year). None states a slope or a rate. — [Kyocera KT2520](https://mouser.com/datasheet/2/40/KYOCERA_kt2520_e-3181468.pdf), [CTS 579](https://www.ctscorp.com/wp-content/uploads/579.pdf), [Microchip TX-552](https://www.rfmw.com/datasheets/microchip/TX-552.pdf)
- [C, restating a manufacturer manual][REQ on the control loop] For the
  Septentrio mosaic-T disciplined clock: "As per Appendix D, the frequency
  will be changed by no more than 3ppb per second." The firmware ramp step is
  0.5 ns/s for the OCXO variant (STP3593LF); the TCXO variant (SiT5358, ±50
  ppb, ±1 ppb/°C) "can accelerate faster". The OCXO is listed at under 50 ppt
  peak-to-peak over −32 to +70 °C and ±0.2 ppb/day ageing. — [SparkFun GNSSDO documentation, oscillator page](https://docs.sparkfun.com/SparkFun_GNSSDO/oscillator/)
- [P][MEAS] Three commercial single-frequency GPS-disciplined clocks (two
  OCXO, one double-oven) were cycled in a chamber between +5 and +45 °C in
  steps held for hours. Steps of ±20 °C produced phase jumps in multiples of
  100 ns; with factory loop gains the outputs "returned to their setpoints
  over several hours after a temperature change". In holdover the two OCXO
  units showed apparent ageing of 3 and 1 ns/s per day at low temperature.
  The authors judge it "very unlikely that a GPSDC will be subjected to 40 °C
  temperature variations in short periods". [derived] 1 and 3 ns/s per day =
  1.2×10⁻⁵ and 3.5×10⁻⁵ ppb/s. The text gives no locked frequency excursion
  in numbers. — [Novick, Clark and Matsakis, 2023 Joint EFTF/IFCS, DOI 10.1109/EFTF/IFCS57587.2023.10272190 (verified)](https://tf.nist.gov/general/pdf/3226.pdf)
- [M][DS, static] Timing-receiver oscillator options: 1 s stability ±2×10⁻⁹
  (TCXO), ±1×10⁻⁹ (OCXO LQ) down to ±2×10⁻¹² (OCXO DHQ); GNSS-locked 24 h
  average ±1×10⁻¹¹ or ±1×10⁻¹²; free-run temperature dependence ±1×10⁻⁶ (TCXO,
  −20 to 70 °C) to ±2×10⁻¹⁰ (DHQ). All assume constant ambient; no rate. — [Meinberg oscillator specifications](https://www.meinbergglobal.com/english/specs/gpsopt.htm)
- [M, patents][negative] Two GNSS-receiver patents on TCXO error handling give
  no TCXO drift-rate numbers in the text read; one bounds a Doppler-rate
  correction at "no greater than 1 Hz/sec". — [Magellan US8542718B2](https://patents.google.com/patent/US8542718B2/en), [MaxLinear US9252780B2](https://patents.google.com/patent/US9252780B2/en)

### Inferences

- Datasheet slope times ramp is the only general route from a TCXO
  specification to a rate. It gives [derived] 0.017 to 0.083 ppb/s for
  precision MEMS parts, 0.125 ppb/s for a ±0.5 ppm MEMS GNSS TCXO and 0.83
  ppb/s for a quartz Stratum-3 TCXO at its maximum slope, all at the industry's
  conventional 0.5 °C/min ramp. Doubling the ramp doubles the figure.
- A ±0.5 ppm quartz TCXO with no slope specification (the KT2520 class used in
  transceivers) is not covered by any of these guarantees. Taking 100 ppb/°C
  as its slope is an assumption by analogy with the TXC part.
- The 3 ppb/s steering limit is a ceiling on deliberate correction during
  pull-in and ramping. It is not the rate seen in steady lock, and no opened
  source gives the steady-lock rate for that product.
- The 0.5 °C/min ramp is a test convention shared by oscillator datasheets and
  ITU-T (section 3). It is not a claim about real environments.

### Gaps

- No chipset-vendor numeric limit on reference drift rate was found (u-blox
  chip-level integration manuals, Qualcomm, Broadcom, MediaTek, ST, Sony).
- No source was found for crystal micro-jump specifications, smartphone
  crystal-plus-thermistor compensation requirements, or measured TCXO
  thermal-shock drift inside a receiver.
- The Septentrio mosaic hardware manual (Appendix D) was not opened; the 3
  ppb/s figure is SparkFun's restatement. The SiT5356 and SiT5348 datasheets
  could not be fetched.

## 3. Telecom synchronisation and time-sensitive networking

### Takeaway

Telecom clock standards do contain explicit drift-rate terms, but only for
holdover at constant temperature, where they describe ageing: 1.16×10⁻⁴ ppb/s
(1×10⁻⁸ per day) for SDH and synchronous-Ethernet equipment clocks, 4.6×10⁻⁴
ppb/s for the North American option and 5.8×10⁻³ ppb/s (0.5 ppm per day) for
G.813 Option 2. Temperature is handled as a static offset term (a2, 0.3 to 2
ppm) or as an extra wander allowance, and where a temperature ramp is needed
ITU-T gives one example only: 0.5 °C/min over a 20 °C excursion. IEEE 802.1AS
and IEC/IEEE 60802 are the exception. They set, and simulate with, crystal
drift limits of 1 to 3 ppm/s (1000 to 3000 ppb/s), and their own contributors
recorded that a consumer router's crystal measured 0.2 ppb/s at most in a
laboratory, that crystal makers never specify df/dt, and that even a 25 °C/min
chamber ramp over −40 to +85 °C gives about 0.56 ppm/s for a measured AT-cut
part.

### Cited Findings

#### ITU-T equipment clocks

- [S][REQ] G.813 Option 1 holdover: ΔT(S) = (a1 + a2)·S + 0.5·b·S² + c with
  a1 = 50 ns/s (initial offset 5×10⁻⁸), a2 = 2000 ns/s ("accounts for
  temperature variations after the clock went into holdover and corresponds to
  2×10⁻⁶"), b = 1.16×10⁻⁴ ns/s² ("caused by ageing ... corresponds to a
  frequency drift of 1×10⁻⁸/day ... derived from typical ageing characteristics
  after 10 days of continuous operation. It is not intended to measure this
  value on a per day basis as the temperature effect will dominate"), c = 120
  ns. Temperature is therefore a bounded offset, not a rate. [derived] b =
  1.16×10⁻⁴ ppb/s. — [ITU-T G.813 (03/2003), clause 10.2](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)
- [S][REQ] G.813 Option 2 holdover: initial offset under 0.05 ppm and "Any
  drift in frequency shall be less than 5.8 × 10⁻⁶ ppm/s. Drift is defined as
  the change in fractional frequency offset per unit of time. These
  specifications apply at constant temperature." [derived] 5.8×10⁻³ ppb/s =
  0.50 ppm/day. — [ITU-T G.813, clause 10.2](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)
- [S][REQ] G.813 Option 1 locked wander at constant temperature (within ±1 K):
  MTIE 40 ns (0.1 to 1 s), 40·τ^0.1 ns (1 to 100 s), 25.25·τ^0.2 ns (100 to
  1000 s). With temperature effects an additional allowance of 0.5·τ ns (τ up
  to 100 s) and 50 ns (beyond) applies. No ramp rate is attached to it. — [ITU-T G.813, clause 7.1 and Table 2](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)
- [S][REQ] G.8262 (synchronous Ethernet) keeps the Option 1 numbers; TDEV with
  temperature effects is "for further study". Option 2 holdover: a1 = 50 ns/s,
  a2 = 300 ns/s, b = 4.63×10⁻⁴ ns/s², c = 1000 ns, d = 4.63×10⁻⁴ ns/s², where
  "d represents the maximum temporary frequency drift rate at constant
  temperature". [derived] 4.63×10⁻⁴ ppb/s = 4×10⁻⁸ per day. — [ITU-T G.8262 (10/2024), clause 11.2](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262-202410-I!!PDF-E&type=items)
- [S][REQ] G.8262.1 (enhanced equipment clock): a1 = 10 ns/s, a2 = 300 ns/s,
  b = 1.16×10⁻⁴ ns/s². — [ITU-T G.8262.1 (11/2022)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262.1-202211-S!!PDF-E&type=items)
- [S][REQ] G.812 node clocks, holdover: Type I a1 0.5, a2 2 ns/s, b 2.3×10⁻⁶
  ns/s²; Type III a1 1.0, a2 10 ns/s, b and d 1.16×10⁻⁵ ns/s²; Type IV a1 50,
  a2 300 ns/s, b and d 4.63×10⁻⁴ ns/s²; Type V b 1.16×10⁻⁵; Type VI b
  2.3×10⁻⁴ ns/s²; Type II 1.16×10⁻⁶ ns/s per second after the first day.
  [derived] 2.3×10⁻⁶ to 4.63×10⁻⁴ ppb/s, that is 2×10⁻¹⁰ to 4×10⁻⁸ per day.
  For the variable-temperature MTIE of Type I the text says "the limits and
  rate of change are to be defined". — [ITU-T G.812 (06/2004), Tables 5, 24, 25 and A.18](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.812-200406-S!!PDF-E&type=items)
- [S][REQ, static] G.811 primary reference clock: accuracy 1 part in 10¹¹;
  MTIE 0.275×10⁻³·τ + 0.025 µs for 0.1 < τ ≤ 1000 s. No drift term. — [ITU-T G.811 (09/1997), clauses 5 and 6](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.811-199709-I!!PDF-E&type=items)

#### ITU-T time clocks, GNSS-locked

- [S][REQ] PRTC-A (a GNSS-locked time reference): MTIE 0.275×10⁻³·τ + 0.025
  µs for 0.1 < τ ≤ 273 s and 0.10 µs beyond. PRTC-B: the same to 54.5 s, then
  0.04 µs; PRTC-B is intended for controlled-temperature sites. Holdover is
  "for further study", and performance is said to depend on the local
  oscillator's stability against temperature. — [ITU-T G.8272 (11/2018), clause 6](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8272-201811-S!!PDF-E&type=items)
- [S][REQ] Telecom boundary clock: low-pass-filtered dynamic time error with
  variable temperature, MTIE 40 ns (Class A and B, to 10 000 s; Class C and D
  for further study); holdover with variable temperature 22 + 40·τ^0.1 + 0.5·τ
  ns (1 to 100 s), 72 + 25.25·τ^0.2 ns (100 to 1000 s). Test conditions are
  delegated to G.8273 Appendix I. — [ITU-T G.8273.2 (10/2020), clauses 7.1.2 and 7.4](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8273.2-202010-S!!PDF-E&type=items)
- [S][ASM, informative example] "As an example, the constrained temperature
  excursion ΔT could be set to 20°C and the ramp rate ΔT/Δt to 0.5°C/minute,
  if these are the applicable environmental conditions." The second derivative
  of temperature at the ramp-to-constant transitions is "for further study".
  This is the only temperature ramp rate found in any ITU-T text opened. — [ITU-T G.8273 (03/2018), Appendices I and II](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8273-201803-S!!PDF-E&type=items)

#### IEEE 802.1AS and IEC/IEEE 60802

- [S][MEAS] One consumer router (Netgear WGR614, roughly 44 MHz crystal) was
  measured against a caesium standard for 6 and 14 days: "Maximum rate of
  frequency change is on the order of 1.2×10⁻⁸ /1 min = 2×10⁻¹⁰ /s = 0.0002
  ppm/s", under laboratory conditions where "temperature does not change by
  more than 3 – 4 deg C"; a diurnal cycle is visible. Conclusion: "the
  current 802.1AS assumption of 4 ppm/s or 1 ppm/s (assumption 9 of Annex Z)
  is extremely conservative". [derived] 0.2 ppb/s, one unit. — [Cosart and Garner, IEEE 802.1 AVB TG, 2 November 2009](https://www.ieee802.org/1/files/public/docs2009/as-cosart-wander-tdev-measurements-1109-v01.pdf)
- [S][REQ and comparison] P60802 draft 1.1 free-running clock: maximum
  fractional offset 100 ppm and "Maximum rate of change of fractional
  frequency offset: 3 ppm/s". IEEE 802.1AS Annex B wander: TDEV ≤ 5.0·τ ns for
  0.05 ≤ τ ≤ 10 s. A clock drifting at the 60802 limit exceeds that mask by
  about a factor of 10 at 0.05 s and by more than 1000 at 10 s, and "60802
  does not state a temperature range". [derived check] a pure linear drift D
  has TDEV = D·τ²/√6, so the mask equals 1.2 ppb/s at τ = 10 s and 245 ppb/s
  at 0.05 s; 3000/1.2 = 2450 and 3000/245 = 12. — [Garner, 20 January 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-garner-comparison-of-802-1AS-AnnexB-and-P60802-clock-stability-0120-v02.pdf)
- [S][ASM, critique] The 60802 simulations assumed 3 ppm/s with ±50 ppm
  (swinging −50 to +50 to −50 ppm in under two minutes), "inconsistent with
  this contributor's experience in real systems"; "I can find no
  specifications for drift over time except for aging" (1 to 5 ppm per year).
  Proposed model: parabolic f–T with 0.030 to 0.050 ppm/°C², −40 to +85 °C at
  25 °C/min with five-minute soaks. — [Woods (Analog Devices), 21 December 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf)
- [S][SIM] Applying Woods's parabolic model to that profile (25 °C/min =
  0.41666667 °C/s, 1200 s cycle) gives a drift that is "0 half of the time and
  close to its extremes (approximately 2.7 ppm/s) for relatively short
  periods". [derived check] 2 × 0.05 ppm/°C² × 65 °C × 0.4167 °C/s = 2.7
  ppm/s. — [Garner, 21 December 2020](https://www.ieee802.org/1/files/public/docs2020/60802-garner-temp-freqoffset-freqdrift-plots-1220-v00.pdf)
- [S][crystal-industry statement, MEAS] For a ±20 ppm AT-cut crystal "Max
  frequency slope is ~1.5ppm/C at -40C" (measured at 5 °C/min with a
  thermistor in the crystal package). "Frequency/time slope (df/dt) not used
  ... Never specified for frequency control products"; "df/dT is sometimes
  specified for TCXO products". The "simulation budget of 3ppm/sec (~6ppm/C)
  is conservative" and "~2ppm/C are achievable". — [McCormick, "Crystal Fundamentals & State of the Industry", 22 February 2021](https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf)
- [S][SIM from measured f–T] With the measured cubic f–T of one AT-cut
  crystal and the 25 °C/min profile, "maximum absolute value of frequency
  drift rate is approximately 0.56 ppm/s without the 10% margin, and 0.62
  ppm/s with"; the rate is zero for half of each cycle and above 0.2 ppm/s for
  about 13.3 % of it. [derived] 560 to 620 ppb/s, reached at −40 °C. — [Garner, 8 March 2021](https://www.ieee802.org/1/files/public/docs2021/60802-garner-temp-freqoffset-plots-based-on-new-freq-stabil-data-0321-v00.pdf)
- [S][REQ] Proposed normative text: offset within −50 to +50 ppm and "maximum
  rate of change of fractional frequency offset of its ClockTarget is ≤ 3
  ppm/s and of LocalClock ≤ 1 ppm/s". — [Steindl (Siemens), 11 November 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Steindl-ClockTarget-and-ClockSource-1121-v05.pdf)
- [S][SIM] Simulation clock model: freqOffset(ppm) = 0.00012·T³ − 0.01005·T² −
  0.0305·T + 5.73845, with temperature ramped by a 125 s quarter-sinusoid and
  held for 30 s. [derived from the cubic] slope −0.31 ppm/°C at 25 to 28 °C,
  +1.35 ppm/°C at −40 °C, +0.86 ppm/°C at +85 °C, near zero at 0 and 55 °C. — [McCall (Intel), June 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf)
- [S][SIM] Over −40 to +85 °C with the 125 s ramp, temperature changes at up
  to ±1.57 °C/s ([derived] 94 °C/min); the quarter-sinusoid gives a clock drift of
  +2.12 and −1.35 ppm/s, a half-sinusoid ±0.76 ppm/s, prompting the question
  "May need to have faster ramp to match ±1 ppm/s normative requirement?" — [McCall, July 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Monte-Carlo-Sim-with-RR-NRR-Drift-Tracking-Comp-Results-Part-2-0723-v02.pdf)
- [S][ASM] The worst case is attributed to "reasonable temperature changes at
  individual nodes" with ordinary crystals; "clock drift is more likely to
  suddenly increase in magnitude (due to a sudden change in ambient
  temperature causing a ramp in crystal temperature)" than to stop suddenly. — [McCall, April 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Clocks-Normative-Requirements-Testing-0423-v04.pdf)
- [S][SIM for conformance] Draft 2.1 test: clock held at −100 ppm to 1000 s,
  then driven to +100 ppm "at a rate of 1 ppm/s (i.e., over 200 s)"; the
  reported rate-ratio-drift error must have a mean within ±0.1 ppm/s and a
  standard deviation within 0.02 ppm/s (Table 12 of the draft). — [Garner, January 2024](https://grouper.ieee.org/groups/802/1/files/public/docs2024/60802-garner-error-generation-time-series-simulation-results--0124-v01.pdf)

### Inferences

- A sustained linear drift D produces a time error of 0.5·D·τ², so an MTIE
  mask bounds D by 2·MTIE/τ² [derived, assuming no other error]. For a PRTC-A
  GNSS-locked clock that is 0.56 ppb/s over 10 s, 0.0105 ppb/s over 100 s and
  0.0027 ppb/s over 273 s; for PRTC-B 0.008 ppb/s over 100 s. The G.813
  temperature allowance of 0.5·τ ns gives 0.1 ppb/s over 10 s and 0.01 ppb/s
  over 100 s for a locked equipment clock. These bound the output of a
  telecom-grade locked clock, not the oscillator inside it and not a hobby
  GPSDO.
- The ITU-T holdover b and d terms are ageing rates at constant temperature.
  They are three to six orders of magnitude below any thermally driven figure
  in this review and are useful only as a floor.
- The 60802 limits are a requirement and a simulation budget chosen to be
  safe. Three contributions to the same group say they exceed real behaviour:
  by 10⁴ against a laboratory measurement (0.2 ppb/s), by about 5 against a
  measured crystal driven at 25 °C/min, and with the crystal industry stating
  that df/dt is never specified. They should not be read as typical drift.
- The cubic model gives a usable conversion for an ordinary AT-cut crystal
  near room temperature: about 0.31 ppm/°C, hence 2.6 ppb/s at 0.5 °C/min and
  5.2 ppb/s at 1 °C/min [derived]. It is one measured crystal; other cut
  angles move the slope.

### Gaps

- Telcordia GR-1244-CORE and GR-253-CORE were not accessed (paywalled). Only
  vendor restatements were seen (Stratum 3: ±4.6 ppm over 20 years and ±0.37
  ppm 24 h holdover; Stratum 3E: ±12 ppb 24 h holdover — [SiTime Epoch FAQ](https://www.sitime.com/sites/default/files/pdfs/Epoch-Platform-FAQ.pdf)).
- IEEE 802.1AS-2020 itself and the published IEC/IEEE 60802 were not opened;
  the limits come from working-group contributions quoting drafts D1.1 and
  D2.1. Whether the published text kept 1 ppm/s was not verified.
- No CPRI or eCPRI oscillator drift requirement was found. G.8273.2 (10/2023)
  did not load; the 10/2020 edition was used.

## 4. Computer, consumer, broadcast and audio interfaces

### Takeaway

Two consumer-video standards state a rate of change. MPEG-2 Systems limits the
27 MHz system clock to ±30 ppm and to a rate of change of 75×10⁻³ Hz/s, which
is 2.78 ppb/s (10 ppm per hour). Analogue composite video limits the colour
subcarrier to 0.1 Hz/s, 22 to 28 ppb/s. Everything else opened in computing and
audio specifies static tolerance only: NTP assumes 500 ppm maximum offset and a
15 ppm "disciplined tolerance", chrony assumes a 1 ppm residual error and
documents temperature as the main cause of drift change, and the AES/EBU
interface text has no sampling-frequency rate limit.

### Cited Findings

- [S][REQ] "27 000 000 − 810 ≤ system_clock_frequency ≤ 27 000 000 + 810" and
  "rate of change of system_clock_frequency with time ≤ 75 × 10⁻³ Hz/s",
  stated for both transport and program streams; a note asks sources to follow
  tighter tolerances where they can. This is a requirement on the encoder's
  clock; decoders are designed to track it. [derived] 0.075/27e6 = 2.78×10⁻⁹
  per second = 2.78 ppb/s = 10.0 ppm/h. — [ITU-T H.222.0 (03/2017) | ISO/IEC 13818-1, clauses 2.4.2.1 and 2.5.2.1](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-H.222.0-201703-S!!PDF-E&type=items)
- [S][REQ, restated, with an error] A survey of video timing requirements
  lists: MPEG-2 drift 75×10⁻³ Hz/s; NTSC subcarrier ±10 Hz (±2.79 ppm) with a
  maximum drift of 0.1 Hz/s; PAL ±5 Hz (±1 Hz for system I) with 0.1 Hz/s;
  SMPTE 318M reference within ±1 Hz and 0.1 Hz/s; serial digital SDTV the same
  as analogue; HDTV (SMPTE 292M, 295M, 296M) ±10 ppm with "No requirement on
  frequency drift rate"; SECAM none. The slide converts the MPEG figure to
  "0.000278 ppm/s", which is ten times too small; the NTSC and PAL
  conversions on the same slide (0.0279 and 0.0226 ppm/s) are correct.
  [derived] 0.1/3 579 545 = 27.9 ppb/s; 0.1/4 433 618.75 = 22.6 ppb/s. — [Garner, IEEE 802.3 Residential Ethernet SG, 16 May 2005](https://www.ieee802.org/3/re_study/public/200505/garner_1_rev1_0505.pdf)
- [S][ASM] NTP: PHI = 15×10⁻⁶ is the "maximum disciplined system clock
  frequency tolerance"; MAXFREQ is 500×10⁻⁶; the Allan intercept is taken as
  1500 s; the poll interval is reduced when "a temperature spike causes a
  frequency surge". These are an offset bound, an error-growth bound and a
  loop constant. There is no drift-rate constant. — [RFC 5905, constants PHI, MAXFREQ and ALLAN in the text and Appendix A](https://www.rfc-editor.org/rfc/rfc5905.txt)
- [C][anecdotal MEAS] A typical quartz PC clock moves about 1 ppm per °C; the
  correction value on Linux PCs rose about 11 ppm after power-up; it changed
  by more than 1 ppm within a week in an office without air conditioning. No
  time scale is given for the warm-up. — [NTP FAQ, section 3.3](http://www.ntp.org/ntpfaq/NTP-s-sw-clocks-quality/)
- [C][ASM] chrony: maxclockerror defaults to 1 ppm, with 10 suggested for a
  poor clock and 0.1 for a temperature-compensated one; "changes in the rate
  of drift of the system clock are caused mainly by changes in the temperature
  of the crystal oscillator"; the tempcomp example uses 0.183 ppm/°C and
  bounds the correction to ±10 ppm; maxdrift defaults to 500 000 ppm and
  maxslewrate to 83 333 ppm. — [chrony.conf 4.5](https://chrony-project.org/doc/4.5/chrony.conf.html)
- [C][REQ on the interface] Linux clamps the frequency adjustment to ±32 768
  000 in units of 2⁻¹⁶ ppm. [derived] ±500 ppm. — [adjtimex(2)](https://man7.org/linux/man-pages/man2/adjtimex.2.html)
- [S][negative] The AES/EBU interface specification limits intrinsic jitter
  (0.025 UI) and refers synchronisation to AES11; it has no sampling-frequency
  rate-of-change limit. — [EBU Tech 3250](https://tech.ebu.ch/docs/tech/tech3250.pdf)

### Inferences

- The MPEG-2 limit is the only widely deployed consumer requirement on the
  drift rate of a free-running crystal-derived clock. At 2.78 ppb/s it lies an
  order of magnitude above the laboratory router measurement (0.2 ppb/s) and
  close to what an ordinary AT-cut crystal does at 0.5 °C/min (2.6 ppb/s).
  Its origin was not found in the text; it is a requirement, not evidence of
  what encoders do.
- With the NTP FAQ's 1 ppm/°C or chrony's 0.183 ppm/°C, a 0.1 °C/min change
  at the crystal gives 1.7 or 0.31 ppb/s and 1 °C/min gives 16.7 or 3.1 ppb/s
  [derived]. Both coefficients are single examples.
- The subcarrier limit (22 to 28 ppb/s) reflects what a colour receiver's
  burst-locked loop could follow, not crystal physics.

### Gaps

- Not opened, so nothing is claimed from them: AES11, AES3, AES67, SMPTE ST
  2110 and ST 2059, USB 2.0/3.x, IEEE 802.3, IEEE 802.11, SATA and PCIe
  spread-spectrum clocking, HDMI and DisplayPort. From general knowledge,
  unverified here, these give static ppm tolerances (and, for spread-spectrum
  clocking, a deliberate modulation profile) and no thermal drift-rate limit.
- H.222.0 Annex D discusses decoder clock-recovery slew in general terms; no
  further numeric rate was extracted.
- No measurement of PC audio-codec sample-clock drift rate was found in the
  standards literature.

## 5. Radio regulation and amateur weak-signal practice

### Takeaway

Radio regulation specifies static tolerance and test temperatures only; no
regulatory drift-rate limit was found. Amateur weak-signal software supplies
the de facto figures. The WSPR decoder searches a linear drift of ±4 Hz across
a 110.6 s transmission, which is 2.6 ppb/s at 14 MHz and 20 ppb/s at 1.8 MHz.
FST4 and FST4W require drift below the tone spacing over the whole sequence,
which at the slowest submode is 0.089 Hz in 1800 s: 0.36 ppb/s at 137 kHz and
0.0035 ppb/s at 14 MHz. One measured TCXO transceiver moved 0.75 Hz after two
five-minute transmissions and recovered with a 230 s time constant.

### Cited Findings

- [S][negative] ITU-R transmitter frequency tolerances are static (for
  example 50 Hz for single-sideband radiotelephony in the HF bands); the
  Recommendation has no drift-rate text. — [Rec. ITU-R SM.1045-1 (07/1997)](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1045-1-199707-I!!PDF-E.pdf)
- [S][REQ, test method] FCC frequency-stability measurement: −30 to +50 °C in
  steps of at most 10 °C after stabilisation at each; oven-type oscillators
  are measured within one minute of switch-on and at intervals of at most one
  minute for at least ten minutes; supply varied from 85 to 115 %. The rule
  observes warm-up but sets no rate limit. — [47 CFR 2.1055](https://www.law.cornell.edu/cfr/text/47/2.1055)
- [C][REQ on the user's station] FST4-1800 "requires Tx and Rx frequency
  stability better than 0.089 Hz over the duration of the 1800 s
  transmission". The guide also lists a Q65 decode type annotated "(Max Drift
  = 50)" without explaining the unit in the text read. — [WSJT-X 2.7.0 User Guide, section 6.5 and the Q65 decode-type table](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.pdf)
- [C][REQ] Tone spacings are 16.67, 7.14, 3.09, 1.46, 0.56, 0.180 and 0.089 Hz
  for sequences of 15, 30, 60, 120, 300, 900 and 1800 s; "oscillator drifts
  and path-induced Doppler shifts must be less than the tone spacing, over the
  full sequence length"; best sensitivity needs a spectral spread no more than
  about one eighth of the tone spacing. [derived, mean-rate equivalents]
  FST4W-120: 1.46/120 = 12.2 mHz/s = 0.86 ppb/s at 14.1 MHz, 25.6 ppb/s at 475
  kHz, 88.8 ppb/s at 137 kHz. FST4W-300: 0.13, 3.9 and 13.6 ppb/s. FST4W-900:
  0.014, 0.42 and 1.46 ppb/s. FST4W-1800: 0.0035, 0.104 and 0.36 ppb/s. — [Franke, Somerville and Taylor, FST4 Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf)
- [C][ASM in code] The WSPR decoder sets `maxdrift=4` and loops `idrift` from
  −maxdrift to +maxdrift in 1 Hz steps with the comment "The frequency drift
  model is linear, deviation of +/- drift/2 over the span of 162 symbols".
  [derived] 162 × 256/375 = 110.6 s; 4 Hz/110.6 s = 36.2 mHz/s = 76 ppb/s at
  475 kHz, 19.7 ppb/s at 1.84 MHz, 5.1 ppb/s at 7.04 MHz, 2.6 ppb/s at 14.1
  MHz, 1.3 ppb/s at 28.1 MHz, 0.72 ppb/s at 50.3 MHz. — [wsprd.c, WSJT-X source](https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c?format=raw)
- [C][MEAS] A KiwiSDR showed a one-second frequency-error standard deviation
  of 0.046 Hz at 10 MHz and a median spectral spread of 0.068 Hz; a QDX
  transceiver (TCXO) 0.008 Hz. After two FST4W-300 transmit cycles the QDX
  receive frequency shift "was an initial 0.75 Hz, returning toward the
  pre-transmit value with a time constant of about 230 s, but with a 0.2 Hz
  shift"; a transceiver even at 5 W may need "many minutes for its (quite
  likely TCXO) master oscillator to settle". The QDX receiving FST4W-300 from
  a GPSDO transmitter showed a spectral width of 0.0198 Hz. [derived] initial
  recovery slope (0.75 − 0.2)/230 = 2.4 mHz/s; the paper does not state the
  carrier for this test (its other QDX receive figures are at 10 MHz), so the
  fractional rate is 0.24 ppb/s if it was 10 MHz and 0.17 ppb/s if 14.1 MHz;
  the 0.75 Hz excursion is 75 or 53 ppb. — [Griffiths et al., "FST4W on the HF Bands", TAPR DCC 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)

### Inferences

- The WSPR search range is an absolute number of hertz, so the fractional
  rate it admits falls with frequency: generous at MF, tight at 28 MHz. It is
  a decoder design choice. It cannot bound real drift, because transmissions
  drifting faster are simply not decoded and so never appear in spot data.
- FST4's rule is the closest published statement to this project's own need.
  It shows that amateur practice already treats sub-ppb/s pairwise stability
  as a station requirement for 15 and 30 minute integrations on LF and MF,
  and treats it as unattainable for ordinary radios at HF.
- The QDX measurement is one radio and an after-transmit recovery. The
  heating slope during the transmission itself is not reported; if the shift
  accumulated over the 600 s of the two cycles, the mean is 0.75 Hz/600 s =
  1.25 mHz/s [derived, conditional on that reading of "two cycles"].

### Gaps

- No national rule with a drift-rate limit was found; only ITU-R and FCC texts
  were opened. Ofcom, ETSI EN 300 373 or EN 301 783 and marine or aeronautical
  HF equipment standards were not searched.
- The WSPR 2.0 user guide could not be fetched. No source was opened giving
  the distribution of drift values reported by WSPR decoders.
- No amateur-transceiver service manual or review with a warm-up drift curve
  was opened in this review.

## 6. Oscillator procurement standards and how drift rate is (not) specified

### Takeaway

None of the procurement standards named in the brief (MIL-PRF-55310, IEC
60679-1, IEEE 1193, AEC-Q200) could be opened, so nothing is claimed from
them. The opened evidence about specification practice is consistent: the
crystal industry states that frequency against time under a thermal ramp is
"never specified for frequency control products"; a timing-chip engineer found
"no specifications for drift over time except for aging"; ordinary TCXO
datasheets give only a static band. The exception is recent precision TCXO
datasheets, which specify a frequency-temperature slope in ppb/°C and, for one
vendor, a dynamic rate in ppb/s, always at a 0.5 °C/min ramp.

### Cited Findings

- [S][industry statement] "Frequency/time slope (df/dt) not used ... Never
  specified for frequency control products"; "df/dT is sometimes specified
  for TCXO products". — [McCormick, IEEE 802.1 contribution, 22 February 2021](https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf)
- [S][industry statement] "I can find no specifications for drift over time
  except for aging", quoted as 1 to 5 ppm per year. — [Woods (Analog Devices), 21 December 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf)
- [M][DS] A rate parameter does exist on one precision TCXO family: "Dynamic
  Frequency Change during Temperature Ramp", ±0.02 to ±0.08 ppb/s maximum at
  0.5 °C/min, beside ΔF/ΔT in ppb/°C at the same ramp. — [SiTime SiT5357 datasheet](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf)
- [M][DS] A quartz Stratum-3 TCXO specifies a maximum slope (±0.1 ppm/°C)
  with no ramp rate attached. — [TXC 7N19471003](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/5039/7N19471003.pdf)
- [M][negative] General-purpose and GNSS TCXO datasheets give a static band
  only. — [Kyocera KT2520](https://mouser.com/datasheet/2/40/KYOCERA_kt2520_e-3181468.pdf), [CTS 579](https://www.ctscorp.com/wp-content/uploads/579.pdf), [Microchip TX-552](https://www.rfmw.com/datasheets/microchip/TX-552.pdf)
- [S][REQ, test method] The FCC stability test stabilises at each temperature
  step before measuring, which removes ramp effects by construction; only
  oven oscillators are observed during warm-up. — [47 CFR 2.1055](https://www.law.cornell.edu/cfr/text/47/2.1055)
- [S][ASM] ITU-T's example variable-temperature condition is a 20 °C
  excursion at 0.5 °C/min. — [ITU-T G.8273 (03/2018), Appendix I](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8273-201803-S!!PDF-E&type=items)

### Inferences

- For any oscillator bought to a static tolerance, a drift-rate figure has to
  be constructed as slope times temperature ramp. Both factors are then
  assumptions unless the slope is on the datasheet and the ramp is measured at
  the crystal.
- McCormick's 2021 statement and the SiTime datasheet (2023 revision) differ
  only at the margin: a ppb/s parameter now exists, but for a narrow class of
  telecom-grade MEMS TCXOs and at one slow ramp.

### Gaps

- MIL-PRF-55310 (two mirrors timed out or redirected), IEC 60679-1, IEEE 1193
  and AEC-Q200 were not accessed. Expected content: definitions and test
  methods for frequency-temperature stability, warm-up, retrace and ageing.
  Whether any of them defines a frequency-temperature slope or a
  thermal-transient test was not established.
- Vig's quartz tutorial (DTIC ADA328861, 403) was not accessed. It was
  expected to cover the thermal-transient effect, in which an AT-cut
  resonator's frequency depends on dT/dt as well as on T. If that term is
  significant, slope-times-ramp products understate drift during fast ramps.
  This review found no opened source that quantifies it.

## 7. Recent work (2018 to 2026): what it adds and where sources disagree

### Takeaway

Work since 2018 has not produced a new consensus drift-rate number. It has
produced measurements and contributions that contradict older conservative
assumptions in both directions. The IEC/IEEE 60802 limit of 1 to 3 ppm/s was
kept through 2024 although the group's own evidence put a laboratory crystal
four orders of magnitude lower and a chamber-ramped crystal a factor of two to
five lower. LoRa's datasheet drift tolerance was found
optimistic by a factor of about two in one bench test and pessimistic in
another study. Disciplined clocks were shown to react to temperature steps for
hours. Precision TCXO makers began publishing ppb/s figures.

### Cited Findings

- [S] Requirement against measurement, same working group: 60802 requires at
  most 1 ppm/s (LocalClock) and 3 ppm/s (ClockTarget) — [Steindl 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Steindl-ClockTarget-and-ClockSource-1121-v05.pdf); a
  router crystal measured 0.0002 ppm/s at most in a laboratory — [Cosart and Garner 2009](https://www.ieee802.org/1/files/public/docs2009/as-cosart-wander-tdev-measurements-1109-v01.pdf); the 3 ppm/s
  budget "is conservative" — [McCormick 2021](https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf); and it is
  "inconsistent with this contributor's experience in real systems" — [Woods 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf).
- [S] Model against model at the same 25 °C/min profile: a parabolic model
  with 0.05 ppm/°C² gives about 2.7 ppm/s — [Garner, December 2020](https://www.ieee802.org/1/files/public/docs2020/60802-garner-temp-freqoffset-freqdrift-plots-1220-v00.pdf); a measured cubic gives 0.56
  ppm/s — [Garner, March 2021](https://www.ieee802.org/1/files/public/docs2021/60802-garner-temp-freqoffset-plots-based-on-new-freq-stabil-data-0321-v00.pdf). The factor of five comes
  entirely from the assumed f–T curve at −40 °C.
- [S] The later simulations reach 2.12 ppm/s only by ramping at up to 1.57
  °C/s, and with a half-sinusoid profile the same range gives 0.76 ppm/s,
  below the 1 ppm/s requirement they are meant to exercise. — [McCall, July 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Monte-Carlo-Sim-with-RR-NRR-Drift-Tracking-Comp-Results-Part-2-0723-v02.pdf)
- [P, preprint] LoRa: the datasheet-derived tolerance of 4.5 Hz/s was not met
  ("only 2 Hz/s were tolerable"), while Doroshkin et al. (not opened) reported
  tolerances above the datasheet that "couldn't be confirmed". — [Hofmann et al. 2021](https://arxiv.org/abs/2101.06016)
- [M] Vendor guidance since 2018 is explicit that a plain crystal is not
  enough for long high-power packets: "for a 1 second transmission, a TCXO is
  necessary" at +22 dBm, and ST recommends a TCXO for its 22 dBm Sigfox
  configurations. — [Semtech AN1200.37 (2018)](https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf), [ST AN5646 (2023)](https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf)
- [P] GPS-disciplined clocks: temperature steps cause 100 ns-scale phase
  jumps and recovery "over several hours"; lock does not remove thermal
  sensitivity. — [Novick, Clark and Matsakis 2023](https://tf.nist.gov/general/pdf/3226.pdf)
- [S] ITU-T added variable-temperature limits for time clocks (G.8273.2) with
  an example 0.5 °C/min ramp (G.8273), but as late as 2024 left "TDEV with
  temperature effects" for further study in G.8262. — [ITU-T G.8273 (2018)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8273-201803-S!!PDF-E&type=items), [ITU-T G.8262 (2024)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262-202410-I!!PDF-E&type=items)
- [S] Non-terrestrial NB-IoT is being specified against Doppler rates of 0.13
  to 0.27 ppm/s, handled by device pre-compensation. — [Draft 3GPP TR 36.763 (2021)](https://www.3gpp.org/ftp/tsg_ran/WG1_RL1/TSGR1_104-e/Inbox/drafts/8.15/Draft%20TR%2036.763%20V0.0.2/DRAFT-For%20RAN1-104e-R1-2102256-TR%2036.763%20IoT%20NTN-v002-RAN1-RAN2.doc)
- [C] Amateur LF/MF practice (FST4, 2020 onward) states its stability
  requirement as total drift over the sequence, and HF measurements in 2022
  put a TCXO transceiver's after-transmit shift at 0.75 Hz. — [FST4 Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf), [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)
- [S] An older slip that recent readers may inherit: the 2005 survey prints
  the MPEG-2 limit as 0.000278 ppm/s; the standard's 75×10⁻³ Hz/s at 27 MHz is
  0.00278 ppm/s. — [Garner 2005](https://www.ieee802.org/3/re_study/public/200505/garner_1_rev1_0505.pdf), [ITU-T H.222.0](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-H.222.0-201703-S!!PDF-E&type=items)

### Inferences

- The direction of every correction since 2009 is the same for ordinary
  crystals in ordinary rooms: real drift rates are far below standard
  budgets. The corrections in the other direction concern self-heating in
  small transmitters and disciplined clocks under temperature steps.
- A requirement that survives contrary evidence (60802) is a safety budget.
  It should not be cited as what crystals do.

### Gaps

- No 2018 to 2026 peer-reviewed measurement campaign of crystal or TCXO drift
  rate under realistic indoor temperature cycling was found before the search
  budget ran out. That is the evidence most relevant to the project's "indoor
  HVAC" column and it is missing here.

## 8. Conversion table by oscillator class, and what the figures imply for the project allowances

### Takeaway

Against the opened evidence, the project's "steady room" allowances are
conservative by roughly an order of magnitude for plain crystals, the "indoor
HVAC" allowances correspond to crystal temperature ramps of roughly 0.3 to 1.3
°C/min that no opened source either confirms or refutes, and the "rapid"
allowances are exceeded by documented cases in which a crystal sits beside a
keyed power amplifier (22 to 87 ppb/s) or is ramped at chamber rates (128 to
620 ppb/s). The TCXO "rapid" figure of 8.3 ppb/s is not demonstrably safe for
a compact keyed radio. The locked-GPSDO ranges are consistent with
telecom-grade bounds at their low end, and their high ends are well below the
3 ppb/s steering ceiling one disciplined-clock design permits itself.

### Cited Findings

All ppb/s values are [derived] unless the source states ppb/s; the arithmetic
is in the sections above and in the script named in the header. "Pair" notes
whether a figure is single-oscillator (S) or already a Tx-to-Rx requirement
(P).

#### Plain crystal oscillator (uncompensated; PC, audio and network clocks)

| Figure as stated | ppb/s | Driving condition and window | Status | S/P | Source |
|---|---|---|---|---|---|
| 1.2×10⁻⁸ per minute, maximum | 0.2 | One consumer router, laboratory varying by at most 3 to 4 °C, 6 and 14 days, minute-scale slope | MEAS | S | [Cosart and Garner 2009](https://www.ieee802.org/1/files/public/docs2009/as-cosart-wander-tdev-measurements-1109-v01.pdf) |
| 75×10⁻³ Hz/s at 27 MHz | 2.78 | MPEG-2 encoder system clock; cause unspecified; no window | REQ | S | [ITU-T H.222.0](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-H.222.0-201703-S!!PDF-E&type=items) |
| 0.1 Hz/s at 4.43 / 3.58 MHz | 22.6 / 27.9 | PAL / NTSC colour subcarrier; cause unspecified | REQ | S | [Garner 2005](https://www.ieee802.org/3/re_study/public/200505/garner_1_rev1_0505.pdf) |
| 0.31 ppm/°C (cubic model near 25 to 28 °C) | 2.6 at 0.5 °C/min; 5.2 at 1 °C/min; 128 at 25 °C/min | AT-cut slope times assumed ramp | SIM, derived | S | [McCall, June 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf) |
| "about 1 PPM per °C" | 1.7 at 0.1 °C/min; 8.3 at 0.5 °C/min; 16.7 at 1 °C/min | PC clock rule of thumb times assumed ramp | community, derived | S | [NTP FAQ](http://www.ntp.org/ntpfaq/NTP-s-sw-clocks-quality/) |
| 0.183 ppm/°C | 1.5 at 0.5 °C/min; 3.1 at 1 °C/min | chrony tempcomp example times assumed ramp | community, derived | S | [chrony.conf](https://chrony-project.org/doc/4.5/chrony.conf.html) |
| ~1.5 ppm/°C at −40 °C | 125 at 5 °C/min | ±20 ppm AT-cut, slope measured at a 5 °C/min ramp | MEAS slope, derived rate | S | [McCormick 2021](https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf) |
| 0.56 to 0.62 ppm/s maximum | 560 to 620 | Measured cubic f–T, chamber profile −40 to +85 °C at 25 °C/min; zero half the time | SIM | S | [Garner, March 2021](https://www.ieee802.org/1/files/public/docs2021/60802-garner-temp-freqoffset-plots-based-on-new-freq-stabil-data-0321-v00.pdf) |
| ~2.7 ppm/s | 2700 | Parabolic model 0.05 ppm/°C², same profile | SIM | S | [Garner, December 2020](https://www.ieee802.org/1/files/public/docs2020/60802-garner-temp-freqoffset-freqdrift-plots-1220-v00.pdf) |
| ±0.76 and +2.12/−1.35 ppm/s | 760 to 2120 | Cubic model, −40 to +85 °C in 125 s (up to 1.57 °C/s) | SIM | S | [McCall, July 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Monte-Carlo-Sim-with-RR-NRR-Drift-Tracking-Comp-Results-Part-2-0723-v02.pdf) |
| ≤ 1 ppm/s and ≤ 3 ppm/s | 1000 and 3000 | IEC/IEEE 60802 LocalClock and ClockTarget limits; temperature range not stated | REQ | S | [Steindl 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Steindl-ClockTarget-and-ClockSource-1121-v05.pdf) |
| 4 ppm/s or 1 ppm/s | 4000 or 1000 | 802.1AS Annex Z assumption, as reported | ASM | S | [Cosart and Garner 2009](https://www.ieee802.org/1/files/public/docs2009/as-cosart-wander-tdev-measurements-1109-v01.pdf) |
| TDEV ≤ 5·τ ns, 0.05 to 10 s | 245 at 0.05 s; 12 at 1 s; 1.2 at 10 s | 802.1AS Annex B wander mask, linear-drift equivalent | REQ, derived | S | [Garner, January 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-garner-comparison-of-802-1AS-AnnexB-and-P60802-clock-stability-0120-v02.pdf) |

#### Radio reference crystal under transmit self-heating (LPWAN modules as the analogue for a cheap radio crystal)

| Figure as stated | ppb/s | Driving condition and window | Status | S/P | Source |
|---|---|---|---|---|---|
| 20 to 80 Hz/s at 915 MHz | 21.9 to 87.4 | Crystal on a standard PCB beside a +15 dBm PA, 25 °C ambient, first 2 s | MEAS (graph reading) | S | [Hofmann et al. 2021](https://arxiv.org/abs/2101.06016), from [Semtech AN1200.37](https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf) |
| 10 to 30 Hz/s at 915 MHz | 10.9 to 32.8 | Same with the crystal thermally isolated | MEAS (graph reading) | S | same |
| 30 Hz/s for 320 ms; 20 Hz/s for 1.76 s | 34.6; 22.2 | Sigfox certification, transient and established | REQ (restated) | S | [ST AN5646](https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf) |
| ±40.69 Hz in 0.4 or 0.7 s; ±162.76 Hz in 2 or 2.8 s | 111 or 67; 94 or 67 | LoRa demodulator tolerance over the packet, linear drift assumed | REQ, derived | P | [ST AN5646](https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf) |
| 2 Hz/s tolerable (4.5 predicted) at 830 MHz | 2.4 (5.4) | LoRa slowest setting, bench test, 3.3 s payload | MEAS | P | [Hofmann et al. 2021](https://arxiv.org/abs/2101.06016) |
| 256 ms burst, ±0.1 ppm target | ≤ 390 | NB-IoT uplink gap; ceiling if the whole budget drifted linearly in one burst | conditional inference | S | [ETSI TS 136 211](https://www.etsi.org/deliver/etsi_ts/136200_136299/136211/14.02.00_60/ts_136211v140200p.pdf), [Sony US10999043B2](https://patents.google.com/patent/US10999043B2/en) |
| 0.1 ppm per 4.32 s | 23.1 | GSM cordless fixed-part deliberate correction slew | REQ | S | [ETSI TS 145 010](https://www.etsi.org/deliver/etsi_ts/145000_145099/145010/13.00.00_60/ts_145010v130000p.pdf) |
| ±4 Hz over 110.6 s | 19.7 (1.84 MHz); 5.1 (7 MHz); 2.6 (14 MHz); 1.3 (28 MHz) | WSPR decoder linear-drift search range | ASM in code | P | [wsprd.c](https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c?format=raw) |

No drift-rate figure for the reference crystal of an actual SSB transceiver
was found in any opened source.

#### TCXO

| Figure as stated | ppb/s | Driving condition and window | Status | S/P | Source |
|---|---|---|---|---|---|
| F_dynamic ±0.02 max (±0.008 typ); ±0.035 max below −20 °C | 0.02 to 0.035 | ±0.1 ppm MEMS TCXO, 0.5 °C/min ramp | DS | S | [SiT5357](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf) |
| F_dynamic ±0.08 max (±0.05 typ) | 0.08 | ±0.2 to ±0.25 ppm MEMS TCXO, 0.5 °C/min ramp | DS | S | [SiT5357](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf) |
| ±15 ppb/°C | 0.125 at 0.5 °C/min; 0.25 at 1 °C/min | ±0.5 ppm MEMS GNSS TCXO, slope specified at 0.5 °C/min | DS, derived | S | [SiT5155](https://www.sitime.com/products/ultrastable-mhz-super-tcxos/super-tcxos/sit5155) |
| ±0.1 ppm/°C maximum | 0.83 at 0.5 °C/min; 1.67 at 1 °C/min; 8.3 at 5 °C/min | ±0.25 ppm quartz Stratum-3 TCXO, slope times assumed ramp | DS, derived | S | [TXC 7N19471003](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/5039/7N19471003.pdf) |
| ~3000 ppb/°C at 125 °C | 25 at 0.5 °C/min | Quartz TCXO far outside its rated range | vendor comparison, derived | S | [SiTime AN10063](https://www.sitime.com/node/25261) |
| below 20 Hz/s at 915 MHz | below 21.9 | TCXO beside a +15 dBm PA, first 2 s; an upper reading only | MEAS (graph reading) | S | [Hofmann et al. 2021](https://arxiv.org/abs/2101.06016) |
| 0.75 Hz falling to 0.2 Hz, time constant 230 s | 0.24 at 10 MHz or 0.17 at 14.1 MHz (initial recovery slope); about 0.125 mean while heating if accumulated over 600 s, at 10 MHz | QDX TCXO transceiver, receive shift after two FST4W-300 transmit cycles; carrier not stated | MEAS, one radio | S | [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf) |
| FST4W-300 spectral width 0.0198 Hz | not a rate | QDX (TCXO) receiving from a GPSDO transmitter | MEAS | P | [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf) |
| Drift below tone spacing over the sequence | FST4W-300: 3.9 (475 kHz), 0.13 (14 MHz); FST4W-1800: 0.36 (137 kHz), 0.10 (475 kHz), 0.0035 (14 MHz) | Station requirement over 300 or 1800 s, oscillator plus path | REQ on the station | P | [FST4 Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf) |
| 5.8×10⁻⁶ ppm/s | 0.0058 | G.813 Option 2 holdover, constant temperature | REQ | S | [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items) |
| b = 1.16×10⁻⁴ ns/s²; b = d = 4.63×10⁻⁴ ns/s² | 0.000116; 0.000463 | Equipment-clock holdover ageing, constant temperature | REQ | S | [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items), [ITU-T G.8262](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262-202410-I!!PDF-E&type=items) |
| Extra MTIE 0.5·τ ns with temperature | 0.1 over 10 s; 0.01 over 100 s | Locked equipment clock output, sustained linear drift assumed | REQ, derived | S | [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items) |

#### OCXO

| Figure as stated | ppb/s | Driving condition and window | Status | S/P | Source |
|---|---|---|---|---|---|
| ±0.02 ppb/°C | 0.00017 at 0.5 °C/min | OCXO-class part, slope times assumed ramp | DS, derived | S | [SiTime Epoch FAQ](https://www.sitime.com/sites/default/files/pdfs/Epoch-Platform-FAQ.pdf) |
| 3 ppb/°C rising to 30 ppb/°C | 0.025 to 0.25 at 0.5 °C/min | Quartz OCXO 4 to 8 °C beyond its rated range | vendor comparison, derived | S | [SiTime AN10063](https://www.sitime.com/node/25261) |
| b = 2.3×10⁻⁶ to 1.16×10⁻⁵ ns/s² | 2.3×10⁻⁶ to 1.16×10⁻⁵ | G.812 Type I and III holdover ageing | REQ | S | [ITU-T G.812](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.812-200406-S!!PDF-E&type=items) |
| 1 and 3 ns/s per day | 1.2×10⁻⁵ and 3.5×10⁻⁵ | Two OCXO GPSDCs in holdover at low temperature | MEAS | S | [Novick et al. 2023](https://tf.nist.gov/general/pdf/3226.pdf) |

#### GNSS-disciplined oscillators

| Figure as stated | ppb/s | Driving condition and window | Status | S/P | Source |
|---|---|---|---|---|---|
| "no more than 3ppb per second" | 3 | Ceiling on deliberate steering of a disciplined TCXO or OCXO (mosaic-T), pull-in and ramps | REQ on the loop (restated) | S | [SparkFun GNSSDO documentation](https://docs.sparkfun.com/SparkFun_GNSSDO/oscillator/) |
| Ramp step 0.5 ns/s (OCXO variant) | step of 0.5 ppb; rate not stated | Firmware setting; step interval not given | configuration | S | [SparkFun GNSSDO documentation](https://docs.sparkfun.com/SparkFun_GNSSDO/oscillator/) |
| MTIE 0.275×10⁻³·τ + 0.025 µs to 273 s, then 100 ns | 0.56 over 10 s; 0.0105 over 100 s; 0.0027 over 273 s; 0.0002 over 1000 s | PRTC-A locked output, sustained linear drift assumed | REQ, derived | S | [ITU-T G.8272](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8272-201811-S!!PDF-E&type=items) |
| MTIE 40 ns beyond 54.5 s | 0.027 over 54.5 s; 0.008 over 100 s | PRTC-B, controlled-temperature site | REQ, derived | S | [ITU-T G.8272](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8272-201811-S!!PDF-E&type=items) |
| Phase jumps in multiples of 100 ns; recovery over several hours | not derivable | ±20 °C chamber steps on three commercial GPSDCs | MEAS | S | [Novick et al. 2023](https://tf.nist.gov/general/pdf/3226.pdf) |

#### Not oscillator drift (listed so they are not mistaken for it)

| Figure as stated | ppb/s | What it is | Source |
|---|---|---|---|
| 0.000 045, 0.13 and 0.27 ppm/s | 0.045, 130 and 270 | Satellite Doppler rate for GEO and LEO IoT links | [Draft 3GPP TR 36.763](https://www.3gpp.org/ftp/tsg_ran/WG1_RL1/TSGR1_104-e/Inbox/drafts/8.15/Draft%20TR%2036.763%20V0.0.2/DRAFT-For%20RAN1-104e-R1-2102256-TR%2036.763%20IoT%20NTN-v002-RAN1-RAN2.doc) |
| 400 Hz/µs | 1.6×10⁸ | Bluetooth LE synthesiser drift inside a packet | [Bluetooth Core 5.4](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/low-energy-controller/physical-layer-specification.html) |
| 15 kHz per slot | 1.9×10⁷ | DECT carrier change while transmitting | [ETSI EN 300 175-2](https://www.etsi.org/deliver/etsi_en/300100_300199/30017502/01.04.02_30/en_30017502v010402v.pdf) |

### Inferences

Assessment of the project allowances. These are tests of the allowances
against the table, not a defence of them. Pairwise worst case is taken as
twice a single-oscillator figure when both ends are the same class and drift
in opposite directions, and as the single figure when only one end is
disturbed (for example only the transmitter self-heats).

**Free-running crystal, ±200 ppm (3.3 / 13 / 67 ppb/s).**

- Steady room, 3.3 ppb/s. The only measurement of an ordinary crystal in a
  room gives 0.2 ppb/s at most (0.4 ppb/s for an opposed pair), so the
  allowance is about 8 times larger than that case. It is also close to the
  MPEG-2 single-clock requirement of 2.78 ppb/s. Verdict: not contradicted,
  probably conservative; the support is one router in one laboratory.
- Indoor HVAC, 13 ppb/s. For a crystal at 0.31 ppm/°C this is 1.25 °C/min at
  each crystal in opposite directions, or 2.5 °C/min at one. At ITU-T's
  example ramp of 0.5 °C/min an opposed pair gives 5.2 ppb/s at 0.31 ppm/°C
  and 16.7 ppb/s at 1 ppm/°C. Verdict: adequate for an AT-cut near its room
  temperature slope at telecom-style ramps; exceeded by about 30 % if both
  crystals are 1 ppm/°C parts ramping oppositely at 0.5 °C/min. No opened
  source measures crystal temperature ramps under HVAC cycling, so the column
  is untested here.
- Rapid thermal change, 67 ppb/s. Exceeded by a single un-isolated crystal
  beside a PA (up to 87 ppb/s in the first 2 s) and by chamber-rate ramps (128
  ppb/s near room temperature and 560 ppb/s at −40 °C, both at 25 °C/min). It
  equals about 6.5 °C/min at each of two 0.31 ppm/°C crystals. Verdict: a
  reasonable ceiling for a PC or sound card with no keyed heat source, on the
  argument that 6.5 °C/min at the crystal is thirteen times the telecom example
  ramp; not a ceiling for a crystal mounted near a transmitter PA or for
  equipment moved between environments.

**Cheap SSB radio crystals, ±20 ppm (2.7 / 13 / 27 ppb/s).**

- No opened source gives a drift rate for such a radio. The nearest analogue
  is the LoRa module: 11 to 33 ppb/s with the crystal thermally isolated and
  22 to 87 ppb/s without, one-sided, in the first 2 s after key-down at 30 mW.
  The "rapid" allowance of 27 ppb/s sits inside the isolated range and below
  the top of the un-isolated range by a factor of about three. A desk-top
  transceiver has far more thermal mass and far more dissipated power; which
  effect dominates is not shown by any source here.
- The WSPR decoder's search range implies that amateur practice expects
  transmit drift within about 36 mHz/s. At 7 MHz that is 5.1 ppb/s and at 28
  MHz 1.3 ppb/s, both below the "indoor HVAC" allowance of 13 ppb/s and the
  latter below even the "steady" 2.7 ppb/s. The allowances are therefore looser
  than what WSPR will decode on the higher HF bands. That does not show the
  allowances are too large, because WSPR discards faster drifters.
- Verdict: the three figures are plausible in scale and unverified in
  substance. The key missing datum is a measured key-down drift curve for a
  crystal-referenced SSB transceiver.

**±0.5 ppm TCXO radios (0.33 / 1.0 / 8.3 ppb/s).**

- Steady, 0.33 ppb/s. The one measured TCXO transceiver recovered after
  transmitting at 0.17 to 0.24 ppb/s initially (single-ended), so a quiet
  TCXO pair is plausibly below 0.33, but a station that has just transmitted
  is already at about that level. Verdict: marginal immediately after a long
  transmission, otherwise not contradicted.
- Indoor HVAC, 1.0 ppb/s. With a quartz TCXO at its maximum specified slope of
  100 ppb/°C, 0.5 °C/min gives 0.83 ppb/s per oscillator and 1.67 ppb/s for an
  opposed pair, which exceeds the allowance; the allowance corresponds to 0.3
  °C/min at each. With a 15 ppb/°C MEMS TCXO the same ramp gives 0.25 ppb/s
  for the pair. Verdict: depends on the unspecified slope of the radio's TCXO;
  safe for precision parts, not guaranteed for a ±0.5 ppm quartz part at
  telecom-style ramps.
- Rapid, 8.3 ppb/s. Equivalent to 2.5 °C/min at each of two 100 ppb/°C
  TCXOs. The only self-heating evidence for a TCXO is an upper reading of
  "below 20 Hz/s" at 915 MHz (below 21.9 ppb/s), which neither confirms nor
  excludes 8.3. Verdict: not demonstrated safe for a compact keyed radio. Note
  also [derived] that a ±0.5 ppm part cannot sustain a pairwise 8.3 ppb/s for
  more than about 240 s, or 1.0 ppb/s for more than about 2000 s, without
  leaving its tolerance band, so over the project's longer integrations the
  static band, not the rate, is the binding constraint.

**Locked GPSDO: XO 0.0067 to 0.4, TCXO 0.0033 to 0.2, OCXO 0.0017 to 0.05 ppb/s.**

- The low ends (0.0017 to 0.0067 ppb/s) are of the same order as the sustained
  drift a PRTC-A may show over 100 to 273 s (0.0105 to 0.0027 ppb/s). They
  therefore assume roughly telecom-grade behaviour in steady lock.
- The high ends (0.05 to 0.4 ppb/s) are about 5 to 150 times looser than
  those telecom bounds over 100 to 273 s, and comparable to the PRTC-A bound
  over about 10 s (0.56 ppb/s). They are below the 3 ppb/s that one disciplined
  clock design allows itself while steering, by factors of 7.5 (XO), 15
  (TCXO) and 60 (OCXO).
- NIST's chamber work shows that temperature steps disturb locked units for
  hours, in 100 ns phase steps, without giving a frequency-rate figure.
- Verdict: the ranges bracket the telecom requirement and look reasonable for
  steady lock. They do not cover pull-in, re-lock or loop ramping, where up to
  3 ppb/s is permitted by design in the one product documented, and they are
  untested here against a thermal step on a hobby-grade GPSDO.

**General observations.**

- Almost every thermally driven figure is a product of a slope and a ramp.
  The slopes are fairly well documented (0.3 to 1.5 ppm/°C for plain AT-cut
  crystals depending on temperature; 2 to 100 ppb/°C for TCXOs). The ramps
  are not: the only standardised value is 0.5 °C/min, and the 60802 work used
  25 to 94 °C/min as stress cases. The project's three columns are in effect
  three assumed ramp rates, and the evidence that would test them is a
  temperature-at-the-crystal measurement, which no opened standard supplies.
- The measured cubic shows drift is zero half the time in a ramp-and-hold
  profile and is highest at the temperature extremes. An allowance stated as a
  single rate hides both facts.
- Requirements in this table (MPEG-2, Sigfox, 60802, ITU-T) are limits placed
  on equipment, not measurements of typical behaviour, and the LPWAN
  self-heating figures come from phone-module-sized hardware. Neither kind
  should be transferred to PCs or HF transceivers without a measurement.

### Gaps

**Search budget.** The shared web-search budget for this task (200 searches
across all agents) was exhausted during the third round. Everything after that
used direct fetches of known primary URLs only. Further searching would be
needed for the items below.

**Not accessed (with what was expected of each; expectations are unverified
and are not evidence).**

| Source | Why not accessed | Expected content |
|---|---|---|
| 3GPP TR 45.820 (Cellular IoT study) | Archive over fetch size limit; PDF mirror 403; ARIB mirror 404 | Link-level simulation assumptions including a frequency-drift rate (recalled as about ±22.5 Hz/s; unverified) |
| 3GPP TS 36.101, TS 36.521-1 | Too large; third-party page 404 | UE frequency error (0.1 ppm, 0.2 ppm for NB-IoT below 1 GHz) and its observation window; no drift rate expected |
| 3GPP TR 36.763 final, TR 38.821 | 403 | Same Doppler tables as the draft |
| RAN1/RAN4 contributions named in the patents (R1-157926, RP-150492, RP-152284) | Not located | Rationale and any drift model behind the 256 ms / 40 ms gap |
| Sigfox Device Radio Specifications v1.7.1 | Login required | Primary text of the 30 Hz/s and 20 Hz/s limits |
| Semtech SX1261/2 and SX1276 datasheets; AN1200.59 | Timeouts, 403 | Primary statement of Freq_drift_max; TCXO selection criteria |
| Doroshkin et al., IEEE Access 7 (2019) | Not opened; DOI not recorded | Measured LoRa tolerance to Doppler rate at 434 MHz |
| Wang et al., arXiv:1606.04171 (NB-IoT primer) | Abstract page only | Possibly the uplink gap rationale |
| Telcordia GR-1244-CORE, GR-253-CORE | Paywalled | Stratum 3 and 3E holdover components (initial offset, temperature, drift) |
| IEEE 802.1AS-2020; published IEC/IEEE 60802 | Paywalled | Annex B wander mask; final clock drift limits |
| ITU-T G.8273.2 (10/2023) | Document not found at the tried identifier | Class C and D variable-temperature limits |
| MIL-PRF-55310; IEC 60679-1; IEEE 1193; AEC-Q200 | Timeouts, redirects, paywalls | Definitions and test methods; whether any slope or thermal-transient parameter exists |
| Vig, quartz tutorial (DTIC ADA328861) | 403 | Thermal-transient (dT/dt) effect in AT-cut resonators; warm-up curves |
| Septentrio mosaic hardware manual, Appendix D | Not opened | Primary text of the 3 ppb/s steering limit and loop behaviour in steady lock |
| u-blox chip integration manuals; Qualcomm, Broadcom, MediaTek, ST, Sony GNSS documentation | Not located before the search budget ended | Numeric maximum reference drift rate, crystal micro-jump limits, thermistor requirements |
| SiTime SiT5356 and SiT5348 datasheets | 404, timeout | Further F_dynamic and ΔF/ΔT rows |
| AES11, AES3, AES67, SMPTE ST 2059 and ST 2110 | Paywalled or not searched | Static grades (recalled as ±1 ppm and ±10 ppm); no drift-rate limit expected |
| USB, IEEE 802.3, IEEE 802.11, IEEE 802.15.4, SATA, PCIe, HDMI, DisplayPort | Not searched | Static ppm tolerances and spread-spectrum profiles |
| Bluetooth BR/EDR radio specification | Page returned navigation only | Per-slot drift limits and a maximum drift rate |
| TETRA, DMR, P25, Weightless, DASH7 specifications | Not searched | Static frequency error; any drift-rate clause unknown |
| WSPR 2.0 user guide | DNS failure | Stated drift tolerance in user terms |
| EPO EP3800849A1; TI SNAA345; Calnex wiki page | 404; not usefully read; empty | Supporting restatements only |

**DOI status.**

- 10.1109/EFTF/IFCS57587.2023.10272190 (Novick, Clark and Matsakis 2023):
  verified, resolves through the doi.org handle API.
- 10.48550/arXiv.2101.06016 (Hofmann, Storek and Knopp 2021): verified.
- 10.48550/arXiv.1606.04171 (Wang et al.): verified; body not read and not
  used as evidence.
- Burnett, Wheeler and Lee 2019: no DOI obtained; cited by URL only.
- Doroshkin et al. 2019: not opened; no DOI recorded here.

**What could not be found at all.**

- An explicit 3GPP oscillator drift-rate assumption in ppm/s or Hz/s.
- Any chipset vendor's numeric limit on reference drift rate.
- Any regulatory drift-rate limit for HF transmitters.
- A measured drift-rate distribution for PC system clocks or sound-card sample
  clocks under indoor temperature cycling.
- A measured key-down drift curve for a crystal-referenced SSB transceiver.
- A locked-GPSDO frequency-rate figure under thermal disturbance.
