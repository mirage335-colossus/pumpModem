# ISS FM upper-sideband observations

**The North Texas recording matches the scheduled pattern most strongly near the end.** The primary alignment check failed at all three sites. A separate comparison at a historically chosen timing ranked the transmitted word first in North Texas, including on the final 160 positions with the frequency held fixed. This comparison knows the opening and tone alphabet. It cannot establish that the GUI decoded a message.

![Contrast at scheduled and alternate positions on three receivers, with unqualified alignment marked](contrast.svg)

The [public reference](tones.tsv) uses the observed station trigger 1798864357.378371, the nearest 04:32:37.376 UTC opening on 2 January 2027, ordinal 878351737 and text `ab3pi` (1004). The 640 placements ended at 04:32:57.856 UTC. All three receivers used a 437.788 MHz USB dial at 48 kHz. The initial North Texas segment ended before DATA when the receiver changed profile. The analysis uses the later `Ntx2-ISS-1` segment without joining files.

## Primary test and separate pattern comparison

[North Texas](Ntx-fit.txt) gave +75 and +125 Hz at −112 and −108 ms on alternate training positions. The 50 Hz disagreement exceeded 37.5 Hz and both opposite-parity scores, 0.099 and 0.103, fell below 0.2. That result remains rejected. In the 146 windows strictly after 04:32:53.084 UTC the frozen estimates gave a mean log ratio of +0.922 at the expected positions versus −0.170 at alternate positions.

The supplementary test held timing at −125 ms on the analysis clock. It compared all 1,024 candidate words. Each candidate chose its own frequency from the first 480 observations and retained it for the disjoint final 160. The full-word comparison separately optimized the frequency.

| North Texas interval | Rank of 1004 | Mean log ratio | Best other word |
|---|---:|---:|---:|
| Full word | 1 | 0.283 | 0.009 |
| First 480 | 1 | 0.057 | 0.022 |
| Final 160 with offset frozen | 1 | 0.921 | 0.202 |

The [earlier](Ntx-before-fit.txt) and [later](Ntx-after-fit.txt) North Texas controls shifted the same pattern by 35 s. Full-word ranks were 902 and 893. Final-160 ranks were 889 and 609. [Oregon 1](OR-fit.txt) and [Oregon 2](OR2-fit.txt) ranked 321 and 856 on the actual interval. Neither gives credible evidence of the expected pattern. All six time controls failed primary alignment.

## Relative strength and timing

The historical first-480 fit was +62.5 Hz relative to geometric Doppler and the +900 Hz sideband reference. The all-position fit was +75 Hz. With the first-480 fit frozen, 112.5 Hz excess SNR was **−0.95 dB overall and +3.31 dB in the final quarter**. The four successive 5.12 s quarters gave nonpositive excess, −6.38, −0.15 and +3.31 dB. Using one noise flank at a time gave +2.89 to +3.61 dB in the final quarter. The wider 187.5 Hz aperture gave −2.24 dB overall and +1.97 dB at the end. The [measurement table](summary.tsv) retains both analyses and controls, including unsupported candidate values. These estimates characterize a known pattern in a web recording. They do not calibrate a link margin, output power or a receiver threshold.

[The early raw check](early-raw.txt) matched all 4,319,999 normalized float samples to the decoded ADPCM beginning at source frame 7,677,165. It also reproduced all 640 historical target and noise measurements at each aperture. Its raw clock gives source frame zero UTC 1798864140.0590832. The estimator's earlier packet subset gives approximately 1798864140.058083 before its 170 ms stream-delay assumption. Against that adjusted clock the −125 ms historical displacement selects raw timestamps about **46 ms later** than ideal. Equivalently, subtract about 46 ms from the raw timestamps to align those positions. Rounding the window centers to the 4 ms grid gives +45.083 ms measured raw minus ideal. The receiver input retained its original timestamps.

The [method and commands](method.md) describe these bounds. An instrument-only +7 dB test on this schedule measured +6.92 dB and recovered the injected +325 Hz on both parities. No tone, frequency or timing fit from this study was supplied to the receiver.
