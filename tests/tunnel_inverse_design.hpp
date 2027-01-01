#pragma once

// Offline inverse design. A candidate is one whole printable word, never a
// substitution table. No transmitter or receiver in the application uses it.
#include "tunnel_inverse_receiver.hpp"
#include "tunnel_inverse_trellis.hpp"
#include "tunnel/search_tasks.hpp"

#include <algorithm>
#include <limits>

namespace datapump::tunnel::inverse_test {
constexpr double turn=2.*std::numbers::pi;
constexpr unsigned max_chars=11;
using Scores=std::array<std::array<double,states>,8*max_chars>;

struct Word {
    Bytes text;
    std::array<unsigned,8*max_chars> tones{};
    double support{};
};

// For a fixed direction the RF projection is additive. Keep one best
// incoming path per Bell boundary state, then trace back the whole word.
// The free endpoint gives a relaxed upper bound. For the concatenable
// alphabet require the initial mark and phase again (for Space entry the
// complementary phase advance depends on length alone).
inline Word solve(const Scores& scores,unsigned length,bool close=true) {
    if(!length||length>max_chars)throw std::invalid_argument("invalid trellis length");
    constexpr auto lost=-std::numeric_limits<double>::infinity();
    struct Link { const Edge* edge; unsigned prior; };
    std::array<std::array<Link,states>,max_chars> back{};
    std::array<double,states> values;
    values.fill(lost);
    values[0]=0;
    const auto& transitions=edges();
    for(unsigned j=0;j<length;++j) {
        std::array<double,states> next;
        next.fill(lost);
        for(unsigned s=0;s<states;++s)if(values[s]!=lost) {
            for(const auto& e:transitions[s]) {
                if(close&&j+1==length&&e.letter==' ')continue;
                double sum=values[s];
                for(unsigned b=0;b<8;++b)sum+=scores[8*j+b][e.bits[b]];
                if(sum>next[e.next]) {
                    next[e.next]=sum;
                    back[j][e.next]={&e,s};
                }
            }
        }
        values=next;
    }
    unsigned s=close?0u:unsigned(std::ranges::max_element(values)-values.begin());
    if(values[s]==lost)throw std::logic_error("unreachable trellis endpoint");
    Word result;
    result.support=values[s];
    result.text.resize(length);
    for(unsigned j=length;j-->0;) {
        const auto& step=back[j][s];
        result.text[j]=step.edge->letter;
        std::ranges::copy(step.edge->bits,result.tones.begin()+8*j);
        s=step.prior;
    }
    return result;
}

struct Projection {
    std::array<Tones,8*max_chars> taps;
    Projection(unsigned length,bool mark,double hz,double phase,double dev=1500.) {
        if(!length||length>max_chars)throw std::invalid_argument("invalid projection duration");
        const auto tones=project_bits(hz,dev,phase);
        for(unsigned b=0;b<8*length;++b) {
            const auto w=std::polar(1./(8*length*samples_per_bit),-turn*hz*b/baud);
            for(unsigned s=0;s<states;++s)taps[b][s]=w*tones[mark?s:complement(s,b)];
        }
    }
    Z evaluate(const Word& word) const {
        Z value{};
        for(unsigned b=0;b<8*word.text.size();++b)value+=taps[b][word.tones[b]];
        return value;
    }
    void add(Scores& scores,unsigned length,Z direction) const {
        for(unsigned b=0;b<8*length;++b)for(unsigned s=0;s<states;++s)
            scores[b][s]+=(direction*taps[b][s]).real();
    }
};

// Every complex optimum lies within pi/N of a support direction. Bound
// its magnitude with sec(pi/N), and keep an attainable word as a witness.
struct Bounds { double achieved{},upper{}; };
inline Bounds bound(const Projection& p,unsigned length,unsigned directions,bool close) {
    if(directions<4)throw std::invalid_argument("undersampled support circle");
    double best=0,line=0;
    for(unsigned k=0;k<directions;++k) {
        Scores scores{};
        p.add(scores,length,std::polar(1.,-turn*k/directions));
        const auto path=solve(scores,length,close);
        best=std::max(best,path.support);
        line=std::max(line,std::norm(p.evaluate(path)));
    }
    const double ceiling=best/std::cos(.5*turn/directions);
    return {line,ceiling*ceiling};
}

enum class Objective { paired, dominant, periodic, distance };
struct Book {
    Grid grid;
    Objective goal;
    std::array<Bytes,32> words;
    const Bytes& word(unsigned length,unsigned value) const {
        return words.at((length-10)*16+value);
    }
};

// Unknown Bell phase is a different problem from a known-phase bound.
// Multi-start support maximization on sampled phases gives feasible words,
// without claiming a global maximum. Phase + pi mirrors RF, so pairs also
// let us optimize the stronger of the two sides without naming it a priori.
inline Bytes synthesize(Grid grid,unsigned length,unsigned value,Objective goal) {
    constexpr unsigned phases=12;
    constexpr unsigned count=2*phases;
    std::vector<Projection> model;
    model.reserve(count);
    for(bool mark:{true,false})for(unsigned k=0;k<phases;++k)
        model.emplace_back(length,mark,frequency(grid,length,value,mark),turn*k/phases);
    double best=-1;
    Bytes winner;
    for(unsigned start=0;start<12;++start) {
        std::array<Z,count> weight{};
        for(unsigned j=0;j<count;++j) {
            const auto gamma=turn*start/12.;
            weight[j]=std::polar(1.,-turn*(j%phases)/phases+(j<phases?gamma:-gamma));
        }
        Bytes previous;
        for(unsigned iteration=0;iteration<7;++iteration) {
            Scores scores{};
            for(unsigned j=0;j<count;++j)model[j].add(scores,length,weight[j]);
            const auto path=solve(scores,length);
            if(path.text==previous)break;
            previous=path.text;
            for(unsigned j=0;j<count;++j)weight[j]=std::conj(model[j].evaluate(path));
            if(goal==Objective::dominant) {
                for(unsigned j=0;j<count;++j)if(j%phases<phases/2) {
                    auto& a=weight[j];
                    auto& b=weight[j+phases/2];
                    if(std::norm(a)>std::norm(b))b=0.;
                    else a=0.;
                }
            }
            double score=0;
            for(auto z:weight)score+=std::norm(z);
            if(score>best) { best=score;winner=path.text; }
        }
    }
    return winner;
}

inline Book design(Grid grid,Objective goal) {
    // Check both endpoints before constructing any word. Complemented
    // tones must also be in the same 500..2800 Hz receive filter.
    for(unsigned length:{10,11})for(unsigned k:{0,15})for(bool mark:{false,true}) {
        const double f=frequency(grid,length,k,mark);
        if(f<sonate::lower_sideband_hz||f>sonate::upper_sideband_hz)
            throw std::invalid_argument("inverse grid extends outside the receive filter");
    }
    Book book{grid,goal,{}};
    detail::search_tasks<8>(32,[&](unsigned worker,unsigned stride) {
        for(unsigned j=worker;j<32;j+=stride)
            book.words[j]=synthesize(grid,10+j/16,j%16,goal);
    });
    return book;
}

inline Bytes field(const Book& book,unsigned pilot,const std::array<unsigned,4>& values) {
    auto result=sonate::rapid_field(pilot,values);
    result.resize(10);
    for(unsigned j=0;j<lengths.size();++j) {
        const auto& w=book.word(lengths[j],(values[j/2]>>(j%2?0:4))&15u);
        result.insert(result.end(),w.begin(),w.end());
    }
    if(result.size()!=sonate::field_size)throw std::logic_error("inverse field length");
    return result;
}
} // namespace datapump::tunnel::inverse_test
