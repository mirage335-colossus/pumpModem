#pragma once
#include "tunnel_inverse_design.hpp"
#include "datapump/tunnel/bell202.hpp"
#include "tunnel/rf_exciter.hpp"

namespace datapump::tunnel::inverse_test {

// Isolated alternative to extracting just two lines per symbol. Use the
// public codebook and nominal Bell oscillators only. The five RF residuals
// are independent of the marker's measured audio-frequency offset.
class Templates {
public:
    static constexpr unsigned phases=12,max_samples=11*character_width;
    struct Part {
        Complex sum{};
        float energy(unsigned n) const {
            // A unit-envelope RF template projected off its constant component.
            return std::max(1.e-6f,float(n)-std::norm(sum)/n);
        }
    };
    struct Link { Complex end{}; unsigned next{}; };
    struct Wave : Link {
        std::array<Complex,max_samples> conjugate{};
        std::array<Part,2> halves{};
    };
    struct Trial { Complex correlation{}; float energy{}; };
    static constexpr unsigned hypotheses=2*phases*residuals.size();
    using ScoresByPhase=std::array<Trial,hypotheses>;
    using Symbol=std::array<ScoresByPhase,16>;

    static unsigned index(unsigned len,unsigned nibble,unsigned state) {
        return ((len-10)*16+nibble)*2*phases+state;
    }

    // Both time-domain and sparse frequency-domain trials use the same
    // phase continuity, shared offset and normalization across each byte.
    using Rotations=std::array<Complex,residuals.size()>;
    static void join(sonate::Ranked& rank,unsigned start,std::span<const Symbol,2> trials,
                     const Rotations& rotation,auto link) {
        for(unsigned hi=0;hi<16;++hi)for(unsigned lo=0;lo<16;++lo) {
            float coherent=0;
            for(unsigned s=0;s<phases*2;++s) {
                const Link w=link(hi,s);
                for(unsigned r=0;r<residuals.size();++r) {
                    const auto& a=trials[0][hi][s*residuals.size()+r];
                    const auto& b=trials[1][lo][w.next*residuals.size()+r];
                    const auto z=a.correlation+b.correlation*w.end*rotation[r];
                    coherent=std::max(coherent,std::norm(z)/(a.energy+b.energy));
                }
            }
            rank.hits[hi*16+lo]={coherent,start};
        }
    }
    static void validate(std::span<const Complex> baseband) {
        if(baseband.size()!=sonate::extent||std::ranges::any_of(baseband,[](Complex x) {
            return !std::isfinite(x.real())||!std::isfinite(x.imag());
        }))throw std::invalid_argument("invalid inverse full-template interval");
    }

private:
    std::vector<Wave> waves_;
    static Wave synthesize(const Bytes& word,unsigned state) {
        Wave out;
        Bell202 oscillator{turn*(state%phases)/phases};
        double rf_phase=0.;
        bool mark=state>=phases;
        unsigned n=0,spaces=0;
        for(auto ch:word) {
            if(!allowed(ch))throw std::invalid_argument("invalid inverse template character");
            for(unsigned bit=0;bit<8;++bit) {
                if(((ch>>bit)&1u)==0)mark=!mark;
                spaces+=!mark;
                std::array<float,samples_per_bit> audio{};
                oscillator.render(!mark,audio);
                for(float x:audio) {
                    const auto sample=detail::fm_sample(rf_phase,x,1500.);
                    if((n%4)==0) {
                        const auto z=std::conj(sample);
                        out.conjugate[n/4]=z;
                        out.halves[n/4>=word.size()*character_width/2].sum+=z;
                    }
                    ++n;
                }
            }
        }
        out.next=phases*unsigned(mark)+(state%phases+phases-2*(spaces%6))%phases;
        out.end=std::polar(1.f,-float(rf_phase));
        return out;
    }

public:
    explicit Templates(const Book& book):waves_(2*16*2*phases) {
        for(unsigned l:{10,11})for(unsigned v=0;v<16;++v) {
            if(book.word(l,v).size()!=l)throw std::invalid_argument("inverse word length");
            for(unsigned s=0;s<2*phases;++s)
                waves_[index(l,v,s)]=synthesize(book.word(l,v),s);
        }
    }

    const Wave& wave(unsigned len,unsigned nibble,unsigned state) const {
        return waves_.at(index(len,nibble,state));
    }

    // Marginalize by maximum over both incoming states and 12 launch
    // phases. No pilot-derived sign is required. Nominal Bell frequency
    // within each short word is an approximation, independent of RF drift.
    sonate::MatchedRanks detect(std::span<const Complex> baseband) const {
        validate(baseband);
        sonate::MatchedRanks out;
        std::vector<Symbol> trials(2);
        unsigned at=training;
        for(unsigned lane=0;lane<4;++lane) {
            const auto start=at;
            std::array<std::array<float,16>,2> full{},split{};
            std::array<Complex,residuals.size()> rotation{};
            for(unsigned half=0;half<2;++half) {
                const unsigned len=lengths[lane*2+half],count=len*character_width,mid=count/2;
                for(unsigned r=0;r<residuals.size();++r) {
                    std::array<Complex,max_samples> x;
                    std::array<Complex,2> sum{};
                    const auto step=std::polar(1.f,float(-turn*residuals[r]/rate));
                    Complex phase=1.f;
                    for(unsigned i=0;i<count;++i) {
                        x[i]=baseband[at+i]*phase;
                        sum[i>=mid]+=x[i];
                        phase*=step;
                    }
                    if(!half)rotation[r]=phase;
                    for(unsigned v=0;v<16;++v)for(unsigned s=0;s<phases*2;++s) {
                        const auto& w=waves_[index(len,v,s)];
                        Complex a{},b{};
                        for(unsigned i=0;i<mid;++i) {
                            a+=x[i]*w.conjugate[i];
                            b+=x[mid+i]*w.conjugate[mid+i];
                        }
                        // Project out the common RF carrier for each
                        // integration length before comparing candidates.
                        const auto p=w.halves[0],q=w.halves[1];
                        const auto pa=a-sum[0]*p.sum/float(mid);
                        const auto pb=b-sum[1]*q.sum/float(mid);
                        const float broken=std::norm(pa)/p.energy(mid)+std::norm(pb)/q.energy(mid);
                        split[half][v]=std::max(split[half][v],broken);
                        auto& t=trials[half][v][s*residuals.size()+r];
                        t={a+b-(sum[0]+sum[1])*(p.sum+q.sum)/float(count),
                           Part{p.sum+q.sum}.energy(count)};
                        full[half][v]=std::max(full[half][v],std::norm(t.correlation)/t.energy);
                    }
                }
                at+=count;
            }
            join(out.lane[lane],start,std::span(trials).first<2>(),rotation,
                 [&](unsigned hi,unsigned s)->Link {return wave(lengths[2*lane],hi,s);});
            for(unsigned byte=0;byte<256;++byte) {
                const unsigned hi=byte>>4,lo=byte&15;
                out.character[lane].hits[byte]={full[0][hi]+full[1][lo],start};
                out.half[lane].hits[byte]={split[0][hi]+split[1][lo],start};
            }
        }
        return out;
    }
};
} // namespace datapump::tunnel::inverse_test
