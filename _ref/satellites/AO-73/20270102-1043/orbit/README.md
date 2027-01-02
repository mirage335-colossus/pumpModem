# AO-73 preflight and received-signal geometry, 2 January 2027 UTC

The 286.72 s DATA word was scheduled from 10:51:26 through
10:56:12.720. The fresh orbit put the whole word above 20° in Cedar Park,
above 16° in Fort Worth and Dallas, and above 13° at the New Mexico site.
At the Manitoba, West Virginia and Wisconsin sites the predicted geometric
horizon cut off approximately 81 s, 26 s and 6 s of the end respectively.
A recorder can run longer than the geometric link lasts. These visibility
predictions alone establish neither reception nor transmission.

## Source and timing

CelesTrak returned HTTP 200 for both the individual [NORAD 39444 OMM](https://celestrak.org/NORAD/elements/gp.php?CATNR=39444&FORMAT=KVN)
and the [amateur group](https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=KVN)
at 10:44:12 by server time. The group contained the same AO-73 record. The
[individual TLE](https://celestrak.org/NORAD/elements/gp.php?CATNR=39444&FORMAT=TLE)
followed at 10:45:43. Both direct formats give epoch **2027-01-01
21:31:48.912096 UTC**, TLE day 27001.89709389. The HTTP dates identify the
responses and do not measure the station clock error.

[Raw data](raw/) preserves both individual response bodies in gzip form,
the three response headers with normalized whitespace and hashes of the
original bodies and cache files. The text inputs at this level use LF
and omit trailing whitespace. Only the AO-73 record was extracted from
the two multi-satellite files. The source hash list describes the **full**
original files. The [archive checksums](SHA256SUMS) cover the retained files.

The latest pre-update AO-73 entry in the local predictions directory came
from `2027-01-01-01_15-OMM.kvn`. Its [epoch](cached-OMM.kvn) was
2026-12-31 12:10:24.799007893 UTC. More recent files in that directory
lacked AO-73. The normal updater converted [the new record](39444-OMM.kvn)
into [OMM](2027-01-02-10_46-OMM.kvn) and [TLE](2027-01-02-10_46-TLE.tle)
files in an isolated data directory. The subsequently imported pair in the
application prediction directory matched those staged bytes before DATA.
The updater reserializes catalog fields, so the generated TLE need not
match the downloaded TLE byte for byte. Matching files cannot identify the
ephemeris an already armed GUI held in memory.

## Predicted coverage

The [station list](sites.tsv) uses the prior Cedar Park planning location
(30.5129° N, 97.8187° W, 286 m) and receiver-advertised positions and
altitudes at the time of capture. Remote heights reported as ASL enter
the WGS-84 site model without geoid correction. Receiver coordinates may
be rounded or approximate. The planning point does not identify the exact
transmitting location. Candidate sites are included to document coverage
selection. A track does not imply the site was available or recorded.

| Site | Rise UTC | Peak UTC | Peak elevation | Set UTC | End with guard UTC |
|---|---|---|---:|---|---|
| CP | 10:47:55.563 | 10:53:56.856 | 80.95° | 10:59:49.108 | 10:59:56.487 |
| AR | 10:46:35.392 | 10:52:34.298 | 56.44° | 10:58:24.469 | 10:58:31.881 |
| AZ | 10:48:35.920 | 10:53:35.608 | 12.81° | 10:58:29.384 | 10:58:37.839 |
| CA | 10:49:43.946 | 10:53:31.063 | 5.38° | 10:57:14.999 | 10:57:25.405 |
| CO | 10:46:15.650 | 10:51:59.499 | 27.14° | 10:57:34.840 | 10:57:42.531 |
| DAL | 10:47:19.396 | 10:53:21.361 | 84.47° | 10:59:14.112 | 10:59:21.488 |
| FL | 10:49:17.713 | 10:54:00.185 | 11.10° | 10:58:39.492 | 10:58:48.121 |
| FW | 10:47:18.043 | 10:53:20.052 | 80.22° | 10:59:12.808 | 10:59:20.189 |
| IN | 10:45:27.889 | 10:51:18.560 | 36.25° | 10:57:01.343 | 10:57:08.852 |
| LV | 10:45:54.129 | 10:51:36.343 | 25.70° | 10:57:10.147 | 10:57:17.862 |
| MB | 10:42:55.907 | 10:48:58.730 | 51.01° | 10:54:52.080 | 10:54:59.497 |
| NM | 10:47:58.812 | 10:53:39.783 | 26.18° | 10:59:12.620 | 10:59:20.331 |
| NY | 10:44:44.395 | 10:49:32.673 | 11.68° | 10:54:17.160 | 10:54:25.673 |
| Ntx | 10:47:05.404 | 10:53:07.459 | 77.51° | 10:59:00.183 | 10:59:07.569 |
| UT | 10:46:43.598 | 10:51:45.240 | 12.91° | 10:56:40.791 | 10:56:49.242 |
| WI | 10:44:18.412 | 10:50:16.934 | 48.90° | 10:56:06.736 | 10:56:14.148 |
| WV | 10:45:01.007 | 10:50:26.570 | 20.02° | 10:55:46.303 | 10:55:54.169 |

The [pass times](pass-times.tsv) use Unix seconds UTC. The native
`predict_passes` crossing is at 0° elevation. Its local end is extended by
`pass_uncertainty` at DATA opening for a five-mile radius, plus 3 s of
support. A bound over 180 s is ineligible. This guard defines the end
used by replay. It does not extend the physical coverage. Extra digits aid
reproduction. Actual timing accuracy depends on the inputs. DAL corresponds to Dallas,
WV to WVC, WI to WI3, and all New Mexico recording segments use NM.

The [native tracks](stations/) span 10:35:00–11:20:00 inclusive at 1 Hz.
Columns give Unix UTC, azimuth from north through east, elevation, range
in km, receding-positive range rate in km/s, and solar visibility fraction.
The station passed 5° at 10:49:07.152 and 10:58:39.639, and 10° at
10:50:03.396 and 10:57:45.185. At 1 Hz the [native thermal model](thermal-events.tsv)
entered shadow at 10:42:37, with less than half the Sun visible. AO-73
was fully eclipsed throughout the predicted word. The acquisition prior
was +1 kHz. The scheduler's 15-minute thermal exclusion began at 10:57:37,
about 84 s after the intended word. Shadow ended at 11:05:08 and thermal
eligibility resumed at 11:10:08. These are model transitions. They do
not measure passband drift, spacecraft temperature or relay activity.

## Doppler and element comparison

For this inverting relay the +2 kHz channel offset from the catalog
435.140/145.960 MHz pair gives a nominal 435.142 MHz uplink and
145.958 MHz downlink. With `q = 1 − range_rate_km_s / 299792.458`, the
zero-trim uplink RF center is `435142000 / q` Hz at Cedar Park and the
predicted downlink RF center is `145958000 × q` Hz at each receiver.
These RF values exclude audio offsets, rig dial quantization, thermal
acquisition prior, hardware frequency errors and fitted corrections.

[The native comparison](orbit-check.txt) uses 2,871 samples at 0.1 s
intervals through 10:56:13, rounding the planned stop outward. It includes
0°, 5° and 10° passes intersecting that interval. At Cedar Park, changing
from the older AO-73 entry to the new epoch changed predicted uplink by at
most 4.071 Hz, downlink by 1.366 Hz and elevation by 0.02125°. The fresh
direct TLE, group record and both updater outputs agreed with the fresh
individual OMM at the printed precision for every site. The uplink values
at receiver sites are hypothetical. The comparison cannot bound unknown
transponder drift, support a measured SNR claim or prove WideIF tolerance.

## Reproduction

The [probe](orbit.cpp) calls the application's GP parser, SGP4, pass,
illumination and thermal routines from revision
`3e9cf724053d778417cc74a46e6eec0848458acc`. The local run used GCC 14.2.0
and the existing Ninja dev build. The following runs from the repository
root with the `test_satellite_orbit` target and its libraries already built.

```bash
set -eu
src="$PWD/_ref/satellites/AO-73/20270102-1043/orbit"
out="$(mktemp -d)"
inc="$PWD/include"
(cd "$src" && sha256sum -c SHA256SUMS)
(
  cd build/dev
  libs="$(ninja -t commands test_satellite_orbit | tail -1 |
    sed -E 's/^.*-o test_satellite_orbit +//;s/ +&& :$//')"
  g++ -std=c++20 -O2 -I"$inc" "$src/orbit.cpp" -o "$out/orbit" $libs
)
"$out/orbit" "$src" "$out"
for file in orbit-check.txt pass-times.tsv thermal-events.tsv; do
  cmp "$src/$file" "$out/$file"
done
diff -qr "$src/stations" "$out/stations"
```

On the original host, the archived inputs and consolidated probe reproduced
the entire preflight comparison and all 45,917 trajectory rows byte for byte.
The independently generated replay geometries at FW, DAL and Ntx agreed on
set, uncertainty and end to eight decimal places. Recalculated downlink
centers from these stored rates agreed within 0.000006 Hz, consistent with
rounding in the replay files. Platform or numeric-library changes can affect
the last printed digits.
