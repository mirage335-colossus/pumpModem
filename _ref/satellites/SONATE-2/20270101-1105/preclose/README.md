# Round Rock station GUI before closure

The [operator window](station.png) showed Screensaver at 05:50:08 CST
on 1 January 2027 (11:50:08 UTC). The status indicated map-only operation
with no audio or radio control. The [process and service record](session.txt)
identifies the original garage instance by window owner, service and running
executable hash. The hash matches the [station build](../../../../../docs/validation.md#sonate-2-rapid-fields-and-reply-forecasts).
The executable had been replaced on disk since launch. The live station
and the later replay used different binaries with the same Rapid receiver.

The station had no open pass files. The service journal contained only
its launch. No radio or GUI controls were used to preserve the station.
The map does not show the last Satellite tab, Inbox or draft. The
[earlier armed view](../station/armed.png) records the approved schedule.

## Receiver evidence

All [six original files](original-files.tsv) still matched the archived
station data byte for byte. Both [capture checks](capture-checks.tsv)
account for every audio block and event sequence number, with contiguous
sample offsets, exact byte lengths and completed journals. The 63 internal
discontinuities in the main FM-D recording remain in the original index.

The [live decisions](live-decisions.tsv) extract the 401 detector rows
from the [main journal](../station/pass-1798801510807815-0/events.log)
and the [passive tail](../station/pass-1798801897954974-1/events.log).
Each row keeps the original sequence and logged UTC, the scheduled UTC
and the detector values. Main slots count from 1. A dash denotes the
separate tail. Position −1 denotes a quiet control. None was strong.

* The main receiver logged 256 Rapid lane decisions across all 64 active
  fields and 124 across 31 quiet keys. The one planned quiet interval
  without decisions was the key at 11:10:22 UTC (slot 78). Its
  [audio index](../station/pass-1798801510807815-0/capture.tsv) includes
  sequences 9238–9437. No active transmission was missed there.
* The passive IF recording adds 21 rows across Sensitive, Balanced and
  Rapid. It has no verified page. These observations remain separate
  from the web-radio evidence.

The [paced FM-D repeat](../replay/monitor-repeat.log) used the regenerated
Alamogordo input in a separate test process. It delivered at 266.56 seconds
of audio and consumed all 18,432,000 samples. That result belongs to
[recording replay](../replay/README.md), never to the local live Inbox.
