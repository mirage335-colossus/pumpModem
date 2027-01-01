#pragma once

// Offline only. Each nibble retains a distinct coherent line target. Choose
// among printable witnesses by the closest *whole-waveform* competitor.
#include "tunnel_inverse_design.hpp"
#include "datapump/tunnel/bell202.hpp"
#include "tunnel/rf_exciter.hpp"

#include <iostream>
#include <string_view>

namespace datapump::tunnel::inverse_test {
namespace distance_detail {

constexpr Grid grid{1700.,1.};
using Gram=std::array<std::array<Complex,states>,states>;

// At a Bell boundary the integrated sine is the Space oscillator's
// antiderivative up to a constant common to the word. Integer Mark cycles
// do not advance it. Precompute all 40-sample bit inner products, so
// comparing two words only needs one lookup per aligned bit.
inline Gram bit_gram(double deviation) {
    std::array<std::array<Complex,samples_per_bit>,states> waves{};
    const auto integral=1./(std::polar(1.,turn*2200./rf_rate)-1.);
    for(unsigned s=0;s<states;++s) {
        const double angle=-turn*(s/2)/6.;
        Bell202 bell{angle};
        std::array<float,samples_per_bit> audio{};
        bell.render(s&1u,audio);
        double theta=turn*deviation/rf_rate*(integral*std::polar(1.,angle)).imag();
        for(unsigned t=0;t<samples_per_bit;++t)
            waves[s][t]=detail::fm_sample(theta,audio[t],deviation);
    }
    Gram result{};
    for(unsigned a=0;a<states;++a)for(unsigned b=0;b<states;++b) {
        for(unsigned t=0;t<samples_per_bit;++t)
            result[a][b]+=waves[a][t]*std::conj(waves[b][t]);
        result[a][b]/=float(samples_per_bit);
    }
    return result;
}

struct Candidate {
    Bytes text;
    unsigned nibble{};
    double line_power{};
    float worst_overlap{};
    // Six launch phases for each entering NRZI state. A phase shift of
    // -2 pi / 6 is equivalent to one extra Space interval.
    std::array<std::array<std::uint8_t,8*max_chars>,states> paths{};
    Candidate(const Word& w,unsigned v,double power):text(w.text),nibble(v),line_power(power) {
        for(unsigned b=0;b<8*text.size();++b)for(unsigned i=0;i<states;++i) {
            const auto s=i&1u?complement(w.tones[b],b):w.tones[b];
            paths[i][b]=std::uint8_t((s+2*(i/2))%states);
        }
    }
};

// The closest phase-rotated competitor has d^2/E = 2-2|<x,y>|/E.
// Maximize the overlap over independently unknown Bell launches and NRZI
// entries, with the same physical deviation on both sides. Keep the
// carrier and both RF sides. This is an unfiltered nominal timing model.
inline float overlap(const Candidate& a,const Candidate& b) {
    static const std::array gram{bit_gram(1250.),bit_gram(1500.),bit_gram(1875.)};
    const auto bits=unsigned(8*a.text.size());
    float worst=0;
    for(const auto& g:gram)for(const auto& x:a.paths)for(const auto& y:b.paths) {
        Complex sum{};
        for(unsigned j=0;j<bits;++j)sum+=g[x[j]][y[j]];
        worst=std::max(worst,std::norm(sum));
    }
    return std::sqrt(worst)/bits;
}

inline std::vector<Candidate> pool(unsigned length) {
    constexpr unsigned phases=12;
    std::vector<Candidate> out;
    // Maximize coherent line support at the designated frequency and its
    // complemented target. Vary the relative direction of the two sums.
    // A half-turn of Bell launch also covers the conjugate RF side.
    for(unsigned v=0;v<16;++v) {
        std::vector<Projection> model;
        model.reserve(2*phases);
        for(bool mark:{true,false})for(unsigned p=0;p<phases;++p)
            model.emplace_back(length,mark,frequency(grid,length,v,mark),turn*p/phases);
        for(unsigned k=0;k<phases;++k) {
            Scores scores{};
            for(unsigned j=0;j<model.size();++j) {
                const double offset=j<phases?turn*k/phases:-turn*k/phases;
                model[j].add(scores,length,std::polar(1.,offset-turn*(j%phases)/phases));
            }
            const auto w=solve(scores,length);
            if(std::ranges::any_of(out,[&](const Candidate& c) {
                return c.nibble==v&&c.text==w.text;
            }))continue;
            double power=0;
            for(const auto& projection:model)power+=std::norm(projection.evaluate(w));
            out.emplace_back(w,v,power/model.size());
        }
    }
    return out;
}

inline Book select() {
    Book book{grid,Objective::distance,{}};
    for(unsigned length:{10u,11u}) {
        auto candidates=pool(length);
        for(unsigned n=0;n<16;++n) {
            // Seed with strongest mean line power. Each later addition
            // maximizes distance to the closest already chosen waveform.
            if(candidates.empty())throw std::logic_error("distance alphabet exhausted");
            const auto& best=*std::ranges::min_element(candidates,[](const auto& a,const auto& b) {
                if(a.worst_overlap!=b.worst_overlap)return a.worst_overlap<b.worst_overlap;
                return a.line_power>b.line_power;
            });
            const auto v=best.nibble;
            book.words[16*(length-10)+v]=best.text;
            for(auto& c:candidates)if(c.nibble!=v)
                c.worst_overlap=std::max(c.worst_overlap,overlap(c,best));
            std::erase_if(candidates,[v](const Candidate& c){return c.nibble==v;});
        }
    }
    return book;
}
} // namespace distance_detail

inline Book distance_book() {
    static const auto selected=distance_detail::select();
    return selected;
}

// Exhaust all 120 pairs for each length. This word-level design diagnostic
// has independent Bell launches for competitors. The synchronized byte
// reference instead fixes the launch and joins two complete words.
inline void distance_audit(std::string_view name,const Book& book) {
    using namespace distance_detail;
    for(unsigned length:{10u,11u}) {
        std::vector<Candidate> selected;
        double power=0.;
        float worst=0.f;
        for(unsigned v=0;v<16;++v) {
            Word w;
            w.text=book.word(length,v);
            if(w.text.size()!=length||w.text.back()==' ')
                throw std::logic_error("invalid shaped word length or ending");
            unsigned state=0,bit=0;
            for(auto c:w.text) {
                const auto& transitions=edges()[state];
                const auto e=std::ranges::find(transitions,c,&Edge::letter);
                if(e==transitions.end())throw std::logic_error("invalid shaped character");
                for(auto s:e->bits)w.tones[bit++]=s;
                state=e->next;
            }
            if(state)throw std::logic_error("shaped word does not close");
            const Candidate candidate(w,v,0.);
            for(const auto& other:selected)worst=std::max(worst,overlap(other,candidate));
            selected.push_back(candidate);
            if(book.goal!=Objective::periodic)
                for(bool mark:{true,false})for(unsigned p=0;p<12;++p) {
                    Projection model(length,mark,frequency(book.grid,length,v,mark),turn*p/12.);
                    power+=std::norm(model.evaluate(w));
                }
        }
        if(!(worst<1.f))throw std::logic_error("indistinguishable shaped words");
        std::cout<<"energy "<<name<<" word_chars="<<length
                 <<" worst_word_d2_over_E="<<2.f*(1.f-worst);
        if(book.goal!=Objective::periodic)std::cout<<" mean_signed_target="<<power/(16*24);
        std::cout<<'\n';
    }
}
} // namespace datapump::tunnel::inverse_test
