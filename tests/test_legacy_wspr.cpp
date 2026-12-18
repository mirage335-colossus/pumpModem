#include "datapump/legacy/lowfer.hpp"
#include "datapump/legacy/wspr.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace datapump::legacy;
// Independent channel symbols printed by WSJT-X 2.7.0 wsprcode.
constexpr std::string_view k1abc=
    "330020001020131222100323133220200032012322002232110233210221"
    "321222033030301210212032132003323032203020201023021112330231"
    "212221332000010320132222202332323320031222";
constexpr std::string_view k3siw=
    "312022021200133020102303133002200212030122022032112213230201"
    "303022031030303030232210132201121232203002001203021110330231"
    "230201112002212320132002220332123122233222";
constexpr std::string_view g4jnt=
    "332000001020333222100121113022220030032302022210112033010001"
    "101220213212301010032010110223123010223002023203001312132231"
    "210201332220032322310220222132121120031022";
static_assert(k1abc.size()==162&&k3siw.size()==162&&g4jnt.size()==162);

struct Reports {
    std::vector<std::pair<double,std::string>> entries;
    auto observer() {
        return [this](double hz,std::string_view label) {
            if(label.starts_with("WSPR"))entries.emplace_back(hz,label);
        };
    }
    void expect(double center,std::string_view message) const {
        const auto found=std::count_if(entries.begin(),entries.end(),[&](const auto& item) {
            return item.second==message&&std::abs(item.first-center)<.26;
        });
        if(found!=1) {
            for(const auto& [hz,text]:entries)std::cerr<<hz<<" "<<text<<"\n";
            throw std::runtime_error("Missing, mistuned or duplicated "+std::string(message));
        }
    }
};
void waveform(bool slow,double start,double center,double drift,bool inverse) {
    Reports reports;
    LowferDecoder decoder(reports.observer());
    const auto tones=slow?k3siw:k1abc;
    const double spacing=12000./(slow?65536.:8192.);
    const double duration=162/spacing;
    std::mt19937 random(1968);
    std::normal_distribution<float> noise(0.f,.018f);
    double phase=0;
    std::array<float,1237> samples{};
    const auto count=static_cast<std::size_t>((start+duration+1.25)*8000);
    for(std::size_t n=0;n<count;n+=samples.size()) {
        auto block=std::span(samples).first(std::min(samples.size(),count-n));
        for(std::size_t k=0;k<block.size();++k) {
            const double t=(n+k)/8000.-start;
            block[k]=noise(random);
            if(t<0||t>=duration)continue;
            const auto symbol=static_cast<std::size_t>(t*spacing);
            const double hz=center+(tones[symbol]-'0'-1.5)*(inverse?-spacing:spacing)+drift*(t/duration-.5);
            phase+=2*std::numbers::pi*hz/8000.;
            block[k]+=static_cast<float>(.3*std::sin(phase));
        }
        decoder.push(block);
    }
    reports.expect(center+drift*(32./162.-.5),slow?"WSPR-15 sync only":"WSPR-2 sync only");
    reports.expect(center,slow?"WSPR-15 K3SIW EN51 30 dBm":"WSPR-2 K1ABC FN42 37 dBm");
    if(reports.entries.size()!=2)throw std::runtime_error("Unexpected WSPR waveform labels");
}
void simultaneous() {
    Reports reports;
    WsprDecoder decoder(reports.observer());
    for(int step=0;step<900;++step) {
        const double symbol=(step-9)*3./16.;
        if(symbol<0||symbol>=162) {decoder.spectrum(4096,{});continue;}
        const auto i=static_cast<std::size_t>(symbol);
        const auto f=[&](double hz,int value){return hz+(value-1.5)*12000/8192;};
        std::array<double,3> peaks{897.1,f(1532.72,(g4jnt[i]-'0')^((i==7||i==65)?2:0)),
                                  f(2057.3,3-(k1abc[i]-'0'))};
        decoder.spectrum(4096,peaks);
    }
    reports.expect(1532.72,"WSPR-2 G4JNT IO90 23 dBm");
    reports.expect(2057.3,"WSPR-2 K1ABC FN42 37 dBm");
    if(reports.entries.size()!=4)throw std::runtime_error("Unexpected overlapping WSPR labels");
}
void erased_anchor() {
    for(int size:{4096,65536})for(int missing:{5,7,56,58,154,156}) {
        Reports reports;
        WsprDecoder decoder(reports.observer());
        for(int step=0;step<900;++step) {
            const double symbol=(step-9)*3./16.;
            if(symbol<0||symbol>=162||static_cast<int>(symbol)==missing) {
                decoder.spectrum(size,{});continue;
            }
            const auto i=static_cast<std::size_t>(symbol);
            const double spacing=12000./(size==4096?8192:65536);
            const std::array<double,1> peak{1412.+(k1abc[i]-'0'-1.5)*spacing};
            decoder.spectrum(size,peak);
        }
        const std::string mode=size==4096?"WSPR-2":"WSPR-15";
        reports.expect(1412.,mode+" sync only");
        reports.expect(1412.,mode+" K1ABC FN42 37 dBm");
        if(reports.entries.size()!=2)throw std::runtime_error("Unexpected WSPR anchor labels");
    }
}
void negative() {
    Reports reports;
    WsprDecoder decoder(reports.observer());
    std::mt19937 rng(42);
    for(int step=0;step<2000;++step) {
        const std::array<double,4> peaks{1300.,1800.+(rng()%4)*12000./8192.,
            1560.+(step%2)*12000./65536.,2100.+(rng()%4)*12000./65536.};
        for(auto n:{4096,65536})decoder.spectrum(n,peaks);
    }
    if(!reports.entries.empty())throw std::runtime_error("Unrelated tones acquired WSPR");
    for(int step=0;step<900;++step) {
        const double symbol=(step-9)*3./16.;
        if(symbol<0||symbol>=162) {decoder.spectrum(4096,{});continue;}
        const auto i=static_cast<std::size_t>(symbol);
        const int damaged=(g4jnt[i]-'0')^(i%3==0?2:0);
        const std::array<double,1> peak{1700.+damaged*12000./8192.};
        decoder.spectrum(4096,peak);
    }
    if(reports.entries.size()!=1||reports.entries.front().second!="WSPR-2 sync only")
        throw std::runtime_error("Damaged convolutional frame supplied a WSPR payload");
}
}
int main() {
    try {
        simultaneous();erased_anchor();negative();
        waveform(false,2.237,1152.72,1.9,false);
        waveform(true,3.822,1537.29,-.21,true);
        std::cout<<"Legacy strong WSPR checks passed\n";
    }catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
