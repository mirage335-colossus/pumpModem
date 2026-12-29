# Propagation and situations, moderate to worst case

**For this satellite, onboard behavior probably dominates the path.** Ordinary
fading costs decibels. A relay that is off, or a filter that has moved, costs
everything. The path still decides which short openings are usable.

The wider literature review is in the
[Fable-5.2 propagation study](../../../satellite/Fable-5.2/40-propagation-fading-and-noise.md).
This page covers what changes for TO-108.

## Link estimate for a healthy relay

**Calculated, not measured.** Assumptions: 0 dBi antennas everywhere, free
space, [109 dB relay gain](../../../satellite/Astra-6.3/relay-gain.md)
(provisional), 600 K spacecraft noise, and ground noise 10 or 16 dB above
thermal. Relay output is capped at 20 dBm. [Method](calc/link_and_detection.py).

| Elevation | Range | Beacon C/N₀ (17 dBm) | Relayed 35 W C/N₀ | Relayed 5 W C/N₀ |
|---:|---:|---:|---:|---:|
| 59° | 710 km | 48 / 42 | 43 / 37 | 35 / 29 |
| 31° | 1,077 km | 45 / 39 | 36 / 30 | 28 / 22 |
| 20° | 1,434 km | 42 / 36 | 31 / 25 | 23 / 17 |
| 10° | 1,943 km | 39 / 33 | 26 / 20 | 17 / 11 |

Values are dB-Hz for the lower / higher ground noise. Real antennas, trees,
polarization and spacecraft pointing can easily remove 10–20 dB.

**What follows:**

- A healthy beacon should be obvious. In late December no
  steady beacon was seen at any of nine stations. Either it is mostly off, or it is far weaker than designed.
- The two hops do not add up the same way. A fade on the uplink also lowers the
  relay's output, so the relayed signal falls faster with range than the beacon.
- At high elevation, a single 0.5 s tone has margin to spare. **The scarce
  resource is time with the relay open, not transmitted energy.**

## Physical effects

| Effect | Size here | Consequence |
|---|---|---|
| Doppler, uplink | ±10 kHz; up to 108 Hz/s near the peak | A 1 s timing error gives up to about 108 Hz of error |
| Doppler, downlink | ±3.4 kHz; up to about 36 Hz/s | Each remote site needs its own correction |
| Element age | Two sets 2.2 days apart differ by under 3 km and 3 m/s | Under 5 Hz on the uplink. Orbit error is negligible |
| Polarization | Monopoles on a possibly tumbling body, plus Faraday rotation at 145.9 MHz | Slow, deep fades; two receiving sites or two polarizations help |
| Multipath at low elevation | Seconds-long fades of several dB or more | Prefer elevations above about 10° |
| Ionospheric scintillation | Usually small in Texas. In disturbed conditions MIT Lincoln Laboratory saw peak-to-peak changes near 45 dB at 400 MHz ([Crane 1974][crane]) | Rare, but can hide a whole opening |
| Uplink interference | On-orbit receivers measured strong 435–438 MHz interference, mainly over Europe, with radar as a suspected source ([Serpens][serpens], [LUME-1][lume]) | Can use up the relay's shared output |
| Local 2 m noise | 10–20 dB between sites | Favors several quiet remote receivers |

## Situations

| Situation | Likely sign | What still works |
|---|---|---|
| **Moderate.** Relay cycles, frequencies nominal | Beacon bursts; tones appear in the same openings | Short repeated tones or words |
| **Moderate.** Few-kHz translation error | Tones appear off the expected downlink | Record the whole 20 kHz band, with margin |
| **Hard.** Relay sweeps after each restart | Tones appear as slanted or curved lines, up to about 1 kHz/s | Tones of about 30 ms, or a search over sweep rates |
| **Hard.** Uplink filter moved by 10 kHz or more | Beacon present, nominal tones absent, offset tones present | The offset grid |
| **Hard.** Openings of a few seconds, minutes apart | One or two bursts per pass | Everything must repeat inside each opening |
| **Severe.** Beacon works, relay does not | Beacon bursts, no tones on any slot in the same bursts | Nothing on the uplink. This is a real result |
| **Severe.** Weak transmitter or poor antenna | Beacon only at high elevation at the best sites | Longer sums across many openings |
| **Worst.** Nothing transmitted | No beacon at sensitive sites over many passes | Nothing. Only repeated passes can support this |

AO-73 shows why the filter case matters. Its input band can sit up to **15 kHz**
high when cold ([FUNcube][fc]), and its team blames low-power oscillators
without tight temperature control ([AMSAT-BB][fcbb]). TO-108's design may
differ. No TO-108 filter measurement was found.

A shift of **megahertz** is much less likely. It needs a wrongly set or unlocked
synthesizer, not temperature drift. At 435 MHz, 20 ppm is under 9 kHz.

## Power state and sunlight

Early notes limited operation to night passes and weekends
([AMSAT-UK](https://amsat-uk.org/2019/12/19/camsat-cas-6-satellite/)). A lengthening
restart cycle could fit an aging battery, but also a software timer or a
temperature effect. **The cause is unknown.** Comparing beacon bursts in sunlight
and eclipse over a week would test the power explanation cheaply.

[crane]: https://archive.ll.mit.edu/mission/aviation/publications/publication-files/ms-papers/Crane_1974_ASM_MS-3633_WW-20658.pdf
[serpens]: https://ntnuopen.ntnu.no/ntnu-xmlui/handle/11250/3141820
[lume]: https://rogerbi.folk.ntnu.no/publ/2024_Acta_A_LUME-1_UHF-measurements.pdf
[fc]: https://funcube.org.uk/overview/
[fcbb]: https://mail.amsat.org/archives/pipermail/amsat-bb/2020-July/079045.html
