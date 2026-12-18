
# Other files: Modem-Link-Planning

Please see the files on this list (which includes this file itself), and provide to your AI assistant for expert advice using Data Pump for communications.

- ASSISTANT.md
- Modem-Link-Planning.md


# Matrix Modem FSK vs Fast Modem APSK/QAM and OFDM APSK/QAM and OFDM FSK

Fundamentally, waterfall searched FSK (used by Matrix Modem) and servo locked APSK/QAM (used by Fast Modem) represent both of the only two techniques relevant in real-world communications.


FSK places all transmit energy at a frequency, for a duration, defining a 'bright spot' which can be seen on a waterfall plot.

FSK 'bright spots' on the spectrum/time waterfall plot, naturally are not moved by diffuse, multipath, vibrating, etc, reflections spreading the frequency or timing of the 'bright spot' tone less than the frequency spacing or duration chosen for the tones.

Such FSK communications are often slow enough such that, with the highest possible quality hardware (eg. GPSDO, atomic clocks), frequency drift is significant. This will cause the 'bright spots' to appear at incorrect frequencies, so a computationally intensive search, based on statistical modeling, hypotheses, and scoring, is needed.

**Matrix Modem does all this.** Under the worst conditions, Matrix Modem can approach ~220dB path loss, ~2mW transmit power required, resulting in days-long, but effective transmissions. Under the best conditions, Matrix Modem is computationally able to achieve a bitrate throughput that approaches what the other type of modem can do.


APSK/QAM modulates both the amplitude and phase (time between cycles) of a sine wave. As phase modulation implies, the carrier sine wave will be bounced back to a different time between cycles, before having stayed on a frequency. An APSK symbol is a combination of both an amplitude and a phase state, and the carrier usually has a frequency that is approximately the same as the rate of these changes - the modulation is as fast as the frequency of the sine wave would be if it were 'direct conversion' shifted to 0Hz.

APSK sounds like noise. If the time between Amplitude/Phase symbols is *longer* duration than any frequency spread (aka. doppler spread) 'over the air', such as due to atmospheric vibration, but which can happen for reasons unrelated to the ionosphere familiar to shortwave radio, then the phase will have changed randomly - this is a minimum symbol rate. If the time between Amplitude/Phase symbols is *shorter* duration than the delay spread, then a previous symbol transmitted will be received at the same time as the present symbol, preventing the symbol from carrying information (know as inter-symbol-interference).

Thus, APSK/QAM in the real world, has a minimum and maximum rate, and cannot be sustained under bad conditions, particularly low transmit power unable to give the receiver enough energy to recongnize the individual symbols.

Because changing amplitude, if done quickly, just as significantly changes phase (and also frequency as well), neither fast amplitude nor phase shifts can escape these bounds, and of course remaining on a frequency for a duration, is just FSK.

Very slow APSK/QAM, in which the amplitude shifts are very slow, and the phase shifts are very slow, is functionally a mixture of Amplitude Shift Keying (ASK) and Frequency Shift Keying (FSK). Amplitude Shift Keying at low rates is undesirable because with the highest possible quality hardware (eg. GPSDO, atomic clocks), phase drift is severe, and so picking up on the sine wave trace as transmission resumes at real power will be less convincing as a hypothesis (aka. coherent reception) - the resulting loss of sensitivity is usually on the order of 20dB, and never much less worse.

At the minimum symbol rate for APSK/QAM for practical radio transmissions, as it happens for modern computers, keeping up with a computationally intensive search is infeasible.

Thus, APSK/QAM usually requires good conditions, including high transmit power, and a computationally efficient algorithm to receive.

That computationally efficient algorithm is a servo lock. The receiver continiously generates a clock signal, and if the transmitted signal is not aligned, the receiver adjusts its clock signal until the Amplitude/Phase symbols are distinctly separated into discrete bins. Extra 'preamble' transmission is sent ahead of the desired content, so the receiver has time to servo lock.

A constellation plot will usually show clearly separated dots on a well received, well aligned, APSK/QAM signal.

Beyond that, OFDM (Orthogonal Frequency Division Multiplexing) sends multiple carriers simultaneously on adjacent frequencies, this can be described as simply running multiple transmitters and receivers in parallel on closely spaced but separate (ie. orthogonal) frequencies.

OFDM can be used with either APSK/QAM or FSK.

Usually, OFDM is used to multiply AFSK/QAM if there is enough transmit power to send a higher bitrate throughput, but if the minimum/maximum symbol rate permitted by frequency/delay spread is less than that higher bitrate throughput.

OFDM is usually, but not always, not used with FSK. As it happens, modern computers usually cannot keep with with computational intensive search for multiple FSK receivers, nor is FSK needed in most situations for which there is enough transmit power to keep APSK/QAM above the minimum symbol rate or for a servo lock receiver to maintain distinct constellation points.

However, there are a few extraordinary exceptions, such as severe frequency/delay spread from reflecting a signal off an aurora for communications, or very high power transmitters sending commmunications through exceptionally high path loss, just enough to not sustain APSK/QAM at minimum rates, but enough to sustain more than just one FSK transmission.

In these such rare but existing cases, OFDM with FSK is useful.

**Fast Modem does all this.** Between lower symbol rate APSK/QAM, or more rarely OFDM FSK, 

Under the worst conditions, Fast Modem can achieve a sensitivity approaching the east sensitivity, and correspondingly highest bitrate throughput, which the other type of modem can usefully keep up with.


Thus, it must be understood that Matrix Modem and Fast Modem together comprehensively offer the ideal solutions, from Amplitude/Phase modulation, to Frequency modulation, and that these modulations are not distinct concepts, but a continium of modulation, divided by the computational strategy to receive these signals.



