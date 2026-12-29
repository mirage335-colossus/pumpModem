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
constexpr double if_frequency_step=15.625;
constexpr std::size_t if_origin_step=bank::observation_samples/8;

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
    explicit BankGeometry(const Profile& profile, double bound,double if_shift_hz) : schedule(profile),
        groups(schedule.groups()), words(groups == 1 ? single_words : bank_words),
        shift(static_cast<int>(std::ceil(bound / bank::bin_hz))),
        if_shift(static_cast<int>(std::llround(if_shift_hz/bank::bin_hz))),
        low(schedule.tone(0, 0) + if_shift - shift - 2),
        high(schedule.tone(groups - 1, 1) + if_shift + shift + 2) {}

    bank::Schedule schedule;
    unsigned groups, words;
    int shift,if_shift,low,high;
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
    const BankGeometry geometry(search.profile, search.bound_hz,search.if_shift_hz);
    if(std::abs(search.if_shift_hz-geometry.if_shift*bank::bin_hz)>.01)return {};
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
                        const auto wanted = geometry.schedule.tone(lane, label) + geometry.if_shift + shift;
                        const auto other = geometry.schedule.tone(lane, 1U - label) + geometry.if_shift + shift;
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
                best = Proposal{reference.epoch, origin,
                    std::clamp(offset, -search.bound_hz, search.bound_hz), score};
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
    active::FskAnalysisStream mixer(search.input_rate, search.profile.carrier_hz+search.if_shift_hz);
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

struct IfCandidate {
    std::uint64_t epoch=0;
    std::size_t origin=0;
    double offset_hz=0.,score=0.;
};

// The slow single-group SSB waveforms cannot reuse the parallel receiver's
// 2 kHz bank. The keyed opening is still short and public, so inspect one
// rectangular symbol aperture on the native 48 kHz IF at each possible
// onset. A 1536-sample transform puts adjacent 31.25 Hz tones two bins apart.
// A second half-bin projection covers residual shifts on a 15.625 Hz grid.
// No unkeyed energy winner can become a receiver lock: every retained proposal
// is passed through the normal addressed opening and held-out confirmation.
class IfSpectrum {
public:
    static constexpr std::size_t transform_size=bank::observation_samples;
    static constexpr std::size_t step=if_origin_step;
    using Transform=acoustic_ofdm::ThreePlaneTileTransform<512>;

    explicit IfSpectrum(const Search& search):transform_(),
        first_(search.first_origin),
        windows_((search.last_origin-search.first_origin)/step+
            (single_words-1)*active_cell*search.input_rate/analysis_rate/step+1),
        low_(static_cast<int>(std::ceil((search.profile.carrier_hz+search.if_shift_hz-search.bound_hz-
            (search.profile.fsk_tones-1.)*search.profile.fsk_spacing_hz/2.-if_frequency_step)/if_frequency_step))),
        high_(static_cast<int>(std::floor((search.profile.carrier_hz+search.if_shift_hz+search.bound_hz+
            (search.profile.fsk_tones-1.)*search.profile.fsk_spacing_hz/2.+if_frequency_step)/if_frequency_step))),
        powers_{} {
        if(search.input_rate!=bank::audio_rate||windows_>1024||low_<0||
           high_>=static_cast<int>(transform_size))throw Error("Fast satellite IF FSK geometry exceeds its fixed bound");
        powers_.resize(windows_*width());
        std::array<Complex,transform_size> bins{};
        const auto half_step=std::polar(1.,-std::numbers::pi/transform_size);
        Complex half_oscillator{1.,0.};
        for(std::size_t window=0;window<windows_&&!search.stop.stop_requested();++window) {
            const auto first=first_+window*step;
            if(first+transform_size>search.pcm.size())break;
            for(std::size_t i=0;i<transform_size;++i)bins[i]={search.pcm[first+i],0.};
            transform_.apply(bins,false);
            auto output=std::span(powers_).subspan(window*width(),width());
            for(int grid=low_;grid<=high_;++grid) {
                if(grid%2)continue;
                const auto bin=static_cast<std::size_t>(grid/2);
                if(bin<bins.size()/2)output[grid-low_]=static_cast<float>(std::norm(bins[bin]));
            }
            half_oscillator={1.,0.};
            for(std::size_t i=0;i<transform_size;++i) {
                bins[i]={search.pcm[first+i]*half_oscillator.real(),
                         search.pcm[first+i]*half_oscillator.imag()};
                half_oscillator*=half_step;
            }
            transform_.apply(bins,false);
            for(int grid=low_;grid<=high_;++grid) {
                if(!(grid%2))continue;
                const auto bin=static_cast<std::size_t>(grid/2);
                if(bin<bins.size()/2)output[grid-low_]=static_cast<float>(std::norm(bins[bin]));
            }
        }
    }

    std::size_t first()const{return first_;}
    std::size_t windows()const{return windows_;}
    std::size_t width()const{return static_cast<std::size_t>(high_-low_+1);}
    std::span<const float> window(std::size_t index)const {
        return std::span(powers_).subspan(index*width(),width());
    }
    int tone_index(double hz)const {
        return static_cast<int>(std::llround(hz/if_frequency_step))-low_;
    }
private:
    Transform transform_;
    std::size_t first_,windows_;
    int low_,high_;
    std::vector<float> powers_;
};

std::optional<Proposal> wide_active_proposal(const Search& search) {
    constexpr double candidate_threshold=.09;
    constexpr std::size_t retained_candidates=24;
    if(search.input_rate!=bank::audio_rate||!std::isfinite(search.if_shift_hz)||
       search.bound_hz>6000.||
       search.first_origin>search.last_origin||search.last_origin>search.pcm.size()||
       search.last_origin-search.first_origin>search.input_rate/2||search.epochs.empty()||
       search.epochs.size()>3||fsk_search_samples(search.profile,search.input_rate)>
           search.pcm.size()-search.last_origin)return {};
    const auto known=references(search,single_words,1,search.profile.fsk_tones,false);
    const IfSpectrum spectrum(search);
    std::vector<IfCandidate> candidates;
    candidates.reserve(retained_candidates);
    const auto start_count=(search.last_origin-search.first_origin)/IfSpectrum::step+1;
    const auto cells_per_window=active_cell*search.input_rate/analysis_rate/IfSpectrum::step;
    if(cells_per_window*IfSpectrum::step!=active_cell*search.input_rate/analysis_rate)return {};
    const int first_shift=static_cast<int>(std::ceil(-search.bound_hz/if_frequency_step));
    const int last_shift=static_cast<int>(std::floor(search.bound_hz/if_frequency_step));
    // A coarse displacement translates every opening tone by the same
    // integer bin. Compute these indices once for the entire time/epoch grid.
    std::array<int,maximum_tones> bins{};
    const auto tones=search.profile.fsk_tones;
    for(unsigned tone=0;tone<tones;++tone) {
        const double base=search.profile.carrier_hz+search.if_shift_hz+
            (tone-(tones-1.)/2.)*search.profile.fsk_spacing_hz;
        bins[tone]=spectrum.tone_index(base);
        if(bins[tone]+first_shift<0||bins[tone]+last_shift>=static_cast<int>(spectrum.width()))return {};
    }
    if(start_count+(single_words-1)*cells_per_window>spectrum.windows())return {};
    const auto insert=[&](IfCandidate candidate) {
        if(candidate.score<candidate_threshold)return;
        for(auto& old:candidates) {
            const auto time_delta=old.origin>candidate.origin?old.origin-candidate.origin:
                candidate.origin-old.origin;
            if(old.epoch==candidate.epoch&&time_delta<=4*IfSpectrum::step&&
               std::abs(old.offset_hz-candidate.offset_hz)<=2*if_frequency_step) {
                if(candidate.score>old.score)old=candidate;
                return;
            }
        }
        if(candidates.size()<retained_candidates) {candidates.push_back(candidate);return;}
        auto weakest=std::ranges::min_element(candidates,{},&IfCandidate::score);
        if(candidate.score>weakest->score)*weakest=candidate;
    };
    for(std::size_t origin=0;origin<start_count&&!search.stop.stop_requested();++origin) {
        for(int shift=first_shift;shift<=last_shift&&!search.stop.stop_requested();++shift) {
            const double offset=shift*if_frequency_step;
            for(const auto& reference:known) {
                std::array<CandidateEvidence,2> folds{};
                for(unsigned cell=0;cell<single_words;++cell) {
                    const auto values=spectrum.window(origin+cell*cells_per_window);
                    const auto label=reference.words[cell][0];
                    const auto expected=values[bins[label]+shift];
                    float alternative=0.;
                    for(unsigned tone=0;tone<tones;++tone)if(tone!=label)
                        alternative=std::max(alternative,values[bins[tone]+shift]);
                    folds[cell%2].add(expected,alternative);
                }
                const auto score=rank(folds);
                insert({reference.epoch,spectrum.first()+origin*IfSpectrum::step,offset,score});
            }
        }
    }
    if(search.stop.stop_requested()||candidates.empty())return {};
    std::ranges::sort(candidates,std::greater<>(),&IfCandidate::score);
    for(const auto& candidate:candidates) {
        if(search.stop.stop_requested())return {};
        Search refine=search;
        refine.if_shift_hz+=candidate.offset_hz;
        refine.bound_hz=if_frequency_step;
        const auto timing_margin=search.input_rate*16/1000;
        refine.first_origin=std::max(search.first_origin,candidate.origin>timing_margin?
            candidate.origin-timing_margin:search.first_origin);
        refine.last_origin=std::min(search.last_origin,candidate.origin+timing_margin);
        auto proposal=active_proposal(refine);
        if(!proposal)continue;
        proposal->offset_hz=std::clamp(candidate.offset_hz+proposal->offset_hz,
            -search.bound_hz,search.bound_hz);
        proposal->score=std::max(proposal->score,candidate.score);
        return proposal;
    }
    return {};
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
    const bool wide_if=search.if_shift_hz!=0.;
    if (search.input_rate < fsk_public_minimum_hardware_rate || search.input_rate > 192000 ||
        !std::isfinite(search.if_shift_hz)||std::abs(search.if_shift_hz)>12000.||
        !std::isfinite(search.bound_hz) || search.bound_hz < 0. ||
        search.bound_hz > (wide_if?6000.:maximum_search) ||
        search.first_origin > search.last_origin || search.last_origin > search.pcm.size() ||
        search.last_origin - search.first_origin > search.input_rate / 2 || search.epochs.empty() ||
        search.epochs.size() > 3 || search.stop.stop_requested() ||
        fsk_search_samples(search.profile, search.input_rate) > search.pcm.size() - search.last_origin)
        return {};
    if(wide_if&&(!bank::uses_bank(search.profile)&&!active::supported_tone_count(search.profile.fsk_tones)))return {};
    if(bank::uses_bank(search.profile))return bank_proposal(search);
    return wide_if&&search.bound_hz>maximum_search?wide_active_proposal(search):active_proposal(search);
}

} // namespace datapump::fast::detail::ssb_carrier
