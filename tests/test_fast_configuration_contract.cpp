#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/fast/file_transfer.hpp"
#include "datapump/tuning.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/fsk_parallel.hpp"

#include <algorithm>
#include <array>
#include <complex>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace datapump;
using namespace datapump::fast;

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class F> void rejects_with(F&& action, std::string_view fragment, const char* message) {
    bool matched = false;
    try { action(); }
    catch (const Error& error) {
        matched = std::string_view(error.what()).find(fragment) != std::string_view::npos;
    }
    require(matched, message);
}

std::vector<Profile> qam_profiles() {
    std::vector<Profile> result;
    for (const auto channel : {Channel::wire, Channel::ssb, Channel::fm,
            Channel::acoustic, Channel::acoustic_short}) {
        result.push_back(capacity_profile(channel));
    }
    return result;
}

struct RejectionCase {
    const char* name;
    void (*declare)(ChannelAssumptions&);
    void (*inject)(SimulationSettings&);
    const char* rejection = "diffuse channel";
};

std::string_view waveform_rejection(Channel channel,double delay_ms,double doppler_hz,std::string_view fallback) {
    if(channel==Channel::wire&&(delay_ms>0.||doppler_hz>0.))return "Doppler / delay spread None";
    if(channel==Channel::fm&&(delay_ms>.5||doppler_hz>.1))return "Doppler / delay spread None or HF Best";
    return fallback;
}

constexpr std::array diffuse_cases{
    RejectionCase{"Doppler", [](ChannelAssumptions& a) { a.doppler_hz = .1; },
        [](SimulationSettings& s) { s.doppler_hz = .1; }},
    RejectionCase{"delay", [](ChannelAssumptions& a) { a.delay_ms = .1; },
        [](SimulationSettings& s) { s.delay_ms = .1; }},
    RejectionCase{"slow selective AM", [](ChannelAssumptions& a) { a.selective_slow_depth = .01; },
        [](SimulationSettings& s) { s.selective_slow_depth = .01; }},
    RejectionCase{"fast selective AM", [](ChannelAssumptions& a) { a.selective_fast_depth = .01; },
        [](SimulationSettings& s) { s.selective_fast_depth = .01; }},
};

// These cases still have to be rejected when injected as a simulation link.
// Selective AM is an independently modeled diagnostic effect now; its
// unsupported declaration remains covered by the QAM receiver checks above.
constexpr std::array injected_diffuse_cases{
    diffuse_cases[0], diffuse_cases[1],
};

constexpr const char* phase_rejection = "phase diffusion exceeds the exercised oscillator envelope";
constexpr std::array phase_cases{
    RejectionCase{"baseband phase 100 rad/sqrt(s)",
        [](ChannelAssumptions& a) { a.baseband_phase_rad_sqrt_s = 100.; },
        [](SimulationSettings& s) { s.baseband_phase_rad_sqrt_s = 100.; }, phase_rejection},
};

constexpr std::array invalid_fsk_effects{
    RejectionCase{"delay>=T/2", [](ChannelAssumptions& a) { a.delay_ms = 100.; },
        [](SimulationSettings& s) { s.delay_ms = 100.; }, "symbol duration must exceed"},
};

void clean_qam_and_menu_rows_remain_admitted() {
    const ChannelAssumptions clean;
    std::size_t rows = 0;
    for (const auto channel : {Channel::wire, Channel::ssb, Channel::fm,
            Channel::acoustic, Channel::acoustic_short}) {
        for (const auto snr : expected_snr_options(channel)) {
            try {
                const auto profile = resolve_snr_preset(channel, snr, clean).profile;
                validate(profile);
                require(profile.modulation == ModulationFamily::qam,
                    "clean expected-SNR menu unexpectedly changed modulation family");
                validate_waveform_assumptions(profile, clean);
                validate_receiver_assumptions(profile, clean);
                ++rows;
            } catch (const std::exception& error) {
                std::cerr << "clean_menu_rejected channel=" << channel_name(channel)
                          << " snr=" << snr << " error=" << error.what() << '\n';
                throw std::runtime_error("clean None expected-SNR menu row was rejected");
            }
        }
    }
    for (const auto& profile : qam_profiles()) {
        validate(profile);
        require(profile.modulation == ModulationFamily::qam,
            "current QAM/OFDM profile changed its modulation family");
        validate_waveform_assumptions(profile, clean);
    }
    std::cout << "clean_qam_menu_rows=" << rows << " profiles=" << qam_profiles().size()
              << " all accepted\n";
}

void untracked_manual_qam_spread_is_rejected() {
    const auto profiles = qam_profiles();
    for (const auto& profile : profiles) {
        for (const auto& effect : diffuse_cases) {
            auto assumptions = ChannelAssumptions{};
            effect.declare(assumptions);
            const auto rejection=waveform_rejection(profile.channel,assumptions.delay_ms,assumptions.doppler_hz,effect.rejection);
            rejects_with([&] { validate_waveform_assumptions(profile, assumptions); }, rejection,
                "QAM or OFDM profile admitted nonzero diffuse delay, Doppler, or selective AM");
            if (profile.capacity_mode) {
                rejects_with([&] { validate_receiver_assumptions(profile, assumptions); }, rejection,
                    "manual QAM receiver admission bypassed diffuse waveform compatibility");
            }
        }
    }
}

void injected_effects_reject_before_simulation_source_pull(std::span<const RejectionCase> effects) {
    const auto channels = {Channel::wire, Channel::ssb, Channel::fm,
        Channel::acoustic, Channel::acoustic_short};
    for (const auto channel : channels) {
        const auto profile = capacity_profile(channel);
        for (const auto& effect : effects) {
            SimulationSettings settings;
            effect.inject(settings);
            std::size_t source_pulls = 0;
            const auto rejected = [&] {
                SimulationChannel simulation(profile, settings,
                    [&](std::span<std::complex<float>>) -> std::size_t {
                        ++source_pulls;
                        throw std::runtime_error("rejected configuration reached source");
                    });
                std::array<float, 32> output{};
                (void)simulation.read(output);
            };
            const auto rejection=waveform_rejection(channel,settings.delay_ms,settings.doppler_hz,effect.rejection);
            rejects_with(rejected, rejection,
                "injected impairment bypassed waveform admission before source pull");
            require(source_pulls == 0,
                "inadmissible injected impairment pulled transmitter samples before rejection");
            std::cout << "injected_rejection channel=" << channel_name(channel)
                      << " effect=" << effect.name << " source_pulls=" << source_pulls << '\n';
        }
    }
}

void known_fsk_noise_rejects_before_source() {
    auto profile = capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(profile, "2-62.5spacing_31.25rate-FSK");
    SimulationSettings settings;
    const auto floor = detail::fsk_supported_cn0_floor_db_hz();
    const auto configured_cn0 = floor - 1.;
    const auto received_power = 30. + 10. * std::log10(settings.transmit_watts) - settings.path_loss_db;
    settings.noise_dbm_hz = received_power - configured_cn0;
    require(channel_assumptions(settings) == ChannelAssumptions{},
        "Known-noise negative acquired an unrelated channel impairment");
    constexpr std::string_view reason = "below the supported service C/N0 floor";
    rejects_with([&] { validate(profile, settings, ChannelPurpose::receiver_simulation); }, reason,
        "Known subfloor FSK noise was not rejected by canonical channel validation");
    std::size_t source_reads = 0;
    rejects_with([&] {
        SimulationChannel simulation(profile, settings,
            [&](std::span<std::complex<float>>) -> std::size_t {
                ++source_reads;
                // A regressed admission gate still cannot generate PCM.
                throw std::runtime_error("rejected known-noise configuration reached source");
            }, ChannelPurpose::receiver_simulation);
        std::array<float, 1> output{};
        (void)simulation.read(output);
    }, reason, "Known subfloor FSK noise reached SimulationChannel without admission rejection");
    require(source_reads == 0, "Known subfloor FSK noise pulled source samples before rejection");
    std::cout << "known_fsk_noise_rejection channel=" << channel_name(profile.channel)
              << " mode=2-62.5spacing_31.25rate-FSK configured_cn0_db_hz=" << configured_cn0
              << " supported_cn0_floor_db_hz=" << floor
              << " validate_rejected=1 simulation_rejected=1 source_reads=" << source_reads
              << " generated_samples=0\n";
}

void bulk_short_waveform_reuse_preserves_framing_and_policy() {
    using ReuseCase = std::pair<ChannelAssumptions, double>;
    const std::array cases{
        ReuseCase{ChannelAssumptions{}, 10.},
        ReuseCase{ChannelAssumptions{}, 0.},
        ReuseCase{ChannelAssumptions{}, -10.},
        ReuseCase{ChannelAssumptions{.delay_ms = 35., .doppler_hz = .5}, 10.},
        ReuseCase{ChannelAssumptions{.delay_ms = 2., .doppler_hz = 1.}, 10.},
        ReuseCase{ChannelAssumptions{.delay_ms = .5, .doppler_hz = 6.}, 10.},
        ReuseCase{ChannelAssumptions{.delay_ms = 11., .doppler_hz = 55.}, 10.}
    };
    for (const auto& [assumptions, snr] : cases) {
        const auto tested = resolve_snr_preset(Channel::acoustic_short, 22., assumptions);
        const auto reference = resolve_generous_snr_preset(tested, snr, snr <= 0. ? 40 : 20, assumptions).profile;
        auto reused = reference;
        reused.channel = Channel::acoustic;
        reused.short_acoustic_waveform = true;
        validate(reused);
        validate_receiver_assumptions(reused, assumptions);
        const auto short_minimum = minimum_preamble_seconds(reference);
        const auto bulk_minimum = minimum_preamble_seconds(reused);
        const auto expected_bulk_minimum = reference.extended_training ? 40U :
            std::max(20U, short_minimum);
        require(bulk_minimum == expected_bulk_minimum,
            "Bulk did not preserve its ordinary or extended preamble minimum");
        const auto baud = reused.acoustic_ofdm ? double(reused.sample_rate) / reused.ofdm_fft_size : reused.symbol_rate;
        require(preamble_symbols(reused) / baud >= bulk_minimum,
            "Bulk preamble ends before its minimum duration");
        auto unreserved_bulk=reused,unreserved_short=reference;
        unreserved_bulk.generous_preamble=false;
        unreserved_short.generous_preamble=false;
        require(5*preamble_symbols(reused)>=7*preamble_symbols(unreserved_bulk)&&
                5*preamble_symbols(reference)>=6*preamble_symbols(unreserved_short)&&
                profile_id(reused)!=profile_id(reference),
            "Bulk reuse did not bind its larger Generous preamble reserve in the addressed waveform identity");
        require(public_audio_transfer_profile(reused.channel) &&
                !public_audio_transfer_profile(reference.channel),
            "Short waveform reuse changed the local Bulk audio transfer policy");
        reused.channel = Channel::acoustic_short;
        rejects_with([&] { validate(reused); }, "waveform reuse requires",
            "The Short waveform reuse flag was accepted on its native profile");
    }
}

void public_entry_points_reject_before_io(std::span<const RejectionCase> qam_effects,
    std::span<const RejectionCase> fsk_effects, std::string_view stratum) {
    constexpr std::array channels{Channel::wire, Channel::ssb, Channel::fm,
        Channel::acoustic, Channel::acoustic_short};
    const auto missing_parent = std::filesystem::temp_directory_path() /
        ("datapump-fast-admission-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto missing_source = missing_parent / "missing-source.bin";
    const auto missing_wave = missing_parent / "missing-input.wav";
    const auto output_wave = missing_parent / "never-created.wav";
    require(!std::filesystem::exists(missing_parent),
        "admission fixture requires a nonexistent input and output parent");
    const auto no_output = [&] {
        require(!std::filesystem::exists(missing_parent) && !std::filesystem::exists(output_wave),
            "rejected admission created an output or its parent");
    };
    Settings impossible;
    impossible.profile=profile(Channel::wire);
    impossible.expected_snr_db=-20.;
    Session no_audio;
    constexpr auto capacity_reason="optimistic Gaussian AWGN capacity bound";
    rejects_with([&] { no_audio.configure(impossible); },capacity_reason,
        "Session omitted the declared Expected SNR admission check");
    rejects_with([&] { (void)transmit_text_wave(impossible,"admission",output_wave); },capacity_reason,
        "Fast text WAV generation omitted the declared Expected SNR admission check");
    rejects_with([&] { (void)transmit_wave(impossible,missing_source,output_wave); },capacity_reason,
        "Fast file WAV generation reached the source before checking the declared Expected SNR");
    require(!no_audio.active(),"rejected Expected SNR started audio");
    no_output();
    // These are secondary safety fuses, never the expected rejection reason.
    // Missing input/output paths and cancellation prevent PCM even if the
    // earlier shared admission gate accidentally regresses.
    std::stop_source stopped;
    stopped.request_stop();
    const auto stop = stopped.get_token();
    LoopbackBudget expired_budget;
    expired_budget.audio_limit_samples = 1;
    expired_budget.wall_limit_seconds = 1.;
    expired_budget.estimated_seconds = 0.;
    expired_budget.deadline = std::chrono::steady_clock::now() - std::chrono::seconds(1);
    std::size_t configure_checks = 0, transmit_checks = 0, text_checks = 0, receive_checks = 0;
    std::size_t loopback_file_checks = 0, loopback_text_checks = 0;
    const auto unchanged_inactive = [&](const Session& session, const Snapshot& before) {
        const auto after = session.poll();
        require(!session.active() && !before.active && !after.active &&
            !before.transmitting && !after.transmitting && !before.listening && !after.listening &&
            after.revision == before.revision && after.loopback_test == before.loopback_test &&
            after.transmitted_samples == 0 && after.captured_samples == 0 &&
            after.source_bytes == before.source_bytes && after.intervals == before.intervals &&
            after.status == before.status && after.error == before.error,
            "rejected public API changed session state or started audio");
    };
    for (const bool fsk : {false, true}) {
        const auto effects = fsk ? fsk_effects : qam_effects;
        if (effects.empty()) continue;
        for (const auto channel : channels) {
            auto profile = capacity_profile(channel);
            if (fsk) apply_fsk_mode(profile, "4-31.25spacing_31.25rate-FSK");
            Settings clean;
            clean.profile = profile;
            clean.device = "admission-no-audio";
            Session session;
            session.configure(clean);
            for (const auto& effect : effects) {
                ChannelAssumptions declaration;
                const SimulationSettings no_noise{.noise_dbm_hz=std::nullopt};
                auto injected=no_noise;
                effect.declare(declaration);
                effect.inject(injected);
                const auto rejection=waveform_rejection(channel,declaration.delay_ms,declaration.doppler_hz,effect.rejection);
                for (unsigned variant = 0; variant < 4; ++variant) {
                    auto settings = clean;
                    switch (variant) {
                    case 0: // Invalid declaration, no injected simulator.
                        settings.receiver_assumptions = declaration;
                        break;
                    case 1: // A clean simulator must not hide an invalid declaration.
                        settings.receiver_assumptions = declaration;
                        settings.simulation = no_noise;
                        break;
                    case 2: // Invalid injection without a receiver declaration.
                        settings.simulation = injected;
                        break;
                    case 3: // A clean declaration must not hide an invalid injection.
                        settings.receiver_assumptions = ChannelAssumptions{};
                        settings.simulation = injected;
                        break;
                    }
                    const auto before = session.poll();
                    rejects_with([&] { session.configure(settings); }, rejection,
                        "Session.configure bypassed shared waveform admission");
                    unchanged_inactive(session, before);
                    ++configure_checks;
                    std::size_t progress_calls = 0;
                    const auto progress = [&](const Snapshot&) { ++progress_calls; };
                    rejects_with([&] {
                        (void)transmit_wave(settings, missing_source, output_wave, progress, stop);
                    }, rejection, "transmit_wave reached source I/O before waveform admission");
                    require(progress_calls == 0, "rejected transmit_wave reported progress");
                    no_output();
                    ++transmit_checks;
                    rejects_with([&] {
                        (void)receive_wave(settings, missing_wave, progress, stop);
                    }, rejection, "receive_wave reached WAV I/O before waveform admission");
                    require(progress_calls == 0, "rejected receive_wave reported progress");
                    no_output();
                    ++receive_checks;
                    rejects_with([&] {
                        (void)transmit_text_wave(settings, "admission", output_wave, progress, stop);
                    }, rejection, "transmit_text_wave bypassed waveform admission");
                    require(progress_calls == 0, "rejected transmit_text_wave reported progress");
                    no_output();
                    ++text_checks;
                }
            }
            // Only valid clean settings enter the session. The incompatible
            // effects are passed through each real public loopback API; the
            // expired but otherwise valid budget prevents an audio launch if
            // their earlier admission validation were accidentally omitted.
            for (const bool declared_clean : {false, true}) {
                clean.receiver_assumptions = declared_clean ?
                    std::optional<ChannelAssumptions>(ChannelAssumptions{}) : std::nullopt;
                session.configure(clean);
                for (const auto& effect : effects) {
                    SimulationSettings injected;
                    effect.inject(injected);
                    const auto rejection=waveform_rejection(channel,injected.delay_ms,injected.doppler_hz,effect.rejection);
                    const auto before = session.poll();
                    rejects_with([&] {
                        session.test_loopback_file(injected, missing_source, expired_budget);
                    }, rejection, "loopback file bypassed waveform admission before audio handoff");
                    unchanged_inactive(session, before);
                    ++loopback_file_checks;
                    rejects_with([&] {
                        session.test_loopback_text(injected, "admission", expired_budget);
                    }, rejection, "loopback text bypassed waveform admission before audio handoff");
                    unchanged_inactive(session, before);
                    ++loopback_text_checks;
                    no_output();
                }
            }
        }
    }
    const auto pairs = channels.size() * (qam_effects.size() + fsk_effects.size());
    require(configure_checks == 4 * pairs && transmit_checks == 4 * pairs &&
        text_checks == 4 * pairs && receive_checks == 4 * pairs &&
        loopback_file_checks == 2 * pairs && loopback_text_checks == 2 * pairs,
        "public admission matrix omitted a required channel, effect or API variant");
    std::cout << "public_api_admission pairs=" << pairs << " configure=" << configure_checks
              << " transmit_wave=" << transmit_checks << " transmit_text_wave=" << text_checks
              << " receive_wave=" << receive_checks << " loopback_file=" << loopback_file_checks
              << " loopback_text=" << loopback_text_checks
              << " progress_calls=0 session_samples=0 output_files=0 stratum=" << stratum << '\n';
}

void qam_phase_engineering_boundary() {
    // This tests the exercised oscillator applicability limit, not a
    // mathematical certificate for Wiener phase noise or successful reception.
    const auto crystal = tuning::parse_oscillator_preset("crystal");
    const auto radio = tuning::parse_oscillator_preset("ic-7100");
    require(crystal.clock_error_ppm == 100. &&
        crystal.phase_noise_degrees_per_sqrt_second == .5 &&
        radio.clock_error_ppm == 1. && radio.phase_noise_degrees_per_sqrt_second == .05,
        "phase engineering boundary no longer matches the exercised oscillator defaults");
    ChannelAssumptions boundary;
    boundary.baseband_ppm = crystal.clock_error_ppm;
    boundary.baseband_phase_rad_sqrt_s =
        crystal.phase_noise_degrees_per_sqrt_second * std::numbers::pi / 180.;
    boundary.shift_ppm = radio.clock_error_ppm;
    boundary.shift_phase_rad_sqrt_s =
        radio.phase_noise_degrees_per_sqrt_second * std::numbers::pi / 180.;
    boundary.shift_hz = 30000000.;
    boundary.shared_reference = false;
    boundary.margin = 1.;
    const auto profiles = qam_profiles();
    std::size_t admitted = 0, rejected = 0;
    for (const auto& profile : profiles) {
        const auto accepts = [&](const ChannelAssumptions& a) {
            validate_waveform_assumptions(profile, a);
            ++admitted;
        };
        const auto rejects = [&](const ChannelAssumptions& a) {
            rejects_with([&] { validate_waveform_assumptions(profile, a); }, phase_rejection,
                "QAM/OFDM phase engineering ceiling admitted an unsupported phase declaration");
            ++rejected;
        };
        // Positive cases deliberately check this shared phase-policy gate only;
        // other backend search and passband limits remain separate checks.
        accepts(boundary);
        auto below = boundary;
        below.baseband_phase_rad_sqrt_s = std::nextafter(boundary.baseband_phase_rad_sqrt_s, 0.);
        accepts(below);
        auto above = boundary;
        above.baseband_phase_rad_sqrt_s = std::nextafter(boundary.baseband_phase_rad_sqrt_s,
            std::numeric_limits<double>::infinity());
        rejects(above);
        auto larger_margin = boundary;
        larger_margin.margin = std::nextafter(1., std::numeric_limits<double>::infinity());
        rejects(larger_margin);
        auto larger_clock = boundary;
        larger_clock.baseband_ppm = 100.1;
        rejects(larger_clock);
        auto smaller_phase_with_margin = boundary;
        smaller_phase_with_margin.baseband_phase_rad_sqrt_s = .1 * std::numbers::pi / 180.;
        smaller_phase_with_margin.margin = 3.;
        accepts(smaller_phase_with_margin);

        auto inactive_rf = boundary;
        inactive_rf.shift_hz = 0.;
        inactive_rf.shift_phase_rad_sqrt_s = 100.;
        accepts(inactive_rf);
        auto active_rf = inactive_rf;
        active_rf.shift_hz = 1.;
        rejects(active_rf);
        auto shared_rf = inactive_rf;
        shared_rf.shift_hz = 30000000.;
        shared_rf.shared_reference = true;
        accepts(shared_rf);
        shared_rf.shared_reference = false;
        rejects(shared_rf);

        ChannelAssumptions large_baseband;
        phase_cases.front().declare(large_baseband);
        rejects(large_baseband);
    }
    require(admitted == 5 * profiles.size() && rejected == 6 * profiles.size(),
        "phase boundary matrix omitted an oscillator/default/reference case");
    std::cout << "qam_phase_engineering_boundary profiles=" << profiles.size()
              << " admitted=" << admitted << " rejected=" << rejected
              << " policy_only=1 generated_samples=0\n";
}

void auto_spread_preset_uses_supported_waveforms() {
    enum class Waveform { rejected, radio_qam, acoustic };
    struct ChannelCase { Channel channel; Waveform stationary, moving; };
    constexpr std::array cases{
        ChannelCase{Channel::wire, Waveform::rejected, Waveform::rejected},
        ChannelCase{Channel::ssb, Waveform::radio_qam, Waveform::radio_qam},
        ChannelCase{Channel::fm, Waveform::radio_qam, Waveform::radio_qam},
        ChannelCase{Channel::acoustic, Waveform::acoustic, Waveform::acoustic},
        ChannelCase{Channel::acoustic_short, Waveform::acoustic, Waveform::acoustic},
    };
    for (const auto& item : cases) {
        const auto expected_snr=default_expected_snr(item.channel);
        for (const bool moving : {false, true}) {
            ChannelAssumptions assumptions;
            if (moving) assumptions.doppler_hz=.1;
            else assumptions.delay_ms=.1;
            const auto expected=moving ? item.moving : item.stationary;
            if (expected==Waveform::rejected) {
                rejects_with([&] {resolve_snr_preset(item.channel,expected_snr,assumptions);},
                    "Doppler / delay spread None","Wired Auto admitted declared propagation");
                continue;
            }
            const auto selected=resolve_snr_preset(item.channel,expected_snr,assumptions).profile;
            validate_waveform_assumptions(selected,assumptions);
            validate_receiver_assumptions(selected,assumptions);
            if (expected==Waveform::acoustic) {
                require(selected.modulation==ModulationFamily::qam&&selected.extended_training&&
                    receiver_assumption_bounds(selected,assumptions).admitted.delay_ms>=assumptions.delay_ms,
                    "Acoustic Auto lost its supported extended QAM timing for mild spread");
            } else {
                require(selected.modulation==ModulationFamily::qam&&selected.acoustic_ofdm&&
                    selected.ofdm_fft_size==8192&&selected.ofdm_long_delay&&
                    selected.ofdm_pilot_stride==4&&selected.constellation==64&&selected.extended_training,
                    "Radio Auto lost the mild-spread prefix-free QAM waveform");
                const auto single=resolve_snr_preset(item.channel,expected_snr,assumptions,OfdmPolicy::disabled).profile;
                require(single.modulation==ModulationFamily::qam&&!single.acoustic_ofdm&&single.extended_training,
                    "Radio Force Disable lost tracked single-carrier QAM");
                validate_receiver_assumptions(single,assumptions);
            }
            std::cout<<"auto_spread channel="<<channel_name(item.channel)
                     <<" effect="<<(moving?"Doppler":"delay")<<" admitted=1\n";
        }
    }
}

void short_generous_presets_reserve_held_tones() {
    constexpr auto channel=Channel::acoustic_short;
    constexpr auto tested_db=22.;
    const ChannelAssumptions clean;
    const auto clean_tested=resolve_snr_preset(channel,tested_db,clean);
    const auto clean_weak=resolve_generous_snr_preset(clean_tested,10.,20,clean);
    require(clean_weak.profile.acoustic_ofdm&&clean_weak.generous,
        "Short stationary Generous preset lost the denser held-marker comb");
    const auto& reserve=*clean_weak.generous;
    const auto stride=clean_weak.profile.ofdm_pilot_stride;
    const auto spacing=2*stride;
    require(reserve.lost_carriers==(reserve.total_carriers*40+99)/100&&
        (reserve.total_carriers+stride-1)/spacing>=(reserve.lost_carriers+spacing-1)/spacing+128,
        "Short stationary Generous preset cannot observe 128 independent marker tones after the band loss");

    ChannelAssumptions slow_spread;
    slow_spread.doppler_hz=.05;
    slow_spread.delay_ms=5.;
    const auto spread_tested=resolve_snr_preset(channel,tested_db,slow_spread);
    require(spread_tested.profile.ofdm_long_delay,
        "Short slow-spread Tested preset skipped the longer equalizer aperture");
    const auto spread_weak=resolve_generous_snr_preset(spread_tested,10.,20,slow_spread);
    require(spread_weak.profile.ofdm_long_delay&&spread_weak.profile.constellation==4&&
        spread_weak.profile.ofdm_high_hz<spread_tested.profile.ofdm_high_hz&&
        spread_weak.generous&&spread_weak.generous->bandwidth_loss_percent==40,
        "Short slow-spread Generous preset did not fit the same 4-QAM receiver to the margin");
    validate_receiver_assumptions(spread_weak.profile,slow_spread);
}

void fsk_geometry_catalog_band_boundary_and_receipts() {
    const ChannelAssumptions clean;
    auto wide = capacity_profile(Channel::ssb);
    apply_fsk_mode(wide, "2-62.5spacing_31.25rate-FSK");
    validate(wide);
    auto unsupported = wide;
    unsupported.fsk_tones = 8;
    rejects_with([&] { validate(unsupported); }, "one of the fixed",
        "an FSK constellation outside the reduced catalog remained valid");

    auto fsk = capacity_profile(Channel::wire);
    apply_fsk_mode(fsk, "4-31.25spacing_31.25rate-FSK");
    require(fsk.modulation == ModulationFamily::fsk && fsk.symbol_rate == 31.25 &&
        fsk.fsk_tones == 4 && fsk.fsk_spacing_hz == 31.25,
        "FSK preset changed the requested 31.25-Hz spacing or 31.25-baud geometry");

    auto long_delay = clean;
    long_delay.delay_ms = 100.; // D=0.1 s >= half the 31.25-baud symbol period (0.016 s).
    auto high_doppler = clean;
    high_doppler.doppler_hz = 1000.;
    for (const auto channel : {Channel::wire, Channel::ssb, Channel::fm,
            Channel::acoustic, Channel::acoustic_short}) {
        for (const auto& [name, assumptions] : {
                std::pair{"delay>=T/2", long_delay},
                std::pair{"B=1000Hz", high_doppler}}) {
            auto candidate = capacity_profile(channel);
            apply_fsk_mode(candidate, "4-31.25spacing_31.25rate-FSK");
            const auto receipt = detail::fsk_compatibility(candidate, assumptions);
            require(!receipt.admitted && !receipt.reason.empty(),
                "FSK compatibility receipt admitted a physically impossible diffuse case");
            std::cout << "fsk_receipt channel=" << channel_name(channel)
                      << " case=" << name << " rejected=" << receipt.reason << '\n';
        }
    }

    auto selective = clean;
    selective.selective_slow_depth = .01;
    rejects_with([&] { validate_waveform_assumptions(fsk, selective); }, "selective amplitude modulation",
        "FSK accepted synthetic selective AM without a temporal/frequency model");
    const auto am_receipt = detail::fsk_compatibility(fsk, selective);
    require(!am_receipt.admitted && am_receipt.reason.find("selective amplitude modulation") != std::string::npos,
        "FSK certificate admitted selective AM without a qualified model");

    for (const auto channel : {Channel::wire, Channel::ssb, Channel::fm,
            Channel::acoustic, Channel::acoustic_short}) {
        for (const auto& [name, settings] : {
                std::pair{"delay>=T/2", SimulationSettings{.delay_ms=100.}},
                std::pair{"B=1000Hz", SimulationSettings{.doppler_hz=1000.}}}) {
            auto candidate = capacity_profile(channel);
            apply_fsk_mode(candidate, "4-31.25spacing_31.25rate-FSK");
            std::size_t source_pulls = 0;
            const auto reason=waveform_rejection(channel,settings.delay_ms,settings.doppler_hz,"Fast FSK");
            rejects_with([&] {
                SimulationChannel simulation(candidate, settings,
                    [&](std::span<std::complex<float>>) -> std::size_t {
                        ++source_pulls;
                        throw std::runtime_error("rejected configuration reached source");
                    });
                std::array<float, 32> output{};
                (void)simulation.read(output);
            }, reason,
                "injected FSK impairment bypassed the shared physical compatibility gate");
            require(source_pulls == 0,
                "injected incompatible FSK impairment pulled source samples before rejection");
            std::cout << "injected_fsk_rejection channel=" << channel_name(channel)
                      << " effect=" << name << " source_pulls=" << source_pulls << '\n';
        }
    }
}

void acoustic_fsk_receiver_admission() {
    for(const auto channel:{Channel::acoustic,Channel::acoustic_short})for(const auto& mode:fsk_modes()) {
        auto profile=capacity_profile(channel);
        apply_fsk_mode(profile,mode.id);
        const bool binary=mode.tones==2;
        const bool diffuse=binary&&channel==Channel::acoustic_short;
        const auto max_delay=diffuse?11.:binary?7.:2.;
        const auto max_doppler=diffuse?55.:binary?30.:1.;
        const auto reason=diffuse?"11 ms differential delay and 55 Hz diffuse Doppler width after margin":
            binary?"7 ms differential delay and 30 Hz diffuse Doppler width after margin":
            "2 ms differential delay and 1 Hz diffuse Doppler width after margin";
        ChannelAssumptions stationary;
        stationary.delay_ms=30.;
        stationary.baseband_ppm=100.;
        stationary.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
        validate_receiver_assumptions(profile,stationary);

        auto moving=stationary;
        moving.delay_ms=1.;
        moving.doppler_hz=.5;
        validate_receiver_assumptions(profile,moving);
        validate(profile,SimulationSettings{.delay_ms=2.,.doppler_hz=1.});

        auto corner=moving;
        corner.delay_ms=2.;
        corner.doppler_hz=1.;
        validate_receiver_assumptions(profile,corner);
        const auto automatic=resolve_snr_preset(channel,22.,corner,OfdmPolicy::disabled);
        require(automatic.profile.modulation==ModulationFamily::qam&&!automatic.profile.acoustic_ofdm&&
            automatic.profile.symbol_rate==125.&&automatic.profile.carrier_hz==1500.,
            "With OFDM disabled, an acoustic channel lost compact HF Common tracked QAM");

        auto with_margin=moving;
        with_margin.baseband_ppm=0.;
        with_margin.baseband_phase_rad_sqrt_s=.2*std::numbers::pi/180.;
        with_margin.delay_ms=max_delay/2.;
        with_margin.doppler_hz=max_doppler/2.;
        with_margin.margin=2.;
        validate_receiver_assumptions(profile,with_margin);
        with_margin.margin=2.01;
        rejects_with([&]{validate_receiver_assumptions(profile,with_margin);},reason,
            "Moving acoustic FSK ignored the selected search margin");
        for(const auto& settings:{SimulationSettings{.delay_ms=max_delay+.01,.doppler_hz=max_doppler},
                                  SimulationSettings{.delay_ms=max_delay,.doppler_hz=max_doppler+.01}})
            rejects_with([&]{validate(profile,settings);},reason,
                "Moving diffuse simulation bypassed an individual acoustic FSK spread limit");

        if(binary) {
            auto moderate=moving;
            moderate.delay_ms=6.;
            moderate.doppler_hz=10.;
            const auto expected=channel==Channel::acoustic_short?22.:25.;
            const auto selected=resolve_snr_preset(channel,expected,moderate,OfdmPolicy::disabled);
            require(selected.profile.modulation==ModulationFamily::fsk&&selected.profile.fsk_tones==2&&
                selected.profile.symbol_rate==31.25&&selected.profile.fsk_spacing_hz==62.5&&
                selected.expected_snr_db==expected,"Acoustic HF Moderate lost its binary fallback with OFDM disabled");
            const auto preferred=resolve_snr_preset(channel,expected,moderate);
            const auto moving_qam=spread_acoustic_ofdm_profile(channel,expected,moderate);
            require(moving_qam&&moving_qam->acoustic_ofdm&&moving_qam->constellation==4&&
                moving_qam->ofdm_fft_size==768&&preferred.expected_snr_db==expected,
                "Acoustic HF Moderate lost the explicit 62.5-symbol/s 4-QAM geometry");
            require(uses_short_acoustic_waveform(preferred.profile)&&
                preferred.profile.modulation==ModulationFamily::fsk&&
                preferred.profile.symbol_rate==15.625&&preferred.profile.fsk_spacing_hz==125.,
                "Acoustic HF Moderate Auto did not select the room-qualified bank");
            auto worst=moderate;
            worst.delay_ms=7.;
            worst.doppler_hz=30.;
            const auto worst_selected=resolve_snr_preset(channel,expected,worst);
            require(worst_selected.profile.modulation==ModulationFamily::fsk&&worst_selected.profile.fsk_tones==2&&
                worst_selected.profile.symbol_rate==15.625&&worst_selected.profile.fsk_spacing_hz==125.&&
                worst_selected.expected_snr_db==expected,
                "Acoustic HF Worst Auto did not select its admitted binary FSK geometry");
            require(resolve_snr_preset(channel,22.,worst).profile.fsk_spacing_hz==125.,
                "Acoustic HF Worst lost the 22 dB parallel bank preset");
            const auto check_bank_floor=[&](const ChannelAssumptions& spread) {
                if(channel==Channel::acoustic) {
                    rejects_with([&]{resolve_snr_preset(channel,21.,spread);},"dB Expected SNR in 17.5 kHz",
                        "Bulk acoustic accepted Expected SNR below its parallel FSK floor");
                    return;
                }
                const auto preset=resolve_snr_preset(channel,21.,spread);
                require(fsk::parallel::matches(preset.profile),"Short did not use its per-pair parallel FSK budget");
                const auto pair_band=fsk::parallel::group_count*fsk::parallel::decision_bandwidth_hz;
                const auto floor=14.+10.*std::log10(pair_band/preset.reference_bandwidth_hz);
                validate_fast_expected_snr(preset.profile,floor+.01,spread);
                rejects_with([&]{validate_fast_expected_snr(preset.profile,floor-.01,spread);},"per-pair tone observation floor",
                    "Short acoustic accepted Expected SNR below its per-pair FSK floor");
            };
            check_bank_floor(worst);
            auto aurora=worst;
            aurora.delay_ms=11.;
            aurora.doppler_hz=55.;
            const auto aurora_selected=resolve_snr_preset(channel,expected,aurora);
            require(aurora_selected.profile.modulation==ModulationFamily::fsk&&
                aurora_selected.profile.fsk_tones==2&&aurora_selected.profile.symbol_rate==15.625&&
                aurora_selected.profile.fsk_spacing_hz==125.&&aurora_selected.expected_snr_db==expected,
                "Acoustic Aurora Worst Auto did not select parallel binary FSK");
            require(resolve_snr_preset(channel,22.,aurora).profile.fsk_spacing_hz==125.,
                "Acoustic Aurora Worst lost the 22 dB parallel bank preset");
            check_bank_floor(aurora);
            if(diffuse) {
                auto excessive_delay=worst;
                excessive_delay.delay_ms+=.01;
                rejects_with([&]{validate_receiver_assumptions(profile,excessive_delay);},"7 ms differential delay",
                    "Acoustic HF Worst accepted a longer delay in its quartic receiver");
            } else {
                rejects_with([&]{validate_receiver_assumptions(profile,aurora);},"Doppler width after margin",
                    "Acoustic Bulk accepted the unqualified Aurora Worst mode");
            }
            if(channel==Channel::acoustic) {
                const auto fallback=resolve_snr_preset(channel,expected-1.,moderate);
                require(fallback.profile.fsk_spacing_hz==125.,
                    "Acoustic HF Moderate did not use the bank below the Bulk QAM floor");
            }
            check_bank_floor(moderate);
            moderate.baseband_ppm=100.01;
            rejects_with([&]{validate_receiver_assumptions(selected.profile,moderate);},"100 ppm",
                "Acoustic HF Moderate accepted a wider relative clock than qualified");
        }

        auto excess_phase=stationary;
        excess_phase.baseband_phase_rad_sqrt_s=100.;
        rejects_with([&]{validate_receiver_assumptions(profile,excess_phase);},phase_rejection,
            "The active acoustic FSK receiver admitted unqualified phase diffusion");
        SimulationSettings phase_settings;
        phase_settings.baseband_phase_rad_sqrt_s=excess_phase.baseband_phase_rad_sqrt_s;
        rejects_with([&]{validate(profile,phase_settings);},phase_rejection,
            "Excess acoustic FSK phase diffusion bypassed simulation preflight");
    }
}

void run_admission_only() {
    clean_qam_and_menu_rows_remain_admitted();
    untracked_manual_qam_spread_is_rejected();
    injected_effects_reject_before_simulation_source_pull(injected_diffuse_cases);
    public_entry_points_reject_before_io(injected_diffuse_cases, invalid_fsk_effects, "diffuse");
    qam_phase_engineering_boundary();
    injected_effects_reject_before_simulation_source_pull(phase_cases);
    public_entry_points_reject_before_io(phase_cases, {}, "phase");
    auto_spread_preset_uses_supported_waveforms();
    short_generous_presets_reserve_held_tones();
    fsk_geometry_catalog_band_boundary_and_receipts();
    acoustic_fsk_receiver_admission();
    known_fsk_noise_rejects_before_source();
    bulk_short_waveform_reuse_preserves_framing_and_policy();
}
} // namespace

int main(int argc, char** argv) {
    const bool known_noise_only = argc == 2 && std::string_view(argv[1]) == "--known-noise-only";
    if (known_noise_only || argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--admission-only")) {
        try {
            if (known_noise_only) known_fsk_noise_rejects_before_source();
            else run_admission_only();
            std::cout << (known_noise_only ? "Fast known-noise admission contract passed\n" :
                "Fast diffuse admission contract passed\n");
            return 0;
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    std::cerr << "Use --admission-only or --known-noise-only for deterministic preflight checks\n";
    return 2;
}
