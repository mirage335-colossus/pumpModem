# Voice and spectrum observations at Cedar Park

The control operator reported the following during and immediately after
the 2 January 2027 UTC ISS FM pass. The observations concern the local
IC-7100 with omnidirectional vertical antennas. The station was simplex.

* The receive spectrum showed a steady tone. The FM demodulator occasionally
  opened on a quiet channel, with very rare voice messages. The operator
  would have aborted the test had traffic become continuous without breaks.
* Voice traffic increased after the Matrix FSK word but remained sparse.
  The operator heard no complaints of perceived interference. That observation
  cannot establish whether another signal was present at the repeater input
  or whether any listener experienced interference.
* The operator heard ISS FM voice at some elevations above about 17°.
  On descent, voice became almost entirely static shortly before the
  elevation reached 10°. The gaps between voice transmissions prevent a
  reliable acquisition or loss threshold. A silent interval is ambiguous
  when nobody may have been transmitting.

For time orientation, the [fresh Cedar Park prediction](../geometry/fresh.csv)
places the descending 17° crossing between 04:34:55 and 04:34:56 UTC and
the descending 10° crossing between 04:35:57 and 04:35:58 UTC. These are
model brackets at the nominal location. No timestamped local voice audio
or meter sample ties a particular utterance to either crossing. Record pass
and Log TX were off in the [armed instance](armed.png). The [post-word IF
estimate](post-16.png) of −1078.125 Hz relative to the search center is a
receiver tracking observation. It cannot identify the steady tone or set a
common frequency correction for other receivers.

The [North Texas carrier survey](../carrier/README.md) is independent of
the operator's observations. Its moving peak continued intermittently
outside the DATA window. Do not use a carrier alone to identify the transmitting
station, infer how many other people were active or count a decoded message.
Sparse FM voice reception on this path establishes no general link margin
for the positive sideband that carries Matrix data.
