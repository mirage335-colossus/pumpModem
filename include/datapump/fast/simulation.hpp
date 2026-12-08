#pragma once

#include "datapump/fast/channel_assumptions.hpp"
#include "datapump/fast/profile.hpp"

#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>

namespace datapump::fast {

// Select whether modeled link budget/noise describes a receiver simulation or
// whether only explicit waveform impairments are included in playback.
enum class ChannelPurpose { receiver_simulation, live_playback };
enum class NoiseSpectrum { flat, audio_cable, speakers_microphone };
enum class SimulationFrontEnd { ideal, measured_audio_cable, measured_speakers_microphone };

struct AudioLinkCalibration {
    double transmit_watts, path_loss_db, noise_dbm_hz;
};
using AudioCableCalibration = AudioLinkCalibration;
// System default ALC257 headphone-to-microphone loopback at 95% / 19%.
AudioCableCalibration audio_cable_calibration() noexcept;
// System default ALC257 speakers and internal microphone at 95% / 32%.
AudioLinkCalibration speakers_microphone_calibration() noexcept;

struct SimulationSettings {
    double transmit_watts = 40;
    double path_loss_db = 130;
    std::optional<double> noise_dbm_hz = -174;
    // Ppm values are the declared relative (two-end) bounds. Phase diffusion
    // values are relative radians per square root of a second.
    double baseband_ppm = 0;
    double baseband_phase_rad_sqrt_s = 0;
    double shift_ppm = 0;
    double shift_phase_rad_sqrt_s = 0;
    bool shared_reference = false;
    // The modeled translation oscillator frequency is never an audio carrier.
    double shift_hz = 0;
    double delay_ms = 0; // Maximum differential-delay support, not RMS delay.
    double doppler_hz = 0; // Diffuse B = 2 RMS width about separate carrier offset.
    double selective_slow_depth = 0;
    double selective_fast_depth = 0;
    double margin = 1;
    std::optional<std::uint64_t> seed;
    // Legacy saved choices remain readable; every nonzero Fast spread now
    // uses a zero-mean diffuse Gaussian realization rather than a specular ray.
    SpreadEvolution spread_evolution = SpreadEvolution::fixed;
    // Independent cryptographic white noise for an explicit test. This is
    // the named Expected SNR in the profile's reference band, before any
    // Generous allowances. A normal simulation or playback leaves it empty.
    std::optional<double> expected_noise_snr_db;
    double ssb_capture_offset_hz = 0;
    // Absent uses two independently drawn endpoint errors within the bound.
    std::optional<double> ssb_capture_error_hz;
    NoiseSpectrum noise_spectrum = NoiseSpectrum::flat;
    SimulationFrontEnd front_end = SimulationFrontEnd::ideal;
};

struct TunedRadioAudio {
    SimulationSettings effects;
    double rf_tuning_allowance_hz;
};

// Separate RF planning from captured audio. SSB can translate the audio
// by the local receive aperture. FM detuning acts before the discriminator.
TunedRadioAudio tuned_radio_audio(Channel,SimulationSettings declaration);

// Receiver-side coverage intentionally excludes the simulator-only selective
// AM diagnostic depths. Those depths affect emitted audio and capture bounds,
// not the receiver's declared Doppler/delay/oscillator assumptions.
ChannelAssumptions channel_assumptions(const SimulationSettings&) noexcept;

struct SimulationReport {
    // Link-budget values describe equivalent receiver-side normalized noise
    // only when this flag is true. A live playback has no synthetic link budget.
    bool link_budget_applied = true;
    std::uint64_t seed = 0;
    std::uint64_t source_samples = 0;
    std::uint64_t output_samples = 0;
    std::uint64_t propagation_tail_samples = 0;
    // Exclusive DATA influence endpoint in nominal channel-output samples,
    // published once the producer has rendered through it. Includes the
    // simulated clock, converter and propagation, ahead of any audio device.
    std::optional<std::uint64_t> data_end_sample;
    // Earliest channel-output tick allowed by the local DATA schedule and
    // converter support, independent of later paths and terminal verification.
    std::optional<std::uint64_t> earliest_data_end_sample;
    std::optional<std::uint64_t> quiet_start_sample;
    double received_power_dbm = 0;
    // Equivalent C/N0 in the occupied band when noise or gain is frequency dependent.
    std::optional<double> cn0_db_hz;
    double noise_variance = 0;
    double nominal_signal_power = 0;
    double sample_clock_error_ppm = 0;
    double shift_error_hz = 0;
    double clock_bound_ppm = 0;
    double frequency_bound_hz = 0;
    double spread_delay_ms = 0;
    double spread_doppler_hz = 0;
    double selective_spacing_hz = 0;
    SpreadEvolution spread_evolution = SpreadEvolution::fixed;
    double gaussian_doppler_width_hz = 0;
    // Audio-band admission allowance: +/-3B for Gaussian rays, plus the
    // selective-AM allowance. This is an engineering tail convention, not a
    // guaranteed spectral bound or a receiver success declaration.
    double propagation_frequency_allowance_hz = 0;
    // The independent Expected test noise remains separate from the simulated
    // link budget. Its variance is in emitted PCM units after mix attenuation.
    std::optional<double> expected_noise_snr_db;
    double expected_noise_variance = 0;
    double expected_noise_mix_gain = 1;
    NoiseSpectrum noise_spectrum = NoiseSpectrum::flat;
    SimulationFrontEnd front_end = SimulationFrontEnd::ideal;
    double signal_gain = 1;
};

void validate(const Profile& profile, const SimulationSettings& settings,
              ChannelPurpose purpose = ChannelPurpose::receiver_simulation);
// Preflight both injected effects and receiver coverage. Without an explicit
// declaration, use the injected bounds; a weaker declaration is an error.
ChannelAssumptions receiver_assumptions_for_effects(const Profile&,const SimulationSettings&,
    const std::optional<ChannelAssumptions>& declaration = {},
    ChannelPurpose purpose = ChannelPurpose::receiver_simulation);
// Source-side receipt for test validation after independent receiver completion.
std::optional<std::uint64_t> simulation_completion_guard_sample(const Profile&,const SimulationReport&) noexcept;
// Local transmitter coordinate for the final DATA symbol before the terminal.
std::uint64_t simulation_source_data_end_sample(const Profile&,std::size_t intervals);

// The source supplies the whole analytic audio waveform, including its pulse
// tail. Its real part is the modem's ordinary PCM. A zero read ends the source.
// Receiver simulation adds link-budget noise at the receiver boundary after
// propagation. Live playback omits the simulated link budget. Both modes
// can add the independent explicit Expected test noise and preserve channel
// tails and a separately sampled quiet interval. Its two-path Gaussian model
// is an approximation; waveform admission covers a larger arbitrary diffuse
// power-delay/support and Doppler-moment class independently of a sampled fit.
class SimulationChannel {
public:
    using Source = std::function<std::size_t(std::span<std::complex<float>>)>;

    // The optional exclusive source DATA endpoint is in transmitter samples.
    // Live Expected test noise reserves headroom for the downstream volume.
    SimulationChannel(const Profile& profile, const SimulationSettings& settings, Source source,
                      ChannelPurpose purpose = ChannelPurpose::receiver_simulation,
                      std::optional<std::uint64_t> source_data_end_sample = {}, double playback_gain = 1.);
    ~SimulationChannel();
    SimulationChannel(SimulationChannel&&) noexcept;
    SimulationChannel& operator=(SimulationChannel&&) noexcept;
    SimulationChannel(const SimulationChannel&) = delete;
    SimulationChannel& operator=(const SimulationChannel&) = delete;

    std::size_t read(std::span<float> output);
    // Set the exclusive DATA endpoint after a streaming source determines
    // its final waveform length. The endpoint is in transmitter samples.
    void set_source_data_end(std::uint64_t source_data_end_sample);
    // Extend explicit modeled observations after the waveform and channel
    // tail, using the existing converter, propagation and receiver noise.
    void reserve_quiet_observation(std::uint64_t samples);
    // Conservative source position after conversion and channel support have
    // been read into output PCM. This is for transmit display only.
    std::uint64_t completed_source_samples() const noexcept;
    const SimulationReport& report() const;
    std::size_t workspace_bytes() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::fast
