#include "long-link-check.hpp"

#include "../block-reception/long-receiver.hpp"
#include "../calc/mm_common.hpp"
#include "diffuse-channel.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace matrix_detector_mockup {
namespace {

using Sample = std::complex<float>;
using Clock = std::chrono::steady_clock;
constexpr auto samples_per_tone = long_block_samples / long_tones;
constexpr auto guard_window = long_block_samples + 2 * long_guard_samples;
constexpr std::uint64_t high_ordinal = (std::uint64_t{1} << 32) + 193;
constexpr double no_admission = std::numeric_limits<double>::max();
constexpr std::array payloads{173, 811, 47, 632, 901, 371, 9, 218};

double sample_rate(const LongReceiverConfig& rx) {
    return samples_per_tone / rx.tone_seconds;
}

double word_seconds(const LongReceiverConfig& rx) {
    return rx.blocks_per_word * long_tones * rx.tone_seconds;
}

double carrier_to_noise(double tx_mw, double path_loss_db, double noise_dbm_hz) {
    return 10. * std::log10(tx_mw) - path_loss_db - noise_dbm_hz;
}

struct ToneInterference {
    int signed_bin;
    double bin_over_noise_db;
};

// Only the two requested source blocks are needed at a receive sample. Each
// fractional delay uses the exact rectangular-tone phase within its source
// dwell, inferred from adjacent samples of the native unit-amplitude render.
class LinkSource {
public:
    LinkSource(const LongReceiverConfig& rx, std::span<const int> words, double cn0_db_hz,
               std::uint64_t seed, bool vary_gain, std::optional<ToneInterference> interference)
        : rx_(rx), words_(words), rate_(sample_rate(rx)),
          amplitude_(std::sqrt(mm::undb(cn0_db_hz) / rate_)),
          lag_(static_cast<std::int64_t>(std::ceil(rx.excess_delay_seconds * rate_))),
          fraction_(lag_ - rx.excess_delay_seconds * rate_), noise_(seed, 0), vary_gain_(vary_gain),
          has_interference_(interference.has_value()) {
        if (rx.doppler_width_hz > 0.) fading_.emplace(rx.doppler_width_hz, seed ^ 0x5ef92d42beb66a27ULL);
        if (interference) {
            mm::Rng phase(seed ^ 0x739a41a9825b653cULL);
            const double phase_offset = 2. * std::numbers::pi * phase.uniform();
            const double amplitude = std::sqrt(mm::undb(interference->bin_over_noise_db) / samples_per_tone);
            for (std::size_t i = 0; i < samples_per_tone; ++i)
                interference_iq_[i] = static_cast<Sample>(std::polar(amplitude,
                    phase_offset + 2. * std::numbers::pi * interference->signed_bin * i / samples_per_tone));
        }
    }

    Sample next() {
        const std::int64_t k = sample_++;
        const double radius = std::sqrt(noise_.exp1());
        const auto noise = std::polar(radius, 2. * std::numbers::pi * noise_.uniform());
        auto signal = source(k, false);
        if (fading_) {
            const auto echo = source(k - lag_, true);
            if (signal != Sample{} || echo != Sample{}) {
                const auto gains = fading_->at(k / static_cast<long double>(rate_));
                const auto received = gains[0] * std::complex<double>(signal)
                    + gains[1] * std::complex<double>(echo);
                signal = static_cast<Sample>(received / std::sqrt(2.));
            }
        }
        // A bounded gain change models receiver-scale variation. Scale both
        // wanted signal and noise, since the modeled RF C/N0 stays fixed.
        constexpr std::array gain{.2, 3., 1., 1.7};
        const auto sample_index = static_cast<std::uint64_t>(k + static_cast<std::int64_t>(long_guard_samples));
        const std::size_t band = (sample_index / long_block_samples) % gain.size();
        const double scale = vary_gain_ ? gain[band] : 1.;
        auto received = noise + amplitude_ * std::complex<double>(signal);
        if (has_interference_) {
            constexpr auto period = static_cast<std::int64_t>(samples_per_tone);
            received += interference_iq_[(k % period + period) % period];
        }
        return static_cast<Sample>(scale * received);
    }

private:
    struct Tile {
        std::uint64_t block{std::numeric_limits<std::uint64_t>::max()};
        std::vector<Sample> iq = std::vector<Sample>(long_block_samples);
        std::array<Sample, long_tones> correction{};
    };

    Sample source(std::int64_t sample, bool delayed) {
        if (sample < 0) return {};
        const auto block = static_cast<std::uint64_t>(sample) / long_block_samples;
        const auto word_index = block / rx_.blocks_per_word;
        if (word_index >= words_.size() || words_[word_index] < 0) return {};
        auto* tile = &tiles_[block % tiles_.size()];
        if (tile->block != block) {
            render_long_fsk_block(rx_.first_ordinal + block, rx_.key, words_[word_index], tile->iq, rx_.tone_positions);
            tile->block = block;
            if (fraction_ > 0.) {
                for (std::size_t tone = 0; tone < long_tones; ++tone) {
                    const auto a = std::complex<double>(tile->iq[tone * samples_per_tone]);
                    const auto b = std::complex<double>(tile->iq[tone * samples_per_tone + 1]);
                    tile->correction[tone] = static_cast<Sample>(std::polar(1., fraction_ * std::arg(b * std::conj(a))));
                }
            }
        }
        const auto index = static_cast<std::size_t>(sample) % long_block_samples;
        const auto value = tile->iq[index];
        return delayed && fraction_ > 0. ? value * tile->correction[index / samples_per_tone] : value;
    }

    LongReceiverConfig rx_;
    std::span<const int> words_;
    double rate_, amplitude_;
    std::int64_t lag_;
    double fraction_;
    mm::Rng noise_;
    bool vary_gain_;
    bool has_interference_;
    std::int64_t sample_{-static_cast<std::int64_t>(long_guard_samples)};
    std::optional<DiffuseChannel> fading_;
    std::array<Tile, 2> tiles_{};
    std::array<Sample, samples_per_tone> interference_iq_{};
};

struct Gap {
    std::size_t at{}, length{};
    bool nonfinite{};
};

struct Record {
    std::vector<LongReceipt> receipts;
    double elapsed_seconds{}, receiver_seconds{}, longest_ingest_seconds{};
    std::size_t max_retained_samples{};
};

// The transmitter and receiver share the configured calendar only. The
// receiver never sees whether this generated record carries a payload.
Record run_record(const LongReceiverConfig& config, std::span<const int> words, double cn0_db_hz,
                  std::uint64_t seed, bool irregular = true, std::optional<Gap> gap = {},
                  std::optional<std::size_t> input_limit = {}, bool vary_gain = false,
                  std::optional<ToneInterference> interference = {}) {
    const auto start = Clock::now();
    LongReceiver receiver(config);
    LinkSource source(config, words, cn0_db_hz, seed, vary_gain, interference);
    mm::Rng chunks(seed ^ 0xd225f6fa36ff8211ULL, 0);
    std::vector<Sample> chunk(guard_window);
    Record result;
    const auto complete_samples = words.size() * config.blocks_per_word * long_block_samples + 2 * long_guard_samples;
    const auto length = input_limit.value_or(complete_samples);
    const auto advance = [&](auto consume, std::size_t offered) {
        const auto before = Clock::now();
        const LongIngest ingested = consume();
        const double elapsed = std::chrono::duration<double>(Clock::now() - before).count();
        result.receiver_seconds += elapsed;
        result.longest_ingest_seconds = std::max(result.longest_ingest_seconds, elapsed);
        if (ingested.consumed == 0 || ingested.consumed > offered)
            throw std::runtime_error("Long receiver violated the input consumption contract.");
        result.max_retained_samples = std::max(result.max_retained_samples, receiver.buffered_samples());
        if (result.max_retained_samples > guard_window)
            throw std::runtime_error("Long receiver retained more than one guarded sample window.");
        if (ingested.receipt) result.receipts.push_back(*ingested.receipt);
        return ingested.consumed;
    };

    std::size_t at = 0;
    while (at < length) {
        if (gap && !gap->nonfinite && at >= gap->at && at - gap->at < gap->length) {
            const auto offered = std::min(length - at, gap->length - (at - gap->at));
            const auto consumed = advance([&] { return receiver.push_missing(offered); }, offered);
            for (std::size_t i = 0; i < consumed; ++i) (void)source.next();
            at += consumed;
            continue;
        }
        const auto capacity = irregular ? 1 + static_cast<std::size_t>(chunks.next() % chunk.size()) : chunk.size();
        auto count = std::min(length - at, capacity);
        if (gap && at < gap->at) count = std::min(count, gap->at - at);
        auto remaining = std::span(chunk).first(count);
        for (auto& sample : remaining) sample = source.next();
        if (gap && gap->nonfinite && at >= gap->at && at - gap->at < gap->length) {
            const auto n = std::min(count, gap->length - (at - gap->at));
            std::fill_n(remaining.begin(), n, Sample{std::numeric_limits<float>::quiet_NaN(), 0.f});
        }
        while (!remaining.empty()) {
            const auto consumed = advance([&] { return receiver.push(remaining); }, remaining.size());
            remaining = remaining.subspan(consumed);
            at += consumed;
        }
    }
    result.elapsed_seconds = std::chrono::duration<double>(Clock::now() - start).count();
    return result;
}

bool same_receipt(const LongReceipt& a, const LongReceipt& b) {
    return a.first_ordinal == b.first_ordinal && a.blocks == b.blocks && a.observed_blocks == b.observed_blocks
        && a.completions == b.completions
        && a.erasures == b.erasures && a.outcome == b.outcome && a.candidate_word == b.candidate_word
        && a.aperture_samples == b.aperture_samples && a.score == b.score && a.completed == b.completed;
}

bool receive_shape(const Record& record, const LongReceiverConfig& rx, std::span<const LongOutcome> expected) {
    if (record.receipts.size() != expected.size()) return false;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto& receipt = record.receipts[i];
        if (receipt.first_ordinal != rx.first_ordinal + i * rx.blocks_per_word
            || receipt.blocks != rx.blocks_per_word || receipt.observed_blocks > receipt.blocks
            || receipt.outcome != expected[i]) return false;
    }
    return true;
}

bool check_stream() {
    constexpr auto present = LongOutcome::Present;
    constexpr auto absent = LongOutcome::Absent;
    constexpr auto unavailable = LongOutcome::Unavailable;
    const LongReceiverConfig flat{.first_ordinal = high_ordinal, .blocks_per_word = 2, .key = long_default_key,
                                 .doppler_width_hz = 0., .excess_delay_seconds = 0., .cutoff = 14.,
                                 .evidence = LongEvidence::Coherent};
    constexpr std::array message{173, -1, -1, -1, -1};
    constexpr auto seed = 0x79b4e82f6aa3cf16ULL;
    const auto nominal_words = std::span(message).first(3);
    const auto bulk = run_record(flat, nominal_words, 12., seed, false);
    const auto irregular = run_record(flat, nominal_words, 12., seed);
    constexpr std::array nominal_shape{present, absent, absent};
    if (!receive_shape(bulk, flat, nominal_shape) || !receive_shape(irregular, flat, nominal_shape)
        || bulk.receipts.front().candidate_word != message.front()
        || !std::equal(bulk.receipts.begin(), bulk.receipts.end(), irregular.receipts.begin(), same_receipt)
        || std::any_of(bulk.receipts.begin(), bulk.receipts.end(), [](const auto& receipt) {
            return receipt.observed_blocks != receipt.blocks;
        })
        || bulk.receipts[0].completed || bulk.receipts[1].completed || !bulk.receipts[2].completed
        || bulk.receipts[2].completions != 1) {
        std::fputs("Long receiver chunk parity or physical quiet completion failed.\n", stderr);
        return false;
    }

    // Stop before the last right guard. The absent opportunity is still
    // incomplete even though all of its nominal DATA-aperture samples arrived.
    const auto truncated = run_record(flat, nominal_words, 12., seed, true, {},
        long_guard_samples + nominal_words.size() * flat.blocks_per_word * long_block_samples);
    constexpr std::array truncated_shape{present, absent};
    if (!receive_shape(truncated, flat, truncated_shape) || truncated.receipts.back().completed) {
        std::fputs("Truncated input incorrectly provided the second scored quiet opportunity.\n", stderr);
        return false;
    }

    const auto gap = Gap{long_guard_samples + 5 * long_block_samples - 19, 37};
    const auto gapped = run_record(flat, message, 12., seed, true, gap);
    auto malformed = gap;
    malformed.nonfinite = true;
    const auto contaminated = run_record(flat, message, 12., seed, true, malformed);
    constexpr std::array gapped_shape{present, absent, unavailable, absent, absent};
    if (!receive_shape(gapped, flat, gapped_shape) || !receive_shape(contaminated, flat, gapped_shape)
        || !std::equal(gapped.receipts.begin(), gapped.receipts.end(), contaminated.receipts.begin(), same_receipt)
        || gapped.receipts[2].completed || gapped.receipts[3].completed
        || !gapped.receipts[4].completed || gapped.receipts[4].completions != 1) {
        std::fputs("Missing samples failed to invalidate their opportunity and break the quiet run.\n", stderr);
        return false;
    }

    constexpr std::array resumed_words{173, -1, 811, -1, -1};
    const auto resumed = run_record(flat, resumed_words, 12., seed);
    constexpr std::array resumed_shape{present, absent, present, absent, absent};
    if (!receive_shape(resumed, flat, resumed_shape) || resumed.receipts[2].candidate_word != resumed_words[2]
        || resumed.receipts[2].erasures != 1 || resumed.receipts[2].completed || !resumed.receipts.back().completed) {
        std::fputs("Resumed DATA did not preserve an interior erasure.\n", stderr);
        return false;
    }

    auto partial = flat;
    partial.blocks_per_word = 3;
    partial.evidence = LongEvidence::Covariance;
    partial.covariance_lags = 8;
    partial.cutoff = 6.5;
    constexpr std::array partially_gapped_words{173, 811, 47, -1, -1};
    // Keep the gap away from either adjacent block's guard so exactly one
    // constituent is lost and valid observations on both sides remain.
    const auto missing_middle = Gap{long_guard_samples + 4 * long_block_samples + long_block_samples / 2, 37};
    const auto raw_partial = run_record(partial, partially_gapped_words, 12., seed, true, missing_middle);
    auto independent_blocks = partial;
    independent_blocks.cross_block_covariance = false;
    const auto independent = run_record(independent_blocks, partially_gapped_words, 12., seed, true, missing_middle);
    partial.partial_cutoff = 6.5;
    const auto recovered = run_record(partial, partially_gapped_words, 12., seed, true, missing_middle);
    constexpr std::array raw_partial_shape{present, unavailable, present, absent, absent};
    constexpr std::array recovered_shape{present, present, present, absent, absent};
    if (!receive_shape(raw_partial, partial, raw_partial_shape)
        || !receive_shape(independent, partial, raw_partial_shape)
        || !receive_shape(recovered, partial, recovered_shape)
        || raw_partial.receipts[1].observed_blocks != 2 || recovered.receipts[1].observed_blocks != 2
        || raw_partial.receipts[1].candidate_word != partially_gapped_words[1]
        || recovered.receipts[1].candidate_word != partially_gapped_words[1]
        || raw_partial.receipts[1].score != recovered.receipts[1].score
        || !same_receipt(raw_partial.receipts[1], independent.receipts[1])
        || raw_partial.receipts[2].erasures != 1 || recovered.receipts[2].erasures != 0
        || !recovered.receipts.back().completed) {
        std::fputs("Partial DATA or covariance continuity across a missing constituent failed.\n", stderr);
        return false;
    }
    const auto shared_guard_gap = Gap{long_guard_samples + 4 * long_block_samples, 1};
    const auto boundary_gap = run_record(independent_blocks, partially_gapped_words, 12., seed, true, shared_guard_gap);
    if (!receive_shape(boundary_gap, partial, raw_partial_shape) || boundary_gap.receipts[1].observed_blocks != 1) {
        std::fputs("A missing shared guard failed to invalidate both overlapping FFT windows.\n", stderr);
        return false;
    }
    const auto incomplete_quiet = Gap{long_guard_samples + 7 * long_block_samples + long_block_samples / 2, 37};
    const auto quiet_gap = run_record(partial, message, 12., seed, true, incomplete_quiet);
    if (!receive_shape(quiet_gap, partial, gapped_shape) || quiet_gap.receipts[2].observed_blocks != 2
        || quiet_gap.receipts[2].completed || quiet_gap.receipts[3].completed || !quiet_gap.receipts[4].completed) {
        std::fputs("A below-cutoff partial observation counted toward quiet completion.\n", stderr);
        return false;
    }

    auto day = flat;
    day.blocks_per_word = 8438; // More than 24 hours of active airtime.
    const auto pending = run_record(day, std::span(message).subspan(1), 12., seed, true, {}, 5 * guard_window);
    if (!pending.receipts.empty() || pending.max_retained_samples > guard_window) {
        std::fputs("A partial day-scale word retained extra IQ or emitted a receipt.\n", stderr);
        return false;
    }

    const LongReceiverConfig wider{.first_ordinal = high_ordinal + 100, .blocks_per_word = 3,
        .key = long_default_key, .tone_seconds = .04, .doppler_width_hz = 8., .excess_delay_seconds = .000125,
        .cutoff = 7., .evidence = LongEvidence::Covariance, .tone_positions = 64};
    const auto configured = run_record(wider, message, 25., 0x7d609da0c70cf03aULL, true, {}, {}, true);
    constexpr std::array wider_shape{present, absent, absent, absent, absent};
    if (!receive_shape(configured, wider, wider_shape) || configured.receipts.front().candidate_word != message.front()
        || configured.receipts.back().completions != 1) {
        std::fputs("Configured 40 ms dwell, 8 Hz spread or changing receiver gain failed.\n", stderr);
        return false;
    }
    std::printf("Long streaming smoke: bit-exact chunk parity above ordinal 2^32,"
                " real quiet closure, interior erasure, positive-only partial DATA, missing/nonfinite/EOF controls,"
                " bounded partial day, and configured 64-position 40 ms / 8 Hz / 0.125 ms diffuse IQ passed"
                " (max %zu retained samples).\n",
                std::max({bulk.max_retained_samples, irregular.max_retained_samples, gapped.max_retained_samples,
                          pending.max_retained_samples, configured.max_retained_samples}));
    return true;
}

struct Draws {
    unsigned training, data, silent;
};

struct Case {
    const char* name;
    std::uint64_t blocks_per_word;
    double path_loss_db, noise_dbm_hz, doppler_width_hz, excess_delay_seconds;
    LongEvidence evidence;
    Draws draws;
    bool search_apertures;
    double tx_mw{2.}, tone_seconds{.16};
    std::size_t tone_positions{long_full_positions};
    std::optional<ToneInterference> interference{};
    bool whiten_reference{};
    bool use_cutoff_floor{true};
};

constexpr auto covariance = LongEvidence::Covariance;
constexpr auto coherent = LongEvidence::Coherent;
constexpr std::array hf_screen{
    Case{"40-minute Moderate", 234, 150., -140., .5, .001, covariance, {1, 2, 2}, true},
    Case{"60-minute Moderate", 351, 150., -140., .5, .001, covariance, {1, 2, 2}, true},
};

struct Seeds {
    std::uint64_t training, data, silent;
};
constexpr Seeds hf_seeds{0xd0bd11137ce58500ULL, 0x544c322afff86300ULL, 0x9fa253ef8834ad00ULL};
constexpr Seeds confirm_seeds{0x36b517a29ed92e00ULL, 0xb8a9730d65ef1a00ULL, 0x608c47a16ced5300ULL};
constexpr Seeds day_seeds{0xc316ab87b22c5b00ULL, 0x731a6d8549e5cc00ULL, 0x0e9d5875664ee600ULL};
constexpr Seeds fast_seeds{0xe2593a818b6f6500ULL, 0x3d14a2d083ec1600ULL, 0x97e295c0b501b400ULL};
constexpr Seeds line_seeds{0xd4dc355ab73f3200ULL, 0x2246a49341d67600ULL, 0xad7ba8658e234a00ULL};
constexpr Seeds cutoff_seeds{0x8d51b5ce30fd7100ULL, 0xa4a03b8f0b752900ULL, 0x5330c42dceb0a400ULL};
constexpr Seeds slow_seeds{0x6f737a1ed44c3400ULL, 0xbab0ab5b4fa66800ULL, 0x18bace02d8eb0160ULL};

constexpr int quiet = -1;
struct Outcomes {
    unsigned candidate_matches{}, correct{}, wrong{}, absent{}, closed{}, extra{}, silent_admissions{}, unavailable{};
    double data_score_min{std::numeric_limits<double>::infinity()};
    double data_score_max{-std::numeric_limits<double>::infinity()};
    double elapsed_max{}, receiver_max{}, ingest_max{};
    std::size_t retained_max{};
};

struct Trial {
    std::optional<Record> record;
    std::string error;
};

bool run_trials(const Case& scenario, double cutoff, std::uint64_t seed_base, bool data, std::span<Trial> output) {
    const auto start = Clock::now();
    std::atomic<std::size_t> next{};
    const auto workers = std::min({output.size(), std::size_t{3},
        static_cast<std::size_t>(std::max(1U, std::thread::hardware_concurrency()))});
    const auto work = [&] {
        for (auto i = next.fetch_add(1); i < output.size(); i = next.fetch_add(1)) {
            const auto seed = seed_base + i;
            const int word = data ? payloads[i % payloads.size()] : quiet;
            const std::array truth{word, quiet, quiet, quiet};
            const LongReceiverConfig rx{.first_ordinal = high_ordinal + (seed & 0xffffU),
                .blocks_per_word = scenario.blocks_per_word, .key = long_default_key,
                .tone_seconds = scenario.tone_seconds,
                .doppler_width_hz = scenario.doppler_width_hz, .excess_delay_seconds = scenario.excess_delay_seconds,
                .cutoff = cutoff, .evidence = scenario.evidence, .search_apertures = scenario.search_apertures,
                .tone_positions = scenario.tone_positions, .whiten_reference = scenario.whiten_reference};
            try {
                output[i].record = run_record(rx, truth,
                    carrier_to_noise(scenario.tx_mw, scenario.path_loss_db, scenario.noise_dbm_hz),
                    seed, false, {}, {}, false, scenario.interference);
                const auto& receipts = output[i].record->receipts;
                if (receipts.size() != truth.size()) throw std::runtime_error("Missing complete receipt.");
                for (std::size_t j = 0; j < receipts.size(); ++j) {
                    if (receipts[j].first_ordinal != rx.first_ordinal + j * rx.blocks_per_word
                        || receipts[j].blocks != rx.blocks_per_word || receipts[j].observed_blocks != receipts[j].blocks
                        || receipts[j].outcome == LongOutcome::Unavailable
                        || !std::isfinite(receipts[j].score)) throw std::runtime_error("Unexpected unavailable receipt.");
                    if ((receipts[j].outcome == LongOutcome::Present) != (receipts[j].score > cutoff))
                        throw std::runtime_error("Native admission disagrees with the resolved score and cutoff.");
                }
            } catch (const std::exception& error) {
                output[i].error = error.what();
            }
        }
    };
    if (output.empty()) return true;
    {
        std::vector<std::jthread> pool;
        for (std::size_t i = 1; i < workers; ++i) pool.emplace_back(work);
        work();
    }
    for (std::size_t i = 0; i < output.size(); ++i) {
        if (output[i].error.empty()) continue;
        std::fprintf(stderr, "%s trial %zu: %s\n", scenario.name, i, output[i].error.c_str());
        return false;
    }
    std::printf("%s %s %zu complete record%s in %.2f s with %zu independent worker%s.\n", scenario.name,
        data ? "DATA" : cutoff == no_admission ? "calibration" : "silent holdout", output.size(),
        output.size() == 1 ? "" : "s", std::chrono::duration<double>(Clock::now() - start).count(),
        workers, workers == 1 ? "" : "s");
    std::fflush(stdout);
    return true;
}

void add_trial(Outcomes& totals, const Record& record, bool data, unsigned i,
               std::optional<double> paired_cutoff = {}) {
    const auto& receipts = record.receipts;
    totals.elapsed_max = std::max(totals.elapsed_max, record.elapsed_seconds);
    totals.receiver_max = std::max(totals.receiver_max, record.receiver_seconds);
    totals.ingest_max = std::max(totals.ingest_max, record.longest_ingest_seconds);
    totals.retained_max = std::max(totals.retained_max, record.max_retained_samples);
    for (const auto& receipt : receipts) totals.unavailable += receipt.outcome == LongOutcome::Unavailable;
    const auto admitted = [&](const LongReceipt& receipt) {
        if (receipt.outcome == LongOutcome::Unavailable) return false;
        return paired_cutoff ? receipt.score > *paired_cutoff : receipt.outcome == LongOutcome::Present;
    };
    if (!data) {
        totals.silent_admissions += std::any_of(receipts.begin(), receipts.end(), admitted);
        return;
    }
    const auto& active = receipts.front();
    const bool accepted = admitted(active);
    const bool matches = active.candidate_word == payloads[i % payloads.size()];
    const bool correct = accepted && matches;
    const bool extra = std::any_of(receipts.begin() + 1, receipts.end(), admitted);
    totals.candidate_matches += matches;
    totals.correct += correct;
    totals.wrong += accepted && !correct;
    totals.absent += !accepted && active.outcome != LongOutcome::Unavailable;
    totals.extra += extra;
    // The counterfactual closure has one DATA followed by complete, scored
    // opportunities. If none admits an extra word, two are enough to close.
    const bool closed = paired_cutoff ? receipts.size() >= 3 && std::none_of(receipts.begin(), receipts.end(),
        [](const LongReceipt& receipt) { return receipt.outcome == LongOutcome::Unavailable; })
        : receipts.back().completions == 1;
    totals.closed += correct && !extra && closed;
    totals.data_score_min = std::min(totals.data_score_min, active.score);
    totals.data_score_max = std::max(totals.data_score_max, active.score);
}

bool run_case(const Case& scenario, const Seeds& seeds, std::optional<double> paired_cutoff = {}) {
    const LongReceiverConfig timing{.blocks_per_word = scenario.blocks_per_word, .key = long_default_key,
                                    .tone_seconds = scenario.tone_seconds};
    const double cn0 = carrier_to_noise(scenario.tx_mw, scenario.path_loss_db, scenario.noise_dbm_hz);
    const double starting_cutoff = scenario.use_cutoff_floor ? (scenario.evidence == coherent ? 14. : 6.5) : 0.;
    std::printf("%s: %g mW, %.1f dB net loss, noise %.0f dBm/Hz, C/N0 %+.3f dB-Hz, %.3f Hz / %.3f ms,"
                " %.2f s per word, %s.\n", scenario.name, scenario.tx_mw, scenario.path_loss_db, scenario.noise_dbm_hz,
                cn0, scenario.doppler_width_hz, scenario.excess_delay_seconds * 1000., word_seconds(timing),
                scenario.search_apertures ? "three apertures" : "one aligned aperture");
    if (scenario.interference)
        std::printf("Persistent line at signed bin %+d, %+.1f dB over thermal in one FFT bin.\n",
                    scenario.interference->signed_bin, scenario.interference->bin_over_noise_db);
    std::fflush(stdout);
    std::vector<Trial> training(scenario.draws.training);
    if (!run_trials(scenario, no_admission, seeds.training, false, training)) return false;
    double cutoff = starting_cutoff;
    for (const auto& trial : training)
        for (const auto& receipt : trial.record->receipts) cutoff = std::max(cutoff, receipt.score);
    if (!(cutoff > 0.)) {
        std::fputs("No usable positive cutoff was available before the holdout trials.\n", stderr);
        return false;
    }
    if (training.empty()) {
        std::printf("Prespecified diagnostic cutoff %.17g. This screen uses a separate silent holdout.\n", cutoff);
    } else {
        std::printf("Frozen cutoff %.17g, whole-record training rank nominally at most 1/%u under exchangeability.\n",
                    cutoff, scenario.draws.training + 1);
    }
    std::fflush(stdout);

    std::vector<Trial> data(scenario.draws.data), silent(scenario.draws.silent);
    if (training.empty()) {
        // The prespecified threshold makes these two wholly independent.
        // Run both without waiting for the much longer blank record first.
        bool blank_ok = false;
        std::jthread blank([&] { blank_ok = run_trials(scenario, cutoff, seeds.silent, false, silent); });
        const bool data_ok = run_trials(scenario, cutoff, seeds.data, true, data);
        blank.join();
        if (!blank_ok || !data_ok) return false;
    } else if (!run_trials(scenario, cutoff, seeds.silent, false, silent)
               || !run_trials(scenario, cutoff, seeds.data, true, data)) {
        return false;
    }
    Outcomes totals;
    for (unsigned i = 0; i < silent.size(); ++i) add_trial(totals, *silent[i].record, false, i);
    for (unsigned i = 0; i < data.size(); ++i) add_trial(totals, *data[i].record, true, i);
    std::printf("%s: %u/%u correct raw candidates, %u/%u correct admissions, %u wrong, %u absent,"
                " %u clean closures, %u records with extra words,"
                " %u/%u silent admissions, %u unavailable receipts, DATA score %.6f to %.6f;"
                " %.3fs max full simulation, %.3fs max receiver only, %.3fs max ingest, %zu max retained IQ samples.\n",
                scenario.name, totals.candidate_matches, scenario.draws.data, totals.correct, scenario.draws.data,
                totals.wrong, totals.absent, totals.closed,
                totals.extra, totals.silent_admissions, scenario.draws.silent, totals.unavailable,
                totals.data_score_min, totals.data_score_max, totals.elapsed_max, totals.receiver_max,
                totals.ingest_max, totals.retained_max);
    if (paired_cutoff) {
        Outcomes frozen, counterpart;
        for (unsigned i = 0; i < silent.size(); ++i) add_trial(counterpart, *silent[i].record, false, i, paired_cutoff);
        for (unsigned i = 0; i < data.size(); ++i) {
            add_trial(frozen, *data[i].record, true, i, cutoff);
            add_trial(counterpart, *data[i].record, true, i, paired_cutoff);
        }
        if (frozen.closed != totals.closed) {
            std::fputs("Same-receipt closure calculation did not match native completion.\n", stderr);
            return false;
        }
        std::printf("Same complete receipts, fixed cutoff %.6g: %u/%u correct, %u wrong, %u absent, "
                    "%u clean closures, %u records with extra words, %u/%u silent admissions.\n", *paired_cutoff,
                    counterpart.correct, scenario.draws.data, counterpart.wrong, counterpart.absent,
                    counterpart.closed, counterpart.extra, counterpart.silent_admissions, scenario.draws.silent);
    }
    std::fflush(stdout);
    return true;
}

} // namespace

bool check_long_fsk_link() {
    try {
        return check_long_fsk_oracles() && check_stream();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Long receiver smoke failed: %s\n", error.what());
        return false;
    }
}

bool measure_long_fsk_link() {
    for (const auto& scenario : hf_screen)
        if (!run_case(scenario, hf_seeds)) return false;
    return true;
}

bool confirm_long_fsk_link() {
    constexpr Case confirmation{"60-minute Moderate confirmation", 351, 150., -140., .5, .001,
                                covariance, {7, 6, 6}, true};
    return run_case(confirmation, confirm_seeds);
}

bool measure_long_fsk_day() {
    // Four public opportunities stream more than four days of IQ per
    // record. Use the prespecified covariance cutoff without DATA tuning.
    constexpr Case day{"Day-length cold quiet diffuse", 8438, 180., -160., .1, .0005, covariance, {0, 1, 1}, false};
    return run_case(day, day_seeds);
}

bool measure_long_fsk_profiles() {
    constexpr Draws draws{15, 8, 8};
    const Case longer_tone{.name = "20 Hz diffuse, 160 ms / 256 positions", .blocks_per_word = 10,
        .path_loss_db = 135.5, .noise_dbm_hz = -140., .doppler_width_hz = 20., .excess_delay_seconds = .0005,
        .evidence = covariance, .draws = draws, .search_apertures = true,
        .tone_positions = 256, .use_cutoff_floor = false};
    auto shorter_tone = longer_tone;
    shorter_tone.name = "20 Hz diffuse, 40 ms / 64 positions";
    shorter_tone.blocks_per_word = 40;
    shorter_tone.tone_seconds = .04;
    shorter_tone.tone_positions = 64;
    if (!run_case(longer_tone, fast_seeds) || !run_case(shorter_tone, fast_seeds)) return false;

    const Case plain{.name = "Persistent line, row reference", .blocks_per_word = 12,
        .path_loss_db = 150., .noise_dbm_hz = -140., .doppler_width_hz = .5, .excess_delay_seconds = .001,
        .evidence = covariance, .draws = draws, .search_apertures = true, .tx_mw = 10.,
        .interference = ToneInterference{31, 20.}, .use_cutoff_floor = false};
    auto robust = plain;
    robust.name = "Persistent line, robust reference";
    robust.whiten_reference = true;
    return run_case(plain, line_seeds) && run_case(robust, line_seeds);
}

bool measure_long_fsk_slow_profile() {
    const Case wider{.name = "0.01 Hz diffuse, 160 ms / nominal 2200 Hz", .blocks_per_word = 100,
        .path_loss_db = 156., .noise_dbm_hz = -140., .doppler_width_hz = .01, .excess_delay_seconds = .0005,
        .evidence = covariance, .draws = {7, 4, 4}, .search_apertures = false, .use_cutoff_floor = false};
    auto narrower = wider;
    narrower.name = "0.01 Hz diffuse, 1.6 s / nominal 220 Hz";
    narrower.blocks_per_word = 10;
    narrower.tone_seconds = 1.6;
    return run_case(wider, slow_seeds) && run_case(narrower, slow_seeds);
}

bool qualify_long_fsk_cutoff() {
    constexpr Case qualified{.name = "60-minute Moderate independent cutoff qualification", .blocks_per_word = 351,
        .path_loss_db = 150., .noise_dbm_hz = -140., .doppler_width_hz = .5, .excess_delay_seconds = .001,
        .evidence = covariance, .draws = {31, 8, 12}, .search_apertures = true, .use_cutoff_floor = false};
    return run_case(qualified, cutoff_seeds, 6.5);
}

} // namespace matrix_detector_mockup
