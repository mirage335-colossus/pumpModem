#include "fast/fsk_active_data.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

#if (defined(__SSE2_MATH__) || defined(_M_X64)) && __has_include(<xmmintrin.h>)
#include <xmmintrin.h>
#endif

using namespace datapump::fast::fsk::active;

namespace {

using Sample = std::complex<double>;
constexpr auto period = static_cast<double>(data_samples_per_symbol);

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int label_sign(unsigned tone, unsigned bit) {
    return ((tone ^ (tone >> 1U)) >> (1U - bit)) & 1U ? 1 : -1;
}

Sample tone_sample(double chip, std::span<const std::uint8_t> prefix,
                   std::span<const std::uint8_t> tones,unsigned tone_count=4) {
    const auto slot = static_cast<int>(std::floor(chip / period));
    const auto offset = chip - slot * period;
    const auto tone = slot < 0 ? prefix[static_cast<int>(prefix.size()) + slot] : tones[slot];
    const auto cycles=tone_count==2?2.0*tone-1.0:tone-1.5;
    const auto phase = 2.0 * cycles * std::numbers::pi * offset / period;
    return std::polar(1.0, phase) * (tone_count==4&&slot%2!=0?-1.0:1.0);
}

std::vector<Sample> convolve(std::span<const Sample> channel, std::span<const std::uint8_t> prefix,
                             std::span<const std::uint8_t> data,unsigned tone_count=4) {
    std::vector<Sample> result(data.size() * data_samples_per_symbol);
    for (std::size_t n = 0; n < result.size(); ++n) {
        for (std::size_t tap = 0; tap < channel.size(); ++tap)
            result[n] += channel[tap] * tone_sample(double(n) - double(tap), prefix, data,tone_count);
    }
    return result;
}

std::vector<Sample> bank(std::span<const Sample> channel,unsigned memory,unsigned tone_count=4) {
    const auto states=1U<<((tone_count==2?1:2)*memory);
    std::vector<Sample> result;
    result.reserve(states*tone_count*data_samples_per_symbol);
    for (unsigned state = 0; state < states; ++state) {
        std::array<std::uint8_t, maximum_data_memory> prefix{};
        auto history=state;
        for (unsigned n = 0; n < memory; ++n) {
            prefix[memory-n-1]=history%tone_count;
            history/=tone_count;
        }
        for (std::uint8_t tone = 0; tone < tone_count; ++tone) {
            const auto samples=convolve(channel,std::span(prefix).first(memory),std::span(&tone,1),tone_count);
            result.insert(result.end(), samples.begin(), samples.end());
        }
    }
    return result;
}

unsigned count_signs(const DataDecision& decision, std::span<const std::uint8_t> truth) {
    check(decision.bit_count == 2 * truth.size(), "Invalid active FSK DATA bit count");
    unsigned count = 0;
    for (unsigned bit = 0; bit < decision.bit_count; ++bit) {
        if (decision.bits[bit] == 0) continue;
        check(decision.bits[bit] == label_sign(truth[bit / 2], bit % 2), "Incorrect certified FSK bit");
        check(decision.relative_margin_lower[bit] > 4.0, "Certified active FSK margin is too small");
        ++count;
    }
    return count;
}

void brute_force_contract() {
    constexpr std::array<std::uint8_t, 3> prefix{3, 0, 2};
    constexpr std::array<std::uint8_t, 4> desired{1, 2, 3, 1};
    std::vector<Sample> channel(171);
    std::mt19937_64 random(122075);
    std::uniform_real_distribution<double> draw(-1.0, 1.0);
    for (std::size_t tap = 0; tap < channel.size(); ++tap)
        channel[tap] = Sample(draw(random), draw(random)) * (0.03 * std::exp(-double(tap) / 80.0));
    channel[0] += Sample(0.3, 0.2);
    channel[140] += Sample(0.8, -0.6);
    auto observed = convolve(channel, prefix, desired);
    for (auto& sample : observed) sample += Sample(draw(random), draw(random)) * 0.04;
    const auto templates = bank(channel, 3);
    constexpr std::array slot_radii{0.37, 0.39, 0.36, 0.38};
    constexpr double group_radius = 0.66;
    for (const auto local : {false, true}) {
        const auto radii = local ? std::span<const double>(slot_radii) : std::span<const double>();
        const DataModel model{observed, templates, prefix, 3, group_radius, radii};
        const auto actual = decode_data(std::span(&model, 1));
        std::array<std::array<double, 2>, desired.size() * 2> minimum;
        for (auto& bit : minimum) bit.fill(std::numeric_limits<double>::infinity());
        for (unsigned word = 0; word < 256; ++word) {
            std::array<std::uint8_t, desired.size()> tones{};
            for (unsigned n = 0; n < tones.size(); ++n) tones[n] = (word >> (2 * n)) & 3U;
            const auto predicted = convolve(channel, prefix, tones);
            double path_score = 0.0;
            for (unsigned slot = 0; slot < tones.size(); ++slot) {
                double energy = 0.0;
                for (unsigned chip = 0; chip < data_samples_per_symbol; ++chip) {
                    const auto position = slot * data_samples_per_symbol + chip;
                    energy += std::norm(predicted[position] - observed[position]);
                }
                const auto radius = local ? slot_radii[slot] : group_radius;
                const auto score = energy / (radius * radius);
                path_score = local ? std::max(path_score, score) : path_score + score;
            }
            for (unsigned bit = 0; bit < minimum.size(); ++bit) {
                auto& best = minimum[bit][label_sign(tones[bit / 2], bit % 2) > 0];
                best = std::min(best, path_score);
            }
        }
        check(actual.confirmed_models == 1 && count_signs(actual, desired) == 8, "Known dense fit was lost");
        for (unsigned bit = 0; bit < minimum.size(); ++bit) {
            const auto opposite = std::sqrt(minimum[bit][actual.bits[bit] < 0]);
            check(actual.relative_margin_lower[bit] <= opposite + 1.e-12 &&
                  actual.relative_margin_lower[bit] >= opposite - 1.e-10,
                  "Active FSK trellis disagrees with exhaustive hypotheses");
        }
    }
}

void dense_fractional_contract() {
    constexpr std::array<std::uint8_t, 3> prefix{0, 3, 1};
    constexpr std::array<std::uint8_t, 16> data{3, 2, 1, 1, 0, 3, 2, 0, 0, 3, 1, 2, 2, 2, 3, 0};
    std::mt19937_64 random(322449);
    std::uniform_real_distribution<double> draw(-1.0, 1.0);
    std::vector<Sample> nominal(180);
    std::vector<double> offsets(nominal.size());
    for (std::size_t tap = 0; tap < nominal.size(); ++tap) {
        nominal[tap] = std::polar(0.015 * std::exp(-double(tap) / 80.0), draw(random) * std::numbers::pi);
        offsets[tap] = draw(random) * 0.2;
    }
    nominal[0] += 0.65;
    nominal[94] += std::polar(0.85, 0.5);
    offsets[0] = 0.0;
    constexpr double movement = 0.02;
    constexpr double noise = 0.016;
    std::vector<Sample> observed(data.size() * data_samples_per_symbol);
    for (std::size_t n = 0; n < observed.size(); ++n) {
        for (std::size_t tap = 0; tap < nominal.size(); ++tap) {
            const auto actual = nominal[tap] * (1.0 + movement * std::sin(0.011 * n + tap));
            observed[n] += actual * tone_sample(double(n) - (double(tap) + offsets[tap]), prefix, data);
        }
        observed[n] += noise * Sample(draw(random), draw(random));
    }
    // Bound the independent noise and each tap's moving/fractional error.
    // Continuous nominal phase has |x'| <= 3*pi/64 per baseband sample.
    double disturbance = std::sqrt(2.0) * noise;
    for (std::size_t tap = 0; tap < nominal.size(); ++tap)
        disturbance += std::abs(nominal[tap]) *
            (movement + (3.0 * std::numbers::pi / period) * std::abs(offsets[tap]));
    std::array<double, data.size()> radii;
    radii.fill(disturbance * std::sqrt(period) + 1.e-9);
    const auto templates = bank(nominal, 3);
    const std::array invalid_channel{Sample(0.1, 0.4), Sample(0.2, 0.7)};
    const auto invalid_bank = bank(invalid_channel, 1);
    const std::array models{
        DataModel{observed, invalid_bank, prefix, 1, 0.0, radii},
        DataModel{observed, templates, prefix, 3, 0.0, radii},
    };
    const auto result = decode_data(models);
    check(result.possible_models == 1 && result.confirmed_models == 1 && count_signs(result, data) == 32,
          "Dense moving channel did not retain its 4x DATA margin");
}

void bracketed_response_contract() {
    constexpr std::array<std::uint8_t, 3> prefix{1, 3, 0};
    constexpr std::array<std::uint8_t, 16> data{0, 3, 2, 1, 2, 2, 0, 3, 1, 2, 1, 3, 0, 1, 0, 2};
    std::mt19937_64 random(122401);
    std::uniform_real_distribution<double> draw(-1.0, 1.0);
    std::vector<Sample> early_channel(178), late_channel(178);
    for (unsigned tap = 0; tap < early_channel.size(); ++tap) {
        const auto scale = 0.026 * std::exp(-double(tap) / 90.0);
        early_channel[tap] = scale * Sample(draw(random), draw(random));
        late_channel[tap] = scale * Sample(draw(random), draw(random));
    }
    early_channel[0] += Sample(0.92, -0.12);
    late_channel[0] += Sample(0.72, 0.37);
    early_channel[137] += Sample(1.02, 0.18);
    late_channel[137] += Sample(1.1, -0.27);
    const auto early = convolve(early_channel, prefix, data);
    const auto late = convolve(late_channel, prefix, data);
    const auto early_bank = bank(early_channel, 3);
    const auto late_bank = bank(late_channel, 3);
    std::array<double, data.size()> fractions;
    std::array<double, data.size()> radii;
    std::vector<Sample> observed(early.size());
    double channel_change = 0.0;
    for (unsigned tap = 0; tap < early_channel.size(); ++tap)
        channel_change += std::abs(late_channel[tap] - early_channel[tap]);

    // Charge the chip-time deviation of the true fraction from the slot
    // fraction and all noise. Each component of the drawn noise is bounded;
    // no observations or DATA likelihoods set these radii.
    constexpr double curvature = 0.018;
    constexpr double noise = 0.017;
    for (unsigned slot = 0; slot < data.size(); ++slot) {
        const auto fraction = double(slot) / (data.size() - 1);
        const auto variation = curvature * std::sin(std::numbers::pi * fraction);
        fractions[slot] = fraction;
        radii[slot] = std::sqrt(period) * (variation * channel_change + std::sqrt(2.0) * noise) + 1.e-9;
        for (unsigned chip = 0; chip < data_samples_per_symbol; ++chip) {
            const auto n = slot * data_samples_per_symbol + chip;
            const auto actual = fraction + variation * std::sin(0.03 * n);
            observed[n] = early[n] + actual * (late[n] - early[n]) + noise * Sample(draw(random), draw(random));
        }
    }
    const DataModel old{observed, early_bank, prefix, 3, 0.0, radii};
    check(decode_data(std::span(&old, 1)).confirmed_models == 0,
          "The static bank was sufficient for the moving-channel control");
    const DataModel moving{observed, early_bank, prefix, 3, 0.0, radii, {}, late_bank, fractions};
    const auto result = decode_data(std::span(&moving, 1));
    check(result.confirmed_models == 1 && count_signs(result, data) == 32,
          "The bracketing pair did not certify all moving-channel DATA");

    auto bad = moving;
    const auto check_rejection = [](DataModel model) {
        bool rejected = false;
        try { (void)decode_data(std::span(&model, 1)); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "Invalid bank or interpolation extrapolation was accepted");
    };
    auto outside = fractions;
    bad.interpolation_fractions = outside;
    outside.front() = std::nextafter(0.0, -std::numeric_limits<double>::infinity());
    check_rejection(bad);
    outside.front() = 0.0;
    outside.back() = std::nextafter(1.0, std::numeric_limits<double>::infinity());
    check_rejection(bad);
    outside.back() = std::numeric_limits<double>::quiet_NaN();
    check_rejection(bad);
    bad.interpolation_fractions = std::span(fractions).first(fractions.size() - 1);
    check_rejection(bad);
    bad.interpolation_fractions = fractions;
    bad.later_branch_templates = {};
    check_rejection(bad);
    bad.later_branch_templates = std::span(late_bank).first(late_bank.size() - 1);
    check_rejection(bad);
}

void delayed_suffix_contract() {
    constexpr unsigned memory = 3;
    constexpr std::array<std::uint8_t, 3> prefix{2, 1, 0};
    constexpr std::array<std::uint8_t, 3> suffix{0, 2, 3};
    constexpr std::array<std::uint8_t, 16> payload{3, 2, 1, 0, 1, 0, 3, 2, 0, 1, 3, 2, 0, 2, 0, 1};
    std::vector<std::uint8_t> word(payload.begin(), payload.end());
    word.insert(word.end(), suffix.begin(), suffix.end());
    std::array<Sample, memory * data_samples_per_symbol + 1> channel{};
    channel.back() = Sample(0.8, 0.7);
    const auto captured = convolve(channel, prefix, word);
    const auto templates = bank(channel, 3);
    const DataModel body{std::span(captured).first(payload.size() * data_samples_per_symbol), templates,
                         prefix, 3, 0.02};
    const auto truncated = decode_data(std::span(&body, 1));
    check(count_signs(truncated, payload) == 26, "Causally unobserved DATA was certified");
    check(std::ranges::all_of(std::span(truncated.bits).last(6), [](auto bit) { return bit == 0; }),
          "Unobserved final DATA got a sign");
    const DataModel followed{captured, templates, prefix, 3, 0.02, {}, suffix};
    check(count_signs(decode_data(std::span(&followed, 1)), payload) == 32,
          "96 ms delayed DATA was not recovered with actual known suffix observations");
}

void ambiguity_contract() {
    constexpr std::array<std::uint8_t, 2> data{0, 1};
    constexpr std::array<std::uint8_t, 2> alternative{3, 2};
    constexpr std::array direct{Sample(1, 0)};
    auto observed = convolve(direct, {}, data);
    const auto rival = convolve(direct, {}, alternative);
    const auto templates = bank(direct, 0);
    const std::array uncertain{
        DataModel{observed, templates, {}, 0, 0.2}, DataModel{rival, templates, {}, 0, 0.2}
    };
    const auto ambiguous = decode_data(uncertain);
    check(ambiguous.confirmed_models == 2 && count_signs(ambiguous, data) == 2,
          "Confluent or ambiguous DATA vote across channel models is wrong");
    constexpr std::array radii{4.0, 4.0};
    std::mt19937_64 random(950101);
    std::uniform_real_distribution<double> draw(-1.0, 1.0);
    for (auto& sample : observed) sample += 0.35 * Sample(draw(random), draw(random));
    const DataModel weak{observed, templates, {}, 0, 0.0, radii};
    const auto marginal = decode_data(std::span(&weak, 1));
    check(marginal.confirmed_models == 1 && count_signs(marginal, data) == 0,
          "Possible tone fit bypassed the 4x DATA bound");
    constexpr std::array null_channel{Sample(0, 0)};
    constexpr std::array<Sample, 2 * data_samples_per_symbol> vanished{};
    const auto null_templates = bank(null_channel, 0);
    const DataModel null{vanished, null_templates, {}, 0, 0.1};
    check(count_signs(decode_data(std::span(&null, 1)), data) == 0, "Deep fade acquired DATA confidence");

    // A competitor exactly on the boundary must remain ambiguous. The
    // sample-domain numbers here are exact binary64 integers.
    constexpr std::array<std::uint8_t, 1> first_tone{0};
    constexpr std::array<Sample, data_samples_per_symbol> zero{};
    std::array<Sample, 4 * data_samples_per_symbol> limit_bank{};
    for (unsigned tone = 1; tone < 4; ++tone) limit_bank[tone * data_samples_per_symbol] = 4.0;
    const DataModel limit{zero, limit_bank, {}, 0, 1.0};
    check(count_signs(decode_data(std::span(&limit, 1)), first_tone) == 0,
          "Equal competing distance bypassed the strict 4x margin");
    for (unsigned tone = 1; tone < 4; ++tone) limit_bank[tone * data_samples_per_symbol] = 4.01;
    check(count_signs(decode_data(std::span(&limit, 1)), first_tone) == 2,
          "A separated competing distance was not certified");

    const DataModel bad_bank{observed, observed, {}, 0, 0.2};
    const DataModel unbounded{observed, templates, {}, 0, 0.0};
    for (const auto& bad : {bad_bank, unbounded}) {
        bool rejected = false;
        try { (void)decode_data(std::span(&bad, 1)); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "Invalid active FSK model was admitted");
    }
    std::stop_source stop;
    stop.request_stop();
    check(decode_data(std::span(&weak, 1), 4.0, stop.get_token()).confirmed_models == 0,
          "Cancelled active FSK work reported a fit");
}

DataDecision local_gain(std::span<const DataModel> models) {
    return decode_data(models, 4.0, {}, DataEvidencePolicy::local_complex_gain);
}

void continuous_gain_contract() {
    constexpr std::array<std::uint8_t, 8> payload{3, 0, 1, 2, 3, 0, 2, 1};
    constexpr std::array direct{Sample(0.8, -0.6)};
    constexpr std::array gains{Sample(0.17, 0.23), Sample(-1.8, 0.2), Sample(-0.3, -0.4),
                               Sample(-0.15, -0.95), Sample(0.15, 0.12), Sample(-0.1, 0.4),
                               Sample(2.4, -1.1), Sample(0.21, -0.34)};
    auto observed = convolve(direct, {}, payload);
    const auto templates = bank(direct, 2);
    std::array<double, payload.size()> radii;
    radii.fill(0.07);
    for (unsigned slot = 0; slot < payload.size(); ++slot) {
        for (unsigned chip = 0; chip < data_samples_per_symbol; ++chip) {
            const auto phase = 0.071 * (slot + 1) * chip;
            observed[slot * data_samples_per_symbol + chip] =
                gains[slot] * observed[slot * data_samples_per_symbol + chip] + std::polar(0.007, phase);
        }
    }
    const DataModel model{observed, templates, {}, 2, 0.0, radii};
    check(count_signs(local_gain(std::span(&model, 1)), payload) == 16,
          "Arbitrary slot gain or an unobserved predecessor erased valid local DATA");

    // A localized out-of-model observation must not destroy unrelated local
    // decisions. The per-slot contract does not apply inside the bad slot.
    constexpr unsigned broken = 3;
    auto dropout = std::span(observed).subspan(broken * data_samples_per_symbol, data_samples_per_symbol);
    std::ranges::fill(dropout, Sample{});
    dropout.front() = Sample(3.0, -2.0);
    const auto recovered = local_gain(std::span(&model, 1));
    check(recovered.bits[2 * broken] == 0 && recovered.bits[2 * broken + 1] == 0 &&
          count_signs(recovered, payload) == 14, "An unreadable slot erased other local DATA");

    constexpr std::array<std::uint8_t, 1> one_tone{0};
    constexpr std::array one_radius{1.0};
    std::array<Sample, data_samples_per_symbol> slot{};
    std::array<Sample, 4 * data_samples_per_symbol> rank_bank{};
    for (unsigned tone = 0; tone < 4; ++tone) rank_bank[tone * data_samples_per_symbol + tone] = 1.0;
    DataModel rank{slot, rank_bank, {}, 0, 0.0, one_radius};
    for (double amplitude : {0.0, 3.0, 4.0}) {
        slot[0] = amplitude;
        check(count_signs(local_gain(std::span(&rank, 1)), one_tone) == 0,
              "Null, fade or equal-margin input certified an arbitrary line");
    }
    slot[0] = 5.0;
    check(count_signs(local_gain(std::span(&rank, 1)), one_tone) == 2,
          "Clearly separated complex line was not certified");
    const auto separated = rank_bank;
    rank_bank.fill({});
    for (unsigned tone = 0; tone < 4; ++tone)
        rank_bank[tone * data_samples_per_symbol] = Sample(1.0 + tone, 0.25 * tone);
    slot[0] = 52.0;
    check(count_signs(local_gain(std::span(&rank, 1)), one_tone) == 0,
          "Proportional branch waveforms allowed a false bit certificate");

    const std::array rival{rank, DataModel{slot, separated, {}, 0, 0.0, one_radius}};
    check(count_signs(local_gain(rival), one_tone) == 0,
          "A second possible channel model was ignored in a local certificate");

    constexpr std::array small_radius{0.002};
    rank.branch_templates = separated;
    rank.symbol_error_radii = small_radius;
    slot[0] = 10.0;
    slot[1] = 1.0;
    check(count_signs(local_gain(std::span(&rank, 1)), one_tone) == 0,
          "Additive error only accepted a mismatched template");
    rank.relative_template_error = 0.1;
    check(count_signs(local_gain(std::span(&rank, 1)), one_tone) == 2,
          "Relative template error did not account for large unknown gain");
    rank.relative_template_error = 0.25;
    check(count_signs(local_gain(std::span(&rank, 1)), one_tone) == 0,
          "Full template-error allowance did not enter the 4x margin");
}

void delayed_local_gain_contract() {
    constexpr unsigned memory = 4;
    constexpr std::array<std::uint8_t, memory> prefix{0, 1, 3, 2};
    constexpr std::array<std::uint8_t, 6> payload{0, 3, 2, 0, 1, 2};
    constexpr std::array<std::uint8_t, memory> suffix{2, 3, 0, 1};
    std::vector<std::uint8_t> wire(payload.begin(), payload.end());
    wire.insert(wire.end(), suffix.begin(), suffix.end());
    std::array<Sample, memory * data_samples_per_symbol + 1> channel{};
    channel.front() = Sample(0.008, -0.006);
    channel.back() = Sample(0.84, 0.63);
    auto received = convolve(channel, prefix, wire);
    for (unsigned slot = 0; slot < wire.size(); ++slot) {
        const auto gain = std::polar(0.7 + 0.03 * slot, 1.8 * slot);
        for (auto& sample : std::span(received).subspan(slot * data_samples_per_symbol, data_samples_per_symbol))
            sample *= gain;
    }
    const auto templates = bank(channel, memory);
    std::array<double, payload.size() + suffix.size()> radii;
    radii.fill(0.10);
    const DataModel full{received, templates, std::span(prefix).last(1), memory, 0.0, radii, suffix, {}, {}, 0.0, radii};
    const auto delayed = local_gain(std::span(&full, 1));
    check(count_signs(delayed, payload) == 12,
          "128 ms delayed symbols did not certify from their observed causal neighborhood");
    for (unsigned bit = 0; bit < delayed.bit_count; ++bit)
        check(delayed.soft[bit] * label_sign(payload[bit / 2], bit % 2) > 1.0F,
              "128 ms delayed symbols did not produce local FEC evidence");
    const DataModel truncated{std::span(received).first(payload.size() * data_samples_per_symbol),
                              templates, {}, memory, 0.0, std::span(radii).first(payload.size())};
    check(count_signs(local_gain(std::span(&truncated, 1)), payload) == 4,
          "Unobserved post-DATA echo was treated as certified suffix evidence");
}

void local_soft_contract() {
    constexpr unsigned memory = 1;
    constexpr unsigned states = 1U << (2U * memory);
    constexpr auto width = data_samples_per_symbol;
    constexpr std::array<std::uint8_t, 4> truth{2, 0, 1, 3};
    std::array<Sample, states * 4 * width> templates{};
    for (unsigned state = 0; state < states; ++state)
        for (unsigned tone = 0; tone < 4; ++tone) templates[(4 * state + tone) * width + tone] = 1.0;
    std::array<Sample, truth.size() * width> received{};
    received[2] = Sample(0.3, 0.4);
    received[width - 1] = 0.27;
    received[2 * width - 1] = Sample(-0.31, 0.5);
    received[2 * width + 1] = Sample(-0.3, 0.4);
    received[3 * width + 3] = Sample(14.0, 15.0);
    constexpr std::array radius{0.1, 0.1, 0.1, 0.1};
    constexpr std::array pilot_scale{1.0, 1.0, 1.0, 1.0};
    DataModel model{received, templates, {}, memory, 0.0, radius};
    const auto without = local_gain(std::span(&model, 1));
    model.symbol_soft_scales = pilot_scale;
    const auto weighted = local_gain(std::span(&model, 1));
    check(weighted.bits == without.bits && weighted.relative_margin_lower == without.relative_margin_lower &&
          weighted.possible_models == without.possible_models && weighted.confirmed_models == without.confirmed_models,
          "Pilot-weighted FEC evidence changed an exact decision");
    check(std::ranges::all_of(without.soft, [](float bit) { return bit == 0.0F; }),
          "Missing external scales produced FEC weights");
    check(std::ranges::all_of(without.soft_stability_l2, [](double radius) { return radius == 0.0; }),
          "Missing external scales produced a soft stability radius");
    for (unsigned bit = 0; bit < 2; ++bit) {
        check(weighted.bits[bit] == 0 && weighted.soft[bit] > 0.2499F && weighted.soft[bit] <= 0.25F,
              "Imperfect local positive symbol did not get its bounded max-log weight");
        check(weighted.soft[2 + bit] == 0.0F && weighted.soft[4 + bit] * label_sign(truth[2], bit) > 0.24F,
              "Undecidable interior slot erased neighboring FEC evidence");
        check(weighted.soft[6 + bit] == maximum_data_soft_magnitude * label_sign(truth[3], bit),
              "Strong local evidence bypassed the finite FEC cap");
    }
    check(std::ranges::all_of(std::span(weighted.soft).subspan(weighted.bit_count), [](float bit) { return bit == 0.0F; }),
          "Soft evidence was written beyond the physical DATA positions");

    constexpr std::array wider_scale{2.0, 2.0, 2.0, 2.0};
    auto widened = model;
    widened.symbol_soft_scales = wider_scale;
    const std::array agreeable{model, widened};
    const auto merged = local_gain(agreeable);
    check(merged.soft[0] > 0.06249F && merged.soft[0] <= 0.0625F,
          "Joint FEC evidence failed to retain the weaker model-conditioned weight");

    constexpr std::array wider_radius{0.5, 0.5, 0.5, 0.5};
    auto alternative = received;
    alternative[0] = alternative[2];
    alternative[2] = 0.0;
    model.symbol_error_radii = wider_radius;
    auto other = model;
    other.observations = alternative;
    const std::array conflicting{model, other};
    const auto conflicted = local_gain(conflicting);
    check(conflicted.confirmed_models == 2 && conflicted.soft[0] == 0.0F && conflicted.soft[1] == 0.0F &&
          conflicted.soft[4] == weighted.soft[4], "Competing compatible models did not erase only disputed soft bits");
    check(conflicted.soft_stability_l2[0] == 0.0 && conflicted.soft_stability_l2[1] == 0.0 &&
          conflicted.soft_stability_l2[4] > 0.0, "Soft stability did not follow model agreement");

    alternative[2] = alternative[0];
    const auto tied = local_gain(std::span(&other, 1));
    check(tied.soft[0] == 0.0F && tied.soft[1] == 0.0F, "Tied branch intervals produced FEC evidence");
    alternative[2].real(std::nextafter(alternative[2].real(), 1.0));
    const auto overlapping = local_gain(std::span(&other, 1));
    check(overlapping.soft[0] == 0.0F && overlapping.soft[1] == 0.0F,
          "Overlapping numeric cost intervals broke a near tie");
    check(overlapping.soft_stability_l2[0] == 0.0 && overlapping.soft_stability_l2[1] == 0.0,
          "Overlapping numeric cost intervals produced a soft stability radius");

    auto bad = model;
    auto invalid = pilot_scale;
    invalid[0] = std::numeric_limits<double>::infinity();
    bad.symbol_soft_scales = invalid;
    bool rejected = false;
    try { (void)local_gain(std::span(&bad, 1)); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "Non-finite active FSK soft scale was accepted");
}

void causal_soft_contract() {
    constexpr auto width = data_samples_per_symbol;
    constexpr unsigned memory = 1;
    constexpr std::array<std::uint8_t, 1> prefix{2}, suffix{3};
    constexpr std::array<std::uint8_t, 4> truth{1, 3, 0, 2};
    constexpr std::array radius{0.4, 0.4, 0.4, 0.4, 0.4};
    constexpr std::array scale{0.05, 0.05, 0.05, 0.05, 0.05};
    std::array<Sample, 16 * width> templates{};
    for (unsigned past = 0; past < 4; ++past) {
        for (unsigned tone = 0; tone < 4; ++tone) {
            const auto row = (4 * past + tone) * width;
            templates[row + past] = 1.0;
            templates[row + 4 + tone] = 0.02;
        }
    }
    std::array<Sample, (truth.size() + suffix.size()) * width> observed{};
    auto past = prefix.front();
    for (unsigned n = 0; n < truth.size() + suffix.size(); ++n) {
        const auto tone = n < truth.size() ? truth[n] : suffix.front();
        observed[n * width + past] = 1.0;
        // A weak early component favors the opposite label. The main
        // contribution of the current symbol arrives one slot later.
        observed[n * width + 4U + (tone + 2U) % 4U] = 0.12;
        past = tone;
    }
    const DataModel short_only{std::span(observed).first(width), templates, prefix, memory, 0.0,
                               std::span(radius).first(1), {}, {}, {}, 0.0, std::span(scale).first(1)};
    const auto early = local_gain(std::span(&short_only, 1));
    const DataModel full{observed, templates, prefix, memory, 0.0, radius, suffix, {}, {}, 0.0, scale};
    const auto complete = local_gain(std::span(&full, 1));
    for (unsigned bit = 0; bit < complete.bit_count; ++bit) {
        const auto sign = label_sign(truth[bit / 2], bit % 2);
        check(complete.bits[bit] == 0 && complete.soft[bit] * sign > 8.0F,
              "Early weak preference erased strong delayed FEC evidence");
        if (bit < 2) check(early.soft[bit] * sign < 0.0F, "Short-window regression failed to reproduce");
    }

    // Remove the weak direct term. When the actual post-DATA observation is
    // absent the last label has no observable effect, and must be erased.
    for (unsigned row = 0; row < 16; ++row) templates[row * width + 4 + row % 4] = {};
    const DataModel missing{std::span(observed).first(truth.size() * width), templates, prefix, memory, 0.0,
                            std::span(radius).first(truth.size()), {}, {}, {}, 0.0,
                            std::span(scale).first(truth.size())};
    const auto partial = local_gain(std::span(&missing, 1));
    for (unsigned bit = 0; bit < partial.bit_count; ++bit) {
        if (bit / 2 + 1 == truth.size()) {
            check(partial.soft[bit] == 0.0F, "An unobserved delayed suffix produced FEC evidence");
        } else {
            check(partial.soft[bit] * label_sign(truth[bit / 2], bit % 2) > 8.0F,
                  "Missing suffix erased available independent delayed evidence");
        }
    }
}

void soft_stability_contract() {
    constexpr auto width = data_samples_per_symbol;
    std::array<Sample, 4 * width> direct{};
    for (unsigned tone = 0; tone < 4; ++tone) direct[width * tone + tone] = 1.0;
    std::array<Sample, width> observed{};
    observed[2] = Sample(3.0, 4.0);
    constexpr std::array noise{1.0};
    constexpr std::array scale{2.0};
    const DataModel model{observed, direct, {}, 0, 0.0, noise, {}, {}, {}, 0.0, scale};
    const auto exact = local_gain(std::span(&model, 1));
    for (unsigned bit = 0; bit < 2; ++bit) {
        check(exact.bits[bit] == 1 && exact.soft[bit] > 0.0F, "Separated fixed-metric control did not lock");
        const auto stability = exact.soft_stability_l2[bit];
        check(stability > 2.49999 && stability <= 2.5, "Soft stability did not bound the known 5/2 distance");
    }
    const double perturb = 0.9 * exact.soft_stability_l2[0] / std::sqrt(2.0);
    observed[2] *= 1.0 - perturb / 5.0;
    observed[0] = perturb;
    const auto disturbed = local_gain(std::span(&model, 1));
    check(disturbed.soft[0] > 0.0F && disturbed.soft[1] > 0.0F,
          "A smaller raw perturbation changed the frozen preference");

    observed[0] = {};
    observed[2] = Sample(3.0, 4.0);
    observed.back() = 1.0;
    const auto nonzero_residual = local_gain(std::span(&model, 1));
    const auto nonzero_expected = (std::sqrt(26.0) - 1.0) / 2.0;
    check(nonzero_residual.soft_stability_l2[0] > nonzero_expected - 1.e-10 &&
          nonzero_residual.soft_stability_l2[0] <= nonzero_expected,
          "Soft stability omitted the nonzero selected distance");

    std::array<Sample, 16 * width> delayed{};
    for (unsigned row = 0; row < 16; ++row) delayed[row * width + row / 4] = 1.0;
    std::array<Sample, 2 * width> two_slots{};
    two_slots[1] = 3.0;
    two_slots[width + 2] = Sample(3.0, 4.0);
    constexpr std::array<std::uint8_t, 1> prefix{1}, suffix{3};
    constexpr std::array slot_errors{1.0, 1.0};
    constexpr std::array wide{1.0, 2.0}, narrow{0.5, 2.0};
    const DataModel wider{two_slots, delayed, prefix, 1, 0.0, slot_errors, suffix, {}, {}, 0.0, wide};
    auto narrower = wider;
    narrower.symbol_soft_scales = narrow;
    const auto first = local_gain(std::span(&wider, 1));
    const std::array together{wider, narrower};
    const auto joint = local_gain(together);
    check(first.soft_stability_l2[0] > 1.24999 && first.soft_stability_l2[0] <= 1.25 &&
          joint.soft_stability_l2[0] > 0.62499 && joint.soft_stability_l2[0] <= 0.625,
          "Soft stability omitted the minimum causal slot scale or agreeing model radius");
}

void binary_delayed_contract() {
    constexpr unsigned memory=3,tone_count=2;
    constexpr std::array<std::uint8_t,memory> prefix{1,0,1};
    constexpr std::array<std::uint8_t,9> truth_and_suffix{1,0,0,1,1,0,0,1,0};
    const auto transmitted=std::span(truth_and_suffix);
    const auto payload=transmitted.first(transmitted.size()-memory);
    const auto suffix=transmitted.last(memory);
    // The dominant path arrives in the third observation after DATA started.
    // Obtaining its last bits therefore requires the observed public suffix.
    std::array<Sample,2*data_samples_per_symbol+18> path{};
    path.front()={.01,-.002};
    path.back()={.72,-.31};
    const auto templates=bank(path,memory,tone_count);
    auto observed=convolve(path,prefix,transmitted,tone_count);
    std::array<double,truth_and_suffix.size()> allowance;
    allowance.fill(.1);
    const DataModel model{observed,templates,prefix,memory,0.,allowance,suffix,{},{},0.,allowance,tone_count};
    const auto coherent=decode_data(std::span(&model,1));
    check(coherent.bit_count==payload.size(),"Binary coherent DATA emitted the wrong number of bits");
    for(unsigned bit=0;bit<payload.size();++bit) {
        check(coherent.bits[bit]==(payload[bit]?1:-1)&&coherent.relative_margin_lower[bit]>4.,
            "Binary coherent receiver lost a delayed DATA sign");
    }

    for(unsigned n=0;n<transmitted.size();++n) {
        const auto gain=std::polar(.55+.06*n,.51*n);
        for(auto& value:std::span(observed).subspan(n*data_samples_per_symbol,data_samples_per_symbol))
            value*=gain;
    }
    const auto independent=local_gain(std::span(&model,1));
    check(independent.bit_count==payload.size(),"Binary local DATA emitted the wrong number of bits");
    for(unsigned bit=0;bit<payload.size();++bit) {
        const auto sign=payload[bit]?1:-1;
        check(independent.bits[bit]==sign&&independent.relative_margin_lower[bit]>4.&&
            independent.soft[bit]*sign>8.,
            "Binary local receiver lost a valid delayed bit or soft sign");
    }
    auto absent_suffix=model;
    absent_suffix.observations=std::span(observed).first(payload.size()*data_samples_per_symbol);
    absent_suffix.following_tones={};
    absent_suffix.symbol_error_radii=std::span(allowance).first(payload.size());
    absent_suffix.symbol_soft_scales=absent_suffix.symbol_error_radii;
    const auto ambiguous=local_gain(std::span(&absent_suffix,1));
    check(ambiguous.bits[payload.size()-1]==0,
        "Binary receiver certified a bit whose dominant delayed observation never arrived");
    auto mismatched=model;
    mismatched.tone_count=4;
    const std::array hypotheses{model,mismatched};
    bool rejected=false;
    try {(void)local_gain(hypotheses);}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"Active FSK accepted alternate hypotheses with incompatible tone geometry");
}

void gradual_underflow_contract() {
#if (defined(__SSE2_MATH__) || defined(_M_X64)) && __has_include(<xmmintrin.h>)
    std::array<Sample, data_samples_per_symbol> observed{};
    std::array<Sample, 4*data_samples_per_symbol> templates{};
    observed.front() = {.75, -.5};
    templates.front() = {std::numeric_limits<double>::denorm_min(), 0.};
    constexpr std::array radius{.1};
    const DataModel model{observed, templates, {}, 0, 0., radius};
    (void)local_gain(std::span(&model, 1));

    struct Restore {
        unsigned original = _mm_getcsr();
        ~Restore() {_mm_setcsr(original);}
    } restore;
    for (unsigned flag : {1u<<15, 1u<<6}) {
        _mm_setcsr(restore.original | flag);
        bool rejected=false;
        try {(void)local_gain(std::span(&model, 1));}
        catch (const std::invalid_argument&) {rejected=true;}
        check(rejected,"Active FSK admitted an arithmetic environment that changes subnormal DATA");
    }
#endif
}

} // namespace

int main() {
    try {
        brute_force_contract();
        dense_fractional_contract();
        bracketed_response_contract();
        delayed_suffix_contract();
        ambiguity_contract();
        continuous_gain_contract();
        delayed_local_gain_contract();
        local_soft_contract();
        causal_soft_contract();
        soft_stability_contract();
        binary_delayed_contract();
        gradual_underflow_contract();
        std::cout << "Active FSK DATA contract passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
