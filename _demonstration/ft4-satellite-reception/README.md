# Where AB3PI was heard through RS-44

**Cedar Park, Texas · 22 December 2026**

Five stations replied by FT4. A sixth station reported a reception on
PSK Reporter. A seventh site, the W2NDG receiver in Highland, New York,
recorded AB3PI's transmission directly.

[![Map of FT4 reception from Cedar Park to seven sites in the United States, with callsigns, Maidenhead locators and signal reports.](ft4-reception-map.png)](ft4-reception-map.svg)

[Zoomable SVG](ft4-reception-map.svg) · [High-resolution PNG](ft4-reception-map.png)

## Reception evidence

Each line connects Cedar Park to one receiving site. A line represents
the ground endpoints of a satellite-assisted link. It does not trace
the two radio legs or establish coverage between them. The signal
levels describe **AB3PI at the receiving end**. They are reported or
decoded signal-to-noise ratios in dB in a 2,500 Hz reference bandwidth.

| Receiver | Locator | Approx. distance | First pass | Second pass | Evidence |
|---|---|---:|---:|---:|---|
| KK7MNC | CN87 | 1,780 mi | — | −1 dB | [FT4 reply](../../_ref/satellite/Astra-6.3/second-pass.md#what-the-other-stations-sent) |
| WM6Y | DM13 | 1,140 mi | — | −1 dB | [FT4 reply](../../_ref/satellite/Astra-6.3/second-pass.md#what-the-other-stations-sent) |
| KJ5PKU | DM61vs | 500 mi | — | −4 dB | [FT4 reply](../../_ref/satellite/Astra-6.3/second-pass.md#what-the-other-stations-sent) and [matching spot](../../_ref/satellite/Astra-6.3/measurements/dec22-second-pass/pskreporter.md) |
| KT8O | EN71jf | 1,020 mi | — | −13 dB | [PSK Reporter spot](../../_ref/satellite/Astra-6.3/measurements/dec22-second-pass/pskreporter.md#a-second-receiver) |
| N2YZH | FN22 | 1,510 mi | +7 dB | −9 dB | [First reply](../../_ref/satellite/Astra-6.3/rs44-morning-pass.md#evidence-for-both-directions) and [second reply](../../_ref/satellite/Astra-6.3/second-pass.md#what-the-other-stations-sent) |
| W2NDG | FN21xr | 1,530 mi | −14 dB | — | [AB3PI decoded in Highland](../../_ref/satellite/Astra-6.3/rs44-remote-check.md#three-consecutive-ft4-slots) |
| NF3R | FN20 | 1,450 mi | +22 dB | — | [FT4 reply](../../_ref/satellite/Astra-6.3/rs44-morning-pass.md#evidence-for-both-directions) |

The [first pass recording log](../../_ref/satellite/Astra-6.3/measurements/rs44-20261222-am/cedar-ft4.csv)
contains the FN20 and FN22 locators at 13:57:52.5 UTC and both reports
at 13:59:07.5. Highland recorded `N2YZH AB3PI R-11` at 14:00:00.
The −14 dB shown there is the level of that recording. The −11 in
the transmitted message described N2YZH as heard in Cedar Park.

For the [second pass](../../_ref/satellite/Astra-6.3/measurements/dec22-second-pass/received.csv),
repeated copies of the same report count once. KJ5PKU appears once
with both kinds of evidence. The two public spots match
[transmission slots](../../_ref/satellite/Astra-6.3/measurements/dec22-second-pass/transmit.csv)
at 15:46:45 and 15:51:00 UTC. The spot records have no satellite
identifier, so the attribution also relies on the transmit log.
A [four-hour PSK Reporter query](https://retrieve.pskreporter.info/query?senderCallsign=AB3PI&flowStartSeconds=-14400&rronly=1&noactive=1&nolocator=1&rptlimit=500)
at 16:46:04 UTC returned the same two spots and no others
(`lastSequenceNumber=76224250706`, `maxFlowStartSeconds=1797957961`).
The query link uses a rolling time window.

The [New Mexico recording](../../_ref/satellite/Astra-6.3/measurements/dec22-second-pass/kd5oh/README.md)
captured replies addressed to AB3PI but provided no independent decode
of AB3PI itself. No line is drawn to that receiver. No JO-97 or TO-108
uplink reception was confirmed in the retained observations.

## Positions and reproduction

The endpoints use the [station positions](../../_ref/satellite/Astra-6.3/calculations/rs44-morning.cpp)
for Cedar Park and Highland. The other points use centers of reported
Maidenhead areas. A four-character locator spans 2° of longitude by 1°
of latitude. Six characters narrow that to 5′ by 2.5′. The map uses
the more precise DM61vs spot for KJ5PKU. Distances are great-circle
estimates rounded to the nearest ten miles. They are not satellite
slant ranges. The projection is spherical Albers equal-area with
standard parallels at 29.5° and 45.5° N and central meridian 96° W.

The images are self-contained. The [figure script](ft4-reception-map.py)
reads local files only. For a fresh rendering, supply the two original
public-domain [Natural Earth](https://www.naturalearthdata.com/about/terms-of-use/)
1:50m GeoJSON files from release v5.1.2, [states and provinces](https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/ne_50m_admin_1_states_provinces_lakes.geojson)
and [countries](https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/ne_50m_admin_0_countries_lakes.geojson).
The script checks both input hashes. It redraws state boundaries
and routes from the retained observations using Python 3.11 or later.
From this directory, with those files in `$NE`, Noto Sans, librsvg's
GdkPixbuf loader and ImageMagick available, run

```sh
python3 ft4-reception-map.py \
  "$NE/ne_50m_admin_1_states_provinces_lakes.geojson" \
  "$NE/ne_50m_admin_0_countries_lakes.geojson"
gdk-pixbuf-thumbnailer -s 2400 ft4-reception-map.svg /tmp/ft4-render.png
magick /tmp/ft4-render.png -strip -define png:exclude-chunk=time ft4-reception-map.png
```
