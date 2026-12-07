#pragma once
#include "datapump/fast/profile.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>
namespace datapump::fast::detail::dense_cable_apsk {
// The annuli and the bit assignment are part of the on-wire profile.
inline constexpr unsigned bits=24;
inline constexpr unsigned order=cable_apsk_order;
// 17,450 Hz of occupied bandwidth at .02 RRC rolloff, rounded down
// to the canonical 2^-20 baud grid.
inline constexpr double symbol_rate=0x1.0b4f5f5f40000p+14;
using Complex=std::complex<double>;
constexpr double pi=std::numbers::pi;
constexpr double twopi=2*pi;
constexpr double infinity=std::numeric_limits<double>::infinity();

inline unsigned gray(unsigned n) {return n^(n>>1);}
inline unsigned inverse_gray(unsigned n) {
    for(unsigned shift=1;shift<32;shift*=2)n^=n>>shift;
    return n;
}
inline std::array<int,2> opposite_neighbors(int index,int run) {
    const int upper=run+2*run*((index+run)/(2*run));
    return {upper-2*run-1,upper};
}
struct Annulus {
    unsigned start,count,symbol_bits,angle_bits;
    double outer,normalizer;
    std::vector<double> radii;
};
struct Distances {
    std::array<std::array<double,2>,bits> bit;
    double nearest=infinity;
    unsigned label=0;
    Distances() {for(auto& column:bit)column.fill(infinity);}
};

// Equal-probability points. Successive annuli own disjoint binary prefixes;
// local radial and cyclic angular coordinates each carry reflected Gray bits.
// The fixed radial quantile follows a truncated complex Gaussian.
class Polar {
public:
    Polar(unsigned width,double shape) : width_(width),order_(1u<<width),
        shape_(shape),disc_span_(-std::expm1(-shape)) {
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
            auto& annulus=annuli_.emplace_back(Annulus{start,group_count,symbol_bits,angle_bits,outer,static_cast<double>(order_)/(1u<<angle_bits),{}});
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
            group.outer*=scale_;
            for(auto& r:group.radii)r*=scale_;
        }
    }
    unsigned width() const noexcept {return width_;}
    Complex point(unsigned label) const {
        if(label>=order_)throw std::out_of_range("Fast cable APSK label is outside the constellation");
        const auto& group=*std::upper_bound(annuli_.begin(),annuli_.end(),label,
            [](unsigned label,const Annulus& g){return label<g.start+g.count;});
        const auto local=label-group.start;
        const auto angles=1u<<group.angle_bits;
        const auto angular=inverse_gray(local&(angles-1));
        const auto amplitude=inverse_gray(local>>group.angle_bits);
        return std::polar(group.radii[amplitude],twopi*angular/angles);
    }
    // A 2048-bit interval ends with 8 unknown and 16 filled bits.
    // Use only already known angular bits. Independent radius checks
    // prevent an annulus mistake from selecting the angle geometry.
    std::optional<double> filled_symbol_phase(Complex point,unsigned mask,double sigma) const {
        constexpr unsigned known_bits=16;
        if(width_!=24)return {};
        const auto r=std::abs(point);
        const auto it=std::lower_bound(annuli_.begin(),annuli_.end(),r,
            [](const Annulus& a,double v){return a.outer<v;});
        if(it==annuli_.end())return {};
        const auto& g=*it;
        const auto inner=it==annuli_.begin()?0.:(it-1)->outer;
        if(g.angle_bits>known_bits||r<inner+5.*sigma||r>g.outer-5.*sigma||r<.2)return {};
        const unsigned known_mask=(1u<<known_bits)-1u;
        const unsigned local=(1u<<g.symbol_bits)-1u;
        if(((mask^g.start)&(known_mask&~local))!=0)return {};
        const unsigned angles=1u<<g.angle_bits;
        const unsigned known_radius=std::min(g.symbol_bits-g.angle_bits,known_bits-g.angle_bits);
        const unsigned range=1u<<known_radius;
        const unsigned known_radius_gray=(mask>>g.angle_bits)&(range-1);
        const auto radial=nearest_radial(g,r);
        const auto block=static_cast<int>(radial/range);
        auto distance=infinity;
        for(int alternative=std::max(0,block-1);alternative<=block+1;++alternative) {
            const auto index=inverse_gray((gray(static_cast<unsigned>(alternative))<<known_radius)|known_radius_gray);
            if(index<g.radii.size())distance=std::min(distance,std::abs(r-g.radii[index]));
        }
        if(distance>4.*sigma)return {};
        const auto theta=twopi*inverse_gray(mask&(angles-1))/angles;
        return std::remainder(std::arg(point)-theta,twopi);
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
        phase_score(annuli_[nearest],r,phase,radial_variance,tangential_variance,result);
        for(std::size_t g=0;g<annuli_.size();++g) {
            if(g==nearest)continue;
            const auto& a=annuli_[g];
            const auto gap=std::max({a.radii.front()-r,r-a.radii.back(),0.});
            if(gap*gap<=radial_variance*(result.nearest+24.))
                phase_score(a,r,phase,radial_variance,tangential_variance,result);
        }
        return result;
    }
private:
    void phase_score(const Annulus& g,double r,double phase,double radial_variance,double tangential_variance,
                     Distances& out) const {
        const int angle_count=1<<g.angle_bits;
        const double expected=phase*angle_count;
        const int angular_index=static_cast<int>(std::round(expected));
        const int angle=angular_index&(angle_count-1);
        const auto radial=nearest_radial(g,r);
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
        for(unsigned b=0;b<width_;++b) {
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
                const auto boundaries=opposite_neighbors(static_cast<int>(radial),1<<(b-g.angle_bits));
                for(const auto k:boundaries) {
                    if(k>=0&&k<static_cast<int>(g.radii.size()))
                        alternate=std::min(alternate,base_angle+radius_cost(k));
                }
            }
            out.bit[b][value^1]=std::min(out.bit[b][value^1],alternate);
        }
    }
    double radius(double q) const {
        return std::sqrt(-std::log1p(-disc_span_*q)/shape_);
    }
    double cdf(double r) const {
        const double x=std::clamp(r,0.,1.);
        return std::expm1(-shape_*x*x)/-disc_span_;
    }
    const unsigned width_,order_;
    const double shape_,disc_span_;
    double scale_=1.;
    std::vector<Annulus> annuli_;
};


inline const Polar& constellation(unsigned count,CableApskShape shape) {
    if(count==(1u<<13)&&shape==CableApskShape::t10) {
        static const Polar table(13,1.0);
        return table;
    }
    if(count==(1u<<16)&&shape==CableApskShape::t16) {
        static const Polar table(16,1.6);
        return table;
    }
    if(count==(1u<<18)&&shape==CableApskShape::t16) {
        static const Polar table(18,1.6);
        return table;
    }
    if(count==(1u<<19)&&shape==CableApskShape::t16) {
        static const Polar table(19,1.6);
        return table;
    }
    if(count==order&&shape==CableApskShape::t23) {
        static const Polar table(bits,2.3);
        return table;
    }
    throw std::invalid_argument("Invalid dense cable APSK geometry");
}

inline unsigned demap(const Polar& polar,Complex point,std::span<double> values,double variance,double bridge=0.) {
    if(values.size()!=polar.width()||!std::isfinite(point.real())||!std::isfinite(point.imag()))
        throw std::invalid_argument("Invalid dense cable APSK soft decision");
    const auto scale=std::max(1e-9,variance);
    // The current pilot bridge changes tangential variance only.
    const auto distances=polar.phase_decode(point,scale,scale+2.*std::norm(point)*bridge);
    for(unsigned bit=0;bit<values.size();++bit)
        values[bit]=scale*(distances.bit[values.size()-1-bit][0]-distances.bit[values.size()-1-bit][1]);
    return distances.label;
}
} // namespace datapump::fast::detail::dense_cable_apsk
