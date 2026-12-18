# Opera-32 on the Legacy waterfall

The LowFER monitor can label a strong Opera-32 transmission with the
callsign recovered from its on-air frame. The call is unauthenticated.
Listen for other activity before the frame completes. A transmission lasts
1,957.888 seconds (32 minutes and 37.888 seconds), and a receiver that
joins partway through needs a subsequent full frame. A lack of labels does
not establish that the frequency is free.

[One operator's 2026 LowFER schedule](https://lwca.net/mb/msg/15663.htm)
describes alternation of QRSS, 1 Hz FSK/CW and Opera-32 around 185.297 kHz.
The [previously reported schedule](https://www.lwca.net/mb/msg/14459.htm)
also included WSPR-15 near 185.185 kHz. These are examples of received
formats. Frequencies and schedules can change. The decoder uses neither a
callsign list nor an online service.

## Reception and evidence

The [PE1NNZ protocol description](https://rn3aus.narod.ru/opera_protocol.pdf)
gives a worked AA1AA example, including the 239 transmitted on/off chips.
The [QRP Labs operating guide](https://www.qrp-labs.com/images/ultimate3s/operation3.12a2.pdf#page=37)
confirms the chip count. The [DARC coding notes](https://www.darc.de/fileadmin/filemounts/distrikte/b/ortsverbaende/08/Vortraege/Digitale_Datenverarbeitung_wie_die_Bits_laufen.pdf#page=9)
give the same seven-bit Walsh codewords. The worked frame resolves the
ordering of the interleaver and the two checksums.

* Reuse each tracked carrier's gate from the 4096-sample LowFER transform
  at every 128 ms hop. An Opera-32 chip lasts 8.192 seconds. Each run of
  marks or spaces spans one or two chips. The receiver measures timing
  again at every transition and retains the latest 239 decisions per
  track. A gap in gate observations breaks continuity.
* Check the two leading marks and every complete Manchester pair. Recover
  the final bit from its single transmitted chip, deinterleave 17 groups
  of seven bits and decode the distance-four Walsh words. Allow a total
  of one reversed pair across the frame. Reject reserved bits, invalid
  mixed-radix callsigns and mismatched 16-bit or three-bit checksums.
* The resulting strong-signal label can miss a faded or overlapping mark.
  [RN3AUS's Op32Rx guide](https://rn3aus.narod.ru/Op32Rx/Op32RxHelpEng.pdf)
  describes a more expensive soft list search. That approach merits
  reconsideration for a weak-signal receiver. The present listen-before-talk
  path uses bounded hard decisions.

## Validation on 18 December 2026

[The native regression](../tests/test_legacy_opera.cpp) feeds the published
AA1AA sequence and a second independently calculated K3SIW sequence. Tests
cover a partial first frame, quantized edges, clock drift, a reversed
pair, invalid Manchester and Walsh patterns, individually inconsistent
checksums, nonfinite timestamps, interrupted capture, an unrelated
alternating carrier and a different chip rate.

A three-hop decision margin initially failed when quantization placed
an edge exactly at a floating-point comparison boundary. Using 3.5 hops
(448 ms) allows the tested two-hop displacement to reach its last decision
before the next edge. It is an empirical margin for this front end.

The integrated test streams 1,972 seconds of synthetic 8 kHz mono audio
through the actual LowFER bank, with deterministic additive noise, a
1,403-sample callback and two carriers at 1111.125 and 1777.625 Hz.
Their chip periods differ from nominal by +110 and −130 ppm. The original
ten-second stale-track rule lost AA1AA four times during 16.256-second
measured off intervals, while K3SIW survived. Protecting carriers with
matching mark and gap timing through 18 seconds restored both calls
exactly once, each within 0.2 Hz. This initial two-station case, before
adding a previous carrier to test the handoff below, took 24.990 s
wall time and 24.963 s user CPU time on a Ryzen 5 PRO 5650U with GCC
14.2, `-O2` and libstdc++ assertions. This measures the LowFER fixture,
including waveform synthesis. It excludes the rest of the monitor,
device I/O and GUI. Direct decoder checks passed ASan and UBSan.
No independent RF recording, physical IC-7100 path or weak-signal
operating limit was established.

## Same-frequency handoff

A preceding FSK/CW rest tone can continue directly into the two high chips
at the head of an Opera frame. A receiver requiring a fresh rising edge
missed the new call. The first falling edge after a long mark now anchors
the last two observed high chips. Acquisition discards all earlier chips
and requires every subsequent Manchester pair and both checksums. The
direct regression covers one, two and five preceding chip durations with
an intact frame, plus corrupted payload and checksum controls after the
same kind of handoff. If another signal masks the subsequent gaps, the
gate cannot resolve the chips and a call may still be lost.

The shared gain gate can also delay a new beacon's apparent onset while
confirming that its level has dropped. The integration fixture adds a
carrier at three times K3SIW's amplitude and stops it one second before
the first K3SIW chip. Waiting for all three stable measurements before
passing a gate event lost the call. After confirmation, the new decoder
receives the first two observed high measurements at their original
times, followed by the current observation. The chip tolerance and
checksum requirements stay unchanged.

The retained two-station test recovered both calls exactly once with
the new gain handoff. It took 25.623 s wall and 25.462 s user CPU time
under the same compiler and hardware conditions. An independent 2,204 s
synthetic replay using 1,331-sample callbacks checked K3SIW following
240 seconds of 1 Hz FSK/CW at a 30-second dot speed. A gapless handoff
at the same level, a one-second gap at that level, a one-second gap
with a threefold amplitude drop and a no-predecessor control each gave
exactly one correct call within 0.04 Hz.
