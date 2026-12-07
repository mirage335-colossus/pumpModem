// Theoretical bit-metric screen for equal-label cable constellations.
// The crest calculation uses the production pulse table. The symbol model
// below does not run the modem or model finite-code decoding reliability.
#include "fast/single_carrier_waveform.hpp"
#include <fstream>
#include <cstdint>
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
#include <string_view>
#include <vector>

namespace {
using Complex=std::complex<double>;
constexpr double pi=std::numbers::pi;
constexpr double twopi=2*pi;
constexpr double log_two=std::numbers::ln2;
constexpr unsigned max_bits=26;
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
    Polar(unsigned bits,double shape,double angular_ratio,bool stagger=false):
        bits_(bits),shape_(shape),order_(1u<<bits),stagger_(stagger),
        disc_span_(-std::expm1(-shape_)) {
        double energy=0.;
        for(unsigned start=0,remaining=order_;remaining;) {
            const unsigned group_count=std::min(remaining,std::max(16u,start));
            const unsigned symbol_bits=std::countr_zero(group_count);
            const double inner=radius(static_cast<double>(start)/order_);
            const double outer=radius(static_cast<double>(start+group_count)/order_);
            const double center=radius((static_cast<double>(start)+.5*group_count)/order_);
            const double angular=std::sqrt(angular_ratio*twopi*center*group_count/(outer-inner));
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
    Complex point(unsigned label) const {
        const auto& group=*std::upper_bound(annuli_.begin(),annuli_.end(),label,
            [](unsigned label,const Annulus& g){return label<g.start+g.count;});
        const auto local=label-group.start;
        const auto angles=1u<<group.angle_bits;
        const auto angular=inverse_gray(local&(angles-1));
        const auto amplitude=inverse_gray(local>>group.angle_bits);
        return std::polar(group.radii[amplitude],twopi*(angular+(stagger_?.5*(amplitude&1):0.))/angles);
    }
    unsigned nearest_radial(const Annulus& g,double target) const {
        const auto max_index=static_cast<unsigned>(g.radii.size()-1);
        const double index=g.normalizer*(cdf(target/scale_)-static_cast<double>(g.start)/order_)-.5;
        const auto a=static_cast<unsigned>(std::clamp(std::floor(index),0.,static_cast<double>(max_index)));
        const auto b=std::min(max_index,a+1);
        return std::abs(g.radii[a]-target)<std::abs(g.radii[b]-target)?a:b;
    }
    // Under the local radial/tangential likelihood the two Gray axes are
    // exactly separable in normalized polar coordinates. The likelihood
    // approximation uses the observed radius for both variances and arc.
    Distances phase_decode(Complex input,double radial_variance,double tangential_variance) const {
        Distances result;
        const double r=std::abs(input);
        const double phase=std::arg(input)/twopi;
        const auto it=std::lower_bound(annuli_.begin(),annuli_.end(),r,
            [](const Annulus& a,double v){return a.outer<v;});
        const auto nearest=std::min<std::size_t>(it-annuli_.begin(),annuli_.size()-1);
        score_phase_group(annuli_[nearest],r,phase,radial_variance,tangential_variance,result);
        for(std::size_t g=0;g<annuli_.size();++g) {
            if(g==nearest)continue;
            const auto& a=annuli_[g];
            const auto gap=std::max({a.radii.front()-r,r-a.radii.back(),0.});
            if(gap*gap<=radial_variance*(result.nearest+24.))
                score_phase_group(a,r,phase,radial_variance,tangential_variance,result);
        }
        return result;
    }
private:
    void score_phase_group(const Annulus& g,double r,double phase,double radial_variance,
                           double tangential_variance,Distances& out) const {
        phase_score(g,r,phase,radial_variance,tangential_variance,0,out);
        if(stagger_&&g.radii.size()>1)
            phase_score(g,r,phase,radial_variance,tangential_variance,1,out);
    }
    unsigned nearest_phase_radial(const Annulus& g,double r,unsigned stride,unsigned parity) const {
        if(stride==1)return nearest_radial(g,r);
        const auto max_index=static_cast<unsigned>((g.radii.size()-1-parity)/stride);
        const double index=g.normalizer*(cdf(r/scale_)-static_cast<double>(g.start)/order_)-.5;
        const auto first=static_cast<unsigned>(std::clamp(
            std::floor((index-parity)/stride),0.,static_cast<double>(max_index)));
        const auto second=std::min(max_index,first+1);
        const auto a=stride*first+parity,b=stride*second+parity;
        return std::abs(g.radii[a]-r)<std::abs(g.radii[b]-r)?a:b;
    }
    void phase_score(const Annulus& g,double r,double phase,double radial_variance,double tangential_variance,
                     unsigned parity,Distances& out) const {
        ++out.groups;
        const int angle_count=1<<g.angle_bits;
        const double expected=phase*angle_count-.5*parity;
        const int angular_index=static_cast<int>(std::round(expected));
        const int angle=angular_index&(angle_count-1);
        const unsigned stride=stagger_&&g.radii.size()>1?2:1;
        const auto radial=nearest_phase_radial(g,r,stride,parity);
        const auto label=g.start|(gray(radial)<<g.angle_bits)|gray(static_cast<unsigned>(angle));
        const double phase_scale=std::pow(twopi*r/angle_count,2)/tangential_variance;
        const auto angle_cost=[&](int direction) {
            const double delta=std::remainder(expected-direction,static_cast<double>(angle_count));
            return delta*delta*phase_scale;
        };
        const auto radius_cost=[&](int level) {
            const auto delta=g.radii[level]-r;
            return delta*delta/radial_variance;
        };
        const double base_angle=angle_cost(angular_index),base_radius=radius_cost(radial);
        const double near=base_angle+base_radius;
        if(near<out.nearest){out.nearest=near;out.label=label;}
        for(unsigned b=0;b<bits_;++b) {
            const unsigned value=(label>>b)&1;
            out.bit[b][value]=std::min(out.bit[b][value],near);
            if(b>=g.symbol_bits)continue;
            double alternate=infinity;
            if(b<g.angle_bits) {
                const int run=1<<b;
                auto boundaries=opposite_neighbors(angle,run);
                if(2*run==angle_count)boundaries=angle<run?std::array{angle_count-1,run}:std::array{run-1,0};
                alternate=base_radius+std::min(angle_cost(boundaries[0]),angle_cost(boundaries[1]));
            } else {
                const auto radial_bit=b-g.angle_bits;
                // In a parity subsequence, Gray(2*k+p) >> 1 == Gray(k).
                // Its low bit is the parity of k xor p, a run of length one.
                const auto run=1<<(stride==2&&radial_bit?radial_bit-1:radial_bit);
                const auto boundaries=opposite_neighbors(static_cast<int>(radial/stride),run);
                for(const auto k:boundaries) {
                    const auto index=static_cast<int>(stride)*k+static_cast<int>(parity);
                    if(index>=0&&index<static_cast<int>(g.radii.size()))
                        alternate=std::min(alternate,base_angle+radius_cost(index));
                }
            }
            out.bit[b][value^1]=std::min(out.bit[b][value^1],alternate);
        }
    }
    double radius(double q) const {
        return std::sqrt(shape_==0?q:-std::log1p(-disc_span_*q)/shape_);
    }
    double cdf(double r) const {
        const double x=std::clamp(r,0.,1.);
        return shape_==0?x*x:std::expm1(-shape_*x*x)/-disc_span_;
    }
    unsigned bits_;
    double shape_;
    unsigned order_;
    bool stagger_;
    double disc_span_,scale_=1.;
    std::vector<Annulus> annuli_;
};

double qam_scale(unsigned real_side,unsigned imag_side) {
    return std::sqrt((double(real_side)*real_side+double(imag_side)*imag_side-2.)/3.);
}
Complex qam_point(unsigned bits,unsigned label) {
    const unsigned imag_bits=bits/2;
    const unsigned imag_side=1u<<imag_bits,real_side=1u<<(bits-imag_bits);
    const double scale=qam_scale(real_side,imag_side);
    const auto x=inverse_gray(label>>imag_bits);
    const auto y=inverse_gray(label&(imag_side-1));
    return {(2.*x+1.-real_side)/scale,(2.*y+1.-imag_side)/scale};
}
unsigned qam_metrics(unsigned bits,Complex observed,std::span<double> metrics) {
    const unsigned imag_bits=bits/2,real_bits=bits-imag_bits;
    const double scale=qam_scale(1u<<real_bits,1u<<imag_bits);
    unsigned label=0;
    for(unsigned axis=0;axis<2;++axis) {
        const auto value=axis==0?observed.imag():observed.real();
        const auto axis_bits=axis==0?imag_bits:real_bits;
        const auto offset=axis==0?0u:imag_bits;
        const int side=1<<axis_bits;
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
            metrics[offset+bit]=(selected&(1u<<bit))?
                opposite-nearest_distance:nearest_distance-opposite;
        }
        label|=selected<<offset;
    }
    return label;
}

constexpr unsigned num_bins=12;
unsigned bin(double radius) {return std::min<unsigned>(num_bins-1,static_cast<unsigned>(std::max(radius,0.)*8));}
struct Residual {
    double power;
    Complex error;
};
struct VarianceModel {
    double radial_floor=0.,tangent_floor=0.,gain=0.,phase=0.;
    double mean_r=0.,mean_t=0.;
    std::array<std::vector<Complex>,num_bins> by_radius;
    std::array<double,num_bins> empirical_r{},empirical_t{};
    double radial(double p) const {return radial_floor+gain*p;}
    double tangent(double p) const {return tangent_floor+phase*p;}
};
VarianceModel captured_model(const char* path) {
    std::ifstream input(path,std::ios::binary);
    if(!input)throw std::runtime_error("unable to read paired IQ capture");
    std::vector<Residual> residuals;
    std::array<float,4> pair{};
    while(input.read(reinterpret_cast<char*>(pair.data()),sizeof pair)) {
        const Complex sent{pair[0],pair[1]},received{pair[2],pair[3]};
        const auto amplitude=std::abs(sent);
        const auto error=(received-sent)*std::conj(sent)/std::max(1e-18,amplitude);
        residuals.push_back({amplitude*amplitude,error});
    }
    if(residuals.size()<24000)throw std::runtime_error("capture is incomplete");
    VarianceModel model;
    double sum=0.,sum2=0.,r1=0.,t1=0.,r2=0.,t2=0.;
    // Fit on alternating complete 376-symbol pilot groups. Replay the
    // other groups in the empirical negative and positive controls.
    unsigned train=0;
    for(unsigned k=0;k<residuals.size();++k) {
        const auto& s=residuals[k];
        const auto radial=std::pow(s.error.real(),2);
        const auto tangent=std::pow(s.error.imag(),2);
        if((k/376)%2) {
            const auto b=bin(std::sqrt(s.power));
            model.by_radius[b].push_back(s.error);
            model.empirical_r[b]+=radial;
            model.empirical_t[b]+=tangent;
        } else {
            ++train;
            sum+=s.power;
            sum2+=s.power*s.power;
            r1+=radial;
            r2+=s.power*radial;
            t1+=tangent;
            t2+=s.power*tangent;
        }
    }
    model.mean_r=r1/train;
    model.mean_t=t1/train;
    const double weighted_variance=sum2-sum*sum/train;
    model.gain=std::max(0.,(r2-r1*sum/train)/weighted_variance);
    model.phase=std::max(0.,(t2-t1*sum/train)/weighted_variance);
    model.radial_floor=std::max(model.mean_r-model.gain*sum/train,model.mean_r*.05);
    model.tangent_floor=std::max(model.mean_t-model.phase*sum/train,model.mean_t*.05);
    for(unsigned b=0;b<num_bins;++b) {
        if(model.by_radius[b].size()<10)throw std::runtime_error("missing amplitude support in the retained capture");
        model.empirical_r[b]/=model.by_radius[b].size();
        model.empirical_t[b]/=model.by_radius[b].size();
    }
    std::cerr<<"fit_samples="<<train<<" radial_floor="<<model.radial_floor<<" gain_var="<<model.gain
        <<" tangent_floor="<<model.tangent_floor<<" phase_var="<<model.phase<<" radial_mean="<<model.mean_r
        <<" tangent_mean="<<model.mean_t<<'\n';
    for(unsigned b=0;b<num_bins;++b)
        std::cerr<<"holdout_bin="<<b<<" count="<<model.by_radius[b].size()<<" radial="<<model.empirical_r[b]<<" tangent="<<model.empirical_t[b]<<'\n';
    return model;
}

struct Fixture {
    unsigned label,empirical_offset;
    double r_noise,t_noise,phase,gain;
};
std::vector<Fixture> fixtures(unsigned bits,unsigned count,unsigned seed) {
    std::mt19937 generator(seed);
    std::normal_distribution<double> normal;
    std::uniform_real_distribution<double> uniform;
    std::vector<Fixture> samples;
    const unsigned mask=(1u<<bits)-1;
    for(unsigned k=0;k<count;++k) {
        const auto label=static_cast<unsigned>(generator())&mask;
        const auto offset=static_cast<unsigned>(generator());
        const double fraction=uniform(generator);
        const double phase=std::sqrt(.022445845*fraction*(1.-fraction))*(.5*pi/180.)*normal(generator);
        samples.push_back({label,offset,normal(generator),normal(generator),phase,.00015*normal(generator)});
    }
    return samples;
}

enum class Trial { empirical, bridge };
void simulate(unsigned bits,double shape,double ratio,const Polar* polar,const VarianceModel& fit,
              std::span<const Fixture> samples,Trial trial,double reference_snr,double crest_adjust_db) {
    double signal=0.,error=0.,sum=0.,sum2=0.;
    double hard=0.,groups=0.;
    const double gain=std::pow(10.,crest_adjust_db/20.);
    const double background=.5*std::pow(10.,-reference_snr/10.)*gain*gain;
    constexpr double phase_std_per_root_second=.5*pi/180.;
    constexpr double bridge_variance=phase_std_per_root_second*phase_std_per_root_second*.022445845/6.;
    constexpr double gain_variance=.00015*.00015;
    for(const auto& in:samples) {
        const auto sent=polar?polar->point(in.label):qam_point(bits,in.label);
        const auto r=std::abs(sent);
        const double p=r*r;
        const auto unit=sent/std::max(r,1e-12);
        const auto b=bin(r);
        Complex noise;
        double variance;
        if(trial==Trial::empirical) {
            const auto& pool=fit.by_radius[b];
            noise=pool[in.empirical_offset%pool.size()]*gain;
            variance=(fit.mean_r+fit.mean_t)*gain*gain;
        } else {
            noise=std::sqrt(background)*Complex{in.r_noise,in.t_noise}+r*Complex{in.gain,in.phase};
            variance=2.*background+bridge_variance+gain_variance;
        }
        const auto observed=sent+unit*noise;
        const auto p_obs=std::norm(observed);
        signal+=p;
        error+=std::norm(noise);
        const double ov_rad=trial==Trial::bridge?2.*(background+p_obs*gain_variance):2.*fit.radial(p_obs)*gain*gain;
        const double ov_tan=trial==Trial::bridge?2.*(background+p_obs*bridge_variance):2.*fit.tangent(p_obs)*gain*gain;
        unsigned got;
        std::array<double,max_bits> llr{};
        if(polar) {
            const auto decoded=polar->phase_decode(observed,ov_rad,ov_tan);
            got=decoded.label;
            groups+=decoded.groups;
            for(unsigned b=0;b<bits;++b)
                llr[b]=decoded.bit[b][0]-decoded.bit[b][1];
        } else {
            got=qam_metrics(bits,observed,std::span(llr).first(bits));
            for(unsigned b=0;b<bits;++b)llr[b]/=variance;
        }
        hard+=std::popcount(got^in.label);
        double penalty=0.;
        for(unsigned b=0;b<bits;++b) {
            if(std::isnan(llr[b]))throw std::runtime_error("soft metric missing either compatible candidate");
            const double directed=(in.label&(1u<<b))?-llr[b]:llr[b];
            penalty+=loss(std::clamp(directed,-24.,24.))/log_two;
        }
        sum+=penalty;
        sum2+=penalty*penalty;
    }
    const double n=samples.size(),entropy=sum/n;
    const auto rate=bits-entropy;
    const double se=std::sqrt((sum2/n-entropy*entropy)/n);
    const char* label=trial==Trial::empirical?"physical-residual":"phase-bridge";
    std::cout<<bits<<'\t'<<(polar?"APSK":"QAM")<<'\t'<<shape<<'\t'<<ratio<<'\t'<<label<<'\t'<<reference_snr<<'\t'
        <<(polar!=nullptr)<<'\t'<<crest_adjust_db<<'\t'<<10.*std::log10(signal/error)<<'\t'<<rate<<'\t'<<se<<'\t'
        <<hard/(n*bits)<<'\t'<<groups/n<<'\n';
}

double crest(unsigned bits,const Polar* polar,std::span<const Fixture> symbols,unsigned pcm_rate) {
    constexpr double carrier=9075., symbol_rate=17107.8431372549, radius=320.;
    const datapump::fast::detail::RrcPulseTable pulse(.02,radius);
    std::vector<Complex> points;
    for(const auto& s:symbols)points.push_back(polar?polar->point(s.label):qam_point(bits,s.label));
    const auto first=static_cast<unsigned>(std::ceil(radius*pcm_rate/symbol_rate));
    const auto last=static_cast<unsigned>((symbols.size()-radius-1)*pcm_rate/symbol_rate);
    double power=0.;
    std::vector<double> samples;
    for(unsigned k=first;k<=last;++k) {
        const double time=k*symbol_rate/pcm_rate;
        Complex x=0.;
        for(unsigned p=static_cast<unsigned>(std::ceil(time-radius));p<=time+radius;++p)
            x+=pulse(time-p)*points[p];
        const double pcm=std::abs((x*std::polar(1.,twopi*carrier*k/pcm_rate)).real());
        samples.push_back(pcm);
        power+=pcm*pcm;
    }
    const auto splitting=samples.begin()+static_cast<std::ptrdiff_t>(.9999*samples.size());
    std::nth_element(samples.begin(),splitting,samples.end());
    return 20.*std::log10(*splitting/std::sqrt(power/samples.size()));
}

void verify_phase_demapper() {
    constexpr unsigned bits=8;
    const auto draws=fixtures(bits,1100,12941);
    for(bool stagger:{false,true})for(double shape:{0.,1.6,2.3}) {
        const Polar polar(bits,shape,1.,stagger);
        for(const auto& d:draws) {
            const auto sent=polar.point(d.label);
            const auto observed=sent+std::complex{d.r_noise,d.t_noise}*.065;
            const double r=std::abs(observed), phi=std::arg(observed);
            constexpr double vr=.0065,vt=.0095;
            Distances brute;
            for(unsigned label=0;label<(1u<<bits);++label) {
                const auto point=polar.point(label);
                const double dr=r-std::abs(point);
                const double dt=r*std::remainder(std::arg(point)-phi,twopi);
                const double cost=dr*dr/vr+dt*dt/vt;
                if(cost<brute.nearest) {brute.nearest=cost;brute.label=label;}
                for(unsigned bit=0;bit<bits;++bit) {
                    auto& metric=brute.bit[bit][(label>>bit)&1];
                    metric=std::min(metric,cost);
                }
            }
            const auto actual=polar.phase_decode(observed,vr,vt);
            if(actual.label!=brute.label)throw std::logic_error("polar nearest disagrees with finite enumeration");
            for(unsigned bit=0;bit<bits;++bit) {
                const auto clip=[bit](const Distances& d) {
                    return std::clamp(d.bit[bit][0]-d.bit[bit][1],-24.,24.);
                };
                if(std::abs(clip(actual)-clip(brute))>1e-10)
                    throw std::logic_error("polar LLR disagrees with finite enumeration");
            }
        }
    }
}
} // namespace


int main(int argc, char** argv) {
    if(argc==2&&std::string_view(argv[1])=="verify") {
        verify_phase_demapper();
        return 0;
    }
    if(argc!=5)throw std::invalid_argument(
        "usage: screen PAIRED-IQ TRIALS SEED {crest|odd-crest|staggered-crest|rate|odd|staggered|rate-60|odd-60}");
    const unsigned count=std::stoul(argv[2]);
    const unsigned seed=std::stoul(argv[3]);
    const std::string_view mode=argv[4];
    const bool cable_sixty=mode=="rate-60"||mode=="odd-60";
    if(mode!="crest"&&mode!="odd-crest"&&mode!="staggered-crest"&&
       mode!="rate"&&mode!="odd"&&mode!="staggered"&&!cable_sixty)
        throw std::invalid_argument("unrecognized screen mode");
    if(!count||count>2500000)throw std::invalid_argument("draw count outside 1..2500000");
    const auto fit=captured_model(argv[1]);
    struct CableDesign { const char* name; unsigned low, high, baseline; double snr; };
    const std::array cases{
        CableDesign{"40",12,16,12,35.93}, CableDesign{"50",14,20,16,45.36},
        CableDesign{"baseline",18,22,18,53.73}, CableDesign{"tested",22,26,22,70.6}};
    const std::array odd_cases{
        CableDesign{"40",13,15,12,35.93}, CableDesign{"50",15,19,16,45.36},
        CableDesign{"baseline",19,21,18,53.73}, CableDesign{"tested",23,25,22,70.6}};
    const bool odd=mode=="odd-crest"||mode=="odd"||mode=="odd-60";
    const bool staggered=mode=="staggered"||mode=="staggered-crest";
    constexpr std::array shapes{0.,1.,1.6,2.3,3.2};
    if(mode=="crest"||mode=="odd-crest"||mode=="staggered-crest") {
        if(count<1000)throw std::invalid_argument("crest analysis requires at least 1000 symbols");
        std::cout<<"bits\tgaussian_truncation\tsample_rate\tcrest_db\n"<<std::setprecision(8);
        for(unsigned bits=12+odd;bits<=26;bits+=2) {
            const auto stream=fixtures(bits,count,seed);
            for(unsigned rate:{44100u,48000u}) {
                std::cout<<bits<<"\t-1\t"<<rate<<'\t'<<crest(bits,nullptr,stream,rate)<<'\n';
                for(double shape:shapes) {
                    const Polar polar(bits,shape,1.,staggered);
                    std::cout<<bits<<'\t'<<shape<<'\t'<<rate<<'\t'<<crest(bits,&polar,stream,rate)<<'\n';
                }
            }
        }
        return 0;
    }
    std::array<std::array<std::array<double,2>,6>,15> crest_table{};
    std::string line;
    std::getline(std::cin,line);
    unsigned bits,rate;
    double shape,value;
    while(std::cin>>bits>>shape>>rate>>value) {
        const auto shape_it=std::find(shapes.begin(),shapes.end(),shape);
        if(bits<12||bits>26||(rate!=44100&&rate!=48000)||(shape_it==shapes.end()&&shape!=-1.)||
           !std::isfinite(value)||!(value>0.))throw std::invalid_argument("invalid crest table record");
        const auto shape_index=shape==-1.?0:1+(shape_it-shapes.begin());
        crest_table[bits-12][shape_index][rate==44100?0:1]=value;
    }
    const auto crest_diff=[&](unsigned bits,unsigned baseline,size_t shape) {
        const auto& trial=crest_table[bits-12][shape];
        const auto& reference=crest_table[baseline-12][0];
        if(!trial[0]||!trial[1]||!reference[0]||!reference[1])
            throw std::invalid_argument("missing crest table record");
        return std::max(trial[0]-reference[0],trial[1]-reference[1]);
    };
    std::cout<<"design\tbits\tgeometry\tshape\tangular_ratio\tchannel\treference_snr_db\tphase_aware\tcrest_cost_db\tactual_ser_db"
        "\tBMD_bits\tstandard_error\tBER\tannuli\n"<<std::setprecision(8);
    const auto evaluate=[&](const CableDesign& target) {
        for(unsigned bits=target.low;bits<=target.high;bits+=2) {
            const auto stream=fixtures(bits,count,seed);
            const auto trial=target.baseline<22?Trial::bridge:Trial::empirical;
            std::cout<<target.name<<'\t';
            simulate(bits,0.,0.,nullptr,fit,stream,trial,target.snr,crest_diff(bits,target.baseline,0));
            for(size_t shape=0;shape<shapes.size();++shape) {
                const Polar polar(bits,shapes[shape],1.,staggered);
                std::cout<<target.name<<'\t';
                simulate(bits,shapes[shape],1.,&polar,fit,stream,trial,target.snr,crest_diff(bits,target.baseline,shape+1));
            }
        }
    };
    if(cable_sixty) {
        // The 60 dB declaration includes 4 dB of ambient reserve and
        // a 54 dB equivalent residual in the existing 17.45 kHz geometry.
        const auto snr=-10.*std::log10(std::pow(10.,-5.6)+std::pow(10.,-5.4));
        evaluate(CableDesign{"60",odd?17u:16u,odd?21u:22u,18,snr});
    } else {
        for(const auto& target:odd?odd_cases:cases)evaluate(target);
    }
}
