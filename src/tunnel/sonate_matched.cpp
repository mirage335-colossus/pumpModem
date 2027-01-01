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

using ByteCodes=std::array<std::array<std::array<unsigned char,characters>,choices>,4>;
ByteCodes make_codes(unsigned pilot) {
    ByteCodes codes{};
    const auto alphabet=datapump::tunnel::binary_alphabet();
    for(unsigned value=0;value<choices;++value) {
        const std::array<unsigned,4> bytes{value,value,value,value};
        const auto field=rapid_field(pilot,bytes);
        for(unsigned lane=0;lane<4;++lane) {
            unsigned sign=0;
            for(unsigned c=0;c<boundary[lane+1]-boundary[lane];++c) {
                const auto symbol=field[boundary[lane]+c];
                const unsigned bit=symbol==alphabet[1];
                if(symbol!=alphabet[bit])throw std::logic_error("Invalid Rapid alphabet symbol");
                codes[lane][value][c]=static_cast<unsigned char>(2*sign+bit);
                sign^=bit;
            }
        }
    }
    return codes;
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

    std::array<std::array<Complex,characters>,residual_hz.size()> residual_rotation{};
    for(unsigned grid=0;grid<residual_hz.size();++grid)
        for(unsigned c=0;c<characters;++c) {
            const float elapsed=float(c*width)/sample_rate;
            residual_rotation[grid][c]=std::polar(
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

        for(unsigned phase=0;phase<phases;++phase) {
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
                for(unsigned value=0;value<choices;++value) {
                    float independent=0.0f;
                    std::array<Complex,residual_hz.size()> accumulated{};
                    std::array<Complex,residual_hz.size()> first_half{};
                    Complex carry{1.0f,0.0f};
                    for(unsigned c=0;c<count;++c) {
                        const unsigned t=codes[lane][value][c];
                        const auto& letter=matches[c];
                        independent+=letter.power[t];
                        // Coarse residual correction is applied at character
                        // boundaries. At 8 Hz, ignored within-character phase
                        // movement is at most 0.053 cycles.
                        for(unsigned grid=0;grid<residual_hz.size();++grid) {
                            accumulated[grid]+=letter.correlation[t]*carry*
                                               residual_rotation[grid][c];
                        }
                        carry *= letter.end[t];
                        if(c+1==11)first_half=accumulated;
                    }
                    float best_coherent=0.0f;
                    float best_half=0.0f;
                    for(unsigned grid=0;grid<residual_hz.size();++grid) {
                        best_coherent=std::max(best_coherent,std::norm(accumulated[grid]));
                        const auto second_half=accumulated[grid]-first_half[grid];
                        best_half=std::max(best_half,std::norm(first_half[grid])+std::norm(second_half));
                    }
                    auto& a=out.character[lane].hits[value];
                    if(independent>a.vote)a.vote=independent;
                    auto& b=out.lane[lane].hits[value];
                    if(best_coherent>b.vote)b.vote=best_coherent;
                    auto& h=out.half[lane].hits[value];
                    if(best_half>h.vote)h.vote=best_half;
                }
            }
        }
    }
    return out;
}

} // namespace datapump::tunnel::sonate
