#include "interference.hpp"
#include "long_power.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::matrix::detail {
namespace {
// A 64 ms view resolves an ordinary 8 kHz audio birdie to 15.625 Hz.
// Keep the RF notch narrow on finer grids and slow links.
unsigned frame_size(const Profile& p) {
    return p.iq_rate() == sample_rate ? (p.long_tone_energy() ? 2048 : 1024) :
        std::clamp(p.iq_rate() * 64u / 1000u, 512u, 2048u);
}
unsigned fine_size(const Profile& p) {
    return p.iq_rate() == sample_rate ? frame_size(p) : 4 * frame_size(p);
}
unsigned tile_size(const Profile& p) {
    return p.iq_rate() == sample_rate ? 32 : frame_size(p) / 8;
}
constexpr float tau = 2 * std::numbers::pi_v<float>;
}

bool LineGuard::eligible(const Profile& p, const Search& s) {
    // A hop changes RF coordinates. A five-position Sub9 capture has
    // insufficient independent reference spectrum for this detector.
    return s.suppress_interference && !p.guarded_hops() && !p.fhss.enabled() &&
           !p.sub9() && p.position_count() >= 16 && !s.helper_assistance &&
           !uses_satellite_floor(p, s);
}

std::size_t LineGuard::workspace(const Profile& p, const Search& s) {
    if (!eligible(p, s)) return 0;
    return sizeof(LineGuard) + frame_size(p) * (sizeof(Sample) + 3 * sizeof(float)) +
           // Long FFT, twiddle plan, detector taper and peak-selection scratch.
           fine_size(p) * (2 * sizeof(Sample) + 2 * sizeof(float)) +
           tile_size(p) * (2 * sizeof(Sample) + sizeof(float)) +
           (p.long_tone_energy() ? LongPower::staging_bytes : 0);
}

LineGuard::LineGuard(const Profile& p, const Search& s, std::size_t longest_tone)
    : size_(frame_size(p)), edge_(std::min(size_ / 2 - 4,
          unsigned(1100. * size_ / p.iq_rate_hz()))),
      confirm_(unsigned(std::max<std::uint64_t>(5, 2 + (3ULL * longest_tone + size_ - 1) / size_))),
      fine_(fine_size(p)), tile_(tile_size(p)),
      dense_confirm_(2 + unsigned(3ULL * longest_tone / fine_)),
      min_motion_(float(std::max(300.,1.5*s.carrier_slew_hz_per_second.value_or(0.f)) *
                        std::pow(tile_/p.iq_rate_hz(),2))),
      spacing_(float(p.iq_rate_hz() / size_)),
      max_step_(s.satellite_carrier_tracking ? 1.75f : 1.1f),
      width_budget_(float(std::min(165., .09 * p.tone_spacing_hz() * p.position_count())) / spacing_),
      min_travel_((2.f + 2.f * s.carrier_radius_hz / spacing_) * tile_ / size_),
      excursion_(s.satellite_carrier_tracking ? min_travel_ * size_ / tile_ :
                                               std::numeric_limits<float>::infinity()),
      plan_(fine_), frame_(size_), window_(size_), power_(size_), trend_(size_), sorted_(fine_),
      fine_frame_(fine_), short_frame_(tile_), previous_(tile_), hann_(fine_), magnitudes_(tile_) {
    for (unsigned i = 0; i < fine_; ++i) hann_[i] = .5f - .5f * std::cos(tau * i / fine_);
    for (unsigned i = 0; i < size_; ++i) window_[i] = .5f - .5f * std::cos(tau * i / size_);
}

void LineGuard::reset() {
    used_ = 0;
    tracks_ = {};
    teeth_ = {};
    sweep_ = {};
    fine_used_ = dense_count_ = credit_ = 0;
    pulse_level_ = 0;
    std::ranges::fill(previous_, Sample{});
    std::ranges::fill(trend_, 0.f);
}

void LineGuard::tune(Track& t, float width) {
    const auto radius = std::exp(-tau * width / size_);
    // Satellite IQ is already Doppler-corrected. Once one continuous
    // ridge has travelled beyond *both* ends of the allowed residual
    // envelope (plus two detector bins), compensate the lag of the
    // smoothed spectrum. Never infer a terrestrial origin from slope
    // alone or extrapolate more than half a bin into a crossing.
    const float swept = std::clamp(std::abs(t.bin-t.first_bin) - excursion_, 0.f, 1.f);
    const float lead = swept * std::clamp(2.5f*t.velocity, -.5f, .5f);
    t.zero = std::polar(1.f, tau * (t.bin+lead) / size_);
    t.pole = radius * t.zero;
    t.gain = .5f * (1.f + radius);
}

// Measure only narrow local maxima. Normalizing to the in-band median
// avoids thresholds that depend on ADC units, link gain or off-band zeros.
// The Hann three-bin interpolator estimates sub-bin frequency without
// needing a longer transform. Retain distinct peaks in descending order.
void LineGuard::analyze(std::stop_token stop) {
    ++report_.frames;
    // Standard/long HF uses one aperture for both line detectors.
    // The dense analysis has just transformed that identical window.
    if (size_ == fine_) frame_.swap(fine_frame_);
    else modem::detail::search_fft::fft(frame_, false, plan_, stop);
    const auto mask = size_ - 1;
    for (unsigned i = 0; i < size_; ++i) power_[i] = std::norm(frame_[i]);
    float strongest = 0.f;
    for (unsigned i = 0; i <= 2 * edge_; ++i) {
        sorted_[i] = power_[(i - edge_) & mask];
        strongest = std::max(strongest, sorted_[i]);
    }
    auto middle = sorted_.begin() + edge_;
    std::nth_element(sorted_.begin(), middle, sorted_.begin() + 2 * edge_ + 1);
    const auto floor = *middle;
    // A phase-noisy line can move its instantaneous maximum to either
    // shoulder. Track the center of the short-term spectrum, requiring
    // fresh power too so one isolated impulse cannot confirm a track.
    // A noiseless test tone or band-limited source can have a zero
    // median. Keep the shape of its main lobe and ignore roundoff.
    const float reference = std::max({floor, strongest * 1.e-8f, 1.e-30f});
    for (unsigned i = 0; i < size_; ++i) {
        const float ratio = std::min(1.e8f, power_[i] / reference);
        trend_[i] += .30f * (ratio - trend_[i]);
    }
    if (dense_count_ || sweep_.coast) {
        tracks_ = {};
        return;
    }
    std::array<Peak, capacity> peaks{};
    unsigned count = 0;
    for (int bin = -int(edge_); bin <= int(edge_); ++bin) {
        const auto k = unsigned(bin) & mask;
        const float v = trend_[k];
        if (!(v > 10.f && v > peaks.back().power)) continue;
        const float a = trend_[(k - 1) & mask], b = trend_[(k + 1) & mask];
        if (v <= a || v < b) continue;
        // A keyed transition can lift sidelobes far above a very low
        // median. Demand local power relative to this frame's peak too.
        if (power_[k]+power_[(k-1) & mask]+power_[(k+1) & mask] <
            std::max(12*reference,.0035f*strongest)) continue;
        const auto left = std::sqrt(a), right = std::sqrt(b);
        const auto center = bin + 2 * (right - left) / (left + 2 * std::sqrt(v) + right);
        // Two noise bins have expected total 2 / log(2) in median
        // units. Do not mistake their floor for an oscillator skirt.
        const auto skirt = std::max(0.f, trend_[(k - 2) & mask] +
                                     trend_[(k + 2) & mask] - 2.88539f) / v;
        unsigned i = std::min(count, capacity - 1);
        while (i && v > peaks[i-1].power) {
            peaks[i] = peaks[i-1];
            --i;
        }
        peaks[i] = {center, v, skirt};
        count = std::min(capacity, count + 1);
    }

    // Once per disjoint frame. No raw IQ retention or counter growth
    // proportional to the duration of a slow word. A track may follow a
    // sweeping carrier in the Doppler-corrected frame. A slope on its own
    // never classifies a line or changes the declared receiver search.
    std::array<bool, capacity> matched{};
    for (unsigned i = 0; i < count; ++i) {
        const auto& p = peaks[i];
        unsigned best = capacity;
        float distance = max_step_;
        for (unsigned j = 0; j < capacity; ++j) {
            const auto& t = tracks_[j];
            if (matched[j] || !t.seen) continue;
            const float d = std::abs(p.bin - t.bin - t.velocity);
            if (d < distance) { distance = d; best = j; }
        }
        if (best == capacity) {
            for (unsigned j = 0; j < capacity; ++j)
                if (!tracks_[j].seen) { best = j; break; }
            if (best == capacity) continue;
            tracks_[best].first_bin = tracks_[best].bin = p.bin;
        }
        auto& t = tracks_[best];
        matched[best] = true;
        const float step = p.bin - t.bin;
        t.velocity = std::clamp(.75f * t.velocity + .25f * step, -max_step_, max_step_);
        t.bin += .65f * step + .35f * t.velocity;
        t.skirt = .7f * t.skirt + .3f * p.skirt;
        t.seen = std::min(confirm_, t.seen + 1);
        t.misses = 0;
    }
    float budget = width_budget_;
    unsigned active = 0;
    for (unsigned j = 0; j < capacity; ++j) {
        auto& t = tracks_[j];
        if (!t.seen) continue;
        if (!matched[j]) {
            if (t.seen < confirm_ || ++t.misses > 2) { t = {}; continue; }
            t.bin += t.velocity;
        }
        if (t.seen < confirm_) continue;
        // Broaden for a decorrelated line or a moving track, never more
        // than a small fraction of the physical DATA band in aggregate.
        const auto width = std::min(budget, .35f + std::min(2.9f,
            5.f * std::sqrt(std::max(0.f, t.skirt-.02f)) + 4.f*std::abs(t.velocity)));
        if (width < .35f) { t = {}; continue; }
        budget -= width;
        tune(t, width);
        ++active;
    }
    report_.max_lines = std::max(report_.max_lines, active);
}

// Resolve close teeth with the longer aperture. A harmonic relationship
// alone is never evidence for a notch. Each tooth must have its own narrow
// peak and a phase advance consistent with its measured sub-bin frequency.
void LineGuard::analyze_dense(std::stop_token stop) {
    modem::detail::search_fft::fft(fine_frame_, false, plan_, stop);
    const unsigned edge = edge_ * fine_ / size_, mask = fine_ - 1;
    const auto at = [&](int k) { return fine_frame_[unsigned(k) & mask]; };
    float peak = 0;
    for (unsigned i=0; i<=2*edge; ++i) {
        sorted_[i] = std::norm(at(int(i)-int(edge)));
        peak = std::max(peak, sorted_[i]);
    }
    std::nth_element(sorted_.begin(),sorted_.begin()+edge,sorted_.begin()+2*edge+1);
    const float floor = std::max({sorted_[edge], peak*1.e-6f, 1.e-30f});
    std::array<Peak,dense_capacity> peaks{};
    unsigned count = 0;
    for (int k=-int(edge); k<=int(edge); ++k) {
        const float v = std::norm(at(k));
        if (v < 18*floor || v <= peaks.back().power) continue;
        const float a = std::norm(at(k-1)), b = std::norm(at(k+1));
        if (v <= a || v < b || a+b > 1.28f*v) continue;
        const float bin = k + 2*(std::sqrt(b)-std::sqrt(a)) /
                               (std::sqrt(a)+2*std::sqrt(v)+std::sqrt(b));
        unsigned i = std::min(count, dense_capacity-1);
        while (i && v>peaks[i-1].power) { peaks[i]=peaks[i-1]; --i; }
        peaks[i] = {bin,v};
        count = std::min(dense_capacity,count+1);
    }
    std::array<bool,dense_capacity> matched{};
    // Do not replace the ordinary moving-line path for isolated tones.
    if (count >= 6) for (unsigned i=0; i<count; ++i) {
        const auto bin = peaks[i].bin;
        const auto k = int(std::round(bin));
        unsigned best = dense_capacity;
        for (unsigned j=0; j<dense_capacity; ++j) {
            if (matched[j] || !teeth_[j].filter.seen) continue;
            if (std::abs(teeth_[j].filter.bin-bin)<.32f) { best=j; break; }
        }
        if (best == dense_capacity) {
            for (unsigned j=0; j<dense_capacity; ++j)
                if (!teeth_[j].filter.seen) { best=j; break; }
            if (best == dense_capacity) continue;
        }
        auto& tooth = teeth_[best];
        auto& t = tooth.filter;
        float center = bin;
        if (t.seen) {
            // A periodic Hann changes sign between adjacent peak bins.
            const Sample delta = at(k)*std::conj(tooth.phase)*(k == tooth.index ? 1.f : -1.f);
            const float cycles = std::arg(delta)/tau;
            const float measured = cycles + std::round(bin-cycles);
            if (std::abs(measured-bin)>.18f || std::abs(measured-t.bin)>.18f) continue;
            center = t.seen == 1 ? measured : .55f*t.bin+.45f*measured;
        }
        matched[best] = true;
        if(t.seen) t.skirt = std::max(.85f*t.skirt, std::abs(center-t.bin));
        t.bin = center;
        t.misses = 0;
        t.seen = std::min(t.seen+1,dense_confirm_);
        tooth.index = k;
        tooth.phase = at(k);
    }
    unsigned confirmed = 0;
    for (unsigned j=0; j<dense_capacity; ++j) {
        auto& t=teeth_[j].filter;
        // Two unresolved AM sidebands can temporarily cancel. Require
        // independent fresh neighbours and a local lobe before coasting.
        if (!matched[j] && t.seen) {
            const int k=teeth_[j].index;
            const float local=std::norm(at(k))+std::norm(at(k-1))+std::norm(at(k+1));
            if (count<6 || t.seen<dense_confirm_ || ++t.misses>2 || local<6*floor) {
                t.seen=0;
                t.skirt=0;
            } else {
                t.skirt=.2f;
                teeth_[j].phase=at(k);
            }
        }
        if (t.seen>=dense_confirm_) ++confirmed;
    }
    // Prefer the short adaptive detector if a few strong, intermittent
    // peaks dominate a much weaker comb. Swapping the two banks for
    // every gate edge discards more useful history than it recovers.
    unsigned prominent = 0;
    for (const auto& tooth:teeth_) if (tooth.filter.seen>=dense_confirm_ &&
        std::norm(at(tooth.index))>.075f*peak) ++prominent;
    dense_count_ = prominent>capacity || (dense_count_ && prominent>=6) ? confirmed : 0;
    float sum=0;
    for (const auto& tooth:teeth_) if (tooth.filter.seen>=dense_confirm_)
        sum += 2.2f + std::min(6.f, 40.f*tooth.filter.skirt);
    const float scale = 1.f/std::max(spacing_,sum/width_budget_);
    for (auto& tooth : teeth_) {
        auto& t = tooth.filter;
        if (dense_count_ && t.seen >= dense_confirm_) {
            const float bin = t.bin;
            t.bin *= float(size_)/fine_;
            tune(t,scale*(2.2f + std::min(6.f,40.f*t.skirt)));
            t.bin = bin;
        } else if (!t.mix) {
            t.stages = {};
        }
    }
    report_.max_lines = std::max(report_.max_lines,dense_count_);
}

// The FFT only finds a neighbourhood. Phase advance across short adjacent
// windows measures the continuous ridge between those windows. A strong
// fixed carrier or a single hop is insufficient to start this tracker.
void LineGuard::analyze_motion(std::stop_token stop) {
    modem::detail::search_fft::fft(short_frame_,false,plan_,stop);
    const int edge = int(edge_*tile_/size_);
    const auto at = [&](int k) { return short_frame_[unsigned(k)&(tile_-1)]; };
    float peak = 0, total = 0;
    int k = 0;
    for (int i=-edge; i<=edge; ++i) {
        const float power = std::norm(at(i));
        total += power;
        if (power>peak) { peak=power; k=i; }
    }
    auto& w = sweep_;
    // Once acquired, prefer a coherent local peak over an unrelated
    // stronger neighbour. Never walk a long distance without fresh IQ.
    if (w.coast && peak<.40f*total) {
        const int expected = int(std::round(w.bin+1.5f*w.velocity));
        if (std::abs(expected)<=edge && std::norm(at(expected))>.4f*peak) {
            k=expected;
            peak=std::norm(at(k));
        }
    }
    const unsigned idx = unsigned(k)&(tile_-1);
    const bool strong = peak > (w.coast ? .08f : .145f)*total && peak>1.e-24f &&
                        std::norm(previous_[idx])>.06f*peak && !dense_count_;
    bool supported = false;
    if (strong) {
        const float a=std::abs(at(k-1)), b=std::abs(at(k+1));
        const float center=k+2*(b-a)/(a+2*std::sqrt(peak)+b);
        const float phase=std::arg(at(k)*std::conj(previous_[idx]))/tau;
        const float bin=phase+std::round(center-phase);
        const float delta=bin-w.bin;
        const bool consistent = std::abs(center-bin)<.32f && (!w.coherent ||
            (std::abs(delta)<.48f && (w.coherent==1 || std::abs(delta-w.velocity)<.26f)));
        if (consistent) {
            supported=true;
            w.filter.misses=0;
            if (!w.coherent) {
                w.start=bin;
                w.velocity=0;
                w.moving=0;
            } else {
                const float correction=delta-w.velocity;
                w.velocity += (w.coherent==1 ? 1.f : w.coast && peak<.40f*total ? .19f : .50f)*correction;
                w.moving = delta*w.velocity>0 && std::abs(delta)>.008f &&
                           std::abs(w.velocity)>min_motion_ ? std::min(12u,w.moving+1) : 0;
            }
            w.coherent=std::min(w.coherent+1,16u);
            w.bin=w.coast && peak<.40f*total ? .65f*bin+.35f*(w.bin+w.velocity) : bin;
            // A noisy keyed transition can imitate a short coherent sweep.
            // Protect the entire configured interval before taking over,
            // irrespective of the receiver's later satellite retry policy.
            if (w.coherent>=6 && w.moving>=4 &&
                std::abs(w.bin-w.start)>std::max({.34f,5*min_motion_,min_travel_})) w.coast=24;
            else if (w.coast && w.moving>=3) w.coast=24;
            else if (w.coast) --w.coast;
        }
    }
    if (!supported) {
        if (!dense_count_ && w.coast && ++w.filter.misses<=2) {
            w.bin+=w.velocity;
            --w.coast;
        } else {
            w.coherent=0;
            w.coast=0;
        }
    }
    previous_.swap(short_frame_);
    if (w.coast) {
        auto& t=w.filter;
        t.bin=(w.bin+w.velocity)*size_/tile_;
        t.first_bin=t.bin;
        tune(t,std::min(width_budget_,65.f/spacing_));
        w.step=std::polar(1.f,tau*w.velocity/(tile_*tile_));
    }
}

void LineGuard::reject(Track& t, std::span<Sample> block, float fade, Sample step) {
    // Translated double DC blocker with a small direct path. During a
    // sweep the zero and pole rotate together without resetting the delay.
    const bool moving = step.imag()!=0.f;
    for (auto& z : block) {
        const Sample input = z;
        for (auto& s : t.stages) {
            const auto out = t.gain * (z - t.zero * s.x) + t.pole * s.y;
            s.x = z;
            s.y = z = out;
        }
        t.mix = std::clamp(t.mix+fade,0.f,.999f);
        z = input + t.mix*(z-input);
        if (moving) {
            t.zero *= step;
            t.pole *= step;
        }
    }
}

void LineGuard::condition(std::span<Sample> iq, std::stop_token stop) {
    while (!iq.empty()) {
        const unsigned offset = used_%tile_;
        const auto n = std::min<std::size_t>(tile_-offset,iq.size());
        auto block = iq.first(n);
        iq = iq.subspan(n);
        for (unsigned i=0; i<n; ++i) {
            const auto z = block[i];
            short_frame_[offset+i] = z * hann_[(offset+i)*(fine_/tile_)];
            fine_frame_[fine_used_+i] = z * hann_[fine_used_+i];
            if (size_!=fine_) frame_[used_+i] = z * window_[used_+i];
        }
        unsigned affected = 0;
        const auto fade = 1.f/tile_;
        if (sweep_.coast || sweep_.filter.mix) {
            auto& t = sweep_.filter;
            const unsigned count = sweep_.coast ? unsigned(n) :
                std::min(unsigned(n),unsigned(std::ceil(t.mix/fade)));
            reject(t,block.first(count),sweep_.coast ? fade : -fade,sweep_.step);
            affected = count;
            report_.swept_samples += count;
            if (!t.mix) t={};
        }
        std::array<Track*,dense_capacity> active;
        unsigned count=0;
        for (auto& tooth : teeth_) {
            auto& t=tooth.filter;
            if (dense_count_ && t.seen>=dense_confirm_) {
                active[count++]=&t;
            } else if (t.mix) {
                const unsigned length=std::min(unsigned(n),unsigned(std::ceil(t.mix/fade)));
                reject(t,block.first(length),-fade);
                affected=std::max(affected,length);
                if (!t.mix) t.stages={};
            }
        }
        if (count) affected=unsigned(n);
        if (!dense_count_ && !sweep_.coast) for (auto& t : tracks_) {
            if (t.seen < confirm_) continue;
            reject(t,block,8.f/size_);
            affected = unsigned(n);
        }

        // Limit isolated excess on the residual, after removing lines:
        // chopping a strong carrier would spread it across the DATA band.
        // No sample is dropped. Even a sustained level step exhausts the
        // small burst allowance, then gets at most one intervention in six.
        const float limit = 28.f*pulse_level_;
        for (unsigned i=0; i<n; ++i) {
            for (unsigned j=0;j<count;++j)
                reject(*active[j],block.subspan(i,1),fade);
            const float v = std::norm(block[i]);
            magnitudes_[offset+i] = v;
            credit_ = std::min(credit_+1,2*tile_);
            if (limit>1.e-28f && v>limit && credit_>=6) {
                const float gain=std::max(.001f,limit/v);
                // Remove just the estimated impulsive residual from the
                // analysis views too. Otherwise a tick biases the next
                // phase update for every resolved carrier in a comb.
                Sample excess=(1.f-gain)*block[i];
                // Update the two histories as if the impulse had also
                // been reduced at input. Otherwise every narrow notch
                // adds its own damped tail after an ignition tick.
                for (unsigned j=count;j>0;--j) {
                    auto& t=*active[j-1];
                    excess/=1.f+t.mix*(t.gain*t.gain-1.f);
                    const auto first=t.gain*excess;
                    t.stages[0].x-=excess;
                    t.stages[0].y-=first;
                    t.stages[1].x-=first;
                    t.stages[1].y-=t.gain*first;
                }
                short_frame_[offset+i]-=excess*hann_[(offset+i)*(fine_/tile_)];
                fine_frame_[fine_used_+i]-=excess*hann_[fine_used_+i];
                if (size_!=fine_) frame_[used_+i]-=excess*window_[used_+i];
                block[i]*=gain;
                credit_ -= 6;
                ++report_.transient_samples;
                if (i>=affected) ++report_.conditioned_samples;
            }
        }
        report_.conditioned_samples += affected;
        used_ += unsigned(n);
        fine_used_ += unsigned(n);
        if (offset+n == tile_) {
            auto middle=magnitudes_.begin()+tile_/2;
            std::nth_element(magnitudes_.begin(),middle,magnitudes_.end());
            // A muted tile gives no estimate of the receive floor. Let
            // the next real tone resume without being treated as a crash.
            if (*middle>0.f)
                pulse_level_ = pulse_level_>0.f ? .75f*pulse_level_+.25f*(*middle) : *middle;
            if (fine_used_ == fine_) {
                analyze_dense(stop);
                fine_used_ = 0;
            }
            analyze_motion(stop);
        }
        if (used_ == size_) {
            analyze(stop);
            used_ = 0;
        }
    }
}

} // namespace datapump::matrix::detail
