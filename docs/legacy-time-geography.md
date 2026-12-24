# Geography of radio time references

The [station table and distance calculation](../include/datapump/legacy/time_geography.hpp)
use the receiver's latitude and longitude and the selected [Time
preset](legacy-frequencies.md#time-signals). All site data ship with the
application. No radio message supplies coordinates. Missing or invalid
positions and incompatible source identifiers give no distance estimate.

The approximate site positions follow the station tables on pages 4–8 of
the [BIPM 2025 time-signal survey](https://webtai.bipm.org/ftp/pub/tai/annual-reports/bipm-annual-report/TIMESIGNALS/timesignals_2025.pdf#page=4).
One exception is LOL. The survey gives a latitude with 61 arcminutes.
Data Pump uses the approximate Buenos Aires city position for the
[Argentine Naval Observatory service](https://www.hidro.gov.ar/Observatorio/LaHora.asp).
Schedules and station availability may change.

The estimate uses great-circle distance on a sphere of radius 6,371 km.
When several sites could have sent a signal, it uses the closest plausible
site until more information is available.

* At 60 kHz, the decoded format can distinguish WWVB in Colorado, MSF
  at Anthorn and JJY in Saga. The separate 40 kHz JJY signal comes from
  Fukushima. A bare carrier cannot identify a service. See
  [NICT's JJY description](https://www.nict.go.jp/en/sts/jjy_signal.html).
* WWV and WWVH share four HF frequencies. The WWV 20 and 25 MHz
  presets use Colorado alone. RBU and RTZ share a code, so the selected
  carrier distinguishes their sites. The VLF tick services use the
  nearest of six catalog sites.

This is a preference for nearby references. Multiple frequencies can
come from one transmitter site. A distant signal can be stronger and
its propagation delay can vary. In particular, the
[NIST broadcast guide](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv/nist-radio-broadcasts-frequently)
describes how ionospheric conditions affect the choice of HF frequency.
Distance alone cannot identify the transmitting station, establish a
signal's authenticity or measure the radio path. The estimate never adds
or subtracts a time zone or a calculated travel time from a
[clock correction](legacy-clock.md).
