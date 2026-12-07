// Theoretical bit-metric rate for 18-, 20- and 22-bit uniform Gray QAM.
// The assumptions are ideal timing, independent complex AWGN, and normalized
// symbol power. The calculation uses max-log LLRs clipped as in Fast's dense
// single-carrier demapper. The unit-scale bit-metric bound does not predict
// finite-block LDPC success, a channel equalizer, or payload airtime.
// Build with C++20. The output columns are bits/symbol, Es/N0 in dB,
// bit-metric information per use, hard symbol error rate, and hard bit error rate.
// See Alvarado et al., https://arxiv.org/abs/1709.10393.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <vector>

struct PointCandidates {
    std::array<int,2> left;
    std::array<int,2> right;
};

double softplus(double x) {
    return std::max(0., x)+std::log1p(std::exp(-std::abs(x)));
}

struct BitMetricResult {
    double information;
    double symbol_errors;
    double bit_errors;
};

class GrayAxis {
public:
    explicit GrayAxis(int size):side(size),bits(std::countr_zero(static_cast<unsigned>(side))),
        gray(side),nearest(side) {
        for(int point=0;point<side;++point)gray[point]=point^(point>>1);
        for(int bit=0;bit<bits;++bit) {
            std::array<int,2> left{-side,-side};
            std::array<int,2> right{2*side,2*side};
            for(int point=0;point<side;++point) {
                left[(gray[point]>>bit)&1]=point;
                nearest[point][bit].left=left;
            }
            for(int point=side;point-->0;) {
                right[(gray[point]>>bit)&1]=point;
                nearest[point][bit].right=right;
            }
        }
    }
    BitMetricResult calculate(double snr_db) const {
        constexpr int density=32;
        const auto snr=std::pow(10.,snr_db/10.);
        const auto distance_scale=snr*6./(side*side-1.);
        const auto noise=std::sqrt(.5/distance_scale);
        double entropy=0, weighted_errors=0;
        for(int point=0;point<side;++point) {
            for(int tick=-density*7;tick<=density*7;++tick) {
                const auto z=static_cast<double>(tick)/density;
                const auto observed=point+z*noise;
                const auto closest=std::clamp(static_cast<int>(std::round(observed)),0,side-1);
                const auto weight=std::exp(-.5*z*z)/(density*std::sqrt(2.*std::numbers::pi)*side);
                weighted_errors+=weight*std::popcount(static_cast<unsigned>(gray[point]^gray[closest]));
                for(int bit=0;bit<bits;++bit) {
                    const auto sent=(gray[point]>>bit)&1;
                    const auto& candidates=nearest[closest][bit];
                    const auto min_distance=[&](int which) {
                        const auto below=observed-candidates.left[which];
                        const auto above=candidates.right[which]-observed;
                        if(candidates.left[which]<0)return above*above;
                        if(candidates.right[which]>=side)return below*below;
                        return std::min(below*below,above*above);
                    };
                    const auto log_ratio=distance_scale*(min_distance(sent)-min_distance(sent^1));
                    entropy+=weight*softplus(std::clamp(log_ratio,-24.,24.));
                }
            }
        }
        const auto axis_success=1.-(1.-1./side)*std::erfc(std::sqrt(1.5*snr/(side*side-1.)));
        return {2.*(bits-entropy/std::numbers::ln2),1.-axis_success*axis_success,weighted_errors/bits};
    }
    int bits_per_symbol() const noexcept {return 2*bits;}

private:
    int side,bits;
    std::vector<int> gray;
    std::vector<std::array<PointCandidates,11>> nearest;
};

int main() {
    std::cout<<"bits\tEsN0_dB\tbit_metric_rate\tsymbol_error_rate\tbit_error_rate\n"<<std::setprecision(8);
    for(int side:{512,1024,2048}) {
        const GrayAxis axis(side);
        for(double snr:{51.,54.,56.,58.,60.,62.,64.,64.67,65.,67.,69.}) {
            const auto result=axis.calculate(snr);
            std::cout<<axis.bits_per_symbol()<<'\t'<<snr<<'\t'<<result.information<<'\t'
                <<result.symbol_errors<<'\t'<<result.bit_errors<<'\n';
        }
    }
}
