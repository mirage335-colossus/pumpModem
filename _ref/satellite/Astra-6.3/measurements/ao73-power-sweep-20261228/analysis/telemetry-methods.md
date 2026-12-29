# AO-73 telemetry during the evening pass

Four Reed–Solomon-valid FUNcube-1 flight frames were recovered from the
[Cedar Park IF](../captures/CP-beacon-post.s16.zst) between 22:20:51.246 and 22:21:11.225 UTC.
Every frame reported eclipse mode, a cleared safe-mode flag, valid PA data and
estimated forward PA power of 40.0 to 44.4 mW. The RF board temperature
was approximately 23.1 °C on all four frames. Orbital propagation keeps the
spacecraft in full sunlight during this interval. The received state and
PA range are consistent with the spacecraft's forced eclipse configuration
and its low-power beacon. A relayed waveform is a separate RF observation.
The PA
channel reports aggregate spacecraft forward power. The recorded RSSI
ADC value of 182 belongs to the FM command receiver after the shared
UHF front-end splitter. The separate 20 kHz linear IF uses detector voltage
from the PA for gain control. The [as-built RF diagram](https://funcube.org.uk/wp-content/uploads/2010/11/funcube_rf_board_block_diagramv2-1_pa3weg_open-1.pdf)
shows these signal paths.

[Decoded telemetry and raw frame hex](telemetry-frames.csv) ·
[Station timestamps and dials](../captures/CP-beacon-post.tsv.gz) ·
[As-flown downlink format](https://funcube.org.uk/wp-content/uploads/2010/11/funcube-1-downlink-data-spec_ver1-as_flown.pdf#page=8) ·
[FUNcube forced-eclipse operation](https://funcube.org.uk/2014/04/07/future-plans-for-transponder-at-weekends/) ·
[AMSAT telemetry power specifications](https://www.amsat.org/two-way-satellites/ao-73-funcube-1/)

A temporary native input driver used the [fcdec](https://github.com/csete/fcdec)
DBPSK demodulator and AO-40 FEC at revision
`b2cc46eb544a1195327c1081ad670242cb1a08af`. FFTW used 4,096-sample transforms
of the real 48 kHz recording. The input center followed predicted beacon
Doppler, the logged dial, and the observed residual of −524 Hz at capture
start with slope −0.3 Hz/s. A libsamplerate interpolation factor of 1.0015
compensated the recorded symbol-rate offset. Factors 1.002 and 1.0025
independently recovered three of the same four frames with identical bytes.
Each row marks the end of the FFT block that completed decoding using the
capture's sample timeline, within one block of 85.3 ms before station and
receiver timing uncertainty. The reported FFT tuning bin is on the
resampled IF axis.

The decoder accepted six frames from the FUNcube team's [strong engineering
model control](https://funcube.org.uk/working-documents/telemetry-examples/)
and 30 flight frames from a [Dec 6 SatNOGS recording](https://network.satnogs.org/observations/15587824/).
The Dec 6 control reported estimated forward power of 279–345 mW and a cleared
eclipse-mode flag. Before the second Cedar Park capture, the sweep through
15.9° returned zero valid frames, as did the broad search of the preceding
[Norfolk SatNOGS capture](https://network.satnogs.org/observations/15751424/).
Near peak the uncorrected Cedar Park receiver rejected a 47/65 sync
candidate before tracked decoding. The PA conversion is
`0.005 × ADC^2.0629` mW from the [gr-satellites telemetry parser](https://github.com/daniestevez/gr-satellites/blob/main/python/telemetry/funcube.py). Board temperature uses
`193.672 − 0.857 × ADC` in °C from the same parser.
