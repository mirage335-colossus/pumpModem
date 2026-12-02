// Analyze native tone-center FFT observations in a fixed two-bin model.
// The raw input is a diagnostic export, not a second audio receiver.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

namespace {
using Complex=std::complex<double>;
using TonePair=std::array<Complex,2>;
struct Observation {std::uint64_t tick; TonePair tones;};

// The ideal noncoherent binary receiver has bit error probability
// .5 exp(-Es/(2N0)). Evaluate the production strong bank's held counts
// under independent equal-strength lane decisions, with perfect timing.
double held_marker_probability(double es_over_n0) {
    const auto p=.5*std::exp(-es_over_n0/2.);
    std::array<double,17> per_cell{std::pow(1.-p,32)};
    for(unsigned k=1;k<per_cell.size();++k)
        per_cell[k]=per_cell[k-1]*(33.-k)/k*p/(1.-p);
    using Counts=std::array<std::array<double,7>,17>;
    Counts mass{};
    mass[0][0]=1.;
    for(unsigned cell=0;cell<6;++cell) {
        Counts next{};
        for(unsigned total=0;total<mass.size();++total)
            for(unsigned good=0;good<=cell;++good)
                for(unsigned k=0;total+k<mass.size();++k)
                    next[total+k][good+(k<=4)]+=mass[total][good]*per_cell[k];
        mass=next;
    }
    double pass=0.;
    for(const auto& total:mass)pass+=total[5]+total[6];
    return pass;
}

double ideal_background_log_e(double amplitude) {
    // For two iid unit complex normal projections, R=max(|Y0|,|Y1|)
    // has survival 2 exp(-R^2)-exp(-2 R^2). The observation contributes
    // a^2-2aR-(R-a)_+^2 after maximizing the signal likelihood.
    const auto root_pi=std::sqrt(std::numbers::pi);
    const auto mean_peak=root_pi*.5*(2.-1./std::numbers::sqrt2);
    const auto tail_integral=[&](double k) {
        const auto tail=std::erfc(amplitude*std::sqrt(k));
        return std::exp(-k*amplitude*amplitude)/(2.*k)-amplitude*root_pi*tail/(2.*std::sqrt(k));
    };
    return amplitude*amplitude-2.*amplitude*mean_peak-4.*tail_integral(1.)+2.*tail_integral(2.);
}

struct Covariance {
    double lo=0.,hi=0.;
    Complex cross{};
    double det() const {return lo*hi-std::norm(cross);}
    Covariance scaled(double factor) const {return {lo*factor,hi*factor,cross*factor};}
};

Covariance fit(const std::vector<Observation>& prefix) {
    Covariance sum{};
    for(const auto& [tick,tones]:prefix) {
        sum.lo+=std::norm(tones[0]);
        sum.hi+=std::norm(tones[1]);
        sum.cross+=tones[0]*std::conj(tones[1]);
    }
    return sum.scaled(1./prefix.size());
}

struct Density {
    double normalization, inv_lo, inv_hi;
    Complex inv_cross;
    explicit Density(Covariance covariance):
        normalization(std::log(std::numbers::pi*std::numbers::pi*covariance.det())),
        inv_lo(covariance.hi/covariance.det()),inv_hi(covariance.lo/covariance.det()),
        inv_cross(-covariance.cross/covariance.det()) {}

    double log_density(const TonePair& y,std::array<double,2> amplitude_floor) const {
        const auto lo=inv_lo*y[0]+inv_cross*y[1];
        const auto hi=std::conj(inv_cross)*y[0]+inv_hi*y[1];
        const auto background=std::real(std::conj(y[0])*lo+std::conj(y[1])*hi);
        if(amplitude_floor[0]==0.&&amplitude_floor[1]==0.)return -normalization-background;
        // Exact supremum over one active tone, arbitrary phase and gain
        // above its floor. This is a conservative envelope for arbitrary
        // unknown labels in the represented two-bin channel family.
        const auto residual=[&](double magnitude,double precision,double floor) {
            const auto projection=magnitude/precision;
            const auto deficit=std::max(0.,floor-projection);
            return background+precision*(deficit*deficit-projection*projection);
        };
        return -normalization-std::min(residual(std::abs(lo),inv_lo,amplitude_floor[0]),
            residual(std::abs(hi),inv_hi,amplitude_floor[1]));
    }
};
} // namespace

int main(int argc,char** argv) {
    if(argc!=2) {
        std::cerr<<"usage: fast_bank_likelihood_observations native-tone-projections.tsv\n";
        return 2;
    }
    // Declare a fixed lane and sample span before reading either stratum.
    constexpr unsigned lane_index=15;
    constexpr unsigned aperture_samples=1536, minimum_held=6*48000/aperture_samples;
    constexpr unsigned reference_count=8;
    std::ifstream file(argv[1]);
    std::vector<Observation> prefix, held;
    std::string stage;
    std::uint64_t tick;
    unsigned lane;
    double lo_re,lo_im,hi_re,hi_im;
    while(file>>stage>>tick>>lane>>lo_re>>lo_im>>hi_re>>hi_im) {
        if(lane!=lane_index)continue;
        auto& out=stage=="startup"?prefix:held;
        if(stage!="startup"&&stage!="held")return 2;
        out.push_back({tick,{{{lo_re,lo_im},{hi_re,hi_im}}}});
    }
    if(!file.eof()||prefix.size()<reference_count||held.size()<minimum_held) {
        std::cout<<"decision=pending reason=incomplete_support lane="<<lane_index
                 <<" startup="<<prefix.size()<<" held="<<held.size()<<'\n';
        return 0;
    }
    prefix.erase(prefix.begin(),prefix.end()-reference_count);
    held.resize(minimum_held);
    for(std::size_t i=0;i<held.size();++i) {
        if((!i&&held[i].tick<prefix.back().tick+aperture_samples)||
           (i&&held[i].tick!=held[i-1].tick+aperture_samples)) {
            std::cout<<"decision=pending reason=invalid_support\n";
            return 0;
        }
    }
    const auto noise=fit(prefix);
    if(!(noise.det()>0.)||!std::isfinite(noise.det())) {
        std::cout<<"decision=pending reason=singular_background_covariance\n";
        return 0;
    }
    double low=0.,high=20.;
    for(unsigned i=0;i<40;++i) {
        const auto middle=(low+high)/2.;
        if(held_marker_probability(middle)>=.9)high=middle;
        else low=middle;
    }
    const Density background(noise);
    double log_g=0.,log_b=-std::numeric_limits<double>::infinity(), log_b_at_fitted_noise=0.;
    for(const auto& row:held)log_g+=background.log_density(row.tones,{});
    for(double noise_scale:{.5,1.,2.}) {
        const auto cov=noise.scaled(noise_scale);
        const Density candidate(cov);
        const std::array amplitude_floor{std::sqrt(high*cov.lo),std::sqrt(high*cov.hi)};
        double log_likelihood=0.;
        for(const auto& row:held)log_likelihood+=candidate.log_density(row.tones,amplitude_floor);
        log_b=std::max(log_b,log_likelihood);
        if(noise_scale==1.)log_b_at_fitted_noise=log_likelihood;
    }
    const auto log_e=log_g-log_b;
    std::cout<<std::setprecision(8)<<"lane="<<lane_index<<" startup="<<prefix.size()
        <<" held="<<held.size()<<" support_samples="<<held.size()*aperture_samples
        <<" rho="<<std::abs(noise.cross)/std::sqrt(noise.lo*noise.hi)
        <<" background_mean_mahalanobis="<<-log_g/held.size()-background.normalization
        <<" ideal_marker_pass="<<held_marker_probability(high)<<" es_over_n0="<<high
        <<" ideal_background_mean_log_e="<<ideal_background_log_e(std::sqrt(high))
        <<" log_e="<<log_e<<" log_threshold="<<std::log(20.)
        <<" log_e_one_covariance="<<log_g-log_b_at_fitted_noise
        <<" fixed_family="<<(log_e>=std::log(20.)?"excluded":"pending")
        <<" receiver_coverage=pending\n";
}
