# RS-44 expected tone reference

`expected-tones-planned.tsv` is a native keyed sequence reference for the one
`ab3pi` text word in the planned RS-44 DATA interval. It was generated from
the production `encode_message`, `Crypto::amateur`, `make_mfsk_code`, and the
profile position mapping. It has 192 consecutive 2.56 s tones (32 symbols × 6
copies), with relative time starting at DATA start. The amplitude column is a
unit normalized envelope; it is not a prediction of radiated watts, received
voltage, or SDR gain. Production audio applies short edge ramps, so the unit
amplitude rows describe the flat tone interiors.

The generator source is `generate_reference.cpp`. Its already-built executable
is `/tmp/rs44-ref-generator`. Regenerate after obtaining an observed DATA start
timestamp (fractional Unix seconds are accepted):

```sh
/tmp/rs44-ref-generator OBSERVED_DATA_START_UNIX_SECONDS > expected-tones.tsv
```

It rounds the supplied estimate to nanoseconds and selects the nearest legal
native UTC DATA opening (ties select the earlier one). The resulting exact
opening determines the UTC transmit ordinal and therefore the keyed schedule.
Planned opening was 1798767106 UTC; the generator selects 1798767106.048000097
UTC. The planned reference is provisional until the actual first DATA boundary
is observed. For an SDR onset estimate, subtract the satellite propagation
delay before supplying it. With nearest-slot selection, the estimate must be
within half the native opening period (1.024 s here) to retain the intended
opening. If GUI telemetry exposes the transmitter opening or ordinal, use that
exact value instead.
An opening error of one legal calendar step changes the UTC ordinal and keyed
schedule, rather than merely shifting the same tones in time.

`rf_offset_hz` is relative to nominal downlink 435636000 Hz before the
configured receive correction of −2600 Hz; this is not a transmit shift. The IC-7100 uses LSB-D, so a
positive generated audio offset moves the uplink RF downward. RS-44's
inverting transponder reverses this sense, making the downlink USB offset have
the same sign as the generated audio offset. The receiver trim then subtracts
2600 Hz. For a web SDR fixed at 435622000 Hz, the audio tone coordinate is
`14000 + rf_offset_hz - 2600` Hz. This explicitly includes the SDR dial
difference and avoids applying the 1650 Hz app audio-center a second time.
It is a zero-range-rate coordinate; add each site's predicted Doppler to
compare against that site's actual received frequency.

The AO-73 multi-power pass evidence is useful as a method precedent for
tone-matched SNR and repeated power observations, but its received-level
measurements are not a calibration for this RS-44 vertical/terrain path. The
prior RS-44 captures and SNR tables likewise support continuous multisite
recording and exact tone matching; their orbit, pass geometry, site, and
transmit conditions differ. Use this reference to identify expected tones,
not to infer an absolute link budget or received power.
