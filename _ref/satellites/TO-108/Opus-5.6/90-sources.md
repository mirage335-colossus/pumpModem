# Sources and checks

## Opened and read for this study

| Source | Used for |
|---|---|
| [AMSAT TO-108](https://www.amsat.org/two-way-satellites/to-108/), updated 27 April 2025 | Frequencies, 2 s on / 5 s off |
| [AMSAT linear list](https://www.amsat.org/live-linear-satellites/) | Carrier-only beacons |
| [AMSAT-UK CAS-6 posts](https://amsat-uk.org/tag/cas-6/) | Operator's June 2020 report, 44881 elements, design power |
| [AMSAT-SM](https://www.amsat.se/2020/06/28/cas-6-to-108/) and [ANS-180](https://www.amsat.org/ans-180-amsat-news-service-weekly-bulletins-for-june-28-2020/) | Designation, early contacts, catalog number |
| [ANS-108](https://www.amsat.org/ans-108-amsat-news-service-weekly-bulletins-for-april-18-2021/) | Minutes-long openings in 2021, beacon link |
| [Libre Space launch thread](https://community.libre.space/t/floripasat-1-and-cas-6-launch-2019-12-20/5141) | Early confusion with CAS-4B and object 44879 |
| [Orbital Radar](https://orbitalradar.com/amateur-radio-satellites/to-108) | "Heard today" claim |
| [CelesTrak 44881](https://celestrak.org/NORAD/elements/gp.php?CATNR=44881&FORMAT=TLE), [44879](https://celestrak.org/NORAD/elements/gp.php?CATNR=44879&FORMAT=TLE) | Orbits and names |
| [SatNOGS DB](https://db.satnogs.org/satellite/44881/) and [Network](https://network.satnogs.org/) | Transmitters, waterfalls, decoded files |
| [47 CFR Part 97](https://www.ecfr.gov/current/title-47/part-97) §§97.3, 97.209, 97.303, 97.305 | Rules, December 2026 text |

SatNOGS observation data are shared under
[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The figures are
cropped and recolored from waterfalls by PE0SAT-32, Dunchurch, K2ZA, LZ1GNU and
Hadji Boby.

## Known from search summaries or abstracts only

These support general points. Read them in full before relying on a number.

- H. Urkowitz, [Energy detection of unknown deterministic signals](https://doi.org/10.1109/PROC.1967.5573), Proc. IEEE, 1967. DOI checked.
- D. Rife and R. Boorstyn, [Single tone parameter estimation from discrete-time observations](https://doi.org/10.1109/TIT.1974.1055282), IEEE Trans. Inf. Theory, 1974. DOI checked.
- A. Viterbi and I. Jacobs, [Advances in coding and modulation for noncoherent channels affected by fading, partial band, and multiple-access interference](https://scilit.net/publications/62165452fd514b3b13bae9ba5f814025), 1975.
- [Breakthrough Listen, 692 nearby stars](https://arxiv.org/pdf/1709.03491): search for drifting narrow signals.
- R. Crane, [Morphology of ionospheric scintillation](https://archive.ll.mit.edu/mission/aviation/publications/publication-files/ms-papers/Crane_1974_ASM_MS-3633_WW-20658.pdf), MIT Lincoln Laboratory, 1974.
- [Interference seen by the Serpens satellite](https://ntnuopen.ntnu.no/ntnu-xmlui/handle/11250/3141820) and [LUME-1 measurements](https://rogerbi.folk.ntnu.no/publ/2024_Acta_A_LUME-1_UHF-measurements.pdf).
- [AMSAT-BB on AO-73 frequency shifts](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-July/079045.html), 2020.

## Not done

- No raw recording was downloaded or replayed. The audio links are in the SatNOGS
  observations. **Replaying the 27 December pair is the best next desk check.**
- SatNOGS stopped answering part-way through, so mid-2023, late 2024, and July
  2025 to November 2026 were not sampled. When the cycle lengthened, and whether
  gradually, is unknown.
- 145.890 MHz images were examined less fully than 145.910 MHz.
- AMSAT's status-report service returned no TO-108 entries to the queries tried.
- Chinese-language sources, X and closed groups were not searched.
- The spacecraft's receiver and oscillator design was not found.

## Calculations

| File | Content |
|---|---|
| [pass_doppler.cpp](calc/pass_doppler.cpp), [output](calc/pass_doppler.out.txt) | Passes for both objects, Doppler |
| [pass_sites.cpp](calc/pass_sites.cpp), [output](calc/pass-2026-12-29-sites.out.txt) | Six sites, minute by minute |
| [link_and_detection.py](calc/link_and_detection.py), [output](calc/link_and_detection.out.txt) | Link and detection estimates |
| [survey_frame.py](calc/survey_frame.py), [output](calc/survey_frame.out.txt) | Slots that fit an opening |
| [waterfall_tracks.cpp](calc/waterfall_tracks.cpp) | Predicted tracks for each observation |
| [waterfall_three_tracks.cpp](calc/waterfall_three_tracks.cpp), [waterfall_beacon_test.cpp](calc/waterfall_beacon_test.cpp), [waterfall_bursts.py](calc/waterfall_bursts.py) | Image tests |
| [2020–2025 list](calc/observations-2020-2025.txt), [2026 list](calc/observations-2026.txt) | Observations used, with elements |

The C++ programs use the project's [orbit code](../../../../src/satellite/orbit.cpp).
The image tests expect each PNG converted to 8-bit RGB in a `gray/` folder, with
`gray/sizes.txt` listing name, width and height, and tab-separated `obs.txt`.
The saved lists have spaces in place of tabs. The last table of the detection
output is an earlier visit calculation, replaced by the survey frame.
