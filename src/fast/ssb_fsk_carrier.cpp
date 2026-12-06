#include "ssb_carrier.hpp"

#include "fsk_active_acquisition.hpp"
#include "fsk_parallel.hpp"
#include "fsk_schedule.hpp"
#include "short_tile_transform.hpp"
#include "sync_keystream.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace datapump::fast::detail::ssb_carrier {
namespace {

namespace bank = fsk::parallel;
namespace active = fsk::active;
using Complex = std::complex<double>;

constexpr double tau = 2. * std::numbers::pi;
constexpr auto analysis_rate = active::acquisition_analysis_rate;
constexpr auto active_cell = active::data_samples_per_symbol;
constexpr auto active_aperture = active::tone_observation_samples;
constexpr unsigned single_words = 48;
constexpr unsigned bank_words = 24;
constexpr unsigned maximum_tones = 4;

struct CandidateEvidence {
    double contrast = 0.;
    unsigned positive = 0;
    unsigned count = 0;

    void add(double wanted, double alternative) {
        const auto sum = wanted + alternative;
        if (sum > 0.) contrast += (wanted - alternative) / sum;
        positive += wanted > alternative;
        ++count;
    }

    bool passes() const {
        return positive * 3 >= 2 * count && contrast > .13 * count;
    }
};

double rank(const std::array<CandidateEvidence, 2>& folds) {
    if (!folds[0].passes() || !folds[1].passes()) return 0.;
    return (folds[0].contrast + folds[1].contrast) / (folds[0].count + folds[1].count);
}

struct Reference {
    std::uint64_t epoch;
    std::array<std::array<unsigned, bank::group_count>, single_words> words{};
};

std::vector<Reference> references(const Search& search, unsigned count, unsigned groups, unsigned tones, bool banked) {
    std::vector<Reference> known;
    for (const auto epoch : search.epochs) {
        const WaveformContext context(search.profile, search.waveform, epoch);
        auto& reference = known.emplace_back(Reference{epoch});
        for (unsigned cell = 0; cell < count; ++cell) {
            for (unsigned group = 0; group < groups; ++group) {
                reference.words[cell][group] = fsk::label_to_tone(banked ?
                    context.label(WaveformDomain::opening, cell, group, 1) :
                    context.label(WaveformDomain::opening, 0, cell, active::tone_bits(tones)));
            }
        }
    }
    return known;
}

struct BankGeometry {
    explicit BankGeometry(const Profile& profile, double bound) : schedule(profile),
        groups(schedule.groups()), words(groups == 1 ? single_words : bank_words),
        shift(static_cast<int>(std::ceil(bound / bank::bin_hz))),
        low(schedule.tone(0, 0) - shift - 2), high(schedule.tone(groups - 1, 1) + shift + 2) {}

    bank::Schedule schedule;
    unsigned groups, words;
    int shift, low, high;
};

class BankSpectrum {
public:
    static constexpr std::size_t step = bank::observation_samples / 8;
    static constexpr std::size_t core = bank::observation_samples / 2;

    BankSpectrum(const Search& search, const BankGeometry& geometry)
        : width_(geometry.high - geometry.low + 1), low_(geometry.low) {
        std::array<double, bank::observation_samples> hann{};
        for (std::size_t i = 0; i < hann.size(); ++i)
            hann[i] = .5 - .5 * std::cos(tau * i / hann.size());
        const auto first = search.first_origin + core;
        const auto last = search.last_origin + (geometry.words - 1) * bank::cell_samples + core;
        values_.resize(((last - first) / step + 1) * width_);
        for (std::size_t at = first; at <= last && !search.stop.stop_requested(); at += step) {
            std::array<Complex, bank::observation_samples> bins;
            for (std::size_t n = 0; n < bins.size(); ++n) bins[n] = hann[n] * search.pcm[at + n];
            transform_.apply(bins, false);
            auto out = values_.begin() + (at - first) / step * width_;
            for (auto k = geometry.low; k <= geometry.high; ++k)
                *out++ = static_cast<float>(std::norm(bins[k]));
        }
    }

    std::span<const float> at(std::size_t origin_steps, unsigned cell) const {
        static_assert(bank::cell_samples % step == 0);
        const auto index = origin_steps + cell * bank::cell_samples / step;
        return std::span(values_).subspan(index * width_, width_);
    }

    double power(std::span<const float> observation, int bin) const {
        return observation[bin - low_];
    }

    double tone_power(std::span<const float> observation, int bin) const {
        return power(observation, bin - 1) + power(observation, bin) + power(observation, bin + 1);
    }

private:
    acoustic_ofdm::ThreePlaneTileTransform<512> transform_;
    std::size_t width_;
    int low_;
    std::vector<float> values_;
};

std::optional<Proposal> bank_proposal(const Search& search) {
    const BankGeometry geometry(search.profile, search.bound_hz);
    if (search.input_rate != bank::audio_rate || geometry.low < 0 ||
        geometry.high >= static_cast<int>(bank::observation_samples / 2)) return {};
    const auto known = references(search, geometry.words, geometry.groups, 2, true);
    const BankSpectrum spectrum(search, geometry);
    std::optional<Proposal> best;
    for (std::size_t origin = search.first_origin;
         origin <= search.last_origin && !search.stop.stop_requested(); origin += BankSpectrum::step) {
        const auto phase = (origin - search.first_origin) / BankSpectrum::step;
        for (const auto& reference : known) {
            for (int shift = -geometry.shift; shift <= geometry.shift; ++shift) {
                std::array<CandidateEvidence, 2> folds{};
                double weighted = 0., energy = 0.;
                for (unsigned cell = 0; cell < geometry.words; ++cell) {
                    const auto observation = spectrum.at(phase, cell);
                    for (unsigned lane = 0; lane < geometry.groups; ++lane) {
                        const auto label = reference.words[cell][lane];
                        const auto wanted = geometry.schedule.tone(lane, label) + shift;
                        const auto other = geometry.schedule.tone(lane, 1U - label) + shift;
                        const auto a = spectrum.tone_power(observation, wanted);
                        const auto b = spectrum.tone_power(observation, other);
                        folds[cell % 2].add(a, b);
                        if (a <= b) continue;
                        // Same-cell differential fades can decorrelate phase. Use
                        // the energy centroid across independently addressed cells.
                        for (int delta = -2; delta <= 2; ++delta) {
                            const auto power = spectrum.power(observation, wanted + delta);
                            energy += power;
                            weighted += delta * power;
                        }
                    }
                }
                const auto score = rank(folds);
                // Weak chance arrangements among many noise-only frequency
                // and timing trials must not replace the ordinary receiver.
                if (score < .35 || (best && score <= best->score) || energy <= 0.) continue;
                const auto offset = (shift + weighted / energy) * bank::bin_hz;
                if (std::abs(offset) > search.bound_hz + .5 * bank::bin_hz) continue;
                best = Proposal{reference.epoch, origin, std::clamp(offset, -search.bound_hz, search.bound_hz), score};
            }
        }
    }
    return search.stop.stop_requested() ? std::nullopt : best;
}

void projection(std::span<const Complex> samples, double frequency, std::span<Complex> prefix) {
    const auto step = std::polar(1., -tau * frequency / analysis_rate);
    Complex oscillator = 1.;
    prefix.front() = {};
    for (std::size_t i = 0; i < samples.size(); ++i) {
        prefix[i + 1] = prefix[i] + samples[i] * oscillator;
        oscillator *= step;
    }
}

std::optional<Proposal> active_proposal(const Search& search) {
    if (!active::supported_tone_count(search.profile.fsk_tones)) return {};
    constexpr double frequency_step = 7.8125;
    constexpr unsigned first_core = (active_cell - active_aperture) / 2;
    constexpr unsigned half_core = active_aperture / 2;
    constexpr double maximum_half_phase = tau * frequency_step / 2. * half_core / analysis_rate;
    const auto tones = search.profile.fsk_tones;
    const auto known = references(search, single_words, 1, tones, false);
    const auto input = search.pcm.subspan(search.first_origin, search.last_origin - search.first_origin +
        fsk_search_samples(search.profile, search.input_rate));
    std::vector<Complex> analysis;
    analysis.reserve(input.size() * analysis_rate / search.input_rate);
    active::FskAnalysisStream mixer(search.input_rate, search.profile.carrier_hz);
    mixer.consume(input, [&](std::uint64_t, Complex x) { analysis.push_back(x); return true; }, search.stop);
    std::vector<double> raw_power(analysis.size() + 1);
    for (std::size_t i = 0; i < analysis.size(); ++i) raw_power[i + 1] = raw_power[i] + std::norm(analysis[i]);

    const auto steps = static_cast<int>(std::ceil(search.bound_hz / frequency_step));
    const auto most_recent = (search.last_origin - search.first_origin) * analysis_rate / search.input_rate;
    std::array<std::vector<Complex>, maximum_tones> projections;
    for (auto& v : std::span(projections).first(tones)) v.resize(analysis.size() + 1);
    std::optional<Proposal> best;
    for (int coarse = -steps; coarse <= steps && !search.stop.stop_requested(); ++coarse) {
        const auto center = std::clamp(coarse * frequency_step, -search.bound_hz, search.bound_hz);
        for (unsigned tone = 0; tone < tones; ++tone) {
            const auto offset = (tone - (tones - 1.) / 2.) * search.profile.fsk_spacing_hz;
            projection(analysis, center + offset, projections[tone]);
        }
        for (std::size_t start = 0; start <= most_recent && !search.stop.stop_requested(); start += active_cell / 8) {
            const auto end = start + (single_words - 1) * active_cell + first_core + active_aperture;
            if (end >= raw_power.size()) break;
            for (const auto& reference : known) {
                std::array<CandidateEvidence, 2> folds{};
                std::array<double, 2> supported{}, received{};
                Complex phase{};
                for (unsigned cell = 0; cell < single_words; ++cell) {
                    const auto at = start + cell * active_cell + first_core;
                    const auto fold = cell % 2;
                    const auto chosen = reference.words[cell][0];
                    double wanted = 0., alternative = 0.;
                    for (unsigned tone = 0; tone < tones; ++tone) {
                        const auto& p = projections[tone];
                        const auto power = std::norm(p[at + active_aperture] - p[at]);
                        if (tone == chosen) wanted = power;
                        else alternative = std::max(alternative, power);
                    }
                    folds[fold].add(wanted, alternative);
                    supported[fold] += wanted;
                    received[fold] += active_aperture * (raw_power[at + active_aperture] - raw_power[at]);
                    if (wanted > alternative) {
                        const auto& p = projections[chosen];
                        const auto left = p[at + half_core] - p[at];
                        const auto right = p[at + active_aperture] - p[at + half_core];
                        phase += right * std::conj(left);
                    }
                }
                if (supported[0] <= .10 * received[0] || supported[1] <= .10 * received[1]) continue;
                // The alternatives can all be weak at a displaced tone
                // plan. Charge the projection against actual aperture power.
                const auto strength = std::sqrt((supported[0] / received[0]) * (supported[1] / received[1]));
                const auto score = rank(folds) * strength;
                if (score < .18 || (best && score <= best->score)) continue;
                // A fine phase slope sees only the same independently selected
                // legal tone in each core, never a phase join between symbols.
                const auto slope = std::clamp(std::arg(phase), -maximum_half_phase, maximum_half_phase);
                const auto offset = center + slope * analysis_rate / (tau * half_core);
                const auto origin = search.first_origin + start * search.input_rate / analysis_rate;
                best = Proposal{reference.epoch, origin, std::clamp(offset, -search.bound_hz, search.bound_hz), score};
            }
        }
    }
    return search.stop.stop_requested() ? std::nullopt : best;
}

} // namespace

std::size_t fsk_search_samples(const Profile& profile, std::uint32_t input_rate) {
    if (bank::uses_bank(profile)) {
        const auto words = bank::matches_single(profile) ? single_words : bank_words;
        return words * bank::cell_samples;
    }
    return fsk::symbol_tick(input_rate, single_words);
}

std::optional<Proposal> find_fsk(const Search& search) {
    constexpr double maximum_search = 250.;
    if (search.input_rate < fsk_public_minimum_hardware_rate || search.input_rate > 192000 ||
        !std::isfinite(search.bound_hz) || search.bound_hz < 0. || search.bound_hz > maximum_search ||
        search.first_origin > search.last_origin || search.last_origin > search.pcm.size() ||
        search.last_origin - search.first_origin > search.input_rate / 2 || search.epochs.empty() ||
        search.epochs.size() > 3 || search.stop.stop_requested() ||
        fsk_search_samples(search.profile, search.input_rate) > search.pcm.size() - search.last_origin)
        return {};
    return bank::uses_bank(search.profile) ? bank_proposal(search) : active_proposal(search);
}

} // namespace datapump::fast::detail::ssb_carrier
