#include "datapump/matrix/auxiliary_monitor.hpp"
#include "datapump/helper_metadata.hpp"
#include "../search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <vector>

namespace datapump::matrix {
namespace {
using Complex = std::complex<double>;
constexpr double tau = 2 * std::numbers::pi;
constexpr unsigned buckets_per_packet = 128;
constexpr unsigned history_size = buckets_per_packet+2;
constexpr unsigned buckets_per_second = 400;
constexpr unsigned symbol_buckets = 8;
constexpr unsigned reference_count = 44;
constexpr unsigned sub_buckets_per_second = 2*buckets_per_second;
constexpr int max_offset = 150, offset_step = 2;
constexpr unsigned offset_count = 2*max_offset/offset_step+1;
// Forty 10 ms phases cover the public 400 ms record. Accumulate at most
// 256 records, checking after 64. Ciphertext symbols never enter this bank.
constexpr unsigned weak_phases = 40;
constexpr unsigned weak_bucket_stride = 4;
constexpr unsigned weak_minimum_looks = 64;
constexpr unsigned weak_pre = 16, weak_post = 16;
constexpr unsigned weak_pre_start = 45, weak_post_start = 67;
constexpr unsigned weak_looks = 256;
constexpr unsigned filter_rate=8000;
constexpr unsigned input_filter_taps=161;
constexpr unsigned input_filter_size=input_filter_taps+filter_rate/sub_buckets_per_second-1;
struct WeakMoment {
    double mean=0, square=0, power=0;
    Complex slope{};
    unsigned count=0;
};

double smooth(double t) {
    t = std::clamp(t, 0., 1.);
    return t*t*t*t*(35 + t*(-84 + t*(70 - 20*t)));
}
Complex constellation(unsigned symbol) {
    return std::polar(.2 + .8 * double(symbol >> 7) / 127, tau * double(symbol & 127) / 128);
}
unsigned nearest_symbol(Complex value) {
    const auto radius = std::clamp(int(std::lround((std::abs(value)-.2)*127/.8)), 0, 127);
    const auto phase = std::lround(std::arg(value)*128/tau);
    return unsigned(radius)*128 + unsigned((phase % 128 + 128) % 128);
}
bool printable_callsign(const std::string& text) {
    return !text.empty() && std::ranges::all_of(text, [](unsigned char c) { return c >= 32 && c <= 126; });
}

// The nearest pilot is 250 Hz from the Auxiliary center. Clock stretch
// changes their separation, so the pilot fitted on the first plateau can
// leave a rotating residual in later symbols. Reject it *before* folding
// 800 samples/s to 400. Centering on the measured carrier preserves the
// full acquisition range. Fold the adjacent-pair average into the FIR.
constexpr unsigned half_width=15;
const auto symbol_filter=[] {
    std::array<double,2*half_width+2> weights{};
    double total=0;
    for(int k=-int(half_width);k<=int(half_width);++k) {
        const auto x=std::numbers::pi*k;
        const auto sinc=k==0 ? .5 : std::sin(.5*x)/x;
        const auto tap=sinc*(.42+.5*std::cos(x/half_width)+.08*std::cos(2*x/half_width));
        weights[k+int(half_width)]+=tap;
        weights[k+int(half_width)+1]+=tap;
        total+=2*tap;
    }
    for(auto& weight:weights)weight/=total;
    return weights;
}();

// The reference can fade appreciably across the nine 20 ms transitions.
// For short calls, use the public time phase and the keyed padding at the
// other end of the record as training. The fit is receive-only. Every
// character pair (including padding) must still be measured and decoded.
namespace fading_aux {
constexpr unsigned pairs = helper::metadata_symbol_count-1;
constexpr unsigned begin = 4, end = 124; // omit the outer tapers
using Points = std::array<Complex,pairs>;
using Samples = std::array<Complex,buckets_per_packet>;
using Rows = std::array<Points,buckets_per_packet>;

Complex predict(const Points& row,const Points& coefficients) {
    Complex result{};
    for(unsigned i=0;i<pairs;++i) result+=row[i]*coefficients[i];
    return result;
}

// Reweight large residuals from DATA transitions. The inputs are normalized
// to the received plateau. Fail closed on ill-conditioned or nonfinite fits.
bool fit(const Rows& rows,const Samples& samples,Points& coefficients,unsigned passes,bool holdout=false) {
    for(unsigned pass=0;pass<passes;++pass) {
        std::array<Points,pairs> gram{};
        Points rhs{};
        for(unsigned i=begin;i<end;++i) {
            if(holdout && i%4==3)continue;
            const auto& row=rows[i];
            const double weight=pass?1./(1.+std::norm((samples[i]-predict(row,coefficients))/.005)):1.;
            for(unsigned j=0;j<pairs;++j) {
                if(row[j]==Complex{})continue;
                const auto factor=std::conj(row[j])*weight;
                rhs[j]+=factor*samples[i];
                for(unsigned k=0;k<pairs;++k)gram[j][k]+=factor*row[k];
            }
        }
        for(unsigned j=0;j<pairs;++j) {
            const double pivot=gram[j][j].real();
            if(!(pivot>1.e-8))return false;
            rhs[j]/=pivot;
            for(unsigned k=j+1;k<pairs;++k)gram[j][k]/=pivot;
            for(unsigned i=j+1;i<pairs;++i) {
                rhs[i]-=gram[i][j]*rhs[j];
                for(unsigned k=j+1;k<pairs;++k)gram[i][k]-=gram[i][j]*gram[j][k];
            }
        }
        for(unsigned j=pairs;j-->0;) {
            coefficients[j]=rhs[j];
            for(unsigned k=j+1;k<pairs;++k)coefficients[j]-=gram[j][k]*coefficients[k];
            if(!std::isfinite(std::norm(coefficients[j])))return false;
        }
    }
    return true;
}

// Average the taper over a 2.5 ms bucket. Its integral is constant below
// zero and has unit slope above one.
double integral(double x) {
    if(x<=0)return 0;
    if(x>=1)return x-.5;
    return x*x*x*x*x*(7+x*(-14+x*(10-2.5*x)));
}
struct Blend {
    Complex known{};
    std::array<double,pairs> weights{};
};
Blend blend(double t,Complex timestamp) {
    constexpr double width=1./buckets_per_second;
    const auto ramp=[&](double start,double length) {
        return (integral((t+width-start)/length)-integral((t-start)/length))*(length/width);
    };
    Blend result;
    if(t+width<=.132) {
        result.known=1-ramp(.072,.008)-ramp(.080,.008);
        return result;
    }
    // The time symbol follows the inverted reference, then eight pairs.
    const double time_weight=ramp(.132,.020);
    result.known=-(1-time_weight)-time_weight*timestamp;
    for(unsigned j=0;j<pairs;++j) {
        const double start=.152+.020*j;
        if(t+width<=start)break;
        const auto weight=ramp(start,.020);
        if(j==0)result.known+=weight*timestamp;
        else result.weights[j-1]+=weight;
        result.weights[j]-=weight;
    }
    return result;
}

std::optional<helper::Metadata> recover(const Samples& corrected,Complex pre,double delta,
                                        const Crypto& key,std::uint64_t anchor) {
    // The normal record has 80 ms before the monitored reference. This
    // additional fit needs a close UTC anchor. The usual phase decoder
    // still covers the full clock window and 16 characters.
    if((anchor>>16)>std::numeric_limits<std::uint32_t>::max())return {};
    const auto epoch=std::llround((anchor/65536.-.080)/.4);
    const auto ticks=(std::uint64_t(epoch)*131072+2)/5;
    helper::MetadataPacket padding;
    try { padding=helper::metadata_packet(ticks,{},&key); }
    catch (const Error&) { return {}; }
    const auto timestamp=constellation(padding.symbols[0]);
    Points tail{};
    for(unsigned i=0;i<pairs;++i) tail[i]=constellation(padding.symbols[i+1]);
    Rows rows{};
    Samples y{};
    for(unsigned i=begin;i<end;++i)y[i]=corrected[i]/pre;
    Points channel{};
    // Two cubic complex gains span a direct waveform and the difference
    // from a 2 ms delayed waveform. A flat channel needs only the first.
    const auto train=[&](double timing,unsigned unknown,unsigned passes,bool validate=false) {
        for(unsigned i=begin;i<end;++i) {
            auto& row=rows[i];
            row={};
            const auto t=double(i)/buckets_per_second-timing;
            auto a=blend(t,timestamp),b=blend(t-.002,timestamp);
            bool skip=false;
            for(unsigned j=0;j<unknown;++j)
                if(a.weights[j] || b.weights[j])skip=true;
            if(skip)continue;
            for(unsigned j=unknown;j<pairs;++j) {
                a.known+=a.weights[j]*tail[j];
                b.known+=b.weights[j]*tail[j];
            }
            const auto x=(i+.5)/64.-1;
            double scale=1.;
            for(unsigned j=0;j<4;++j) {
                row[j]=scale*a.known;
                row[j+4]=scale*(b.known-a.known);
                scale*=x;
            }
        }
        if(!fit(rows,y,channel,passes,validate))return 1.;
        double residual=0.,energy=0.;
        for(unsigned i=begin;i<end;++i) {
            if(validate && i%4!=3)continue;
            if(rows[i][0]==Complex{}&&rows[i][4]==Complex{})continue;
            residual+=std::norm(y[i]-predict(rows[i],channel));
            energy+=std::norm(y[i]);
        }
        return residual/std::max(energy,1.e-12);
    };
    // Keep at least four padding pairs for channel identification.
    double timing=delta,best=1.;
    const auto trial=[&](double candidate) {
        const auto score=train(candidate,4,1);
        if(score<best) {best=score;timing=candidate;}
    };
    for(int k=-6;k<=6;++k)trial(delta+k*.0005);
    const auto center=timing;
    for(int k=-2;k<=2;++k)if(k)trial(center+k*.0001);
    if(!(best<.0025))return {};

    unsigned unknown=4;
    const auto estimate=[&](Points& points,bool holdout) {
        if(!(train(timing,unknown,3,holdout)<.0025))return false;
        Samples residual{};
        for(unsigned i=begin;i<end;++i) {
            const auto t=double(i)/buckets_per_second-timing;
            const auto a=blend(t,timestamp),b=blend(t-.002,timestamp);
            const auto x=(i+.5)/64.-1;
            Complex direct{},echo{};
            for(unsigned j=4;j-->0;) {
                direct=channel[j]+direct*x;
                echo=channel[j+4]+echo*x;
            }
            direct-=echo;
            for(unsigned j=0;j<pairs;++j)rows[i][j]=direct*a.weights[j]+echo*b.weights[j];
            residual[i]=y[i]-direct*a.known-echo*b.known;
        }
        return fit(rows,residual,points,3,holdout);
    };
    Points points{};
    for(unsigned pass=0;pass<2;++pass) {
        if(!estimate(points,false))return {};
        if(pass)break;
        // Use additional matching padding to shorten the interpolation
        // interval. Fit all pairs again, then verify each padding point.
        while(unknown && std::abs(points[unknown-1]-tail[unknown-1])<.025)--unknown;
        if(unknown==4)break;
    }
    // A small waveform residual alone cannot distinguish adjacent radii.
    // Exclude one in four buckets from both fits. Require the new channel
    // to predict those reference samples and the same text decisions.
    Points check{};
    if(!estimate(check,true))return {};
    // Only the terminal run may be padding. Use a bounded distance to
    // the keyed zero symbol there. Text always takes the nearest measured
    // point and needs matching records from other epochs.
    auto symbols=padding.symbols;
    for(unsigned j=0;j<pairs;++j) {
        if(!(std::abs(points[j])<1.1 && std::abs(check[j])<1.1))return {};
        symbols[j+1]=nearest_symbol(points[j]);
        if(j<unknown) {
            if(nearest_symbol(check[j])!=symbols[j+1])return {};
        } else {
            if(std::abs(points[j]-tail[j])>.012 || std::abs(check[j]-tail[j])>.018)return {};
            symbols[j+1]=padding.symbols[j+1];
        }
    }
    // Do not silently shorten a competing printable interpretation at
    // the first padding pair, even if the fitted point is close to zero.
    const auto boundary=nearest_symbol(points[unknown]);
    if(boundary!=symbols[unknown+1]) {
        auto longer=symbols;
        longer[unknown+1]=boundary;
        const auto alternate=helper::decode_metadata_packet(longer,&key,anchor);
        if(alternate && printable_callsign(alternate->callsign))return {};
    }
    return helper::decode_metadata_packet(symbols,&key,anchor);
}
} // namespace fading_aux
}

struct AuxiliaryMonitor::Impl {
    struct Bucket {
        std::array<Complex,2> sub{};
        std::uint64_t first = 0;
    };
    std::array<Bucket, history_size> history{};
    unsigned next = 0, count = 0, samples_in_bucket = 0, bucket_samples = 0;
    double rate = 0, baseband = 0, audio = 0;
    Complex sum{}, half{}, oscillator{1, 0}, step{1, 0};
    // Reject DATA before the 800 Hz metadata projections. Rectangular
    // bucket averaging alone aliases the strong DATA tones into this band.
    std::array<double,input_filter_size> input_filter{};
    std::array<Complex,input_filter_size> input_history{};
    unsigned decimation=0;
    Complex input_group{};
    unsigned input_next=0, input_delay=0;
    std::array<Complex,2*buckets_per_packet> low{}, high{};
    std::array<Complex,reference_count> q_low{}, q_high{}, q_aux{};
    std::array<std::array<Complex,reference_count>,offset_count> projections{};
    std::array<std::array<Complex,reference_count>,offset_count> projections_low{}, projections_high{};
    Complex high_on_low{}, high_on_high{}, aux_norm{};
    std::array<std::array<Complex,weak_pre>,offset_count> weak_pre_filter{};
    std::array<std::array<Complex,weak_pre/2>,offset_count> weak_early_filter{},weak_late_filter{};
    std::array<std::array<Complex,weak_post>,offset_count> weak_post_filter{};
    std::array<std::array<WeakMoment,weak_phases>,offset_count> weak{};
    std::optional<AuxiliaryObservation> pending_strong;
    double hop_change_hz=0.;
    std::array<std::optional<AuxiliaryObservation>,8> recent_text;
    unsigned next_text=0;
    std::optional<std::uint64_t> last_weak_check,weak_aperture_first;
    bool usable = false;
    std::optional<std::uint64_t> expected, last_report;
    Crypto key;
    std::optional<std::uint64_t> utc_zero;
    std::uint64_t bucket_first = 0;

    explicit Impl(const Profile& p, const Crypto* receive_key, std::optional<std::uint64_t> utc)
        : key(receive_key ? *receive_key : Crypto::amateur()), utc_zero(utc) {
        if (p.sub9()) return;
        rate = p.iq_rate_hz();
        const auto frequencies=carrier_frequencies(p);
        baseband = frequencies.auxiliary_hz - p.transmit_audio_center_hz();
        audio = p.receive_audio_center_hz() + baseband;
        if (!std::isfinite(baseband) || std::abs(baseband) >= rate/2 || rate < buckets_per_second ||
            std::fmod(rate, buckets_per_second) != 0) {
            rate = 0;
            return;
        }
        bucket_samples = unsigned(rate / buckets_per_second);
        if(bucket_samples%2) { rate=0; return; }
        if(rate>=filter_rate && std::fmod(rate,filter_rate)==0) {
            // Group adjacent mixed samples on the 8 kHz clock. At 16 and
            // 32 kHz this keeps both pilot beats below Nyquist, so the
            // common 350 Hz low-pass can remove the far pilot before it
            // aliases into the 800 Hz reference measurements.
            decimation=unsigned(rate/filter_rate);
            constexpr unsigned taps=input_filter_taps;
            constexpr unsigned half_bucket=filter_rate/sub_buckets_per_second;
            input_delay=decimation*((taps-1)/2);
            std::array<double,taps> low_pass{};
            double norm=0;
            for(unsigned i=0;i<taps;++i) {
                const auto x=double(i)-(taps-1)/2;
                const auto sinc=x==0 ? 700./filter_rate : std::sin(tau*350*x/filter_rate)/(std::numbers::pi*x);
                const auto window=.42-.5*std::cos(tau*i/(taps-1))+.08*std::cos(2*tau*i/(taps-1));
                low_pass[i]=sinc*window;
                norm+=low_pass[i];
            }
            for(unsigned i=0;i<taps;++i)for(unsigned j=0;j<half_bucket;++j)
                input_filter[i+j]+=low_pass[i]/(norm*half_bucket*decimation);
        }
        step = std::polar(1., -tau*baseband/rate);
        for (unsigned i=0;i<low.size();++i) {
            const auto t=(double(i)-10)/sub_buckets_per_second;
            low[i]=std::polar(1.,tau*(frequencies.low_hz-frequencies.auxiliary_hz)*t);
            high[i]=std::polar(1.,tau*(frequencies.high_hz-frequencies.auxiliary_hz)*t);
        }
        const auto dot=[](const auto& a,const auto& b) {
            Complex result{};
            for(unsigned i=0;i<reference_count;++i) result+=std::conj(a[i])*b[i];
            return result;
        };
        const auto normalize=[&](auto& a) {
            const auto norm=std::sqrt(std::max(0.,dot(a,a).real()));
            if(norm<1.e-5) return false;
            for(auto& v:a) v/=norm;
            return true;
        };
        for(unsigned i=0;i<reference_count;++i) {
            q_low[i]=low[i+10];
            q_high[i]=high[i+10];
            q_aux[i]=1.;
        }
        if(!normalize(q_low)) return;
        high_on_low=dot(q_low,q_high);
        for(unsigned i=0;i<reference_count;++i) q_high[i]-=high_on_low*q_low[i];
        if(!normalize(q_high)) return;
        for(unsigned i=0;i<reference_count;++i) high_on_high+=std::conj(q_high[i])*high[i+10];
        const auto aux_on_low=dot(q_low,q_aux), aux_on_high=dot(q_high,q_aux);
        for(unsigned i=0;i<reference_count;++i)
            q_aux[i]-=aux_on_low*q_low[i]+aux_on_high*q_high[i];
        aux_norm=dot(q_aux,q_aux);
        if(aux_norm.real()<1.e-4) return;
        for(unsigned k=0;k<offset_count;++k) {
            const double f=-max_offset+int(k)*offset_step;
            for(unsigned i=0;i<reference_count;++i) {
                const auto rotation=std::polar(1.,-tau*f*i/sub_buckets_per_second);
                projections[k][i]=std::conj(q_aux[i])*rotation;
                projections_low[k][i]=std::conj(q_low[i])*rotation;
                projections_high[k][i]=std::conj(q_high[i])*rotation;
            }
        }
        // Project both pilots out of each plateau before forming a weak
        // reversal statistic. This uses only fixed receive geometry.
        const auto prepare_filter=[&](auto& filters,unsigned first) {
            const auto length=filters.front().size();
            std::vector<Complex> lo(length),hi(length),want(length,1.);
            const auto inner=[&](const auto& a,const auto& b) {
                Complex value{};
                for(unsigned i=0;i<length;++i)value+=std::conj(a[i])*b[i];
                return value;
            };
            const auto normalize=[&](auto& a) {
                const auto norm=std::sqrt(inner(a,a).real());
                for(auto& value:a)value/=norm;
            };
            for(unsigned i=0;i<length;++i) {
                lo[i]=low[first+i];
                hi[i]=high[first+i];
            }
            normalize(lo);
            const auto projection=inner(lo,hi);
            for(unsigned i=0;i<length;++i)hi[i]-=projection*lo[i];
            normalize(hi);
            const auto a=inner(lo,want),b=inner(hi,want);
            for(unsigned i=0;i<length;++i)want[i]-=a*lo[i]+b*hi[i];
            const auto norm=inner(want,want).real();
            for(unsigned k=0;k<offset_count;++k)for(unsigned i=0;i<length;++i)
                filters[k][i]=std::conj(want[i])/norm*std::polar(1.,-tau*(-max_offset+int(k)*offset_step)*(first+i)/sub_buckets_per_second);
        };
        prepare_filter(weak_pre_filter,weak_pre_start);
        prepare_filter(weak_early_filter,weak_pre_start);
        prepare_filter(weak_late_filter,weak_pre_start+weak_pre/2);
        prepare_filter(weak_post_filter,weak_post_start);
        usable=true;
    }
    void reset() {
        next = count = samples_in_bucket = 0;
        sum = {};
        half = {};
        input_group={};
        input_next=0;
        std::fill(input_history.begin(),input_history.end(),Complex{});
        last_report.reset();
        pending_strong.reset();
        recent_text={};
        next_text=0;
        last_weak_check.reset();
        weak_aperture_first.reset();
        for(auto& band:weak)for(auto& point:band)point={};
    }
    const Bucket& at(unsigned i) const {
        return history[(next + 1 + i) % history_size];
    }
    std::optional<AuxiliaryObservation> inspect(bool& clean) const;
    std::optional<AuxiliaryObservation> inspect_weak();
    void confirm_text(AuxiliaryObservation&,bool);
    std::optional<AuxiliaryObservation> confirm_strong(AuxiliaryObservation);
    std::optional<AuxiliaryObservation> append(std::span<const Sample>, std::uint64_t);
};

std::optional<AuxiliaryObservation> AuxiliaryMonitor::Impl::inspect(bool& clean) const {
    clean=false;
    if (!usable) return {};
    // Averaged white noise has no stable phase relation between adjacent
    // half-buckets. This inexpensive, frequency-independent test avoids
    // the frequency search and refinement on overlapping noise-only windows.
    Complex lag{};
    double lag_energy = 0.;
    Complex previous = at(0).sub[0];
    for (unsigned i = 1; i < 2*buckets_per_packet; ++i) {
        const auto current = at(i/2).sub[i%2];
        lag += current * std::conj(previous);
        lag_energy += .5 * (std::norm(current) + std::norm(previous));
        previous = current;
    }
    if (!(lag_energy > 0) || std::norm(lag) < .0225 * lag_energy * lag_energy) return {};
    // Search the frequency of the reference after projecting away both
    // continuously transmitted pilots. Their phase and amplitude are unknown.
    const auto reference=[&](unsigned i) { return at(5+i/2).sub[i%2]; };
    double energy=0;
    for(unsigned i=0;i<reference_count;++i) energy+=std::norm(reference(i));
    if (!(energy>1.e-18) || !std::isfinite(energy)) return {};
    const auto projection=[&](double frequency) {
        Complex v{}, rot{1,0};
        const auto step_frequency=std::polar(1.,-tau*frequency/sub_buckets_per_second);
        for(unsigned i=0;i<reference_count;++i) {
            v+=std::conj(q_aux[i])*reference(i)*rot;
            rot*=step_frequency;
        }
        return v;
    };
    const auto fit_score=[&](double frequency) {
        Complex a{}, b{}, c{}, rot{1,0};
        const auto step_frequency=std::polar(1.,-tau*frequency/sub_buckets_per_second);
        for(unsigned i=0;i<reference_count;++i) {
            const auto v=reference(i)*rot;
            a+=std::conj(q_low[i])*v;
            b+=std::conj(q_high[i])*v;
            c+=std::conj(q_aux[i])*v;
            rot*=step_frequency;
        }
        return std::norm(a)+std::norm(b)+std::norm(c)/aux_norm.real();
    };
    double offset=0, best=-1;
    unsigned best_index=0;
    const auto score_at=[&](unsigned k) {
        Complex a{}, b{}, c{};
        for(unsigned i=0;i<reference_count;++i) {
            const auto v=reference(i);
            a+=projections_low[k][i]*v;
            b+=projections_high[k][i]*v;
            c+=projections[k][i]*v;
        }
        return std::norm(a)+std::norm(b)+std::norm(c)/aux_norm.real();
    };
    for(unsigned k=0;k<offset_count;k+=5) {
        const auto score=score_at(k);
        if(score>best) { best=score; best_index=k; }
    }
    if(best<.04*energy) return {};
    const auto coarse_index=best_index;
    for(unsigned k=coarse_index>5?coarse_index-5:0;k<std::min(offset_count,coarse_index+6);++k) {
        const auto score=score_at(k);
        if(score>best) { best=score; best_index=k; }
    }
    offset=-max_offset+int(best_index)*offset_step;
    // Refine the maximum between grid points for coherent metadata recovery.
    double left=std::max(-double(max_offset),offset-offset_step);
    double right=std::min(double(max_offset),offset+offset_step);
    for(unsigned n=0;n<28;++n) {
        const double a=(2*left+right)/3, b=(left+2*right)/3;
        if(fit_score(a)<fit_score(b)) left=a;
        else right=b;
    }
    offset=(left+right)/2;
    const auto aux=projection(offset)/aux_norm;
    Complex on_low{}, on_high{}, rot{1,0};
    const auto rotation=std::polar(1.,-tau*offset/sub_buckets_per_second);
    for(unsigned i=0;i<reference_count;++i) {
        const auto v=reference(i)*rot-aux;
        on_low+=std::conj(q_low[i])*v;
        on_high+=std::conj(q_high[i])*v;
        rot*=rotation;
    }
    const auto high_amplitude=on_high/high_on_high;
    const auto low_amplitude=(on_low-high_amplitude*high_on_low)/std::sqrt(double(reference_count));
    Complex r=std::pow(rotation,-10);
    std::array<Complex,buckets_per_packet> corrected{};
    std::array<Complex,2*buckets_per_packet> sub{};
    for (unsigned i=0; i<corrected.size(); ++i) {
        for(unsigned j=0;j<2;++j) {
            sub[2*i+j]=at(i).sub[j]*r-low_amplitude*low[2*i+j]-high_amplitude*high[2*i+j];
            corrected[i]+=.5*sub[2*i+j];
            r *= rotation;
        }
    }
    Complex pre{}, reversed{};
    double pre_abs=0, reversed_abs=0;
    for (unsigned i=5; i<27; ++i) {
        pre += corrected[i];
        pre_abs += std::abs(corrected[i]);
    }
    for (unsigned i=36; i<51; ++i) {
        reversed += corrected[i];
        reversed_abs += std::abs(corrected[i]);
    }
    pre /= 22.;
    reversed /= 15.;
    if (std::abs(pre)<1.e-8 || std::abs(pre)*22 < .82*pre_abs ||
        std::abs(reversed)*15 < .78*reversed_abs) return {};
    const auto ratio = reversed/pre;
    if (ratio.real() < -1.5 || ratio.real() > -.55 || std::abs(ratio.imag()) > .45) return {};
    // Pin the packet origin to the shaped reversal. The plateaus alone also
    // match windows displaced by several buckets.
    const auto reversal_error=[&](int shift,double delta) {
        double error=0;
        for (int i=27;i<36;++i) {
            const double t=(double(i)+.5)/buckets_per_second-delta;
            const double expected=t<.080 ? 1-smooth((t-.072)/.008) : -smooth((t-.080)/.008);
            error+=std::norm(corrected[i+shift]/pre-expected);
        }
        return error;
    };
    double error=reversal_error(0,0);
    if(error>1.5 || reversal_error(-1,0)<error || reversal_error(1,0)<error) return {};
    double delta=0;
    for(int k=-12;k<=12;++k) {
        const double trial=k*.0001;
        const auto e=reversal_error(0,trial);
        if(e<error) {error=e; delta=trial;}
    }
    // Require the known 8 ms down/up tapers to explain the reversal, after
    // optimizing its fractional-bucket position. Slowly wandering noise can
    // supply coherent opposite plateaus without this transition shape.
    if (error > .5) return {};

    AuxiliaryObservation observation;
    const auto correction=std::llround(delta*rate);
    observation.first_sample=correction<0 && std::uint64_t(-correction)>at(0).first ?
        0 : at(0).first+correction;
    observation.frequency_hz = audio + offset;
    const auto x = std::numbers::pi*offset/sub_buckets_per_second;
    const auto attenuation = std::abs(x)<1.e-7 ? 1. : std::abs(std::sin(x)/x);
    observation.power_db = 20*std::log10(std::abs(pre)/attenuation);

    // Each transition contains both adjacent APSK values. Fit the nine
    // complex values together so quantization of an early symbol cannot
    // propagate into subsequent characters. Integrate the smooth envelope
    // over each bucket: the radial grid is only 0.8/127 apart.
    constexpr unsigned n = helper::metadata_symbol_count;
    using Values = std::array<Complex,n>;
    std::array<std::uint32_t,n> symbols{};
    const auto fit = [&](double delay, bool quantize) {
        std::array<double,n> diagonal{}, off{};
        Values values{};
        std::array<double,symbol_buckets> blends{};
        for (unsigned j=0; j<symbol_buckets; ++j) {
            for (unsigned k=0; k<8; ++k) {
                const double t=(53+j+(k+.5)/8)/buckets_per_second;
                blends[j]+=smooth((t-delay-.132)/.020)/8;
            }
        }
        // The last bucket may already include the trailing gate.
        constexpr unsigned count = n*symbol_buckets-1;
        for (unsigned i=0; i<count; ++i) {
            const auto s=i/symbol_buckets;
            const double w=blends[i%symbol_buckets], u=1-w;
            const auto sample=-corrected[53+i]/pre;
            diagonal[s]+=w*w;
            values[s]+=w*(s ? sample : sample-u);
            if (s) {
                diagonal[s-1]+=u*u;
                off[s]+=u*w;
                values[s-1]+=u*sample;
            }
        }
        // The normal matrix is tridiagonal with a strong diagonal.
        for (unsigned s=1; s<n; ++s) {
            const double scale=off[s]/diagonal[s-1];
            diagonal[s]-=scale*off[s];
            values[s]-=scale*values[s-1];
        }
        for (unsigned s=n; s-- > 0;) {
            if (s+1<n) values[s]-=off[s+1]*values[s+1];
            values[s]/=diagonal[s];
            if (quantize) {
                if (!(std::abs(values[s])<1.3)) return 1.;
                symbols[s]=nearest_symbol(values[s]);
            }
        }
        if (quantize)
            for (unsigned s=0; s<n; ++s) values[s]=constellation(symbols[s]);
        double residual=0, signal=0;
        for (unsigned i=0; i<count; ++i) {
            const auto s=i/symbol_buckets;
            const double w=blends[i%symbol_buckets];
            const auto predicted=(1-w)*(s ? values[s-1] : Complex{1,0})+w*values[s];
            residual+=std::norm(-corrected[53+i]/pre-predicted);
            signal+=std::norm(predicted);
        }
        return residual/std::max(signal,1.e-12);
    };
    const auto refine=[&] {
        double early=delta-.0005, late=delta+.0005;
        for (unsigned i=0; i<14; ++i) {
            const auto a=(2*early+late)/3, b=(early+2*late)/3;
            if (fit(a,false)<fit(b,false)) late=b;
            else early=a;
        }
        return (early+late)/2;
    };
    // The carrier observation needs the known smooth transition envelope
    // even when its much finer APSK radial/phase grid is unresolved. A
    // reversal in narrowband background noise alone is insufficient.
    const auto delay=refine();
    auto shaped_error=fit(delay,false);
    if (!(shaped_error<.2)) return {};
    auto symbol_error=fit(delay,true);
    // A complete, exceptionally clean record can stand by itself. This
    // admission uses its physical waveform residual, independent of text.
    clean=error<.01 && shaped_error<.00001 && symbol_error<.000003;
    // Filter only a measured strong pilot on a non-pristine record.
    // Keep the original detection and single-record admission tests.
    if(!clean && decimation && std::norm(high_amplitude)>std::norm(aux)) {
        for(unsigned i=0;i<corrected.size();++i) {
            Complex z{};
            for(unsigned j=0;j<symbol_filter.size();++j) {
                const int k=int(2*i+j)-int(half_width);
                z+=symbol_filter[j]*sub[std::clamp(k,0,int(sub.size())-1)];
            }
            corrected[i]=z;
        }
        const auto filtered_delay=refine();
        shaped_error=fit(filtered_delay,false);
        symbol_error=fit(filtered_delay,true);
    }
    std::optional<std::uint64_t> anchor;
    if(utc_zero) {
        const auto ticks=static_cast<long double>(*utc_zero)+
            static_cast<long double>(observation.first_sample)*65536.L/rate;
        if(ticks>=0 && ticks<=std::numeric_limits<std::uint64_t>::max())
            anchor=static_cast<std::uint64_t>(ticks);
    }
    auto decoded=symbol_error<.0003 ? helper::decode_metadata_packet(symbols,&key,anchor) : std::nullopt;
    if (decimation && anchor && !clean && shaped_error<.08 && !decoded) {
        decoded=fading_aux::recover(corrected,pre,delta,key,*anchor);
    }
    if (decoded && (decoded->callsign.empty() || printable_callsign(decoded->callsign))) {
        observation.callsign=decoded->callsign;
        observation.callsign_decoded=true;
    }
    return observation;
}

void AuxiliaryMonitor::Impl::confirm_text(AuxiliaryObservation& found,bool clean) {
    if(!found.callsign_decoded)return;
    unsigned agree=0,disagree=0;
    bool duplicate=false;
    for(const auto& old:recent_text)if(old && found.first_sample>=old->first_sample) {
        const auto seconds=double(found.first_sample-old->first_sample)/rate;
        if(seconds<.24)duplicate=true;
        const auto records=std::round(seconds/.4);
        if(records>=1 && records<=recent_text.size() && std::abs(seconds-.4*records)<.008 &&
           std::abs(found.frequency_hz-old->frequency_hz)<4.+hop_change_hz) {
            if(found.callsign==old->callsign)++agree;
            else ++disagree;
        }
    }
    // Dense APSK can quantize to plausible but incorrect characters with
    // residual DATA or channel variation. Compare independently encrypted
    // nearby records. Two can share the same one-step radial error, so a
    // non-pristine result needs three agreeing records and a majority.
    if(!duplicate) {
        recent_text[next_text]=found;
        next_text=(next_text+1)%recent_text.size();
    }
    if(!clean && (agree<2 || agree<disagree)) {
        found.callsign.clear();
        found.callsign_decoded=false;
    }
}

std::optional<AuxiliaryObservation> AuxiliaryMonitor::Impl::confirm_strong(AuxiliaryObservation found) {
    // Require another reversal on the same record clock. Only after three
    // independently decoded records agree can an RF hop explain a larger
    // frequency change. Unresolved carrier detections keep the 4 Hz gate.
    const auto old=pending_strong;
    pending_strong=found;
    if(!old || found.first_sample<=old->first_sample)return {};
    const auto seconds=double(found.first_sample-old->first_sample)/rate;
    const auto records=std::round(seconds/.4);
    if(records<1 || records>8 || std::abs(seconds-.4*records)>.008 ||
       std::abs(found.frequency_hz-old->frequency_hz)>4.+(found.callsign_decoded?hop_change_hz:0.))return {};
    return found;
}

std::optional<AuxiliaryObservation> AuxiliaryMonitor::Impl::inspect_weak() {
    if(!usable || (at(0).first/bucket_samples % weak_bucket_stride))return {};
    const auto maximum_span=std::uint64_t(weak_looks*weak_phases*weak_bucket_stride)*bucket_samples;
    if(weak_aperture_first && at(0).first-*weak_aperture_first>=maximum_span) {
        for(auto& band:weak)for(auto& point:band)point={};
        weak_aperture_first.reset();
        last_weak_check.reset();
    }
    if(!weak_aperture_first)weak_aperture_first=at(0).first;
    const auto phase=unsigned((at(0).first/bucket_samples/weak_bucket_stride)%weak_phases);
    double pre_energy=0,post_energy=0;
    for(unsigned i=0;i<weak_pre;++i)pre_energy+=std::norm(at((weak_pre_start+i)/2).sub[(weak_pre_start+i)%2]);
    for(unsigned i=0;i<weak_post;++i)post_energy+=std::norm(at((weak_post_start+i)/2).sub[(weak_post_start+i)%2]);
    if(!(pre_energy>1.e-18 && post_energy>1.e-18) || !std::isfinite(pre_energy+post_energy))return {};
    for(unsigned k=0;k<offset_count;++k) {
        Complex a{},b{},early{},late{};
        for(unsigned i=0;i<weak_pre;++i)a+=weak_pre_filter[k][i]*at((weak_pre_start+i)/2).sub[(weak_pre_start+i)%2];
        for(unsigned i=0;i<weak_post;++i)b+=weak_post_filter[k][i]*at((weak_post_start+i)/2).sub[(weak_post_start+i)%2];
        for(unsigned i=0;i<weak_pre/2;++i){
            const auto before=weak_pre_start+i,after=before+weak_pre/2;
            early+=weak_early_filter[k][i]*at(before/2).sub[before%2];
            late+=weak_late_filter[k][i]*at(after/2).sub[after%2];
        }
        // Independent plateau means have zero expected cross product in
        // white noise. A shaped phase reversal makes this positive. The
        // neighboring phases supply the baseline for stationary colored noise.
        const auto variance=pre_energy/weak_pre/weak_pre*post_energy/weak_post/weak_post;
        const auto power=-std::real(a*std::conj(b));
        const auto score=std::clamp(power/std::sqrt(.5*variance),-5.,5.);
        auto& point=weak[k][phase];
        if(point.count<weak_looks)++point.count;
        const auto weight=1./point.count;
        point.mean+=weight*(score-point.mean);
        point.square+=weight*(score*score-point.square);
        point.power+=weight*(power-point.power);
        point.slope+=weight*(late*std::conj(early)-point.slope);
    }
    const auto now=at(0).first;
    if(last_weak_check && now-*last_weak_check<std::uint64_t(rate))return {};
    last_weak_check=now;

    double best=0;unsigned best_frequency=0,best_phase=0;
    for(unsigned k=0;k<offset_count;++k) {
        double baseline=0;unsigned ready=0;
        for(const auto& point:weak[k])if(point.count>=weak_minimum_looks){baseline+=point.mean;++ready;}
        if(ready!=weak_phases)continue;
        baseline/=ready;
        for(unsigned p=0;p<weak_phases;++p){const auto& point=weak[k][p];
            const auto variance=std::max(.5,point.square-point.mean*point.mean);
            const auto precision=std::sqrt(point.count/variance);
            // A straight reference gives a negative baseline. Losing that
            // correlation during modulation can look very distinctive.
            // Require a positive reversal in its own right as well as the
            // stronger contrast against the other record timings.
            if(point.mean*precision<5.5)continue;
            const auto score=(point.mean-baseline)*precision;
            // An offset alias can turn stationary narrowband noise into
            // an apparent reversal. The independently measured phase slope
            // inside the first aperture must agree with this frequency.
            if(point.mean>.2 && point.slope.real()>0 &&
               std::abs(point.slope.imag())<.35*point.slope.real() && score>best) {
                best=score;
                best_frequency=k;
                best_phase=p;
            }
        }
    }
    bool complete=true;
    for(const auto& point:weak.front())complete&=point.count==weak_looks;
    const auto power=weak[best_frequency][best_phase].power;
    const auto aperture_first=*weak_aperture_first;
    auto offset=double(-max_offset+int(best_frequency)*offset_step);
    if(best_frequency>0 && best_frequency+1<offset_count) {
        const auto a=weak[best_frequency-1][best_phase].mean;
        const auto b=weak[best_frequency][best_phase].mean;
        const auto c=weak[best_frequency+1][best_phase].mean;
        const auto curvature=a-2*b+c;
        if(curvature<0)offset+=offset_step*std::clamp(.5*(a-c)/curvature,-.5,.5);
    }
    if(complete) {
        for(auto& band:weak)for(auto& point:band)point={};
        weak_aperture_first.reset();
    }
    if(best<8.)return {};
    AuxiliaryObservation result;
    result.first_sample=aperture_first;
    result.integration_samples=now+std::uint64_t(buckets_per_packet)*bucket_samples-aperture_first;
    result.frequency_hz=audio+offset;
    result.power_db=10*std::log10(std::max(1.e-18,power));
    return result;
}

std::optional<AuxiliaryObservation> AuxiliaryMonitor::Impl::append(
        std::span<const Sample> input, std::uint64_t first) {
    if (!rate || input.empty()) return {};
    if (!expected || *expected != first) reset();
    if (input.size() > std::numeric_limits<std::uint64_t>::max()-first) {
        reset();
        expected.reset();
        return {};
    }
    std::optional<AuxiliaryObservation> result;
    for (std::size_t i=0; i<input.size(); ++i) {
        const auto sample_index=first+i;
        if (!samples_in_bucket) {
            bucket_first=sample_index;
            // Reanchor the oscillator to avoid phase drift across long streams.
            const auto cycles=std::remainder(static_cast<long double>(baseband)*sample_index/rate, 1.L);
            oscillator=std::polar(1., -tau*double(cycles));
        }
        const auto mixed=Complex(input[i])*oscillator;
        oscillator*=step;
        ++samples_in_bucket;
        if(!decimation)sum+=mixed;
        else {
            input_group+=mixed;
            if(samples_in_bucket%decimation)continue;
            input_history[input_next]=input_group;
            input_group={};
            input_next=(input_next+1)%input_history.size();
        }
        if(decimation && samples_in_bucket%(bucket_samples/2)==0) {
            sum={};
            auto position=input_next;
            for(unsigned j=0;j<input_filter.size();++j) {
                position=position ? position-1 : unsigned(input_filter.size()-1);
                sum+=input_filter[j]*input_history[position];
            }
            sum*=double(bucket_samples/2);
        }
        if(samples_in_bucket==bucket_samples/2) {
            half=sum/double(bucket_samples/2);
            sum={};
        }
        if (samples_in_bucket != bucket_samples) continue;
        history[next]={{half,sum/double(bucket_samples/2)},bucket_first>=input_delay ? bucket_first-input_delay : 0};
        next=(next+1)%history_size;
        count=std::min(count+1,history_size);
        samples_in_bucket=0;
        sum={};
        if (count!=history_size) continue;
        if (!last_report || at(0).first-*last_report >= std::uint64_t(rate*.24)) {
            bool clean=false;
            if (auto found=inspect(clean)) {
                confirm_text(*found,clean);
                if(auto confirmed=clean ? std::move(found) : confirm_strong(std::move(*found))) {
                    last_report=confirmed->first_sample;
                    if(!result || !result->callsign_decoded || confirmed->callsign_decoded)
                        result=std::move(confirmed);
                }
            }
        }
        // Accumulate every phase even during the strong detector's cooldown.
        // A long estimate that includes a confirmed record must not move
        // the browser back in time or refresh that record during quiet.
        if (auto found=inspect_weak();found && (!last_report || found->first_sample>*last_report) &&
            (!result || !result->callsign_decoded))
            result=std::move(found);
    }
    expected=first+input.size();
    return result;
}

// A single full-rate acquisition path feeds the ordinary narrow decoder.
// The spectral estimate only proposes a frequency. Record shape, timing,
// and keyed metadata must still pass the ordinary receiver's checks.
struct AuxiliaryMonitor::Wide {
    unsigned rate, look;
    double nominal, pilot_low, pilot_high, lower, upper, offset=0.;
    modem::detail::search_fft::FloatPlan plan;
    std::vector<Sample> fft, history, shifted;
    std::vector<float> window, survey;
    unsigned survey_count=0;
    std::optional<double> previous_peak;
    std::size_t filled=0;
    std::optional<std::uint64_t> expected, last_report;
    std::optional<double> previous;

    Wide(const Profile& p,double r)
        :rate(p.iq_rate()),look(rate*32/1000),
         nominal(carrier_frequencies(p).auxiliary_hz-p.transmit_audio_center_hz()),
         pilot_low(carrier_frequencies(p).low_hz-p.transmit_audio_center_hz()),
         pilot_high(carrier_frequencies(p).high_hz-p.transmit_audio_center_hz()),
         lower(std::max(-r,-double(rate)*.5-nominal+1.)),
         upper(std::min(r,rate*.5-nominal-1.)),plan(2*look),
         fft(2*look),history(4*look),shifted(4*look),window(look),survey(2*look) {
        for(unsigned i=0;i<look;++i)
            window[i]=float(.5-.5*std::cos(tau*i/look));
    }
    void clear_survey() {
        if(survey_count)std::ranges::fill(survey,0.f);
        survey_count=0;
        previous_peak.reset();
    }
    void reset() {
        clear_survey();
        filled=0;
        offset=0.;
        previous.reset();
        expected.reset();
        last_report.reset();
    }
    // A weak line can stand out in one frequency bin while representing
    // little of the total IQ power. Reuse the individual 32 ms FFTs and
    // add powers, so RF phase resets between looks need no correction.
    std::optional<double> survey_peak(double energy) {
        constexpr unsigned looks=64;
        const auto n=int(fft.size());
        const double bin=double(rate)/n;
        const int first=int(std::ceil((nominal+lower)/bin));
        const int last=int(std::floor((nominal+upper)/bin));
        if(last<first)return {};
        // Hann mean-square gain is 3/8. Bound each look independently so
        // one impulse or a single keyed DATA tone cannot select the dial.
        for(int k=first;k<=last;++k) {
            const auto power=std::norm(fft[(k+n)%n])/(.375*energy);
            survey[k-first]+=float(std::min(16.,power));
        }
        if(++survey_count<looks)return {};
        auto bins=std::span(survey).first(last-first+1);
        const auto peak=std::ranges::max_element(bins);
        const auto height=*peak;
        const auto hz=(first+(peak-bins.begin()))*bin-nominal;
        const auto middle=bins.begin()+bins.size()/2;
        std::nth_element(bins.begin(),middle,bins.end());
        const auto floor=std::max(float(looks),*middle);
        std::ranges::fill(bins,0.f);
        survey_count=0;
        // Require two independent blocks above twice the local background
        // at the same line (within one unpadded Fourier interval). This
        // proposes a center only. No samples here count as a reversal.
        if(height<2*floor) {
            previous_peak.reset();
            return {};
        }
        const auto prior=previous_peak;
        previous_peak=hz;
        if(!prior || std::abs(hz-*prior)>2*bin)return {};
        return .5*(hz+*prior);
    }
    std::optional<double> measure(std::span<const Sample> input,std::optional<double>& weak_center) {
        double energy=0.;
        for(unsigned i=0;i<look;++i) {
            energy+=std::norm(input[i]);
            fft[i]=input[i]*window[i];
        }
        if(!(energy>0.) || !std::isfinite(energy)) {
            clear_survey();
            return {};
        }
        std::fill(fft.begin()+look,fft.end(),Sample{});
        modem::detail::search_fft::fft(fft,false,plan);
        const int n=int(fft.size());
        const double bin=double(rate)/n;
        const auto power=[&](int i){return double(std::norm(fft[(i%n+n)%n]));};
        const int first=int(std::ceil((nominal+lower)/bin))-1;
        const int last=int(std::floor((nominal+upper)/bin))+1;
        double peak=0.;
        int best=0;
        for(int k=first;k<=last;++k) {
            const auto p=power(k);
            if(p>peak && p>=power(k-1) && p>=power(k+1)) {peak=p;best=k;}
        }
        // A coherent line must account for a substantial part of the input.
        // This is only a proposal gate and cannot admit an Auxiliary record.
        if(!std::isfinite(peak))return {};
        if(peak<.12*look*energy) {
            weak_center=survey_peak(energy);
            return {};
        }
        clear_survey();
        const auto a=std::log(std::max(power(best-1),1.e-30));
        const auto b=std::log(std::max(peak,1.e-30));
        const auto c=std::log(std::max(power(best+1),1.e-30));
        const auto curvature=a-2*b+c;
        const auto fraction=curvature < -1.e-9 ? std::clamp(.5*(a-c)/curvature,-.5,.5) : 0.;
        auto hz=(best+fraction)*bin-nominal;
        // A strong Helper's high pilot can fall inside the Auxiliary search
        // interval. Identify its companion before interpreting that line as
        // the Auxiliary. The actual record still has to pass the decoder.
        const auto low_bin=int(std::lround((best+fraction)+(pilot_low-pilot_high)/bin));
        if ((best+fraction)*bin >= pilot_high+lower &&
            (best+fraction)*bin <= pilot_high+upper) {
            const auto low=std::max({power(low_bin-1),power(low_bin),power(low_bin+1)});
            const auto ratio=low/peak;
            if(ratio>.25 && ratio<.85) hz=(best+fraction)*bin-pilot_high;
        }
        if(!std::isfinite(hz) || hz<lower || hz>upper)return {};
        return hz;
    }
    std::optional<AuxiliaryObservation> append(Impl& decoder,std::span<const Sample> input,
                                                std::uint64_t first) {
        if(input.empty())return {};
        if(!expected || *expected!=first) {
            reset();
            decoder.reset();
            decoder.expected.reset();
        }
        if(input.size()>std::numeric_limits<std::uint64_t>::max()-first) {
            reset();
            decoder.reset();
            decoder.expected.reset();
            return {};
        }
        std::optional<AuxiliaryObservation> result;
        const auto deliver=[&](std::span<const Sample> samples,std::uint64_t start) {
            const auto cycles=std::remainder(static_cast<long double>(offset)*start/rate,1.L);
            Complex phase=std::polar(1.,-tau*double(cycles));
            const auto step=std::polar(1.,-tau*offset/rate);
            for(std::size_t i=0;i<samples.size();++i) {
                shifted[i]=Sample(Complex(samples[i])*phase);
                phase*=step;
            }
            if(auto found=decoder.append(std::span(shifted).first(samples.size()),start)) {
                found->frequency_hz+=offset;
                if((!last_report || found->first_sample>*last_report) &&
                   (!result || !result->callsign_decoded || found->callsign_decoded))
                    result=std::move(found);
            }
        };
        for(std::size_t pos=0;pos<input.size();) {
            const auto partial=filled%look;
            const auto n=std::min<std::size_t>(look-partial,input.size()-pos);
            std::copy_n(input.begin()+pos,n,history.begin()+filled);
            filled+=n;
            pos+=n;
            if(filled%look)continue;
            const auto start=first+pos-filled;
            const auto current=std::span(history).subspan(filled-look,look);
            std::optional<double> weak_center;
            const auto candidate=measure(current,weak_center);
            bool change=false;
            if(candidate && previous && std::abs(*candidate-*previous)<4.) {
                const auto proposed=.5*(*candidate+*previous);
                // Leave room on both sides of the APSK spectrum for filter
                // rolloff and hop motion. Keep the narrow path near zero.
                if(std::abs(proposed-offset)>max_offset*.6) {
                    offset=proposed;
                    change=true;
                }
            }
            previous=candidate;
            if(weak_center && std::abs(*weak_center-offset)>max_offset*.6) {
                // Start the evidence interval on fresh samples. Never
                // splice together opposite phases across a digital retune.
                offset=*weak_center;
                decoder.reset();
                decoder.expected.reset();
                filled=0;
            } else if(change) {
                decoder.reset();
                decoder.expected.reset();
                deliver(std::span(history).first(filled),start);
            } else deliver(current,first+pos-look);
            if(filled==history.size()) {
                std::move(history.begin()+look,history.end(),history.begin());
                filled-=look;
            }
        }
        expected=first+input.size();
        if(result)last_report=result->first_sample;
        return result;
    }
};

AuxiliaryMonitor::AuxiliaryMonitor(const Profile& p,const Crypto* key,std::optional<std::uint64_t> utc,
                                   double carrier_radius_hz)
    :impl_(std::make_unique<Impl>(p,key,utc)) {
    if(!p.sub9() && (p.iq_rate()==8000 || p.iq_rate()==16000 || p.iq_rate()==32000) &&
       std::isfinite(carrier_radius_hz) && carrier_radius_hz>max_offset) {
        wide_=std::make_unique<Wide>(p,carrier_radius_hz);
        // At fixed fractional oscillator error, the maximum change between
        // two dials is the declared error at the top dial times span/top.
        if(p.fhss.enabled() && !p.fhss.shifts_hz.empty()) {
            const auto [lo,hi]=std::ranges::minmax(p.fhss.shifts_hz);
            if(hi>lo && lo>0.)impl_->hop_change_hz=carrier_radius_hz*((hi-lo)/hi);
        }
    }
}
AuxiliaryMonitor::~AuxiliaryMonitor()=default;
AuxiliaryMonitor::AuxiliaryMonitor(AuxiliaryMonitor&&) noexcept=default;
AuxiliaryMonitor& AuxiliaryMonitor::operator=(AuxiliaryMonitor&&) noexcept=default;
std::size_t AuxiliaryMonitor::working_bytes(double carrier_radius_hz) noexcept {
    // Include the fixed equalizer scratch used during a strong observation.
    // Maximum 32 ms look at 32 kHz. The FFT and its twiddle plan each
    // need up to twice the look, plus two four-look histories, one
    // window and one float per FFT bin for the power survey.
    constexpr std::size_t max_look=1024;
    return sizeof(Impl)+sizeof(fading_aux::Rows)+4*sizeof(fading_aux::Samples)+
           sizeof(std::array<fading_aux::Points,fading_aux::pairs>)+
           (std::isfinite(carrier_radius_hz) && carrier_radius_hz>max_offset ?
            sizeof(Wide)+max_look*(12*sizeof(Sample)+3*sizeof(float)) : 0);
}
void AuxiliaryMonitor::set_capture_clock(std::optional<std::uint64_t> first_sample_unix_q16, bool discontinuity) {
    impl_->utc_zero = first_sample_unix_q16;
    if (discontinuity) {
        impl_->reset();
        impl_->expected.reset();
        if(wide_)wide_->reset();
    }
}
std::optional<AuxiliaryObservation> AuxiliaryMonitor::append(std::span<const Sample> input, std::uint64_t first) {
    return wide_ ? wide_->append(*impl_,input,first) : impl_->append(input,first);
}
} // namespace datapump::matrix
