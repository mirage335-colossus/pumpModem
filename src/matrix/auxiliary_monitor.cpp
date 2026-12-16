#include "datapump/matrix/auxiliary_monitor.hpp"
#include "datapump/helper_metadata.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>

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
    std::array<Complex,2*buckets_per_packet> low{}, high{};
    std::array<Complex,reference_count> q_low{}, q_high{}, q_aux{};
    std::array<std::array<Complex,reference_count>,offset_count> projections{};
    std::array<std::array<Complex,reference_count>,offset_count> projections_low{}, projections_high{};
    Complex high_on_low{}, high_on_high{}, aux_norm{};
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
        usable=true;
    }
    void reset() {
        next = count = samples_in_bucket = 0;
        sum = {};
        half = {};
        last_report.reset();
    }
    const Bucket& at(unsigned i) const {
        return history[(next + 1 + i) % history_size];
    }
    std::optional<AuxiliaryObservation> inspect() const;
    std::optional<AuxiliaryObservation> append(std::span<const Sample>, std::uint64_t);
};

std::optional<AuxiliaryObservation> AuxiliaryMonitor::Impl::inspect() const {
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
    for (unsigned i=0; i<corrected.size(); ++i) {
        for(unsigned j=0;j<2;++j) {
            corrected[i] += .5*(at(i).sub[j]*r-low_amplitude*low[2*i+j]-high_amplitude*high[2*i+j]);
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
    double early=delta-.0005, late=delta+.0005;
    for (unsigned i=0; i<14; ++i) {
        const auto a=(2*early+late)/3, b=(early+2*late)/3;
        if (fit(a,false)<fit(b,false)) late=b;
        else early=a;
    }
    // The carrier observation needs the known smooth transition envelope
    // even when its much finer APSK radial/phase grid is unresolved. A
    // reversal in narrowband background noise alone is insufficient.
    if (!(fit((early+late)/2,false)<.2)) return {};
    if (!(fit((early+late)/2,true)<.0003)) return observation;
    std::optional<std::uint64_t> anchor;
    if(utc_zero) {
        const auto ticks=static_cast<long double>(*utc_zero)+
            static_cast<long double>(observation.first_sample)*65536.L/rate;
        if(ticks>=0 && ticks<=std::numeric_limits<std::uint64_t>::max())
            anchor=static_cast<std::uint64_t>(ticks);
    }
    const auto decoded=helper::decode_metadata_packet(symbols,&key,anchor);
    if (decoded && printable_callsign(decoded->callsign)) observation.callsign=decoded->callsign;
    return observation;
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
        sum+=Complex(input[i])*oscillator;
        oscillator*=step;
        ++samples_in_bucket;
        if(samples_in_bucket==bucket_samples/2) {
            half=sum/double(bucket_samples/2);
            sum={};
        }
        if (samples_in_bucket != bucket_samples) continue;
        history[next]={{half,sum/double(bucket_samples/2)},bucket_first};
        next=(next+1)%history_size;
        count=std::min(count+1,history_size);
        samples_in_bucket=0;
        sum={};
        if (count==history_size &&
            (!last_report || at(0).first-*last_report >= std::uint64_t(rate*.24))) {
            if (auto found=inspect()) {
                last_report=found->first_sample;
                result=std::move(found);
            }
        }
    }
    expected=first+input.size();
    return result;
}

AuxiliaryMonitor::AuxiliaryMonitor(const Profile& p,const Crypto* key,std::optional<std::uint64_t> utc)
    :impl_(std::make_unique<Impl>(p,key,utc)) {}
AuxiliaryMonitor::~AuxiliaryMonitor()=default;
AuxiliaryMonitor::AuxiliaryMonitor(AuxiliaryMonitor&&) noexcept=default;
AuxiliaryMonitor& AuxiliaryMonitor::operator=(AuxiliaryMonitor&&) noexcept=default;
std::size_t AuxiliaryMonitor::working_bytes() noexcept { return sizeof(Impl); }
void AuxiliaryMonitor::set_capture_clock(std::optional<std::uint64_t> first_sample_unix_q16, bool discontinuity) {
    impl_->utc_zero = first_sample_unix_q16;
    if (discontinuity) impl_->reset();
}
std::optional<AuxiliaryObservation> AuxiliaryMonitor::append(std::span<const Sample> input, std::uint64_t first) {
    return impl_->append(input,first);
}
} // namespace datapump::matrix
