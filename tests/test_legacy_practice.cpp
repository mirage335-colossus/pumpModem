#include "datapump/legacy/practice.hpp"
#include "datapump/legacy/modem.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using datapump::legacy::MorsePractice;
using namespace std::chrono_literals;
namespace {
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
void straight_key() {
    MorsePractice practice;
    practice.configure(20,700); // 60 ms dot
    const auto start=MorsePractice::Clock::time_point{1s};
    practice.key(true,start);
    practice.key(true,start+20ms); // Keyboard repeat is ignored.
    require(practice.down(),"Key did not stay down");
    practice.key(false,start+60ms);
    practice.key(false,start+70ms);
    require(practice.marks()==".","Dot timing");
    practice.key(true,start+120ms);
    practice.key(false,start+300ms);
    require(practice.marks()==".-","Dash timing");
    practice.tick(start+450ms);
    require(practice.text()=="A"&&practice.marks().empty(),"Letter spacing");
    practice.key(true,start+660ms);
    practice.key(false,start+720ms);
    practice.tick(start+900ms);
    require(practice.text()=="A E","Word spacing");
    practice.tick(start+3s);
    require(practice.text()=="A E","Idle must not append trailing spaces");
}
void explicit_elements() {
    MorsePractice practice;
    const auto start=MorsePractice::Clock::time_point{1s};
    practice.element(false,start);
    practice.element(true,start+60ms);
    practice.tick(start+210ms);
    require(practice.text()=="A","Explicit elements");
    practice.element(true,start+500ms);
    practice.tick(start+650ms);
    require(practice.text()=="A T","Explicit word gap");
    practice.clear();
    require(practice.text().empty()&&practice.marks().empty()&&!practice.down(),"Clear");
    for(int i=0;i<12;++i)practice.element(false,start+10ms*i);
    practice.tick(start+300ms);
    require(practice.text()=="?","Oversized mark sequence must remain bounded");
}
void safety() {
    MorsePractice practice;
    bool rejected=false;
    try {practice.configure(0,700);}catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"Invalid speed");
    rejected=false;
    try {practice.configure(20,0);}catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"Invalid tone");
    const auto start=MorsePractice::Clock::time_point{1s};
    practice.key(true,start);
    practice.tick(start+4s);
    require(!practice.down()&&practice.text().empty()&&practice.marks().empty(),"Watchdog release");
    practice.start_audio("");
    require(!practice.audio_active()&&!practice.error().empty(),"Missing device must fail closed");
    practice.stop_audio();
    practice.configure(30,600);
}
void fast_keying() {
    MorsePractice practice;
    practice.configure(60,700); // 20 ms dot
    const auto start=MorsePractice::Clock::time_point{1s};
    practice.key(true,start);
    practice.key(false,start+20ms);
    practice.key(true,start+40ms);
    practice.key(false,start+100ms);
    practice.tick(start+150ms);
    require(practice.text()=="A","Fast straight-key elements");
    practice.clear();
    // Explicit elements may arrive in one UI event batch.
    practice.element(false,start);
    practice.element(true,start);
    practice.element(false,start);
    practice.tick(start+50ms);
    require(practice.text()=="R","Rapid explicit elements");
    // A new press immediately after clearing must belong to the new text.
    practice.key(true,start+100ms);
    practice.clear();
    practice.key(true,start+101ms);
    practice.key(false,start+121ms);
    practice.tick(start+171ms);
    require(practice.text()=="E"&&!practice.down(),"Fresh key after clear");
}
void observed_pcm() {
    MorsePractice practice;
    practice.configure(20,700);
    const auto start=MorsePractice::Clock::time_point{1s};
    std::vector<float> pcm;
    std::vector<unsigned> boundaries;
    auto end=start;
    practice.observe([&](std::span<const float> samples,std::uint32_t rate,MorsePractice::Clock::time_point at) {
        if(samples.empty()) {boundaries.push_back(rate);return;}
        require(rate==8000&&at>=end,"Practice PCM has an invalid time or rate");
        end=at;
        pcm.insert(pcm.end(),samples.begin(),samples.end());
    },start);
    practice.tick(start+500ms);
    practice.key(true,start+500ms);
    practice.key(false,start+560ms);
    practice.key(true,start+620ms);
    practice.key(false,start+800ms);
    practice.tick(start+1100ms);
    require(pcm.size()==8800&&boundaries==std::vector<unsigned>{8000},"Silent PCM duration");
    const auto audible=[](float x){return std::abs(x)>.01f;};
    const auto has_tone=[&](std::size_t first,std::size_t last) {
        return std::ranges::any_of(std::span(pcm).subspan(first,last-first),audible);
    };
    require(!has_tone(0,3900)&&has_tone(4000,4450)&&!has_tone(4520,4900)&&
            has_tone(4960,6350)&&!has_tone(6440,8800),"Practice PCM lost marks or gaps");
    // The live receiver needs a short sequence to acquire timing. Supply
    // more marks and a final quiet interval through the same observer.
    auto at=start+1100ms;
    for(const std::string marks:{"-.-.","--.-"}) {
        for(char mark:marks) {
            practice.element(mark=='-',at);
            at+=mark=='-'?240ms:120ms;
        }
        at+=120ms;
    }
    practice.tick(at+1500ms);
    std::string decoded;
    datapump::legacy::Receiver receiver({datapump::legacy::Mode::morse,700},
        [&](std::string_view text){decoded+=text;});
    for(std::size_t at=0;at<pcm.size();at+=80)
        receiver.push(std::span(pcm).subspan(at,std::min<std::size_t>(80,pcm.size()-at)));
    if(decoded.find("A CQ")==std::string::npos)
        throw std::runtime_error("The live Morse decoder recovered practice audio as ["+decoded+"]");
    practice.observe({},at+1500ms);
    require(boundaries==std::vector<unsigned>({8000,0}),"Disabling observation did not end the segment");
}
void observation_resets() {
    MorsePractice practice;
    const auto start=MorsePractice::Clock::time_point{1s};
    std::vector<unsigned> boundaries;
    std::vector<float> pcm;
    practice.observe([&](std::span<const float> samples,std::uint32_t rate,auto) {
        if(samples.empty())boundaries.push_back(rate);
        else pcm.insert(pcm.end(),samples.begin(),samples.end());
    },start);
    practice.key(true,start+10ms);
    practice.clear();
    practice.tick(start+100ms);
    practice.tick(start+150ms);
    require(boundaries==std::vector<unsigned>({8000,0,8000})&&
            std::ranges::all_of(pcm,[](float x){return x==0;}),"Clear retained old practice audio");
    practice.configure(30,900);
    practice.element(false,start+200ms);
    practice.tick(start+400ms);
    require(boundaries==std::vector<unsigned>({8000,0,8000,0,8000}),"Pitch change did not reset observation");
    practice.tick(start+4s);
    require(boundaries==std::vector<unsigned>({8000,0,8000,0,8000,0,8000}),"Long stall did not mark a gap");
    practice.observe({},start+4s);
}
}
int main() {
    try {straight_key();explicit_elements();safety();fast_keying();observed_pcm();observation_resets();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Legacy Morse practice checks passed\n";
}
