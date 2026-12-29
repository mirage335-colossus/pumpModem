#pragma once

// Offline waveform experiment. One fixed public time slot supplies the index.
// Search the whole 17-character information field for a single codeword.
// No frame address, flag, length or checksum enters the detector.
#include "datapump/tunnel/symbols.hpp"
#include "datapump/types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace packet_symbol {
struct Hit {unsigned value; float score; float ratio;};
struct Evidence {
    float winner=0,runner_up=0;
    bool pilot=false,ambiguous=false,line=false;
};

class Bank {
    using Complex=std::complex<float>;
    static constexpr unsigned bit=datapump::tunnel::samples_per_bit;
    static constexpr unsigned width=8*bit, count=14;
    static constexpr unsigned prefix=3*width-bit, extent=prefix+count*width;
    static constexpr unsigned step=8; // Search phase every 1/5 bit, use every input sample.
    static_assert(bit%step==0);
    using Pair=std::array<Complex,2>;
    struct Piece {unsigned tone; Complex weight;};
    struct Basis {
        std::array<Piece,23> training;
        std::array<Piece,8*count> legacy;
        std::array<std::array<Piece,8>,2> body;
        std::array<Complex,count> rotation;
    };
    std::array<Basis,2> basis_{};
    std::vector<std::array<unsigned char,count>> codes_;

    // A repeated long-hold character has strong spectral lines. A lone
    // sinusoid can therefore win even by a large margin. Fit its recurrence
    // x[n-L]+x[n+L] = 2 cos(omega L) x[n] over the winning window. At L=10
    // the two Bell 202 tones have very different recurrence coefficients.
    static bool stationary(std::span<const float> x) {
        constexpr unsigned lag=bit/4;
        double xx=0,xy=0,yy=0;
        for(unsigned i=lag;i+lag<x.size();++i) {
            const double a=x[i],b=double(x[i-lag])+x[i+lag];
            xx+=a*a;xy+=a*b;yy+=b*b;
        }
        return xx<=1e-16||yy-xy*xy/xx<.08*xx;
    }

    // Characters return to the incoming line state. Within a character,
    // each bit's projection must preserve its continuous Bell 202 phase.
    static Complex append(std::span<Piece> out,unsigned char c,bool mark,Complex phase) {
        const auto shape=datapump::tunnel::character_baseband(c,mark);
        const auto first=8-out.size();
        for(unsigned i=0;i<8;++i) {
            if(!((c>>i)&1))mark=!mark;
            if(i>=first)out[i-first]={unsigned(mark),std::conj(phase*shape[i*bit])};
        }
        return phase*shape.back()*shape.back()*std::conj(shape[width-2]);
    }

public:
    explicit Bank(const std::vector<datapump::Bytes>& fields) {
        if(fields.empty()||fields.size()>256)throw std::invalid_argument("packet alphabet size");
        const auto binary=datapump::tunnel::binary_alphabet();
        for(const auto& field:fields) {
            if(field.size()!=17||field[0]!='{'||field[1]!='{'||field[2]!='D')
                throw std::invalid_argument("packet symbol header");
            auto& word=codes_.emplace_back();
            unsigned parity=0;
            for(unsigned j=0;j<count;++j) {
                const auto c=field[3+j];
                if(c!=binary[0]&&c!=binary[1])throw std::invalid_argument("packet symbol character");
                const unsigned one=c==binary[1];
                word[j]=static_cast<unsigned char>(2*parity+one);
                parity^=one;
            }
        }
        for(unsigned state=0;state<2;++state) {
            auto& b=basis_[state];
            // Skip the first bit of the initial brace and any preceding
            // stuffing. The unknown residual phase is common to the burst.
            auto phase=append(std::span(b.training).first(7),'{',state,1.f);
            phase=append(std::span(b.training).subspan(7,8),'{',state,phase);
            phase=append(std::span(b.training).last(8),'D',state,phase);
            const auto sync=datapump::tunnel::payload_sync(25,true);
            auto pilot_phase=phase;
            for(unsigned j=0;j<count;++j)
                pilot_phase=append(std::span(b.legacy).subspan(8*j,8),sync[3+j],state,pilot_phase);
            const auto advance=append(b.body[0],binary[0],state,1.f);
            const auto other=append(b.body[1],binary[1],state,1.f);
            if(std::abs(advance+other)>.0001f)throw std::logic_error("packet phase parity");
            for(auto& z:b.rotation) {z=std::conj(phase); phase*=advance;}
        }
    }

    std::optional<Hit> detect(std::span<const float> pcm,double tone_shift_hz=0,
                              float minimum_score=.0075f,Evidence* audit=nullptr) const {
        using namespace datapump::tunnel;
        if(pcm.size()<extent||pcm.size()>2*sample_rate||!(std::abs(tone_shift_hz)<=60)||
           !(minimum_score>0&&minimum_score<=1))return {};
        std::vector<double> energy(pcm.size()+1);
        for(std::size_t i=0;i<pcm.size();++i) {
            if(!std::isfinite(pcm[i])||std::abs(pcm[i])>1e6f)return {};
            energy[i+1]=energy[i]+double(pcm[i])*pcm[i];
        }
        // The first bit of '{' leaves the line alone. Reuse both possible
        // one-bit complex products across every timing, polarity and word.
        static const auto tones=std::array{character_baseband('{',false),character_baseband('{',true)};
        // One locally selected post-FM tone correction. Rotate across the
        // full capture so adjacent character phases stay comparable.
        std::vector<Complex> mixed(pcm.size());
        for(std::size_t i=0;i<pcm.size();++i)
            mixed[i]=tone_shift_hz==0?Complex(pcm[i],0):pcm[i]*std::polar(1.f,
                float(-2*std::numbers::pi*tone_shift_hz*i/sample_rate));
        std::vector<Pair> atoms(1+(pcm.size()-bit)/step);
        for(std::size_t i=0;i<atoms.size();++i)for(unsigned k=0;k<bit;++k) {
            const auto sample=mixed[i*step+k];
            for(unsigned tone=0;tone<2;++tone)atoms[i][tone]+=sample*std::conj(tones[tone][k]);
        }
        const auto project=[&](std::size_t at,const auto& pieces) {
            Complex z{};
            for(auto p:pieces) {z+=atoms[at][p.tone]*p.weight;at+=bit/step;}
            return z;
        };
        // Let the established 25x pilot compete, including when only its
        // first 17 characters survived. A dominant legacy cue is an erasure.
        std::vector<float> scores(codes_.size()+1);
        std::vector<std::size_t> starts(codes_.size());
        for(const auto& b:basis_) {
            std::vector<Pair> letters(1+(pcm.size()-width)/step);
            for(std::size_t i=0;i<letters.size();++i)for(unsigned k=0;k<2;++k)
                letters[i][k]=project(i,b.body[k]);
            for(std::size_t i=0;i*step+extent<=pcm.size();++i) {
                const auto power=energy[i*step+extent]-energy[i*step];
                if(power<1e-16)continue;
                const float scale=float(2./(power*extent));
                const auto head=project(i,b.training);
                scores.back()=std::max(scores.back(),scale*std::norm(head+project(i+prefix/step,b.legacy)));
                // The two long-hold characters advance phase by opposite
                // signs. Combine signed complex products before squaring.
                std::array<std::array<Complex,4>,count> rows;
                for(unsigned j=0;j<count;++j)for(unsigned k=0;k<2;++k) {
                    rows[j][k]=letters[i+(prefix+j*width)/step][k]*b.rotation[j];
                    rows[j][2+k]=-rows[j][k];
                }
                for(unsigned value=0;value<codes_.size();++value) {
                    auto z=head;
                    for(unsigned j=0;j<count;++j)z+=rows[j][codes_[value][j]];
                    const auto score=scale*std::norm(z);
                    if(score>scores[value]) {scores[value]=score;starts[value]=i*step;}
                }
            }
        }
        const auto best=std::max_element(scores.begin(),scores.end());
        const auto value=unsigned(best-scores.begin());
        const float score=*best;
        *best=0;
        const float second=*std::max_element(scores.begin(),scores.end());
        const float ratio=score/std::max(1e-12f,second);
        if(audit)*audit={score,second,value==codes_.size(),ratio<1.10f,false};
        if(value==codes_.size()||score<minimum_score||ratio<1.10f)return {};
        if(stationary(pcm.subspan(starts[value],extent))) {
            if(audit)audit->line=true;
            return {};
        }
        return Hit{value,score,ratio};
    }
};
} // namespace packet_symbol
