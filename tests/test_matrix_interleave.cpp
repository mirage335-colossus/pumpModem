#include "datapump/crypto.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/workspace.hpp"
#include "datapump/matrix/session.hpp"
#include "matrix/coded_mfsk.hpp"
#include "matrix/carrier_trajectory.hpp"
#include "matrix/scoring.hpp"
#include "matrix/fractional.hpp"
#include "matrix_blind_timing.hpp"
#include "matrix_interleave_survival.hpp"
#include "matrix/tone_observation.hpp"
#include "matrix/tone_transition.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace {
using namespace datapump::matrix;
using datapump::Crypto;
using namespace std::chrono_literals;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// New Mexico interval estimates and the public on-air words are documented in
// _ref/satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md.
constexpr UtcTime opening{1798078283776ms};
constexpr std::array<std::uint16_t, 7> message{1000, 253, 47, 615, 980, 250, 319};
constexpr std::array<double, 7> excess{.79583785, 1.4075675, .89385874, 0., .14847170, .34700875, 0.};

// Walk the wire from the front, independently of the transmitter's random
// access formula. Only split a full group if a smaller group must follow.
MfskGroup expected_group(const Profile& p, std::size_t words, std::size_t index) {
    const auto limit = p.mfsk_interleave_depth();
    if (p.mfsk_message_words) {
        for (std::size_t first = 0; first < words;) {
            const auto left = words - first;
            unsigned width = unsigned(std::min<std::size_t>(limit, left));
            if (width < limit) {
                while (!p.mfsk_tail_width(width) || (left > 2 && width + 1 == left)) --width;
            }
            if (index < first + width) return {first, width};
            first += width;
        }
    }
    for (std::size_t first = 0; first < words;) {
        const auto left = words - first;
        const unsigned depth = left >= 2 * limit || (limit == 2 && left > limit) ? limit :
                               left > limit ? unsigned(left / 2) : unsigned(left);
        if (index < first + depth) return {first, depth};
        first += depth;
    }
    throw std::runtime_error("Interleaver oracle asked for a nonexistent DATA word");
}

void check_layout(const Profile& p, const Receipt& r, std::size_t words, std::size_t index) {
    const auto [first, depth] = expected_group(p, words, index);
    check(r.mfsk_depth == depth && r.mfsk_lane.has_value() == (depth > 1) &&
          r.mfsk_lane.value_or(0) == index - first, "Receiver admitted the wrong interleaving depth or lane");
}

std::vector<Sample> transmit(const Profile& p, const Crypto& key, std::span<const std::uint16_t> payloads,
                             UtcTime start = opening, std::vector<Sample>* common = nullptr) {
    const auto address = utc_transmit_word_address(p, start, 0);
    detail::TransmissionWordContext tx(p, key, address, utc_opening_address(start, p), payloads);
    // Independent wire oracle. Preserve the complete keyed placement of each
    // logical copy, including its phase, even in the last two groups.
    std::vector<DataTone> expected(payloads.size() * p.tone_count());
    for (std::size_t i = 0; i < payloads.size(); ++i) {
        const auto schedule = make_schedule(p, key, utc_transmit_word_address(p, start, i));
        const auto group = expected_group(p, payloads.size(), i);
        check(group == p.mfsk_group(payloads.size(), i), "Unbalanced final MFSK groups");
        const auto [first, depth] = group;
        for (std::size_t c = 0; c < p.copies; ++c) {
            for (std::size_t t = 0; t < symbols; ++t) {
                constexpr unsigned bases[] = {0,0,6,7,9,12,16,21};
                if (depth > 7) {
                    const auto u = i - first;
                    const auto within = Profile::mfsk_visit(depth, t, unsigned(u));
                    const auto stripe = c * symbols + within;
                    auto step = 1 + Profile::mfsk_rotation(unsigned(stripe) ^ 0x9e3779b9u, depth - 1);
                    while (std::gcd(step, depth) != 1) ++step;
                    const auto slot = (u * step + Profile::mfsk_rotation(stripe, depth)) % depth;
                    expected[first * p.tone_count() + stripe * depth + slot] =
                        selected_tone(schedule.tones[c * symbols + t], payloads[i] ^ schedule.word_mask);
                    continue;
                }
                const auto stride = i == first ? depth : bases[depth] + i - first;
                const auto within = depth == 7 && i == first ? symbols - 1 - t :
                                    t == symbols - 1 ? t : stride * t % (symbols - 1);
                const auto stripe = c * symbols + within;
                const auto lane = (i - first + Profile::mfsk_rotation(stripe, depth)) % depth;
                expected[first * p.tone_count() + stripe * depth + lane] =
                    selected_tone(schedule.tones[c * symbols + t], payloads[i] ^ schedule.word_mask);
            }
        }
    }
    const auto matches = [](DataTone a, DataTone b) {
        return a.position == b.position && a.phase_quarters == b.phase_quarters;
    };
    const auto checked_word = [&](std::size_t i) {
        const auto word = tx.prepare(i);
        const auto first = i * p.tone_count(), end = first + p.tone_count();
        check(word.adjacent.previous == (first > 0) && word.adjacent.next == (end < expected.size()) &&
              (!first || matches(word.adjacent.previous_tone, expected[first - 1])) &&
              (end == expected.size() || matches(word.adjacent.next_tone, expected[end])),
              "An inter-word glide used a logical neighbor instead of the physical tone");
        for (std::size_t j = 0; j < p.tone_count(); ++j) {
            const auto actual = selected_tone(word.schedule.tones[j], word.payload ^ word.schedule.word_mask);
            check(matches(actual, expected[first + j]),
                  "Wire interleaving changed a keyed tone or placed it in the wrong copy");
        }
        return word;
    };
    if (payloads.size() > 7) {
        (void)checked_word(7);
        (void)checked_word(1);
    }
    std::vector<Sample> iq(payloads.size() * p.block_samples());
    if (common) common->resize(iq.size());
    for (std::size_t i = 0; i < payloads.size(); ++i) {
        auto word = checked_word(i);
        modulate_into(p, word.schedule, word.payload,
                      std::span(iq).subspan(i * p.block_samples(), p.block_samples()), 1.f, word.adjacent);
        if (common) {
            for (auto& tone : word.schedule.tones) tone.phase_quarters = 0;
            word.adjacent.previous_tone.phase_quarters = word.adjacent.next_tone.phase_quarters = 0;
            modulate_into(p, word.schedule, word.payload,
                          std::span(*common).subspan(i * p.block_samples(), p.block_samples()), 1.f, word.adjacent);
        }
    }
    return iq;
}

void guarded_search(const Profile& p, Search& s) {
    s.carrier_radius_hz = p.position_count() == 64 ? 144.28f : 291.16f;
    s.spread_bins = 11;
    s.carrier_slew_hz_per_second = .05f;
    s.wide_offset_guard_hz = 51. + s.spread_bins * p.mfsk_frequency_bin_hz() - s.carrier_radius_hz;
    s.spread = s.mfsk_offset_windows = s.keep_detector = s.keep_tone_scope = true;
    check(s.mfsk_windows() == 6, "Guarded search lost one or more frequency windows");
}

void check_restart(const Profile& p, const Crypto& key, std::span<const std::uint16_t> payloads) {
    const auto initial = utc_data_start_at_or_after(opening, p);
    const auto iq = transmit(p, key, payloads, initial);
    Search search{.quiet_slots = 1, .carrier_radius_hz = 0, .workers = 2, .compute = Compute::cpu,
                  .keep_detector = true, .spread = false, .keep_tone_scope = true};
    search.acquisition_window_samples = 800;
    const bool wide = p.copies == 8 && payloads.size() == 7;
    if (wide) guarded_search(p, search);
    Receiver rx(p, key, search);
    check(rx.processing().acquisition_fill_samples >= p.mfsk_history_span(),
          "Blind exposure started before the group history was available");
    rx.set_capture_utc(initial);
    const auto first_depth = expected_group(p, payloads.size(), 0).depth;
    const auto early = rx.push(std::span(iq).first(std::min(3u, first_depth - 1) * p.block_samples()));
    check(std::ranges::none_of(early, [](const Receipt& r) {
        return r.decision == Decision::complete || r.decision == Decision::data;
    }), "Receiver released a partial interleaved group");
    const auto lost = rx.skip_input(p.block_samples());
    check(!lost || lost->decision == Decision::uncertain, "A capture gap acted as scored quiet");

    // Restart from a freshly dated opening with a physical arrival offset.
    // Retaining prior spectral evidence would mix two independent streams.
    const auto restart = utc_data_start_at_or_after(initial + 5 * p.utc_slot(), p);
    const auto fresh = transmit(p, key, payloads, restart);
    rx.set_capture_utc(restart - 20ms);
    std::vector<Sample> capture(160 + fresh.size() + p.mfsk_history_span() + 2048);
    std::copy(fresh.begin(), fresh.end(), capture.begin() + 160);
    if (wide)
        for (std::size_t i = 0; i < fresh.size(); ++i)
            capture[i + 160] *= Sample(std::polar(1., 2. * std::numbers::pi * 232. * i / p.iq_rate_hz()));
    std::mt19937 random(7788);
    std::normal_distribution<float> noise(0, .001f);
    for (auto& z : capture) z += Sample{noise(random), noise(random)};
    std::size_t decoded = 0;
    unsigned completions = 0;
    for (const auto& r : rx.push(capture)) {
        if (r.decision == Decision::data) {
            check(!completions && decoded < payloads.size() && r.payload == payloads[decoded] &&
                  r.ordinal == utc_transmit_word_address(p, restart, decoded) && (decoded || r.acquired),
                  "Reacquisition after an interrupted group lost UTC lock or DATA");
            check_layout(p, r, payloads.size(), decoded);
            const auto [first, depth] = expected_group(p, payloads.size(), decoded);
            const auto lane = decoded - first;
            const auto step = (p.mfsk_interleaved_tone(lane, symbols, depth) -
                               p.mfsk_interleaved_tone(lane, 0, depth)) * p.tone_samples();
            check(r.detector.size() == p.tone_count() && r.scope_tones.size() == p.tone_count() &&
                  r.scope_tones[symbols].first_sample == r.scope_tones.front().first_sample + step,
                  "Tracked tone scope used a contiguous copy instead of its physical position");
            for (std::size_t j = 0; j < p.tone_count(); ++j)
                check(r.detector[j].position == r.scope_tones[j].position && r.scope_tones[j].slot == j,
                      "Tracked detector and measured tone disagreed after deinterleaving");
            ++decoded;
        }
        if (r.decision == Decision::complete) {
            check(decoded == payloads.size(), "Reacquisition used the previous capture as physical quiet");
            ++completions;
        }
    }
    check(rx.processing().input_gaps == 1 && decoded == payloads.size() && completions == 1,
          "Blind UTC restart after a capture gap failed");
}

enum class Trial { steady, rs44, erased_lane, unit_look_energy };
struct Blackout {
    std::size_t start = 0, samples = 0, period = 0;

    bool covers(std::size_t i) const {
        if (period) i %= period;
        return i >= start && i - start < samples;
    }
};

// Apply the fitted fades in physical time. The actual receiver must recover
// the order from the on-air signal with no advance knowledge of message size.
void receive(const Profile& p, const Crypto& key, std::span<const Sample> tx,
             std::span<const std::uint16_t> expected, unsigned seed, unsigned quiet_slots,
             Trial trial = Trial::steady, Blackout blackout = {}, double energy_per_look = 1.) {
    const auto block = p.block_samples();
    Search search{.first_ordinal = utc_transmit_word_address(p, opening, 0), .ordinal_count = 1,
                  .quiet_slots = quiet_slots, .carrier_radius_hz = 0, .workers = 2,
                  .compute = Compute::cpu, .keep_detector = false, .spread = false,
                  .configured_start = true, .configured_utc_opening = utc_opening_address(opening, p)};
    Receiver rx(p, key, search);
    rx.set_capture_utc(opening);
    double power = 0;
    for (const auto sample : tx) power += std::norm(sample);
    power /= tx.size();
    check(std::isfinite(power) && power > 0, "No energy in native interleaved modulation");

    // Capture beyond the last DATA sample so a following group can be ruled
    // out through observed quiet. This adds no transmitted tones.
    std::mt19937 random(seed);
    const bool normalized = trial == Trial::rs44 || trial == Trial::unit_look_energy || blackout.samples;
    std::normal_distribution<float> gaussian(0, normalized ? .70710678f : .1f);
    const float steady_gain = normalized ? float(std::sqrt(energy_per_look / (128. * power))) : 1.f;
    std::vector<Sample> capture(tx.size() + p.receive_tail_slots(expected.size(), quiet_slots) * block + 2048);
    for (std::size_t i = 0; i < capture.size(); ++i) {
        capture[i] = {gaussian(random), gaussian(random)};
        if (i >= tx.size() || blackout.covers(i)) continue;
        const auto gain = trial == Trial::rs44 ? float(std::sqrt(excess.at(i / block) / (128. * power))) : steady_gain;
        capture[i] += tx[i] * gain;
    }
    std::size_t next_word = 0;
    unsigned completions = 0, quiet = 0;
    const auto erased = expected_group(p, expected.size(), expected.size() - 1).first;
    for (std::size_t pos = 0; pos < capture.size();) {
        const auto part = std::span(capture).subspan(pos, std::min<std::size_t>(16000, capture.size() - pos));
        pos += part.size();
        for (const auto& r : rx.push(part)) {
            if (trial == Trial::erased_lane && next_word == erased) {
                check(r.decision == Decision::uncertain && !r.payload &&
                      r.ordinal == utc_transmit_word_address(p, opening, next_word),
                      "Missing first lane of group two must be an erasure, never physical quiet");
                check_layout(p, r, expected.size(), next_word);
                ++next_word;
            } else if (r.decision == Decision::data) {
                check(!completions && next_word < expected.size() && r.payload == expected[next_word],
                      "Interleaved DATA lost a word or arrived out of order");
                check(r.ordinal == utc_transmit_word_address(p, opening, next_word),
                      "Interleaved DATA lost its logical UTC address");
                check_layout(p, r, expected.size(), next_word);
                const auto [first, depth] = expected_group(p, expected.size(), next_word);
                check(pos >= (first + depth) * block && quiet == 0,
                      "Receiver mistook one strong copy for a contiguous short message");
                ++next_word;
            } else if (r.decision == Decision::quiet && !completions) {
                ++quiet;
                check(next_word == expected.size() && pos >= tx.size() + quiet * block,
                      "Quiet committed before the required physical samples");
            } else if (r.decision == Decision::complete) {
                if (next_word != expected.size() || quiet + 1 != quiet_slots || pos < tx.size() + quiet_slots * block)
                    throw std::runtime_error("Premature completion after " + std::to_string(next_word) +
                                             " of " + std::to_string(expected.size()) + " DATA words");
                ++completions;
            }
        }
    }
    check(next_word == expected.size() && completions == 1 && rx.processing().input_gaps == 0,
          "Interleaved reception did not finish exactly once without gaps");
}

// Cross-check every pair including the dense grid's odd multiples of
// 31.25 Hz. Integrate the two halves independently of the CPU phase table.
void check_glide_energy() {
    for (auto wave : {Waveform::mid_15_31, Waveform::mid_15_62, Waveform::wide_125}) {
        Profile p{.waveform=wave, .coded_mfsk=true};
        for (unsigned looks : {1u, 2u, 4u, 10u, 160u}) {
            p.mfsk_looks = looks;
            const auto n = p.tone_samples();
            double loss = 0.;
            const int first = int(p.position_begin());
            const int last = first + int(p.position_extent()) - 1;
            for (int a = first; a <= last; a += int(p.position_stride()))
                for (int b = first; b <= last; b += int(p.position_stride())) {
                    const double jump = p.position_hz(b) - p.position_hz(a);
                    const double edge = std::max(std::abs(p.position_hz(a)), std::abs(p.position_hz(b)));
                    const double width = n >= 512 && (std::abs(jump) >= 1000. ||
                        (std::abs(jump) >= 500. && edge >= 750.)) ? 6. :
                        n >= 256 && std::abs(jump) >= 250. ? 3. : 1.5;
                    for (int raw = -3; raw <= 3; ++raw) {
                        const double q = std::remainder(double(raw), 4.);
                        const double middle = .5 * (p.position_hz(a) + p.position_hz(b));
                        double ms = width;
                        while (q && ms * (1400. - std::copysign(1., q) * middle) < 1000. + 500. * std::abs(q))
                            ms *= 2;
                        check(ms <= 6., "Phase turn cannot fit the coded grid");
                        for (int d = -24; d < 24; ++d) {
                            const double u = std::max(0., .5 - std::abs(d) / (8. * ms));
                            const double area = std::pow(u, 6) - 3. * std::pow(u, 5) + 2.5 * std::pow(u, 4);
                            const double turn = 6*std::pow(u,5) - 15*std::pow(u,4) + 10*std::pow(u,3);
                            const auto z = std::polar(1., 2. * std::numbers::pi *
                                (jump * ms * .001 * area + (d < 0 ? .25 : -.25) * q * turn));
                            check(std::abs(detail::mfsk_rotation(a, b, n, raw, d >= 0, std::abs(d)) - z) < 1.e-12,
                                  "Coded simulation changed the expected transition phase");
                            loss += (4 - std::abs(raw)) / 16. * (1. - z.real());
                        }
                    }
                }
            const double expected = std::pow(1. - loss / (n * p.position_count() * p.position_count()), 2);
            check(std::abs(detail::mfsk_glide_power(p) - expected) < 1.e-12 &&
                  detail::transition_support(p) == 24 && expected > .94,
                  "Planner omitted or mispriced the keyed glide loss");
            std::cout << "glide positions=" << p.position_count() << " samples=" << n
                      << " loss_db=" << -10. * std::log10(expected) << '\n';
        }
    }
}

// Hypothetical SSB transmit filter, 100 Hz half-cosine skirts at 300
// and 2700 Hz. Keep the actual complex waveform for the receiver. Return
// the mean power allowed by a shared peak limit, before erasing samples.
double filter_at_equal_peak(std::vector<Sample>& x, const Profile& p) {
    namespace fft = datapump::modem::detail::search_fft;
    const auto count = x.size();
    x.resize(std::bit_ceil(count + 2 * p.iq_rate()));
    const fft::FloatPlan plan(x.size());
    fft::fft(x, false, plan);
    for (std::size_t i = 0; i < x.size(); ++i) {
        const auto bin = i < x.size()/2 ? double(i) : double(i) - x.size();
        const double hz = p.transmit_audio_center_hz() + bin * p.iq_rate() / x.size();
        const double edge = std::min(hz - 300., 2700. - hz);
        x[i] *= float(.5 + .5 * std::sin(std::numbers::pi * std::clamp(edge / 100., -.5, .5)));
    }
    fft::fft(x, true, plan);
    double peak = 0., sum = 0.;
    for (const auto z : x) peak = std::max(peak, double(std::norm(z)));
    x.resize(count);
    for (const auto z : x) sum += std::norm(z);
    return sum / count / peak;
}

// Sum visits at identical within-tone times. This is the fraction
// of finite-burst power on exact symbol harmonics, not an interception
// probability. A common phase on repeated visits concentrates power here.
double harmonic_fraction(std::span<const Sample> iq, unsigned samples) {
    std::vector<std::complex<double>> sums(samples);
    double energy = 0., lines = 0.;
    for (std::size_t i = 0; i < iq.size(); ++i) {
        sums[i % samples] += std::complex<double>(iq[i]);
        energy += std::norm(iq[i]);
    }
    for (const auto s : sums) lines += std::norm(s);
    return lines / (energy * (iq.size() / samples));
}

// A test-only short-pulse control on the same keyed DATA. Reconstruct
// just the two 24-sample shoulders, leaving every flat sample, train
// taper, physical interleave and carrier intact. Never offered for TX.
std::vector<Sample> short_control(const Profile& p, const Crypto& key, UtcTime start,
                                  std::span<const std::uint16_t> payloads, std::vector<Sample> iq) {
    detail::TransmissionWordContext tx(p, key, utc_transmit_word_address(p, start, 0),
                                       utc_opening_address(start, p), payloads);
    DataTone previous{};
    std::size_t at = 0;
    for (std::size_t index = 0; index < payloads.size(); ++index) {
        const auto w = tx.prepare(index);
        for (const auto& scheduled : w.schedule.tones) {
            const auto current = selected_tone(scheduled, w.payload ^ w.schedule.word_mask);
            if (at) {
                detail::ToneGlide glide(p, previous.position, current.position,
                    int(current.phase_quarters) - previous.phase_quarters, p.iq_rate());
                glide.width = .0015 * p.iq_rate();
                for (int d = -24; d < 24; ++d) {
                    const auto& tone = d < 0 ? previous : current;
                    const double flat = (first_bin + int(tone.position)) * d / double(cell_samples)
                                        + .25 * tone.phase_quarters;
                    const auto shift = detail::glide_phase(int(current.position) - previous.position,
                        glide, d >= 0, std::abs(d), p.bin_spacing_hz(), p.iq_rate());
                    iq[at + d] = Sample(std::polar(1., 2.*std::numbers::pi*flat + shift));
                }
            }
            previous = current;
            at += p.tone_samples();
        }
    }
    return iq;
}

void check_glide_reception() {
    Profile p{.copies=8, .address_mode=AddressMode::utc, .waveform=Waveform::mid_15_62,
              .audio_carrier_hz=1650., .rf_shift_hz=435278350., .absolute_carrier_hz=435280000.,
              .coded_mfsk=true, .mfsk_looks=4};
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 5> words{713, 82, 1001, 419, 267};
    std::vector<Sample> common;
    auto adaptive = transmit(p, key, words, opening, &common);
    check(adaptive.size() == p.block_samples()*words.size(), "Keyed turns lengthened transmission");
    const auto lines = harmonic_fraction(adaptive, p.tone_samples());
    const auto reference_lines = harmonic_fraction(common, p.tone_samples());
    check(lines < .005 && reference_lines > 20 * lines, "Keyed turns lost spectral spreading");
    std::cout << "train line fraction common=" << reference_lines << " keyed=" << lines << '\n';
    // No extra search or signalled mode. Test a half-page fade and a cycling relay.
    receive(p, key, adaptive, words, 501, satellite_quiet_slots, Trial::unit_look_energy,
            {adaptive.size()/4, adaptive.size()/2, 0});
    receive(p, key, adaptive, words, 501, satellite_quiet_slots, Trial::unit_look_energy,
            {0, 40000, 56000}, 1.8);
    auto fixed = short_control(p, key, opening, words, adaptive);
    const auto before = filter_at_equal_peak(fixed, p);
    const auto after = filter_at_equal_peak(adaptive, p);
    std::cout << "64 ms filtered mean/peak " << before << " -> " << after
              << " gain_db=" << 10.*std::log10(after/before) << '\n';
    check(before > 0. && after <= 1. && 10.*std::log10(after/before) > .45,
          "The keyed pulse lost the 64 ms peak-limited benefit");
    receive(p, key, adaptive, words, 501, satellite_quiet_slots, Trial::unit_look_energy,
            {0, 40000, 56000}, 1.8 * after);

    // Check the longer-hold extension independently of the measured clip.
    // Use a different UTC train at the translated and untranslated centers.
    p.copies = 2;
    p.mfsk_looks = 10;
    const auto later = utc_data_start_at_or_after(opening + 61s, p);
    for (const auto center : {1531., 1775.}) {
        p.audio_carrier_hz = center;
        p.rf_shift_hz = *p.absolute_carrier_hz - center;
        auto shaped = transmit(p, key, words, later);
        const auto cost = -10. * std::log10(detail::mfsk_glide_power(p));
        auto control = short_control(p, key, later, words, shaped);
        const auto reference = filter_at_equal_peak(control, p);
        const auto usable = filter_at_equal_peak(shaped, p);
        std::cout << "160 ms filtered mean/peak " << reference << " -> " << usable
                  << " gain_db=" << 10.*std::log10(usable/reference) << '\n';
        // The top tone is already outside the modeled passband at
        // 1775 Hz. There the keyed waveform has almost no peak gain.
        check(cost > 0. && cost < .09 && reference > 0. && usable <= 1. &&
              10.*std::log10(usable/reference) > (center == 1531. ? .9 : 0.),
              "Longer holds lost their measured filtered headroom");
        std::cout << "glide 160 ms center=" << center << " mean/peak=" << usable
                  << " projection_cost_db=" << cost << '\n';
    }
}

// Bounded configured-opening checks, separate from both blind throughput
// and the exhaustive geometric placement bounds. One unit of signal energy
// per intact 128-sample look against complex noise of unit mean power.
void check_fade_sweep() {
    const Profile p{.copies = 40, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .audio_carrier_hz = 1650., .rf_shift_hz = 145979350., .absolute_carrier_hz = 145981000.,
                    .coded_mfsk = true, .mfsk_looks = 1};
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 15> data{
        1000, 253, 47, 615, 980, 250, 319, 792, 315, 0, 139, 93, 10, 1023, 35};
    const auto block = p.block_samples();
    check(p.iq_rate() == 8000 && p.tone_samples() == 128 && block == 163840 && p.mfsk_interleave_depth() == 7,
          "Fade sweep lost its 40-copy, 62.5 Bd geometry");
    unsigned cases = 0, decoded = 0;
    for (unsigned n = 2; n <= data.size(); ++n) {
        const auto payloads = std::span(data).first(n);
        const auto tx = transmit(p, key, payloads);
        const auto run = [&](std::size_t start, unsigned seconds) {
            const Blackout blackout{start, std::size_t(seconds) * p.iq_rate()};
            const auto seed = 852130u + cases;
            try {
                check(start + blackout.samples <= tx.size(), "Fade sweep outage extended beyond DATA");
                receive(p, key, tx, payloads, seed, satellite_quiet_slots, Trial::steady, blackout);
            } catch (const std::exception& error) {
                throw std::runtime_error("Fade sweep failed after " + std::to_string(cases) +
                    " passes, words=" + std::to_string(n) + " start_sample=" + std::to_string(start) +
                    " blackout_s=" + std::to_string(seconds) + " seed=" + std::to_string(seed) +
                    " error=" + error.what());
            }
            ++cases;
            decoded += n;
        };
        for (unsigned word = 0; word < n; ++word) run(word * block, 20);
        // Cross the first group transition where one exists. Otherwise
        // straddle the first two physical word slots of the single group.
        const auto d = expected_group(p, n, 0).depth;
        const auto boundary = (d == n ? 1u : d) * block;
        run(boundary - block / 2, 20);
        if (n == 13) {
            check(d == 6, "Long-fade check requires a 6+7 group transition");
            run(0, 60);
            run(boundary - 30 * p.iq_rate(), 60);
            run(tx.size() - 60 * p.iq_rate(), 60);
        }
        std::cout << "fade_sweep words=" << n << " passed_so_far=" << cases << std::endl;
    }
    check(cases == 136 && decoded == 1397, "Fade sweep did not cover all scheduled trials");
    std::cout << "fade_sweep passed=" << cases << " data=" << decoded
              << " completions=" << cases << " physical_quiet_slots=" << cases * satellite_quiet_slots
              << " aligned_20s=119 staggered_20s=14 long_60s=3" << std::endl;
}

// A one-word message cannot borrow airtime from another word. Hold its
// keyed waveform and received noise fixed and blank only the signal, at
// arbitrary sample boundaries. Include five actual quiet slots after DATA.
void check_pass_fades() {
    const Profile p{.copies = 44, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .audio_carrier_hz = 1650., .rf_shift_hz = 145979350., .absolute_carrier_hz = 145981000.,
                    .coded_mfsk = true, .mfsk_looks = 10};
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> data{173};
    const auto tx = transmit(p, key, data);
    const auto hz = std::size_t(p.iq_rate());
    check(hz == 8000 && p.tone_samples() == 1280 && tx.size() == 1'802'240 && p.mfsk_group(1, 0).depth == 1,
          "Single-word fade check lost its 225.28 s, 6.25 Bd geometry");
    struct Case { const char* name; Blackout fade; };
    const std::array cases{
        Case{"control", {}},
        Case{"60s-start", {0, 60 * hz}},
        Case{"60s-middle", {tx.size() / 2 - 30 * hz, 60 * hz}},
        Case{"60s-end", {tx.size() - 60 * hz, 60 * hz}},
        Case{"120s-middle", {tx.size() / 2 - 60 * hz, 120 * hz}},
        Case{"TO-108-start-on", {2 * hz, 5 * hz, 7 * hz}},
        Case{"TO-108-start-off", {0, 5 * hz, 7 * hz}},
    };
    for (const auto& [name, fade] : cases) {
        try {
            receive(p, key, tx, data, 471109, satellite_quiet_slots, Trial::unit_look_energy, fade);
        } catch (const std::exception& error) {
            throw std::runtime_error(std::string("Single-word fade check failed at ") + name + " · " + error.what());
        }
        std::cout << "pass_fades case=" << name << " payload=" << data[0]
                  << " quiet_slots=" << satellite_quiet_slots << " complete=1" << std::endl;
    }
    std::cout << "pass_fades passed=" << cases.size() << " word_s=" << double(tx.size()) / hz
              << " copies=" << p.copies << " seed=471109" << std::endl;
}

// Four complete lost words must not close a five-quiet-slot episode.
// The first possible transmission after the outage is itself interleaved.
void check_missing_group(const Profile& p, const Crypto& key) {
    constexpr std::array<std::uint16_t, 16> data{
        1000, 253, 47, 615, 980, 250, 319, 792, 315, 0, 139, 93, 10, 1023, 35, 217};
    static_assert(satellite_quiet_slots == 5);
    check(p.mfsk_group(data.size(), 0) == MfskGroup{0, 7} &&
          p.mfsk_group(data.size(), 7) == MfskGroup{7, 4} &&
          p.mfsk_group(data.size(), 11) == MfskGroup{11, 5}, "Expected a 7+4+5 interruption fixture");
    const auto block = p.block_samples();
    auto iq = transmit(p, key, data);
    std::fill_n(iq.begin() + 7 * block, 4 * block, Sample{});
    iq.resize(iq.size() + p.receive_quiet_span(satellite_quiet_slots) * block);
    std::mt19937 random(332149);
    std::normal_distribution<float> noise(0, .1f);
    for (auto& sample : iq) sample += Sample{noise(random), noise(random)};
    Search s{.first_ordinal = utc_transmit_word_address(p, opening, 0), .ordinal_count = 1,
             .quiet_slots = satellite_quiet_slots, .carrier_radius_hz = 0, .workers = 2,
             .compute = Compute::cpu, .keep_detector = false, .spread = false,
             .configured_start = true, .configured_utc_opening = utc_opening_address(opening, p)};
    Receiver rx(p, key, s);
    rx.set_capture_utc(opening);
    std::size_t slot = 0;
    for (std::size_t pos = 0; pos < iq.size(); pos += block) {
        for (const auto& r : rx.push(std::span(iq).subspan(pos, block))) {
            if (slot < 7 || (slot >= 11 && slot < data.size())) {
                check(r.decision == Decision::data && r.payload == data[slot] &&
                      r.ordinal == utc_transmit_word_address(p, opening, slot),
                      "Losing the middle group hid or reordered surviving DATA");
                check_layout(p, r, data.size(), slot);
            } else {
                const bool last = slot + 1 == data.size() + satellite_quiet_slots;
                check(!r.payload && r.decision == (last ? Decision::complete : Decision::quiet) &&
                      r.scored_through >= (slot + 1) * block && r.scored_through <= pos + block,
                      "Four lost words closed early or an ending quiet slot was not physically scored");
            }
            ++slot;
        }
    }
    check(slot == data.size() + satellite_quiet_slots && !rx.processing().input_gaps,
          "Missing or extra receiver decisions across a complete group outage");
}

void check_periodic_relay(const Crypto& key, bool agreed = false) {
    // A separate blind acquisition exercises the normal simulation renderer
    // and real UTC timing search. TO-108 can relay only two seconds in seven.
    // At 31.25 Bd a fixed stride would revisit a lane every 7.168 seconds.
    Profile p{.copies = 14, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .audio_carrier_hz = 1650., .rf_shift_hz = 435278350., .absolute_carrier_hz = 435280000.,
                    .coded_mfsk = true, .mfsk_looks = 2};
    Search search{.quiet_slots = satellite_quiet_slots, .carrier_radius_hz = 0, .workers = 2,
                  .compute = Compute::cpu, .keep_detector = false, .spread = false};
    search.acquisition_window_samples = 800;
    Simulation sim{.channel = Channel::flat, .block_en0_db = 43., .seed = 44881,
                   .carrier_hz = 0., .drift_hz_per_second = 0., .clock_ppm = 0., .arrival_seconds = .04,
                   .delay_ms = 0., .spread_hz = 0., .scheduled_data_utc = opening};
    constexpr std::array<std::uint16_t, 9> data{1000, 253, 47, 615, 980, 250, 319, 792, 315};
    // Exercise an agreed layout beyond the blind width limit using the
    // production clock resampler, periodic gate and both signs of slip.
    std::array<std::uint16_t, 33> longer{};
    if (agreed) {
        p.mfsk_message_words = longer.size();
        p.copies = 5;
        for (unsigned i=0; i<longer.size(); ++i) longer[i] = (173u + i*137u) & 1023u;
    }
    for (double phase : {2.5, 5.75, 3.25}) {
        if (agreed && phase == 3.25) break;
        const auto payloads = agreed ? std::span<const std::uint16_t>(longer) :
            std::span(data).first(phase == 3.25 ? data.size() : message.size());
        search.clock_trial_ppm = 100;
        sim.clock_ppm = phase == 2.5 ? -75. : 75.;
        sim.courtesy = phase == 2.5 ? AveragePower::voice : AveragePower::full;
        sim.relay_cycle = SimulationRelayCycle{7., 2., phase};
        std::size_t decoded = 0;
        unsigned quiet = 0, completions = 0;
        const auto stats = simulate(p, key, search, payloads, sim, [&](SessionUpdate update) {
            for (const auto& r : update.receipts) {
                if (r.decision == Decision::data) {
                    check(!completions && decoded < payloads.size() && r.payload == payloads[decoded],
                          "TO-108 lost or reordered DATA during the periodic outage");
                    check_layout(p, r, payloads.size(), decoded);
                    ++decoded;
                    quiet = 0;
                } else if (r.decision == Decision::quiet) ++quiet;
                else if (r.decision == Decision::uncertain) quiet = 0;
                else if (r.decision == Decision::complete) {
                    check(decoded == payloads.size() && quiet + 1 == satellite_quiet_slots,
                          "TO-108 completed with missing DATA or missing scored quiet");
                    ++completions;
                }
            }
        });
        check(decoded == payloads.size() && completions == 1 && !stats.input_gaps,
              "TO-108 blind UTC simulation did not recover the complete message");
    }
}

// In blind UTC acquisition the same address can appear in more than
// one lane's search. No translation should make the order of visits in
// one lane look like the other. Count exact coincidences at every
// displacement, separately for every round of the longest short profile.
void check_lane_ambiguity() {
    constexpr Profile p{.copies=256,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=1};
    constexpr int span = 7 * symbols;
    for (unsigned round = 0; round < p.copies; ++round) {
        std::array<std::array<int,symbols>,28> offsets{};
        std::array<unsigned,28> widths{};
        unsigned count = 0;
        for (unsigned depth = 1; depth <= 7; ++depth) {
            for (unsigned lane = 0; lane < depth; ++lane) {
                widths[count] = depth;
                auto& row = offsets[count];
                for (unsigned i = 0; i < symbols; ++i)
                    row[i] = int(p.mfsk_interleaved_tone(lane,round*symbols+i,depth) - round*symbols*depth);
                for (unsigned other = 0; other < count; ++other) {
                    std::array<unsigned char,2*span> matches{};
                    for (unsigned i = 0; i < symbols; ++i) {
                        const auto index = span + row[i] - offsets[other][i];
                        check(++matches.at(index) <= (depth == widths[other] ? 3 : 9),
                              "A shifted MFSK lane can impersonate another layout");
                    }
                }
                ++count;
            }
        }
    }
}

void check_clock_work() {
    Profile p{.copies = 7, .waveform = Waveform::mid_15_62, .coded_mfsk = true, .mfsk_looks = 1};
    for (unsigned c : {1u, 2u, 6u, 7u, 8u, 9u, 40u, 66u, 80u, 160u}) {
        p.copies = c;
        const auto limit = p.mfsk_interleave_depth();
        unsigned sum = 0, previous = 0;
        for (unsigned d = 1; d <= limit; ++d) {
            const auto trials = p.mfsk_slopes_for(100, d);
            const auto slip = p.max_word_samples() * d * 100. / (1.e6 - 100.) / p.mfsk_projection_step();
            check(trials % 2 && trials >= previous && trials <= Profile::mfsk_clock_trials &&
                  (trials > 1 || slip <= .5) && p.mfsk_slopes_for(0, d) == 1,
                  "MFSK clock grid lost its center, displacement coverage or public bound");
            if (limit > 1 && trials > 1)
                check(slip / (trials - 1) <= 1.5, "Clock grid undercovers an intermediate layout");
            previous = trials;
            sum += trials;
        }
        check(p.mfsk_search_count(100) == sum && p.mfsk_search_count(0) == limit,
              "Blind search charge omitted a legal depth or clock trial");
    }
    const Search clock{.clock_trial_ppm = 100};
    p.copies = 7;
    const auto layouts = Search{}.energy_cutoff_for(p, true);
    check(clock.energy_cutoff_for(p, true) > layouts,
          "Acquisition ignored the extra clocks in a long block with a one-clock short layout");
    p.copies = 1;
    check(p.mfsk_interleave_depth() == 32 && p.mfsk_search_count(100) == 32,
          "Single-copy acquisition omitted possible tone-striped layouts");
    p.mfsk_looks = 160;
    p.copies = 173;
    check(p.mfsk_interleave_depth() == 1 && p.mfsk_history_span() == p.max_word_samples() &&
          p.mfsk_search_count(100) == p.mfsk_slopes(100, false),
          "Hours-long coded words must keep a single acquisition and history");
    for (unsigned hop : {32u, 64u, 128u, 256u}) {
        constexpr auto base = std::uint64_t{1} << 54;
        check(detail::mfsk_row_index(base + hop / 2, 1., 0, hop) == base / hop &&
              detail::mfsk_row_index(base + hop / 2 + 1, 1., 0, hop) == base / hop + 1,
              "Late-stream clock selection lost a half-hop boundary");
        for (int ppm = -100; ppm <= 100; ppm += 25) {
            const auto scale = 1. / (1. + ppm * 1.e-6);
            for (unsigned t : {0u, 128u, 4096u, 80000u, 1146752u})
                check(detail::mfsk_row_index(base + 7, scale, t, hop) ==
                      base / hop + detail::mfsk_row_index(7, scale, t, hop),
                      "Long capture changed an equivalent clock trial");
        }
    }
}

void measure_blind(unsigned copies, Waveform waveform, Compute compute, unsigned periods = 2,
                   unsigned agreed = 0) {
    const Profile p{.copies = copies, .address_mode = AddressMode::utc, .waveform = waveform,
                    .audio_carrier_hz = 1650., .rf_shift_hz = 145979350., .absolute_carrier_hz = 145981000.,
                    .coded_mfsk = true, .mfsk_looks = 1, .mfsk_message_words = agreed};
    Search s;
    s.clock_trial_ppm = 100;
    guarded_search(p, s);
    datapump::matrix::test::measure_blind(p, s, compute, periods);
}

void check_scoring(bool devices, std::span<const std::uint16_t> data) {
    // Hold FFT arithmetic and capture fixed. Only the scoring assignment
    // changes. A projected row alone is not evidence of device scoring.
    const auto key = Crypto::amateur();
    const Profile p{.copies = 8, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .audio_carrier_hz = 1650., .rf_shift_hz = 145979350., .absolute_carrier_hz = 145981000.,
                    .coded_mfsk = true, .mfsk_looks = 1};
    const auto start = utc_data_start_at_or_after(opening, p);
    const auto tx = transmit(p, key, data, start);
    for (const bool wide : {false, true}) {
        Search s{.quiet_slots = satellite_quiet_slots, .carrier_radius_hz = 0, .workers = 4,
                 .keep_detector = false, .spread = false, .acquisition_window_samples = 800,
                 .clock_trial_ppm = 100, .projection_compute = StageCompute::cpu};
        if (wide) guarded_search(p, s);
        const auto tail = p.receive_tail_slots(data.size(), satellite_quiet_slots);
        std::vector<Sample> capture(160 + tx.size() + tail * p.block_samples() + 2048);
        std::mt19937 random(7788);
        std::normal_distribution<float> noise(0, .001f);
        for (auto& z : capture) z = {noise(random), noise(random)};
        for (std::size_t i = 0; i < tx.size(); ++i) {
            const auto phase = 2. * std::numbers::pi * (wide ? 232. : 0.) * i / p.iq_rate_hz();
            capture[i + 160] += tx[i] * Sample(std::polar(1., phase));
        }
        std::vector<Receipt> reference;
        for (const auto compute : {Compute::cpu, Compute::cpu, Compute::gpu, Compute::automatic}) {
            if (compute != Compute::cpu && !devices) continue;
            const bool baseline = reference.empty();
            s.coarse_group_batching = !baseline;
            s.compute = compute;
            Receiver rx(p, key, s);
            rx.set_capture_utc(start - 20ms);
            std::size_t decoded = 0, count = 0;
            for (std::size_t i = 0; i < capture.size(); i += 4096) {
                const auto block = std::span(capture).subspan(i, std::min<std::size_t>(4096, capture.size() - i));
                for (const auto& r : rx.push(block)) {
                    if (count < data.size()) {
                        check(r.decision == Decision::data && r.payload == data[count] &&
                              r.ordinal == utc_transmit_word_address(p, start, count),
                              "Scoring comparison failed to recover the interleaved DATA");
                        check_layout(p, r, data.size(), count);
                        ++decoded;
                    } else {
                        const auto last = data.size() + satellite_quiet_slots - 1;
                        check(count <= last && r.decision == (count == last ? Decision::complete : Decision::quiet),
                              "Scoring comparison did not wait for scored physical quiet");
                    }
                    if (baseline) reference.push_back(r);
                    else {
                        const auto& host = reference.at(count);
                        check(host.mfsk_depth == r.mfsk_depth && host.mfsk_lane == r.mfsk_lane &&
                              host.first_sample == r.first_sample &&
                              host.scored_through == r.scored_through && host.clock_ppm == r.clock_ppm &&
                              std::abs(host.score - r.score) < .001f,
                              "Batching or device scoring changed an MFSK decision, clock, timing or score");
                    }
                    ++count;
                }
            }
            const auto work = rx.processing();
            check((work.coarse_groups_batched != 0) == !baseline,
                  "MFSK blind scoring did not exercise the selected grouping");
            std::cout << "compute=" << datapump::matrix::test::compute_label(compute)
                      << " words=" << data.size() << " windows=" << s.mfsk_windows() << " decisions=" << count
                      << " batched=" << work.coarse_groups_batched
                      << " cpu_units=" << work.cpu.units << " gpu_units=" << work.gpu.units
                      << " audits=" << work.scoring_audits << " audit_failures=" << work.scoring_audit_failures
                      << " device=" << work.device << " status=" << work.device_status << std::endl;
            check(decoded == data.size() && count == data.size() + satellite_quiet_slots &&
                  !work.input_gaps && work.received == capture.size() && !work.scoring_audit_failures &&
                  !work.projection_vulkan.assignments && (work.cpu.units || work.gpu.units),
                  "Incomplete or unaudited MFSK comparison");
            check(compute != Compute::cpu || !work.gpu_assignments(), "CPU comparison dispatched to a device");
            check(compute != Compute::gpu || (work.gpu.units && work.scoring_audits && !work.device.empty() &&
                  std::ranges::any_of(work.adapters, [](const AdapterWork& a) { return a.energy.units > 0; })),
                  "Required GPU comparison lacks physical scoring assignments");
        }
    }
}

void check_scoring(bool devices) {
    constexpr std::array<std::uint16_t, 9> balanced{1000, 253, 47, 615, 980, 250, 319, 792, 315};
    check_scoring(devices, balanced); // A complete nine-lane span.
    check_scoring(devices, message);  // Full seven-way acquisition.
}

void check_interleaving() {
    const Profile p{.copies = 40, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .audio_carrier_hz = 1650., .rf_shift_hz = 145979350., .absolute_carrier_hz = 145981000.,
                    .coded_mfsk = true, .mfsk_looks = 1};
    const auto key = Crypto::amateur();
    const auto tx = transmit(p, key, message);
    check(p.tone_samples() == 128 && tx.size() == 1'146'880 && p.iq_rate() == 8000,
          "RS-44 DATA must occupy 143.36 s without extra tones");
    for (const unsigned seed : {471103u, 471104u}) receive(p, key, tx, message, seed, 1, Trial::rs44);

    // Short messages and every possible residue. The receiver sees the
    // same opening, with no independently supplied tail length.
    constexpr std::array<std::uint16_t, 15> tail{
        1000, 253, 47, 615, 980, 250, 319, 792, 315, 0, 139, 93, 10, 1023, 35};
    auto hf = p;
    hf.copies = 20; // Keep the 7+4+5 continuation and whole-group loss regression.
    check_missing_group(hf, key);
    // A strong in-place first copy used to admit the short-tail hypothesis.
    // Exercise it at both the configured opening and the second boundary.
    for (const auto n : {14u, 9u}) {
        const auto two_groups = std::span(tail).first(n);
        auto strong = transmit(hf, key, two_groups);
        receive(hf, key, strong, two_groups, 15317, satellite_quiet_slots);
        // Erase lane zero of the second group in physical time. A miss on
        // that lane must not hide the remaining lanes or close the message.
        const auto [first, depth] = expected_group(hf, n, n - 1);
        for (std::size_t i = 0; i < hf.tone_count(); ++i) {
            const auto pos = first * hf.block_samples() + hf.mfsk_interleaved_tone(0, i, depth) * hf.tone_samples();
            std::fill_n(strong.begin() + pos, hf.tone_samples(), Sample{});
        }
        receive(hf, key, strong, two_groups, 15317, satellite_quiet_slots, Trial::erased_lane);
    }
    hf.copies = 8;
    hf.rf_shift_hz = 14'074'000.;
    hf.absolute_carrier_hz = hf.rf_shift_hz + *hf.audio_carrier_hz;
    const auto w = hf.block_samples();
    for (std::size_t n = 1; n <= tail.size(); ++n) {
        const auto payloads = std::span(tail).first(n);
        auto outage = transmit(hf, key, payloads);
        // Blank the entire final physical word. A singleton has no other
        // airtime. The 13-word holdout also loses a word in its first group.
        if (n > 1) std::fill_n(outage.begin() + (n - 1) * w, w, Sample{});
        if (n == 13) std::fill_n(outage.begin() + 3 * w, w, Sample{});
        receive(hf, key, outage, payloads, n == 13 ? 34777 : 0, 2);
    }
    // Keep the earlier interior two-fade holdout as well as the terminal
    // outage cases. All thirteen lanes now span both outages.
    const auto thirteen = std::span(tail).first(13);
    auto interior = transmit(hf, key, thirteen);
    std::fill_n(interior.begin() + 3 * w, w, Sample{});
    std::fill_n(interior.begin() + 11 * w + w / 4, w / 2, Sample{});
    receive(hf, key, interior, thirteen, 34777, 2);
    // A two-copy train can now spread three words over all its airtime.
    hf.copies = 2;
    const auto pair = std::span(tail).first(2);
    auto middle = transmit(hf, key, pair);
    std::fill_n(middle.begin() + hf.block_samples() / 2, hf.block_samples(), Sample{});
    receive(hf, key, middle, pair, 15212, 1);
    const auto three = std::span(tail).first(3);
    receive(hf, key, transmit(hf, key, three), three, 276, 1);
    hf.copies = 1;
    for (const auto n : {2u, 3u, 7u, 9u}) {
        const auto one = std::span(tail).first(n);
        receive(hf, key, transmit(hf, key, one), one, 371 + n, 2);
    }
    // At the projected-history limit a three-word message ends in
    // a singleton. It must still follow the striped pair and close.
    hf.copies = 96;
    check(hf.mfsk_interleave_depth() == 2 && hf.mfsk_group(3, 2).depth == 1,
          "Expected a two-lane group with an odd singleton tail");
    receive(hf, key, transmit(hf, key, three), three, 276, 2);
    for (const auto copies : {7u, 8u}) {
        hf.copies = copies;
        for (const auto n : {2u, 7u, 9u, 14u}) check_restart(hf, key, std::span(tail).first(n));
    }
    check_periodic_relay(key);
}
#include "matrix_message_fades.hpp"
#include "matrix_late_page.hpp"
#include "matrix_deep_replay.hpp"
#include "matrix_deep_history.hpp"
#include "matrix_long_interleave.hpp"
#include "matrix_interleave_large_ring.hpp"
} // namespace

int main(int argc, char** argv) {
    try {
        const bool stress = argc == 3 && std::string_view(argv[2]) == "--stress";
        const bool compare = argc == 3 && std::string_view(argv[2]) == "--compare-widths";
        const bool hours = argc == 3 && std::string_view(argv[2]) == "--hours";
        const bool boundary = argc == 3 && std::string_view(argv[2]) == "--boundary";
        if (const auto compute = datapump::matrix::test::timing_compute(argc - int(stress || compare || hours || boundary), argv)) {
            if (hours || boundary) {
                LinkInputs in{.transmit_dbm=40., .path_loss_db=197., .shift_hz=14074000.,
                    .baseband_oscillator="crystal", .shift_oscillator="ic-7100", .spread="hf-best"};
                in.mfsk_message_words = boundary ? 23 : 358;
                const auto plan = plan_link(in, Profile{.address_mode=AddressMode::utc});
                check(plan.fits && plan.profile.mfsk_message_words == in.mfsk_message_words &&
                      (boundary || plan.word_seconds * in.mfsk_message_words >= 7200.),
                      "Long blind timing fixture lost its admitted span");
                auto search = plan.search;
                search.compute = *compute;
                search.keep_detector = search.keep_tone_scope = true;
                search.workspace_bytes = workspace_budget_bytes();
                check_operation_workspace(plan.profile, search);
                const auto workers = search.workers ? search.workers :
                    2 * datapump::execution::host_resources(false).hardware_threads;
                const WorkspaceUse host{.workers=workers, .worker_stack_bytes=datapump::execution::worker_stack_bytes()};
                if (boundary) {
                    time_repeated_span(plan.profile, search, workers);
                    return 0;
                }
                std::cout << "hours_words=" << in.mfsk_message_words << " work=" << plan.estimated_receiver_work
                          << " seconds=" << plan.word_seconds * in.mfsk_message_words
                          << " history_samples=" << plan.profile.mfsk_history_span()
                          << " host_workspace=" << estimate_workspace_bytes(plan.profile, search, host) << std::endl;
                datapump::matrix::test::measure_blind(plan.profile, search, *compute, 5);
                return 0;
            }
            if (compare) {
                // Same clock, RF, six search windows and physical onset
                // uncertainty. Only prior knowledge of the layout changes.
                for (unsigned agreed : {0u, 8u})
                    measure_blind(40, Waveform::mid_15_62, *compute, 5, agreed);
                return 0;
            }
            if (stress) {
                measure_blind(66, Waveform::mid_15_62, *compute, 10);
                return 0;
            }
            for (unsigned copies : {7u, 40u, 66u}) measure_blind(copies, Waveform::mid_15_62, *compute);
            measure_blind(33, Waveform::mid_15_31, *compute);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--check-gpu") {
            check_scoring(true);
            check_large_ring();
            return 0;
        }
        if (argc == 2 && (std::string_view(argv[1]) == "--late-page" || std::string_view(argv[1]) == "--late-console")) {
            if (std::string_view(argv[1]) == "--late-page") {
                late_page_plans();
                late_page_checks();
                late_reopening_check();
            }
            late_link_check(false, false, 180., "hf-moderate");
            late_link_check(false, false, 185., "hf-midlatitude-moderate");
            late_link_check(false, false, 193., "hf-best");
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--late-hf") {
            deep_history_check();
            deep_offset_check();
            deep_onset_check();
            deep_hf_interleave_replay();
            deep_hf_interleave_replay(Compute::cpu, 100, 3, -95., 8.);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--late-deep") {
            late_link_check(false, true);
            // Auto now uses a slower rate at 203 dB. Exercise the wider
            // clock search as well, on the first plan beyond 11 slopes.
            late_link_check(false, true, 205.);
            return 0;
        }
        if (argc == 2 && (std::string_view(argv[1]) == "--late-link" || std::string_view(argv[1]) == "--late-train")) {
            late_link_check(std::string_view(argv[1]) == "--late-train");
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--late-pass") {
            late_page_checks(false, Compute::cpu, true);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--late-margin") {
            late_page_checks(true);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--late-gpu") {
            deep_hf_interleave_replay(Compute::gpu);
            late_page_checks(false, Compute::gpu);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--message-hours") {
            check_message_hours();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--message-margin") {
            check_message_margin();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--message-fades") {
            check_message_fades();
            check_message_fades(true);
            check_periodic_relay(Crypto::amateur(), true);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--glide") {
            check_glide_energy();
            check_glide_reception();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--fade-sweep") {
            check_fade_sweep();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--long-fades") {
            check_long_interleave();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--pass-fades") {
            check_pass_fades();
            return 0;
        }
        check(argc == 1, "Expected no arguments, --glide, --check-gpu, --late-page, --late-console, --late-margin, --late-pass, --late-link, --late-hf, --late-deep, --late-train, --late-gpu, --message-fades, --message-hours, --message-margin, --fade-sweep, --long-fades, --pass-fades, --timing, --timing-auto or --timing-gpu");
        check_glide_energy();
        check_glide_reception();
        check_lane_ambiguity();
        check_clock_work();
        check_wide_layouts();
        check_mfsk_scope_bins();
        check_agreed_span();
        check_interleave_survival();
        check_scoring(false);
        check_interleaving();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
