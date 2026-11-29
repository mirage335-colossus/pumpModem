
# New Rules

Fast Modem needs some new rules.

- Fast Modem synchronizes by minimizing Inter-Symbol-Interference in real-time, and is not intended to work in situations where the constellation plot blurs into outright noise. Transmissions should not be made for such low expected SNR, etc, Fast Modem algorithms should not be tested for such scenarios, and Fast Modem code implementing such capability should be removed.
  - Before data is received, during the preamble, the synchronization to minimize Inter-Symbol-Interference should be established. If lock is outright lost, it is expected data will just be lost until lock is regained, with the error-correction layers repairing the received data within their capacity to do so.

- Fast Modem is not for weak-signal use. Fast Modem uses bounded acqusition and tracking for synchronization, as was the case prior to d6921a513b1e96d5fc8003f3e7f4366490c6e7a9 , not historical search.

- An expected SNR and/or baud rate, below which, at zero spread, etc, coherent reception of a QAM or phase shift tone, would be theoretically possible, is off-limits, should be calculated as a theoretical limit, and prevented from transmitting, testing, etc. Testing close to this theoretical limit is also not expected to pass, and implementation or computationally intensive processing should not be added to get such situations to pass testing.

- Any acquisition search and equalizer for fading, delay spread, and Doppler, etc, must use synchronization, not historical search. Fast Modem is to refine with received transmit energy over reasonably short amounts of time (ie. less than 40seconds), not computation.

- Although attempting or testing FSK rate or spacing, etc, narrower than spread, etc, is off-limits, an expected SNR for which a non-diffuse specular path could not be received coherently, is also off-limits as weak-signal. FSK for Fast Modem is there only to help mitigate diffuse paths which could be received coherently.


- There will never again be multiple Fast Modem transmission formats. There is one transmitter and one receiver path to maintain, the latest. Backwards compatbility is not useful and should not be in the code. All receiver configurations should use the same code path, with only differences in the configuration, etc.


- In all cases, at least 3seconds must be transmitted to ensure initialization of AGC, synchronization, etc. Whatever transmitter/receiver radio, audio, etc, hardware, may be used, cannot be known at the time the source code is written, and the extra transmit time could greatly help reduce attempts to use computationally expensive search.

- In all cases other than the short-message variant of the Speakers / mic channel profile, at least 20seconds is transmitted before data.

- In all cases in which the dropdown for expected spread, etc (eg. frequency selective amplitude modulation) is set to anything other than none, 0, etc - if deleterious conditions are expected - then:
  - At least 40seconds must be transmitted before data.
  - FSK constellation must be used.
  - Rate must be no higher than 31.25Hz .
  - Rate must be much slower than the expected delay spread.
  - FSK tone spacing must be much greater than the expected doppler spread in Hz.



# Advice

Intensive FFT should be avoided. This advice has been suggested in that context.

```
Estimate symbol timing and carrier offset incrementally from the known preamble. Verify lock in a small, explicitly capped neighborhood. After lock, score the scheduled symbols and update the clock with local early–late feedback from known sync or reliable transitions. Hold the clock estimate when timing evidence is poor. On loss of lock, mark missed positions as erasures and reacquire only from incoming sync. Set limits on acquisition work, worst receiver-call stall, input backlog, and peak workspace, including when acquisition fails.
```



# Improvements

Also, Fast Modem may need some improvement, particularly at lower SNR, but not weak-signal conditions which are off limits.

- Although totally diffuse spread is assumed and forced for the constellation choice, FSK may attempt to coherently add a tone to the previous tone state.



