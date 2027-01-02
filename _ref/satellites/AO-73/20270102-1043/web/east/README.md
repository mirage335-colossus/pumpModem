# Eastern web receivers for the AO-73 experiment

All times are UTC on 2 January 2027. The fixed OpenWebRX USB dial was
145.947 MHz. The nominal 145.958 MHz downlink falls at 11 kHz in the audio.
The client requested 90–23,000 Hz, 48,000 samples/s mono and a −150 dB
squelch threshold. The dial stayed fixed during recording. The audio was
retained without normalization, padding or resampling. This is receiver audio after filtering and gain control.
Receiver clocks, antenna gain and passband response were uncalibrated.

The [Wellsburg receiver](https://laurelnhardy.ddns.net:8073/) was occupied
at the first attempt. It reported only this client at 10:50:16.135 and
explicitly allowed recording. The VHF-UHF hardware reported a 145 MHz
center and 2 MHz sampling. The tuning and recording events are in
[WVC.log](WVC.log), with the unrelated profile list omitted. The station's
[public settings](site-WV.json) identify the site and radio version.

AO-73 peaked at approximately 20.02° over Wellsburg at 10:50:27, before
transmission. At the GUI playback start the satellite was descending through
about 18°. The predicted elevation fell below 10° just after 10:53:17 and
reached the horizon at 10:55:47, about 28 seconds before the end of playback.
These are geometric predictions at one-second resolution from the FUNCUBE-1
orbit elements with epoch 2027-01-01T21:31:48.912096Z. Trees, terrain and
radio conditions could further shorten the useful interval. Packet coverage
of the entire word does not establish radio coverage or successful decoding.

The [Wellsburg audio](AO73-20270102-WVC-1.adpcm) and its [packet map](AO73-20270102-WVC-1.tsv)
span 10:50:18.543–10:57:24.999. The 10,819 packets contain 10,319,274
bytes. All complete ADPCM reset headers, dial entries and byte cursors
were checked. The longest gap between packet receipts during playback was
247 ms. At 10:57:25 the client requested the previous profile while alone,
then terminated its WebSocket. The closing code 1006 followed the scheduled
end and the final payload count. The server's restoration was not verified.

## Reading the data

The capture used the [JO-97 OpenWebRX client](../../../../JO-97/20270102-0340/web/east/capture.cjs)
adapted to the above frequency and pass times, with PCM also permitted if
offered. Only the packet type byte was stripped from each audio packet.
The original ADPCM payload keeps its reset headers. Each headerless companion
TSV row gives the capture host's packet receipt time in Unix milliseconds,
the cumulative byte cursor and the dial in Hz. Receipt time is subject to
network and receiver delay.

[The inventory](packets.tsv) uses the [JO-97 packet accounting method](../../../../JO-97/20270102-0340/web/inventory.py)
with the AO-73 dial and the GUI playback interval 10:51:28.128–10:56:14.848.
The arrival gaps are measured across the full stream and across consecutive
receipts straddling or inside that interval. A dash denotes incomplete time
coverage. The estimated origin is the first percentile of arrival time minus
represented audio duration, with the 99th minus first percentile spread.
Neither jitter nor encoded duration alone identifies dropped radio samples.
Verify all retained files from this directory with `sha256sum -c SHA256SUMS`.

## Coverage limits at the other sites

[Original attempt events](attempts.log) keep the initial client counts,
center frequencies, attribution, outcomes and subsequent availability checks.
OpenWebRX client counts in the connection logs include this receiver.
The separate `users=` lines give server-wide public metrics at the indicated
times. The Wellsburg count during recording includes the capture itself.
The Wellsburg metrics endpoint sometimes closed TLS without a close alert.
The valid user counts it returned are preserved alongside those errors.
The audio stream used a separate WebSocket.

* DeWitt, Iowa, Washington, Indiana and Naples, Florida reported listeners
  and were tuned to other bands at the initial connection. Later checks
  never established that these sites were idle. No audio was saved there.
* Lynchburg, Virginia failed five WebSocket handshakes with HTTP 502.
  The public status check at 10:52:52 also returned 502.
* The 304.hopto.org Ohio receiver's standard 2 m profile (144.174 MHz
  center and 2.048 MHz sample rate) ended at 145.198 MHz. Its APRS
  profile ended at 145.590 MHz. Both missed the target.
* The Highland, New York site was in use on a 137 MHz profile and was
  predicted to drop below 10° before playback began.

These are limits on the evidence available from those locations. They do
not measure the satellite's signal strength.
