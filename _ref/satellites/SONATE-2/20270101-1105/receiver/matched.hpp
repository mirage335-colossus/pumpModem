#pragma once
#include "datapump/tunnel/sonate_page.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <fstream>
#include <iostream>
#include <map>
#include <numbers>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace sn = datapump::tunnel::sonate;
using namespace std;
using Z = complex<float>;
using Wave = vector<Z>;
using Raw = vector<float>;
using Ranks = array<sn::Ranked,4>;
constexpr double tau = 2 * numbers::pi;
constexpr int first_utc = 1798801514, samples = 384 * 48000;
constexpr int phases = 16, nchar = 22;
constexpr array<int,5> boundary{10,32,53,75,96};
static_assert(datapump::tunnel::samples_per_character == 320);
static_assert(sn::width == 80 && sn::training == 790 && sn::extent == 7670);
static_assert(endian::native == endian::little && sizeof(float)==4);

struct Field {
    int key;
    double delay;
    float hz;
};

// Translate the 97-tap Hamming passband without changing the oscillator.
// Its phase is local to this window. Absolute RF phase is unused.
Wave baseband(const Raw& raw,int at,double center,int count=sn::extent,
              double offset=0,double cutoff=3000) {
    constexpr int r=48;
    array<Z,2*r+1> h;
    for(int k=-r;k<=r;k++) {
        double lp=k==0?2*cutoff/48000:sin(tau*cutoff*k/48000)/(numbers::pi*k);
        h[k+r]=float(lp*(.54+.46*cos(numbers::pi*k/r)))*polar(1.f,float(-tau*(center+offset)*k/48000));
    }
    Wave x(count+1);
    for(int i=-1;i<count;i++) {
        Z sum{};
        for(int k=-r;k<=r;k++)sum+=h[k+r]*raw.at(at+i*4+k);
        x[i+1]=sum*polar(1.f,float(remainder(-tau*center*i/12000,tau)));
    }
    return x;
}

constexpr int pad=32;
Raw reference_audio(const Wave& iq,const Wave& signal) {
    if(iq.size()!=signal.size())throw runtime_error("mismatched reference extent");
    Raw cross(iq.size()-1-2*pad);
    for(int i=0;i<int(cross.size());i++) {
        int k=1+i+pad;
        Z sum{};
        for(int j=-21;j<=21;j++)sum+=iq[k+j];
        cross[i]=imag(signal[k]*conj(sum))/max(1.e-7f,abs(sum));
    }
    return cross;
}

inline Raw reference_audio(const Wave& iq) {return reference_audio(iq,iq);}

Ranks discriminator(const Wave& x,Field f) {
    Raw audio(sn::extent);
    for(int i=0;i<int(sn::extent);i++)audio[i]=arg(x[i+1]*conj(x[i]));
    Ranks out{};
    sn::Bank(sn::slot_at(f.key).pilot).search_rapid(audio,out,f.hz,1);
    return out;
}

// Every encoded character returns to the input NRZI state. The two legal
// characters have opposite final Bell 202 phase. Thus the preceding sign
// and this letter identify each character template without a prefix oracle.
using Code = array<array<unsigned char,nchar>,256>;
Code codes(unsigned pilot,int lane) {
    Code out{};
    auto alphabet=datapump::tunnel::binary_alphabet();
    for(unsigned v=0;v<256;v++) {
        auto bytes=sn::rapid_field(pilot,{v,v,v,v});
        int sign=0;
        for(int k=boundary[lane];k<boundary[lane+1];k++) {
            int bit=(bytes[k]==alphabet[1]);
            if(bytes[k]!=alphabet[bit])throw runtime_error("wrong alphabet");
            out[v][k-boundary[lane]]=2*sign+bit;
            sign^=bit;
        }
    }
    return out;
}

using Letter = array<Z,sn::width>;
using Templates = array<array<Letter,4>,nchar>;
Templates templates_for(bool mark,float hz,int deviation,int phase) {
    Templates result;
    auto alphabet=datapump::tunnel::binary_alphabet();
    auto a=datapump::tunnel::character_baseband(alphabet[0],mark);
    auto b=datapump::tunnel::character_baseband(alphabet[1],mark);
    auto advance=[](const auto& y){return y.back()*y.back()*conj(y[y.size()-2]);};
    const Z step=advance(a)*polar(1.f,float(tau*hz/150));
    if(abs(advance(a)+advance(b))>1.e-4f)throw runtime_error("wrong endpoints");
    Z initial=polar(1.f,float(tau*phase/phases));
    for(int c=0;c<nchar;c++) {
        for(int bit=0;bit<2;bit++) {
            const auto& symbol=bit?b:a;
            float theta=0;
            for(int k=0;k<320;k++) {
                if(k%4==0) {
                    const Z matched=polar(1.f,-theta);
                    result[c][bit][k/4]=matched;
                    result[c][2+bit][k/4]=conj(matched);
                }
                theta+=float(tau*deviation/48000)*(initial*symbol[k]*polar(1.f,float(tau*hz*k/48000))).real();
            }
        }
        initial*=step;
    }
    return result;
}

Ranks direct(const Wave& x,Field f,int deviation) {
    Ranks out{};
    array<Code,4> table;
    for(int l=0;l<4;l++)table[l]=codes(sn::slot_at(f.key).pilot,l);
    for(int state=0;state<2;state++)for(int phase=0;phase<phases;phase++) {
        auto tx=templates_for(state,f.hz,deviation,phase);
        for(int l=0;l<4;l++) {
            int nc=boundary[l+1]-boundary[l];
            float scores[nchar][4]{};
            for(int c=0;c<nc;c++) {
                auto start=1+(boundary[l]+c)*sn::width-sn::skip;
                for(int t=0;t<4;t++) {
                    Z sum{};
                    for(unsigned k=0;k<sn::width;k++)sum+=x[start+k]*tx[c][t][k];
                    scores[c][t]=norm(sum);
                }
            }
            for(int v=0;v<256;v++) {
                float total=0;
                for(int c=0;c<nc;c++)total+=scores[c][table[l][v][c]];
                auto& hit=out[l].hits[v];
                hit.vote=max(hit.vote,total);
            }
        }
    }
    return out;
}

}
