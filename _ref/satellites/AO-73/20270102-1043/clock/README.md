# AO-73 station time checks, 2 January 2027 UTC

The host reported NTP active and synchronized before and immediately after
the scheduled audio. Across the nine independent preflight samples, public
servers led the host by 6.579–18.688 ms. The three samples at
10:56:14.930–10:56:15.114 UTC gave +17.197 ms for Google, +9.074 ms for
Cloudflare and +11.976 ms for the pool. No manual clock or service change
was made for these observations.

* [Independent NTP measurements](ntp.tsv) used the existing
  [read-only client](../../../RS-44/20270102-0150/station/timecheck.py)
  at revision `3e9cf724`. The four-timestamp estimate is server minus
  host. Each timestamp is the host's receipt time. The client checks
  packet mode, stratum, leap state and the echoed request timestamp.
  Provider names are retained and network addresses omitted.
* [Host synchronization readouts](timesync.tsv) retain selected fields
  from `timedatectl` and `timedatectl timesync-status`. Timestamps mark
  observation time. Repeated packet counts refer to the same poll.
  `NA` denotes a field absent from that readout. The initial −96.193 ms
  offset came with a 440.411 ms delay. The next two polls reported
  +25.976 and +12.054 ms. The final poll showed +21.507 ms.

The independent readings are consistent with a small clock offset.
Asymmetric paths can bias them by up to half the network round trip
before server and timestamp errors. The shortest final round trip was
30.900 ms, giving ±15.450 ms of possible path bias in that sample.
These are spot checks. They cannot rule out an intervening clock change,
establish an exact RF launch instant, or calibrate remote receiver clocks.
