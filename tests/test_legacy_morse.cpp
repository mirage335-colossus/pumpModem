#include "datapump/legacy/modem.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include "legacy_recordings.hpp"
#include "legacy_morse_fixture.hpp"
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace datapump::legacy;
void check(bool ok,const char* reason) {if(!ok)throw std::runtime_error(reason);}
constexpr double pi=std::numbers::pi;

// Independent ITU timing fixture. Each pair is keyed duration followed by
// silence, in units of one dot. SOS TEST 73, including final word gap.
struct Run {unsigned on,off;};
constexpr Run fixture[]={
    {1,1},{1,1},{1,3},{3,1},{3,1},{3,3},{1,1},{1,1},{1,7},
    {3,3},{1,3},{1,1},{1,1},{1,3},{3,7},
    {3,1},{3,1},{1,1},{1,1},{1,3},
    {1,1},{1,1},{1,1},{3,1},{3,7}
};
// This fixture deliberately describes each actual mark separately, allowing
// the receiver test to avoid relying on its own transmitter.
std::vector<float> reference(double wpm,double frequency,bool noise,std::span<const Run> runs=fixture) {
    std::vector<float> out;
    const auto unit=static_cast<unsigned>(std::lround(sample_rate*1.2/wpm));
    std::mt19937 rng(20261218);
    std::normal_distribution<float> gaussian(0,.015f);
    double phase=0;
    auto append=[&](unsigned n,bool on) {
        for(unsigned i=0;i<n;++i) {
            const double env=on?std::min({1.,i/40.,(n-1-i)/40.}):0.;
            out.push_back(static_cast<float>(.7*env*std::sin(phase))+(noise?gaussian(rng):0.f));
            phase+=2*pi*frequency/sample_rate;
            if(phase>=2*pi)phase-=2*pi;
        }
    };
    append(4*unit,false);
    for(auto run:runs) {append(run.on*unit,true);append(run.off*unit,false);}
    return out;
}
std::string decode(const std::vector<float>& audio,double frequency=1500) {
    Config config;config.mode=Mode::morse;config.carrier_hz=frequency;
    std::string text;
    Receiver rx(config,[&](std::string_view s){text+=s;});
    for(std::size_t i=0;i<audio.size();) {
        const auto n=std::min<std::size_t>(137,audio.size()-i);
        rx.push(std::span(audio).subspan(i,n));i+=n;
    }
    return text;
}
std::vector<float> transmit(std::string text,double frequency=1500) {
    Config config;config.mode=Mode::morse;config.carrier_hz=frequency;
    Transmitter transmitter(config,std::move(text));
    std::vector<float> result;std::array<float,137> block{};
    while(const auto count=transmitter.read(block))
        result.insert(result.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
    return result;
}
struct Echo {unsigned delay;double gain;};
std::vector<float> acoustic(std::span<const float> dry,std::span<const Echo> echoes,double gain=1) {
    // A deterministic test channel, not a calibrated room or RF model.
    // Include the entire delayed tail and continuous noise after the final
    // letter. This must not depend on EOF to complete the last character.
    std::vector<float> result(dry.size()+sample_rate);
    std::mt19937 rng(7423);std::normal_distribution<float> noise(0,.001f);
    for(std::size_t n=0;n<result.size();++n) {
        double value=n<dry.size()?dry[n]:0;
        for(const auto echo:echoes)if(n>=echo.delay&&n-echo.delay<dry.size())
            value+=echo.gain*dry[n-echo.delay];
        result[n]=static_cast<float>(gain*value)+noise(rng);
    }
    return result;
}
void acoustic_paths() {
    constexpr Echo delayed[]{{320,.8}};
    constexpr Echo cancelling[]{{163,.8}};
    std::array<Echo,8> room{};
    for(unsigned i=0;i<room.size();++i)room[i]={128*(i+1),std::pow(.72,i+1)};
    for(const auto text:{"HELLO WORLD","CQ CQ DE K1ABC K","SOS TEST 73",
                         "E","T","EEE","TTT","AAAAAAAA",
                         "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789"}) {
        const auto dry=transmit(text);
        for(const auto echoes:{std::span<const Echo>{},std::span<const Echo>{delayed},
                              std::span<const Echo>{cancelling},std::span<const Echo>{room}}) {
            const auto actual=decode(acoustic(dry,echoes,.1));
            if(actual!=text)throw std::runtime_error("Morse acoustic path changed "+std::string(text)+" to "+actual);
        }
    }
    auto audio=transmit("HELLO CQ DE K1ABC 73");
    for(std::size_t n=0;n<audio.size();++n) {
        const double gain=.825+.175*std::sin(2*pi*n/(sample_rate*3.7));
        audio[n]=static_cast<float>(gain*audio[n]+.04*std::sin(2*pi*1650*n/sample_rate));
    }
    audio.resize(audio.size()+sample_rate);
    check(decode(audio)=="HELLO CQ DE K1ABC 73","Morse lost text under mild gain change and an adjacent tone");
    audio.assign(12*sample_rate,0);
    std::mt19937 rng(105);std::normal_distribution<float> noise(0,.001f);
    for(auto& value:audio)value=noise(rng);
    const auto dry=transmit("TEST FINAL E");
    auto received=acoustic(dry,delayed,.1);
    audio.insert(audio.end(),received.begin(),received.end());
    check(decode(audio)=="TEST FINAL E","Morse room noise poisoned acquisition or lost the final letter");
    std::vector<float> neighboring(12*sample_rate);
    for(std::size_t n=0;n<neighboring.size();++n)
        neighboring[n]=static_cast<float>(.15*std::sin(2*pi*1750*n/sample_rate));
    check(decode(neighboring).empty(),"An adjacent unkeyed tone produced Morse text");
}
void transmitter_timing() {
    Config config;config.mode=Mode::morse;config.carrier_hz=1500;
    std::string sent;
    Transmitter tx(config,"A E",[&](std::string_view s){sent+=s;});
    std::vector<float> audio;
    std::array<float,137> block{};
    for(;;) {
        const auto n=tx.read(block);
        if(!n)break;
        audio.insert(audio.end(),block.begin(),block.begin()+n);
    }
    check(sent=="A E","Morse TX callbacks lost original text");
    constexpr unsigned u=480;
    // A is dot, one unit gap, dash, seven units gap, E, and the local
    // application's observable transmission gap, including its guard.
    constexpr unsigned final_gap=sample_rate*12/10;
    check(audio.size()==13*u+final_gap,"Morse TX duration or final transmission gap mismatch");
    const auto energy=[&](unsigned begin,unsigned end) {
        double e=0;
        for(unsigned i=begin;i<end;++i)e+=audio[i]*audio[i];
        return e/(end-begin);
    };
    check(energy(50,u-50)>.2&&energy(u,2*u)<1e-10&&
          energy(2*u+50,5*u-50)>.2&&energy(5*u,12*u)<1e-10&&
          energy(12*u+50,13*u-50)>.2&&energy(13*u,13*u+final_gap)<1e-10,
          "Morse TX mark and space durations mismatch");
    check(decode(audio)=="A E","Morse TX/RX round trip mismatch");
    bool rejected=false;
    try {Transmitter bad(config,"bad~");}catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"Morse TX accepted an unsupported character");
}
void receiver_reference() {
    for(double speed:{8.,10.,12.,15.,20.,25.,30.,35.,40.,50.}) {
        auto audio=reference(speed,1512,true);
        const auto text=decode(audio);
        if(text!="SOS TEST 73")throw std::runtime_error("Morse independent timing fixture at "+std::to_string(speed)+" WPM: "+text);
    }
    constexpr Run dash_first[]={{3,3},{3,1},{3,1},{3,3},{3,1},{3,7},{1,7}};
    for(double speed:{8.,20.,40.}) {
        const auto text=decode(reference(speed,1512,true,dash_first));
        if(text!="TOM E")throw std::runtime_error("Morse dash-first fixture at "+std::to_string(speed)+" WPM: "+text);
    }
    for(unsigned i=0;i<9;++i) {
        std::mt19937 rng(i?4540+i:105);
        std::normal_distribution<float> noise(0,i?.03f:.05f);
        std::vector<float> audio(sample_rate*12);
        for(auto& s:audio)s=noise(rng);
        check(decode(audio,i?600.+73*(i-1):1500.).empty(),"Morse RX emitted text from noise alone");
    }
}
void cold_start() {
    for(double speed:{2.,3.,5.,8.,20.}) {
        for(std::string_view message:{"S","EEE","S EEE","SOS","K"}) {
            for(double inner:{1.8,2.1}) {
                const auto audio=morse_fixture::key(message,speed,{.inner_gap=inner}).pcm;
                const auto text=decode(audio,700);
                if(text!=message)throw std::runtime_error("Slow or hesitant Morse "+std::string(message)+
                    " at "+std::to_string(speed)+" WPM decoded as "+text);
            }
        }
    }
    // Short character and word pauses need the opposite adjustment.
    // Give the clock a run of ordinary element gaps to learn from.
    const auto close=morse_fixture::key("CQ CQ TEST SOS",18,{2.3,4.1}).pcm;
    check(decode(close,700)=="CQ CQ TEST SOS","Compressed Morse letter or word spacing lost");
    for(double speed:{5.,8.,45.,60.}) {
        for(std::string_view message:{"A","K","CQ","SOS","TTT SOS"}) {
            const auto text=decode(morse_fixture::key(message,speed).pcm,700);
            if(text!=message)throw std::runtime_error("Cold Morse "+std::string(message)+
                " at "+std::to_string(speed)+" WPM decoded as "+text);
        }
    }
    // Equal marks alone can support several clocks. No incompatible
    // character should be committed before the distinguishing suffix.
    for(double speed:{5.,60.}) {
        const auto audio=morse_fixture::key("TTT SOS",speed).pcm;
        const auto before=static_cast<std::size_t>((.5+18*1.2/speed)*sample_rate);
        const std::vector<float> prefix(audio.begin(),audio.begin()+static_cast<std::ptrdiff_t>(before));
        const auto decoded=decode(prefix,700);
        check(std::string_view("TTT").starts_with(decoded),
              "Morse committed an incompatible character before the timing became clear");
    }
    std::vector<float> carrier(3*sample_rate);
    for(std::size_t i=0;i<carrier.size();++i)
        carrier[i]=static_cast<float>(.7*std::sin(2*pi*700*i/sample_rate));
    check(decode(carrier,700).empty(),"An unkeyed carrier produced Morse text");
    // Moderately slow letter spacing still needs an ordinary word space.
    for(std::string_view text:{"GM OM","PSE K"})
        check(decode(morse_fixture::key(text,48,{4.2,7,true}).pcm,700)==text,
              "Morse joined words after an irregular character gap");
    // Long character and word gaps may be stretched independently of the
    // mark clock. A later transmission can have a different mark speed.
    auto stretched=morse_fixture::key("CQ SOS",20,{6,14,true}).pcm;
    check(decode(stretched,700)=="CQ SOS","Morse lost independently stretched hand spacing");
    auto next=morse_fixture::key("K A",45,{3,7,true}).pcm;
    stretched.insert(stretched.end(),next.begin(),next.end());
    check(decode(stretched,700)=="CQ SOS\nK A","Morse failed to reacquire after a pause and speed change");
}
void hand_timing() {
    // Durations below are in 10 ms ticks. Generate just the PCM, with no
    // speed, text or key-contact events supplied to the receiver.
    auto hear=[](std::span<const Run> runs){return decode(reference(120,1500,false,runs));};
    constexpr Run practice[]={{8,8},{8,8},{8,15},{24,11},{24,10},{24,18},{8,8},{8,8},{8,150}};
    check(hear(practice)=="SOS","Uneven pauses lost a practice group");
    // A valid question mark and colon must win over a possible second
    // interpretation. A tenth mark must not generate a partial SOS.
    constexpr Run question[]={{8,8},{8,8},{24,13},{24,8},{8,8},{8,150}};
    constexpr Run colon[]={{24,8},{24,8},{24,13},{8,8},{8,8},{8,150}};
    constexpr Run overflow[]={{8,8},{8,8},{8,8},{24,8},{24,8},{24,8},{8,8},{8,8},{8,8},{8,150}};
    check(hear(question)=="?"&&hear(colon)==":"&&hear(overflow)=="?",
          "Morse manufactured a split in punctuation or an overlong run");
    // Letter gaps consistently shorter after a dash. Establish the
    // difference with unambiguous pairs, then shorten just those pauses.
    std::vector<Run> pairs;
    for(int i=0;i<10;++i) {
        pairs.insert(pairs.end(),{{10,10},{30,i<6?26u:17u},{30,10},{10,32}}); // AN
    }
    pairs.back().off=150;
    check(hear(pairs)=="ANANANANANANANANANAN","Failed to follow different pauses after dots and dashes");
    // A short ordinary word with multiple boundaries precedes the
    // first, equally compressed, word pause.
    check(decode(morse_fixture::key("TEST TEST",20,{2.3,4.1}).pcm,700)=="TEST TEST",
          "Lost the first short word between compressed letters");
    // Two short marks separated by their own length could also be two
    // faster Ts. The next word starts just beyond seven mark lengths.
    // Keeping the tentative clock forever would turn the entire line into Ts.
    constexpr Run slow_prefix[]={{23,23},{22,185},{25,22},{72,66},{88,22},{91,320}};
    check(decode(reference(240,1500,false,slow_prefix))=="I AM",
          "Committed to a fast dash clock before disambiguating the initial dots");
    check(decode(morse_fixture::key("I SPENT THE",25,{2.3,4.1}).pcm,700)=="I SPENT THE",
          "Uniform dot prefix hid a compressed word or merged the subsequent letters");
    for(auto text:{"EEE","S","S EEE"})
        check(decode(morse_fixture::key(text,25).pcm,700)==text,"Dot-only timing changed at a fractional hop");
}
void message_separation() {
    // More than twelve dots but under one second. Relearn the speed
    // without introducing a spurious line break at delayed acquisition.
    auto quick=morse_fixture::key("CQ",20);
    quick.pcm.resize(quick.ends.back()+sample_rate*8/10);
    const auto slow=morse_fixture::key("TEST",10,{.lead=0});
    quick.pcm.insert(quick.pcm.end(),slow.pcm.begin(),slow.pcm.end());
    check(decode(quick.pcm,700)=="CQ TEST","Morse retained a stale clock or started a new line too soon");
    for(const auto tail:{"FIRST MESSAGE","FIRST MESSAGE  \n"}) {
        auto audio=transmit(tail);
        const auto next=transmit("SECOND MESSAGE");
        audio.insert(audio.end(),next.begin(),next.end());
        check(decode(audio)=="FIRST MESSAGE\nSECOND MESSAGE","Morse back-to-back transmissions did not start a new row");
    }
    constexpr Echo ringing[]{{320,.8}};
    for(unsigned offset:{0u,17u,39u}) {
        std::vector<float> audio(offset,0);
        const auto first=transmit("FIRST MESSAGE"),next=transmit("SECOND MESSAGE");
        audio.insert(audio.end(),first.begin(),first.end());
        audio.insert(audio.end(),next.begin(),next.end());
        const auto received=acoustic(audio,ringing,.1);
        check(decode(received)=="FIRST MESSAGE\nSECOND MESSAGE","Morse reflected back-to-back transmissions lost their boundary");
    }
    for(const auto pause:{2u,12u}) {
        auto audio=transmit("FIRST MESSAGE");
        audio.resize(audio.size()+pause*sample_rate);
        const auto next=transmit("SECOND MESSAGE");
        audio.insert(audio.end(),next.begin(),next.end());
        check(decode(audio)=="FIRST MESSAGE\nSECOND MESSAGE","Morse separate transmissions did not start a new row");
    }
    // A different operator can be much quieter on exactly the same
    // carrier. The previous call's peak must not swallow their prefix.
    for(float gain:{.1f,.01f}) {
        auto audio=transmit("CQ CQ DE K1ABC");
        auto reply=transmit("RADIO");
        for(auto& sample:reply)sample*=gain;
        audio.insert(audio.end(),reply.begin(),reply.end());
        check(decode(audio)=="CQ CQ DE K1ABC\nRADIO","Morse lost the quieter reply after idle");
    }
    // An ordinary seven-dot word gap remains a space. Even the 8 WPM
    // fixture has a word gap longer than one second.
    for(double speed:{8.,20.,50.})
        check(decode(reference(speed,1500,false))=="SOS TEST 73","Morse ordinary word spacing created a new message");
    for(const auto& speeds:{std::pair{8.,40.},std::pair{40.,8.}}) {
        auto audio=reference(speeds.first,1500,false);
        audio.resize(audio.size()+2*sample_rate);
        const auto next=reference(speeds.second,1500,false);
        audio.insert(audio.end(),next.begin(),next.end());
        check(decode(audio)=="SOS TEST 73\nSOS TEST 73","Morse new transmission retained the previous sender's speed");
    }
}
void wikipedia_stress() {
    // Full independent multi-station recording. Its attribution and the
    // CC BY-SA terms live beside the derived fixture. These are partial
    // decoder observations, not an oracle transcript for the entire clip.
    auto audio=legacy_test::wikipedia_cw();
    audio.resize(audio.size()+sample_rate);
    const auto primary=decode(audio,1607.4),secondary=decode(audio,1999.);
    check(primary.find("K9JM 228 U")!=std::string::npos&&primary.find("69 NM")!=std::string::npos&&
        primary.find("K5TQ")!=std::string::npos,"Independent Wikipedia Morse primary partial reception regressed");
    check(secondary.find("NR 308 A K7NT")!=std::string::npos&&secondary.find("EWA")!=std::string::npos,
        "Independent Wikipedia Morse secondary partial reception regressed");
    check(primary.size()<1024&&secondary.size()<1024,"Independent Morse recording caused excessive decoded output");
}
void simultaneous_stations() {
    // Independent 35 WPM source and the actual 20 WPM transmitter. First
    // marks coincide or the slower station joins an ongoing transmission.
    // Neither receiver is supplied a message, speed or onset time.
    for(double spacing:{95.,200.,350.})for(double gain:{.5,.25})for(unsigned delay:{0u,5600u}) {
        auto slow=transmit("WEAK SIGNAL 73",1500),fast=reference(35.,1500+spacing,false);
        const auto normalize=[](std::vector<float>& pcm) {
            float peak=0;for(float value:pcm)peak=std::max(peak,std::abs(value));
            for(auto& value:pcm)value/=peak;
        };
        normalize(slow);normalize(fast);
        const unsigned lead=4*274+delay; // Four 35 WPM dots, as reference().
        std::vector<float> mixed(std::max(slow.size()+lead,fast.size())+sample_rate);
        std::mt19937 rng(571);std::normal_distribution<float> noise(0,.001f);
        for(auto& value:mixed)value=noise(rng);
        for(std::size_t i=0;i<fast.size();++i)mixed[i]+=.5f*fast[i];
        for(std::size_t i=0;i<slow.size();++i)mixed[i+lead]+=static_cast<float>(gain)*slow[i];
        check(decode(mixed,1500)=="WEAK SIGNAL 73","Controlled simultaneous slow Morse message changed");
        check(decode(mixed,1500+spacing)=="SOS TEST 73","Controlled simultaneous fast Morse message changed");
    }
}
}
int main() {
    try {transmitter_timing();receiver_reference();cold_start();hand_timing();acoustic_paths();message_separation();wikipedia_stress();simultaneous_stations();std::cout<<"Morse timing, acoustic paths, independent recording and receive checks passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
