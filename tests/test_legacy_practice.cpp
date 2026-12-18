#include "datapump/legacy/practice.hpp"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>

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
}
int main() {
    try {straight_key();explicit_elements();safety();fast_keying();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Legacy Morse practice checks passed\n";
}
