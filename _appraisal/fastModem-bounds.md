
Fast Modem is mostly intended to achieve a large fraction of or even outright close to the Shannon limit for bitrate, with the exception being some support for FSK constellations otherwise under mechanisms used for high bitrate.

Servo lock is used.

This is in contrast to slow low transmit power FSK modems which simply guarantee every symbol has an inherent probability of distinguishability from the noise floor, for which only if a cooperative CDMA layer was added and applied by multiple users would the Shannon limit possibly be approached.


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
  - At least 40seconds must be transmitted before data. The compact long-delay OFDM opening on Speakers / mic (short) is the exception for the requested approximately 10-second Acoustic worst message. It transmits at least 3 seconds before DATA, including the independently verified encrypted nonce tiles. Both acoustic profiles retain the full declared delay and Doppler checks.
  - Only QAM constellation meeting these rules or FSK constellations meeting these rules may be used.
  - QAM rate must be at least 2x slower than the delay spread.
  - QAM rate must be 5x faster than the doppler spread.
  - If these QAM rate limits cannot both easily be satisfied than an FSK constellation must be used.
  - FSK rate must be no higher than 31.25Hz .
  - FSK rate must be slower than the expected delay spread.
  - FSK tone spacing must be greater than the expected doppler spread in Hz.
  - QAM should be preferred for higher bitrate throughput if within these rules and is shown better by testing.

- OFDM, if used, must have carrier spacing more than expected doppler spread, and OFDM subcarrier constellations must follow the symbol rate and constellation rules.


- Some noise may be transmitted after data transmission finishes, to prevent echoes from being misinterpreted as additional symbols at lower amplitude. This does not necessarily count against the 10second limit for the short-message Speakers / mic use case, and may be made longer, as long as the receiver time to present a completely received message is not extended. The 10second limit for short message reception is a conveninence so the user may receive clipboard content quickly, extra transmit time after the receiver will have finished is irrelevant. Also, the 10second limit does not apply to all configurations, only to the default configuration for the short-message Speakers / mic channel profile, and only if feasible. This 10second limit also does not apply except as an aspirational goal that some such capability be achieved for the wireless acoustic use case.



## New Rules for Encryption

- Pure ciphertext and constellation symbols only (eg. no pilots for timing markers, no noise for preamble/terminator, etc - pure ciphertext cryptographically random valid constellation symbols only) if pure ciphertext keystream is not forced disabled (including AMATEUR zeros as key if used for encryption, AMATEUR authentication only keyfile, etc) . 

- Because Fast Modem has no weak-signal purpose, the relatively few bits needed for an effective initialization vector may included at appropriate intervals in the preamble, etc.

- For Fast Mode, due to the likelihood of transferring large files, watermarking and plaintext malleability must be prevented to the extent possible. Third-parties must not be able to insert non-randomized plaintext, as it is undesirable to have the Data Pump software unnecessarily processing third-party plaintext content (which may be malware, etc) even if authentication will prevent users from saving files, etc, doing more complex processing with other software, etc. This creates some possible concerns around CBC mode, but CBC may still be used if that is the most practical option.

- Fast Mode may use a system clock derived AES-256 keystrem, synchronizable with the constellation decoder servo mechanism, for encryption of relied on for the outer non-data symbols (eg. preamble marker, terminator marker, frame marker, timing marker, error correcting code, etc). Bidirectional negotiation except by manually sent operator messages, requires processing that is not allowed for Data Pump. Simultaneous transmission of large files using the same key is avoided by operator discipline, and such key reuse consequentially affecting only the outer non-data symbols is inconsequential.

- Fast Mode must use AES-256 + Serpent cascade, with the usual attempt to actually get 512bits of entropy, for encryption of the data symbols, and that confidentiality encryption should be in addition to the outer keystream encryption. This confidentiality encryption, for Fast Modem, should not use a system clock derived keystream, but should use block cipher modes appropriately with initialization vectors, etc.


- Fast Modem must not allow copying large messages (eg. >128bytes) to clipboard, saving files, etc, unless non-AMATEUR encryption was used (eg. Robust Modem, Matrix Modem, etc), or unless at least non-AMATEUR cryptographic authentication was used (eg. Fast Modem with AMATEUR keyfile is permits, unencrypted does NOT). Malware is becoming vastly more aggressive, and no one should be opening publicly available files, etc, from anonymous or tamperable sources, least of all unauthenticated radio without the randomization of encryption.


- Authentication of a message / file is all or nothing. The error correction code is expected to repair lost transmitted data due to interference, including encrypted bit flips, etc. Separate authentication of smaller blocks just unnecessarily adds more bits to transmit, which should be avoided.


- There is exactly one and only one exception to the pure ciphertext rule. A checkbox 'Mark tape' next to the Tape time text field, may, ONLY if checked, transmit and receive, in plaintext, the Tape time timestamp. The purpose is to automatically receive messages and files from continiously playing back a magnetic tape audio recording into a Fast Modem receiver. Inputting the timestamp to begin reception by pasting into the editable Tape time GUI field must remain supported. This is the only case in which non-ciphertext transmission is at all permitted for Fast Modem. The default is not checked (not allowed).



### New Rules for Signing

Fast Modem AMATEUR signing keys should no longer use ECC, and symmetric, post-quantum asymmetric, and/or possibly RSA-4096, should be used instead. There are rumors of algebraic break or other imminent break against BQP, particularly ECC.

Signing keys must not use up or otherwise reduce entropy needed for Serpent.

Private keyfiles should include symmetric signing keys.

Private and public keyfiles should include signing keys for signatures using, SQIsign-I, SQIsign-V, Falcon-1024, ML-DSA-44, RSA-4096.

For smaller messages, up to 128bytes, symmetric signature alone may be transmitted, with the disadvantage that receivers without the private keys will be unable to authenticate and download or copy to clipboard, etc, larger files, messages.

For messages larger than 128bytes, SQIsign-I signature must always be transmitted.

For files, SQIsign-I signature must always be transmitted.

SQIsign-V signature should be transmitted, in addition to other signatures, if this does not increase transmit duration from transmit duration without signatures, by more than 10%.

Falcon-1024 signature should be transmitted, in addition to other signatures, if this does not increase transmit duration from transmit duration without signatures, by more than 10%.

ML-DSA-44 signature should be transmitted, in addition to other signatures, if this does not increase transmit duration from transmit duration without signatures, by more than 10%.

RSA-4096 signature should be transmitted, in addition to other signatures, if SQIsign-I, SQIsign-V, Falcon-1024, ML-DSA-44 signatures, would also have been transmitted, and if this does not increase transmit duration from transmit duration without signatures, by more than 10%.


Encrypted non-AMATEUR transmissions, which already require having the private key at both ends, may rely on the symmetric signature, and are excempt from transmitting the onerous asymmetric signatures in any case.


The receiver should also use these signatures if transmitted.


Keyfile generation should now also generate a '.pub' keyfile. Cryptoshredding is not needed, and this would only include signature verification authentication public keys.


Adding megabits of extra transfer to lower bitrate throughput profiles, etc, however, is absolutely not practical.

Given that Data Pump usually indeed assumes a closed group, usually replacing the asymmetric signature with a symmetric signature will be of little consequence.


These signing keyfile rules of course apply only to Fast Modem, and excepting the keyfile using a shared format, not necessarily other Data Pump modems, etc.



## New Rules for Channel profiles and Expected profiles


'Expected' profile dropdown options shall follow this format.

```
Manual
Auto: Tested 22dB SNR 17.5kHz bw
Auto: Baseline Generous 22dB SNR 17.5kHz bw
Auto: Generous -00%bw 20dB SNR 17.5kHz bw
Auto: Generous -20%bw 10dB SNR 17.5kHz bw
Auto: Generous -40%bw 0dB SNR 17.5kHz bw
Auto: Generous -40%bw -10dB SNR 17.5kHz bw
Auto: Generous -40%bw -20dB SNR 17.5kHz bw
Auto: Generous -40%bw -30dB SNR 17.5kHz bw
```

Generous includes baked in margins. The 'Tested Generous' Expected profile adds this baked in margin. Subsequent profiles add more margin.

As the name implies, ONLY the 'Tested' profile is actually tested.

As a strict rule, any implementation improvements to get a Generous profile working, must be made by improving the Tested profile, from which the Generous profile strictly may use only the same automatic calculation used by all other Generous profiles. The Generous profiles must strictly follow general principles extrapolating theoretical margins added from the tested profile.

The correct way to improve the implementation is to only tweak the implementation if the Tested profile itself fails, and otherwise strictly only adjust those automatic decision algorithms.



### Audio cable Specilizations

Improvements made to the Audio cable Channel profile may emphasize extreme fine tuning for very high bit rate. Such specializations may have such marginal benefits that these should not be backported to other Channel profiles, as the resulting software maintenance development could introduce more bugs, for negligible gains.

In particular, a non-QAM, non-FSK, arbitrary APSK constellation may be used to tweak around the finer difficulties with consumer audio DAC and ADC hardware, etc. QAM is much more proven, with a strong known theoretical basis for communications through diffuse spread, and the benefit of a more tightly optimized is usually a negligible (~1.56dB) throughput advantage, whereas other Channel profiles emphasize reliability, accepting modest throughput tradeoffs to get that reliability.

Explicitly, it is not appropriate to add this arbitrary Audio cable specialized APSK constellation as a dropdown option for other Channel profiles, etc, without extensive research and testing to definitely prove and demonstrate worthwhile benefit.



### Speakers / microphone and Speakers / microphone (short)

- Nominal frequency bandwidth should 500 Hz to 18 kHz .


Baked in Generous margin for Speakers / microphone (short) and Speakers / microphone channel profiles:

- 6dB + 1dB SNR marigin
- 20.6dB - 1dB Signal-to-Error-Ratio margin
- 20% Frequency Response Loss margin

Margin for losing part of the frequency bandwidth, is rounded up to the greater multiple of OFDM subcarriers, at least one, if OFDM is not forced disabled.

These margins are baked in to generous at the -00% profile. A -##%bw, or similar, designation, is additional margin on top of that.

Only Speakers / microphone (short) and Speakers / microphone channel profiles will have '-##%bw' and similar additional frequency response loss margin designations, as other Channel profiles (audio cable, IC-7100 SSB, IC-1700 FM) do not use mechanical acoustic speakers and will use something like just a baked in maybe 20% Frequency Response Loss margin which is already expected far beyond anything needed for those.



### Audio cable

The current Tested and Baseline Generous references are 70 dB over
350–17,800 Hz (17.45 kHz). Tested uses single-carrier 24-bit APSK and
rate-6/7 LDPC. The 22-bit QAM waveform remains available for manual use.
The CLI retains the previously qualified 65 dB
1,048,576-QAM waveform. The example below records the earlier 62 dB proposal.
See the [Audio cable operating settings](../docs/fast-snr-presets.md#audio-cable)
and [cable validation](../docs/validation.md#multi-density-cable-expected-profiles).

For Audio cable, something closer to this may be more appropriate.

Auto: Tested YYdB SNR XX.XkHz bw
Auto: Baseline Generous YYdB SNR XX.XkHz bw
Auto: Generous -00%bw 60dB SNR XX.XkHz bw
Auto: Generous -00%bw 50dB SNR XX.XkHz bw
Auto: Generous -00%bw 40dB SNR XX.XkHz bw
Auto: Generous -00%bw 20dB SNR XX.XkHz bw
Auto: Generous -00%bw 10dB SNR XX.XkHz bw
Auto: Generous -01%bw 0dB SNR XX.XkHz bw
Auto: Generous -01%bw -10dB SNR XX.XkHz bw
Auto: Generous -01%bw -20dB SNR XX.XkHz bw
Auto: Generous -01%bw -30dB SNR XX.XkHz bw

Baked in Generous margin (included in baseline, before any additional -##%bw):

- 2dB + 1dB SNR marigin
- Typical Plausible based on Measurements Signal-to-Error-Ratio margin
- 0% Frequency Response Loss margin



# IC-7100 SSB (2.4 kHz)

For SSB, something closer to this may be more appropriate.

Auto: Tested 62dB SNR 2.4kHz bw
Auto: Baseline Generous 62dB SNR 2.4kHz bw
Auto: Generous -00%bw 60dB SNR 2.4kHz bw
Auto: Generous -00%bw 50dB SNR 2.4kHz bw
Auto: Generous -00%bw 40dB SNR 2.4kHz bw
Auto: Generous -00%bw 30dB SNR 2.4kHz bw
Auto: Generous -00%bw 20dB SNR 2.4kHz bw
Auto: Generous -00%bw 10dB SNR 2.4kHz bw
Auto: Generous -05%bw 0dB SNR 2.4kHz bw
Auto: Generous -05%bw -10dB SNR 2.4kHz bw
Auto: Generous -05%bw -20dB SNR 2.4kHz bw
Auto: Generous -05%bw -30dB SNR 2.4kHz bw

Baked in Generous margin (included in baseline, before any additional -##%bw):

- 3dB + 1dB SNR marigin
- 50dB and 1dB additional (ie. 51dB) Signal-to-Error-Ratio margin
- 5% Frequency Response Loss margin

These are estimated expected reasonable link budgets for Fast Modem use over SSB in practical scenarios:

- 70dB SNR 2.4kHz bw (theoretical SSB line of sight VHF link budget)
- 40dB SNR 2.4kHz bw (IC-7100 FM mode transceiver audio hum typical)
- 20dB SNR 2.4kHz bw (HF 1.5kW Directional)



# IC-7100 FM (voice band)

For FM, something closer to this may be more appropriate.

Auto: Tested 62dB SNR 2.4kHz bw
Auto: Baseline Generous 62dB SNR 2.4kHz bw
Auto: Generous -00%bw 40dB SNR 2.4kHz bw
Auto: Generous -00%bw 30dB SNR 2.4kHz bw
Auto: Generous -00%bw 20dB SNR 2.4kHz bw
Auto: Generous -00%bw 10dB SNR 2.4kHz bw
Auto: Generous -01%bw 0dB SNR 2.4kHz bw
Auto: Generous -01%bw -10dB SNR 2.4kHz bw
Auto: Generous -01%bw -20dB SNR 2.4kHz bw
Auto: Generous -01%bw -30dB SNR 2.4kHz bw

Baked in Generous margin (included in baseline, before any additional -##%bw):

- 3dB + 1dB SNR marigin
- 50dB and 1dB additional (ie. 51dB) Signal-to-Error-Ratio margin
- 0.1% Frequency Response Loss margin



# Advice

## Testing Generalization for Spread, 90% Reliability Generally, etc

Please establish trends and sufficiently generous margins to communicate through all of the different spread options. Reliability for each configuration can be inferred by at least one successful test result from each dropdown option, and generalized principles of what works (eg. appropriate amounts of OFDM spacing, appropriate QAM symbol rate, for the amount of spread, etc).

Individual testing campaigns to establish 90% reliability for every configuration parameter should NOT be the development method.

Logically, theoretically, and experimentally, determine trend setting results, extrapolate appropriate automatic decisions, limits, etc, with reasonably generous margins, to achieve the 90% success rate across a range of options indirectly.


In addition to testing HF moderate and therabouts amount of spread, it may also be helpful to test the most extreme spread - aurora - sooner rather than later to determine appropriate scaling for such decisions as OFDM, symbol rate for QAM, etc.


Also beware the simulated spread the dropdown options provide for Live loopback testing may be unrealistic, the real-world case is usually the worst case of absolutely diffuse spread. Thus the automatic decisions chosen (eg. OFDM spacing, QAM symbol rate, but also other decisions) must directly accommodate the spread (eg. OFDM spacing much greater than the amount of doppler spread and able to accommodate the delay spread, QAM symbol rate not nearly too slow nor too fast, some small SNR margin not fixed to an arbitrary value but based on what testing, theory, simulation, etc, shows could be needed for a worse form of spread such as totally diffuse, etc).

The automatic configuration decision algorithms are there to help the user to declare their situation in terms of possible spread and SNR, set up a receiver, and 'fire and forget' on a transmitter with the same settings.


Instead of directly proving 90% reliability at exactly optimum settings, it may be better to achieve >90% reliability at some settings, <90% reliability at other settings, and extrapolate the correct settings across a range of configuration settings to approximately achieve the desired ~90% reliability across a range of configuration settings (eg. declared spread, etc).

Do good science, establishing a calculated basis for default, automatic, etc, configuration, with theoretically grounded margins, not just testing until it happens to work.



## Transmitter Compliance and Equalization

This arrangement is obviously unnecessarily fragile and unnecessarily transmits plaintext outside the outer encryption layer.

- Per the rules, transmitter must transmit only pure ciphertext.

- The line code is there to improve synchronization, distinguish markers from data, etc, not to strictly achieve outer DC balance which is reasonably sufficiently achieved by the cryptographic randomization. Thus, the line code can be under the outer keystream layer.

- Repeating the symbols transmitted is not non-reused pure ciphertext, and thus is not allowed.

- Only constellation symbols are allowed for transmission. 

- Echo measurement should not rely on transmission characteristics. For all configurations, etc, the receiver should use a general purpose equalizer and/or similarly appropriate layers, servo constellation locked to minimize inter-symbol-interference.



```Markdown
The 85ms echo guard? How does that work? Is that fragile?
```

```Markdown
The **85 ms echo guard** is a *cyclic prefix*. Before each OFDM block, the transmitter copies the block’s last 85.3 ms and plays that copy first. If an echo arrives late, the receiver can still pick a window in which the direct sound and its echoes all come from the **same block**. Each echo then mainly changes the strength and phase of each tone, which the receiver can estimate and correct. [OFDM cyclic-prefix explanation](https://web.stanford.edu/~dntse/papers/main.pdf#page=111)

**It’s robust against stationary echoes when the receiver places that window correctly.** The strongest arrival can itself be an echo, so the bulk **Room echo** mode puts the window about half a prefix before that arrival. Its supported bound is **40 ms of total delay spread**, measured from the earliest to the latest path. Even if the strongest arrival is at either end, that leaves about **2.7 ms** of worst-case timing clearance. [Fast Modem’s echo-window design](/home/user/___quick/p/_cur/dataPump/pumpModem/docs/fast-acoustic-ofdm.md)

The remaining weak spots are deep cancellations, reflections that change during a block, and significant reverberation beyond the guard. The live test completed with **20 ms of added echo**. With **40 ms added on top of the room’s existing reflections**, the receiver acquired the signal but failed to decode the opening frames. The practical distinction is that the **85 ms is the transmitted guard**, and the **40 ms bound includes the room’s own reflections**. [Room measurements and live tests](/home/user/___quick/p/_cur/dataPump/pumpModem/docs/validation.md#fast-acoustic-room-presets)
```

```Markdown
Per the rules, the transmitter is supposed to transmit pure ciphertext, not repeated symbols, plaintext, etc.

Does or can the receiver implement this as a servo constellation lock layer?
```

```Markdown
**Fast’s acoustic OFDM receiver already has a constellation servo, but it still relies on repetition sent by the transmitter.** Known pilots drive adjustments to timing, sample clock, phase, and gain. The transmitter separately copies 85.3 ms of waveform into each cyclic prefix and repeats the first two training blocks. Its pilot and marker sequences use a public AES keystream. The prefix copies ciphertext-derived audio, so it introduces no plaintext, but it does introduce deliberate on-air repetition. Under the rule you stated, the current waveform falls short. [Transmitter](/home/user/___quick/p/_cur/dataPump/pumpModem/src/fast/acoustic_ofdm.cpp:224) · [Receiver tracking](/home/user/___quick/p/_cur/dataPump/pumpModem/src/fast/acoustic_ofdm.cpp:513) · [Public reference generation](/home/user/___quick/p/_cur/dataPump/pumpModem/src/fast/sync_keystream.cpp:11)

**A receiver can use a servo to cancel echoes from a continuous ciphertext stream.** An adaptive equalizer can first look for the expected QAM constellation shape, then use reliable symbol decisions to reconstruct recently transmitted audio and subtract its predicted echoes. It can work entirely on ciphertext symbol decisions. The hard parts are acquiring lock and recovering it after a fade, because a wrong decision can feed back as a wrong echo estimate. [Research on blind equalization for OFDM without a cyclic prefix](https://search.ieice.org/bin/summary.php?abst=j&category=B&id=j102-b_8_624&lang=1&year=2019)

Removing the prefix would therefore require a **matched waveform and receiver change**. Without it, echoes can carry energy across block boundaries and mix OFDM tones. The current timing and phase servo cannot undo that mixing on its own. A prefix-free version would need an equalizer that handles overlapping blocks, and its room-delay tolerance would need to be measured again. [OFDM interference analysis](https://arxiv.org/abs/2012.04527)
```

```Markdown
Is there such an equalizer in the system? Does the transmitter otherwise violate the pure ciphertext rule?
```

```Markdown
### Equalizer

**Fast has a decision-feedback equalizer for some single-carrier cable modes. The acoustic OFDM path has no equalizer that can replace its cyclic prefix.** The cable equalizer uses recent symbol decisions to cancel trailing echoes. Ordinary single-carrier QAM also has an adaptive feedforward filter. Acoustic OFDM instead corrects each tone independently after the FFT, with pilots tracking timing, phase, and gain. That design relies on the prefix to keep echoes from mixing adjacent blocks. [Single-carrier equalizers](/home/user/___quick/p/_cur/dataPump/pumpModem/src/fast/modem.cpp:601) · [Acoustic OFDM equalization](/home/user/___quick/p/_cur/dataPump/pumpModem/src/fast/acoustic_ofdm.cpp:587)

### Pure ciphertext

**Yes. Beyond the cyclic prefix and repeated OFDM training block, the active waveform contains other deliberate structure.**

- **The line code repeats symbols inside DATA.** Even the default **Arbitrary** line code copies a masked QAM or FSK label into two positions, then transmits a modified copy in the third. This happens **after** the outer AES mask, so the repeated labels are observable on air. [Line encoder](/home/user/___quick/p/_cur/dataPump/pumpModem/src/fast/line_code.cpp:53)
- **Framing uses known symbols outside that mask.** QAM sends public training, pilots, and markers. FSK sends recurring public sync words and deliberate runs of the same tone. These are valid constellation symbols, but they are predictable. [QAM framing](/home/user/___quick/p/_cur/dataPump/pumpModem/src/fast/modem.cpp:301) · [FSK schedule](/home/user/___quick/p/_cur/dataPump/pumpModem/src/fast/fsk_schedule.cpp:156)

The payload distinction matters. **Private mode encrypts the source**, and the outer AES mask also covers the coded data, including FEC and codec fill, before line coding. The bootstrap uses a public mask, and the AMATEUR modes use publicly reversible scrambling. AMATEUR authentication adds a signature. Under your no-repetition rule, the GUI’s **Pure Ciphertext Keystream** setting does not establish compliance for the complete transmitted waveform. [Payload and bootstrap protection](/home/user/___quick/p/_cur/dataPump/pumpModem/docs/fast-mode.md:1136)
```



## Acoustic

The Audio Cable, IC-7100 SSB, and IC-7100 FM, Channel profiles, are directly connected by audio cable, etc, and not through acoustic speakers / microphone. These are not relevant to test with Speakers / microphone , as the severe acoustic echo, frequency response, ambient nonuniform noise floor, mechanical transmitter distortion, etc, do not apply.



## Trailing Noise Terminator

```Markdown
For the trailing noise, might it be better to use the selected constellation, but intentionally transmit at an unusably high baud, time compressed, without amplitude modulation, etc (eg. transmitting temporary key cryptographically random noise BPSK125 in place of 4-FSK 31.25 Hz spacing 31.25 Hz rate or in place of 2-FSK 31.25 Hz spacing 31.25Hz rate, transmitting cryptographically random BPSK generally in place of QAM-4, etc, over the same bandwidth without the amplitude modulation)?

The thinking here is to ensure that unless echoes are outright higher amplitude than the actual transmission (which seems impossible unless another transmitter is sending unauthenticated content which will be rejected anyway), then the trailing noise should scramble the constellation decoder lock.
```

```Markdown
A fast, constant-envelope tail could be a good **recognizable end marker**. I wouldn’t rely on it to scramble the decoder’s lock. The receiver should be able to recognize the tail even while it can still see echoes of the last payload symbols.

**A weaker echo can dominate the payload detector.** At 125 baud, four BPSK chips fit inside one 32 ms Fast FSK symbol. In a simplified on-frequency correlator, four independent sign chips leave one-quarter of the tail’s power in the slow tone decision *on average*. A steady echo at half the tail’s received amplitude produces that much power in the same decision, and some chip patterns cancel completely. The echo can be delayed energy from the legitimate transmission itself. Authentication cannot distinguish those paths. [ITU-R multipath model](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf#page=7)

**The faster waveform also needs its own channel margin.** Rectangular BPSK at 125 baud has first spectral nulls 250 Hz apart. Reusing the FSK tone frequencies with shorter dwell times also changes the spectrum and how much of each symbol an echo occupies. A 5 ms echo spans 16% of a payload symbol and 63% of an 8 ms tail chip. A receiver could correlate a *known* sequence across many chips and account for those delayed copies, provided the channel passes enough of the waveform. Cryptographic randomness alone gives the receiver no recognition rule. [BPSK spectral derivation](https://www.eecs.umich.edu/courses/eecs555/chap6.pdf#page=4)

For Fast, I’d compare that design with a **reserved terminal sequence at the normal symbol rate**, using the existing tones and envelope. The decisive test for either is whether the receiver can recover the final payload and distinguish **terminal plus delayed data** from **valid continuing data** across the profile’s delay, Doppler, and SNR bounds. Fast’s acoustic terminal already tests for continuing data using signed observations at the payload frequencies alongside its broadband word. That is the property a replacement should preserve. [Fast acoustic terminal](docs/fast-mode.md:144)
```

```Markdown
How effectively can line coding prevent content in a transmitted file from being recognized as the end marker?
```

```Markdown
**A properly designed line code can make it impossible for any file sent through the normal encoder to contain the end marker in its transmitted tone sequence.** That holds for arbitrary file bytes, including a file deliberately crafted to resemble the marker. The rule has to cover the actual tones after FEC, interleaving, and whitening, including windows that cross block and pilot boundaries. [Finite-state codes for forbidden sequences](https://www-igm.univ-mlv.fr/~perrin/Recherche/HandbookCodes/Courant/01056597.pdf)

It can also provide a **provable error margin**. Suppose a 16-tone end marker is accepted with up to two wrong tones. If every legal payload window differs from it in at least five positions, then up to two tone substitutions cannot make payload look like the marker. In an illustrative 4-FSK calculation, at least **99.1% of 256-tone blocks** survive that exclusion for windows entirely inside the block. That suggests the constraint can be cheap, though the calculation leaves block joins and pilot positions to the actual code design. [Error-tolerant synchronization codes](https://arxiv.org/abs/1208.5216)

For Fast, the remaining question is whether **the received waveform** supports that distinction. Multipath and timing slips can affect several decisions at once. Fast’s research also describes a stronger option that reserves a different terminal tone at each scheduled 4-FSK position. That costs 25% of raw bitrate in the example, but gives the receiver a distinct tone to test at each correctly timed position. Either approach can rule out a file-content collision. Accepting the marker over the air still requires ruling out plausible continuing data under the profile’s channel bounds. [Fast terminal line-coding appraisal](_ref/algorithms-fastModem/fast-fsk-off-timing-bound.md:3058)
```

```Markdown
**A properly designed line code can make it impossible for any file sent through the normal encoder to contain the end marker in its transmitted tone sequence.** That holds for arbitrary file bytes, including a file deliberately crafted to resemble the marker. The rule has to cover the actual tones after FEC, interleaving, and whitening, including windows that cross block and pilot boundaries. [Finite-state codes for forbidden sequences](https://www-igm.univ-mlv.fr/~perrin/Recherche/HandbookCodes/Courant/01056597.pdf)

It can also provide a **provable error margin**. Suppose a 16-tone end marker is accepted with up to two wrong tones. If every legal payload window differs from it in at least five positions, then up to two tone substitutions cannot make payload look like the marker. In an illustrative 4-FSK calculation, at least **99.1% of 256-tone blocks** survive that exclusion for windows entirely inside the block. That suggests the constraint can be cheap, though the calculation leaves block joins and pilot positions to the actual code design. [Error-tolerant synchronization codes](https://arxiv.org/abs/1208.5216)

For Fast, the remaining question is whether **the received waveform** supports that distinction. Multipath and timing slips can affect several decisions at once. Fast’s research also describes a stronger option that reserves a different terminal tone at each scheduled 4-FSK position. That costs 25% of raw bitrate in the example, but gives the receiver a distinct tone to test at each correctly timed position. Either approach can rule out a file-content collision. Accepting the marker over the air still requires ruling out plausible continuing data under the profile’s channel bounds. [Fast terminal line-coding appraisal](_ref/algorithms-fastModem/fast-fsk-off-timing-bound.md:3058)
```

```Markdown
Maybe the preamble should also use such a marker.
```

```Markdown
Yes. I’d make a **distinct start marker part of the preamble**, using the selected constellation at the normal symbol rate, with the same pulse shaping and, for FSK, the same constant envelope as the payload.

The preamble can first send known transitions to let the receiver settle and estimate timing, frequency offset, and echoes. The start marker then fixes **exactly where payload begins**. Its pattern should distinguish the correct alignment from a shifted copy, a reversed tone order, or the end marker. The line code can reserve both markers so neither appears in ordinary payload.

Fast’s acoustic FSK already uses a public opening word and practice groups made from legal tones. The principle is to use that same waveform through acquisition, payload, and completion, while giving the start and end markers distinct jobs. [Fast acoustic FSK startup](docs/fast-mode.md:67)
```



## Line Coding, Differential Encoding, Sync Words

```Markdown
So it seems line coding, differential encoding, and sync words, have serious efficiency tradeoffs, but are not necessarily prohibitive for the benefit of resolving timing ambiguities, using only symbols from the constellation chosen (eg. staying with the selected FSK tone set instead of using chirps) for its built in guarantees (eg. spread tolerance) possibly excepting the preamble and echo obscuring trailing noise, etc?
```

```Markdown
Yes. For Fast FSK, **continuous transmission using the selected tones is a sound basis for both data and synchronization**. It preserves the symbol duration, tone spacing, and transmit envelope chosen for the channel. The sync sequence still needs enough margin to distinguish the correct alignment from delayed copies and Doppler-shifted alternatives. Sharing the tone set gives it the same physical starting point as the payload.

- **Line coding** can bound how long the signal stays on one tone, giving the timing servo regular transitions to observe. The constraint should apply to the transmitted tone sequence. Regular transitions help the servo hold the symbol clock. A distinctive sequence can also tell it *which* symbol position it has found.
- **Known tone words** can establish that position at acquisition or reacquisition, resolve tone-order ambiguity, and give the receiver observations for estimating the channel. These jobs can share one sequence. FT4 is a published example. It devotes 16 of its 105 transmitted symbols to sync patterns drawn from the same four-tone alphabet as its LDPC-coded data. That demonstrates the approach without setting Fast’s required cadence. [FT4 and FT8 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf#page=3)
- **Differential encoding** addresses persistent label reversal. It does not guarantee timing transitions, since a run of “stay” bits can hold one tone indefinitely. If the preamble already resolves orientation, Fast can preserve the per-tone soft information for LDPC.

I’d apply the same standard to the preamble and terminal. A required chirp or broadband marker must work across the profile’s full operating envelope, because losing either can lose the transfer even when every payload tone is recoverable. Trailing noise can give the receiver a distinct end signature. Earlier echoes still superpose on it, so the receiver needs to distinguish that signature in their presence.
```


## Line Codes

```
Does EFM , EFMPlus , etc , or other line coding beyond 8b/10b , improve constellation servo synchronization?
```

```Markdown
**Yes. Constrained line coding can improve Fast’s timing servo** by ensuring the transmitted waveform contains transitions often enough to measure symbol timing. It can also reserve patterns for frame synchronization and end signaling.

The constraint needs to apply to the **actual transmitted constellation symbols**. A guarantee about the serialized bits does not automatically become the same guarantee about FSK tones or QAM points.

| Code | Input per channel bits | Original constraint | What it could provide |
|---|---:|---|---|
| **8b/10b** | 8 / 10 | At most five consecutive equal bits, with bounded running disparity | Frequent binary transitions and special control patterns |
| **EFM** | 8 / 17, including merging bits | Run-length-limited transitions for optical recording | A bounded interval between transitions after the appropriate transition mapping |
| **EFMPlus** | 8 / 16 | Similar run-length limits with a stateful encoder | The same general kind of transition control with less overhead than EFM |
| **Custom constrained code** | Design-dependent | Can constrain the actual tones or constellation points | A way to specify the timing and marker properties Fast needs |

At a fixed symbol rate, those ratios mean approximately **20%, 53%, and 50% fewer input bits** for 8b/10b, EFM, and EFMPlus respectively, before other overhead. EFM’s original transition spacing was chosen for an optical recording channel. EFMPlus uses a state machine to satisfy its run-length rules across codeword boundaries. [IBM 8b/10b paper](https://bitsavers.org/pdf/ibm/IBM_Journal_of_Research_and_Development/275/ibmrd2705D.pdf) · [Philips EFM description](https://electronicsandbooks.com/edt/manual/Magazine/P/Philips%20Technical%20Review%20NL/bw/Philips-Technical-Review-1982.pdf#page=166) · [EFMPlus encoding description](https://data.epo.org/publication-server/rest/v1.2/publication-dates/20040331/patents/EP0854482NWB1/document.pdf)

For **2-FSK**, a binary run-length constraint can translate directly to a bound on consecutive uses of one tone, provided the mapping and any differential encoding are included in that calculation. For **4-FSK**, two channel bits select each tone. A bitstream can change on every bit while repeatedly producing the same two-bit label. For example, `01010101…` groups as `01 01 01 01…`. A 4-FSK timing guarantee therefore needs to constrain the **tone sequence after mapping**.

A suitable Fast-specific code could jointly:

- Limit consecutive uses of one tone or constellation point.
- Ensure useful changes in tone or phase for the timing estimator.
- Reserve distinct **frame sync**, **start**, and **end** sequences across codeword and pilot boundaries.
- Preserve enough choices for payload and soft decoding.

The benefit is strongest when timing information from payload transitions is important. Fast already sends known pilots, which give the servo identified symbols for timing and channel estimation. Transitions in unknown DATA can add timing information, but they do not by themselves identify the frame position or guarantee that both FSK tones remain observable through a frequency-selective fade.

For Fast, I would treat **“constrained symbol coding”** as the general option and EFM, EFMPlus, and 8b/10b as candidate codes to compare. A code designed around the actual FSK or QAM mapping may obtain the needed timing and reserved-marker properties with less overhead. The improvement and FEC interaction still need measurement in the complete receiver. The current Fast appraisal discusses constraining the transmitted tone sequence for this purpose. [Fast appraisal](_appraisal/fastModem-bounds.md:103)
```



## Binary Constellation Differential Encoding

```Markdown
So it seems for binary constellations such as 2-FSK, or if ever implemented, BPSK, only the amount of change would be appropriate, whereas this would not be appropriate for larger constellations?

Does that indeed make the 2-FSK constellation used by Fast Modem immune to persistent tone label swap? Would that be an improvement without serious disadvantage tradeoffs?
```

```Markdown
**Differential 2-FSK would make the payload immune to a persistent tone-label swap. Fast’s current 2-FSK does not have that property.** If `0` means stay and `1` means switch, swapping high and low leaves every stay or switch unchanged. The same principle applies to BPSK under a persistent 180° phase reversal. Binary constellations retain one bit per symbol this way. Larger constellations can lose payload choices when only the unsigned change is kept. [Fast’s current mapper](src/fast/fsk_transmitter.cpp:97) · [JPL on differential encoding](https://descanso.jpl.nasa.gov/monograph/series3/chapter2.pdf#page=6)

There is a real sensitivity trade-off. With straightforward differential decoding, one bad tone decision can corrupt both adjacent bits, since both comparisons use that tone. For independent tone errors of probability \(p\), the raw decoded bit error rate is \(2p(1-p)\), nearly twice \(p\) when errors are rare. That calculation describes the simple decoder before FEC. It does not predict Fast’s file recovery with a soft sequence decoder.

For **Fast specifically**, I’d favor checking both tone orders against the existing preamble, then carrying the winning orientation through payload and completion. The current acoustic acquisition expects a particular tone order, so differential payload coding alone would still leave a mirrored signal liable to fail before decoding starts. Checking both orientations can address persistent reversal without changing the transmitted format, adding airtime, or making every payload bit depend on two tone decisions. [Fast acoustic acquisition](src/fast/fsk_active_acquisition.cpp:398)
```

```Markdown
When errors are not rare, in such a case that a noisy constellation is used with LDPC, etc, to maximize throughput, is the sensitivity loss for the resulting system low (eg. 10%) or high (eg. 50%, 3dB)?
```

```Markdown
For **2-FSK with a soft stay-or-switch decision fed to LDPC for each symbol**, the loss can be substantial. At a rate of **½ information bit per data symbol**, my idealized calculation gives **1.8 dB, or about 50% more received power** at the same baud rate. At ¼ bit per symbol, it rises to about 2.5 dB.

| Target information per data symbol | Extra received power for differential decoding |
|---|---:|
| ¼ bit | +2.5 dB, about 78% more |
| ½ bit | +1.8 dB, about 50% more |
| ¾ bit | +1.25 dB, about 33% more |

I calculated these by matching the soft information available per bit for ideal noncoherent orthogonal 2-FSK in white Gaussian noise. A stay-or-switch decision combines two tone observations, so if either is nearly a guess, the transition is nearly a guess too. That matters most at the noisier, lower-rate operating points. The table gives theoretical comparisons. Fast’s actual LDPC file-recovery thresholds remain unmeasured. [Noncoherent FSK signal model](https://en.lntwww.lnt.ei.tum.de/Digital_Signal_Transmission/Carrier_Frequency_Systems_with_Non-Coherent_Demodulation)

**A persistent tone swap itself creates only one bit of ambiguity across the entire lock.** A joint decoder can use that shared structure and avoid the per-transition penalty in the table. For Fast, checking both tone orders against the existing preamble would address that same ambiguity while retaining the original per-tone soft information for LDPC. [Joint LDPC and finite-state decoding](https://arxiv.org/abs/1009.4352)
```



## Transmission Quiet Gaps

### Operating completion policy

Fast ends reception immediately when the native receiver verifies the
termination marker. If the marker is missed, completion requires
45 seconds of continuous observed loss of physical lock or a rolling
90-second window spent predominantly unlocked after a loss episode.
Plausible physical activity interrupts the 45-second run even when its
key or nonce is unknown. Brief confirmed lock counts toward the rolling
window without resetting it. A mostly locked 45-second span clears prior
loss observations. These are operating time limits.
Source integrity and authentication still govern delivery. EOF, transport
gaps, cancellation and local resource limits supply no additional
observation. [Fast operating policy](../docs/fast-mode.md#integrity-physical-completion-and-bounded-storage).

### Statistical end-of-transmission evidence

The research target is a common 95% confidence rule for whether the
receiver can establish or maintain a lock. Held-out symbol predictions
with low inter-symbol interference can measure the score. Different
constellations, rates and carrier arrangements can supply native evidence
to the same statistical rule. Ambient audio can be present during this
observation. The operating time limits above have no universal confidence
calibration.

The receiver needs a stated boundary for a lockable continuation. Evidence
from the servo must come from held samples outside the fit, cover the
admitted continuation hypotheses, and account for repeated looks and
restarts. Any physically lockable signal within the receiver's configured
observation range interrupts provisional completion, regardless of its key
or nonce. An addressed marker miss alone cannot establish absence. This
research requires actual held receive observations.
Incomplete samples, exhausted search and unobservable cases leave completion
pending. A fully faded continuation and background can have identical
observations, so the confidence claim covers the stated lockability boundary.

`No-gap servo.`

```Markdown
If this can be implemented to not make reception worse, as a more generalized and less ambiguous solution, I would rather keep the implementation adding such noise instead of quiet. I do not trust the use of actual silence instead of noise transmission.

As it is, each symbol must contend with echoes of the noise of previous symbols, so it should be approximately equally possible to contend with at least the transmission of valid symbols with the constellation staying locked in sync, if the data format can be made to use valid symbols along with the magic, etc, between intervals of data.

If this cannot be made to work well, then I would appreciate a visualization of the working data format, illustrating the transmitted bits, including the actual message/file bits, interleaving, magic if any, etc, quiet areas, transmitted noise, etc, so I can contemplate for myself improvements.
```

```Markdown
Please do not try to implement another narrow workaround which will only result in slightly better margins only to fail again in an acoustically different room.

Please do not consider anything other than a general purpose highly unambiguous adequate margins by design solution not a failure regardless of whether some simulation or Live test suggests an implementation could work. Narrow implementations without logical proof of margins with absolute margins a multiple of the entire operation are design failures.

Please ensure this current implementation work ends only with actually correcting the issue.
```

```Markdown
I want the format improved to not use fragile mechanisms such as actually quiet intervals, etc.

Please try other less fragile mechanisms.
```

```Markdown
The preamble exists for useful reasons, including the initial timing sync. Gaps in the transmission throw away that established sync.

Also, changing the preamble to use valid symbols may be justified.
```

```Markdown
The transmission volume may still need to be increased on top of that for a realistic test.
```

```Markdown
Live testing success does not excuse a fragile design, which must still be considered a failure.
```

```Markdown
If a quiet missing symbol is used by the receiver for such purposes as equalization, then at least part of the preamble should include similar features, and it would be appropriate to include more non-data symbols after the quiet to absorb degradation of timing, etc, from the skipped symbol.

However, it may be better and less fragile to simply rely on real-time servo mechanisms to minimize constellation inter-symbol-interference without quiet symbol gaps, and that solution should be implemented unless logically proven inferior.
```

```Markdown
I would think the 4-FSK constellation would be very appropriate for multipath and is exactly the point of this work.
```

Regarding an FSK test...

```Markdown
`In a 22 dB test with 0.5 Hz of diffuse Doppler and just 1 ms of delay, the receiver lost pilot lock often enough to fail decoding.`

Supporting such spread is exactly the purpose of FSK, more so than multipath.
```

```Markdown
Agreed. A 0.5 Hz diffuse Doppler spread is exactly the kind of condition 31.25-baud 4-FSK should be designed to handle. The tones are 31.25 Hz apart, and each symbol lasts 32 ms. In the tested channel model, a path’s complex response remains about 99.9% correlated across one symbol, but only about 9% correlated across the 1.408 seconds between the receiver’s guard observations.

The receiver is asking the channel to stay coherent for much longer than a symbol. That explains why the pilots and terminal can fail even when individual tones are easy to distinguish. Supporting this case requires shorter-window channel tracking for both DATA and physical completion. The GUI restriction reflects an implementation gap in an intended FSK use case.
```



## Single User Non-Shared Spectrum Assumption

Interference by Fast Modem transmissions other than self-interference from echo, spread, etc, will be rare to nonexistent. If the consequence is a failure in which the receiver does not remain occupied for more than approximately 90seconds after the correct-key intended transmission has ended, then that is inconsequential.



## OFDM

`OFDM with declared spread stays disabled`

```Markdown
Might that situation be exactly what OFDM is most useful for - keeping the rate of QAM carriers within the bounds of what can tolerate spread, but increasing throughput by using more than one carrier, etc?

OFDM may be appropriate for QAM in the case of spread if this can improve bitrate without any serious theoretical weakness to spread, etc.
```


```Markdown
Yes. **Delay spread is one of the main reasons to use OFDM.** It lets several QAM carriers run in parallel, each slowly enough to tolerate multipath, while their rates add. A cyclic prefix repeats part of the transmitted waveform to absorb delayed copies. It keeps transmitting energy through the guard interval. [Stojanovic, *Low Complexity OFDM Detector for Underwater Acoustic Channels*](https://stuff.mit.edu/people/millitsa/resources/pdfs/ofdm-oc06.pdf)

For the **0.5 Hz Doppler / 1 ms delay** case, an illustrative design could use 125 Hz carrier spacing, an 8 ms useful symbol, and a 2 ms cyclic prefix. That gives 100 symbols/s per carrier. Sixteen carriers would carry 1,600 QAM symbols/s in aggregate before pilots and coding. That satisfies Fast’s per-carrier timing rules. The actual bitrate gain depends on pilot overhead and how much average transmit power the hardware can deliver without clipping OFDM’s peaks. [Fast Modem specification](_appraisal/fastModem-bounds.md:32)

Doppler sets the other side of the design window. If the channel changes too much within an OFDM symbol, energy leaks between carriers. At the **30 Hz / 7 ms** setting, Fast’s rules would require at least 150 symbols/s and at most about 71 symbols/s per carrier. Adding carriers cannot resolve that conflict. [Li and Cimini, *Bounds on the Interchannel Interference of OFDM in Time-Varying Impairments*](https://ieeexplore.ieee.org/document/911445/)

**“OFDM with declared spread stays disabled” describes the current receiver’s qualification.** The old receiver recovered all 400,000 bytes with stationary 1 ms multipath. With independent 0.5 Hz diffuse paths at 22 dB, it declared completion while DATA was still being sent. The mild-spread case is a good OFDM candidate. Auto should select it once it demonstrates reliable whole-file reception, independent evidence of physical completion, and higher delivered throughput than tracked single-carrier QAM at the same transmit-power and receiver limits. [Fast Modem validation](docs/validation.md:168)
```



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

Speakers / microphone may accept somewhat lower reliability, due to the much greater possibility of interruptions, noise, reverberation changes, etc, and lower margins between signal and noise, etc.


Just because the model used for doppler/delay spread simulation, frequency selective amplitude modulation, etc, can be overcome does not mean such tricks realistically will actually work.

Excepting that tone adding may be attempted for real reception in case of less than worst-case diffuse spread, an algorithm which is not obviously designed to work according to known principles appropriate for the worst-case diffuse spread, or which only passes testing, simulation, etc, without diffuse spread, is considered a failure.

Such an algorithm, along with testing for it, should be removed.

A receiver which happens to sometimes work under worse deleterious conditions than expected due to coherent tone adding may be useful to keep communications working under worsening situations.

Getting a little more bitrate by a workaround to some particular less than diffuse narrow case of spread, is not useful.



## Intensive FFT

Intensive FFT should be avoided. This advice has been suggested in that context.

```Markdown
Estimate symbol timing and carrier offset incrementally from the known preamble. Verify lock in a small, explicitly capped neighborhood. After lock, score the scheduled symbols and update the clock with local early–late feedback from known sync or reliable transitions. Hold the clock estimate when timing evidence is poor. On loss of lock, mark missed positions as erasures and reacquire only from incoming sync. Set limits on acquisition work, worst receiver-call stall, input backlog, and peak workspace, including when acquisition fails.
```


## Stereo vs Mono

Stereo cannot be relied upon, which is why Left mono is preferred. Sound wavelength is hugely different at frequency, laptop stereo speakers are separated by more than one wavelength and by different numbers of wavelengths across most of the audio spectrum, mechanical rattle causing intermodulation distortion between speakers is also problematic, and there may be other problems. Using stereo instead of mono just to get a little more transmit power and slightly higher throughput is too fragile and not worth it.



## Fast Modem Magnetic Tape Storage Format

Tape timestamp and temporary cryptoshredding key have been added to Fast Modem transmissions for useful safe (re)writing of 'sneakernet' magnetic audio tapes with pocket magnetic cassette recorders (or more modern equivalents if available).

The one time use temporary key only used for one transmission, replaced with another temporary random key for each transmission, is only used on the inner confidentiality encryption, and is intended to ensure that attempts to erase a recorded transmission from magentic tape succeed.

In the most difficult case, someone might connect a tape recorder to a radio receiver, and carry the tape recorder over to the desktop PC needing the file, etc.


This shredding key may itself add less entropy, maybe a mere 112bits, to reduce transmission time, however, it is important that this not reduce the 512bits effective entropy from the keyfile needed by the AES-256 + Serpent cascade cipher, in case of an algebraic break against or other weakness, etc, in AES. Cryptoshredding is a lower stakes case, so less entropy safety margin may be acceptable for that case, but that is not acceptable for the higher stakes case of possible break of confidentiality of all radio transmissions.


The shredding key may be transmitted multiple times but should only be transmitted at the beginning.



## Generous profiles

This is from a conversation requesting complete testing and optimization of all the associated Fast Modem Expected profiles for each Spread declaration.

```Markdown
The Tested profile represents near best-case conditions. The other expected profiles are intended to allow the user to request a profile with enough margins for worse situations.

Thus, 22dB is not a SNR the profile is expected to achieve, but rather the Tested profile is known to have worked in a 22dB or better environment, so the Generous profiles are given automatically chosen parameters to achieve communications under lower SNR, such as 10dB.

If the Generous profiles are blocked, it is appropriate to test these profiles, and change the automatic decision algorithms to consistently make choices with the theoretical margins, experiments, simulations under additional noise, etc, so all the Generous profiles will parametrically follow tweaks made to repair the Tested profile under similar but slightly different failing conditions in future tests.
```

```
Live loopback test of each spread option with each expected profile for the Speakers / mic - short Channel profile may be useful towards attempting to enable expected profiles for each spread option for the Speakers / mic - short Channel profile. Attempting to improve both throughput and sensitivity may be useful.

For Fast Modem, please continue to attempt to support fully diffuse spread , use only servo lock instead of historical search, keep the transmit stream strictly pure ciphertext, follow relevant specification rules, etc.

The point of this testing is to implement changes to tested and automatic decision generous configurations, etc, to get as much of the Generous profiles working as possible.

Notably, some less worse spread declarations have imposed worse throughput, and maybe also worse lack of sensitivity, than some worse spread declarations. Some expected profiles have not shown benefit in throughput which might be expected at a 10dB difference in SNR. There may be some opportunities to enable more expected profiles in the GUI.

Developing the automatic decisions for Expected profiles to follow can benefit from thoroughly cross-referencing configurations with trends from simulations and live loopback testing, etc, exploring changes with live loopback testing, and thoroughly avoiding neglecting any of the possible spread declarations or associated possible expected profiles.
```



# Improvements

Also, Fast Modem may need some improvement, particularly at lower SNR, but not weak-signal conditions which are off limits.

- Although totally diffuse spread is assumed and forced for the constellation choice, FSK may attempt to coherently add a tone to the previous tone state.



