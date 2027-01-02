# JO-97 · Extra noise on the Virginia recording

The [original study](../../JO-97/20270102-0340/README.md) recovered
`ab3pi` in the ordinary GUI, including a variant with **2.021 dB** less
tone SNR. Two more native replays on the full six-calendar Auto search
extend that result. The same word completed at **3.336 dB loss** and
was missed at **6.112 dB loss**. These are selected points on a single
realization. The score can change with noise and search decisions,
so there is no interpolation to an exact threshold.

| Input | SNR in 20 Hz | Measured loss | Evidence |
|---|---:|---:|---|
| [Original](../../JO-97/20270102-0340/if-snr/results/VA-raw.txt) | +5.126 dB | 0 | [GUI complete](../../JO-97/20270102-0340/desktop/VA-raw-gui.png) |
| [RMS 0.20](../../JO-97/20270102-0340/if-snr/results/VA-raw-n20.txt) | +3.105 dB | 2.021 dB | [GUI complete](../../JO-97/20270102-0340/desktop/VA-raw-n20-gui.png) |
| [RMS 0.28](n28/paired.txt) | +1.789 dB | 3.336 dB | [Native complete](n28/auto.log), score 9.393 |
| [RMS 0.46](n46/paired.txt) | −0.986 dB | 6.112 dB | [Native miss](n46/auto.log), maximum 7.317 |

We used the 568 s file from Lynchburg, including 27,263,999 samples
and the original clock and dial history. Both [0.28](n28/prepare.log)
and [0.46](n46/prepare.log) use seed 44909, mixing before common
gain ×0.25. No samples were outside unit range. The paired estimate
uses the same 1,583 frozen 20 Hz windows in each recording, including
weak portions. See the [measurement method and alternate widths](../../JO-97/20270102-0340/if-snr/README.md).
The fit to the expected waveform is for measurement only.

Only the receiver's original public metadata and samples were supplied
to [native reception](../../JO-97/20270102-0340/harness/harness.md).
The 0.28 run emitted DATA 1004 at 878350546 above 8.946 and closed
at 878350666. The predicted local pass ended before there would
have been room for a second 245.76 s interval. Both runs report one
gap and an unadmitted interrupted search at the boundary. No missing
samples were filled and no interrupted DATA was accepted. The
0.46 run failed the positive assertion after search with no DATA.
The independent [filter-dependent miss](../../JO-97/20270102-0340/coherence/README.md)
remains important even with ample measured tone energy.

## Reproduction

Reconstruct the Virginia raw input and private test executable
using the [original procedure](../../JO-97/20270102-0340/REPRODUCE.md).
From the repository root keep `run` pointing to the regenerated
directory containing `trials/` and `harness/`. Expect exits 0 and 1
respectively. Compare the receipt identities and closure flags,
allowing runtime and backlog values to vary.

```bash
set -eu
T=${run:?set run to the rebuilt JO-97 study}
A=_ref/satellites/JO-97/20270102-0340
root=$(mktemp -d "$PWD/local-evidence/jo97-margin.XXXXXXXX")
for n in 28 46; do
  q="$root/VA-raw-n$n"
  bash "$A/if-snr/noise.sh" "$T/trials/VA-raw" "$q" ".$n" .25 >"$root/n$n.prepare"
  bash "$A/if-snr/paired.sh" "$T/trials/VA-raw" "$T/trials/VA-raw" \
    "$A/analysis/VA" 0 "$q" ".$n" .25 >"$root/n$n.paired"
  rc=0
  JO97_ALL=1 nice -n 10 bash "$T/harness/check.sh" "$q" 0 0 0 word \
    878350546 1004 >"$root/n$n.log" 2>&1 || rc=$?
  echo "exit=$rc" >>"$root/n$n.log"
done
```
