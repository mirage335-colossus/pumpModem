# SO-50 ordinary GUI replay

**The normal GUI recovered `ab3pi` from the 29 December 2026 Arkansas return at 18:13:46.112 UTC and from its tracked noisy projection.** The earlier 16:36 pass produced no decoded message. The cancelled 18:16 word produced no false message. These are replays of historical recordings, performed on 2 January 2027.

| Case | Input | Expected address | GUI outcome |
|---|---|---:|---|
| [AR-1807A-raw](AR-1807A-raw-gui.png) | Original 18:07 recording, 152 s excerpt | 878207044 | `ab3pi`, scored quiet completion |
| [AR-1629B-raw](AR-1629B-raw-gui.png) | Original earlier-pass B recording, 152 s excerpt | 878204197 | No received signals, no scored completion |
| [AR24-n1](AR24-n1-gui.png) | Tracked IF projection with added Gaussian noise | 878207044 | `ab3pi`, scored quiet completion |
| [AR-1807B-raw](AR-1807B-raw-gui.png) | Original audio around the cancelled word, 63 s | 878207117 | No received signals, no scored completion |

The [run register](status.tsv) gives exact launch, opening and final screenshot times and the actual displayed labels and status. The [case input register](case-inputs.tsv) identifies each executable, public manifest, map and PCM. The [original digests](inputs.sha256) retain the absolute paths used during the runs.

Each run used the original station executable, SHA-256 `876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52`. The [launcher](replay.sh) verifies that digest and opens a completed capture through the ordinary **Replay pass** control. All four public Auto calendars were visible, with DATA durations **20.48, 5.12, 147.456 and 12.288 seconds**. The send draft was empty and transmission disabled. The only receiver input entered through the GUI was the saved capture path. No expected word, address or retrospective fit was entered.

A private Xvfb display, a filesystem read-only outside private application directories, a private `/dev`, hidden runtime and session buses, and an unshared network isolated the replay from the IC-7100 and remote radios. The station was untouched. The GUI used the native receiver linked into the checked executable.

The shared SO-50 acquisition default in `include/datapump/satellite/if_acquisition.hpp` has a −1000 Hz tracked-frame shift, a −6500 to +6500 Hz scout interval, +1000 Hz initial prior and 500 Hz occupied half-span for compact FM. The fixtures preserve that normal configuration. Physical capture remains limited by the original SDR recording and the radio's actual IF response. The replay interval is not evidence that an analog front end has an equally wide, flat response.

Both successful [original](AR-1807A-raw-info.png) and [noisy](AR24-n1-info.png) Info views report bits `1111101100`, addresses **878207044–878207094**, and approximately 20.480 seconds of DATA. Their [original](AR-1807A-raw-info-bottom.png) and [noisy](AR24-n1-info-bottom.png) lower views report start 24.059 seconds into the excerpt. The status is **Recorded pass ended after scored message completion · replay only**. The normal FEC-0 label remains **Possible text**, with no added integrity guarantee. These completions use scored quiet observations. No pass-end boundary was supplied.

The independent 16:29 B and cancelled-word replays each ended with **No received signals yet** and **Recorded pass ended without scored message completion · replay only**. They produced no message or Info record to inspect. The cancelled control has 24 seconds of preroll, the entire cancelled DATA interval and 18.52 seconds of postroll. It overlaps 2.496 seconds of the first excerpt's quiet tail. The DATA intervals are distinct.

AR24-n1 uses the recorded signal projected through the tracked IF model, followed by added Gaussian noise. A common amplitude pad of 1/8 applies to signal and background, with identical public maps and manifests across the matched noise controls. The [tone measurements](../analysis/README.md) show **0.59 dB** less pooled whole-word excess SNR in a 112.5 Hz aperture, and **0.99 dB** less over the first 448 holds. The nominal noise-floor setting was +1 dB. The successful example supports the measured paired loss. It does not establish 1 dB of RF reserve, a sensitivity threshold or a detection probability. The [native +3 dB nominal check](../results/AR24-n3.log) missed with 1.95 dB less whole-word excess SNR. That higher-noise variant was not run in the desktop GUI. The [tracked conversion](../replay/emit.cpp) uses flat gain when translating the recorded signal to the moving IF. The radio’s UHF response, tuning latency and transients during retuning remain unmeasured.

Reconstruct the fixtures from the [source recordings and native conversion guide](../replay/REPRODUCE.md). From the repository root, put this launcher in the private study path and choose an unused display.

```sh
SO50_REPLAY_DISPLAY=:4377 bash local-evidence/so50-20270102/desktop/replay.sh \
  "$PWD/local-evidence/so50-20270102/trials/AR-1807A-raw/capture.tsv" AR-1807A-raw
```

Substitute any of the other table labels and their corresponding `trials/` path for the other runs. The display was reused sequentially after each prior application closed. Following evidence capture, each completed private application received SIGTERM. Its launcher returned 143 during cleanup and reaped Xvfb. Process and X11 socket absence were checked after every close. Per-case stderr contains expected missing-CODEC notices from the private device environment. Resource observations are provenance and provide no receiver throughput qualification.

Top-level files are the durable desktop evidence. Private `run-*` directories contain duplicate screenshots and disposable application configuration. They are excluded from the repository.
