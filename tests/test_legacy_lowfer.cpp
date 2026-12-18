#include "datapump/legacy/lowfer.hpp"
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
#include <utility>
#include <vector>

using datapump::legacy::LowferDecoder;
namespace {
struct Observation {double frequency;std::string text;};
struct Run {double seconds,frequency,gain=.2;};
// Separate timing fixture for CQ, without using the Data Pump transmitter.
// The Morse marks are -.-. --.-, with a three-dot letter boundary.
constexpr std::array cq_marks{3,1,3,1,3,3,1,3};
std::vector<Run> qrss(double dot,double carrier) {
    std::vector<Run> runs{{2,0}};
    for(std::size_t i=0;i<cq_marks.size();++i) {
        runs.push_back({dot*cq_marks[i],carrier});
        runs.push_back({dot*(i==3?3:i==7?5:1),0});
    }
    return runs;
}
std::vector<Run> dfcw(double dot,double carrier,double shift,bool inverse=false) {
    std::vector<Run> runs{{3,0}};
    for(std::size_t i=0;i<cq_marks.size();++i) {
        const bool high=(cq_marks[i]==3)!=inverse;
        runs.push_back({dot,carrier+(high?shift/2:-shift/2)});
        runs.push_back({dot*(i==3?1:i==7?2:1./3),0});
    }
    return runs;
}
std::vector<Run> fskcw(double dot,double carrier,double shift,bool inverse=false) {
    const double key=carrier+(inverse?-shift/2:shift/2);
    const double rest=carrier+(inverse?shift/2:-shift/2);
    std::vector<Run> runs{{2,0},{dot,rest}};
    for(std::size_t i=0;i<cq_marks.size();++i) {
        runs.push_back({dot*cq_marks[i],key});
        runs.push_back({dot*(i==3?3:i==7?5:1),rest});
    }
    return runs;
}
std::vector<Observation> receive(const std::vector<Run>& runs,double noise=0,std::size_t chunk=317) {
    std::vector<Observation> observations;
    LowferDecoder decoder([&](double f,std::string_view text) {
        if(observations.size()>=256)throw std::runtime_error("Unbounded LowFER announcements");
        observations.push_back({f,std::string(text)});
    });
    std::vector<float> buffer(chunk);
    std::mt19937 rng(731992);
    std::normal_distribution<float> gaussian(0,static_cast<float>(std::max(noise,1e-9)));
    double phase=0;
    for(const auto& run:runs) {
        auto remaining=static_cast<std::size_t>(std::llround(run.seconds*8000));
        while(remaining) {
            const auto n=std::min(remaining,buffer.size());
            for(std::size_t i=0;i<n;++i) {
                buffer[i]=(run.frequency?static_cast<float>(run.gain*std::sin(phase)):0.f)+(noise?gaussian(rng):0.f);
                phase+=2*std::numbers::pi*run.frequency/8000;
                if(phase>=2*std::numbers::pi)phase-=2*std::numbers::pi;
            }
            decoder.push(std::span(buffer).first(n));remaining-=n;
        }
    }
    return observations;
}
void require(bool value,const std::string& reason) {if(!value)throw std::runtime_error(reason);}
void exact(const std::vector<Observation>& found,std::string_view family,double frequency,bool inverse=false) {
    bool complete=false;
    for(const auto& observation:found) {
        if(!observation.text.starts_with("QRSS")&&!observation.text.starts_with("DFCW")&&!observation.text.starts_with("FSK/CW"))continue;
        require(observation.text.starts_with(family),"Slow signal manufactured a second decoded format: "+observation.text);
        const std::string needle=inverse?(family=="FSK/CW"?"low=key CQ":"high=dot CQ"):" CQ";
        const auto where=observation.text.find(needle);
        const auto length=needle.size();
        const bool exact_text=where!=std::string::npos&&
            (where+length==observation.text.size()||observation.text.substr(where+length).starts_with(" or "));
        if(exact_text&&std::abs(observation.frequency-frequency)<1.)complete=true;
    }
    if(complete)return;
    for(const auto& observation:found)std::cerr<<observation.frequency<<" "<<observation.text<<'\n';
    throw std::runtime_error("Missing complete "+std::string(family)+" CQ near "+std::to_string(frequency));
}
bool decoded(const std::vector<Observation>& observations) {
    return std::any_of(observations.begin(),observations.end(),[](const auto& o) {
        return o.text.starts_with("QRSS")||o.text.starts_with("DFCW")||o.text.starts_with("FSK/CW");
    });
}
void positive_cases() {
    exact(receive(qrss(1,733.27)),"QRSS",733.27);
    exact(receive(qrss(3,1702.43),.04,2111),"QRSS",1702.43);
    auto weak=qrss(3,733.27);
    for(auto& run:weak)run.gain=.03;
    exact(receive(weak,.1),"QRSS",733.27);
    exact(receive(qrss(10,2817.15),.03),"QRSS",2817.15);
    exact(receive(qrss(30,399.73)),"QRSS",399.73);
    exact(receive(dfcw(3,1150.23,4.2),.02),"DFCW",1150.23);
    exact(receive(dfcw(10,2407.31,2.5),.02,487),"DFCW",2407.31);
    exact(receive(dfcw(30,1702.27,.5),.005),"DFCW",1702.27);
    exact(receive(dfcw(3,1150.23,4.2,true)),"DFCW",1150.23,true);
    exact(receive(fskcw(3,1217.23,4.2),.02),"FSK/CW",1217.23);
    exact(receive(fskcw(3,1217.23,4.2,true)),"FSK/CW",1217.23,true);
    const auto shared=receive(dfcw(3,1150.23,3.2));
    exact(shared,"DFCW",1150.23);
    require(std::count_if(shared.begin(),shared.end(),[](const auto& o){return o.text.starts_with("DFCW");})==1,
            "Overlapping spectral apertures repeated one DFCW decode");
    auto repeated=qrss(3,1702.43);
    repeated.push_back({45,0});
    const auto faster=qrss(1,1702.43);
    repeated.insert(repeated.end(),faster.begin(),faster.end());
    const auto reports=receive(repeated);
    require(std::any_of(reports.begin(),reports.end(),[](const auto& o){return o.text.starts_with("QRSS3 ")&&o.text.ends_with(" CQ");})&&
            std::any_of(reports.begin(),reports.end(),[](const auto& o){return o.text.starts_with("QRSS1 ")&&o.text.ends_with(" CQ");}),
            "A later slow station could not acquire a new dot clock");
    for(const double gain:{.2,.12,.06}) {
        std::vector<Run> changed{{12,1702.43,.6},{1,0}};
        auto weaker=qrss(3,1702.43);
        for(auto& run:weaker)run.gain=gain;
        changed.insert(changed.end(),weaker.begin(),weaker.end());
        exact(receive(changed),"QRSS",1702.43);
    }
}
void overlapping_carriers() {
    std::vector<Observation> found;
    LowferDecoder decoder([&](double f,std::string_view s){found.push_back({f,std::string(s)});});
    std::array<float,619> buffer{};
    double a=0,b=0;
    for(const auto& run:qrss(3,1447.65)) {
        auto remaining=static_cast<std::size_t>(std::llround(run.seconds*8000));
        while(remaining) {
            const auto n=std::min(remaining,buffer.size());
            for(std::size_t i=0;i<n;++i) {
                buffer[i]=run.frequency?static_cast<float>(.2*std::sin(a)+.2*std::sin(b)):0.f;
                a+=2*std::numbers::pi*1447.65/8000;
                b+=2*std::numbers::pi*1451.85/8000;
                if(a>=2*std::numbers::pi)a-=2*std::numbers::pi;
                if(b>=2*std::numbers::pi)b-=2*std::numbers::pi;
            }
            decoder.push(std::span(buffer).first(n));remaining-=n;
        }
    }
    require(std::none_of(found.begin(),found.end(),[](const auto& o){return o.text.starts_with("DFCW");}),
            "Two simultaneous keyed carriers generated DFCW text");
    exact(found,"QRSS",1447.65);exact(found,"QRSS",1451.85);
}
void bounded_activity() {
    std::vector<Observation> found;
    LowferDecoder decoder([&](double f,std::string_view s){found.push_back({f,std::string(s)});});
    std::array<float,2048> buffer{};
    std::array<double,13> phases{};
    std::size_t remaining=static_cast<std::size_t>(216.6*8000);
    while(remaining) {
        const auto n=std::min(remaining,buffer.size());
        for(std::size_t i=0;i<n;++i) {
            double value=0;
            for(std::size_t j=0;j<phases.size();++j) {
                value+=.008*std::sin(phases[j]);
                phases[j]+=2*std::numbers::pi*(880.+18.3*static_cast<double>(j))/8000;
                if(phases[j]>=2*std::numbers::pi)phases[j]-=2*std::numbers::pi;
            }
            buffer[i]=static_cast<float>(value);
        }
        decoder.push(std::span(buffer).first(n));remaining-=n;
    }
    require(!found.empty()&&found.size()<=8&&!decoded(found),
            "A multi-line signal flooded generic carrier observations");
}
void negative_cases() {
    require(receive({{90,0}},.1).empty(),"Noise generated LowFER observations");
    require(!decoded(receive({{45,1500}})),"A steady tone generated Morse text");
    require(!decoded(receive(qrss(.06,1500))),"Ordinary Morse was labelled QRSS");
    std::vector<Run> ambiguous;
    for(int i=0;i<12;++i) {ambiguous.push_back({3,1500});ambiguous.push_back({9,0});}
    require(!decoded(receive(ambiguous)),"An unidentifiable dot/dash clock fabricated text");
    std::vector<Run> fsk;
    for(int i=0;i<24;++i)fsk.push_back({3,i%2?1498.:1502.});
    require(!decoded(receive(fsk)),"FSK without Morse spaces generated DFCW text");
    std::vector<Run> irregular{{2,0}};
    for(int i=0;i<15;++i) {
        irregular.push_back({.7+(i*17%11)*.42,1500});
        irregular.push_back({.8+(i*13%7)*.36,0});
    }
    require(!decoded(receive(irregular)),"Irregular keying generated Morse text");
    const auto quiet=receive({{1,1500},{1,0},{1,1500},{1,0},{1,1500},{91,0}});
    require(quiet.size()==1&&quiet.front().text=="Slow keyed carrier - unclassified",
            "Completed slow marks produced recurring alerts in silence");
    unsigned emitted=0;
    LowferDecoder invalid([&](double,std::string_view){++emitted;});
    std::array<float,137> input{};
    for(std::size_t i=0;i<input.size();++i)input[i]=i%2?std::numeric_limits<float>::quiet_NaN():std::numeric_limits<float>::infinity();
    for(unsigned i=0;i<1000;++i)invalid.push(input);
    require(!emitted,"Nonfinite samples generated LowFER observations");
}
}
int main() {
    try {
        positive_cases();overlapping_carriers();bounded_activity();negative_cases();
        std::cout<<"Legacy LowFER QRSS, DFCW and activity checks passed\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
