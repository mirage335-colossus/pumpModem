# IC-7100 · SONATE-2 · 31 December 2026

**53 strong local positions were preserved.** The normal Data Pump GUI had decoded many replies, despite showing zero in its final status. The [inbox](../inbox.png) contained no verified message. A minimum of 54 correct positions was required. Individual strong choices can still be wrong.

The [later offline analysis](../../combine/README.md) verified the page with one weak choice at a time. That separate procedure also succeeded with control audio. The original GUI result below remains unchanged.

## Evidence saved before closing

- [All 95 retained decisions](decisions.tsv) include two weak decisions before the first transmission and one for each of scheduled slots 1–93. UTC was reconstructed from the retained segment bounds and the public calendar. The native calendar verified each pilot and position. No individual decisions for slots 94–96 were retained. The separate [USB playback table](../slots.tsv) counts transmissions, not decoder decisions.
- [The 53 strong positions](strong.tsv) use the application thresholds of vote above 65 and ratio above 1.055. Delay in seconds is relative to the key. Tone offset is in Hz. Positions and pilots are zero-based. Scheduled transmit slot numbers are one-based.
- [Native verification](verification.txt) checked both the full retained segment and the 93 scheduled decisions alone using the application's channel-0 Evidence decoder. Neither strong-only nor ranked recovery verified. No expected message, gateway fields or other station data entered that check.
- [All 15 reported gateway fields](gateway-check.tsv) matched the local choices character for character. For example, slot 51 at 10:51:34 UTC yielded position 43, byte 177 and all 96 characters of gateway report 65122. The [six strong IF-to-FM web choices](web-check.tsv) at positions 42, 43, 55, 56, 61 and 62 all agreed with local strong decisions. Five of these also had gateway matches. This corroborates 16 distinct local positions. The remaining 37 strong positions still lack independent confirmation from these two comparisons.

## Why the display read zero

The archived segment began at 10:48:02, twelve seconds before the first scheduled transmit key. Its last key was 10:54:22. The receiver starts a new segment after 96 four-second slots, so the next segment starts at 10:54:26, the 94th scheduled slot. The [final GUI status](../finished.png) queried only the current segment. The archive can also include decisions refined at the end of a segment. These data cannot reconstruct every intermediate display or count.

The receiver code is in src/tunnel/sonate_receiver.cpp, in PageReceiver::Impl::new_slot, archive, refine and PageReceiver::strong. The sender summary is in src/gui/tunnel/session.cpp. Classification is in src/tunnel/sonate_signal.cpp. Calendar code is in src/tunnel/sonate_page.cpp. Source revision f2b5be0037a3d2f866e3fed3aad013b8593203f0.

## Provenance

The [station snapshot](station.txt) identifies the running binary, post-pass clock and device state. The [pre-close screen](current-110250.png) was taken at 11:02:50 UTC. After the pass a read-only debugger briefly paused the idle station process for a targeted inspection. The first attempt failed to resolve the optimized frame. Two subsequent reads returned identical decision rows and segment bounds. The first of those emitted an error after printing the rows. The final read completed cleanly. The debugger detached. No full process image or private key material was saved.

[Receiver export](receiver-verified.txt) rows are position, pilot, byte, vote, ratio, delay, frequency offset, processing seconds, polarity and tracking flag. Only nonempty retained decisions were exported. The station did not record local raw PCM. The receiver had already cleared its field audio buffers at pass end. The web-radio recordings are separate. All timestamps in this note are UTC.
