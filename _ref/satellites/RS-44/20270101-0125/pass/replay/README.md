# RS-44 ordinary GUI replay scaffold

The receive-only replay scaffold uses the existing `build/dev/datapump-gui` with a private X display and home, an ALSA FIFO, no serial or physical audio devices in the application sandbox, and the local 1 January 2027 RS-44 predictions. A complete GUI replay has not been run. It must remain separate from the live station window, and it does not send a transmission.

OpenWebRX recording `.adpcm` is 48 kHz mono audio. `decode.cpp` calls the project’s `tests/matrix_field_capture.hpp::read_adpcm` and writes the returned signed 16-bit samples directly. It does not resample. A bounded format check compiled it and decoded one complete 1,009-byte block from the prior RS-44 capture to 2,002 S16 samples, or 4,004 bytes at 48 kHz.

After a pass, decode one original recording into `.s16`, retaining its `.tsv`, `.orbit` table, receiver site and fixed dial. Derive the first-sample UTC from the packet cursor map, then run `run_manual.sh path/to/recording.s16 first_sample_unix_utc`. The feeder writes 2,400-frame chunks at 1x. The private ALSA `file` plugin echoes the GUI capture for later byte-count verification. The subprocess limits echo size to 145 MiB. The current `operate.py` clicks are copied from an earlier verified ordinary GUI trial and still need visual review in this app build.

This is prepared for a later ordinary-GUI replay from the original SDR audio. It does not provide concurrent GUI reception during the live IC-7100 transmission. Retain original ADPCM and packet maps for receiver-location Doppler and timing evidence. Do not infer reception from a growing file alone.
