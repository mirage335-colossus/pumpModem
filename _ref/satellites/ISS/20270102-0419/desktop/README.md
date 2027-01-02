# ISS FM ordinary GUI replay

**The original North Texas recording produced no message in the ordinary GUI.** Three separate synthetic controls recovered `ab3pi` and completed from scored quiet observations. The synthetic results validate those modeled inputs. They do not demonstrate that the ISS relayed the station's transmission.

| Case | Input | Expected address | Observed GUI result |
|---|---|---:|---|
| [Ntx-raw](Ntx-raw-gui.png) | Original North Texas pass audio | 878351737 | No received signals, replay ended without scored message completion |
| [sim-minus](sim-minus-gui.png) | Synthetic FM return, −2300 Hz | 878351611 | `ab3pi`, scored message completion |
| [sim-plus](sim-plus-gui.png) | Synthetic FM return, +2300 Hz | 878351611 | `ab3pi`, scored message completion |
| [sim-weaker](sim-weaker-gui.png) | Weaker synthetic FM return, zero added displacement | 878351611 | `ab3pi`, scored message completion |

The [run register](status.tsv) preserves launch, opening and final screenshot times, the expected and displayed addresses, actual text, message labels and application status. The [case input register](case-inputs.tsv) identifies the exact binary, public manifest, map and PCM for all four runs. The original [absolute-path digests](inputs.sha256) preserve the executed products.

The [launcher](replay.sh) opens the completed capture through the ordinary **Replay pass** control. Its only receive input is the capture path. Public timing, tuning and automatic calendars come from the saved session. Both compact ISS profiles, 20.48 and 5.12 seconds, were visible in every opening view. No expected message or fitted timing or frequency correction was entered into the GUI.

All four runs used the original station executable, SHA-256 `876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52`. The launcher verifies the digest. A private Xvfb display, read-only filesystem outside private application directories, private `/dev`, hidden runtime and session buses, and an unshared network isolate the replay from the IC-7100 and web receivers. The opening views show transmission disabled and an empty send draft.

From the repository root, regenerate the chosen fixture and copy the launcher to this private study path. Choose an unused display.

```sh
ISS_REPLAY_DISPLAY=:4375 bash local-evidence/iss-20270102/desktop/replay.sh \
  "$PWD/local-evidence/iss-20270102/trials/Ntx-raw/capture.tsv" Ntx-raw
```

For a synthetic control, substitute `injection/trials/minus`, `injection/trials/plus` or `injection/trials/weaker` for `trials/Ntx-raw` and use a distinct label. The examples use the same sequential private display after the previous application has closed.

The original Ntx excerpt starts at Unix UTC 1798864300, ends before 1798864495 and uses a packet cutoff of 1798864505. The [opening view](Ntx-raw-opened.png) confirms both profiles. Its final status is **Recorded pass ended without scored message completion · replay only**, with **No received signals yet**. The 195-second file reached the normal offline end state. It produced no message or Info record to inspect. This is a failed reception of this recording.

The three controls use a pre-transmission Oregon interval when the receiver was below the ISS horizon. The [injection method](../injection/README.md) describes the production waveform, FM relay model, measured-response projection, background and fixed seed. Their address 878351611 differs from the actual station word's 878351737. Every control's Info view reports bits `1111101100`, addresses 878351611–878351661 and DATA duration approximately 20.480 seconds. The [minus](sim-minus-info-bottom.png) and [plus](sim-plus-info-bottom.png) views report start 19.323 seconds into the excerpt. The [weaker view](sim-weaker-info-bottom.png) reports 19.331 seconds. All display **Recorded pass ended after scored message completion · replay only** and the normal FEC-0 label **Possible text**. That label provides no added integrity guarantee.

The weaker control requests −16 dB total FM signal power relative to the broadband projected background before IF filtering. Its realized ratio is **−15.6185 dB**, with a common 0.5 amplitude pad on signal and background. The two displaced controls request −8 dB and realize −6.9693 dB at −2300 Hz and −8.8134 dB at +2300 Hz. These are FM-power to broadband-background ratios, distinct from a tone SNR or calibrated receiver noise density. They qualify the observed examples. They do not establish a detection limit, continuous frequency capture guarantee, physical ISS response or detection probability. The separate [native weaker check](../injection/weaker.log) originally expected absence and therefore reported **Negative control admitted recorded DATA**. Its exact unexpected recovery motivated this GUI confirmation. Preserve that original failed expectation.

After preserving each outcome, the completed private application received SIGTERM. The launcher returned 143 during cleanup and reaped its Xvfb display. Processes and X11 sockets were checked after every close. Per-case stderr files contain expected missing-CODEC notices from the isolated device environment. The actual station was untouched. Resource samples are provenance, with no receiver throughput qualification.

Top-level files are the durable desktop evidence. Private `run-*` directories contain duplicate screenshots and disposable application configuration and are excluded from the repository. Original recordings and native replay receipts remain in their corresponding study directories.
