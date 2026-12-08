#pragma once

#include "acoustic_ofdm_short_equalizer.hpp"
#include "acoustic_ofdm_stationary_filter.hpp"
#include "moving_ofdm_schedule.hpp"
#include "datapump/speculation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace datapump::fast::acoustic_ofdm {

struct MovingOfdmCapture {
    std::span<const float> pcm;
    std::uint64_t first_sample;

    std::uint64_t end() const noexcept { return first_sample + pcm.size(); }
    float at(std::uint64_t tick) const noexcept {
        if(tick < first_sample || tick >= end()) return 0.F;
        static constexpr float silence = 0.F;
        const std::array<const float*, 2> storage{&silence, pcm.data()};
        const auto data = storage[datapump_index_nospec(!pcm.empty(), storage.size())];
        const auto size = pcm.size() + static_cast<std::size_t>(pcm.empty());
        return data[datapump_index_nospec(tick - first_sample, size)];
    }
};

// Keep the clock anchored at a nearby fixed source ordinal. The received
// sample coordinate can be fractional and may precede the capture by a few
// samples when the first available correlation came from a late arrival.
struct MovingOfdmClock {
    std::uint64_t reference_ordinal;
    double reference_sample;
    double period;

    double sample(std::uint64_t ordinal, double within_tile = 0.) const noexcept {
        const auto offset = ordinal >= reference_ordinal ?
            static_cast<double>(ordinal - reference_ordinal) :
            -static_cast<double>(reference_ordinal - ordinal);
        return reference_sample + period * (offset * MovingOfdmSchedule::samples_per_tile + within_tile);
    }
};

struct MovingOfdmLock {
    detail::WaveformContext waveform;
    detail::WireNonce nonce{};
    MovingOfdmClock clock;
    ShortBlockEqualizer::Anchor last_training;
    std::array<double, ShortBlockEqualizer::maximum_paths> paths{};
    std::size_t path_count = 0;
    double real_noise_variance = 0.;
    double raw_noise_variance = 0.;
    std::shared_ptr<StaticRoomConditioner> stationary{};

    std::span<const double> delays() const noexcept { return std::span(paths).first(path_count); }
};

class MovingOfdmTracker {
public:
    using Equalizer = ShortBlockEqualizer;
    using Tile = Equalizer::Tile;

    MovingOfdmTracker(Profile profile, WaveformSettings settings, MovingOfdmSchedule schedule,
                      Equalizer::TransmitPulse transmit_pulse, Equalizer& equalizer)
        : profile_(std::move(profile)), settings_(std::move(settings)), schedule_(schedule),
          equalizer_(equalizer) {
        std::ranges::copy(transmit_pulse, pulse_.begin());
    }

    std::uint64_t oldest_input_needed() const noexcept {
        if(!candidate_) return next_search_;
        constexpr auto headroom = std::uint64_t(search_size);
        return candidate_->sample > headroom ? candidate_->sample - headroom : 0;
    }

    std::size_t workspace_bytes() const noexcept {
        // Object members, PCM and the borrowed equalizer are charged by the
        // caller. ShortTileTransform's estimate includes one embedded table
        // and one temporary tile, so count only its allocated twiddles here.
        const auto tile_twiddles = tile_transform_.working_bytes() - 2*n*sizeof(Complex);
        const auto references=std::accumulate(references_.begin(),references_.end(),std::size_t{},
            [](auto bytes,const auto& bank){return bytes+bank.capacity()*sizeof(ReferencePair);});
        return plan_.working_bytes() + tile_twiddles + references +
            history_.capacity()*sizeof(ClockObservation);
    }

    static constexpr std::size_t temporary_workspace_bytes() noexcept {
        // Conservative upper bound on front-end locals for the largest
        // stage. Includes the rolling clock score bank, a capture spectrum,
        // FFT product, independent reference, resampling window, and up to
        // three transient cached epoch references when the epoch advances.
        return (fit_count+4)*sizeof(Curve) + sizeof(CapturedWindow) +
            3*search_size*sizeof(Complex) + 9*n*sizeof(double) +
            Equalizer::output_tiles*sizeof(Tile) + 3*sizeof(ReferencePair);
    }

    // The caller supplies the capture clock of the newest sample using the
    // same WaveformSettings as every Fast PHY. The scan advances only forward.
    // A held candidate is observed for the fixed remainder of its preamble.
    std::optional<MovingOfdmLock> advance(MovingOfdmCapture capture,const SymbolObserver& fitted,
                                         const SymbolObserver& preview,const SymbolObserver& input,
                                         OpeningProgress& opening) {
        for(;;) {
            if(candidate_) {
                const auto origin = candidate_->ordinal;
                constexpr auto last_anchor = 42;
                const auto ready = candidate_->sample + (last_anchor + 2) * n + search_size + StaticRoomConditioner::halo/2;
                if(capture.end() < ready) {
                    preview_candidate(capture,preview);
                    return {};
                }
                const auto resume=candidate_->sample+(MovingOfdmSchedule::bootstrap_tiles+2)*n;
                auto lock = confirm(capture,origin,fitted,opening);
                candidate_.reset();
                if(lock) {
                    history_.clear();
                    return lock;
                }
                opening={};
                next_search_ = std::max(next_search_,resume);
            }
            if(next_search_ < capture.first_sample) next_search_ = capture.first_sample;
            if(next_search_ > capture.end() || capture.end() - next_search_ < search_size) return {};
            const auto start = next_search_;
            next_search_ += n / 2;
            propose(capture,start,input);
            if(candidate_) {
                opening={OpeningStage::timing_candidate,{},{}};
                next_preview_=start;
            }
        }
    }

    double observe_frame(MovingOfdmCapture capture, MovingOfdmLock& lock, std::uint64_t ordinal,
                         detail::WaveformDomain domain, bool update_clock) {
        if(update_clock && !history_.empty() && ordinal <= history_.back().ordinal) return 0.;
        const auto predicted = lock.clock.sample(ordinal);
        if(predicted < 48 || predicted > static_cast<double>(capture.end())) return 0.;
        const auto first = static_cast<std::uint64_t>(std::llround(predicted)) - 48;
        if(first < capture.first_sample || capture.end() - first < search_size) return 0.;
        const auto window = observe(capture, first);
        const auto reference = make_reference(lock.waveform, domain, ordinal);
        const auto curve = correlate(window, reference);
        double weight = 0., timing = 0.;
        for(auto delay : lock.delays()) {
            const auto offset = static_cast<int>(std::lround(predicted + delay * lock.clock.period - first));
            const auto peak = peak_near(curve, offset, 3);
            if(peak.power < .035) continue;
            weight += peak.power;
            timing += peak.power * (first + peak.offset - delay * lock.clock.period);
        }
        if(update_clock && weight >= .065) update(lock.clock, ordinal, timing / weight, weight);
        return weight;
    }

    // The same fixed interpolation grid serves the joint equalizer and
    // acquisition fit. Callers supply the complete nominal samples and halo.
    template<std::size_t Size>
    static bool align(MovingOfdmCapture capture, const MovingOfdmClock& clock, std::uint64_t ordinal,
                      std::array<double, Size>& output) {
        constexpr auto halo = Equalizer::receive_radius;
        const auto start = clock.sample(ordinal, -static_cast<double>(halo));
        const auto final = clock.sample(ordinal, static_cast<double>(Size - halo - 1));
        if((capture.first_sample && start < static_cast<double>(capture.first_sample) + 16.) ||
           final + 17. >= static_cast<double>(capture.end())) return false;
        for(std::size_t i = 0; i < output.size(); ++i)
            output[i] = interpolate(capture, start + i * clock.period);
        return true;
    }

    template<std::size_t Size>
    static bool align(MovingOfdmCapture capture,const MovingOfdmLock& lock,std::uint64_t ordinal,
                      std::array<double,Size>& output) {
        if(!lock.stationary)return align(capture,lock.clock,ordinal,output);
        constexpr auto out_size=StaticRoomConditioner::output_samples;
        constexpr auto halo=StaticRoomConditioner::halo;
        constexpr auto before=Size<out_size?(out_size-Size)/2:0;
        const auto origin=lock.clock.sample(ordinal,-static_cast<double>(Equalizer::receive_radius));
        std::array<double,StaticRoomConditioner::fft_size> input;
        std::array<double,out_size> conditioned;
        for(std::size_t offset=0;offset<Size;offset+=out_size) {
            const auto block=Size<out_size?0:std::min(offset,Size-out_size);
            const auto start=origin+(static_cast<double>(block)-halo-before)*lock.clock.period;
            const auto final=start+(input.size()-1)*lock.clock.period;
            if((capture.first_sample&&start<static_cast<double>(capture.first_sample)+16.)||
               final+17.>=static_cast<double>(capture.end()))return false;
            for(std::size_t i=0;i<input.size();++i)input[i]=interpolate(capture,start+i*lock.clock.period);
            if(!lock.stationary->apply(input,conditioned))return false;
            std::copy_n(conditioned.begin()+before+offset-block,std::min(Size-offset,out_size),output.begin()+offset);
        }
        return true;
    }

private:
    using Complex = Equalizer::Complex;
    using Domain = detail::WaveformDomain;
    using Waveform = detail::WaveformContext;
    using Plan = modem::detail::search_fft::DoublePlan;
    static constexpr auto n = MovingOfdmSchedule::samples_per_tile;
    static constexpr auto first_bin = MovingOfdmSchedule::first_bin;
    static constexpr auto search_size = std::size_t{2048};
    static constexpr auto pulse_radius = Equalizer::transmit_radius;
    static constexpr auto max_lag = static_cast<int>(Equalizer::maximum_fitted_delay);
    static constexpr auto fit_padding = max_lag + 36;
    static constexpr std::size_t routine_path_limit = 8;
    static constexpr auto first_fit = 2;
    static constexpr auto fit_count = MovingOfdmSchedule::last_clock_fit_tile - first_fit;
    using Curve = std::array<double, search_size - n>;

    struct CapturedWindow {
        std::array<Complex, search_size> frequency{};
        std::array<double, search_size + 1> energy{};
    };
    struct Reference {
        std::array<Complex, search_size> frequency{};
        double energy = 0.;
    };
    struct Proposal {
        Waveform waveform;
        std::uint64_t sample;
        std::uint64_t ordinal;
    };
    struct ReferencePair {
        Waveform waveform;
        Reference first, second;
    };
    struct Peak {
        double power, offset;
    };
    struct ClockObservation {
        std::uint64_t ordinal;
        double received, weight;
    };

    static double interpolate(MovingOfdmCapture capture, double at) {
        constexpr int phases = 2048;
        constexpr auto pi = std::numbers::pi;
        static const auto kernel = [] {
            std::array<double, 16 * phases + 2> table{};
            for(std::size_t i = 0; i < table.size(); ++i) {
                const auto t = static_cast<double>(i) / phases;
                const auto angle = pi * t;
                const auto sinc = i ? std::sin(angle) / angle : 1.;
                table[i] = sinc * (.42 + .5 * std::cos(angle / 16.) + .08 * std::cos(angle / 8.));
            }
            return table;
        }();
        const auto whole = static_cast<std::int64_t>(std::floor(at));
        double sum = 0., weight = 0.;
        for(int j = -15; j <= 16; ++j) {
            const auto tick = whole + j;
            const auto grid = std::abs(static_cast<double>(tick) - at) * phases;
            const auto i = static_cast<std::size_t>(grid);
            const auto w = kernel[i] + (grid - i) * (kernel[i + 1] - kernel[i]);
            if(tick >= 0) sum += w * capture.at(static_cast<std::uint64_t>(tick));
            weight += w;
        }
        return weight ? sum / weight : 0.;
    }

    Tile labels(const Waveform& waveform, Domain domain, std::uint64_t ordinal) const {
        Tile tile{};
        constexpr auto scale = std::numbers::sqrt2 / 2.;
        for(auto k = first_bin; k <= schedule_.last_bin(); ++k) {
            const auto label = waveform.label(domain, ordinal, k, 2);
            tile[k] = {label & 2U ? scale : -scale, label & 1U ? scale : -scale};
        }
        return tile;
    }

    Reference make_reference(const Waveform& waveform, Domain domain, std::uint64_t ordinal) const {
        auto source = labels(waveform, domain, ordinal);
        tile_transform_.apply(source, true);
        Reference reference;
        for(std::size_t i = pulse_radius; i < n - pulse_radius; ++i) {
            auto sample = source[i] * static_cast<double>(pulse_.front());
            for(std::size_t k = 1; k <= pulse_radius; ++k)
                sample += (source[i-k] + source[i+k]) * static_cast<double>(pulse_[k]);
            reference.frequency[i] = sample;
            reference.energy += std::norm(sample);
        }
        modem::detail::search_fft::fft(reference.frequency, false, plan_);
        return reference;
    }

    CapturedWindow observe(MovingOfdmCapture capture, std::uint64_t start) const {
        CapturedWindow window;
        for(std::size_t i = 0; i < search_size; ++i) {
            const auto value = static_cast<double>(capture.at(start + i));
            window.frequency[i] = value;
            window.energy[i+1] = window.energy[i] + value * value;
        }
        modem::detail::search_fft::fft(window.frequency, false, plan_);
        return window;
    }

    Curve correlate(const CapturedWindow& input, const Reference& reference) const {
        std::array<Complex, search_size> product;
        for(std::size_t i = 0; i < product.size(); ++i)
            product[i] = input.frequency[i] * std::conj(reference.frequency[i]);
        modem::detail::search_fft::fft(product, true, plan_);
        Curve score;
        for(std::size_t i = 0; i < score.size(); ++i) {
            const auto power = input.energy[i+n-pulse_radius] - input.energy[i+pulse_radius];
            score[i] = std::norm(product[i]) / (reference.energy * power + 1e-30);
        }
        return score;
    }

    static Peak peak_near(const Curve& curve, int center, int radius) {
        auto selected = center;
        for(int i = center-radius; i <= center+radius; ++i)
            if(curve[i] > curve[selected]) selected = i;
        const auto left=curve[selected-1], middle=curve[selected], right=curve[selected+1];
        const auto divisor=left - 2. * middle + right;
        const auto fraction=divisor < -1e-12 ?
            std::clamp(.5 * (left-right) / divisor, -.5, .5) : 0.;
        return {middle, selected + fraction};
    }

    static void display_point(const SymbolObserver& observer,Complex value) {
        if(observer)try {observer(static_cast<std::complex<float>>(value));} catch(...) {}
    }

    void preview_candidate(MovingOfdmCapture capture,const SymbolObserver& preview) {
        if(!preview||capture.end()<next_preview_||capture.end()-candidate_->sample<n)return;
        const auto relative=(capture.end()-candidate_->sample)/n-1;
        const auto start=candidate_->sample+relative*n;
        const auto at=start-capture.first_sample;
        if(start<capture.first_sample||at>capture.pcm.size()||capture.pcm.size()-at<n)return;
        next_preview_=capture.end()+schedule_.audio_rate/4;
        Tile observed;
        std::ranges::copy(capture.pcm.subspan(at,n),observed.begin());
        tile_transform_.apply(observed,false);
        const auto reference=labels(candidate_->waveform,Domain::opening,candidate_->ordinal+relative);
        // Even bins are the timing pilots. Display only the intervening
        // received bins, so a perfect pilot fit alone cannot look clean.
        for(auto k=first_bin+1;k<schedule_.last_bin();k+=2) {
            const auto h=.5*(observed[k-1]/reference[k-1]+observed[k+1]/reference[k+1]);
            if(std::norm(h)>1e-30)display_point(preview,observed[k]/h);
        }
    }

    void propose(MovingOfdmCapture capture,std::uint64_t start,const SymbolObserver& input) {
        const auto window=observe(capture,start);
        if(window.energy.back()<1e-12)return;
        if(input&&start>=next_input_preview_) {
            // The ongoing scan already has a frequency-domain window.
            // Before timing nomination it is an unsynchronized observation.
            next_input_preview_=start+schedule_.audio_rate/10;
            for(auto k=first_bin;k<=schedule_.last_bin();k+=2) {
                const auto bin=(k*search_size+n/2)/n;
                display_point(input,window.frequency[bin]/double(search_size));
            }
        }
        double best=.038;
        for(std::size_t i=0;i<MovingOfdmSchedule::bootstrap_banks;++i)
            propose_bank(capture,start,window,i,best);
    }

    void propose_bank(MovingOfdmCapture capture,std::uint64_t start,const CapturedWindow& window,
                      std::size_t index,double& best) {
        const auto origin=schedule_.bootstrap_origin(index);
        auto& references=references_[index];
        const auto center = start + n/4;
        const auto age = static_cast<double>(capture.end() - center + origin*n) / schedule_.audio_rate;
        auto bank = detail::receive_waveforms(profile_, settings_, age);
        std::vector<ReferencePair> updated;
        updated.reserve(bank.size());
        for(auto& waveform : bank) {
            const auto cached = std::ranges::find_if(references, [&](const auto& item) {
                return waveform.epoch() == item.waveform.epoch();
            });
            if(cached != references.end()) updated.push_back(std::move(*cached));
            else updated.push_back({waveform, make_reference(waveform, Domain::opening, origin),
                make_reference(waveform, Domain::opening, origin+1)});
        }
        references = std::move(updated);
        for(const auto& reference : references) {
            const auto correlation = correlate(window, reference.first);
            std::optional<Curve> next;
            for(std::size_t i = 0; i < n/2; ++i) {
                if(correlation[i] <= best) continue;
                if(!next) next = correlate(window, reference.second);
                const auto near = next->begin() + i + n;
                if(*std::max_element(near-2, near+3) < .025) continue;
                best = correlation[i];
                candidate_ = Proposal{reference.waveform, start+i, origin};
            }
        }
    }

    std::optional<MovingOfdmLock> fit_opening(MovingOfdmCapture capture, std::uint64_t origin,
                                             std::size_t path_limit,double path_power_floor) const {
        std::array<Curve, fit_count> evidence;
        for(std::size_t i = 0; i < evidence.size(); ++i) {
            const auto relative = i + first_fit + static_cast<std::size_t>(i + first_fit >= 20);
            const auto first = candidate_->sample + relative*n - fit_padding;
            const auto window = observe(capture, first);
            evidence[i] = correlate(window, make_reference(candidate_->waveform, Domain::opening, origin+relative));
        }
        auto score = [&](double offset, double ppm) {
            double power = 0.;
            for(std::size_t i = 0; i < evidence.size(); ++i) {
                const auto relative = i + first_fit + static_cast<std::size_t>(i + first_fit >= 20);
                const auto sample = fit_padding + offset + relative*n*ppm*1e-6;
                const auto tick = static_cast<int>(std::lround(sample));
                const auto fraction = sample - tick;
                const auto& curve = evidence[i];
                const auto left=curve[tick-1], middle=curve[tick], right=curve[tick+1];
                power += middle + .5*fraction*(right-left + fraction*(left-2.*middle+right));
            }
            return power / evidence.size();
        };
        Peak dominant{};
        double ppm = 0.;
        for(int rate = -130; rate <= 130; rate += 5) {
            for(int lag = -max_lag; lag <= max_lag; ++lag) {
                const auto value = score(lag, rate);
                if(value > dominant.power) { dominant = {value, double(lag)}; ppm = rate; }
            }
        }
        const auto anchor = dominant.offset, rough_ppm = ppm;
        for(int velocity = -8; velocity <= 8; ++velocity) {
            for(int phase = -8; phase <= 8; ++phase) {
                const auto lag = anchor + phase*.125, rate = rough_ppm + velocity*.5;
                const auto value = score(lag, rate);
                if(value > dominant.power) { dominant = {value, lag}; ppm = rate; }
            }
        }
        if(dominant.power < .035) return {};
        std::array<double, Equalizer::maximum_paths> delays;
        delays.fill(std::numeric_limits<double>::infinity());
        delays.front()=dominant.offset;
        std::size_t paths = 1;
        while(paths < path_limit) {
            const auto nearest = *std::min_element(delays.begin(), delays.begin()+paths);
            const auto farthest = *std::max_element(delays.begin(), delays.begin()+paths);
            const auto left = std::max(-double(max_lag), farthest-max_lag);
            const auto right = std::min(double(max_lag), nearest+max_lag);
            Peak best{};
            for(double lag = left; lag <= right; lag += .125) {
                if(std::any_of(delays.begin(), delays.begin()+paths,
                    [&](auto other) { return std::abs(other-lag) < 8.; })) continue;
                const auto value = score(lag, ppm);
                if(value > best.power) best = {value, lag};
            }
            if(best.power < std::max(path_power_floor, .055*dominant.power)) break;
            delays[paths++] = best.offset;
        }
        std::ranges::sort(delays);
        const auto first = delays.front(), period = 1. + ppm*1e-6;
        for(std::size_t i = 0; i < paths; ++i) delays[i] = (delays[i]-first)/period;
        if(delays[paths-1] > Equalizer::maximum_fitted_delay) return {};
        return MovingOfdmLock{candidate_->waveform,{}, {origin,candidate_->sample+first,period},{},delays,paths};
    }

    double noise_floor(MovingOfdmCapture capture, const MovingOfdmClock& clock, std::uint64_t origin) const {
        std::vector<double> power;
        for(auto relative : {21U,24U,27U}) {
            Tile tile{};
            for(std::size_t i = 0; i < n; ++i)
                tile[i] = interpolate(capture, clock.sample(origin+relative, i));
            tile_transform_.apply(tile, false);
            for(std::size_t k = schedule_.last_bin()+24; k < n/2-16; ++k)
                power.push_back(std::norm(tile[k]) / double(n));
        }
        const auto middle=power.begin()+power.size()/2;
        std::nth_element(power.begin(), middle, power.end());
        return std::max(*middle / std::log(2.), 1e-16);
    }

    std::optional<Equalizer::Anchor> opening_anchor(MovingOfdmCapture capture, const MovingOfdmLock& lock,
                                                    std::uint64_t ordinal) {
        std::array<double, n+2*Equalizer::receive_radius> input{};
        if(!align(capture,lock,ordinal,input))return {};
        const auto reference = labels(lock.waveform, Domain::opening, ordinal);
        return equalizer_.fit_training(input, ordinal*n, reference, lock.delays(), lock.real_noise_variance);
    }

    bool receive_window(MovingOfdmCapture capture, MovingOfdmLock& lock, std::uint64_t origin,
                        std::uint64_t window, std::span<const unsigned> training, Equalizer::Output& output) {
        std::array<Equalizer::Anchor, Equalizer::maximum_anchors> anchors{};
        std::size_t count = 0;
        for(auto relative : training)
            if(const auto anchor = opening_anchor(capture, lock, origin+relative))
                anchors[count++] = *anchor;
        if(count < 2) return false;
        lock.last_training = anchors[count-1];
        std::array<double, n*Equalizer::input_tiles+2*Equalizer::receive_radius> input{};
        if(!align(capture,lock,origin+window,input))return false;
        return equalizer_.equalize(input, (origin+window)*n, lock.delays(),
            std::span(anchors).first(count), lock.real_noise_variance, output);
    }

    void refine_clock(MovingOfdmCapture capture, MovingOfdmLock& lock, std::uint64_t origin) {
        constexpr int subdivisions = 8;
        constexpr auto step = .125;
        constexpr std::array calibration{3U,6U,9U,12U,15U,18U,21U,24U,27U,30U,33U,36U,39U,42U};
        // More independently fading paths need a longer baseline to
        // separate clock drift from changes in the fitted path gains.
        constexpr auto earlier_anchors=6;
        const auto anchors=std::span(calibration).subspan(lock.path_count>routine_path_limit?0:earlier_anchors);
        const auto coarse_clock = lock.clock;
        double w=0., wx=0., wy=0., xx=0., xy=0.;
        for(auto relative : anchors) {
            std::array<double, 2*subdivisions+1> residuals{};
            double best=std::numeric_limits<double>::infinity(), power=0.;
            int at=0;
            Equalizer::Anchor selected{};
            for(int i=0; i<int(residuals.size()); ++i) {
                lock.clock.reference_sample = coarse_clock.reference_sample + (i-subdivisions)*step;
                const auto fit = opening_anchor(capture, lock, origin+relative);
                residuals[i] = fit ? fit->residual_variance : std::numeric_limits<double>::infinity();
                if(residuals[i] < best) {
                    selected=*fit; at=i; best=residuals[i];
                }
            }
            if(at == 0 || at+1 == int(residuals.size())) continue;
            for(std::size_t i=0; i<lock.path_count; ++i) power+=std::norm(selected.gain[i]);
            const auto left=residuals[at-1], right=residuals[at+1];
            const auto curvature=left + right - 2.*best;
            const auto fraction=curvature>1e-15 ? std::clamp(.5*(left-right)/curvature,-.5,.5) : 0.;
            const auto y=(at-subdivisions+fraction)*step;
            const auto x=static_cast<double>(selected.sample-origin*n);
            const auto confidence=std::min(64.,power/std::max(best,lock.real_noise_variance));
            w+=confidence; wx+=confidence*x; wy+=confidence*y;
            xx+=confidence*x*x; xy+=confidence*x*y;
        }
        lock.clock=coarse_clock;
        if(w<=1e-12 || xx-wx*wx/w<=1e-12) return;
        const auto delta=(xy-wx*wy/w)/(xx-wx*wx/w);
        const auto correction=(wy-delta*wx)/w;
        if(std::abs(coarse_clock.period+delta-1.)<=.0002 && std::abs(correction)<=1.25) {
            lock.clock.period+=delta;
            lock.clock.reference_sample+=correction;
        }
    }

    bool fit_stationary(MovingOfdmCapture capture,MovingOfdmLock& lock,std::uint64_t origin) {
        constexpr auto first=2U;
        constexpr auto tiles=16U;
        constexpr auto samples=tiles*n;
        std::vector<double> raw((tiles+2)*n), expected(samples), observed(samples);
        const auto carriers=schedule_.last_bin()-first_bin+1;
        const auto scale=2*profile_.amplitude*n/(4.5*std::sqrt(2.*carriers));
        for(std::size_t tile=0;tile<tiles+2;++tile) {
            auto reference=labels(lock.waveform,Domain::opening,origin+first-1+tile);
            tile_transform_.apply(reference,true);
            for(std::size_t i=0;i<n;++i)raw[tile*n+i]=scale*reference[i].real();
        }
        for(std::size_t i=0;i<samples;++i) {
            const auto center=n+i;
            expected[i]=pulse_[0]*raw[center];
            for(std::size_t j=1;j<pulse_.size();++j)expected[i]+=pulse_[j]*(raw[center-j]+raw[center+j]);
            observed[i]=interpolate(capture,lock.clock.sample(origin+first,i));
        }
        auto conditioner=std::make_shared<StaticRoomConditioner>();
        const auto result=conditioner->fit(expected,observed,{},profile_.ofdm_low_hz,profile_.ofdm_high_hz);
        if(!result)return false;
        const auto variance_scale=n/(2.*carriers);
        lock.raw_noise_variance=std::max(lock.raw_noise_variance,result->raw_noise_variance*variance_scale);
        lock.real_noise_variance=std::max(1e-16,result->conditioned_noise_variance*variance_scale);
        lock.paths.fill(0.);
        lock.path_count=1;
        lock.stationary=std::move(conditioner);
        return true;
    }

    std::optional<MovingOfdmLock> confirm(MovingOfdmCapture capture,std::uint64_t origin,
                                         const SymbolObserver& fitted,OpeningProgress& opening) {
        constexpr std::size_t sparse_path_limit=4;
        constexpr double sparse_path_floor=.025;
        auto initial=fit_opening(capture,origin,sparse_path_limit,sparse_path_floor);
        if(!initial)return {};
        initial->raw_noise_variance=initial->real_noise_variance=noise_floor(capture,initial->clock,origin);
        auto diffuse=*initial;
        refine_clock(capture,diffuse,origin);
        opening={OpeningStage::tracking,{},(diffuse.clock.period-1.)*1e6};
        if(confirm_address(capture,diffuse,origin,fitted))return diffuse;
        // A four-path fit can miss a densely scattered channel. A final
        // retry admits weaker path candidates from the same opening
        // observation. The independent marker thresholds stay fixed.
        if(initial->path_count==sparse_path_limit) {
            constexpr std::array retries{std::pair{routine_path_limit,sparse_path_floor},
                std::pair{Equalizer::maximum_paths,.012}};
            auto tested=sparse_path_limit;
            for(const auto& [limit,floor]:retries) {
                auto dense=fit_opening(capture,origin,limit,floor);
                if(!dense||dense->path_count<=tested)continue;
                tested=dense->path_count;
                dense->raw_noise_variance=dense->real_noise_variance=noise_floor(capture,dense->clock,origin);
                refine_clock(capture,*dense,origin);
                opening.clock_error_ppm=(dense->clock.period-1.)*1e6;
                if(confirm_address(capture,*dense,origin,fitted))return dense;
            }
        }
        if(fit_stationary(capture,*initial,origin)) {
            opening.clock_error_ppm=(initial->clock.period-1.)*1e6;
            if(confirm_address(capture,*initial,origin,fitted))return initial;
        }
        return {};
    }

    bool confirm_address(MovingOfdmCapture capture,MovingOfdmLock& lock,std::uint64_t origin,
                         const SymbolObserver& fitted) {
        Equalizer::Output output;
        // Hold three independent markers out of every fitted observation.
        // Require two across distinct fades; one deep fade can erase a bank.
        struct HeldBank { std::uint64_t relative, window; std::array<unsigned,4> training; };
        constexpr std::array held{
            HeldBank{20,18,{15,18,21,24}},
            HeldBank{28,26,{24,27,30,33}},
            HeldBank{40,37,{36,39,42,44}}};
        unsigned verified = 0;
        for(const auto& bank : held) {
            if(!receive_window(capture, lock, origin, bank.window, bank.training, output)) continue;
            const auto& tile=output[bank.relative-bank.window-Equalizer::output_first_tile];
            unsigned errors = 0;
            for(std::size_t i = 0; i < 128; ++i) {
                const auto k=first_bin+i*(schedule_.last_bin()-first_bin)/127;
                // Publish measured held points even if this candidate fails.
                display_point(fitted,tile[k]);
                std::array<double, 2> soft{};
                const auto recovered = square_qam_soft_demodulate(4, tile[k], soft);
                const auto expected = lock.waveform.label(Domain::opening, origin+bank.relative, k, 2);
                errors += recovered != expected;
            }
            verified += errors <= 16;
            if(verified == 2) break;
        }
        if(verified < 2) return false;
        // The out-of-band continuum initializes the solve. During the
        // accepted opening, incorporate the fitted in-band residual so
        // strongly colored in-band noise is not ignored.
        const auto residual = .25 * lock.last_training.residual_variance;
        if(!lock.stationary) {
            lock.real_noise_variance=std::clamp(residual,lock.real_noise_variance,8.*lock.real_noise_variance);
            lock.raw_noise_variance=lock.real_noise_variance;
        }

        constexpr auto nonce_window = 32;
        constexpr std::array nonce_training{30U,33U,36U,39U,42U};
        if(!receive_window(capture,lock,origin,nonce_window,nonce_training,output))return false;
        std::array<float, detail::extended_waveform_nonce_bits> soft{};
        for(auto relative : MovingOfdmSchedule::nonce_tiles) {
            const auto& tile=output[relative-nonce_window-Equalizer::output_first_tile];
            const auto ordinal=origin+relative;
            const auto reference=labels(lock.waveform,Domain::opening,ordinal);
            std::array<double,n/2> residual{};
            const auto held_count=(schedule_.last_bin()-first_bin)/2+1;
            for(std::size_t i=0;i<held_count;++i) {
                const auto k=first_bin+2*i;
                residual[i]=std::norm(tile[k]-reference[k]);
            }
            const auto average=std::accumulate(residual.begin(),residual.begin()+held_count,0.)/held_count;
            for(auto k = first_bin; k <= schedule_.last_bin(); ++k) {
                const auto bit = schedule_.nonce_bit(ordinal, k);
                if(!bit) continue;
                std::array<double, 2> values{};
                (void)square_qam_soft_demodulate(4, tile[k], values);
                const auto mask=lock.waveform.label(Domain::nonce, ordinal, k, 2);
                const auto right=(k-first_bin+1)/2;
                const auto begin=right>2?right-2:0;
                const auto end=std::min(right+2,held_count);
                const auto local=std::accumulate(residual.begin()+begin,residual.begin()+end,0.)/(end-begin);
                const auto variance=std::max({local,.25*average,1e-8});
                for(unsigned i = 0; i < 2; ++i)
                    soft[*bit+i] = static_cast<float>(std::clamp((mask >> (1-i) & 1U ? -1. : 1.) * values[i]/variance,
                                                               -10000.,10000.));
            }
        }
        const auto nonce = detail::decode_waveform_nonce(soft);
        if(!nonce)return false;
        lock.nonce=*nonce;
        lock.waveform = lock.waveform.with_nonce(*nonce);
        return true;
    }

    void update(MovingOfdmClock& clock, std::uint64_t ordinal, double received, double weight) {
        constexpr std::size_t maximum_observations = 24;
        history_.push_back({ordinal, received, weight});
        if(history_.size() > maximum_observations) history_.erase(history_.begin());
        if(history_.size() < 5) return;
        const auto reference = history_.back().ordinal;
        double w=0., wx=0., wy=0., xx=0., xy=0.;
        for(const auto& observation : history_) {
            const auto x=-static_cast<double>(reference-observation.ordinal)*n;
            const auto y=observation.received-received;
            w+=observation.weight; wx+=observation.weight*x; wy+=observation.weight*y;
            xx+=observation.weight*x*x; xy+=observation.weight*x*y;
        }
        const auto period=(xy-wx*wy/w)/(xx-wx*wx/w);
        if(std::isfinite(period) && std::abs(period-1.) < .00025)
            clock={reference,received+(wy-period*wx)/w,period};
    }

    Profile profile_;
    WaveformSettings settings_;
    MovingOfdmSchedule schedule_;
    Equalizer& equalizer_;
    std::array<float, pulse_radius+1> pulse_{};
    ShortTileTransform tile_transform_;
    Plan plan_{search_size};
    std::uint64_t next_search_ = 0;
    std::uint64_t next_preview_ = 0,next_input_preview_ = 0;
    std::optional<Proposal> candidate_;
    std::array<std::vector<ReferencePair>,MovingOfdmSchedule::bootstrap_banks> references_;
    std::vector<ClockObservation> history_;
};

}
