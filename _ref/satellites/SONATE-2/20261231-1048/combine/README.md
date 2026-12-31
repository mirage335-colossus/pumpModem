# SONATE-2 · 31 December 2026 · Combined reception

**The receiver verified the unsigned text `ab3pi` offline.** The embedded time was 10:48:10 UTC. The normal live GUI inbox remained empty. The full-stream replays and the automatic merge did not deliver a message. A separate offline test using only the GUI's preserved local decisions did. This establishes page recovery and the correctness of the 53 strong local decisions. It does not establish that a 54th byte was heard over the air.

## Strong positions from every recording

[All 96 scheduled slots](strong-positions.tsv) show the strong choices from every path, the native winner and its agreement with the verified page. [All 120 strong observations](strong-observations.tsv) include the score, ratio, delay and tone. A slot is numbered from 1. The public page position and pilot are numbered from 0. Empty source cells indicate no strong choice. The local archive ended after slot 93. Local USB playback means host samples were sent to the IC-7100 codec in FM-D. It does not measure radiated power.

| Source | Strong observations | Matching the verified page | New correct strong positions beyond local |
|---|---:|---:|---:|
| IC-7100 GUI | 53 | 53 | — |
| Fort Worth IF demodulated to FM | 4 | 4 | 0 |
| Muenster IF demodulated to FM | 2 | 2 | 0 |
| Fort Worth server NFM | 27 | 0 | 0 |
| Muenster server NFM | 34 | 2 | 0 |
| IF through the GUI USB projector, both sites | 0 | 0 | 0 |

Each site provided two recordings. The same IF appears under two projections. Each position is counted once per merged set. The 120 strong choices cover 79 positions. At 28 positions strong sources disagree. The native merge chose all 53 correct local bytes and 26 additional incorrect NFM bytes. Those 26 positions had 31 distinct candidate bytes, all wrong. In the 1.10-second late control, server NFM generated 87 strong choices, all wrong. [Per-path review](review-by-path.tsv) uses only the page recovered after the blind attempts.

## Reproduction and evidence

The [original plan](scope.txt) fixed the input, merge and sensitivity trials. The operating GUI binary and native libraries matched the archived hashes. No app source or pass data changed. The trial used current-pass recordings only. Other dates carry different pages. No draft, known message, gateway byte, reference codeword or synthesized audio entered acquisition, ranking or selection. The optional web report was checked separately for other traffic.

1. **Continuous audio.** From the original 48 kHz IF and 12 kHz server FM recordings I regenerated the same four FM streams. Both IF recordings also went through the GUI's IfAudioProjector. The six paths were each replayed with the 53 local strong positions as the receiver's prior and again with a 1.10 s shift. The native PageReceiver consumed the 48 kHz blocks at their mapped UTC and ran finish_pass. [All 12 runs](replay-verified.log) covered 96 fields each. None delivered a page. The output logs match the blank-history replays byte for byte. The original local PCM was unavailable.
2. **Combined decisions.** [merge.cpp](merge.cpp) retained the competing observations by UTC, verified the public pilot and position, and used Evidence::add to choose one decision per coordinate. It tried the native hard and ranked checks and replayed the winners through PageReceiver::observe in scheduled order. [All 11 source sets and controls](sets.tsv) failed full-page verification. The web-only union covered 53 positions. Only six distinct positions had a correct strong web candidate. No code combined the two sites as independent votes for one physical reply.
3. **Offline alternative selection.** With the 53 local strong choices fixed, I tried one actual candidate at a time at a missing position. The GUI does not do this enumeration automatically. The [trial results](individual.tsv) include 31 distinct strong and 236 distinct weak candidates. Only three weak ones yielded a verified page. The candidate comparison uses each observed position and byte once per timing set. The shifted saved decisions produced no successes among 41 strong and 187 weak alternatives. [Native output](merge.log) records the decoded bytes in hex. The local-only repeat in [audit-extra.cpp](audit-extra.cpp) started a new PageReceiver without history for each of the 40 local weak choices. It fed the 53 strong and one weak decision in time order. Only the slot 46 trial delivered, at slot 71. [Chronological receipt](audit-extra.log).
4. **Check after recovery.** [review.cpp](review.cpp) re-encoded the accepted page using the receiver's own review convention. All three records yielded the same 150-position word and all 53 strong local choices matched it. [Verification](review.log). The page was unsigned. The original GUI received no automatic delivery and no content was sent or imported into its inbox.

| Candidate added to the 53 | UTC key | Position | Byte | Start after key | Tone offset |
|---|---|---:|---:|---:|---:|
| Local slot 46 | 10:51:14 | 38 | 150 | 1.708 s | −20 Hz |
| Muenster NFM slot 87 | 10:53:58 | 79 | 95 | 1.725 s | −13 Hz |
| Fort Worth IF via USB slot 95 | 10:54:30 | 87 | 56 | 1.749 s | −19.5 Hz |

**Why this falls short of proving a complete over-the-air decode.** All 53 strong local starts were 1.496–1.506 seconds after the key at −14 Hz. Slot 46 was well outside that cluster. Muenster's two strong NFM matches started at 1.386–1.387 s. Its weak slot 87 match was much later. The station missed slot 95 altogether. With 53 correct positions already held, even an unrelated observation has a chance to supply the right one-byte choice. The trial never filled an erasure with an invented byte.

I also ran [isolated audio trials](replay-single.log) on all 43 missing positions for each path. The receiver started afresh with the 53 local observations at each position. This changes tracking and the population of ranked choices. Continuous IF projection was retained. On schedule only the missed slot 95 delivered a page. The shifted control delivered the same text at slot 37. These two controls show directly why a valid recovered message does not prove the provenance of the final byte.

## The two gaps

The first run ended at 10:50:30 UTC. The next began at 10:51:30. There were 14 intervening scheduled keys, slots 36–49, or 56 seconds of slot time. All 14 show playback. The second run ended at 10:52:54. Slots 72–93 have weak local decisions. Only the final-segment count is known for slots 94–96. Slot 95 was missed. The pass ended at 10:54:38. All four web streams continued during the middle gap. The [public gateway feed](https://spaceaprs.com/api/packets?platform=sonate-2&limit=100) returned 15 reports during this pass, all from AB3PI between 10:51:36 and 10:52:56. No other station or greeting in that feed resolves the gaps. Internet gateways have incomplete coverage.

The [mission operator](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/) describes a 500 mW half-duplex APRS relay on 145.825 MHz with a greeting every two minutes while active. The operator publishes no one-minute lockout, per-callsign quota or duty timer there. The greeting interval alone does not account for the 14 missing strong decisions. This pass cannot distinguish transmitter protection from a missed uplink, fading, interference or other loss. A spacecraft log or an independent, well-timed observation of other repeats during the gap would constrain the possibilities.

An extra [timing check](gap-scope.txt) used the native 256-choice Bank on the IF-derived FM streams with the observed site delay and a ±34 ms search at −14 Hz. It found [no further correct strong coordinates](timing.log). All 11 on-time position-and-byte matches, including weak matches, were within the original 53. There were no shifted matches in this check. The [raw IF energy check](energy/README.md) lacked the discrimination needed to identify individual replies. Neither check measures the satellite's transmit duty cycle.

## Local rerun

Follow the [offline replay instructions](../README.md#offline-replay).
The [receiver adapter](../replay/receiver.hpp) chooses blank history,
the local prior or a fresh per-slot trial. For the archived application
build, the continuous logs with the prior matched the corresponding
blank-history logs in `../replay/` and `../ifgui/` byte for byte. The
`single-*.log` files keep the isolated trials. The [candidate table](scheduled-candidates.tsv),
[shifted choices](shifted-candidates.tsv), [post-verification matches](review.tsv)
and [timing check](timing-review.tsv) allow independent inspection.
