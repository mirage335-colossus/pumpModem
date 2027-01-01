#pragma once

#include "datapump/receive_tuning.hpp"
#include "../search_fft.hpp"

#include <array>
#include <bitset>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace datapump::matrix::detail {

// A receiver-only coarse LO, ahead of the ordinary decimator. Keep one
// look-ahead interval of actual PCM so acquisition also corrects the onset.
// The SO-131 narrow grids retain two intervals because a weak return can
// reveal enough distinct positions only near the end of the first interval.
// The FFT never votes on DATA, quiet, keys, addresses or transmitter state.
class SatelliteIf {
public:
    enum class Tracking { general, so50, so50_64ms, so131, so131_31 };
private:
    using Complex = std::complex<float>;
    static constexpr int n=1024, rows=96, edge=160, bins=2*edge+1;
    static constexpr double rate=48000, bin=rate/n;
    static constexpr std::size_t capacity=rows*n;
    std::size_t delay_capacity_;
    std::vector<Complex> delay_;
    std::array<Complex,8*n> spectrum_{};
    std::array<float,8*n> window_{};
    using Peaks=std::array<float,bins>;
    std::array<Peaks,rows> peaks_{};
    std::array<Peaks,rows/2> sustained_{};
    // One bit per cell per 171 ms. A single 160-look position can
    // outlast the PCM FIFO. Preserve evidence of where it was heard.
    static constexpr int slow_rows=384;
    std::array<std::bitset<bins>,slow_rows> held_{};
    std::bitset<bins> previous_long_;
    static constexpr int stationary_views=6, fine_bins=2*edge*8+1;
    using FinePeaks=std::bitset<fine_bins>;
    std::array<FinePeaks,stationary_views> fine_history_{};
    modem::detail::search_fft::FloatPlan plan_{8*n};
    std::size_t write_=0, size_=0;
    std::uint64_t frames_=0;
    double frequency_=0,phase_=0,clock_scale_;
    bool locked_=false, short_fm_, integrate_fm_, long_tone_, mixed_short_;
    std::uint64_t held_support_frame_=0, held_hold_frames_=0;
    double train_half_span_;
    static constexpr int grid_scale=4, grid_radius=edge*grid_scale;
    std::array<float,2*grid_radius+1> grid_power_{};
    static constexpr unsigned settled_looks=rows/8; // 1.024 s at four frames per decision
    unsigned supported_looks_=0;
    unsigned empty_intervals_=0;
    double proposal_=0;
    unsigned confirmations_=0;
    std::uint64_t proposal_frame_=0;

    void confirm(double hz,unsigned required) {
        if(!confirmations_||std::abs(hz-proposal_)>110) {
            proposal_=hz;
            confirmations_=1;
        } else {
            proposal_+=(hz-proposal_)/++confirmations_;
            if(confirmations_>=required) {
                frequency_=proposal_;
                confirmations_=0;
            }
        }
    }

    bool steer(const audio::IfBand& band,std::span<const Peaks> history,int slow=0) {
        // Cap the contribution of each spectral cell. Continuous peaks,
        // including a bright birdie next to the train, are poor evidence.
        std::array<float,bins> votes{};
        std::array<bool,bins> persistent{};
        for(int j=0;j<bins;++j) {
            int hits=0;
            float score=0;
            if(slow) {
                for(int i=1;i<=slow;++i)hits+=held_[(frames_/8-i)%slow_rows][j];
                score=float(hits);
                persistent[j]=hits>=slow/3;
            } else {
                for(const auto& row:history) {
                    hits+=row[j]>0;
                    score+=row[j];
                }
                persistent[j]=hits>=int(history.size())/4;
            }
            if(!persistent[j])votes[j]=std::min(score,4.f);
        }
        // The compact FM calendars share a reference 900 Hz above
        // the relay carrier. Both start 500 Hz below that reference.
        // The shorter grid uses only the lower half of the longer grid.
        const bool fm=band.half_span==500;
        const int r=std::lround((train_half_span_ ? train_half_span_ : band.half_span)/bin);
        const int lo=std::max(r,int(std::ceil(band.low/bin))+edge);
        const int hi=std::min(bins-1-r,int(std::floor(band.high/bin))+edge);
        double best=0,baseline=0;
        int first=0,last=0;
        for(int k=lo;k<=hi;++k) {
            double total=0;
            for(int width=0;width<=(fm?1:0);++width) {
                const int span=width?r/2:r, mid=width?k-r/2:k;
                double strength=0,left=0,right=0;
                int distinct=0;
                for(int j=mid-span;j<=mid+span;++j) {
                    strength+=votes[j];
                    distinct+=votes[j]>0;
                    if(j<mid-span/3)left+=votes[j];
                    if(j>mid+span/3)right+=votes[j];
                }
                if(!fm&&std::abs((k-edge)*bin-frequency_)<=bin)baseline=std::max(baseline,strength);
                // A half-width train plus an intermittent FM carrier
                // can masquerade as a full grid displaced by ~450 Hz.
                // Require more than one cell's capped vote on each
                // outer third before accepting a full-width proposal.
                if(integrate_fm_&&fm&&!width&&std::min(left,right)<=4)continue;
                if(distinct<std::min(slow?5:7,span)||std::min(left,right)<3)continue;
                if(fm) {
                    // Use a residual carrier and mirrored sideband only to
                    // disambiguate a moving cluster. Neither alone qualifies.
                    const int carrier=k-int(std::lround(900/bin));
                    if(carrier>0&&persistent[carrier])strength*=1.4;
                    double mirror=0;
                    for(int j=mid-span;j<=mid+span;++j) {
                        const int other=2*carrier-j;
                        if(other>0)mirror+=std::min(votes[j],votes[other]);
                    }
                    strength+=.5*mirror;
                }
                total=std::max(total,strength);
            }
            if(std::abs((k-edge)*bin-frequency_)<=bin)baseline=std::max(baseline,total);
            if(total>best) {best=total;first=last=k;}
            else if(total==best&&k-last==1)last=k;
        }
        // Flat maxima occur when the outermost tones have not occurred.
        // A marginally different estimate must not cause a phase walk
        // within every word. Reacquire only on convincing displacement.
        // The sixteen target centres run from -8 to +7 spacings. The
        // geometric midpoint is half a spacing below their RF reference.
        const double hz=std::clamp((.5*(first+last)-edge)*bin+
                                  train_half_span_/16.,band.low,band.high);
        if(best<16)return false;
        if(slow) {
            // Do not keep reporting a previous train into quiet.
            bool recent=false;
            for(int j=first-r;j<=last+r;++j)
                recent|=votes[j]>0 && held_[(frames_/8-1)%slow_rows][j];
            if(!recent)return false;
        }
        if(slow>rows) {
            // A short random subset rarely visits both edges. Refine
            // only if one grid explains nearly the whole longer history.
            // The midpoint of the outer tones falls 31.25 or 15.625 Hz
            // below the reference for the 32- or 64-position grid.
            double total=0;
            for(auto v:votes)total+=v;
            if(best<24||best<.90*total)return false;
            const double center=std::clamp(hz+bin/2,band.low,band.high);
            if(std::abs(center-frequency_)>=2*bin)frequency_=center;
            confirmations_=0;
            return true;
        }
        if(train_half_span_ && !locked_) {
            // A partial narrow alphabet gives a plateau of plausible centres.
            // Wait for independent time views before releasing its buffered
            // onset. Short and sustained spectra from one view count once.
            if(proposal_frame_==frames_)return false;
            proposal_frame_=frames_;
            confirm(hz,8);
            return confirmations_==0;
        }
        const double step=std::abs(hz-frequency_);
        if(short_fm_ && fm && locked_ && supported_looks_==settled_looks) {
            // At least five 32 or 64 ms placements fit in the newest 341 ms.
            // A fading sideband can leave a strong old grid in the FIFO.
            // Require changing fresh positions before extending its lock.
            const auto stride=rows/history.size();
            const int carrier=(first+last)/2-int(std::lround(900/bin));
            std::bitset<bins> recent,outside,paired;
            for(unsigned i=1;i<=16/stride;++i) {
                const auto& row=history[(frames_/stride-i)%history.size()];
                for(int j=first-r;j<=last+r;++j) {
                    if(!votes[j]||!row[j])continue;
                    recent.set(j);
                    if(std::abs((j-edge)*bin-frequency_)>band.half_span+bin)outside.set(j);
                    // A new, overlapping grid can fit inside the old one.
                    // Accept its carrier only with simultaneous symmetric
                    // peaks at several offsets. Allow one FFT cell of rounding.
                    const int mirror=2*carrier-j;
                    if(mirror>0&&mirror+1<bins&&persistent[carrier]&&
                       (row[mirror-1]||row[mirror]||row[mirror+1]))paired.set(j);
                }
            }
            if(recent.count()<3)return false;
            if(step>190) {
                // One displaced estimate can be a moving interferer,
                // even if it wins by a large margin. Require half a
                // FIFO of consistent proposals, or a full FIFO if an
                // overlapping grid has no visible opposite sideband.
                const bool distinct=outside.count()>=3||paired.count()>=3;
                if(best>1.08*baseline)confirm(hz,distinct?settled_looks:2*settled_looks);
                else confirmations_=0;
                return true;
            }
        } else if(!short_fm_&&fm&&!slow&&locked_&&step>190) {
            // As a train leaves the 2 s history, its mirror can briefly
            // outscore the upper sideband. Moving the LO then would also
            // corrupt the buffered end of DATA. Require a nonstationary
            // peak on the proposed grid in the most recent 171 ms.
            const auto stride=rows/history.size();
            bool recent=false;
            for(unsigned i=1;i<=8/stride&&!recent;++i) {
                const auto& row=history[(frames_/stride-i)%history.size()];
                for(int j=first-r;j<=last+r;++j)
                    recent|=votes[j]>0&&row[j]>0;
            }
            if(!recent)return false;
        }
        if(!locked_||best>1.4*baseline) {
            if(step>((locked_||slow)?190:70))frequency_=hz;
            confirmations_=0;
        } else if(step>265&&best>1.08*baseline&&!band.intermittent) {
            // Overlapping grids can never win by 40% after a modest
            // step. Require a consistent new centre across several looks.
            // On the long windows several looks can be just one tone.
            // Require support beyond the old grid, allowing for bin
            // rounding and an imprecise first estimate of its edges.
            if(slow) {
                double outside=0;
                for(int j=first-r;j<=last+r;++j)
                    if(std::abs((j-edge)*bin-frequency_)>band.half_span+3*bin)
                        outside+=votes[j];
                if(outside<2) {confirmations_=0;return true;}
            }
            confirm(hz,slow?4u:9u);
        } else confirmations_=0;
        return true;
    }

    template<int scale>
    void transform(std::stop_token stop) {
        constexpr int count=n*scale;
        const auto start=(write_+delay_capacity_-count)%delay_capacity_;
        for(int j=0;j<count;++j)spectrum_[j]=delay_[start+j]*window_[j*(8/scale)];
        modem::detail::search_fft::fft(std::span(spectrum_).first(count),false,plan_,stop);
    }

    // A weak 64 ms train may have no individual peaks above the ordinary
    // threshold. Accumulate 48 disjoint spectra (4.096 s) before measuring
    // the excess at the 16 public tones over the gaps halfway between them.
    // A narrow grid fits entirely inside the full grid. Refine a recent
    // lock only within that overlap, never jump to a competing cluster.
    void integrate_grid(const audio::IfBand& band,std::stop_token stop) {
        constexpr int count=n*grid_scale;
        constexpr double step=rate/count;
        transform<grid_scale>(stop);
        for(int j=-grid_radius;j<=grid_radius;++j)
            grid_power_[grid_radius+j]+=std::norm(spectrum_[(count+j)%count]);
        if(frames_%(2*rows))return;
        const bool recent=locked_&&empty_intervals_<rows/4;
        // Ignore periodic sidelobes far below the dominant grid. Use
        // the 16th strongest bin so one persistent carrier cannot set
        // the floor for all 16 positions.
        auto sorted=grid_power_;
        const auto top=sorted.end()-16;
        std::nth_element(sorted.begin(),top,sorted.end());
        const auto floor=std::max(1.e-30f,.2f* *top);
        const int lo=int(std::ceil(band.low/step)), hi=int(std::floor(band.high/step));
        constexpr double threshold=2.;
        double best=threshold, center=frequency_;
        for(double spacing:{62.5,31.25}) {
            if(recent&&spacing==62.5)continue;
            for(int k=lo;k<=hi;++k) {
                if(recent&&std::abs(k*step-frequency_)>band.half_span)continue;
                const auto power=[&](double j) {
                    return grid_power_[grid_radius+k+std::lround((j*spacing-500.)/step)];
                };
                double left=0,right=0;
                unsigned hits=0;
                for(int j=0;j<16;++j) {
                    const auto tone=2*power(j), gap=power(j-.5)+power(j+.5);
                    if(tone+gap<=floor)continue;
                    // Cap individual lines and require activity on both
                    // sides of the grid. One carrier cannot steer the LO.
                    const auto contrast=std::clamp((tone-gap)/(tone+gap),-1.f/3,1.f/3);
                    (j<8?left:right)+=contrast;
                    hits+=contrast>0;
                }
                if(hits>=11&&std::min(left,right)>.6&&left+right>best) {
                    best=left+right;
                    center=k*step;
                }
            }
        }
        // Different subsets of tones can displace the maximum by
        // one or two positions while still in the fine search.
        const bool moved=std::abs(center-frequency_)>190;
        if(best>threshold&&(!recent||moved)) {
            if(moved)frequency_=center;
            locked_=true;
            supported_looks_=settled_looks;
            empty_intervals_=confirmations_=0;
        }
        grid_power_.fill(0);
    }

    template<int scale>
    void project(Peaks& row,std::stop_token stop,FinePeaks* fine=nullptr) {
        constexpr int count=n*scale, radius=edge*scale, width=2*radius+1;
        transform<scale>(stop);
        std::array<float,width> power;
        for(int j=0;j<width;++j)power[j]=std::norm(spectrum_[(count+j-radius)%count]);
        // Estimate the noise *locally*. A sloping IF response or a much
        // narrower archived sideband can put the median of the whole
        // spectrum arbitrarily close to zero. For a locally white complex
        // noise floor the upper quartile is about twice the median.
        const float floor=1.e-8f* *std::max_element(power.begin(),power.end());
        row.fill(0);
        if(fine)fine->reset();
        float threshold=floor;
        for(int j=2;j<width-2;++j) {
            if((j-2)%8==0) {
                std::array<float,32> local;
                std::copy_n(power.begin()+std::clamp(j-12,0,width-32),32,local.begin());
                std::nth_element(local.begin(),local.begin()+24,local.end());
                threshold=std::max(floor,local[24]*(scale==8?10:6));
            }
            if(power[j]>threshold&&power[j]>power[j-1]&&power[j]>=power[j+1]&&
               power[j]>2*std::max(power[j-2],power[j+2])) {
                row[(j+scale/2)/scale]=std::min(1.f,.5f*power[j]/std::max(threshold,1.e-30f));
                if(fine)fine->set(j);
            }
        }
    }

    void inspect(const audio::IfBand& band,std::stop_token stop) {
        project<1>(peaks_[frames_%rows],stop);
        // A longer coherent look can separate weaker held tones from
        // noise. It never adds votes to the short look at the same PCM.
        if(frames_%2)project<2>(sustained_[(frames_%rows)/2],stop);
        ++frames_;
        if(!short_fm_&&frames_%8==0) {
            // The lowest default long-word C/N0 can be below the
            // single-look threshold at 43 ms. Accumulate a coherent
            // 171 ms view and require recurrence in consecutive views.
            Peaks longer;
            auto& fine=fine_history_[(frames_/8-1)%stationary_views];
            project<8>(longer,stop,long_tone_?&fine:nullptr);
            auto& bits=held_[(frames_/8-1)%slow_rows];
            if(long_tone_) {
                // A held position stays within one fine FFT cell over six
                // disjoint 171 ms views. A stationary RF interferer sweeps
                // through the orbit-compensated frame and fails that test.
                // This coarse vote uses no DATA schedule or expected text.
                bits.reset();
                if(frames_/8>=stationary_views)
                    for(int j=1;j<fine_bins-1;++j)if(fine[j]) {
                        bool held=true;
                        for(const auto& view:fine_history_)
                            held&=view[j-1]||view[j]||view[j+1];
                        if(held)bits.set((j+4)/8);
                    }
            } else
            for(int j=0;j<bins;++j) {
                int hits=0;
                for(int i=1;i<=4;++i)hits+=sustained_[(frames_/2-i)%(rows/2)][j]>0;
                bits[j]=hits>=2||(previous_long_[j]&&longer[j]>0);
                previous_long_[j]=longer[j]>0;
            }
        }
        if(integrate_fm_&&frames_%grid_scale==0&&band.half_span==500)
            integrate_grid(band,stop);
        if(frames_<rows||frames_%4)return;
        // For short SO-50 FM placements, prefer the 42.7 ms view for
        // frequency resolution and use the 21.3 ms view as a fallback.
        // The multi-second held-tone votes can follow a sweeping line
        // through a fade long after the actual positions have changed.
        // A long held tone can outlast the entire short history. That view
        // cannot distinguish its alphabet from a nearby sweeping carrier.
        // Once enough disjoint history exists, let that history own the LO.
        // Ambiguous short proposals must not erase the established train.
        if(long_tone_&&frames_%8)return;
        bool found=false;
        if(long_tone_) {
            const int horizon=int(std::min<std::uint64_t>(slow_rows,frames_/8));
            if(horizon>=144)found=steer(band,{},horizon);
            if(!found)for(int window:{96,48,24})
                if(frames_>=8u*window&&steer(band,{},window)) {found=true;break;}
            if(found)held_support_frame_=frames_;
            // Auto shares this one LO across its public calendars. Preserve
            // fast-tone acquisition when no held train owns the history, and
            // release a prior held owner after one tone plus the short FIFO.
            if(!found&&mixed_short_&&(!held_support_frame_||frames_-held_support_frame_>held_hold_frames_))
                found=steer(band,peaks_)||steer(band,sustained_);
        } else found=short_fm_ ? steer(band,sustained_)||steer(band,peaks_) :
                               steer(band,peaks_)||steer(band,sustained_);
        if(!long_tone_&&!short_fm_&&!found&&frames_%8==0&&(!band.intermittent||!locked_)) {
            const int horizon=int(std::min<std::uint64_t>(slow_rows,frames_/8));
            if(horizon>=144&&band.half_span==1000&&!band.intermittent)
                found=steer(band,{},horizon);
            if(!found)for(int window:{24,48,96})
                if(frames_>=8u*window&&steer(band,{},window)) {found=true;break;}
        }
        if(short_fm_&&!found)confirmations_=0;
        if(train_half_span_&&!locked_&&proposal_frame_!=frames_)confirmations_=0;
        if(found) {
            empty_intervals_=0;
            locked_=true;
            supported_looks_=std::min(settled_looks,supported_looks_+(long_tone_?2u:1u));
        } else if(++empty_intervals_>=unsigned((band.intermittent?rows:short_fm_?rows/2:rows/4)/
                                             (long_tone_?2:1))) {
            // Keep the LO during a dropout. After 4.096 s without support
            // on short FM (normally 2.048 s) allow free acquisition again.
            locked_=false;
            supported_looks_=0;
            empty_intervals_=0;
            confirmations_=0;
        }
    }

    Complex extract() {
        const auto x=delay_[(write_+delay_capacity_-size_)%delay_capacity_];
        --size_;
        const auto result=x*Complex(float(std::cos(phase_)),float(-std::sin(phase_)));
        phase_+=2*std::numbers::pi*frequency_*clock_scale_/rate;
        if(phase_>std::numbers::pi)phase_-=2*std::numbers::pi;
        if(phase_<-std::numbers::pi)phase_+=2*std::numbers::pi;
        return result;
    }
public:
    static constexpr double center_hz=12000;
    // One 8192-point cell across the five separations between six disjoint
    // views. Faster or unbounded declarations retain the ordinary scout;
    // stationary recurrence cannot represent their admissible motion.
    static constexpr double held_slew_limit_hz_s=
        (rate/(8*n))/((stationary_views-1)*8*n/rate);
    static bool held_slew_supported(std::optional<float> slew) {
        return slew&&std::isfinite(*slew)&&*slew>=0&&*slew<=held_slew_limit_hz_s;
    }
    static constexpr std::size_t workspace=1200*1024;
    static constexpr std::size_t lookahead_samples(Tracking tracking=Tracking::general) {
        return capacity*(tracking==Tracking::so131 || tracking==Tracking::so131_31 ? 2 : 1);
    }
    static constexpr std::size_t workspace_for(Tracking tracking=Tracking::general) {
        return workspace+(lookahead_samples(tracking)-capacity)*sizeof(Complex);
    }
    explicit SatelliteIf(double raw_scale=1,Tracking tracking=Tracking::general,double tone_seconds=0,
                         bool mixed_short=false):
        delay_capacity_(lookahead_samples(tracking)),
        delay_(delay_capacity_),clock_scale_(raw_scale),
        short_fm_(tracking==Tracking::so50 || tracking==Tracking::so50_64ms),
        integrate_fm_(tracking==Tracking::so50_64ms),
        long_tone_(tracking==Tracking::general&&tone_seconds>double(capacity)/rate),
        mixed_short_(mixed_short),
        held_hold_frames_(std::uint64_t(std::ceil(tone_seconds*rate/n))+rows),
        train_half_span_(tracking==Tracking::so131 ? 500. : tracking==Tracking::so131_31 ? 250. : 0.) {
        for(int i=0;i<8*n;++i)window_[i]=float(.5-.5*std::cos(std::numbers::pi*i/(4*n)));
    }
    double offset_hz() const {return frequency_;}
    bool supported() const {return locked_;}
    std::size_t process(std::span<float> re,std::span<float> im,const audio::IfBand& band,std::stop_token stop={}) {
        // The compact FM grid can use another 500 Hz on each side
        // within the same ±7.5 kHz history and 500 Hz tracking reserve.
        const double limit=band.half_span==500?edge*bin-500.-band.half_span:6000.;
        if(re.size()!=im.size()||!(band.low>=-limit&&band.low<=band.prior&&band.prior<=band.high&&
           band.high<=limit&&band.half_span>=200&&band.half_span<=1250))
            throw std::invalid_argument("Invalid Matrix IF acquisition band");
        if(!frames_&&!size_)frequency_=band.prior;
        std::size_t out=0;
        for(std::size_t i=0;i<re.size();++i) {
            Complex x{re[i],im[i]};
            if(size_==delay_capacity_) {
                auto y=extract();
                re[out]=y.real();im[out++]=y.imag();
            }
            delay_[write_]=x;
            write_=(write_+1)%delay_capacity_;
            ++size_;
            if(write_%n==0)inspect(band,stop);
        }
        return out;
    }
    std::size_t flush(std::span<float> re,std::span<float> im) {
        const auto count=std::min({size_,re.size(),im.size()});
        for(std::size_t i=0;i<count;++i) {
            auto y=extract();
            re[i]=y.real();im[i]=y.imag();
        }
        return count;
    }
};
static_assert(sizeof(SatelliteIf)+96*1024+
              SatelliteIf::lookahead_samples()*sizeof(std::complex<float>)<SatelliteIf::workspace);

// A virtual USB receiver for the shared Legacy audio monitor. Run before
// look-ahead, using the last coarse estimate. In particular a timing decoder
// must not see the scout's two seconds of latency. Filtering the complex
// signal before upconversion keeps the opposite sideband out of the tap.
class IfSideband {
    static constexpr int radius=96, taps=radius*2+1;
    std::array<float,taps> coefficients_{};
    std::array<std::complex<float>,taps> history_{};
    unsigned pos_=0, decimate_=0;
    double down_=0, up_=0;
    static constexpr double tau=2*std::numbers::pi;

public:
    IfSideband() {
        constexpr double f=1450./48000;
        for(int i=-radius;i<=radius;++i)
            coefficients_[radius+i]=float((i?std::sin(tau*f*i)/(i*std::numbers::pi):2*f)*
                                         (.5+.5*std::cos(std::numbers::pi*i/radius)));
    }
    template<class Callback>
    void observe(std::span<const float> re,std::span<const float> im,double offset,double audio,
                 const Callback& callback) {
        std::array<float,1024> out;
        unsigned used=0;
        for(std::size_t j=0;j<re.size();++j) {
            history_[pos_]=std::complex<float>{re[j],im[j]}*std::polar(1.f,float(-down_));
            down_=std::remainder(down_+tau*offset/48000,tau);
            pos_=(pos_+1)%taps;
            if(++decimate_!=6)continue;
            decimate_=0;
            std::complex<float> y{};
            for(int k=0;k<taps;++k)y+=history_[(pos_+k)%taps]*coefficients_[k];
            out[used++]=(y*std::polar(1.f,float(up_))).real();
            up_=std::remainder(up_+tau*audio/8000,tau);
            if(used==out.size()) {callback(out,8000);used=0;}
        }
        if(used)callback(std::span(out).first(used),8000);
    }
};

} // namespace datapump::matrix::detail
