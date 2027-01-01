#pragma once

#include "tunnel_inverse_comb.hpp"
#include "tunnel_regenerated_field.hpp"
#include "tunnel/rf_exciter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <numeric>
#include <bitset>
#include <span>
#include <vector>

namespace datapump::tunnel::inverse_test {

// Held-out phase, deviation and source-call draws from freshly regenerated
// frames. Reports signal energy in each public signed-bin support, with no
// per-symbol choice of polarity or frequency.
inline void concentration(const Book& book,const Comb& comb,unsigned repeats=6) {
    using namespace regenerated_test;
    constexpr double tau=2*std::numbers::pi;
    constexpr std::array<const char*,2> calls{"W5XYZ","N0CALL-7"};
    constexpr std::array<double,3> deviations{1250.,1650.,1875.};
    std::array<std::array<std::vector<double>,3>,2> fractions;
    std::array<std::array<std::bitset<880>,3>,2> support;
    std::array<std::array<std::array<unsigned,16>,2>,2> coverage{};
    std::array<std::array<double,3>,2> side_sum{};

    std::array<Fourier,2> plans{Fourier(3200),Fourier(3520)};
    std::vector<Complex> y(3520),work(3520);
    for(unsigned len:{10u,11u})for(unsigned value=0;value<16;++value)for(bool mark:{false,true}) {
        const auto source=comb.bins(len,value,mark);
        for(unsigned budget=0;budget<3;++budget)
            for(unsigned j=0;j<2*Comb::pairs[budget];++j)
                support[len-10][budget].set(source[j]);
    }
    for(unsigned run=0;run<repeats;++run)for(unsigned base=0;base<16;++base) {
        std::array<unsigned,4> data{};
        for(unsigned j=0;j<4;++j)data[j]=((base+3*j+run)%16)*16+(base*7+j+run)%16;
        const unsigned pilot=(base*13+run*5)%sonate::slots;
        const auto bytes=field(book,pilot,data);
        for(unsigned source=0;source<2;++source) {
            const double phase=tau*(run+.371)/std::max(1u,repeats);
            const auto frame=regenerate(bytes,calls[source],"DP0SNX",phase);
            std::vector<Complex> rf(frame.audio.size());
            double theta=0;
            for(unsigned i=0;i<rf.size();++i)
                rf[i]=datapump::tunnel::detail::fm_sample(theta,frame.audio[i],deviations[(run+source)%3]);
            unsigned at=unsigned(frame.data_sample);
            for(unsigned symbol=0;symbol<8;++symbol) {
                const unsigned len=lengths[symbol],n=len*character_width,n48=4*n;
                const unsigned value=(data[symbol/2]>>(symbol%2?0:4))&15u;
                const unsigned mark=unsigned(frame.initial_mark);
                ++coverage[len-10][mark][value];
                const unsigned size=len-10;
                const auto x=std::span(rf).subspan(at,n48);
                const auto spectrum=std::span(y).first(n48);
                plans[size].transform(x,spectrum,work);
                double total=0;
                for(auto z:spectrum)total+=std::norm(z);
                const double norm=total/(double(n48)*n48);
                if(std::abs(norm-1.)>2.e-4)throw std::runtime_error("comb concentration Parseval check failed");
                if(run==0&&base==0&&source==0&&(symbol==0||symbol==2)) {
                    const auto bins=comb.bins(len,value,mark);
                    const unsigned bin=bins.front(),k=bin<n/2?bin:bin+3*n;
                    Complex direct{};
                    for(unsigned i=0;i<n48;++i)
                        direct+=x[i]*std::polar(1.f,float(-tau*k*i/n48));
                    if(std::abs(direct-spectrum[k])>2.e-4*n48)
                        throw std::runtime_error("comb concentration direct DFT check failed");
                }
                for(unsigned budget=0;budget<3;++budget) {
                    const auto bins=comb.bins(len,value,mark);
                    double energy=0,positive=0,negative=0;
                    for(unsigned j=0;j<2*Comb::pairs[budget];++j) {
                        const unsigned bin=bins[j];
                        const unsigned k=bin<n/2?bin:bin+3*n;
                        const double p=std::norm(spectrum[k])/(double(n48)*n48);
                        energy+=p;
                        if(j&1u)negative+=p;else positive+=p;
                    }
                    fractions[len-10][budget].push_back(energy);
                    side_sum[len-10][budget]+=std::max(positive,negative);
                }
                at+=n48;
            }
        }
    }
    for(unsigned len=0;len<2;++len)for(unsigned budget=0;budget<3;++budget) {
        auto& v=fractions[len][budget];
        std::ranges::sort(v);
        if(v.empty()||std::ranges::min(coverage[len][0])==0||
           std::ranges::min(coverage[len][1])==0)
            throw std::runtime_error("comb concentration coverage incomplete");
        std::cout<<"comb-energy len "<<len+10<<" pairs "<<Comb::pairs[budget]
                 <<" words "<<v.size()<<" mean "<<std::accumulate(v.begin(),v.end(),0.)/v.size()
                 <<" p10 "<<v[v.size()/10]<<" oracle-side "
                 <<side_sum[len][budget]/v.size()
                 <<" bins "<<support[len][budget].count()<<"/"<<(len+10)*80<<'\n';
    }
}

} // namespace datapump::tunnel::inverse_test
