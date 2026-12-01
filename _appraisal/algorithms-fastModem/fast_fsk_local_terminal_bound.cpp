// Theoretical same-aperture Fast FSK terminal comparison on the nominal 4 kHz analytic grid.
// Assumes an exact affine time-varying five-tap model and a stated additive sample error.
// The calculation does not use the public timing or receiver path.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using C=std::complex<long double>;
using V=std::vector<C>;
using Columns=std::vector<V>;
constexpr double raw_rate=48000;
constexpr std::size_t stride=12;
constexpr double analysis_rate=raw_rate/stride;
constexpr std::size_t ticks_per_symbol=1536;
constexpr std::size_t samples=224; // 56 ms within nominal 2T causal steady support.
constexpr std::size_t delays=5; // 0:0.25:1ms, on this nominal-grid discriminator.
constexpr auto center=4000.L;
constexpr auto tau=2.L*std::numbers::pi_v<long double>;
constexpr auto first_tick=7*ticks_per_symbol+171;
constexpr std::array<double,4> tones{3953.125,3984.375,4015.625,4046.875};
constexpr double terminal_probe_broadband_gain=.25;

// Preserve the historical emitted waveform in the theoretical calculation.
// The operating modem no longer emits or receives this waveform.
std::complex<double> historical_signed_tones(std::size_t symbol,std::size_t offset) {
    constexpr std::array<std::complex<double>,4> weights{{{1.,0.},{-1.,0.},{-1.,0.},{1.,0.}}};
    constexpr std::size_t first_flip=16+24,group=28+16;
    auto polarity=1;
    if((symbol>=2&&symbol<4)||(symbol>=first_flip&&(symbol-first_flip)/group%2==0))
        polarity=-1;
    const auto seconds=static_cast<double>(offset)/raw_rate;
    const auto phase=(symbol%2)*std::numbers::pi;
    std::complex<double> sum{};
    for(unsigned tone=0;tone<tones.size();++tone)
        sum+=std::polar(1.,2*std::numbers::pi*tones[tone]*seconds+phase)*weights[tone];
    return sum*(polarity*.32);
}

std::vector<std::complex<float>> historical_broadband_word() {
    using Complex=std::complex<double>;
    constexpr auto radians=2.*std::numbers::pi;
    constexpr auto duration=4./125;
    constexpr double lower_hz=5000.,spacing_hz=1./duration,taper_seconds=.00125;
    constexpr unsigned carrier_count=77,center=carrier_count/2,peak_grid_intervals=8192;
    std::array<Complex,carrier_count> phases{};
    std::uint64_t state=0xbb67ae8584caa73bULL;
    for(auto& carrier:phases) {
        auto value=(state+=0x9e3779b97f4a7c15ULL);
        value=(value^(value>>30))*0xbf58476d1ce4e5b9ULL;
        value=(value^(value>>27))*0x94d049bb133111ebULL;
        value^=value>>31;
        const auto uniform=static_cast<double>(value>>11)*0x1p-53;
        carrier=std::polar(1.,radians*uniform);
    }
    const auto polynomial=[&](double seconds) {
        const auto step=std::polar(1.,radians*spacing_hz*seconds);
        auto value=phases.back();
        for(auto i=phases.size()-1;i>0;--i)value=value*step+phases[i-1];
        return value;
    };
    double peak=0.;
    for(unsigned i=0;i<peak_grid_intervals;++i)
        peak=std::max(peak,std::abs(polynomial(duration*i/peak_grid_intervals)));
    const auto derivative=radians*spacing_hz*center*(center+1.);
    const auto half_grid=duration/(2.*peak_grid_intervals);
    const auto scale=1./((peak+derivative*half_grid)*1.0001);
    std::vector<std::complex<float>> result(ticks_per_symbol);
    for(std::size_t i=0;i<result.size();++i) {
        const auto seconds=static_cast<double>(i)/raw_rate;
        const auto edge=std::min(seconds,duration-seconds);
        const auto envelope=edge<taper_seconds?
            .5*(1.-std::cos(std::numbers::pi*edge/taper_seconds)):1.;
        result[i]=static_cast<std::complex<float>>(polynomial(seconds)*std::polar(1.,radians*lower_hz*seconds)*
            (envelope*scale));
    }
    return result;
}

C dot(const V& a,const V& b) {
    C acc{};
    for(std::size_t i=0;i<a.size();++i) acc+=std::conj(a[i])*b[i];
    return acc;
}
long double norm(const V& x) {return std::sqrt(std::max(0.L,dot(x,x).real()));}
void subtract(V& x,const V& y,C scale) {
    for(std::size_t i=0;i<x.size();++i) x[i]-=scale*y[i];
}
V projection(const Columns& basis,const V& y) {
    V result(y.size());
    for(const auto& q:basis) subtract(result,q,-dot(q,y));
    return result;
}
V coordinates(const Columns& basis,const V& y) {
    V result;
    for(const auto& q:basis) result.push_back(dot(q,y));
    return result;
}
V multiply(const Columns& columns,const V& coeff) {
    V y(columns.front().size());
    for(std::size_t j=0;j<columns.size();++j) subtract(y,columns[j],-coeff[j]);
    return y;
}

struct QR {
    Columns q;
    std::vector<V> r;
    explicit QR(const Columns& columns):r(columns.size(),V(columns.size())) {
        for(std::size_t i=0;i<columns.size();++i) {
            auto work=columns[i];
            for(int repeat=0;repeat<2;++repeat) {
                for(std::size_t j=0;j<q.size();++j) {
                    const auto coefficient=dot(q[j],work);
                    r[j][i]+=coefficient;
                    subtract(work,q[j],coefficient);
                }
            }
            r[i][i]=norm(work);
            if(!(r[i][i].real()>1.e-13L)) throw std::runtime_error("rank deficient");
            for(auto& entry:work) entry/=r[i][i];
            q.push_back(std::move(work));
        }
    }
    V solve(V y) const {
        for(std::size_t i=r.size();i-->0;) {
            for(std::size_t j=i+1;j<r.size();++j) y[i]-=r[i][j]*y[j];
            y[i]/=r[i][i];
        }
        return y;
    }
    Columns inverse() const {
        Columns result;
        for(std::size_t i=0;i<r.size();++i) {
            V x(r.size());x[i]=1.;
            result.push_back(solve(std::move(x)));
        }
        return result;
    }
};

long double frobenius(const Columns& a) {
    long double result=0.;
    for(const auto& column:a) result+=dot(column,column).real();
    return std::sqrt(result);
}
// Reporting only. Proof calculations below use the Frobenius upper bound.
long double spectral_estimate(const Columns& a) {
    long double gain=0.;
    for(std::size_t start=0;start<a.size();++start) {
        V x(a.size());x[start]=1.;
        for(int k=0;k<60;++k) {
            auto y=multiply(a,x);
            auto z=coordinates(a,y);
            auto n=norm(z);
            if(n==0.) break;
            for(auto& v:z) v/=n;
            x=std::move(z);
        }
        gain=std::max(gain,norm(multiply(a,x)));
    }
    return gain;
}
Columns after_fit(const Columns& output,const Columns& inverse,const Columns& held_basis) {
    Columns result;
    for(const auto& c:inverse) result.push_back(coordinates(held_basis,multiply(output,c)));
    return result;
}

struct Wave {
    std::vector<std::complex<float>> broadband;
    std::vector<C> symmetric;
    bool appended_tones;
    explicit Wave(unsigned mode):appended_tones(mode<2) {
        if(mode==0) {
            broadband=historical_broadband_word();
            return;
        }
        std::mt19937_64 random(122075);
        std::vector<std::pair<int,C>> comb;
        for(int k=-36;k<=36;++k) {
            if(std::abs(k)<(mode==3?2:4)) continue;
            const auto draw=static_cast<long double>(random()>>11)*0x1p-53L;
            comb.emplace_back(k,std::polar(1.L,tau*draw));
        }
        symmetric.resize(ticks_per_symbol);
        long double peak=0.,derivative=0.;
        for(auto [bin,value]:comb) derivative+=tau*std::abs(bin)*31.25L*std::abs(value);
        for(std::size_t i=0;i<symmetric.size();++i) {
            for(auto [bin,value]:comb) symmetric[i]+=value*std::polar(1.L,tau*bin*31.25L*i/raw_rate);
            peak=std::max(peak,std::abs(symmetric[i]));
        }
        // Bound continuous-time crest between sampled phases.
        const auto scale=peak+derivative/(2*raw_rate);
        for(auto& y:symmetric) y/=scale;
    }
    C at(std::size_t raw_tick) const {
        const auto absolute_symbol=raw_tick/ticks_per_symbol;
        const auto offset=raw_tick%ticks_per_symbol;
        auto probe=C(historical_signed_tones(absolute_symbol,offset));
        if(symmetric.empty())
            return probe+static_cast<long double>(terminal_probe_broadband_gain)*C(broadband[offset]);
        const long double peak=appended_tones?terminal_probe_broadband_gain:.98L;
        return (appended_tones?probe:C{})+peak*symmetric[offset]*std::polar(1.L,tau*center*raw_tick/raw_rate);
    }
};

long double sample_local_time(std::size_t i) {
    return 2.L*i/(samples-1)-1.L;
}
Columns nuisance() {
    Columns modes;
    for(auto frequency:tones) {
        for(int order=0;order<2;++order) {
            V wave(samples);
            for(std::size_t i=0;i<samples;++i) {
                const auto t=(first_tick+stride*i)/raw_rate;
                wave[i]=std::polar(1.L,tau*(frequency-center)*t)*(order?sample_local_time(i):1.L);
            }
            modes.push_back(std::move(wave));
        }
    }
    return modes;
}
Columns marker(const Wave& source) {
    Columns columns;
    for(std::size_t delay=0;delay<delays;++delay) {
        for(int order=0;order<2;++order) {
            V wave(samples);
            for(std::size_t i=0;i<samples;++i) {
                const auto tick=first_tick+stride*i;
                wave[i]=source.at(tick-delay*stride)*std::polar(1.L,-tau*center*tick/raw_rate)*
                    (order?sample_local_time(i):1.L);
            }
            columns.push_back(std::move(wave));
        }
    }
    return columns;
}
Columns continuation(unsigned tone,const Columns& cases) {
    Columns columns;
    for(std::size_t delay=0;delay<delays;++delay) {
        const auto phase=std::polar(1.L,-tau*tones[tone]*delay*stride/raw_rate);
        for(unsigned order=0;order<2;++order) {
            auto wave=cases[2*tone+order];
            for(auto& value:wave) value*=phase;
            columns.push_back(std::move(wave));
        }
    }
    return columns;
}

void check(unsigned mode) {
    Wave source(mode);
    static constexpr std::array names{"exact-current-terminal","symmetric-retaining-signed-tones","symmetric-full-crest-gap125","symmetric-full-crest-gap62.5"};
    const auto possible=nuisance();
    const QR held(possible);
    const auto emitted_marker=marker(source);
    auto fitted_marker=emitted_marker;
    for(auto& c:fitted_marker) subtract(c,projection(held.q,c),1.);
    const QR fit(fitted_marker);
    const auto inverse=fit.inverse();
    const auto marker_transfer=after_fit(emitted_marker,inverse,held.q);
    const auto gamma=std::hypot(1.L,frobenius(marker_transfer));
    std::mt19937_64 random(122075);
    std::normal_distribution<double> draw(0.,1.);
    V actual(delays*2);
    // Two arbitrary affine streams inside a five-tap/polynomial fit. Delay
    // basis includes all five grid taps, rather than revealing actual tap support.
    actual[0]={.72L,.12L};actual[1]={-.041L,.015L};
    actual[8]={.36L,-.44L};actual[9]={.019L,.036L};
    constexpr long double cn0=64.4304L;
    const auto sigma=std::sqrt(analysis_rate/std::pow(10.L,cn0/10.L));
    const auto epsilon=1.15L*std::sqrt(samples)*sigma;
    V noise(samples);
    for(auto& entry:noise) entry=C(draw(random),draw(random))*sigma/std::sqrt(2.L);
    if(norm(noise)>epsilon) throw std::runtime_error("draw exceeds named bound");
    V received=multiply(emitted_marker,actual);
    subtract(received,noise,-1.);
    std::cout<<"band="<<names[mode]
             <<" analysis_rate="<<analysis_rate<<" window_ms="<<1000.L*samples/analysis_rate
             <<" fitted_delay_ms=1 affine_degree=1 cols="<<delays*2
             <<" marker_sigma_min_approx="<<1.L/spectral_estimate(inverse)
             <<" marker_sigma_min_lower="<<1.L/frobenius(inverse)
             <<" held_noise_gain_approx="<<std::hypot(1.L,spectral_estimate(marker_transfer))
             <<" held_noise_gain_upper="<<gamma<<" noise_l2="<<norm(noise)
             <<" epsilon="<<epsilon<<'\n';

    const auto report=[&](const V& input,int occupancy) {
        const auto h=fit.solve(coordinates(fit.q,input));
        auto residual=input;
        subtract(residual,multiply(emitted_marker,h),1.);
        const auto r=norm(projection(held.q,residual));
        auto off_residual=residual;
        subtract(off_residual,projection(held.q,residual),1.);
        const auto marker_strength=norm(projection(fit.q,input))/epsilon;
        std::cout<<"  occupancy="<<occupancy<<" marker_ratio="<<marker_strength
                 <<" off_fit_error="<<norm(off_residual)<<" held_residual="<<r<<" ratios=";
        for(unsigned k=0;k<tones.size();++k) {
            const auto data=continuation(k,possible);
            const auto gain=frobenius(after_fit(data,inverse,held.q));
            const auto lower=std::max(0.L,norm(multiply(data,h))-gain*epsilon);
            const auto margin=(lower-r)/(gamma*epsilon);
            std::cout<<margin<<'('<<gain<<") ";
        }
        std::cout<<'\n';
    };
    report(received,-1);
    for(unsigned k=0;k<tones.size();++k) {
        auto overlap=received;
        subtract(overlap,multiply(continuation(k,possible),actual),-1.);
        report(overlap,static_cast<int>(k));
    }
}
}

int main() try {
    std::cout<<std::setprecision(8);
    for(unsigned mode=0;mode<4;++mode) check(mode);
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
