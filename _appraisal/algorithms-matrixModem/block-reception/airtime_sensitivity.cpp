// Native fixed-power airtime comparison with a common null exposure.
#define main matrix_block_reception_main
#include "block_reception.cpp"
#undef main
#include "../detector-ui/diffuse-channel.hpp"
#include "soft-receiver.hpp"

namespace {
constexpr int blocks = 4, data_first = 164, data_positions = 128;
constexpr int receiver_rate = matrix_detector_mockup::sample_rate_hz;
constexpr int calibration_draws = 63, null_draws = 96, data_draws = 72;
constexpr uint64_t schedule_key = 0xaa6218f2ULL;
constexpr uint64_t calibration_seed = 0x777d8ff97af07d8dULL;
constexpr uint64_t null_seed = 0x4f563e18ccfb7502ULL;
constexpr uint64_t data_seed = 0x91eff073dc265a45ULL;
constexpr std::array durations{1, 2, 4};
constexpr std::array timing_offsets{0, pad};
constexpr std::array flat_levels{6., 8., 10., 12., 14., 16.};
constexpr std::array diffuse_levels{10., 12., 14., 16., 18., 20., 22.};

struct AirtimeChannel {
    const char* name;
    double width_hz;
    double delay_seconds;
    std::span<const double> levels;
};

constexpr std::array airtime_channels{
    AirtimeChannel{"AWGN", 0., 0., flat_levels},
    AirtimeChannel{"Moderate", .5, .001, diffuse_levels},
    AirtimeChannel{"Disturbed", 1., .002, diffuse_levels},
};

constexpr std::array method_names{"Energy", "Covariance", "Flat coherent"};
constexpr std::array routes{SoftRoute::Energy, SoftRoute::Correlated, SoftRoute::Flat};
using DecisionFamily = std::array<Best, method_names.size()>;
using ByTiming = std::array<DecisionFamily, timing_offsets.size()>;
using ByDuration = std::array<ByTiming, durations.size()>;
using Schedules = std::vector<Schedule>;

struct Waveform {
    std::vector<Sample> background;
    std::vector<Sample> direct;
    std::vector<Sample> echo;
    int echo_delay_samples{};
    int ordinal{};
    int word{};
};

Waveform make_waveform(const AirtimeChannel& channel, const Schedules& schedules,
                       uint64_t seed, int draw, bool active) {
    constexpr int count = blocks * nsamples + 2 * pad;
    mm::Rng rng(seed, draw);
    const int ordinal = rng.next() % nfixtures;
    const int word = rng.next() % words;
    const double phase = tau * rng.uniform();
    Waveform result{noise(count, rng), {}, {},
        int(std::ceil(channel.delay_seconds * receiver_rate)), ordinal, word};
    if (!active) return result;

    result.direct.resize(count);
    if (channel.width_hz > 0.) result.echo.resize(count);
    const double unit_block_db = mm::db(double(nsamples));
    for (int b = 0; b < blocks; ++b) {
        const auto& schedule = schedules[ordinal + b];
        const int start = pad + b * nsamples;
        transmit(result.direct, start, schedule, word, unit_block_db, false, phase, 0.);
        if (!result.echo.empty() && !transmit_fractional(result.echo,
                start + channel.delay_seconds * receiver_rate, schedule, word,
                unit_block_db, false, phase, 0., 0.))
            throw std::runtime_error("Airtime fixture exceeds its delay guard.");
    }
    if (!result.echo.empty()) {
        matrix_detector_mockup::DiffuseChannel fading(channel.width_hz, rng.next());
        // One path realization runs across all copies and through the delayed tail.
        for (int i = pad; i < pad + blocks * nsamples + result.echo_delay_samples; ++i) {
            const auto gain = fading.at(double(i - pad) / receiver_rate);
            result.direct[i] *= static_cast<Sample>(gain[0] * std::sqrt(.5));
            result.echo[i] *= static_cast<Sample>(gain[1] * std::sqrt(.5));
        }
    }
    return result;
}

void add_block(SoftWordBank& bank, const SoftWordBank& block) {
    for (int word = 0; word < words; ++word) {
        bank.energy[word].excess += block.energy[word].excess;
        bank.energy[word].variance += block.energy[word].variance;
        bank.correlated[word].excess += block.correlated[word].excess;
        bank.correlated[word].variance += block.correlated[word].variance;
        bank.flat[word] += block.flat[word];
    }
    bank.tone_count += block.tone_count;
}

bool check_covariance() {
    const matrix_fsk::CovarianceModel model(.16, 6.25, 0., .04, 2, 1);
    const std::array projections{std::array{Sample{1.f, 0.f}, Sample{}},
                                 std::array{Sample{}, Sample{0.f, 1.f}}};
    std::array selected{std::array{0}, std::array{1}};
    std::array<matrix_fsk::CandidateEvidence, 1> diagonal{}, correlated{};
    if (!matrix_fsk::accumulate_covariance(projections, selected, model, diagonal, correlated)) return false;
    // The unit-power diagonal is centered. The +1 bin step has covariance
    // (1-i)/4 after the half-weight taper, giving -1/2 for this phase pair.
    if (diagonal[0].excess != 0. || diagonal[0].variance != 2. ||
        std::abs(correlated[0].excess + .5) > 1e-7 ||
        std::abs(correlated[0].variance - 2.25) > 1e-7) return false;
    selected[1][0] = 2;
    return !matrix_fsk::accumulate_covariance(projections, selected, model, diagonal, correlated)
        && diagonal[0].variance == 2.;
}

bool check_accumulation(const Schedules& schedules, const FloatPlan& fft_plan) {
    const auto& channel = airtime_channels[1];
    const matrix_fsk::CovarianceModel model(matrix_detector_mockup::tone_duration_seconds,
        matrix_detector_mockup::frequency_step_hz, channel.width_hz, channel.delay_seconds, positions);
    const auto waveform = make_waveform(channel, schedules, 0x123fe9a20693583aULL, 0, false);
    const auto samples = std::span<const Sample>(waveform.background);
    SoftWordBank direct{}, combined{};
    for (int b = 0; b < 2; ++b) {
        const auto input = samples.subspan(b * nsamples, nsamples + 2 * pad);
        const auto& schedule = schedules[waveform.ordinal + b];
        SoftWordBank block{};
        if (!accumulate_soft_words(input, schedule, fft_plan, model, pad, direct) ||
            !accumulate_soft_words(input, schedule, fft_plan, model, pad, block)) return false;
        add_block(combined, block);
    }
    if (direct.tone_count != 2 * tones || combined.tone_count != direct.tone_count) return false;
    // The cache changes the order of additions, not the candidate evidence.
    for (int word = 0; word < words; ++word)
        for (auto route : routes) {
            const double expected = soft_word_score(direct, route, word);
            const double measured = soft_word_score(combined, route, word);
            if (!std::isfinite(expected) || std::abs(expected - measured) > 1e-10) return false;
        }
    return true;
}

void update_maxima(DecisionFamily& maxima, const SoftWordBank& bank) {
    if (!bank.tone_count) return;
    for (std::size_t method = 0; method < routes.size(); ++method) {
        const auto best = best_soft_word(bank, routes[method]);
        if (best.score > maxima[method].score) maxima[method] = best;
    }
}

ByDuration score_waveform(const Waveform& waveform, const Schedules& schedules, const FloatPlan& fft_plan,
                          const matrix_fsk::CovarianceModel& model, double block_energy_db) {
    const bool active = !waveform.direct.empty();
    const float amplitude = active ? float(std::sqrt(mm::undb(block_energy_db) / nsamples)) : 0.f;
    auto input = waveform.background;
    if (active)
        for (std::size_t i = 0; i < input.size(); ++i)
            input[i] += amplitude * (waveform.direct[i] + (waveform.echo.empty() ? Sample{} : waveform.echo[i]));

    ByDuration best{};
    for (std::size_t timing = 0; timing < timing_offsets.size(); ++timing) {
        const int offset = timing_offsets[timing];
        const auto samples = std::span<const Sample>(input);
        // Cache all word evidence for blocks shared by several listen windows.
        std::vector<SoftWordBank> cached(blocks);
        for (int b = 0; b < blocks; ++b)
            if (!accumulate_soft_words(samples.subspan(b * nsamples, nsamples + 2 * pad),
                    schedules[waveform.ordinal + b], fft_plan, model, offset, cached[b]))
                throw std::runtime_error("Airtime receiver rejected its scheduled window.");
        for (std::size_t d = 0; d < durations.size(); ++d) {
            const int count = durations[d];
            const int exposed = active ? count : blocks;
            for (int start = 0; start < exposed; start += count) {
                SoftWordBank bank{};
                for (int b = start; b < start + count; ++b) {
                    if (active && offset > 0 && b == count - 1 && count < blocks) {
                        // The short transmission really ends here. Preserve this prefix's
                        // own delayed tail and remove contributions from future copies.
                        const auto span = samples.subspan(b * nsamples, nsamples + 2 * pad);
                        std::vector<Sample> terminal(span.begin(), span.end());
                        const int relative_end = pad + nsamples;
                        const int end = pad + count * nsamples;
                        for (int i = relative_end; i < int(terminal.size()); ++i) {
                            const int absolute = b * nsamples + i;
                            terminal[i] = waveform.background[absolute];
                            if (!waveform.echo.empty() && absolute < end + waveform.echo_delay_samples)
                                terminal[i] += amplitude * waveform.echo[absolute];
                        }
                        if (!accumulate_soft_words(terminal, schedules[waveform.ordinal + b],
                                fft_plan, model, offset, bank))
                            throw std::runtime_error("Airtime receiver rejected its terminal window.");
                    } else {
                        add_block(bank, cached[b]);
                    }
                }
                update_maxima(best[d][timing], bank);
            }
        }
    }
    // The searched branch selects the maximum over its declared timing hypotheses.
    for (auto& family : best)
        for (std::size_t method = 0; method < method_names.size(); ++method)
            if (family[0][method].score > family[1][method].score) family[1][method] = family[0][method];
    return best;
}

template<class T>
using FamilyCounts = std::array<std::array<std::array<T, method_names.size()>,
                                            timing_offsets.size()>, durations.size()>;

struct AirtimeResults {
    FamilyCounts<double> thresholds{};
    FamilyCounts<int> null_hits{};
    std::vector<FamilyCounts<Outcomes>> data;
    double elapsed_seconds{};
};

AirtimeResults measure_airtime(const AirtimeChannel& channel, const Schedules& schedules,
                               const FloatPlan& fft_plan) {
    const auto began = std::chrono::steady_clock::now();
    const matrix_fsk::CovarianceModel model(matrix_detector_mockup::tone_duration_seconds,
        matrix_detector_mockup::frequency_step_hz, channel.width_hz, channel.delay_seconds, positions);
    AirtimeResults out;
    for (auto& duration : out.thresholds)
        for (auto& timing : duration) timing.fill(-INFINITY);
    for (int i = 0; i < calibration_draws; ++i) {
        const auto wave = make_waveform(channel, schedules, calibration_seed, i, false);
        const auto scores = score_waveform(wave, schedules, fft_plan, model, 0.);
        for (std::size_t d = 0; d < durations.size(); ++d)
            for (std::size_t t = 0; t < timing_offsets.size(); ++t)
                for (std::size_t m = 0; m < method_names.size(); ++m)
                    out.thresholds[d][t][m] = std::max(out.thresholds[d][t][m], scores[d][t][m].score);
    }
    for (int i = 0; i < null_draws; ++i) {
        const auto wave = make_waveform(channel, schedules, null_seed, i, false);
        const auto scores = score_waveform(wave, schedules, fft_plan, model, 0.);
        for (std::size_t d = 0; d < durations.size(); ++d)
            for (std::size_t t = 0; t < timing_offsets.size(); ++t)
                for (std::size_t m = 0; m < method_names.size(); ++m)
                    out.null_hits[d][t][m] += scores[d][t][m].score > out.thresholds[d][t][m];
    }
    out.data.resize(channel.levels.size());
    for (int i = 0; i < data_draws; ++i) {
        const auto wave = make_waveform(channel, schedules, data_seed, i, true);
        for (std::size_t level = 0; level < channel.levels.size(); ++level) {
            const auto scores = score_waveform(wave, schedules, fft_plan, model, channel.levels[level]);
            for (std::size_t d = 0; d < durations.size(); ++d)
                for (std::size_t t = 0; t < timing_offsets.size(); ++t)
                    for (std::size_t m = 0; m < method_names.size(); ++m)
                        out.data[level][d][t][m].observe(scores[d][t][m], wave.word, out.thresholds[d][t][m]);
        }
    }
    out.elapsed_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    return out;
}

std::string crossing(const AirtimeChannel& channel, const AirtimeResults& result,
                     std::size_t d, std::size_t t, std::size_t m, double probability) {
    for (std::size_t level = 0; level < channel.levels.size(); ++level) {
        const auto correct = result.data[level][d][t][m].correct;
        if (correct < probability * data_draws) continue;
        const auto hi = std::to_string(int(channel.levels[level]));
        if (level == 0) return "<=" + hi;
        return "(" + std::to_string(int(channel.levels[level - 1])) + "," + hi + "]";
    }
    return ">" + std::to_string(int(channel.levels.back()));
}
} // namespace

int main() {
    const auto started = std::chrono::steady_clock::now();
    const FloatPlan fft_plan(nfft);
    Schedules schedules;
    schedules.reserve(nfixtures + blocks - 1);
    for (int ordinal = 0; ordinal < nfixtures + blocks - 1; ++ordinal)
        schedules.emplace_back(ordinal, schedule_key, 1, data_first, data_positions);
    if (!check_covariance() || !check_accumulation(schedules, fft_plan)) {
        std::cerr << "Covariance phase sign, null variance, or cumulative evidence differs.\n";
        return 1;
    }

    std::array<AirtimeResults, airtime_channels.size()> results;
    {
        std::vector<std::jthread> workers;
        for (std::size_t p = 0; p < airtime_channels.size(); ++p)
            workers.emplace_back([&, p] { results[p] = measure_airtime(airtime_channels[p], schedules, fft_plan); });
    }
    std::cout << "Matrix FSK airtime: thresholds are shared listening-time maxima, 40.96 s per null exposure.\n"
              << calibration_draws << " calibration, " << null_draws << " null holdout and "
              << data_draws << " DATA holdout draws per power. One power level is always a 10.24 s energy reference.\n"
              << "Profile | Arrival candidates | Method | Label copies | 50% bracket dB | 90% bracket dB"
                 " | Null exposures admitting | Cutoff\n";
    for (std::size_t p = 0; p < airtime_channels.size(); ++p) {
        const auto& channel = airtime_channels[p];
        const auto& result = results[p];
        for (std::size_t t = 0; t < timing_offsets.size(); ++t)
            for (std::size_t m = 0; m < method_names.size(); ++m)
                for (std::size_t d = 0; d < durations.size(); ++d)
                    std::cout << channel.name << " | " << t + 1 << " | " << method_names[m]
                              << " | " << 2 * durations[d] << " | " << crossing(channel, result, d, t, m, .5)
                              << " | " << crossing(channel, result, d, t, m, .9) << " | "
                              << result.null_hits[d][t][m] << '/' << null_draws << " | "
                              << std::setprecision(10) << result.thresholds[d][t][m] << '\n';
    }
    std::cout << "\nProfile | Arrival candidates | Method | Label copies | 10.24 s E/N0 dB | Correct | Wrong | Absent\n";
    for (std::size_t p = 0; p < airtime_channels.size(); ++p) {
        const auto& channel = airtime_channels[p];
        const auto& result = results[p];
        for (std::size_t t = 0; t < timing_offsets.size(); ++t)
            for (std::size_t m = 0; m < method_names.size(); ++m)
                for (std::size_t d = 0; d < durations.size(); ++d)
                    for (std::size_t level = 0; level < channel.levels.size(); ++level) {
                        const auto& x = result.data[level][d][t][m];
                        std::cout << channel.name << " | " << t + 1 << " | " << method_names[m]
                                  << " | " << 2 * durations[d] << " | " << channel.levels[level]
                                  << " | " << x.correct << " | " << x.wrong << " | " << x.absent << '\n';
                    }
    }
    std::cout << "Airtime study seconds "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() << '\n';
}
