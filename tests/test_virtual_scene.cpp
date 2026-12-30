#include "datapump/virtual_radio/scene.hpp"
#include "datapump/satellite/orbit.hpp"
#include "../src/gui/spread_presets.hpp"

#include <chrono>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace datapump::virtual_radio;
void check(bool okay, const char* message) {
    if (!okay) throw std::runtime_error(message);
}

double tone_power(const Samples& samples, double hz) {
    std::complex<double> sum{};
    const auto first = block_size / 2;
    for (std::size_t i = first; i < samples.size(); ++i) {
        const auto phase = -2 * std::numbers::pi * hz * i / sample_rate;
        sum += double(samples[i]) * std::complex(std::cos(phase), std::sin(phase));
    }
    return std::norm(sum) / std::pow(double(samples.size() - first), 2);
}

void tune_moves_signal_and_usb_filters_wrong_side() {
    Scene scene;
    Input tx, rx;
    tx.id = 1;
    tx.transmitting = 1;
    tx.radio.tx_hz = 28000000;
    tx.radio.tx_mode = Mode::usb;
    tx.radio.power_w = 10;
    rx.id = 2;
    rx.listening = 1;
    rx.radio.noise_db = -60;

    Samples current{};
    double phase = 0;
    double seen = 0, rejected = 0;
    for (unsigned block = 0; block < 18; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            tx.samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        rx.radio.rx_hz = 28001000;
        Output out;
        const std::array<Input,2> stations{tx,rx};
        std::array<Output,2> outputs{};
        scene.mix(stations, outputs, 1000 + block * .02);
        current = outputs[1].samples;
        seen = tone_power(current, 500);
        rejected = tone_power(current, 1500);
    }
    check(seen > 0.005, "retuned USB signal did not move to 500 Hz");
    check(seen > rejected * 12, "receiver passed the wrong tuned audio");

    // Moving the USB dial above the signal puts the received carrier on the
    // rejected sideband. Its energy must not fold into the audible passband.
    rx.radio.rx_hz = 28002000;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for (unsigned block = 0; block < 12; ++block) {
        scene.mix(stations, outputs, 1001 + block * .02);
        for (std::size_t i = 0; i < block_size; ++i) {
            tx.samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        stations[0] = tx;
    }
    check(tone_power(outputs[1].samples, 500) < .001,
          "USB receiver accepted the signal after it moved to -500 Hz");
}

void keyed_signal_has_a_finite_analog_tail() {
    Scene scene;
    Input tx, rx;
    tx.id = 1; tx.transmitting = 1;
    tx.radio.tx_hz = 14074000;
    rx.id = 2; rx.listening = 1;
    rx.radio.rx_hz = 28000000;
    tx.radio.tx_hz = 28000000;
    rx.radio.noise_db = -60;
    double phase = 0;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for (std::size_t i = 0; i < block_size; ++i) {
        stations[0].samples[i] = float(std::cos(phase));
        phase += 2 * std::numbers::pi * 1500 / sample_rate;
    }
    scene.mix(stations, outputs, 2000);
    stations[0].transmitting = 0;
    stations[0].samples.fill(0);
    scene.mix(stations, outputs, 2000.02);
    double power = 0;
    for (auto sample : outputs[1].samples) power += double(sample) * sample;
    check(power > 1e-5, "receiver lost the delayed signal/filter tail at key-up");
}

void retune_and_receive_interruptions_discard_old_tails() {
    Scene scene;
    Input tx, rx;
    tx.id = 50; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    rx.id = 51; rx.listening = 1; rx.radio.rx_hz = 28000000;
    rx.radio.noise_db = -60;
    double phase = 0;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for (std::size_t i = 0; i < block_size; ++i) {
        stations[0].samples[i] = float(std::cos(phase));
        phase += 2 * std::numbers::pi * 1500 / sample_rate;
    }
    scene.mix(stations, outputs, 2500);
    stations[0].transmitting = 0;
    stations[0].samples.fill(0);
    stations[1].radio.rx_hz = 28100000;
    scene.mix(stations, outputs, 2500.02);
    stations[1].radio.rx_hz = 28000000;
    stations[1].listening = 0;
    scene.mix(stations, outputs, 2500.04);
    stations[1].listening = 1;
    scene.mix(stations, outputs, 2500.06);
    check(tone_power(outputs[1].samples, 1500) < .001,
          "retune or RX interruption replayed a stale tail");
}

void if_output_preserves_rf_sideband_placement() {
    Scene scene;
    Input tx, rx;
    tx.id = 20; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    rx.id = 21; rx.listening = 1;
    rx.radio.rx_hz = 28000000; rx.radio.rx_mode = Mode::if12;
    rx.radio.bandwidth_hz = 20000; rx.radio.noise_db = -60;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    double phase = 0;
    for (unsigned block = 0; block < 12; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            stations[0].samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        scene.mix(stations, outputs, 5000 + block * .02);
    }
    check(tone_power(outputs[1].samples, 13500) > .005,
          "USB RF offset was not projected above the 12 kHz IF center");
}

void independent_dials_hear_one_satellite_translator() {
    constexpr RelayTranslation session{44909};
    Scene scene(session);
    SatellitePaths nominal(RelayTranslation{}), shifted(session);
    std::array<Input,3> stations{};
    std::array<Output,3> outputs{};
    auto& tx = stations[0];
    tx.transmitting = 1;
    tx.radio = Radio{.tx_hz=145965000., .latitude=30.5052, .longitude=-97.8203,
                     .site_valid=1, .norad=44909, .tx_mode=Mode::lsb};
    for (std::size_t n = 0; n < block_size; ++n)
        tx.samples[n] = float(.5 * std::cos(2 * std::numbers::pi * 1500 * n / sample_rate));
    const Radio rx{.rx_hz=435640000., .latitude=32.74884, .longitude=-105.9776,
                   .site_valid=1, .norad=44909};
    for (unsigned id : {1u,2u}) {
        stations[id].id = id;
        stations[id].listening = 1;
        stations[id].radio = rx;
    }
    // The same RS-44 pass as test_virtual_satellite. Both receivers follow
    // Doppler, but only the second compensates the relay's translation.
    const double start = std::chrono::duration<double>(
        std::chrono::sys_days(std::chrono::year{2026}/12/26).time_since_epoch()).count() +
        13 * 3600 + 40 * 60;
    double residual = 0;
    for (unsigned block = 0; block < 8; ++block) {
        const double utc = start + block * .02;
        const auto reference = nominal.path(tx.radio, rx, utc);
        const auto actual = shifted.path(tx.radio, rx, utc);
        check(reference && actual, "missing two-site RS-44 scene");
        residual = actual->carrier_hz - reference->carrier_hz;
        stations[1].radio.rx_hz = reference->carrier_hz;
        stations[2].radio.rx_hz = actual->carrier_hz;
        scene.mix(stations, outputs, utc);
    }
    const auto& raw = outputs[1].samples;
    const auto& corrected = outputs[2].samples;
    check(tone_power(raw, 1500 + residual) > 8 * tone_power(raw, 1500) &&
          tone_power(corrected, 1500) > 8 * tone_power(corrected, 1500 + residual),
          "shared inverting relay or independent downlink correction lost the tone");

    // Straddle the upper uplink edge with two LSB tones. Only the higher
    // audio tone lies inside the relay. Both would fit in the ground IF.
    const datapump::satellite::Orbit orbit(datapump::satellite::builtin_elements().at(44909));
    for (std::size_t n = 0; n < block_size; ++n)
        tx.samples[n] = float(.25 * (std::cos(2 * std::numbers::pi * 500 * n / sample_rate) +
                                    std::cos(2 * std::numbers::pi * 2500 * n / sample_rate)));
    stations[2].radio.rx_mode = Mode::if12;
    stations[2].radio.bandwidth_hz = 20000;
    for (unsigned block = 8; block < 16; ++block) {
        const double utc = start + block * .02;
        const auto up = orbit.at(utc, {tx.radio.latitude, tx.radio.longitude, tx.radio.altitude_m});
        check(up.has_value(), "missing RS-44 uplink geometry");
        tx.radio.tx_hz = 145996500. / (1. - up->range_rate_km_s / 299792.458);
        const auto actual = shifted.path(tx.radio, rx, utc);
        check(actual.has_value(), "valid LSB sideband cut off at relay edge");
        stations[1].radio.rx_hz = stations[2].radio.rx_hz = actual->carrier_hz;
        scene.mix(stations, outputs, utc);
    }
    check(tone_power(raw, 2500) > 40 * tone_power(raw, 500) &&
          tone_power(corrected, 14500) > 40 * tone_power(corrected, 12500),
          "out-of-band uplink leaked through the relay into USB or wide IF");
}

double noise_power(int db) {
    Scene scene;
    Input rx;
    rx.id = 3; rx.listening = 1; rx.radio.rx_hz = 28000000; rx.radio.noise_db = db;
    std::array<Input,1> stations{rx};
    std::array<Output,1> outputs{};
    double power = 0;
    for (unsigned block = 0; block < 64; ++block) {
        scene.mix(stations, outputs, 3000 + block * .02);
        for (float sample : outputs[0].samples) power += double(sample) * sample;
    }
    return power / (64 * block_size);
}
void added_noise_is_independent_and_scaled_to_the_replay_floor() {
    const double quiet = noise_power(-60);
    const double normal = noise_power(0);
    check(quiet > 1e-9 && quiet < 1e-5, "default added noise is not near -60 dB");
    check(normal > quiet * 1.4 && normal < quiet * 2.7,
          "0 dB added noise is not relative to the replay background");
}

double calibrated_link_power(double initial_margin, double later_margin, bool rekey=false) {
    Scene scene;
    Input tx, rx;
    tx.id = 10; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    rx.id = 11; rx.listening = 1; rx.radio.rx_hz = 28000000;
    rx.radio.noise_db = -60;
    rx.radio.margin_db = initial_margin;
    double phase = 0, power = 0;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for (unsigned block = 0; block < 20; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            stations[0].samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        if (block == 10) stations[1].radio.margin_db = later_margin;
        if (rekey) stations[0].transmitting = block < 8 || block >= 10;
        scene.mix(stations, outputs, 4000 + block * .02);
        if (block >= 12)
            for (float sample : outputs[1].samples) power += double(sample) * sample;
    }
    return power / (8 * block_size);
}
void near_threshold_calibration_stays_fixed_during_the_link() {
    const auto initial = calibrated_link_power(12, 12);
    const auto changing = calibrated_link_power(12, 30);
    check(initial > 0 && std::abs(changing / initial - 1) < .12,
          "receiver margin adjustment changed attenuation during an active link");
    check(calibrated_link_power(12,30,true)<.04*initial,
          "next terrestrial transmission ignored an updated receiver budget");
}

void known_cn0_calibration_uses_the_replay_noise_floor() {
    Scene scene;
    Input tx, rx;
    tx.id = 30; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    rx.id = 31; rx.listening = 1; rx.radio.rx_hz = 28000000;
    rx.radio.noise_db = -60;
    rx.radio.margin_db = 12;
    rx.radio.required_cn0_db = 40;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    double phase = 0;
    for (unsigned block = 0; block < 20; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            stations[0].samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        scene.mix(stations, outputs, 6000 + block * .02);
    }
    const double signal_rms = std::sqrt(2 * tone_power(outputs[1].samples, 1500));
    const double target_rms = .00045 * std::sqrt(
        2 * std::pow(10., 42. / 10.) / sample_rate);
    check(signal_rms > target_rms * .8 && signal_rms < target_rms * 1.2,
          "known C/N0 was not calibrated to the replay noise floor plus 2 dB");
}

double fm_tone_coherence(double margin) {
    Scene scene;
    Input tx, rx;
    tx.id = 40; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    tx.radio.tx_mode = Mode::fm;
    rx.id = 41; rx.listening = 1; rx.radio.rx_hz = 28000000;
    rx.radio.rx_mode = Mode::fm; rx.radio.bandwidth_hz = 12000;
    rx.radio.margin_db = margin; rx.radio.noise_db = -60;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    double phase = 0;
    for (unsigned block = 0; block < 40; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            stations[0].samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1000 / sample_rate;
        }
        scene.mix(stations, outputs, 7000 + block * .02);
    }
    double total = 0;
    for (float sample : outputs[1].samples) total += double(sample) * sample;
    total /= block_size;
    return total > 0 ? 2 * tone_power(outputs[1].samples, 1000) / total : 0;
}
void fm_fades_reduce_demodulated_signal_quality() {
    const double strong = fm_tone_coherence(0);
    const double faded = fm_tone_coherence(80);
    check(strong > .65 && faded < strong * .65,
          "FM fade did not reduce discriminator signal quality");
}

void fm_capture_depends_on_the_combined_rf() {
    Scene scene;
    std::array<Input, 3> stations{};
    std::array<Output, 3> outputs{};
    for (unsigned t = 0; t < 2; ++t) {
        auto& tx = stations[t];
        tx.id = t;
        tx.transmitting = 1;
        tx.radio.tx_mode = Mode::fm;
        tx.radio.tx_hz = 28000000;
        const double hz = t == 0 ? 700 : 1300;
        for (std::size_t n = 0; n < block_size; ++n)
            tx.samples[n] = float(.45 * std::cos(2 * std::numbers::pi * hz * n / sample_rate));
    }
    auto& rx = stations[2];
    rx.id = 2;
    rx.listening = 1;
    rx.radio.rx_hz = 28000000;
    rx.radio.rx_mode = Mode::fm;
    rx.radio.bandwidth_hz = 12000;
    for (unsigned strong = 0; strong < 2; ++strong) {
        stations[strong].radio.power_w = 10;
        stations[1 - strong].radio.power_w = .025;
        for (unsigned block = 0; block < 5; ++block)
            scene.mix(stations, outputs, 8000 + (5 * strong + block) * .02);
        const double wanted = tone_power(outputs[2].samples, strong == 0 ? 700 : 1300);
        const double other = tone_power(outputs[2].samples, strong == 0 ? 1300 : 700);
        check(wanted > .02 && wanted > other * 25,
              "cochannel FM stations were independently demodulated instead of capturing the stronger carrier");
    }
}

void am_envelope_uses_the_filtered_rf() {
    Scene scene;
    std::array<Input, 2> stations{};
    std::array<Output, 2> outputs{};
    auto& tx = stations[0];
    tx.transmitting = 1;
    tx.radio.tx_mode = Mode::am;
    tx.radio.tx_hz = 28000000;
    for (std::size_t n = 0; n < block_size; ++n)
        tx.samples[n] = float(.5 * std::sin(2 * std::numbers::pi * 900 * n / sample_rate));
    auto& rx = stations[1];
    rx.id = 1;
    rx.listening = 1;
    rx.radio.rx_hz = 28000000;
    rx.radio.rx_mode = Mode::am;
    rx.radio.bandwidth_hz = 6000;
    for (unsigned block = 0; block < 5; ++block)
        scene.mix(stations, outputs, 9000 + block * .02);
    const auto wanted = tone_power(outputs[1].samples, 900);
    check(wanted > .03 && tone_power(outputs[1].samples, 0) < 1e-5,
          "AM envelope detector lost modulation or retained the carrier DC");
    rx.radio.rx_hz += 8000;
    for (unsigned block = 0; block < 5; ++block)
        scene.mix(stations, outputs, 9000.1 + block * .02);
    check(tone_power(outputs[1].samples, 900) < wanted * .001,
          "off-channel AM signal bypassed the receive passband");
}

double spread_echo_energy(std::uint32_t spread) {
    Scene scene;
    std::array<Input, 2> stations{};
    std::array<Output, 2> outputs{};
    auto& tx = stations[0];
    tx.id = 1;
    tx.transmitting = 1;
    tx.radio.tx_hz = 28000000;
    tx.samples[900] = 0.8f;
    auto& rx = stations[1];
    rx.id = 2;
    rx.listening = 1;
    rx.radio.rx_hz = tx.radio.tx_hz;
    rx.radio.spread = spread;
    rx.radio.noise_db = -60;
    for (unsigned block = 0; block < 3; ++block) {
        tx.transmitting = block == 0;
        if (block != 0) tx.samples.fill(0.f);
        scene.mix(stations, outputs, 1'800'000'000. + block * .02);
        if (block != 1) continue;
        double energy = 0;
        // HF Worst declares a 7 ms excess path. The direct pulse and the
        // analytic-converter decay have ended before this echo window.
        // The 31-sample analytic converter and 64-sample receive filter
        // centre the echo at 900 + 336 + 31 + 64 - 960 = 371.
        for (std::size_t n = 320; n < 424; ++n)
            energy += double(outputs[1].samples[n]) * outputs[1].samples[n];
        return energy;
    }
    return 0;
}

void terrestrial_spread_uses_shared_profiles_and_keeps_echo_tail() {
    const auto presets = datapump::gui::fast_spread_presets();
    check(presets.size() == 13, "virtual spread menu does not share every Fast choice");
    check(presets[0].id == "none", "virtual spread Off baseline moved");
    std::uint32_t worst = 0;
    for (std::size_t i = 0; i < presets.size(); ++i)
        if (presets[i].id == "hf-worst") worst = static_cast<std::uint32_t>(i);
    check(worst != 0, "shared HF Worst preset is missing");
    for(std::uint32_t i=0;i<presets.size();++i)
        check(std::isfinite(spread_echo_energy(i)), "spread produced a nonfinite signal at station UTC");
    const double baseline = spread_echo_energy(0);
    // One independent diffuse ray can be arbitrarily close to a deep
    // null. Check aggregate tail energy across independent scenes.
    double echo=0;
    for(int i=0;i<8;++i)echo+=spread_echo_energy(worst);
    check(baseline < 1e-4 && echo/8 > baseline + 1e-4,
          "shared terrestrial spread did not produce its delayed echo");
}

void simplex_and_station_limit_are_enforced() {
    Scene scene;
    Input only;
    only.id = 7;
    only.transmitting = 1;
    for (std::size_t i = 0; i < block_size; ++i)
        only.samples[i] = float(std::sin(2 * std::numbers::pi * 1000 * i / sample_rate));
    std::array<Input,1> stations{only};
    std::array<Output,1> outputs{};
    scene.mix(stations, outputs, 10);
    check(tone_power(outputs[0].samples, 1000) < .001,
          "station received its own simplex transmission");
    std::array<Input, 2> keyed{only, only};
    keyed[0].listening = 1;
    keyed[1].id = 8;
    std::array<Output, 2> muted{};
    scene.mix(keyed, muted, 10.02);
    check(muted[0].samples == Samples{}, "keyed simplex station received another station");
    std::array<Input,max_stations+1> excessive{};
    std::array<Output,max_stations+1> excessive_outputs{};
    bool rejected = false;
    try { scene.mix(excessive, excessive_outputs, 10); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "scene accepted an unbounded station count");
}
}

int main() {
    try {
        tune_moves_signal_and_usb_filters_wrong_side();
        keyed_signal_has_a_finite_analog_tail();
        retune_and_receive_interruptions_discard_old_tails();
        if_output_preserves_rf_sideband_placement();
        independent_dials_hear_one_satellite_translator();
        added_noise_is_independent_and_scaled_to_the_replay_floor();
        near_threshold_calibration_stays_fixed_during_the_link();
        known_cn0_calibration_uses_the_replay_noise_floor();
        fm_fades_reduce_demodulated_signal_quality();
        fm_capture_depends_on_the_combined_rf();
        am_envelope_uses_the_filtered_rf();
        terrestrial_spread_uses_shared_profiles_and_keeps_echo_tail();
        simplex_and_station_limit_are_enforced();
        std::cout << "virtual RF scene checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
