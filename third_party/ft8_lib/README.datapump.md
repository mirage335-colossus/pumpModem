# FT8 and FT4 primitives

The retained C sources come from Kārlis Goba's
[ft8_lib](https://github.com/kgoba/ft8_lib) at commit
`9fec6ca39886edbf96f4f5e71edc76da5074e871`, fetched on 2026-12-18.
The protocol core is MIT licensed. The included KISS FFT is BSD-3-Clause
licensed, with its notices in `fft/COPYING` and `fft/LICENSE`.
The original demo applications, audio backends, test campaigns and Fortran
reference implementation are excluded.

Data Pump uses its own bounded C++ streaming, FFT workspace, modulation,
retained sample history and decoded-signal subtraction in `src/legacy/ftx.cpp`.
The common standard, nonstandard-call, free-text and telemetry formats are
supported. The upstream decoder does not unpack every contest or expedition
message type. The implementation is experimental and does not claim WSJT-X
sensitivity or complete source-format parity.

Local changes to the retained core are as follows.

* Build candidate spectrum pointers only after checking the actual symbol's
  time bounds. This removes pointer formation before the allocated array for
  partially observed Costas groups.
* Add `ftx_find_candidates_range`, with locally supplied time-search bounds, so
  capture can start independently of UTC slots.
* Accumulate Costas neighbor differences across contiguous frequency bins.
  A fixed tile bounds the workspace and preserves partial sync groups, integer
  scoring, search order and the ordering of tied candidates in the heap.
* Expose that same heap through `ftx_select_candidates_range` for the
  optional Vulkan search. The host supplies the same observation order and
  truncating integer normalization as the tiled CPU search.
* In `bp_decode`, map each parity check to its incident variable edges once
  per codeword needing correction. The three variable messages are stored
  in contiguous streams. Each outgoing check product omits one factor while
  preserving the row's multiplication order, including for zero messages.
* Give a flat likelihood vector zero scale instead of producing infinities.
* Use terminating prefix comparison for short strings, and the transmitting
  callsign's actual length when checking the nonstandard-call bracket.
* Keep free-text input length as `size_t`, reject invalid nonstandard-call
  decoding, and distinguish the reserved maximum grid value from real grids.
* Return on an unpacking error before joining potentially unwritten fields.
* Expose the existing 28-bit callsign unpacker for the application's receive-only
  ARRL RTTY Roundup exchange support. It rejects tokens and performs no lookup.
* Support the standard separately written R grid flag and the report range
  from -50 to +50, including its discontinuous wire mapping. Reject malformed
  grid/report strings and reserved decoded grid/report values. This follows
  [WSJT-X packing rules](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/77bit/packjt77.f90).
* Use a fixed 512-element workspace for the unused experimental three-symbol
  likelihood helper so the retained C code also compiles without C VLAs.
* Replace the nonportable `stpcpy` call with a fixed, bounded copy.

Protocol and receiver design follow the authors' [2020 QEX
paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf). Gaussian frequency shaping,
CRC-14 and LDPC parity preserve the standard waveform. The historical option
uses previously recorded PCM and subtracts only re-encoded CRC-valid decodes
whose waveform fits the received samples. Callsign hypotheses are not supplied
as a priori data. A weak received signal alone does not establish distance.

The application waveform generator uses full 48 ms raised-cosine R symbols
for FT4 and 20 ms endpoint tapers for FT8. These distinct physical envelopes
follow QEX p.10 and the pinned WSJT-X
[`gen_ft4wave.f90`](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft4/gen_ft4wave.f90).
The upstream ft8_lib demo applies T/8 to both modes and is excluded from the
application. The scalar peak and trailing-energy regressions in
`tests/test_legacy_ftx.cpp` check the physical envelope independently of receive
decoding. They reproduce the erroneous 6 ms FT4 taper as a failure before its
correction.
