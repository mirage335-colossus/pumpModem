#pragma once
#include "datapump/satellite/orbit.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::satellite {
// FFT bins 39 through 352 inclusive at 8 kHz / 1024. Each byte maps
// -5..35 dB relative to the median in-band bin power onto 0..255.
using SpectrumRow = std::array<std::uint8_t,314>;
inline constexpr std::size_t spectrum_history_rows=96;
// A data-aided fit to independent intervals of one decoded standard burst.
// Drift is signed virtual USB audio Hz/s, including the correction passed to
// push(). It includes sender tuning and transponder drift. The uncertainty is
// a conservative fit standard error, not an orbit or oscillator uncertainty.
struct FrequencyTrack {
    double drift_hz_s=0, uncertainty_hz_s=0;
    // Matched interval diagnostic, not a calibrated 2,500 Hz FT SNR report.
    double coherent_snr_db=0, duration_s=0;
    // Stable hash of the explicitly decoded standard sender. Zero is unknown.
    // This identifier has no authentication or satellite association meaning.
    std::uint32_t caller=0;
};
// Audio SNR referenced to 2,500 Hz of locally estimated noise. Bounds span
// accepted nearby noise bands and a sampling allowance. This diagnostic
// envelope is not a confidence interval or an absolute RF calibration.
struct SignalLevel {
    double snr_2500_db=0, lower_db=0, upper_db=0;
    double noise_spread_db=0, noise_bandwidth_hz=0, duration_s=0;
};
// Receive-only probes for a signal's RF center in the translated USB stream.
// The result is an observation cue. It does not identify a satellite.
enum class CenterProbe { off, bpsk, fm };
// Evidence describes audio, not an identification of a spacecraft. The caller
// must associate it with the actual dial, sideband, time and predicted RF.
struct Detection {
    enum Kind { power, ft4, ft8, cw };
    Kind kind;
    // UTC Unix seconds at the spectral window center or estimated FT burst midpoint.
    double utc;
    // Virtual USB audio frequency at utc. For FT this is the lowest tone.
    double audio_hz;
    // Peak-bin power relative to the in-band median, in dB. NaN for FT decodes.
    double snr_db;
    // Center of a validated four-character standard FT grid, when present.
    // This is a reported grid, not a verified transmitter position.
    std::optional<Site> qth{};
    // Missing when the waveform, sender, time coverage or fit is ambiguous.
    std::optional<FrequencyTrack> track{};
    // Bounded, printable over-the-air text. CW is an unverified transcription.
    std::string text{};
    // Missing for an incomplete fit, poor noise support, strong noise-band
    // disagreement or a signal near the modeled audio edge.
    std::optional<SignalLevel> level{};
    // Added by the optional replay of the original corrected capture.
    bool ft_intensive=false;
    CenterProbe center_probe=CenterProbe::off;
};

// Single DSP-owner object. push() accepts contiguous, mono real audio at
// 8–192 kHz. first_utc dates the first sample, and slope_hz_s is the predicted
// signed virtual USB audio frequency rate at that interval. Optional offset
// and offset rate are ADDED to incoming audio, with offset_hz defined at
// first_utc. Mixing phase remains continuous between contiguous calls. Events
// use the resulting virtual audio frequencies. Offsets must be less than
// 4 kHz in magnitude at the start of a call. Reset on every retune,
// sideband, device, sample clock or site change. A gap/rate change also resets.
// Set beacon_audio_hz to the expected virtual CW carrier at first_utc to
// run a dedicated beacon search in place of FT decoding. Zero disables CW.
// No RF, device access or network operations are performed here.
class Detector {
public:
    Detector();
    ~Detector();
    Detector(const Detector&)=delete;
    Detector& operator=(const Detector&)=delete;
    void reset();
    // Matrix keeps FT candidate scoring on CPU. These methods are for the
    // same DSP owner as push(). Enable can revisit the two bounded, staggered
    // correction banks without disturbing the live FT, CW or spectrum path.
    void set_ft_intensive(bool);
    bool ft_pending() const;
    // One small step on each available bank. The caller gives fresh input
    // priority and publishes the returned events at their original UTC.
    std::vector<Detection> replay_ft();
    // Drain newly generated rows, oldest first. At most the most recent
    // spectrum_history_rows are retained between calls. Reset discards rows.
    std::vector<SpectrumRow> take_spectrum();
    std::vector<Detection> push(std::span<const float> samples, int sample_rate,
                                double first_utc, double slope_hz_s,
                                double offset_hz=0, double offset_rate_hz_s=0,
                                double beacon_audio_hz=0,CenterProbe probe=CenterProbe::off);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
