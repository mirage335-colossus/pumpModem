# Which detector admitted the +5900 Hz Arkansas word?

**The differential peak detector admitted the DATA word in a separate, matched native Auto replay.** The [DATA receipt](AR-5900-branch.log#L8) reports `so131_jumps=1` and `so131_tracks=0` on calendar 0. The score was 10.3986349106 against 9.65231227875, ordinal 878351049, payload 1004. The receiver observed the following five quiet slots through closure. There were zero input gaps, no interrupted admissions and no pass-end substitution.

This run followed the [unexpected single-calendar recovery](../results/AR-5900.log), [Auto confirmation](../results/AR-5900-auto.log) and [ordinary GUI replay](../desktop/AR-5900-info.png). The original logs lacked both flags. The added [output-only patch](receipt.patch) prints fields already present on each native receipt. It supplies no receiver inputs. The rerun used both public calendars, the same copied 185 s recording, no mixer or UTC shift and no additional noise. It used two CPU workers at nice 19. The three input hashes and private base harness source were checked before decoding. After removal of just the two output fields, **all six native receipt lines matched the original Auto log byte for byte**. This attributes the independently observed native result. The GUI did not directly expose its winning branch.

## Why this is possible

The [scout](../../../../../src/matrix/satellite_if.hpp#L135-L145) constrains a train estimate to the configured band. The [log](AR-5900-branch.log#L6-L8) shows it moved from the unsupported −500 Hz prior to a supported +3000 Hz at sample 335172. The nominal [SO-131 policy](../../../../../include/datapump/satellite/if_acquisition.hpp#L54) sets these bounds. The [retrospective fit](../analysis/AR-fit.txt) gives an approximate −1312.5 Hz original residual. Adding +5900 Hz implies roughly +4587.5 Hz total and +1587.5 Hz remaining after the scout. The physical signal can vary throughout a hold.

[Peak extraction](../../../../../src/matrix/so131_jumps.hpp#L26-L46) examines ±1750 Hz about the translated center, excluding edge maxima and weak peaks. [Transition scoring](../../../../../src/matrix/so131_jumps.hpp#L121-L169) differences measured tone edges. A common offset can largely cancel even when only some transitions remain usable. The [retry loop](../../../../../src/matrix/receiver.cpp#L5190-L5227) gives ordinary admission priority, then tries differential jumps before eligible soft tracks with a higher threshold. It marks the winning candidate. [Receipt construction](../../../../../src/matrix/receiver.cpp#L5893-L5894) copies those flags to the [public receipt](../../../../../include/datapump/matrix/receiver.hpp#L379-L380).

The **+7600 Hz** [single-calendar comparison](../results/AR-7600.log) found no DATA at a maximum of 5.86117839813 against 9.0828371048. Its scout remained unsupported at −500 Hz. Even hypothetical +3000 Hz steering would leave about +3287.5 Hz under the same fit. A rejected case has no winning DATA flags. The two measurements cannot locate a hard frequency threshold, identify the analog loss independently, or guarantee operation throughout an interval.

## Reproduce the single diagnostic

Follow the [study recipe](../REPRODUCE.md) through capture generation. From the repository root with a fresh destination, run the [diagnostic script](replay.sh) once.

```bash
bash "$study/branch/replay.sh" "$SO131_TRIALS/AR-5900" "$work/branch"
sha256sum -c "$study/branch/sources.sha256"
diff -u <(grep '^receipt=' "$study/branch/AR-5900-branch.log") \
        <(grep '^receipt=' "$work/branch/AR-5900-branch.log")
```

The [source fingerprints](sources.sha256) and [instrumented products](products.sha256) identify this build. The script verifies the original inputs and compares the original receipt lines independently of its new flags. Processing time, available workspace and overlapping work may differ between runs.
