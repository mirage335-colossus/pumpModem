# SO-131 web radio recordings, 2 January 2027 UTC

Three independent OpenWebRX connections bracketed the full [station opening](../station/trigger.txt), **04:09:08.352–04:09:28.832 UTC**. The three recordings contain 29,684,726 audio bytes across 32,652 packets. Packet coverage alone cannot establish a downlink or a decode.

## Captures

| Station | Original audio and arrival map | Maximum arrival gap during DATA |
|---|---|---:|
| [NG5P, Sherwood, Arkansas](central/AR-status.txt) | [AR ADPCM](central/AR-SO131-1.adpcm) and [timing](central/AR-SO131-1.tsv) from 04:06:38.225 UTC | 216 ms |
| [Wellsburg, West Virginia](east/WV.json) | [WV ADPCM](east/SO131-20270102-WV-1.adpcm) and [timing](east/SO131-20270102-WV-1.tsv) from 04:07:55.339 UTC | 155 ms |
| [Naples, Florida](east/FL.json) | [FL ADPCM](east/SO131-20270102-FL-1.adpcm) and [timing](east/SO131-20270102-FL-1.tsv) from 04:08:10.652 UTC | 122 ms |

The [Arkansas](central/AR.monitor), [West Virginia](east/WV2.log) and [Florida](east/FL2.log) logs confirm explicit recording permission and 2.4 MS/s receiver profiles centered at 436.5, 438.0 and 436.5 MHz, respectively. The clients requested a fixed **436.876 MHz USB** dial, 90–23,000 Hz audio, −150 dB squelch and 48 kHz mono. The nominal 436.888 MHz downlink corresponds to 12 kHz audio before Doppler and other offsets. The web receivers' latency, AGC, filter response, frequency accuracy, antenna gains and absolute levels were not calibrated.

Arkansas and West Virginia recorded through their planned 04:16 UTC stop. The 550 ms gap in Arkansas occurred at 04:14:40 UTC, after DATA. Florida recorded through 04:11:10.871 UTC. The receiver changed to 119.2 MHz with two clients present, ending the capture. That gives 102.039 seconds of packet arrivals beyond the word. Replay cannot assume a physical quiet interval beyond the available samples. The planned [local boundaries](../geometry/events.log) are separate from file ends. The [replay slices](../slices.txt) can use shorter prefixes than this archive.

## How to read the data

Each file preserves the original ADPCM payloads after removal of the WebSocket audio type byte. A block has an eight-byte reset header followed by up to 1,001 encoded bytes with two samples per byte. Packets can cross block boundaries. The three headerless TSV columns are host receipt time in Unix milliseconds, cumulative audio byte cursor and requested USB dial in Hz.

The [packet inventory](packets.tsv) checks ADPCM reset headers, nondecreasing arrival times, strictly increasing byte cursors, fixed dial and exact final byte count. The reported first percentile is the sorted value at zero-based index `floor(0.01 × packet count)` of arrival time minus cumulative represented duration. The spread is the difference from this estimate to the 99th percentile calculated the same way. Full-file and shorter-prefix estimates can differ. Gap columns report the maximum interval between adjacent arrivals, first over each whole recording and then for intervals intersecting the transmitted word. A late packet need not imply lost samples. The [Arkansas audit](central/timing.tsv) gives an additional comparison restricted to DATA.

## Verify offline

Run from the repository root. No restoration or network access is needed for these recordings. [inventory.sh](inventory.sh) checks the hash of the [earlier inventory](../../../JO-97/20270102-0340/web/inventory.py) and substitutes the SO-131 dial and DATA times in memory.

```sh
web=_ref/satellites/SO-131/20270102-0404/web
(cd "$web" && sha256sum --check recordings.sha256)
"$web/inventory.sh" | cmp - "$web/packets.tsv"
```

The [capture changes](receivers.patch) retain the exact final client sources relative to the [JO-97 clients](../../../JO-97/20270102-0340/web/). Their scheduled stop has passed. To reconstruct and check the sources without contacting any site, use the same working directory and `web` variable.

```sh
base=_ref/satellites/JO-97/20270102-0340/web
scratch=$(mktemp -d)
for region in central east west; do
    mkdir "$scratch/$region"
    cp "$base/$region/capture.cjs" "$scratch/$region/"
done
cp "$base/east/check-idle.sh" "$scratch/east/"
patch --batch --fuzz=0 -d "$scratch" -p1 < "$web/receivers.patch"
(cd "$scratch" && sha256sum --check "$OLDPWD/$web/receivers.sha256")
```

## Other sites

[Arkansas setup and Texas profile checks](central/receiver.log) explain why the two Texas receivers from JO-97 were unsuitable here. Neither [Indiana](east/IN.json) nor [Virginia](east/VA.json) showed a suitable profile. The first [Florida](east/FL.log) and [West Virginia](east/WV.log) attempts found busy tuners. Retrying after the user count fell to zero secured both sites. West Virginia’s status polling logged TLS close errors before the successful WebSocket connection. [Highland, New York](east/NY.log) stayed occupied during [all nine rechecks](east/NY2.log). [Fullerton](west/CA.monitor) and [Colorado Springs](west/CO.monitor) had suitable profiles but were busy. The [western coverage notes](west/coverage.log) and [availability checks](west/profiles.log) distinguish unavailable profiles from sites whose status could not be verified.
