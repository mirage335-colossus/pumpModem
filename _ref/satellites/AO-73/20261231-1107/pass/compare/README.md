# Post-decode payload comparison

The saved Fort Worth native DATA receipt matches the production GUI encoder for the five ASCII bytes `ab3pi`. Both produce one 10-bit DATA word, decimal 1004, with bits `1111101100`. The production short-dictionary encoder itself emits exactly ten bits, so this case adds no word padding.

The normal GUI's public short-text path calls `datapump::matrix::encode_message(MessageKind::text, data)` with the default 64-byte text bound in `src/gui/matrix/controller.cpp` at line 1379. `compose_message()` returns those draft words at line 1427. The encoder in `src/matrix/message.cpp` uses `compression::encode_short_bits` and packs words most-significant bit first with ones padding when necessary. The comparator invokes those compiled production APIs and reads only the already saved `RECEIPT decision=0` DATA payloads from `../replay/fw-full-pass.log`.

Use the [scratch copy procedure](../../REPRODUCE.md) to repeat the comparison. The script links the existing production native libraries, runs the comparator, writes `result.txt`, and removes its executable. `provenance.txt` records the saved log and Matrix library hashes. The Matrix library hash matches the hash retained for the original native replay.

This is an independent post-decode comparison. The expected text is supplied only to the transmitter-side encoder. This comparator invokes no receiver, decoder, audio interface or hardware. It does not change the saved native decisions or establish a five-quiet-slot completion, an authenticated transmitter identity, or reception at any site beyond the recorded Fort Worth result. The ordinary GUI verification is separate.
