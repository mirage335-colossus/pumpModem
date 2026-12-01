#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <map>
#include <numbers>
#include <string_view>
#include <vector>

using C = std::complex<double>;
constexpr double native_rate=48000;
constexpr double pi = std::numbers::pi;
constexpr double delta = 31.25;
constexpr int radius = 16;
using Spectrum = std::map<int, C>;
struct Harmonic {int m,n; C value;};
double hz(int bin) {return (bin+.5)*delta;}

std::vector<Harmonic> harmonics(double beta, int order) {
    std::array<C,radius+1> b{};
    for (int m=0;m<=radius;++m) b[m]=std::pow(C(0,-1),m)*std::cyl_bessel_j(m,std::abs(beta))*((beta<0&&m%2)?-1.:1.);
    std::vector<Harmonic> result;
    for (int m=-order;m<=order;++m)
        for (int n=-order;n<=order;++n)
            if (std::abs(m)+std::abs(n)<=order)
                result.push_back({m,n,std::polar(1.,2*beta)*b[std::abs(m)]*b[std::abs(n)]});
    return result;
}

Spectrum spectrum(int k,int low,int high,const std::vector<Harmonic>& coefficients) {
    Spectrum y;
    for (const auto& h:coefficients) {
        int q=k+(high-k)*h.m+(k-low)*h.n;
        q=(q%1536+1536)%1536;
        if(q>=768) y[1535-q]+=std::conj(h.value);
        else y[q]+=h.value;
    }
    return y;
}

double leakage(const Spectrum& s,int receiver_bin,double length) {
    double sum=0.;
    for (const auto& [q,c]:s) {
        if (q==receiver_bin) continue;
        const auto arg=pi*double(q-receiver_bin)*length;
        sum+=std::abs(c)*std::abs(std::sin(arg)/arg);
    }
    return sum;
}

struct Candidate {int low,high;double metric;};
Candidate find_pilots(int first,int lo,int hi) {
    const auto coeff=harmonics(.5,6);
    const auto ideal=std::polar(1.,1.)*C(0,-1)*std::cyl_bessel_j(0,.5)*std::cyl_bessel_j(1,.5);
    Candidate winner{0,0,1e20};
    // Both first-order images remain within the chosen passband.
    for (int a=lo;a<first-8;++a) for(int b=first+11;b<=hi;++b) {
        if (2*first-b<lo||2*(first+3)-a>hi) continue;
        const auto dl=1/(2*hz(a)), dh=1/(2*hz(b));
        if(dl+dh>.001) continue;
        double minimum_null_shape=1;
        for(int k=first;k<first+4;++k)
            minimum_null_shape=std::min(minimum_null_shape,std::abs(std::cos(pi*hz(k)*dl)*std::cos(pi*hz(k)*dh)));
        if(minimum_null_shape<.16) continue;
        double worst=0;
        for (int k=first;k<first+4;++k) {
            const auto s=spectrum(k,a,b,coeff);
            for (const auto p:{a,b}) {
                const auto pilot=std::abs(s.at(p));
                if (std::abs(s.at(p)-ideal)>1.e-7) worst=2.;
                for (const auto pure:{31./32.,26./32.,17./32.})
                    worst=std::max(worst,leakage(s,p,pure)/pilot);
            }
        }
        if(worst<winner.metric) winner={a,b,worst};
    }
    return winner;
}

struct Tap {double delay,gain;};
C transfer(double f,const std::vector<Tap>& taps) {
    C value{};
    for (auto t:taps) value+=t.gain*std::polar(1.,-2*pi*f*t.delay);
    return value;
}

C direct_line(int label,int low,int high,int line,double beta,const std::vector<Tap>& taps) {
    C result{};
    for(unsigned j=0;j<1536;++j) {
        const double t=j/native_rate;
        double value=0;
        for (auto tap:taps) {
            const double u=t-tap.delay;
            const auto base=2*pi*hz(label)*u;
            const auto high_ripple=1-std::cos(2*pi*(hz(high)-hz(label))*u);
            const auto low_ripple=1-std::cos(2*pi*(hz(label)-hz(low))*u);
            value+=tap.gain*std::cos(base+beta*(high_ripple+low_ripple));
        }
        result+=(2.*value/1536)*std::polar(1.,-2*pi*hz(line)*t);
    }
    return result;
}

double inner_angle(const Spectrum& a,const Spectrum& b,double duration,
                   double lo,double hi,const std::vector<Tap>& taps,double* absolute=nullptr) {
    const auto compose=[&](const Spectrum& s) {
        std::vector<C> v;
        const auto samples=static_cast<unsigned>(std::round(48000*duration));
        for(unsigned i=0;i<samples;++i) {
            C y{};
            for (const auto& [q,c]:s) {
                if (hz(q)<lo||hz(q)>hi||std::abs(c)<1e-9) continue;
                y+=c*transfer(hz(q),taps)*std::polar(1.,2*pi*hz(q)*(i-(samples-1)/2.)/48000);
            }
            v.push_back(y);
        }
        return v;
    };
    const auto aa=compose(a),bb=compose(b);
    C dot{};
    double av=0,bv=0;
    for(std::size_t i=0;i<aa.size();++i) {
        dot+=std::conj(aa[i])*bb[i];
        av+=std::norm(aa[i]);
        bv+=std::norm(bb[i]);
    }
    const auto sine=std::sqrt(std::max(0.,1.-std::norm(dot)/(av*bv)));
    if(absolute) *absolute=std::min(*absolute,sine*std::sqrt(std::min(av,bv)/aa.size()));
    return sine;
}

void run(std::string_view label,int first,int lower,int upper) {
    const auto selected=find_pilots(first,lower,upper);
    assert(selected.metric<1.);
    const auto low=selected.low, high=selected.high;
    const auto beta=.5;
    const auto coeff=harmonics(beta,radius);
    const auto nominal=std::polar(1.,2*beta)*C(0,-1)*std::cyl_bessel_j(0,beta)*std::cyl_bessel_j(1,beta);
    double min_main=1.,worst_common=0.,worst_spill=0.;
    std::array<double,3> max_leak{};
    constexpr std::array durations{.031,.026,.017};
    const auto dl=1/(2*hz(low)), dh=1/(2*hz(high));
    const std::vector<Tap> null_path{{0,.25},{dl,.25},{dh,.25},{dl+dh,.25}};
    constexpr auto split_low=7.e-6, split_high=9.e-6;
    const auto gl=1./(2*std::cos(2*pi*hz(low)*split_low));
    const auto gh=1./(2*std::cos(2*pi*hz(high)*split_high));
    const std::array<Tap,3> split_l{{{0,1},{dl-split_low,gl},{dl+split_low,gl}}};
    const std::array<Tap,3> split_h{{{0,1},{dh-split_high,gh},{dh+split_high,gh}}};
    std::vector<Tap> split_path;
    for(const auto a:split_l)for(const auto b:split_h)
        split_path.push_back({a.delay+b.delay,a.gain*b.gain/((1+2*gl)*(1+2*gh))});
    std::array<Spectrum,4> spectra{}, terminal{};
    const auto neg_coeff=harmonics(-beta,radius);
    const std::vector<Tap> direct{{0,1}};
    double waveform_error=0.,null_pilot_adc=0.,legal_null_adc=1.;
    double split_pilot_adc=0.,split_label_adc=1.;
    for(int k=first;k<first+4;++k) {
        const auto s=spectrum(k,low,high,coeff);
        spectra[k-first]=s;
        terminal[k-first]=spectrum(k,low,high,neg_coeff);
        for(auto p:{k,low,high}) {
            waveform_error=std::max(waveform_error,std::abs(direct_line(k,low,high,p,beta,direct)-s.at(p)));
            const auto value=std::abs(direct_line(k,low,high,p,beta,null_path));
            const auto weak_value=std::abs(direct_line(k,low,high,p,beta,split_path));
            if(p==k) {
                legal_null_adc=std::min(legal_null_adc,value);
                split_label_adc=std::min(split_label_adc,weak_value);
            } else {
                null_pilot_adc=std::max(null_pilot_adc,value);
                split_pilot_adc=std::max(split_pilot_adc,weak_value);
            }
        }
        min_main=std::min(min_main,std::norm(s.at(k)));
        worst_common=std::max(worst_common,std::max(std::abs(s.at(low)-nominal),std::abs(s.at(high)-nominal)));
        double spill=0;
        for (const auto& [q,c]:s)
            if(hz(q)<hz(lower)||hz(q)>hz(upper)) spill+=std::norm(c);
        worst_spill=std::max(worst_spill,spill);
        for (int i=0;i<(int)durations.size();++i)
            for (int pilot:{low,high})
                max_leak[i]=std::max(max_leak[i],leakage(s,pilot,durations[i]/.032)/std::abs(s.at(pilot)));
    }
    std::cout<<label<<" pilot_hz "<<hz(low)<<" "<<hz(high)
        <<" beta "<<beta<<" nominal_pilot "<<std::abs(nominal)
        <<" common_complex_error_max "<<worst_common<<" min_main_power "<<min_main
        <<" max_ideal_passband_excluded_power "<<worst_spill<<" coefficient_tail_analytic_bound 1.1e-19\n";
    std::cout<<"leakage_relative_triangle_bound";
    for(auto x:max_leak) std::cout<<" "<<x;
    std::cout<<" for aperture_ms 31 26 17\n";
    std::cout<<"positive_null_tap_delay_ms "<<dl*1e3<<" "<<dh*1e3<<" "<<(dl+dh)*1e3
        <<" pilot_gains "<<std::abs(transfer(hz(low),null_path))<<" "<<std::abs(transfer(hz(high),null_path))<<" legal_gains";
    for(int k=first;k<first+4;++k) std::cout<<" "<<std::abs(transfer(hz(k),null_path));
    std::cout<<"\n";
    assert(waveform_error<1e-11&&null_pilot_adc<1e-11&&legal_null_adc>.25);
    std::cout<<"continuous_time_native_sampling_agreement "<<waveform_error
        <<" direct_null_max_pilot_amplitude "<<null_pilot_adc
        <<" direct_null_min_label_amplitude "<<legal_null_adc<<"\n";
    assert(split_pilot_adc<1e-11&&split_label_adc>.25);
    std::cout<<"weaker_echo_null_max_delay_ms "<<1000*(dl+dh+split_low+split_high)
        <<" strongest_echo_relative_to_direct "<<std::max(gl,gh)
        <<" max_sampled_pilot_amp "<<split_pilot_adc<<" min_sampled_label_amp "<<split_label_adc<<"\n";
    const std::vector<Tap> two{{0,.55},{.001,.45}};
    for(const auto* channel:{&direct,&two,&null_path}) for(auto duration:durations) {
        double modified=1.,base=1.,flipped=1.;
        double data_absolute=1.,base_absolute=1.,flipped_absolute=1.;
        for(int k=0;k<4;++k) for(int j=k+1;j<4;++j) {
            modified=std::min(modified,inner_angle(spectra[k],spectra[j],duration,hz(lower),hz(upper),*channel,&data_absolute));
            base=std::min(base,inner_angle({{first+k,C(1,0)}},{{first+j,C(1,0)}},
                                          duration,hz(lower),hz(upper),*channel,&base_absolute));
        }
        for(int k=0;k<4;++k)for(int j=0;j<4;++j)
            flipped=std::min(flipped,inner_angle(spectra[k],terminal[j],duration,hz(lower),hz(upper),*channel,&flipped_absolute));
        std::cout<<"channel_taps "<<channel->size()<<" aperture_ms "<<duration*1000
            <<" min_unknown_level_label_subspace_separation "<<modified<<" plain "<<base<<" beta_flipped_marker "<<flipped
            <<" absolute_data "<<data_absolute<<" absolute_plain "<<base_absolute
            <<" absolute_beta_flipped "<<flipped_absolute<<"\n";
    }
}

int main() {
    std::cout<<std::setprecision(11);
    run("voice_band",46,10,85);
    run("acoustic_window",126,64,239);
}
