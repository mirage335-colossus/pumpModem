// Standalone diagnostic. The private native scorer and waveform stay in one TU.
#define main matrix_block_reception_main
#include "block_reception.cpp"
#undef main
#include "../detector-ui/diffuse-channel.hpp"

namespace {
constexpr int data_first = 164, data_positions = 128;
constexpr int calibration_count = 119, null_count = 120, data_count = 96;
constexpr int max_echo_samples = 7;
constexpr int fs = matrix_detector_mockup::sample_rate_hz;
constexpr uint64_t timing_key = 0xaa6218f2;
constexpr uint64_t calibration_seed = 0x9bd74af18ac71255ULL;
constexpr uint64_t null_seed = 0x7da60494cb1284bfULL;
constexpr uint64_t data_seed = 0xa3fc642a151569c3ULL;
constexpr std::array levels{8., 14., 18., 22.};

struct Channel {
    const char* name;
    double width_hz;
    double delay_ms;
};

constexpr std::array profiles{
    Channel{"AWGN", 0., 0.},
    Channel{"0.5 Hz/1 ms", .5, 1.},
    Channel{"1 Hz/2 ms", 1., 2.},
};

struct ChannelRecord {
    double delay_samples{};
    std::vector<std::array<Sample, 2>> taps;
    std::vector<Sample> signal;
};

ChannelRecord make_record(Channel profile, uint64_t seed, int draw, const Trial& trial,
                          const Schedule& schedule, bool data) {
    constexpr size_t sample_count = nsamples + 2 * pad;
    ChannelRecord record{profile.delay_ms * fs / 1000.,
        std::vector<std::array<Sample, 2>>(sample_count), std::vector<Sample>(sample_count)};
    std::optional<matrix_detector_mockup::DiffuseChannel> fading;
    if (profile.width_hz != 0.) {
        uint64_t seed_state = seed ^ (0x3e63be0deb8c7931ULL * (draw + 1));
        fading.emplace(profile.width_hz, mm::Rng::splitmix(seed_state));
    }

    const int echo_samples = int(std::ceil(record.delay_samples));
    const double source_energy_db = mm::db(double(nsamples));
    std::vector<Sample> direct(sample_count), echo(sample_count);
    if (data) {
        transmit(direct, pad, schedule, trial.word, source_energy_db, false, trial.phase, 0.);
        if (fading && !transmit_fractional(echo, pad + record.delay_samples, schedule, trial.word,
                                           source_energy_db, false, trial.phase, 0., 0.))
            throw std::runtime_error("Transmit fixture delay exceeds its guard.");
    }

    for (int i = pad; i < pad + nsamples + echo_samples; ++i) {
        auto& tap = record.taps[i];
        if (fading) {
            const auto gains = fading->at(double(i - pad) / fs);
            for (size_t ray = 0; ray < gains.size(); ++ray)
                tap[ray] = static_cast<Sample>(gains[ray] * std::sqrt(.5));
        } else {
            tap[0] = {1.f, 0.f};
        }
        if (data) record.signal[i] = tap[0] * direct[i] + tap[1] * echo[i];
    }
    return record;
}

// Same offsets, full-band medians, apertures and word standardization as the
// native energy score. Keep the normalized evidence continuous.
struct WhiteFloorEnergy { Best searched, aligned; };

Best soft_energy(std::span<const Sample> samples, const Schedule& schedule, const FloatPlan& plan,
                 WhiteFloorEnergy* white_floor = nullptr) {
    constexpr int bins = positions + 4;
    Best best;
    std::array<Sample, nfft> spectrum{};
    std::array<std::array<float, bins>, tones> power{};
    for (int offset : offsets) {
        for (int t = 0; t < tones; ++t) {
            std::copy_n(samples.begin() + (pad + offset + t * nfft), nfft, spectrum.begin());
            fft(spectrum, false, plan);
            for (int p = 0; p < bins; ++p)
                power[t][p] = std::norm(spectrum[fft_bin(p - 2)]);
        }
        // Sum the true one-bin energies in unit noise-bin units. This is the
        // likelihood ranking for independent equal-variance Gaussian gains
        // across tone cells on a known white floor and calendar.
        if (white_floor) {
            std::array<double, words> sum{};
            for (int t = 0; t < tones; ++t)
                for (int word = 0; word < words; ++word)
                    sum[word] += power[t][schedule.position[t][word] + 2] / nfft;
            const auto winner = std::max_element(sum.begin(), sum.end());
            const Best score{*winner, int(winner - sum.begin())};
            if (score.score > white_floor->searched.score) white_floor->searched = score;
            if (offset == 0) white_floor->aligned = score;
        }

        for (int p = 0; p < bins; ++p) {
            std::array<float, tones> column{};
            for (int t = 0; t < tones; ++t) column[t] = power[t][p];
            const float median = quantile(column, tones / 2);
            for (auto& row : power) row[p] = median > 0 ? row[p] / median : 0;
        }
        std::array<std::array<float, words>, 2> sums{};
        for (int t = 0; t < tones; ++t) {
            const auto& row = power[t];
            auto copy = row;
            const float median = quantile(copy, bins / 2);
            const float scale = median > 0 ? float(std::log(2.) / median * 15. / 6.) : 0;
            std::array<float, positions> narrow{}, wide{};
            for (int p = data_first; p < data_first + data_positions; ++p) {
                narrow[p] = row[p + 2] * scale;
                wide[p] = std::accumulate(row.begin() + p, row.begin() + p + 5, 0.f) * scale / 5.f;
            }
            for (int word = 0; word < words; ++word) {
                const auto p = schedule.position[t][word];
                sums[0][word] += narrow[p];
                sums[1][word] += wide[p];
            }
        }
        for (const auto& sum : sums) {
            const auto score = standardized_best(sum);
            if (score.score > best.score) best = score;
        }
    }
    return best;
}

// Exact AWGN known-waveform likelihood for sampled rectangular tones and the
// supplied two complex tap histories, up to floating-point arithmetic. DFTs
// give both tap-matched correlations. The norm includes within-cell and
// adjacent-cell cross terms where the two paths overlap.
Best genie_score(std::span<const Sample> received, const ChannelRecord& record,
                 const Schedule& schedule, double phase, double amplitude, const FloatPlan& plan,
                 std::array<double, words>* captured = nullptr) {
    using Complex = std::complex<double>;
    const int echo_start = int(std::ceil(record.delay_samples));
    if (echo_start > max_echo_samples) throw std::runtime_error("Echo exceeds the diagnostic bound.");
    std::array<Complex, positions> echo_phase{}, echo_rotation{};
    std::array<std::array<Complex, max_echo_samples>, positions> previous{}, current{};
    for (int p = data_first; p < data_first + data_positions; ++p) {
        const double omega = tau * (p - positions / 2) / nfft;
        echo_phase[p] = std::polar(1., -omega * (echo_start - record.delay_samples));
        echo_rotation[p] = std::polar(1., -omega * record.delay_samples);
        for (int j = 0; j < echo_start; ++j) {
            previous[p][j] = std::polar(1., omega * (j - record.delay_samples));
            current[p][j] = std::polar(1., -omega * j);
        }
    }

    std::array<double, words> projections{}, energy{};
    for (int t = 0; t < tones; ++t) {
        const int frame = pad + t * nfft;
        std::array<Sample, nfft> direct{}, echo{};
        double diagonal = 0.;
        Complex same_cell{};
        std::array<Complex, max_echo_samples> boundary{};
        const Complex undo_phase = std::polar(1., -phase) *
            Complex(inverse_quarter_turn[schedule.quarter_phase[t]]);
        if (t > 0) {
            const Complex phase_difference = static_cast<Complex>(inverse_quarter_turn[schedule.quarter_phase[t]])
                * std::conj(static_cast<Complex>(inverse_quarter_turn[schedule.quarter_phase[t - 1]]));
            for (int j = 0; j < echo_start; ++j) {
                const auto& [a, b] = record.taps[frame + j];
                boundary[j] = std::conj(Complex(a)) * Complex(b) * phase_difference;
            }
        }
        for (int j = 0; j < nfft; ++j) {
            const auto& [a, b] = record.taps[frame + j];
            const auto b_later = record.taps[frame + echo_start + j][1];
            direct[j] = received[frame + j] * std::conj(a);
            echo[j] = received[frame + echo_start + j] * std::conj(b_later);
            diagonal += std::norm(Complex(a)) + std::norm(Complex(b_later));
            if (j >= echo_start) same_cell += std::conj(Complex(a)) * Complex(b);
        }
        fft(direct, false, plan);
        fft(echo, false, plan);

        std::array<double, positions> projected{}, cell_energy{};
        for (int p = data_first; p < data_first + data_positions; ++p) {
            const int k = fft_bin(p);
            projected[p] = std::real((Complex(direct[k]) + Complex(echo[k]) * echo_phase[p]) * undo_phase);
            cell_energy[p] = diagonal + 2. * std::real(same_cell * echo_rotation[p]);
        }
        for (int word = 0; word < words; ++word) {
            const auto p = schedule.position[t][word];
            projections[word] += projected[p];
            energy[word] += cell_energy[p];
            if (t > 0) {
                const auto prior = schedule.position[t - 1][word];
                for (int j = 0; j < echo_start; ++j)
                    energy[word] += 2. * std::real(boundary[j] * previous[prior][j] * current[p][j]);
            }
        }
    }
    std::array<double, words> scores{};
    for (int word = 0; word < words; ++word)
        scores[word] = 2. * amplitude * projections[word] - amplitude * amplitude * energy[word];
    if (captured) *captured = scores;
    const auto best = std::max_element(scores.begin(), scores.end());
    return {*best, int(best - scores.begin())};
}

constexpr std::array names{"Native energy", "Native coherent", "Soft energy, coded IQ",
                           "Soft energy, float IQ", "Searched white-floor energy", "Aligned white-floor energy",
                           "Known-channel coherent"};
using Scores = std::array<Best, names.size()>;
using ByLevel = std::array<Scores, levels.size()>;

ByLevel evaluate(Channel profile, uint64_t seed, int draw, bool data,
                 const std::vector<Schedule>& schedules, const FloatPlan& plan) {
    Trial trial(seed, draw);
    const auto& schedule = schedules[trial.ordinal];
    const auto record = make_record(profile, seed, draw, trial, schedule, data);
    ByLevel result{};
    for (size_t level = 0; level < levels.size(); ++level) {
        const double amplitude = std::sqrt(mm::undb(levels[level]) / nsamples);
        auto received = trial.samples;
        if (data)
            for (size_t i = 0; i < received.size(); ++i)
                received[i] += static_cast<float>(amplitude) * record.signal[i];
        auto& scores = result[level];
        if (data || level == 0) {
            const auto native = score_banks(received, schedule, plan, false, true);
            scores[0] = native.original;
            scores[1] = native.coherent;
            scores[2] = soft_energy(sample_codes(received), schedule, plan);
            WhiteFloorEnergy white_floor;
            scores[3] = soft_energy(received, schedule, plan, &white_floor);
            scores[4] = white_floor.searched;
            scores[5] = white_floor.aligned;
        } else {
            std::copy_n(result[0].begin(), names.size() - 1, scores.begin());
        }
        scores.back() = genie_score(received, record, schedule, trial.phase, amplitude, plan);
    }
    return result;
}

bool check_genie(const std::vector<Schedule>& schedules, const FloatPlan& plan) {
    for (const auto profile : profiles) {
        Trial trial(0x2e482cccd85ab26dULL, 3);
        const auto& schedule = schedules[trial.ordinal];
        const auto record = make_record(profile, 0x17978d3beb576e27ULL, 3, trial, schedule, true);
        const double amplitude = std::sqrt(mm::undb(18.) / nsamples);
        auto received = trial.samples;
        for (size_t i = 0; i < received.size(); ++i)
            received[i] += static_cast<float>(amplitude) * record.signal[i];
        std::array<double, words> score{};
        genie_score(received, record, schedule, trial.phase, amplitude, plan, &score);
        for (const unsigned word : {trial.word, (trial.word + 1) % words, (trial.word + 997) % words}) {
            trial.word = word;
            const auto independent = make_record(profile, 0x17978d3beb576e27ULL, 3, trial, schedule, true);
            double sample_likelihood = 0.;
            for (size_t i = 0; i < received.size(); ++i) {
                const auto template_sample = amplitude * std::complex<double>(independent.signal[i]);
                sample_likelihood += 2. * std::real(std::conj(template_sample) * std::complex<double>(received[i]))
                    - std::norm(template_sample);
            }
            if (std::abs(score[word] - sample_likelihood) > 2e-4) {
                std::cerr << profile.name << " genie likelihood differs from sample dot product: "
                          << score[word] << " vs " << sample_likelihood << '\n';
                return false;
            }
        }
    }
    return true;
}

struct Results {
    std::array<std::array<double, names.size()>, levels.size()> threshold{};
    std::array<std::array<int, names.size()>, levels.size()> false_admissions{};
    std::array<std::array<Outcomes, names.size()>, levels.size()> outcome{};
    std::array<std::array<PairedDecisions, names.size()>, levels.size()> pair{};
};

Results measure(Channel profile, const std::vector<Schedule>& schedules, const FloatPlan& plan) {
    Results result;
    for (auto& level : result.threshold) level.fill(-INFINITY);
    for (int i = 0; i < calibration_count; ++i) {
        const auto cal = evaluate(profile, calibration_seed, i, false, schedules, plan);
        for (size_t level = 0; level < levels.size(); ++level)
            for (size_t method = 0; method < names.size(); ++method)
                result.threshold[level][method] = std::max(result.threshold[level][method], cal[level][method].score);
    }
    for (int i = 0; i < null_count; ++i) {
        const auto null = evaluate(profile, null_seed, i, false, schedules, plan);
        for (size_t level = 0; level < levels.size(); ++level)
            for (size_t method = 0; method < names.size(); ++method)
                result.false_admissions[level][method] += null[level][method].score > result.threshold[level][method];
    }
    for (int i = 0; i < data_count; ++i) {
        const auto data = evaluate(profile, data_seed, i, true, schedules, plan);
        const int truth = Trial(data_seed, i).word;
        for (size_t level = 0; level < levels.size(); ++level) {
            const auto decide = [&](size_t m) {
                const auto& value = data[level][m];
                return value.score > result.threshold[level][m] ? value.word : -1;
            };
            for (size_t method = 0; method < names.size(); ++method) {
                result.outcome[level][method].observe(data[level][method], truth, result.threshold[level][method]);
                result.pair[level][method].observe(decide(0), decide(method), truth);
            }
        }
    }
    return result;
}
} // namespace

int main() {
    const auto start = std::chrono::steady_clock::now();
    const FloatPlan plan(nfft);
    std::vector<Schedule> schedules;
    for (int ordinal = 0; ordinal < nfixtures; ++ordinal)
        schedules.emplace_back(ordinal, timing_key, 1, data_first, data_positions);
    if (!check_genie(schedules, plan)) return 1;
    std::cout << "Native sensitivity audit: checked exact known-channel reference against sample dot products.\n";
    std::array<Results, profiles.size()> results{};
    {
        std::vector<std::jthread> workers;
        for (size_t p = 0; p < profiles.size(); ++p)
            workers.emplace_back([&, p] { results[p] = measure(profiles[p], schedules, plan); });
    }
    std::cout << "All methods search 1024 words. 119 independent null calibration and 120 null holdout draws, "
                 "96 DATA draws per level and profile.\n"
              << "Profile | E/N0 (dB) | Receiver | Correct | Wrong | Absent | Null hits | Gains/losses vs energy | Cutoff\n";
    for (size_t p = 0; p < profiles.size(); ++p) {
        const auto& result = results[p];
        for (size_t level = 0; level < levels.size(); ++level)
            for (size_t method = 0; method < names.size(); ++method) {
                const auto& outcome = result.outcome[level][method];
                const auto& pair = result.pair[level][method];
                std::cout << profiles[p].name << " | " << levels[level] << " | " << names[method]
                    << " | " << outcome.correct << " | " << outcome.wrong << " | " << outcome.absent
                    << " | " << result.false_admissions[level][method] << " | " << pair.gains << '/' << pair.losses
                    << " | " << std::setprecision(8) << result.threshold[level][method] << '\n';
            }
    }
    std::cout << "Native audit seconds "
        << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << '\n';
}
