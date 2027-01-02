# ISS FM web radio recordings, 2 January 2027 UTC

Three independent receivers bracketed the [station transmission](../station/README.md) from **04:32:37.376 to 04:32:57.856 UTC**, opening 878351737. The [largest interpacket intervals during DATA](packets.tsv) were 141 ms at Ntx2, 184 ms at OR and 237 ms at OR2. The four recordings contain 81,163,336 audio bytes in 65,070 packets. These files contain wide USB audio of the FM channel before demodulation. They preserve the carrier and any sidebands that passed each receiver's filters. Recording coverage by itself gives no evidence of message delivery.

## Sources and tuning

| Site | Original payload and arrival map | Monitor |
|---|---|---|
| Ntx, Muenster, Texas (first connection) | [ADPCM](central/Ntx-ISS-1.adpcm) and [timing](central/Ntx-ISS-1.tsv) from 04:21:40.235 to 04:28:16.060 UTC | [Nortex RX](central/Ntx.monitor), centered at 438.8 MHz with 2.4 MS/s |
| Ntx2, Muenster, Texas (second connection) | [ADPCM](central/Ntx2-ISS-1.adpcm) and [timing](central/Ntx2-ISS-1.tsv) from 04:29:00.202 UTC | [Nortex RX](central/Ntx2.monitor), centered at 438.8 MHz with 2.4 MS/s |
| OR, Willamette Valley, Oregon | [ADPCM](west/OR-ISS-1.adpcm) and [timing](west/OR-ISS-1.tsv) from 04:24:02.321 UTC | [K7OLI](west/OR.monitor), centered at 437 MHz with 2.4 MS/s |
| OR2, Oregon | [ADPCM](west/OR2-ISS-1.adpcm) and [timing](west/OR2-ISS-1.tsv) from 04:23:39.519 UTC | [Westy RX](west/OR2.monitor), centered at 436 MHz with 8 MS/s |

The first Ntx stream ended before DATA when the receiver changed to 1090 MHz with two clients present. Ntx2 reacquired that site after **44.142 s** between the two packet streams. Keep their timing origins separate. The [replay slices](../slices.txt) use the site label `Ntx` for the **second** connection. The [Texas packet audit](central/timing.tsv) also looks at timing within the word. OR and OR2 are two receivers at different locations. [Pass geometry](../geometry/events.log) puts both at only about 1° elevation during the word, with a much stronger geometric opportunity at Ntx. Neither terrain nor local antenna obstructions are measured by this prediction.

The OpenWebRX clients requested 48 kHz mono USB audio, 90–23,000 Hz passband and −150 dB squelch. The dial is constant within a recording. All three receivers used 437.788 MHz. That puts the nominal 437.800 MHz FM carrier at 12 kHz. The alternate 437.798 MHz setting would put it at 2 kHz and leave more room near the upper edge for an approaching spacecraft. The [prediction model](../geometry/README.md) places the selected DATA center 900 Hz above the Doppler-corrected carrier. Actual in-band coverage depends on Doppler, frequency error, sidebands, server filters and the available spectrum. A signal lost at an edge cannot be recovered by translating the remaining audio later.

## Transport evidence

Ntx2 and both Oregon clients recorded through 04:42 UTC. Each requested restoration of its previous profile before disconnecting. No server acknowledgment was captured.

The clients saved OpenWebRX audio only when the connection explicitly reported recording permission. Each recording preserves the raw payload bytes after removal of the single WebSocket audio type byte. Every headerless TSV row records local receipt time in Unix milliseconds, cumulative payload byte count and the requested dial in Hz. ADPCM reset blocks have an eight-byte header and up to 1,001 encoded bytes holding two samples each. Packets can split a block.

The [inventory adaptation](inventory.patch) checks complete ADPCM reset headers, monotonic packet times, strictly increasing byte cursors, final byte count, allowed dial and dial constancy. The reported sample origin is the first percentile of receipt time minus cumulative represented duration. The spread is the 99th percentile minus the first percentile, with sorted zero-based indices rounded down. The inventory uses the whole stream. A shorter replay prefix may yield a different time origin.

The gap columns report the largest interval between adjacent receipts in the file and the largest intersecting the transmitted word. A dash means the recording does not bracket the entire word. Network jitter, upstream buffering, dropped samples and radio clock errors cannot be separated by these transport observations alone. The sites’ gain, latency and frequency references are uncalibrated.

## Offline verification

The original audio is ready to read without restoration. From the repository root, verify the hashes and reproduce [the inventory](packets.tsv). The [runner](inventory.sh) checks the SHA-256 of the [JO-97 transport reader](../../../JO-97/20270102-0340/web/inventory.py) and applies the ISS changes in memory.

```sh
web=_ref/satellites/ISS/20270102-0419/web
(cd "$web" && sha256sum --check recordings.sha256)
"$web/inventory.sh" | cmp - "$web/packets.tsv"
```

The [recording client changes](receivers.patch), [second central tuning](central/capture-high.patch) and [wait-for-idle variant](central/capture-wait.patch) preserve the final scripts against the [JO-97 originals](../../../JO-97/20270102-0340/web/). Attempt logs take precedence over later script edits for earlier settings. The [central stop file](central/stop.utc) and [eastern stop file](east/end-utc.txt) specify 04:42 UTC, earlier than the hard limits shown at initial connection. Inspect the source offline by continuing with the same `web` variable.

```sh
base=_ref/satellites/JO-97/20270102-0340/web
scratch=$(mktemp -d)
for region in central east west; do
    mkdir "$scratch/$region"
    cp "$base/$region/capture.cjs" "$scratch/$region/"
done
cp "$base/east/check-idle.sh" "$scratch/east/"
patch --batch --fuzz=0 -d "$scratch" -p1 < "$web/receivers.patch"
patch --batch --fuzz=0 -d "$scratch" -o central/capture-high.cjs central/capture.cjs < "$web/central/capture-high.patch"
patch --batch --fuzz=0 -d "$scratch" -o central/capture-wait.cjs central/capture.cjs < "$web/central/capture-wait.patch"
(cd "$scratch" && sha256sum --check "$OLDPWD/$web/receivers.sha256")
```

## Other attempts

[Central notes](central/receiver.log) and [western notes](west/capture-notes.log) document receiver selection and availability. An [Arkansas attempt](central/AR5.monitor) remained on standby until the word expired. Thirty idle checks each found [Iowa](east/IA2.log), [West Virginia](east/WV2.log) and [New York](east/NY2.log) occupied. Current profiles in [Iowa](east/IA3.log) and [West Virginia](east/WV4.log) were outside the required band. New York was also below the predicted horizon. Standby in [Arizona](west/AZ.monitor), [California](west/CA2.monitor) and [Utah](west/UT2.monitor) yielded no audio during DATA. The [WVD server](east/WVD.log) denied recording, so the client captured no audio there. Unavailable sites yield no signal-strength observation.
