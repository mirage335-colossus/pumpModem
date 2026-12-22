# Additional Legacy satellite search windows

Reviewed 21 December 2026. These are receive-only hypotheses for finding
signals within a transponder passband. They are not published FT4 or FT8
channels, evidence of current digital traffic, or permission to transmit.
The [Legacy frequency catalog](../../../src/legacy/frequencies.cpp) stores
USB dials before Doppler, with the first tone initially at 1500 Hz.

| Mode | Published downlink USB (MHz) | Suggested dial (MHz) | First tone at 1500 Hz (MHz) |
|---|---:|---:|---:|
| AO-7 A | 29.400–29.500 | 29.448 | 29.4495 |
| AO-7 B | 145.925–145.975 | 145.948 | 145.9495 |
| FO-29 | 435.800–435.900 | 435.848 | 435.8495 |

The [AMSAT linear satellite list](https://www.amsat.org/live-linear-satellites/)
provides the passbands and notes AO-7's sunlight-dependent mode selection.
The sample dials place a 1500 Hz audio tone near the middle of each
downlink passband. They do not imply that the satellite is active or that
traffic, if any, will be found there. AO-7 A and B share NORAD 7530 and
have different frequency plans. A single radio cannot monitor both at once.
An orbit prediction cannot determine the active mode. The local dial must
be Doppler corrected for the selected downlink.

The [2020 AMSAT-SM report](https://www.amsat.se/2020/05/31/ft4-via-satellite/)
describes FT4 and FT8 experiments on other linear satellites and explicitly
avoids AO-7 and FO-29 as power-sensitive. It does not establish FT activity
on either. [Erica's operator account](https://ericaslab.dev/post/ft4_on_sats/)
describes AO-7 frequency warble as an obstacle to FT4. That observation
does not establish a general ban on digital operation. Check current
operator guidance and use appropriate courtesy. [AMSAT's 2026 FO-29 notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/)
reports that the Japanese authorization permits SSB and CW only. Treat
these extra presets as reception searches only. No uplink dial is
recommended. Received power or a decoded frame alone cannot uniquely
identify the spacecraft.

The other search dials and the uncertainties of operator-reported
frequencies are described in the [original preset study](legacy-satellite-presets.md).
For terrestrial working frequencies see the [WSJT-X 3.0.2 list](https://github.com/WSJTX/wsjtx/blob/v3.0.2/models/FrequencyList.cpp).
It includes FT8 at 1.840 MHz USB and no 160 m FT4 default. The
[RSGB FT4 guide](https://www.rsgbcc.org/hf/information/ft4_tips_and_hints.pdf#page=2)
and [International Activity Day rules](https://www.rsgbcc.org/hf/rules/2025/rallband_ft4.shtml)
recommend 1.843 MHz USB for 160 m and the guide also recommends
3.576 MHz for 80 m. These are event recommendations, not universal
calling frequencies. Local conventions and allocations can differ.

## Additional spacecraft considered

[Nihon University's Ten-Koh 2 information](https://aero.cst.nihon-u.ac.jp/okuyama/to-amateur-radio-operators/)
lists a 145.895–145.935 MHz LSB uplink and 435.875–435.915 MHz USB
downlink for the linear transponder. The operator describes planned
operation. [AMSAT's testing list](https://www.amsat.org/upcoming-satellites/)
and [SatNOGS](https://db.satnogs.org/satellite/BLJD-2583-9512-2426-1509/)
do not establish successful FT4 or FT8 traffic. The latter identifies
NORAD 68261, but older identification records differ. A provisional
receive probe around 435.895 MHz would need verified orbital elements,
mode inversion and operator guidance before adding a tracked preset.
The spacecraft is not included in the current compiled tracking catalog.

Do not add formerly useful satellites based on old FT4 lists alone.
For example, the [MESAT1 team](https://www.mainesat.org/mesat1/) reports
MO-122 went silent in August 2025 and ended its mission in March 2026.
The [original AMSAT-SM trial list](https://www.amsat.se/2020/05/31/ft4-via-satellite/)
also includes older CAS-4 and XW-2 spacecraft. Their historical FT tests
do not establish present availability. The existing RS-44 and JO-97
search offsets already move the receiver window within each passband;
avoid adding a second offset to a preset. See
[the original preset study](legacy-satellite-presets.md) for measured
window limitations and manual adjustment.
