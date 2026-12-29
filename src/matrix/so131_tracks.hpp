#pragma once

#include "so131_jumps.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace datapump::matrix::detail {

// The narrow IF scout puts the alphabet near centre. Across its residuals
// integrate each hold once along a small set of possible relaxation
// rates. Weak, fading tones need not produce a reliable frequency pick.
// The ordinary full-span windows and the bias-independent jump detector
// remain available when the scout cannot centre the grid.
class So131Tracks {
    static constexpr unsigned positions = 16, radius = 9, offsets = 7;
    static constexpr unsigned cells = positions+offsets-1, width = 2*cells + 2*radius + 1;
    static constexpr unsigned max_pairs = 9, max_tones = 512;
    static constexpr std::array slopes{0,1,-1,2,-2,4,-4,8,-8};
    // Eight signed 16-bit lanes fit in one 128-bit add. The last one
    // stays zero. The scalar C++ loop is also the portable fallback.
    using Lane = std::array<std::int16_t,8>;
    using Row = std::array<Lane,positions>;
    struct Hold {
        Lane contrast{};
        std::array<Lane,2> upper{};
        std::array<Row,2> evidence{};
    };
    using Spectrum = std::array<float,width>;
    using Phase = std::array<Sample,width>;
    const unsigned phases_, pairs_, stride_, units_, tones_;
    std::vector<Phase> previous_;
    std::vector<Spectrum> pairs_ring_;
    std::vector<Hold> history_;
    std::array<std::array<int,max_pairs>,slopes.size()> shift_{};

public:
    static constexpr unsigned centers = offsets;
    static bool eligible(const Profile& p,const Search& s) {
        return p.so131_narrow && So131Jumps::eligible(p,s) && p.position_count()==positions &&
            p.tone_count()<=max_tones && p.mfsk_looks>=5 && p.mfsk_looks<=max_pairs+1 &&
            p.tone_spacing_hz()==2*p.mfsk_frequency_bin_hz();
    }
    static std::uint64_t workspace(const Profile& p,const Search& s,std::uint64_t rows) {
        if (!eligible(p,s)) return 0;
        const auto phases = p.mfsk_base_look_samples()/p.mfsk_projection_step();
        return sizeof(So131Tracks) + rows*sizeof(Hold) +
            phases*(sizeof(Phase)+(p.mfsk_looks-1)*sizeof(Spectrum));
    }
    static double projection_work(const Profile& p) {
        // Compute the two nonlinear transforms per hold, never in
        // the address / clock loop. Charge eight additions per log/exp.
        return (double(cells)*slopes.size()*(p.mfsk_looks-1)+
            8.*(3*positions*offsets))/words;
    }

    So131Tracks(const Profile& p,std::size_t rows)
        : phases_(p.mfsk_base_look_samples()/p.mfsk_projection_step()), pairs_(p.mfsk_looks-1),
          stride_(p.tone_samples()),
          // Each log ratio is in (−3,2.78). Even a single symbol
          // accumulating all placements cannot overflow signed 16 bits.
          units_(32767/(3*p.tone_count())), tones_(p.tone_count()), previous_(phases_), pairs_ring_(pairs_*phases_), history_(rows) {
        // Symmetric offsets at pair midpoints. The largest 62.5 Hz-grid
        // slope spans 375 Hz from 20% to 80% of a ten-look tone.
        for (unsigned s=0; s<slopes.size(); ++s)
            for (unsigned j=0; j<pairs_; ++j)
                shift_[s][j]=int(std::lround(slopes[s]*(2.*j/(pairs_-1)-1.)));
    }
    void reset() {
        std::ranges::fill(previous_,Phase{});
        std::ranges::fill(pairs_ring_,Spectrum{});
        std::ranges::fill(history_,Hold{});
    }

    void observe(std::uint64_t next,std::uint64_t first_complete,std::span<const Sample> fft) {
        auto& prev=previous_[next%phases_];
        auto& pair=pairs_ring_[next%pairs_ring_.size()];
        Spectrum power{};
        for (unsigned i=0; i<width; ++i) {
            const auto bin=(i-positions-(offsets-1)-radius)&(fft.size()-1);
            const auto z=fft[bin];
            // Two consecutive disjoint looks. Odd half-bins change
            // sign at the join. Unit mean in white noise.
            power[i]=std::norm((bin&1) ? z-prev[i] : z+prev[i])/fft.size();
            prev[i]=z;
        }
        for (unsigned i=1; i+1<width; ++i)
            pair[i]=.3f*(power[i-1]+power[i+1])+.4f*power[i];
        auto& out=history_[next%history_.size()];
        out={};
        if (next<first_complete || next<pairs_*phases_) return;
        using Powers = std::array<float,cells>;
        Powers peaks{};
        for (unsigned s=0; s<slopes.size(); ++s) {
            Powers sum{};
            for (unsigned j=0; j<pairs_; ++j) {
                const auto& slice=pairs_ring_[(next-(pairs_-1-j)*phases_)%pairs_ring_.size()];
                const auto base=radius+shift_[s][j];
                for (unsigned k=0; k<cells; ++k) sum[k]+=slice[base+2*k];
            }
            // Keep a flat response on steady tones. A sloping path
            // must justify its additional freedom in the same noise.
            for (unsigned k=0; k<cells; ++k)
                peaks[k]=std::max(peaks[k],sum[k]*(s ? .75f : 1.f));
        }
        // The seven overlapping alphabets share 22 physical cells.
        // Normalize each *after* the slope maximum. Under a fresh uniform
        // placement every ratio has conditional mean one before rounding
        // down. A 5% uniform component limits the effect of a dropout.
        for (unsigned c=0;c<offsets;++c) {
            float maximum=0, total=0;
            for (auto x:std::span(peaks).subspan(c,positions)) {
                maximum=std::max(maximum,x);
                total+=x;
            }
            if (!(total>0)) continue;
            out.contrast[c]=std::int16_t(1024*std::min(4.f,positions*maximum/total)+.5f);
            std::array<float,positions> weight;
            for (unsigned k=0;k<positions;++k)
                weight[k]=std::exp(.08f*(peaks[c+k]-maximum));
            for (unsigned level=0;level<2;++level) {
                float sum=0;
                for (auto& x:weight) {
                    if (level) x*=x;
                    sum+=x;
                }
                const auto scale=.95f*positions/sum;
                for (unsigned k=0;k<positions;++k) {
                    auto& v=out.evidence[level][k][c];
                    v=std::int16_t(std::floor(units_*std::log(.05f+scale*weight[k])));
                    out.upper[level][c]=std::max(out.upper[level][c],v);
                }
            }
        }
    }

    template<class Index>
    So131Jumps::Result score(const MfskCode& code,const Index& index,float cutoff) const {
        // Derive capture confidence in physical stripe order. Neither
        // word labels nor keyed position permutations enter this choice.
        const auto n=code.tones.size();
        if (!code.layout_width || n!=tones_ || n>max_tones || n%symbols) return {};
        std::array<const Hold*,max_tones> holds{};
        std::array<unsigned,max_tones> order;
        // Seven adjacent physical stripes, padded with neutral rows.
        // 7 * 4 * 1024 fits in one signed 16-bit lane.
        std::array<Lane,max_tones+6> contrast;
        std::fill_n(contrast.begin(),n+6,Lane{});
        for (unsigned j=0;j<n;++j) {
            const auto& t=code.tones[j];
            const auto at=t.offset/stride_/code.layout_width;
            if (at>=n || holds[at]) return {};
            order[at]=j;
            holds[at]=&history_[index(t)];
            contrast[at+3]=holds[at]->contrast;
        }
        std::array<Row,symbols> sums{};
        Lane upper{}, strength{};
        for (unsigned i=0;i<6;++i)
            for (unsigned c=0;c<8;++c) strength[c]+=contrast[i][c];
        for (unsigned j=0;j<n;++j) {
            const auto& tone=code.tones[order[j]];
            const auto& row=*holds[j];
            auto& group=sums[tone.symbol];
            for (unsigned c=0;c<8;++c) strength[c]+=contrast[j+6][c];
            for (unsigned c=0;c<offsets;++c) {
                // Nearest of three fixed temperatures, including zero.
                if (strength[c]<7*1024*(2.1f+1.f/6)) continue;
                const unsigned level=strength[c]>=7*1024*2.6f;
                upper[c]+=row.upper[level][c];
                for (unsigned i=0;i<positions;++i)
                    group[i][c]+=row.evidence[level][tone.position[i]][c];
            }
            for (unsigned c=0;c<8;++c) strength[c]-=contrast[j][c];
        }
        if (*std::ranges::max_element(upper)<=.5f*cutoff*cutoff*units_) return {};
        int best=0;
        unsigned winner=0;
        for (unsigned w=0;w<words;++w) {
            Lane value{};
            for (unsigned i=0;i<symbols;++i) {
                const auto& add=sums[i][code.labels[i][w]];
                for (unsigned c=0;c<value.size();++c) value[c]+=add[c];
            }
            const auto score=*std::ranges::max_element(value);
            if (score>best) { winner=w; best=score; }
        }
        return {winner,std::sqrt(2.f*best/units_),words*offsets};
    }
};

} // namespace datapump::matrix::detail
