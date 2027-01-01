#include "sonate_matched.hpp"

#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace datapump::tunnel::sonate {
namespace {
using Complex = std::complex<float>;
constexpr double tau = 2.0 * std::numbers::pi;
constexpr unsigned phases = 16;
constexpr unsigned characters = 22;
constexpr std::array<unsigned,5> boundary{10,32,53,75,96};
constexpr std::array<float,5> residual_hz{-8.0f,-4.0f,0.0f,4.0f,8.0f};
constexpr int deviation_hz = 1500;
static_assert(width==80&&skip==10&&training==790&&extent==7670);

struct LetterTemplate {
    std::array<std::array<Complex,width>,4> waveform{};
    std::array<Complex,4> end{};
};
struct LetterMatch {
    std::array<Complex,4> correlation{};
    std::array<Complex,4> end{};
    std::array<float,4> power{};
};

using Bell=std::array<Complex,320>;
using Letters=std::array<Bell,2>; // same sign, flipped sign

// Generate one Bell-phase template position shared by all four lanes.
LetterTemplate make_template(const Letters& positive,const std::optional<Letters>& negative,
                             const Bell& oscillator,
                             Complex initial) {
    LetterTemplate out;
    const float deviation_step = float(tau * deviation_hz / 48000.0);
    const auto integrate=[&](const Letters& letters,Complex phase,unsigned offset) {
        float theta[2]{};
        for(unsigned n=0;n<320;++n) {
            if((n&3u)==0) {
                out.waveform[offset][n/4]=std::polar(1.0f,-theta[0]);
                out.waveform[offset+1][n/4]=std::polar(1.0f,-theta[1]);
            }
            theta[0] += deviation_step*(phase*letters[0][n]*oscillator[n]).real();
            theta[1] += deviation_step*(phase*letters[1][n]*oscillator[n]).real();
        }
        out.end[offset]=std::polar(1.0f,-theta[0]);
        out.end[offset+1]=std::polar(1.0f,-theta[1]);
    };
    integrate(positive,initial,0);
    // On entering with sign 1 the Bell phase is inverted. Only a symmetric
    // map permits conjugating the positive-sign RF samples and their carries.
    if(negative)integrate(*negative,-initial,2);
    else for(unsigned t=0;t<2;++t) {
        for(unsigned i=0;i<width;++i) {
            out.waveform[t+2][i]=std::conj(out.waveform[t][i]);
        }
        out.end[t+2]=std::conj(out.end[t]);
    }
    return out;
}

LetterMatch correlate_character(std::span<const Complex,width> input,
                                const LetterTemplate& model) {
    LetterMatch out;
    out.end=model.end;
    for(unsigned t=0;t<4;++t) {
        for(unsigned k=0;k<width;++k)
            out.correlation[t]+=input[k]*model.waveform[t][k];
        out.power[t]=std::norm(out.correlation[t]);
    }
    return out;
}

// Pack an entering sign (bit 0) and up to four flips per fragment. The
// third fragment ends at the 11-character split, and only the last one
// differs between the 21- and 22-character lanes.
constexpr std::array<unsigned,7> cuts{0,4,8,11,15,19,characters};
constexpr unsigned groups=cuts.size()-1;
using LaneCodes=std::array<std::array<unsigned char,groups>,choices>;
using ByteCodes=std::array<LaneCodes,4>;

unsigned group_size(unsigned group,unsigned count) {
    return std::min(cuts[group+1],count)-cuts[group];
}

ByteCodes make_codes(unsigned pilot) {
    ByteCodes codes{};
    const auto alphabet=datapump::tunnel::binary_alphabet();
    for(unsigned value=0;value<choices;++value) {
        const std::array<unsigned,4> bytes{value,value,value,value};
        const auto field=rapid_field(pilot,bytes);
        for(unsigned lane=0;lane<4;++lane) {
            unsigned sign=0;
            for(unsigned g=0;g<groups;++g) {
                unsigned code=sign;
                const auto n=group_size(g,boundary[lane+1]-boundary[lane]);
                for(unsigned j=0;j<n;++j) {
                    const auto symbol=field[boundary[lane]+cuts[g]+j];
                    const unsigned bit=symbol==alphabet[1];
                    if(symbol!=alphabet[bit])throw std::logic_error("Invalid Rapid alphabet symbol");
                    code|=bit<<(j+1);
                    sign^=bit;
                }
                codes[lane][value][g]=static_cast<unsigned char>(code);
            }
        }
    }
    return codes;
}

using Grid=std::array<Complex,residual_hz.size()>;
struct Fragment {
    Grid correlation{};
    Complex end{1.f,0.f};
    float power{};
};

void score_lane(MatchedRanks& out,unsigned lane,const LaneCodes& codes,
                std::span<const LetterMatch> matches,
                const std::array<Grid,characters>& rotation,unsigned mirrors) {
    // Share the work within a fragment across all 256 byte hypotheses.
    // Only the RF carry is local. The Bell fit and residual rotation use
    // absolute character positions, including at nonzero fitted offsets.
    std::array<std::array<Fragment,32>,groups> fragments{};
    for(unsigned g=0;g<groups;++g) {
        const auto n=group_size(g,unsigned(matches.size()));
        for(unsigned index=0;index<(2u<<n);++index) {
            auto& p=fragments[g][index];
            unsigned sign=index&1;
            for(unsigned j=0;j<n;++j) {
                const unsigned c=cuts[g]+j;
                const unsigned bit=(index>>(j+1))&1;
                const unsigned t=2*sign+bit;
                const auto& letter=matches[c];
                p.power+=letter.power[t];
                const auto z=letter.correlation[t]*p.end;
                for(unsigned grid=0;grid<residual_hz.size();++grid)
                    p.correlation[grid]+=z*rotation[c][grid];
                p.end*=letter.end[t];
                sign^=bit;
            }
        }
    }

    for(unsigned mirror=0;mirror<mirrors;++mirror) {
        for(unsigned value=0;value<choices;++value) {
            const auto& code=codes[value];
            auto total=fragments[0][code[0]^mirror];
            Grid first_half{};
            for(unsigned g=1;g<groups;++g) {
                const auto& p=fragments[g][code[g]^mirror];
                total.power+=p.power;
                for(unsigned grid=0;grid<residual_hz.size();++grid)
                    total.correlation[grid]+=total.end*p.correlation[grid];
                total.end*=p.end;
                if(cuts[g+1]==11)first_half=total.correlation;
            }
            auto& independent=out.character[lane].hits[value].vote;
            independent=std::max(independent,total.power);
            auto& whole=out.lane[lane].hits[value].vote;
            auto& halves=out.half[lane].hits[value].vote;
            for(unsigned grid=0;grid<residual_hz.size();++grid) {
                const auto z=total.correlation[grid];
                whole=std::max(whole,std::norm(z));
                halves=std::max(halves,std::norm(first_half[grid])+std::norm(z-first_half[grid]));
            }
        }
    }
}

} // namespace

MatchedRanks match_rapid_if(std::span<const Complex> baseband,
                            unsigned pilot,float tone_hz) {
    const auto alphabet=datapump::tunnel::binary_alphabet();
    return match_rapid_if(baseband,pilot,tone_hz,{alphabet[0],alphabet[1],alphabet[1],alphabet[0]});
}

MatchedRanks match_rapid_if(std::span<const Complex> baseband,
                            unsigned pilot,float tone_hz,
                            const std::array<std::uint8_t,4>& map) {
    if(baseband.size()!=extent||pilot>=slots||!std::isfinite(tone_hz)||
       std::abs(tone_hz)>100.0f||
       std::ranges::any_of(baseband,[](Complex x) {
           return !std::isfinite(x.real())||!std::isfinite(x.imag())||
                  std::abs(x.real())>1.0e6f||std::abs(x.imag())>1.0e6f;
       }))
        throw std::invalid_argument("Invalid SONATE Rapid matched IF interval");

    MatchedRanks out;
    const auto codes=make_codes(pilot);
    std::array<Complex,320> oscillator{};
    const float tone_step=float(tau*tone_hz/48000.0);
    for(unsigned n=0;n<oscillator.size();++n)
        oscillator[n]=std::polar(1.0f,tone_step*float(n));

    // Coarse residual correction stays at character boundaries. At 8 Hz
    // the ignored within-character movement is at most 0.053 cycles.
    std::array<Grid,characters> residual_rotation{};
    for(unsigned grid=0;grid<residual_hz.size();++grid)
        for(unsigned c=0;c<characters;++c) {
            const float elapsed=float(c*width)/sample_rate;
            residual_rotation[c][grid]=std::polar(
                1.0f,-float(tau)*residual_hz[grid]*elapsed);
        }

    for(unsigned state=0;state<2;++state) {
        const auto letter=[&](unsigned i){return character_baseband(map[i],state!=0);};
        const Letters positive{letter(0),letter(1)};
        std::optional<Letters> negative;
        // The byte codes index (previous sign, flip), so the negative
        // same-sign character is 11, followed by the 10 transition.
        if(map[3]!=map[0]||map[2]!=map[1])negative.emplace(Letters{letter(3),letter(2)});
        auto advance=[](const auto& y) {
            return y.back()*y.back()*std::conj(y[y.size()-2]);
        };
        const auto common=advance(positive[0]);
        if(std::abs(common+advance(positive[1]))>1.0e-4f||
           (negative&&(std::abs(common-advance((*negative)[0]))>1.0e-4f||
                       std::abs(common+advance((*negative)[1]))>1.0e-4f)))
            throw std::invalid_argument("SONATE Bell 202 templates have incompatible endpoints");
        const Complex step=common*std::polar(1.0f,tone_step*320.0f);

        // A symmetric map at phase + pi uses the same letters with
        // inverted entering signs. Toggle bit 0 of every fragment to score
        // that phase as well, preserving all 16 hypotheses. An asymmetric
        // map needs both sets of templates explicitly.
        static_assert(phases%2==0);
        const unsigned mirrors=negative?1:2;
        for(unsigned phase=0;phase<phases/mirrors;++phase) {
            std::array<LetterTemplate,characters> templates{};
            Complex initial=std::polar(1.0f,float(tau*phase/phases));
            for(unsigned c=0;c<characters;++c) {
                templates[c]=make_template(positive,negative,oscillator,initial);
                // The fitted Bell phase family restarts at each independent lane.
                initial*=step;
            }
            for(unsigned lane=0;lane<4;++lane) {
                const unsigned count=boundary[lane+1]-boundary[lane];
                std::array<LetterMatch,characters> matches{};
                for(unsigned c=0;c<count;++c) {
                    const auto sample_at=(boundary[lane]+c)*width-skip;
                    const std::span<const Complex,width> samples(baseband.data()+sample_at,width);
                    matches[c]=correlate_character(samples,templates[c]);
                }
                score_lane(out,lane,codes[lane],std::span(matches).first(count),
                           residual_rotation,mirrors);
            }
        }
    }
    return out;
}

} // namespace datapump::tunnel::sonate
