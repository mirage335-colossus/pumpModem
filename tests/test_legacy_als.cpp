#include "datapump/legacy/als.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump::legacy;
namespace {
constexpr std::uint64_t rate=8000;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
std::int64_t utc(int y,unsigned m,unsigned d,int h,int minute) {
    using namespace std::chrono;
    return duration_cast<milliseconds>((sys_days(year(y)/month(m)/day(d))+hours(h)+minutes(minute)).time_since_epoch()).count();
}
std::array<int,59> frame(std::int64_t next,int zone,int corrupt) {
    using namespace std::chrono;
    const sys_time<milliseconds> local{milliseconds(next)+hours(zone)};
    const auto date=floor<days>(local);
    const year_month_day ymd{date};
    const hh_mm_ss tod(local-date);
    std::array<int,59> bits{};
    bits[17]=zone==2;bits[18]=zone==1;bits[20]=1;
    const auto put=[&](int start,int size,unsigned value){for(int i=0;i<size;++i)bits[start+i]=(value>>i)&1;};
    const auto bcd=[&](int start,int size,unsigned value){put(start,4,value%10);put(start+4,size-4,value/10);};
    bcd(21,7,static_cast<unsigned>(tod.minutes().count()));
    bcd(29,6,static_cast<unsigned>(tod.hours().count()));
    bcd(36,6,static_cast<unsigned>(ymd.day()));
    put(42,3,weekday(date).iso_encoding());
    bcd(45,5,static_cast<unsigned>(ymd.month()));
    bcd(50,8,static_cast<unsigned>(int(ymd.year())-2000));
    for(auto [begin,end]:{std::pair{21,28},std::pair{29,35},std::pair{36,58}})
        for(int i=begin;i<end;++i)bits[end]^=bits[i];
    if(corrupt==1)bits[21]^=1;
    if(corrupt==2)bits[18]=bits[17];
    if(corrupt==3) {bits[42]^=1;bits[58]^=1;}
    if(corrupt==4)bits[15]=1;
    return bits;
}
std::vector<float> transmission(std::int64_t start,unsigned minutes=4,int zone=1,
                                double offset=0.,bool reverse=false,int corrupt=0,bool extra=true) {
    std::vector<float> pcm((minutes*60+1)*rate);
    const double tau=2*std::numbers::pi;
    double tone=.713;
    std::array<int,59> bits{};
    unsigned last_minute=std::numeric_limits<unsigned>::max();
    for(std::size_t i=0;i<pcm.size();++i) {
        const unsigned second=static_cast<unsigned>(i/rate),minute=second/60,position=second%60;
        if(last_minute!=minute) {bits=frame(start+(minute+1)*60000,zone,corrupt);last_minute=minute;}
        const unsigned sample=static_cast<unsigned>(i%rate);
        double phase=0.;
        if(position<59) {
            // Direct piecewise phase from Langley's waveform description.
            // The radio epoch lies at sample 400 of this second's symbol.
            const auto triangle=[](unsigned j) {
                if(j<200)return j/200.;
                if(j<600)return 1.-(j-200)/200.;
                if(j<800)return -1.+(j-600)/200.;
                return 0.;
            };
            phase=triangle(sample);
            if(bits[position]&&sample>=800)phase+=triangle(sample-800);
            if(extra&&sample>=1600&&sample<7200)
                phase+=.65*std::sin(tau*20*(sample-1600)/rate);
        }
        if(reverse)phase=-phase;
        pcm[i]=static_cast<float>(.18*std::cos(tone+phase));
        tone+=tau*(1000+offset)/rate;
        if(tone>tau)tone-=tau;
    }
    return pcm;
}
struct Fix {std::int64_t utc;std::uint64_t sample;};
std::vector<Fix> receive(std::span<const float> audio) {
    std::vector<Fix> out;
    AlsDecoder decoder([&](double hz,datapump::legacy::TimeSource name,std::int64_t t,std::uint64_t n) {
        require(hz==1000.&&name==datapump::legacy::TimeSource::als,"wrong ALS162 source");out.push_back({t,n});
    });
    for(std::size_t i=0;i<audio.size();) {
        const auto n=std::min<std::size_t>(audio.size()-i,1+(i*37+41)%631);
        decoder.push(audio.subspan(i,n));i+=n;
    }
    return out;
}
void positive(std::int64_t start,int zone,double offset,bool reverse,std::size_t cut,bool noise) {
    auto pcm=transmission(start,4,zone,offset,reverse);
    if(noise) {
        std::mt19937 random(81497);
        std::normal_distribution<float> distribution(0.f,.015f);
        for(auto& value:pcm)value+=distribution(random);
    }
    const auto result=receive(std::span<const float>(pcm).subspan(cut));
    require(result.size()==2,"ALS162 missing coherent consecutive minutes");
    for(unsigned i=0;i<result.size();++i) {
        require(result[i].utc==start+(i+3)*60000,"ALS162 UTC date/time differs");
        const auto expected=(i+3)*60*rate+400-cut;
        require(result[i].sample+80>=expected&&result[i].sample<=expected+80,"ALS162 sample epoch offset");
    }
}
void capture_phase_and_clock() {
    const auto start=utc(2026,12,18,23,57);
    const auto original=transmission(start);
    const auto check=[&](const std::vector<Fix>& result,double scale,std::size_t cut) {
        require(result.size()==2,"ALS162 capture phase or clock drift lost a minute");
        for(unsigned i=0;i<result.size();++i) {
            require(result[i].utc==start+(i+3)*60000,"ALS162 shifted capture calendar differs");
            const double expected=((i+3)*60*rate+400)*scale-cut;
            require(std::abs(static_cast<double>(result[i].sample)-expected)<=24,
                    "ALS162 shifted capture epoch differs");
        }
    };
    // Each residue modulo the 40-sample observation block changes the
    // relation between triangle edges and phase-difference measurements.
    // The former single-phase template lost all fixes at residues 20/21.
    for(unsigned cut=0;cut<40;++cut)
        check(receive(std::span<const float>(original).subspan(cut)),1.,cut);
    for(double ppm:{35.,50.,60.,85.,100.,-90.}) {
        const double scale=1.+ppm*1e-6;
        std::vector<float> audio;
        audio.reserve(original.size());
        for(std::size_t i=0;;++i) {
            const double position=(i+147)/scale;
            const auto first=static_cast<std::size_t>(position);
            if(first+1>=original.size())break;
            audio.push_back(std::lerp(original[first],original[first+1],static_cast<float>(position-first)));
        }
        check(receive(audio),scale,147);
    }
}
}
int main() {
    try {
        const auto winter=utc(2026,12,31,22,58);
        positive(winter,1,0.,false,0,false);
        positive(utc(2026,7,13,21,58),2,7.25,true,137123,true);
        positive(utc(2028,2,28,23,58),1,-13.7,false,811,true);
        capture_phase_and_clock();
        for(int corrupt=1;corrupt<=4;++corrupt)
            require(receive(transmission(winter,4,1,0.,false,corrupt)).empty(),"ALS162 invalid calendar accepted");
        require(receive(transmission(winter,2)).empty(),"ALS162 single full frame accepted");
        std::vector<float> none(190*rate);
        require(receive(none).empty(),"silence produced ALS162 time");
        for(std::size_t i=0;i<none.size();++i)none[i]=.18f*std::cos(2*std::numbers::pi*1000*i/rate);
        require(receive(none).empty(),"unmodulated carrier produced ALS162 time");
        std::mt19937 random(4521);std::normal_distribution<float> distribution(0,.1);
        for(auto& value:none)value=distribution(random);
        require(receive(none).empty(),"noise produced ALS162 time");
        auto broken=transmission(winter);
        std::fill(broken.begin()+120*rate,broken.begin()+121*rate,0.f);
        require(receive(broken).empty(),"ALS162 accepted a gap across confirmation");
        broken=transmission(winter);
        broken[120*rate+800]=std::numeric_limits<float>::quiet_NaN();
        require(receive(broken).empty(),"ALS162 accepted nonfinite input across confirmation");
        std::cout<<"ALS162 phase code, calendar, epochs and negative controls passed\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
