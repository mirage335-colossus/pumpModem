// Theoretical bit-metric comparison of equally probable 20-/22-bit APSK and QAM.
// Build with: c++ -O3 -std=c++20 fast_cable_apsk_bit_metric.cpp -o cable_apsk_bound
// Run cable_apsk_bound [samples-per-condition=120000] [seed=33701].
// This is an independent symbol channel and clipped unit-scale max-log metric,
// with AWGN and optional modeled Wiener-bridge phase/gain marginal errors.
// It contains no modem, PCM channel, source codec, or finite-code prediction.
// See fast_cable_apsk_bit_metric.md and https://arxiv.org/abs/1709.10393.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Complex=std::complex<double>;
constexpr double pi=std::numbers::pi;
constexpr double twopi=2*pi;
constexpr double log_two=std::numbers::ln2;
constexpr unsigned max_bits=22;
constexpr double infinity=std::numeric_limits<double>::infinity();

unsigned gray(unsigned n) {return n^(n>>1);}
unsigned inverse_gray(unsigned n) {
    for(unsigned shift=1;shift<32;shift*=2)n^=n>>shift;
    return n;
}
std::array<int,2> opposite_neighbors(int index,int run) {
    const int upper=run+2*run*((index+run)/(2*run));
    return {upper-2*run-1,upper};
}
double loss(double x) {
    return std::max(0.,x)+std::log1p(std::exp(-std::abs(x)));
}

struct Annulus {
    unsigned start,count,symbol_bits,angle_bits,radial_bits;
    double inner,outer,normalizer;
    std::vector<double> radii;
};
struct Distances {
    std::array<std::array<double,2>,max_bits> bit;
    double nearest=infinity;
    unsigned label=0,groups=0;
    Distances() {for(auto& column:bit)column.fill(infinity);}
};

// Equal-probability points. Successive annuli own disjoint binary prefixes;
// local radial and cyclic angular coordinates each carry reflected Gray bits.
// The radial quantile is uniform-disc at t=0 or a truncated complex Gaussian.
class Polar {
public:
    Polar(unsigned bits,double shape):bits_(bits),shape_(shape),order_(1u<<bits),
        disc_span_(-std::expm1(-shape_)) {
        double energy=0.;
        for(unsigned start=0,remaining=order_;remaining;) {
            const unsigned group_count=std::min(remaining,std::max(16u,start));
            const unsigned symbol_bits=std::countr_zero(group_count);
            const double inner=radius(static_cast<double>(start)/order_);
            const double outer=radius(static_cast<double>(start+group_count)/order_);
            const double center=radius((static_cast<double>(start)+.5*group_count)/order_);
            const double angular=std::sqrt(twopi*center*group_count/(outer-inner));
            const unsigned angle_bits=static_cast<unsigned>(std::clamp(std::lround(std::log2(angular)),2L,
                static_cast<long>(symbol_bits)));
            const unsigned radial_bits=symbol_bits-angle_bits;
            const unsigned rings=1u<<radial_bits;
            auto& annulus=annuli_.emplace_back(Annulus{start,group_count,symbol_bits,angle_bits,radial_bits,
                inner,outer,static_cast<double>(order_)/(1u<<angle_bits),{}});
            for(unsigned k=0;k<rings;++k) {
                const double q=(start+(k+.5)*(1u<<angle_bits))/order_;
                const double r=radius(q);
                annulus.radii.push_back(r);
                energy+=(1u<<angle_bits)*r*r;
            }
            start+=group_count;
            remaining-=group_count;
        }
        scale_=std::sqrt(order_/energy);
        for(auto& group:annuli_) {
            group.inner*=scale_;
            group.outer*=scale_;
            for(auto& r:group.radii)r*=scale_;
        }
    }
    double peak() const {return annuli_.back().radii.back();}
    Complex point(unsigned label) const {
        const auto& group=*std::upper_bound(annuli_.begin(),annuli_.end(),label,
            [](unsigned label,const Annulus& g){return label<g.start+g.count;});
        const auto local=label-group.start;
        const auto angles=1u<<group.angle_bits;
        const auto angular=inverse_gray(local&(angles-1));
        const auto amplitude=inverse_gray(local>>group.angle_bits);
        return std::polar(group.radii[amplitude],twopi*angular/angles);
    }
    unsigned nearest_radial(const Annulus& g,double target) const {
        const auto max_index=static_cast<unsigned>(g.radii.size()-1);
        const double index=g.normalizer*(cdf(target/scale_)-static_cast<double>(g.start)/order_)-.5;
        const auto a=static_cast<unsigned>(std::clamp(std::floor(index),0.,static_cast<double>(max_index)));
        const auto b=std::min(max_index,a+1);
        return std::abs(g.radii[a]-target)<std::abs(g.radii[b]-target)?a:b;
    }
    Distances decode(Complex input,double variance) const {
        Distances result;
        const double r=std::abs(input);
        const double phase=std::arg(input)/twopi;
        const auto it=std::lower_bound(annuli_.begin(),annuli_.end(),r,
            [](const Annulus& a,double v){return a.outer<v;});
        const auto nearest=std::min<std::size_t>(it-annuli_.begin(),annuli_.size()-1);
        score(annuli_[nearest],r,phase,variance,result);
        for(std::size_t g=0;g<annuli_.size();++g) {
            if(g==nearest)continue;
            const auto& a=annuli_[g];
            const auto gap=std::max({a.radii.front()-r,r-a.radii.back(),0.});
            if(gap*gap<=result.nearest+24.*variance)score(a,r,phase,variance,result);
        }
        return result;
    }
private:
    double radius(double q) const {
        return std::sqrt(shape_==0?q:-std::log1p(-disc_span_*q)/shape_);
    }
    double cdf(double r) const {
        const double x=std::clamp(r,0.,1.);
        return shape_==0?x*x:std::expm1(-shape_*x*x)/-disc_span_;
    }
    void score(const Annulus& g,double r,double phase,double variance,Distances& out) const {
        ++out.groups;
        const int angle_count=1<<g.angle_bits;
        const double expected=phase*angle_count;
        const int angular_index=static_cast<int>(std::round(expected));
        const int angular_index_mod=angular_index&(angle_count-1);
        const auto selected_angle=gray(static_cast<unsigned>(angular_index_mod));
        const auto geometry=[&](int direction) {
            const double delta=std::remainder(expected-direction,static_cast<double>(angle_count))*twopi/angle_count;
            return std::pair{r*std::cos(delta),std::pow(r*std::sin(delta),2)};
        };
        const auto [projection,offset]=geometry(angular_index);
        const auto radial_index=nearest_radial(g,projection);
        const auto chosen=gray(radial_index)<<g.angle_bits|selected_angle;
        const auto point_cost=[&](int level,double target,double angular_loss) {
            const auto dx=g.radii[level]-target;
            return dx*dx+angular_loss;
        };
        const auto near=point_cost(radial_index,projection,offset);
        const auto label=chosen|g.start;
        if(near<out.nearest) {out.nearest=near;out.label=label;}
        const auto cap=out.nearest+24.*variance;
        for(unsigned b=0;b<bits_;++b) {
            const unsigned value=(label>>b)&1;
            out.bit[b][value]=std::min(out.bit[b][value],near);
            if(b>=g.symbol_bits)continue; // A fixed prefix has no opposite labels in this annulus.
            double opposite=infinity;
            if(b<g.angle_bits) {
                const auto run=1<<b;
                auto boundaries=opposite_neighbors(angular_index_mod,run);
                if(2*run==angle_count) {
                    // The high angle Gray bit has a wrap-around boundary at zero.
                    boundaries=angular_index_mod<run?std::array{angle_count-1,run}:
                        std::array{run-1,0};
                }
                const auto wrapped=[&](int direction) {
                    return std::abs(std::remainder(expected-direction,static_cast<double>(angle_count)));
                };
                const auto other=wrapped(boundaries[0])<=wrapped(boundaries[1])?boundaries[0]:boundaries[1];
                const double phase_arc=wrapped(other)*twopi/angle_count;
                // For r_j>0, 4*r*r_j*sin²(delta/2) is a lower bound on distance².
                // 4*sin²(delta/2)>= 4*delta²/pi² on [0,pi].
                if(4.*r*g.radii.front()*phase_arc*phase_arc/(pi*pi)<=cap) {
                    const auto [target,delta]=geometry(other);
                    opposite=point_cost(nearest_radial(g,target),target,delta);
                }
            } else {
                const auto boundaries=opposite_neighbors(static_cast<int>(radial_index),1<<(b-g.angle_bits));
                for(const auto k:boundaries) {
                    if(k>=0&&k<static_cast<int>(g.radii.size()))
                        opposite=std::min(opposite,point_cost(k,projection,offset));
                }
            }
            out.bit[b][value^1]=std::min(out.bit[b][value^1],opposite);
        }
    }
    unsigned bits_;
    double shape_;
    unsigned order_;
    double disc_span_,scale_=1.;
    std::vector<Annulus> annuli_;
};

Complex qam_point(unsigned bits,unsigned label) {
    const unsigned side=1u<<(bits/2);
    const double scale=std::sqrt(2.*(side*side-1)/3.);
    const auto x=inverse_gray(label>>bits/2);
    const auto y=inverse_gray(label&(side-1));
    return {(2.*x+1.-side)/scale,(2.*y+1.-side)/scale};
}
unsigned qam_metrics(unsigned bits,Complex observed,std::span<double> metrics) {
    const unsigned axis_bits=bits/2;
    const int side=1<<axis_bits;
    const double scale=std::sqrt(2.*(side*side-1)/3.);
    unsigned label=0;
    for(unsigned axis=0;axis<2;++axis) {
        const auto value=axis==0?observed.imag():observed.real();
        const double coordinate=(value*scale+side-1)*.5;
        const int nearest=std::clamp(static_cast<int>(std::round(coordinate)),0,side-1);
        const unsigned selected=gray(static_cast<unsigned>(nearest));
        const auto distance=[&](int index) {
            const double delta=value-(2.*index+1.-side)/scale;
            return delta*delta;
        };
        const double nearest_distance=distance(nearest);
        for(unsigned bit=0;bit<axis_bits;++bit) {
            double opposite=infinity;
            for(const auto index:opposite_neighbors(nearest,1<<bit)) {
                if(index>=0&&index<side)opposite=std::min(opposite,distance(index));
            }
            metrics[axis*axis_bits+bit]=(selected&(1u<<bit))?
                opposite-nearest_distance:nearest_distance-opposite;
        }
        label|=selected<<(axis*axis_bits);
    }
    return label;
}

struct NoiseSample {unsigned label; double real,imag,phase,gain;};

std::vector<NoiseSample> seeded_noise(unsigned count,unsigned bits,unsigned seed) {
    std::mt19937 generator(seed);
    std::normal_distribution<double> normal;
    std::uniform_real_distribution<double> uniform;
    std::vector<NoiseSample> noise;
    noise.reserve(count);
    for(unsigned tick=0;tick<count;++tick) {
        const auto label=static_cast<unsigned>(generator())&((1u<<bits)-1);
        const double t=uniform(generator);
        // Bridge with endpoints 22.45 ms apart, 0.5 deg/sqrt(s).
        const auto phase=std::sqrt(.022445845*t*(1.-t))*(.5*pi/180.)*normal(generator);
        noise.push_back({label,normal(generator),normal(generator),phase,.00015*normal(generator)});
    }
    return noise;
}

void experiment(unsigned bits,std::span<const NoiseSample> sample,const Polar* polar,double shape,
                double snr,bool impairment,bool fixed_peak) {
    const unsigned side=1u<<(bits/2);
    const double qam_peak=std::sqrt(3.*(side-1)/(side+1));
    const double peak=polar?polar->peak():qam_peak;
    const double amplitude=fixed_peak?qam_peak/peak:1.;
    const double rms_noise=std::pow(10.,-.05*snr);
    const double apparent_variance=rms_noise*rms_noise/(amplitude*amplitude)+
        (impairment?std::pow(.5*pi/180.,2)*.022445845/6.+.00015*.00015:0.);
    double binary_loss=0.,second=0.,error_energy=0.,signal_energy=0.;
    unsigned symbol_errors=0,bit_errors=0,group_count=0;
    for(const auto& s:sample) {
        const Complex point=polar?polar->point(s.label):qam_point(bits,s.label);
        const Complex noise=Complex{s.real,s.imag}*(rms_noise/(std::sqrt(2.)*amplitude));
        const Complex received=impairment?(1.+s.gain)*point*std::polar(1.,s.phase)+noise:point+noise;
        error_energy+=std::norm(received-point);
        signal_energy+=std::norm(point);
        std::array<double,max_bits> metrics;
        unsigned decoded;
        if(polar) {
            const auto result=polar->decode(received,apparent_variance);
            group_count+=result.groups;
            decoded=result.label;
            for(unsigned b=0;b<bits;++b)metrics[b]=result.bit[b][0]-result.bit[b][1];
        } else {
            decoded=qam_metrics(bits,received,std::span(metrics).first(bits));
        }
        symbol_errors+=decoded!=s.label;
        bit_errors+=std::popcount(decoded^s.label);
        double current=0.;
        for(unsigned b=0;b<bits;++b) {
            if(std::isnan(metrics[b]))throw std::runtime_error("missing compatible candidates");
            const double directed=(s.label&(1u<<b))?-metrics[b]:metrics[b];
            current+=loss(std::clamp(directed/apparent_variance,-24.,24.))/log_two;
        }
        binary_loss+=current;
        second+=current*current;
    }
    const double n=static_cast<double>(sample.size());
    const double info=bits-binary_loss/n;
    const double error=std::sqrt((second/n-std::pow(binary_loss/n,2))/n);
    std::cout<<bits<<'\t'<<(polar?"APSK":"QAM")<<'\t'<<shape<<'\t'<<snr<<'\t'<<impairment<<'\t'
             <<fixed_peak<<'\t'<<10.*std::log10(peak*peak)<<'\t'<<10.*std::log10(signal_energy/error_energy)<<'\t'
             <<info<<'\t'<<error<<'\t'<<symbol_errors/n<<'\t'<<bit_errors/(n*bits)<<'\t'
             <<group_count/n<<'\n';
}

void verify_small() {
    constexpr unsigned bits=8;
    constexpr unsigned order=1u<<bits;
    constexpr double variance=.00083;
    std::mt19937 generator(4553109);
    std::normal_distribution<double> normal;
    for(double shape:{0.,1.,1.6,2.3}) {
        const Polar polar(bits,shape);
        for(unsigned iteration=0;iteration<4000;++iteration) {
            const Complex observed{normal(generator),normal(generator)};
            Distances brute;
            for(unsigned label=0;label<order;++label) {
                const auto d=std::norm(polar.point(label)-observed);
                if(d<brute.nearest) {brute.nearest=d;brute.label=label;}
                for(unsigned bit=0;bit<bits;++bit) {
                    auto& best=brute.bit[bit][(label>>bit)&1];
                    best=std::min(best,d);
                }
            }
            const auto fast=polar.decode(observed,variance);
            if(brute.label!=fast.label)throw std::runtime_error("APSK nearest mismatch");
            for(unsigned bit=0;bit<bits;++bit) {
                const double truth=std::clamp((brute.bit[bit][0]-brute.bit[bit][1])/variance,-24.,24.);
                const double got=std::clamp((fast.bit[bit][0]-fast.bit[bit][1])/variance,-24.,24.);
                if(std::abs(truth-got)>1e-9)throw std::runtime_error("APSK metric mismatch");
            }
        }
    }
}

} // namespace

int main(int argc,char** argv) {
    const unsigned samples=argc>1?std::stoul(argv[1]):120000;
    const unsigned seed=argc>2?std::stoul(argv[2]):33701;
    if(samples==0 || samples>2500000)throw std::invalid_argument("sample count must be 1..2500000");
    verify_small();
    std::cout<<"bits\tgeometry\tgaussian_truncation\tawgn_db\tphase_gain_model\tfixed_symbol_peak"
        "\tsymbol_papr_db\tactual_ser_db\tbit_metric_rate\tstandard_error\tsymbol_error_rate"
        "\tbit_error_rate\tannuli_scored\n"<<std::setprecision(8);
    for(const unsigned bits:{20u,22u}) {
        const auto noise=seeded_noise(samples,bits,seed);
        for(const double snr:{62.,65.,67.,70.})for(const bool impairments:{false,true}) {
            experiment(bits,noise,nullptr,0.,snr,impairments,false);
            for(const double shape:{0.,1.,1.6,2.3}) {
                const Polar polar(bits,shape);
                for(const bool fixed_peak:{false,true}) {
                    experiment(bits,noise,&polar,shape,snr,impairments,fixed_peak);
                }
            }
        }
    }
}
