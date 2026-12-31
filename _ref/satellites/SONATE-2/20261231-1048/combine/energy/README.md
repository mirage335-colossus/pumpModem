# Raw IF energy check for the 10:50–10:51 UTC gap

This is a small independent check of the receiver signal level during the
local FSK decision gap. It does not decode packets or use gateway data,
recorded byte choices, or packet contents.

if_energy.cpp reads the original raw IF capture at each site, uses the
recording's original sample cursor and clock map, and takes a 0.5-second
Hann-windowed FFT sample beginning 1.3 seconds after each scheduled key,
once per 4-second field. For each sample it finds the largest spectral bin
within 7.5–16.5 kHz, reports its relative level and contrast against the
median of nearby bins, and sums power across the whole band. These are
uncalibrated recording-relative spectral measurements. The peak search may
select interference or noise. In particular, a broad summed band is not a
detector for a SONATE-2 reply.

The main local strong-decision gap is the 14 scheduled fields at slots 36–49,
10:50:34–10:51:26 UTC. The comparison below uses 0.5-second windows in the
first 93 local fields. “Local strong” and the slot grouping come from the
preserved receiver decision table. The spectral readings themselves are
calculated from raw IF without feeding those decisions into the measurement.

| Raw IF recording | Group | Fields | Median whole-band level | Median peak-bin contrast |
|---|---|---:|---:|---:|
| Fort Worth | Local strong | 53 | −12.16 dB | 12.22 dB |
| Fort Worth | Slots 36–49 | 14 | −13.14 dB | 9.49 dB |
| Fort Worth | Other scheduled, not strong | 26 | −15.98 dB | 10.54 dB |
| Muenster | Local strong | 53 | −16.05 dB | 11.75 dB |
| Muenster | Slots 36–49 | 14 | −16.08 dB | 11.18 dB |
| Muenster | Other scheduled, not strong | 26 | −15.53 dB | 11.21 dB |

There is no consistent spectral-power collapse at both independent receive
sites during these 14 slots. Fort Worth has lower median peak contrast in
the gap, but only a 1.0 dB change in whole-band level relative to its local
strong fields. Muenster's gap medians are effectively unchanged from its
strong fields. This does not establish that a return was present on every
slot. The statistic is too coarse to resolve FM packets against variable
receiver noise, and callback-derived sample clocks and assumed transport
latency do not timestamp RF precisely. It does not distinguish spacecraft
transmit suppression from a missed uplink, an incorrectly recovered FSK
byte, or other reception effects.

## Reproduction

Run from the repository root. Both outputs contain 96 field-aligned
observations. Store new output in a temporary directory to leave the
measurements untouched.

```sh
pass=_ref/satellites/SONATE-2/20261231-1048
scratch=$(mktemp -d)
g++ -std=c++20 -O2 -Isrc -Iinclude -Itests "$pass/combine/energy/if_energy.cpp" src/search_fft.cpp -o "$scratch/if_energy"
for audio in FW2-SNif-1.s16 NTX3-SNif-1.adpcm
do
    site=${audio%%-*}
    "$scratch/if_energy" "$pass/remote/$audio" "$pass/replay/${audio%.*}.map.tsv" 1798714095.3 1798714479 > "$scratch/$site.tsv"
    cmp "$scratch/$site.tsv" "$pass/combine/energy/$site.tsv"
done
```
