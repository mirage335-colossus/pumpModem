# Public FT4 reception evidence, 22 December 2026 UTC

A separate observer retrieved this row at 15:48:04 UTC from the
[PSK Reporter sender query](https://retrieve.pskreporter.info/query?senderCallsign=AB3PI&flowStartSeconds=-3600&rronly=1&noactive=1&nolocator=1&rptlimit=500).
The query is a rolling hour. Its current response will change. The server
reported `lastSequenceNumber=76222332314` and
`maxFlowStartSeconds=1797954482` (15:48:02 UTC).

```xml
<receptionReport receiverCallsign="KJ5PKU" receiverLocator="DM61vs" senderCallsign="AB3PI" senderLocator="EM10" frequency="145989332" flowStartSeconds="1797954405" mode="FT4" isSender="1" receiverDXCC="United States" receiverDXCCCode="K" sNR="-4" />
```

The epoch is the 15:46:45 slot of [the sender's log](transmit.csv).
KJ5PKU's −4 dB matches the [over-the-air reply](kd5oh/README.md).
These observations corroborate one reporting station. They do not give
two independent RF measurements of AB3PI. The record has no satellite
identifier, decoded message text or verified receiving dial. Its reported
145.989332 MHz lies in the uplink band. Treat it as station metadata,
not as a measurement of the 435 MHz return or a Doppler residual.

## A second receiver

At 15:53:19 UTC the query still showed only KJ5PKU. A repeat at
16:00:46 UTC showed the original report and this additional observation
from KT8O. The final sequence number was 76222788747 and the watermark
was 1797955246. The two queries bracket the first **observed publication**
of this record. The slot itself was 15:51:00 UTC.

```xml
<receptionReport receiverCallsign="KT8O" receiverLocator="EN71jf" senderCallsign="AB3PI" senderLocator="EM10" frequency="145990693" flowStartSeconds="1797954660" mode="FT4" isSender="1" receiverDXCC="United States" receiverDXCCCode="K" sNR="-13" />
```

The sender addressed N2YZH at a 10 W radio setting in this slot.
KT8O reported the transmission as a third-party listener. No directed
reply from KT8O was required. The same uplink-band caveat applies. A
two-minute report deadline would have missed this positive observation.

The 16:06:14 UTC check returned the same two reports with region
labels now populated. Its watermark was 1797955574 and its last
sequence number 76222972127. No JO-97 reception was evident in these
queries. This describes what the public feed returned by that time.
