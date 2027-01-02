# JO-97 web radio recordings, 2 January 2027 UTC

Seven web radios provided 13 recordings totaling **280,274,444 bytes** in **131,403 packets** during the Cedar Park simplex test. The station's [playback audit](../station/playback-check.txt) places the word at **03:51:58.208–03:56:03.968 UTC**. Times in the [packet inventory](packets.tsv) are measured on the capture host. A file covering this interval establishes the opportunity to receive. Signal identification and decisions require the [tone analysis](../analysis/) and [receiver replays](../replay/).

## Original bytes

The OpenWebRX clients requested a fixed **145.859 MHz USB** dial, 90–23,000 Hz audio, −150 dB squelch and 48,000 samples/s mono. The nominal 145.871 MHz channel falls at 12 kHz before Doppler or residual offsets. Recording required explicit server permission. The clients stripped only the audio packet type byte. The headerless map beside each recording contains the receipt time in Unix milliseconds, cumulative payload bytes and dial in Hz. Each reconnect starts a new file with its own time origin.

Fort Worth returned signed little-endian 16-bit PCM. The repository stores it as sequential 64 MiB parts, with a shorter final part. Joining those byte ranges restores one continuous connection. All other files retain the original ADPCM reset headers and encoded samples. No audio has been normalized, resampled or joined across connections. The capture scripts and monitor logs preserve the session settings. Their fixed stop times have passed.

## Reconstruct and verify

Run from the repository root with Python 3, Bash and GNU coreutils. The destination must be new. This procedure works offline and does not contact a receiver.

```sh
study=_ref/satellites/JO-97/20270102-0340
scratch=$(mktemp -d)
export JO97_WEB="$scratch/web"
"$study/web/restore.sh" "$JO97_WEB"
python3 "$study/web/inventory.py" | cmp - "$study/web/packets.tsv"
```

[restore.sh](restore.sh) stages the central, eastern and western files, verifies every recording and associated packet table against [the original SHA-256 values](recordings.sha256), then reproduces the inventory from that tree. The last command independently compares the same inventory on the split repository layout. Keep `JO97_WEB` set for [fixture preparation](../fixture.sh).

## Coverage and interruptions

Five connections bracketed the entire transmitted word. Maximum packet arrival gaps during DATA were 250 ms at Fort Worth, 234 ms at Muenster, 327 ms at Naples, 244 ms at Lynchburg and 164 ms at Wellsburg. Muenster stopped before its predicted end of visibility. The New Mexico recording was interrupted during DATA. Indiana changed bands before transmission began.

| Site | Source and transport evidence |
|---|---|
| Fort Worth, Texas | [Ham Encounters](central/FW-status.txt) supplied 135,899,800 PCM bytes in [part 00](central/FW-JO97-1.s16.00), [part 01](central/FW-JO97-1.s16.01) and [part 02](central/FW-JO97-1.s16.02), with the [packet map](central/FW-JO97-1.tsv). The [connection](central/FW.monitor) used an existing 146.5 MHz receiver profile. |
| Muenster, Texas | [Nortex RX](central/Ntx-status.txt) supplied [ADPCM](central/Ntx-JO97-1.adpcm) and [timing](central/Ntx-JO97-1.tsv). The [connection](central/Ntx.monitor) selected a 145 MHz profile when it was the only client. A change to 10 m ended collection at 03:57:32.044, 88.076 s after DATA and before local pass end. |
| Naples, Florida | [Station metadata](east/site-12.json), [ADPCM](east/JO97-20270102-FL-1.adpcm), [timing](east/JO97-20270102-FL-1.tsv) and [profile selection](east/FL.log). |
| Lynchburg, Virginia | [Station metadata](east/site-7.json), [ADPCM](east/JO97-20270102-VA-1.adpcm), [timing](east/JO97-20270102-VA-1.tsv) and [existing in-band profile](east/VA.log). |
| Wellsburg, West Virginia | [Station metadata](east/site-10.json), [ADPCM](east/JO97-20270102-WV-1.adpcm) and [timing](east/JO97-20270102-WV-1.tsv). The [first attempt](east/WV.log) found a busy tuner. A [second attempt](east/WV2.log) acquired it after the public user count fell to zero. |
| Alamogordo, New Mexico | [KD5OH](west/stations.log) had [two interrupted pre-word segments](west/NM2.monitor). The [later connection](west/NM4.monitor) recorded [the start](west/NM4-JO97-1.adpcm) and [another segment](west/NM4-JO97-2.adpcm) after a disconnect. The last packet at 03:54:41.824 and next at 03:55:05.562 show a **23.738 s receipt gap during DATA**. [Sample-clock estimates](west/capture-notes.log) put the gap at 23.811 s using only packets received during DATA, or 24.321 s using each whole segment. Three additional segments began after DATA. The receiver geometry label `NM2` and connection tags `NM2` and `NM4` refer to this same site. |
| Washington, Indiana | [KG9PN](east/site-5.json) returned [pre-word audio](east/JO97-20270102-IN-1.adpcm) through [03:50:24.156](east/JO97-20270102-IN-1.tsv). A [receiver change](east/IN.log) to 223.5 MHz ended recording. [Rechecks](east/IN2.log) found the receiver occupied. |

[Other central checks](central/receiver.log) found NG5P occupied and WM9H unavailable. [Loveland](west/LV4.monitor) and [Colorado Springs](west/CO4.monitor) remained busy through the 03:54 UTC standby cutoff. [Highland, New York](east/NY.log) was occupied. Its [retry log](east/NY2.log) recorded 13 busy readings followed by a shell error. These checks contributed no audio.

The [idle check](east/check-idle.sh) was extended for Indiana at 03:50:41 UTC while older shells were running. The New York process continued past its old end of file into part of the new script and reported a syntax error after the busy readings. The Wellsburg shell reported the same error after the 04:06 UTC stop, restore request and confirmed close. The [eastern recording client](east/capture.cjs) ran in a separate Node process. Its audio and packet tables were written independently of the shell loop. The scripts here are the versions retained at session end.

## Reading the inventory

[Inventory code](inventory.py) checks the dial, nondecreasing timestamps, strictly increasing byte cursors, final payload size, PCM sample alignment and complete ADPCM reset headers. One PCM sample uses two bytes. Each ADPCM block carries an eight-byte header and up to 1,001 payload bytes at two samples per byte. A packet can end inside a block. The last column gives total represented samples divided by 48,000.

Each packet implies a start time equal to receipt time minus cumulative represented duration. Sorted estimates at zero-based indices `floor(N/100)` and `floor(99N/100)` yield the reported first percentile and 99th-to-first percentile spread. These use the entire segment. Replay conversion can use a shorter packet prefix, so its origin can differ. A 17-packet pre-pass attempt is included for completeness even though the native converter requires at least 100 packets.

The two gap columns report the largest interval between successive packet receipts in milliseconds, first for the whole segment and then for adjacent receipts whose interval intersects the transmitted word. A dash indicates that the file does not bracket the whole word. Packet spacing includes receiver buffering, network latency and local delivery jitter. It cannot distinguish delayed delivery from missing RF samples. The [two Texas checks](central/timing.tsv) also compare whole-stream and DATA-window estimates. Receiver gain, antenna response, clock offsets and server filter response were not calibrated. Neither missing recordings nor an unobserved signal establish relay failure.
