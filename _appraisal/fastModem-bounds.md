
# New Rules

Fast Modem needs some new rules.

- Fast Modem synchronizes by minimizing Inter-Symbol-Interference in real-time, and is not intended to work in situations where the constellation plot blurs into outright noise. It is only through error correcting code that the constellation plot getting close to blurring into outright noise may be tolerated, and then still not to the point of constellation plot lock being lost. Transmissions should not be made for such low expected SNR, etc, Fast Modem algorithms should not be tested for such scenarios, and Fast Modem code implementing such capability should be removed.
  - Before data is received, during the preamble, the synchronization to minimize Inter-Symbol-Interference should be established. If lock is outright lost, it is expected data will just be lost until lock is regained, with the error-correction layers repairing the received data within their capacity to do so.

- Fast Modem is not for weak-signal use. Fast Modem must always use bounded acqusition and tracking for synchronization, as was the case prior to d6921a513b1e96d5fc8003f3e7f4366490c6e7a9 , not historical search.

- An expected SNR below which, and/or baud rate above which, at zero spread, etc, coherent reception of a QAM or phase shift tone, would be theoretically possible, is off-limits, should be calculated as a theoretical limit, and prevented from transmitting, testing, etc. Testing close to this theoretical limit is also not expected to pass, and implementation or computationally intensive processing should not be added to get such situations to pass testing.

- Any acquisition search and equalizer for fading, delay spread, and Doppler, etc, must use synchronization, not historical search. Fast Modem is to refine with received transmit energy over reasonably short amounts of time (ie. less than 40seconds), not computation.

- Although attempting or testing symbol rate or FSK spacing, etc, narrower than spread, etc, is off-limits, an expected SNR for which a non-diffuse specular path could not be received coherently, is also off-limits as weak-signal. FSK for Fast Modem is there only to help mitigate diffuse paths which could otherwise still be received coherently.


- There will never again be multiple Fast Modem transmission formats. There is one transmitter and one receiver path to maintain, the latest. Backwards compatbility is not useful and should not be in the code. All receiver configurations should use the same code path, with only differences in the configuration, etc.


- In all cases, at least 3seconds must be transmitted to ensure initialization of AGC, synchronization, etc. Whatever transmitter/receiver radio, audio, etc, hardware, may be used, cannot be known at the time the source code is written, and the extra transmit time could greatly help reduce attempts to use computationally expensive search.

- In all cases other than the short-message variant of the Speakers / mic channel profile, at least 20seconds is transmitted before data.

- In all cases in which the dropdown for expected spread, etc (eg. frequency selective amplitude modulation) is set to anything other than none, 0, etc - if deleterious conditions are expected - then:
  - At least 40seconds must be transmitted before data.
  - Either a QAM constellation meeting these rules or an FSK constellation meeting these rules must be used.
  - QAM rate must be at least 2x slower than the delay spread.
  - QAM rate must be 5x faster than the doppler spread.
  - If these QAM rate limits cannot both easily be satisfied than an FSK constellation must be used.
  - FSK rate must be no higher than 31.25Hz .
  - FSK rate must be slower than the expected delay spread.
  - FSK tone spacing must be greater than the expected doppler spread in Hz.

- OFDM, if used, must have carrier spacing more than expected doppler spread, and OFDM subcarrier constellations must follow the symbol rate and constellation rules.


- Some noise may be transmitted after data transmission finishes, to prevent echoes from being misinterpreted as additional symbols at lower amplitude. This does not necessarily count against the 10second limit for the short-message Speakers / mic use case, and may be made longer, as long as the receiver time to present a completely received message is not extended. The 10second limit for short message reception is a conveninence so the user may receive clipboard content quickly, extra transmit time after the receiver will have finished is irrelevant. Also, the 10second limit does not apply to all configurations, only to the default configuration for the short-message Speakers / mic channel profile, and only if feasible. This 10second limit also does not apply except as an aspirational goal that some such capability be achieved for the wireless acoustic use case.



# Advice

## Dropdowns for Spread Expectations and Spread Simulation

For transmission and reception configuration, the dropdowns for Doppler/delay spread and Frequency-Selective-Amplitude-Modulation, configure expectations. Modulation symbol rate and constellation must be chosen to reasonably assure accommodation, as per the rules.

For live testing with a loopback cable and mamually run GUI simulation, in addition to defining the transmitter and receiver modulation rate and constellation, these dropdowns enable modulation, which while possibly not accurately totally diffuse, nevertheless should do somewhat equivalently bad things to simulated communications, etc, which are not properly configured to expect the specified amount of deleterious conditions.


The Doppler/delay spread dropdown configures the limitations on the symbol rate and constellation and in GUI simulation applies some corresponding amount of adverse modulation. This does not necessarily imply Frequency-Selective-Amplitude-Modulation, which is a completely separate adverse conditions testing feature.

Frequency-Selective-Amplitude-Modulation applies specific adverse modulation possibly differently and possibly in different amounts to different carriers used by receivers jointly receiving multiple carriers, and/or to different portions of the frequency band used by a constellation. This is a manually used testing feature to determine how well a receiver tolerates adverse modulation of some part of the bandwidth used. The Doppler/delay spread dropdown does not necessarily imply this separate Frequency-Selective-Amplitude-Modulation.


The amounts of Doppler/delay spread configured by the dropdown are intended to represent researched realistic examples (eg. HF Worst having 30Hz doppler 7ms delay). The adverse modualation applied during GUI testing is not necessarily realistic.



## Challenging Conditions

Fast Modem is intended to provide near-maximum bitrates under good conditions, high transmit power, etc.

Fast Modem is not intended for weak-signal purposes.

Testing should assume worst-case diffuse spread, etc.

Tricks to get past non-diffuse spread should not be implemented for Fast Modem.

If a combination of SNR, diffuse spread, oscillator drift, shift frequency, baud rate, and bit rate, is not reliably usable with the simple Inter-Symbol-Interference minimization servo loop lock - if this does not lock within the preamble and does not stay locked enough to reliably receive at least several minutes of transmitted data with a better than 90% successful whole message/file receive probability - that configuration should be regarded as unsupported, removed from automatic testing, disabled in the GUI, etc.


Just because the model used for doppler/delay spread simulation, frequency selective amplitude modulation, etc, can be overcome does not mean such tricks realistically will actually work.

Excepting that tone adding may be attempted for real reception in case of less than worst-case diffuse spread, an algorithm which is not obviously designed to work according to known principles appropriate for the worst-case diffuse spread, or which only passes testing, simulation, etc, without diffuse spread, is considered a failure.

Such an algorithm, along with testing for it, should be removed.

A receiver which happens to sometimes work under worse deleterious conditions than expected due to coherent tone adding may be useful to keep communications working under worsening situations.

Getting a little more bitrate by a workaround to some particular less than diffuse narrow case of spread, is not useful.


## Intensive FFT

Intensive FFT should be avoided. This advice has been suggested in that context.

```
Estimate symbol timing and carrier offset incrementally from the known preamble. Verify lock in a small, explicitly capped neighborhood. After lock, score the scheduled symbols and update the clock with local early–late feedback from known sync or reliable transitions. Hold the clock estimate when timing evidence is poor. On loss of lock, mark missed positions as erasures and reacquire only from incoming sync. Set limits on acquisition work, worst receiver-call stall, input backlog, and peak workspace, including when acquisition fails.
```



# Improvements

Also, Fast Modem may need some improvement, particularly at lower SNR, but not weak-signal conditions which are off limits.

- Although totally diffuse spread is assumed and forced for the constellation choice, FSK may attempt to coherently add a tone to the previous tone state.



