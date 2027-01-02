# December 29 web-radio capture inputs

This directory preserves the original audio payloads used for the December 29
AO-73 / SONATE-2 receive investigation. Ten raw web-radio streams are stored
here, with an eleventh linked from its companion SONATE-2 pass archive.
The raw formats and byte hashes are recorded in [inventory.tsv](inventory.tsv).
The signed-16-bit PCM streams are losslessly stored as zstd files. ADPCM streams
are kept byte-for-byte. Each stream has its original packet-arrival map and
server S-meter map. Those maps record the arriving network packets and dial
readings. Network and receiver buffering delay their arrival.

The `FW`, `NTX`, `NY`, and `WV` orbit tables cover the two spacecraft catalog
numbers for AO-73 (39444) and SONATE-2 (59112).
They retain the one-second station-specific geometry used to align observations.

| Stream group | Receiver / audio setup | Notes |
| --- | --- | --- |
| `FW-AO-1` | Fort Worth, USB, requested 48 ksample/s, nominal dial 145.953 MHz | Wide AO-73 recording used in the short-pass analysis. |
| `FW-beacon-1` | Fort Worth, USB, requested 48 ksample/s, nominal dial 145.931 MHz | Beacon / background reference from the same recording session. |
| `NTX-AO-1` | North Texas, USB, requested 48 ksample/s, nominal dial 145.950 MHz | The receiver retuned away after the first AO-73 opening. |
| `NY-AO-1` | Highland, New York, USB, requested 12 ksample/s, nominal dial 145.957450 MHz | A short early stream (41,911 bytes), retained with its maps. |
| `NY2-AO-1` | Highland, New York, USB, requested 12 ksample/s, nominal dial 145.957450 MHz | Earlier narrow capture. |
| `NY3-AO-1` | Highland, New York, USB, requested 48 ksample/s, nominal dial 145.953 MHz | Wide recording used for successful AO-73 offline replay. |
| `NY-SNif-1` | Highland, New York, USB, requested 48 ksample/s, nominal dial 145.813 MHz | SONATE-2 capture linked from the companion pass archive. Its original bytes and packet map are included in the inventory. |
| `FW-SNfm-1` | Fort Worth, NFM, requested 12 ksample/s, nominal dial 145.825 MHz | SONATE-2 interval. |
| `FW-SNif-1` | Fort Worth, USB, requested 48 ksample/s, nominal dial 145.813 MHz | SONATE-2 wide receiver interval. |
| `WV-SNfm-1` | West Virginia, NFM, requested 12 ksample/s, nominal dial 145.825 MHz | SONATE-2 interval. |
| `WV2-SNif-1` | West Virginia, USB, requested 48 ksample/s, nominal dial 145.813 MHz | SONATE-2 wide receiver interval. |

Highland's `NY-SNif-1.adpcm` and packet map are in
[`SONATE-2/20261229-1016`](../../../../../satellites/SONATE-2/20261229-1016/).
Its [S-meter map](../evidence/NY-SNif-1.smeter.tsv) is here in the combined
archive. See the [parent field report](../README.md) for capture
geometry, frequency corrections, decode results, pass limits and interpretation.

## Restore and verify

Run these checks from this directory to verify the archive and a PCM frame.

```sh
(cd .. && sha256sum -c --quiet SHA256SUMS)
cat FW-AO-1.s16.zst.part-* | zstd -t
```

To restore a PCM stream, choose a new output directory.

```sh
out=$(mktemp -d)
cat FW-AO-1.s16.zst.part-* | zstd -dc > "$out/FW-AO-1.s16"
sha256sum "$out/FW-AO-1.s16"
```

Compressed PCM is split into pieces of at most 40,000,000 bytes. Concatenate the parts
in their numbered order before testing or decompressing. Compare the restored
file's SHA-256 with the `source_sha256` in `inventory.tsv`. Each ADPCM
stream is already in its original byte representation. Verify it directly with
the same inventory value. Packet and S-meter tables plus station orbit tables
are included in the parent `SHA256SUMS` as well. The [offline check](../evidence/README.md)
restores all streams and recreates the AO-73 decoder inputs.

The source files were in the temporary station investigation under
`local-evidence/ao73-sonate-20261229/` when archived. The inventory preserves
their original byte counts and SHA-256 values. Compressed PCM restores to the
exact corresponding source bytes. The per-stream packet maps include occasional
empty dial cells at the end of a stream. Their timestamps remain intact.
