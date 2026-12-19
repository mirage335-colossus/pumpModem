# Wikimedia audio attribution

The following recordings and their converted PCM derivatives are distributed
under [Creative Commons Attribution-ShareAlike 4.0 International](https://creativecommons.org/licenses/by-sa/4.0/).
The adaptations retain that license. The project's CC0 dedication does not
apply to these recordings. No endorsement by the authors is implied.

## 2022-11-06-40m-cw.s16le

["2022-11-06 0204 40 Meter CW.ogg" by Dr vulpes](https://commons.wikimedia.org/wiki/File:2022-11-06_0204_40_Meter_CW.ogg)
is a 6 November 2022 screen capture of Morse code on the 40 meter amateur
radio band. The author identifies it as their own work. The English Wikipedia
[Morse code article](https://en.wikipedia.org/wiki/Morse_code) uses the clip.
The original Ogg contains stereo 44,100 Hz Vorbis audio and Theora video.
Its SHA-256 is `cbc2debb2370056c749054b4d4cbb31e3a7a8f76716f11ece1f917106251ab6f`.

The adaptation extracts the full audio stream, discards video, mixes to mono,
resamples to 8,000 Hz and converts to signed 16-bit little-endian PCM. No
cropping or added noise was applied. It contains 245,145 samples. SHA-256:
`b5c97d9a5450657aa5a8207028f6aeb70822dd8ef125d463d1eeb96f4249a910`.
The conversion used FFmpeg 7.1.6 with the following command.

```sh
ffmpeg -i '2022-11-06 0204 40 Meter CW.ogg' -map 0:a:0 -vn \
  -ac 1 -ar 8000 -c:a pcm_s16le -f s16le 2022-11-06-40m-cw.s16le
```

## qpsk31-wikipedia-44100.s16le

["Qpsk31wiki.wav" by Whateverowo](https://commons.wikimedia.org/wiki/File:Qpsk31wiki.wav)
is an original work dated 16 September 2023 and used in the English Wikipedia
[PSK31 article](https://en.wikipedia.org/wiki/PSK31). The original WAV SHA-256
is `ef16146cced19f806adb4d4728efb81fe93d3230921fbeb8d2c6260c97d971a3`.
The adaptation averages the stereo signed 32-bit samples to mono at the
original 44,100 Hz rate, rounds to signed 16-bit with ties to even and
saturates to the representable range. No gain adjustment, filtering, frequency
shift, timing change or noise was added. SHA-256:
`975a2bd8ee26076b9cddbbe2bdc93815a53c0ecb47b7946da4684d1416fed0db`.

## NonDirectional-Beacon-WG.s16le

["NonDirectional Beacon WG.ogg" by Wtshymanski](https://commons.wikimedia.org/wiki/File:NonDirectional_Beacon_WG.ogg)
is the author's 12 June 2017 recording of the WG non-directional beacon
near Winnipeg, Canada, on 248 kHz. The English Wikipedia
[Morse code article](https://en.wikipedia.org/wiki/Morse_code#Aviation)
uses the clip. The original Ogg SHA-256 is
`99dbc329b7c177abcc9f5d290e5ae736c1c6bc4a0157c7ebc3d5d67a73c9bce7`.

The adaptation extracts the full audio stream, mixes to mono, resamples to
8,000 Hz and converts to signed 16-bit little-endian PCM. No cropping or added
noise was applied. It contains 97,141 samples. SHA-256:
`3f4fb5e42d8de0e9ef2afe2b842bb7a6b05642735bc51f2ac42c183af2136673`.
The conversion used FFmpeg 7.1.6 with the following command.

```sh
ffmpeg -i NonDirectional_Beacon_WG.ogg -map 0:a:0 -vn \
  -ac 1 -ar 8000 -c:a pcm_s16le -f s16le NonDirectional-Beacon-WG.s16le
```
