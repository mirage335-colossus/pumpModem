# AO-73 evening Matrix FSK return evidence

**Alamogordo decoded `ab3pi` completely from the 35 W, 17.5 W, and 8.75 W nominal settings.** At the 8.75 W opening, AO-73 was at 25.12° elevation from Cedar Park and 29.16° from Alamogordo. This was the lowest successful setting in the pass. None of the nominal 2.1 W or 4.9 W openings produced a verified return. The late 35 W reference produced corroborated Morse and a strong Matrix pattern at 11.95° Cedar Park elevation, and native delivery failed. Establishing a fixed power threshold requires repeated observations at matched geometry and calibrated power.

[Per-opening CSV with geometry, raw power and decoder evidence](margin-live-events.csv) · [Full pass graph](analysis-pass-response.png)

| DATA UTC | Nominal TX setting | USB audio gain | Cedar Park elevation | Fort Worth | Alamogordo |
|---|---:|---:|---:|---|---|
| 22:19:02.016 | 2.1 W | −12 dB | 20.94° | No verified return | No verified return |
| 22:20:28.032 | 4.9 W | −12 dB | 45.87° | No verified return | No verified return |
| 22:22:15.552 | 35 W | −8 dB | 59.56° | Matrix pattern and Morse | [Complete `ab3pi`](margin-live-1798496535.552-NM-1622.native.log) |
| 22:22:55.488 | 17.5 W | −8 dB | 40.08° | Weaker matching Matrix candidate | [Complete `ab3pi`](margin-live-1798496575.488-NM-1559.native.log) |
| 22:23:47.712 | 8.75 W | −8 dB | 25.12° | No verified return | [Complete `ab3pi`](margin-live-1798496627.712-NM-1481.native.log) |
| 22:24:39.936 | 4.9 W | −8 dB | 16.15° | No verified return | [No verified return](margin-live-1798496679.936-NM-1424.native.log) |
| 22:25:13.728 | 35 W | −8 dB | 11.95° | No verified return | [Matrix pattern and Morse, incomplete native reception](margin-live-1798496713.728-NM-1396.native.log) |

The 22:24:21.504 planned opening failed preflight timing without keying. The table contains the seven confirmed PTT and playback events. The 2.1 W radio power meter sampled zero throughout. Positive forward indications on the other settings are uncalibrated raw readings. For the same-drive 4.9 W attempt, compared with the 8.75 W completion, orbit geometry predicts 2.32 dB greater free-space uplink loss and 1.88 dB greater downlink loss to Alamogordo. The nominal setting also fell by 2.52 dB. This difference excludes the actual antennas, power delivery, polarization, satellite transponder and receiver response.

## Receive evidence and limits

- Two independently received 48 ksample/s wide USB streams cover the relevant band. Fort Worth Ham Encounters recorded 16-bit PCM and Alamogordo KD5OH recorded IMA ADPCM. [Raw SDR files, packet logs and pass tracks](../captures/) contain the source data. Their UTC sample anchors estimate packet arrival minus cumulative audio duration at the first percentile, then subtract the earlier measured transport allowances of 100 ms and 170 ms respectively. Those allowances are approximate and stream-specific. The fit offsets apply to replay and the station clock remains independent.
- The short diagnostic uses the expected public opening and 96-tone schedule for 1004. It projects Doppler-corrected 8 ksample/s complex windows across the full available tone-span centers, nominally 145.9491–145.9701 MHz. It searches ±512 ms in 16 ms steps and scores two preceding public openings as controls. The receiver passband and assumed timing bound limit all negative evidence. Validated peaks were then centered and ranked against all 1,024 words. Diagnostic and native DATA scores are dimensionless.
- The native receiver used the public profile, FEC0, the ordinary score cutoff of 9.10737, and actual samples through all five quiet slots. Complete decodes required both DATA 1004 and COMPLETE text `ab3pi`. Native trials probed around the fitted capture epoch without modifying the original signal. The 35 W late anchor ranked word 1004 first, z=12.55 versus 5.28 for the next hypothesis, at +1396 Hz residual and +192 ms capture epoch correction. Its independent Morse matched that frequency and timing. All nine native timing checks returned zero DATA and COMPLETE.
- At 8.75 W the strongest native decode used +1481 Hz residual and +192 ms, with score 10.40780. The direct receiver evidence consists of recorded USB audio and digitized reference/noise contrast. Absolute uplink power at the satellite, transponder output power, receiver input level and separate leg margins need calibrated measurements.

## Conditional receive-noise headroom

At 8.75 W, two of three replays completed after a 1 dB rise in modeled in-band receive background. One of three completed at 3 dB. This one recorded opening did not show consistent completion with even 1 dB additional background. It supplies a conditional receiver measurement at fixed alignment. Station output watts and future on-air margin remain uncalibrated. [Perturbation results](margin-evening-8p75W-replay.csv) · [Unmodified replay](margin-evening-8p75W-baseline.log)

The 30-second excerpt starts at Unix UTC 1798496622, uses +1481 Hz center and +192 ms capture epoch correction, and reproduces `ab3pi` without the injected noise. The matched baseline's score was 9.90457. The quiet reference covers 22:23:57–22:24:11 UTC, 15–29 seconds after the excerpt begins and clear of neighboring RF bursts. The shaper estimated the quiet spectrum with 512-point Hann FFTs and matched circular complex Gaussian noise in the bins within ±1.4 kHz. The paired seeds 39444, 50003 and 7100 are reused across levels. This experiment varies noise over one field recording, so the outcomes are not independent receptions. [Replay algorithm](../replay.md#conditional-receiver-noise-check)

