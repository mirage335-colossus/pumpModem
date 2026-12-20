#include "datapump/legacy/practice.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/browser.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <initializer_list>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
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
    // Follow the same timed phrase as a sending check, in ordinary
    // Classic practice. Counting from key-down splits C after its dash.
    for(const unsigned speed:{20u,40u}) {
        MorsePractice fixed;
        fixed.configure(speed,700);
        auto at=MorsePractice::Clock::time_point{1s};
        const auto dot=std::chrono::milliseconds(1200/speed);
        for(char c:std::string_view("-.-. --.-/- . ... -")) {
            if(c==' ')at+=2*dot;
            else if(c=='/')at+=6*dot;
            else {fixed.element(c=='-',at);at+=dot*(c=='-'?4:2);}
        }
        fixed.tick(at+2*dot);
        require(fixed.text()=="CQ TEST","Fixed Classic practice split correct words outside a check");
    }
    MorsePractice practice;
    const auto start=MorsePractice::Clock::time_point{1s};
    practice.element(false,start);
    practice.element(true,start+60ms);
    // The second tap queues a dash from 120 to 300 ms. It cannot
    // complete the letter until a further 150 ms of quiet.
    practice.tick(start+210ms);
    require(practice.text().empty()&&practice.marks()==".-","A committed during its dash");
    practice.tick(start+450ms);
    require(practice.text()=="A","Explicit elements");
    practice.element(true,start+720ms);
    practice.tick(start+1050ms);
    require(practice.text()=="A T","Explicit word gap");
    practice.clear();
    require(practice.text().empty()&&practice.marks().empty()&&!practice.down(),"Clear");
    for(int i=0;i<12;++i)practice.element(false,start+10ms*i);
    practice.tick(start+1530ms); // Twelve dots with eleven gaps, plus 2.5 dots of quiet.
    require(practice.text()=="?","Oversized mark sequence must remain bounded");
}
void blind_elements() {
    using namespace datapump::legacy;
    // A fresh browser gets only audio. Exercise short, uniform and mixed
    // groups in isolation, without a known clock or a following character.
    // A much louder out-of-band tone dominates the square-law spectrum.
    struct Exercise {std::string_view marks,expected;};
    for(const auto& [marks,expected]:{Exercise{"..","I"},Exercise{"--","M"},
            Exercise{"...","S"},Exercise{"---","O"},Exercise{"....","H"},
            Exercise{"-----","0"},Exercise{"..-.","F"},Exercise{"-..-","X"}}) {
        MorsePractice key;
        key.configure_auto(750);
        auto at=MorsePractice::Clock::time_point{1s};
        std::vector<float> pcm;
        key.observe([&](auto part,auto,auto){pcm.insert(pcm.end(),part.begin(),part.end());},at);
        at+=850ms;
        for(char mark:marks) {
            key.element(mark=='-',at);
            at+=65ms;
            key.tick(at);
        }
        for(int i=1;i<=30;++i)key.tick(at+i*100ms);
        key.observe({},at+3s);
        std::mt19937 random(2725);
        std::normal_distribution<float> noise(0,.002f);
        for(std::size_t i=0;i<pcm.size();++i)
            pcm[i]=.25f*pcm[i]+noise(random)+static_cast<float>(.30*std::sin(2*std::numbers::pi*114*i/sample_rate));
        std::string heard;
        SignalBrowser browser(1,[&](Config c,std::string_view text){
            if(c.mode==Mode::morse&&std::abs(c.carrier_hz-750)<5)heard+=text;
        });
        // Leave capture open. A waterfall cannot wait for EOF.
        for(std::size_t i=0;i<pcm.size();i+=317)
            browser.push(std::span(pcm).subspan(i,std::min<std::size_t>(317,pcm.size()-i)));
        if(key.text()!=expected||heard!=expected)
            throw std::runtime_error("Cold button group "+std::string(marks)+" gave key ["+key.text()+"] and blind ["+heard+"]");
    }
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
void inverted_mark() {
    const auto start=MorsePractice::Clock::time_point{1s};
    MorsePractice practice;
    practice.configure(20,700);
    std::vector<float> pcm;
    practice.observe([&](auto block,auto,auto) {pcm.insert(pcm.end(),block.begin(),block.end());},start);
    practice.begin_inverted_mark(start);
    for(int ms=500;ms<=12000;ms+=500)practice.tick(start+std::chrono::milliseconds(ms));
    require(practice.down(),"Inverted mark expired while serviced");
    practice.begin_inverted_mark(start+12000ms); // Duplicate press must not restart it.
    practice.key(false,start+12100ms);
    require(!practice.down()&&practice.marks().empty(),"Idle inversion produced a dash");
    practice.key(true,start+12220ms);
    practice.key(false,start+12280ms);
    practice.tick(start+12600ms);
    require(practice.text()=="E","Re-key after inversion");
    const auto energy=[&](std::size_t first,std::size_t last) {
        return std::ranges::any_of(std::span(pcm).subspan(first,last-first),[](float x){return std::abs(x)>.01f;});
    };
    require(pcm.size()==100800&&!energy(96900,97500)&&energy(97800,98100),
            "Inverted mark or subsequent key has incorrect audio");
    for(std::size_t i=0;i<96000;i+=80)
        require(energy(i,i+80),"Gap in continuous inverted sidetone");
    practice.begin_inverted_mark(start+12700ms);
    practice.tick(start+14900ms);
    require(!practice.down(),"Silent monitor discontinuity retained an inaudible inverted mark");
    practice.observe({},start+14900ms);

    MorsePractice abandoned;
    abandoned.begin_inverted_mark(start);
    abandoned.tick(start+1s);
    abandoned.tick(start+4100ms);
    require(!abandoned.down()&&abandoned.marks().empty()&&abandoned.text().empty(),"Abandoned inversion watchdog");
    abandoned.begin_inverted_mark(start+4200ms);
    abandoned.cancel_key();
    abandoned.tick(start+4300ms);
    require(!abandoned.down()&&abandoned.marks().empty(),"Cancel retained inversion");
    abandoned.key(true,start+4400ms);
    abandoned.tick(start+7500ms);
    require(!abandoned.down()&&abandoned.marks().empty(),"Normal key watchdog changed");
    abandoned.begin_inverted_mark(start+8s);
    abandoned.tick(start+9s);
    abandoned.key(true,start+9500ms);
    for(int ms=10000;ms<=12500;ms+=500)abandoned.tick(start+std::chrono::milliseconds(ms));
    require(!abandoned.down()&&abandoned.marks().empty(),"Down did not restore the normal watchdog");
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
    require(practice.text().empty()&&practice.marks()==".-.","R committed during its queued dash");
    practice.tick(start+190ms);
    require(practice.text()=="R","Rapid explicit elements");
    // A new press immediately after clearing must belong to the new text.
    practice.key(true,start+200ms);
    practice.clear();
    practice.key(true,start+201ms);
    practice.key(false,start+221ms);
    practice.tick(start+271ms);
    require(practice.text()=="E"&&!practice.down(),"Fresh key after clear");
}
void automatic_keying() {
    // Use the straight key, with independent ITU timings, at both ends
    // of the practice range. The first character starts with a dash.
    constexpr std::pair<char,std::string_view> letters[]={
        {'C',"-.-."},{'Q',"--.-"},{'T',"-"},{'E',"."},{'S',"..."},{'O',"---"}};
    for(unsigned speed:{2u,3u,5u,8u,20u,45u,60u}) {
        MorsePractice practice;
        practice.configure_auto(700);
        const auto start=MorsePractice::Clock::time_point{1s};
        const auto unit=std::chrono::microseconds(1200000/speed);
        auto at=start;
        for(char c:std::string_view("CQ TEST")) {
            if(c==' ')continue;
            const auto found=std::ranges::find(letters,c,&std::pair<char,std::string_view>::first);
            require(found!=std::end(letters),"Unknown test letter");
            const auto code=found->second;
            for(std::size_t i=0;i<code.size();++i) {
                practice.key(true,at);
                at+=unit*(code[i]=='-'?3:1);
                practice.key(false,at);
                if(i+1<code.size())at+=unit;
            }
            at+=unit*(c=='Q'?7:3);
        }
        practice.tick(at+unit*10+1s);
        if(practice.text()!="CQ TEST")
            throw std::runtime_error("Automatic practice at "+std::to_string(speed)+" WPM: "+practice.text());
        require(std::abs(practice.estimated_wpm()-speed)<=2,"Automatic speed missed the keyed rate");
        practice.clear();
        require(practice.text().empty()&&practice.marks().empty()&&!practice.down()&&practice.estimated_wpm()==0,
                "Clear retained automatic timing");
        practice.key(true,at+20s);
        practice.tick(at+24s);
        require(!practice.down()&&practice.text().empty(),"Watchdog emitted a phantom character");
    }
    MorsePractice practice;
    bool rejected=false;
    try {practice.configure_auto(0);}catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"Invalid automatic tone accepted");
    practice.configure_auto(700);
    const auto start=MorsePractice::Clock::time_point{1s};
    practice.element(false,start);
    practice.element(true,start+80ms);
    require(practice.marks()==".-"&&practice.estimated_wpm()==0,"Generated elements changed the learned speed");
    practice.tick(start+400ms);
    require(practice.text().empty(),"Queued dash ended its letter before finishing the pulse");
    practice.tick(start+601ms);
    require(practice.text()=="A","Generated elements failed in automatic mode");
    practice.key(true,start+700ms);
    practice.cancel_key();
    practice.key(false,start+800ms);
    practice.tick(start+2s);
    require(!practice.down()&&practice.text()=="A"&&practice.marks().empty(),
            "Cancelling practice emitted an unfinished character");
    practice.key(true,start+3s);
    practice.configure(30,700);
    require(!practice.down()&&practice.marks().empty(),"Changing speed left the key held");
}
void automatic_buttons() {
    // The Auto keyer starts with an 80 ms dot. Give it actual element,
    // letter and word spacing, then exercise the same queue in one UI batch.
    const auto start=MorsePractice::Clock::time_point{1s};
    for(bool queued:{false,true}) {
        for(const auto& [marks,expected]:{
                std::pair{"...---...", "SOS"},
                std::pair{"... --- ...", "SOS"},
                std::pair{". . .", "EEE"},
                std::pair{".- -... / -.-.", "AB C"},
                std::pair{"...---....", "?"}}) {
            MorsePractice practice;
            practice.configure_auto(700);
            auto at=start;
            const std::string_view input=marks;
            for(std::size_t i=0;i<input.size();++i) {
                const char mark=input[i];
                if(mark!='.'&&mark!='-')continue;
                practice.element(mark=='-',queued?start:at);
                if(queued)continue;
                at+=(mark=='-'?240ms:80ms);
                auto next=i+1;
                bool word=false;
                while(next<input.size()&&input[next]!='.'&&input[next]!='-') {
                    word|=input[next]=='/';++next;
                }
                if(next==input.size())break;
                if(word)at+=560ms;
                else if(next!=i+1)at+=240ms;
                else at+=80ms;
            }
            practice.tick((queued?start+10s:at+1s));
            // Queued presses deliberately have no character gaps.
            const std::string want=queued&&input.find_first_of(" /")!=std::string_view::npos?
                (input==". . ."?"S":input=="... --- ..."?"SOS":"?"):expected;
            if(practice.text()!=want)
                throw std::runtime_error("Auto buttons "+std::string(input)+
                    (queued?" queued":" timed")+" gave ["+practice.text()+"] expected ["+want+"]");
        }
    }
    MorsePractice practice;
    practice.configure_auto(700);
    practice.element(true,start);
    practice.tick(start+300ms);
    require(practice.text().empty(),"Auto dash committed before its release and letter gap");
    practice.tick(start+441ms);
    require(practice.text()=="T","Auto dash did not commit after its release");
    practice.clear();
    practice.element(false,start+1s);
    practice.cancel_key();
    practice.element(true,start+2s);
    practice.tick(start+3s);
    require(practice.text()=="T","Cancellation retained queued button timing");
    practice.key(true,start+4s);
    practice.key(false,start+4080ms);
    practice.key(true,start+4160ms);
    practice.key(false,start+4400ms);
    practice.tick(start+6s);
    practice.element(false,start+7s);
    practice.tick(start+8s);
    require(practice.text()=="T A E","Lost word space when changing Auto practice controls");
}
void hesitant_dots() {
    // With perfectly equal marks and spaces an isolated group of three
    // dots could also be three much faster Ts. Auto favours a single
    // practice character and keeps the speed after a late poll.
    for(auto dot:{60ms,150ms,400ms,600ms}) {
        MorsePractice practice;
        practice.configure_auto(700);
        auto at=MorsePractice::Clock::time_point{1s};
        for(unsigned i=0;i<3;++i) {
            practice.key(true,at);practice.key(false,at+dot);at+=2*dot;
        }
        practice.tick(at+20*dot);
        require(practice.text()=="S"&&std::abs(practice.estimated_wpm()-1200./dot.count())<.1,
                "Auto lost an isolated dot exercise or its speed");
    }
    // Keep ticking while the key is up, just like the practice tab.
    // Classify the contacts and independently listen to their sidetone.
    struct Exercise {std::chrono::milliseconds first,second;std::string_view expected;};
    for(const auto& [first,second,expected]:{
            Exercise{175ms,215ms,"S"},Exercise{100ms,210ms,"S"},
            Exercise{300ms,300ms,"EEE"},Exercise{100ms,300ms,"IE"},Exercise{300ms,100ms,"EI"}}) {
        MorsePractice practice;
        practice.configure_auto(700);
        std::string heard;
        datapump::legacy::Receiver receiver({datapump::legacy::Mode::morse,700},
            [&](std::string_view text){heard+=text;});
        auto at=MorsePractice::Clock::time_point{1s};
        practice.observe([&](std::span<const float> samples,std::uint32_t,auto) {
            if(!samples.empty())receiver.push(samples);
        },at);
        const auto wait=[&](auto interval){
            const auto end=at+interval;
            while(at<end) {at=std::min(at+10ms,end);practice.tick(at);}
        };
        wait(500ms);
        for(auto mark:{100ms,90ms,110ms}) {
            practice.key(true,at);wait(mark);practice.key(false,at);
            if(mark!=110ms)wait(mark==100ms?first:second);
        }
        require(practice.text().empty(),"Uncertain dots published before a final pause");
        wait(1500ms);
        if(practice.text()!=expected||heard!=expected)
            throw std::runtime_error("Expected "+std::string(expected)+", keyed "+practice.text()+", heard "+heard);
        require(std::abs(practice.estimated_wpm()-12)<2,"Hesitant dots lost the mark speed");
    }
}
void hand_sent_phrases() {
    using namespace datapump::legacy;
    // Independent mark strings. A space separates letters, a slash words.
    // Supply the audio receivers with PCM only, including the initial silence.
    struct Exercise {
        std::string_view marks,text;
        int beat=0;       // Key-down to key-down, in dots. Zero uses ITU gaps.
        int held=-1;      // Zero-based mark held for six dots.
        bool buttons=false;
        bool irregular=false;
    };
    for(const auto& ex:{
            Exercise{"...---...","SOS"},
            Exercise{"...---...","SOS",0,-1,true},
            Exercise{"... --- ...","SOS",0,-1,true},
            Exercise{".-. .- -.. .. ---","RADIO",4},
            Exercise{"-.-. --.-/- . ... -","CQ TEST",5},
            Exercise{".-. .- -.. .. ---","RADIO",4,-1,true},
            Exercise{"-.. ./.-- .---- .- .--","DE W1AW",0,0},
            Exercise{"-.-. --.-/- . ... -","CQ TEST",0,8},
            Exercise{"-.-. --.-/-.-. --.-/-.. ./-.- .---- .- -... -.-.","CQ CQ DE K1ABC",0,-1,false,true},
            // Regular dash groups ending in a dot also have some equal
            // onset intervals. A word gap alone must not join the letters.
            Exercise{"--. --/--- --","GM OM"}}) {
        MorsePractice key;
        key.configure_auto(750);
        auto at=MorsePractice::Clock::time_point{1s};
        std::string tuned,blind;
        Receiver rx({Mode::morse,750},[&](auto text){tuned+=text;});
        SignalBrowser browser(1,{},[&](Config c,std::string_view text,std::uint64_t) {
            if(c.mode==Mode::morse&&std::abs(c.carrier_hz-750)<5)blind+=text;
        });
        key.observe([&](auto block,auto,auto) {
            if(!block.empty()){rx.push(block);browser.push(block);}
        },at);
        const auto wait=[&](auto delay) {
            const auto end=at+delay;
            while(at<end) {at=std::min(at+10ms,end);key.tick(at);}
        };
        wait(500ms);
        // Vary the duration of marks and pauses independently. Use
        // reproducible integer ticks, including some quite close letters.
        std::mt19937 timing(1388);
        const auto dot=[&] {return ex.irregular?(12+int(timing()%9))*5ms:80ms;};
        int index=0;
        for(std::size_t i=0;i<ex.marks.size();++i) {
            const auto mark=ex.marks[i];
            if(mark!='.'&&mark!='-')continue;
            const int length=index++==ex.held?6:mark=='-'?3:1;
            if(ex.buttons)key.element(mark=='-',at);
            else key.key(true,at);
            wait(length*dot());
            if(!ex.buttons)key.key(false,at);
            if(i+1==ex.marks.size())break;
            const auto next=ex.marks[i+1];
            const int gap=next=='/'?7:next==' '?std::max(3,ex.beat):std::max(1,ex.beat-length);
            wait(gap*dot());
        }
        wait(2s);
        if((!ex.buttons&&key.text()!=ex.text)||tuned!=ex.text||blind!=ex.text)
            throw std::runtime_error("Expected "+std::string(ex.text)+", key ["+key.text()+
                "], tuned ["+tuned+"], untuned ["+blind+"]");
    }
}
void changing_speed() {
    using namespace datapump::legacy;
    auto at=MorsePractice::Clock::time_point{1s};
    std::string tuned,blind;
    Receiver rx({Mode::morse,700},[&](auto part){tuned+=part;});
    SignalBrowser browser(1,{},[&](Config c,std::string_view part,std::uint64_t) {
        if(c.mode==Mode::morse&&std::abs(c.carrier_hz-700)<5)blind+=part;
    });
    MorsePractice key;
    key.configure_auto(700);
    key.observe([&](auto block,auto,auto){
        if(!block.empty()){rx.push(block);browser.push(block);}
    },at);
    const auto wait=[&](int ms) {
        const auto end=at+std::chrono::milliseconds(ms);
        while(at<end) {at=std::min(at+10ms,end);key.tick(at);}
    };
    // Replay the button and straight-key contact schedules of a physical
    // loopback check. A few long letter gaps do not imply short words.
    int index=0;
    const auto send=[&](std::string_view marks,bool manual,int dot,double jitter,double letter,double word) {
        for(std::size_t i=0;i<marks.size();++i) {
            if(marks[i]==' '||marks[i]=='/')continue;
            const bool dash=marks[i]=='-';
            if(manual)key.key(true,at);else key.element(dash,at);
            wait(static_cast<int>(std::lround((dash?3:1)*dot*(1+jitter*std::sin(index*2.1)))));
            if(manual)key.key(false,at);
            if(i+1<marks.size()) {
                const double gap=marks[i+1]==' '?letter:marks[i+1]=='/'?word:1;
                wait(static_cast<int>(std::lround(gap*dot*(1+jitter*std::cos(index*1.7)))));
            }
            ++index;
        }
        wait(1600);
    };
    wait(800);
    send("-.-. --.-/- . ... -/--... ...--",false,80,0,3,7);
    send(".-. .- -.. .. ---/-.-. .... . -.-. -.-",true,64,.18,3,7);
    send("-. --- .-. - ..../---..",true,50,0,2.3,4.1);
    const std::string expected="CQ TEST 73\nRADIO CHECK\nNORTH 8";
    if(tuned!=expected||blind!=expected||key.text()!="CQ TEST 73 RADIO CHECK NORTH 8")
        throw std::runtime_error("Changing Morse speed, key ["+key.text()+"], tuned ["+tuned+"], untuned ["+blind+"]");
}
void practice_after_bursts() {
    const auto start=MorsePractice::Clock::time_point{1s};
    for(bool automatic:{false,true}) {
        std::vector<float> pcm;
        MorsePractice practice;
        if(automatic)practice.configure_auto(700);else practice.configure(15,700);
        practice.observe([&](auto block,auto,auto){pcm.insert(pcm.end(),block.begin(),block.end());},start);
        const auto tone=[&](std::size_t ms,std::size_t length) {
            require(pcm.size()>=8*(ms+length),"Missing practice PCM");
            return std::ranges::any_of(std::span(pcm).subspan(ms*8,length*8),[](float x){return std::abs(x)>.02f;});
        };
        // At 15 WPM these three dots occupy [0,80), [160,240), [320,400).
        // An early fourth tap must keep the remaining element gap, whether
        // it arrives during the third dot or just after that dot ends.
        for(int n=0;n<2;++n) {
            const auto at=start+n*2s;
            for(int j=0;j<3;++j)practice.element(false,at);
            practice.element(false,at+(n?420ms:350ms));
            practice.tick(at+1s);
            const auto base=n*2000;
            for(int i=0;i<4;++i)
                require(tone(base+i*160+5,68)&&!tone(base+i*160+86,72),
                        "Queued element delayed or missing its one-dot gap");
        }
        // A rushed nine-element group used to shift every subsequent input
        // by 1440 ms, even with an empty queue and seconds of real silence.
        for(int n=0;n<2;++n) {
            const auto at=start+4s+n*3s;
            int i=0;
            for(char mark:std::string_view("...---..."))practice.element(mark=='-',at+40ms*i++);
            practice.tick(at+1500ms);practice.tick(at+3s);
            require(tone(4000+n*3000,5)&&tone(4000+n*3000+1760,75)&&!tone(4000+n*3000+1850,1100),
                    "Previous burst delayed an isolated group");
        }
        practice.element(false,start+10s);
        practice.tick(start+10350ms);
        require(tone(10000,5)&&!tone(10090,250)&&practice.text().ends_with("SOS SOS E"),
                "Fresh dot or timing readout waited behind an old queue");
        practice.key(true,start+11s);practice.key(false,start+11080ms);
        practice.tick(start+11200ms);
        require(tone(11000,5)&&!tone(11090,100),"Straight key inherited old button latency");
        practice.observe({},start+11200ms);
    }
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
void practice_example() {
    const auto start=MorsePractice::Clock::time_point{1s};
    require(MorsePractice::preview("  Cq  5/? ")=="-.-. --.- / ..... -..-. ..--.. /",
            "Example did not distinguish letter, word and literal slash");
    require(MorsePractice::preview("   ").empty(),"Whitespace made a playable example");
    MorsePractice key;
    key.configure_auto(700);
    std::vector<float> pcm;
    key.observe([&](std::span<const float> block,std::uint32_t,auto) {
        pcm.insert(pcm.end(),block.begin(),block.end());
    },start);
    for(const auto& invalid:{std::string("ab#"),std::string(MorsePractice::example_limit+1,'A')}) {
        bool rejected=false;
        try {key.play_example(invalid,start);}catch(const std::invalid_argument&) {rejected=true;}
        require(rejected&&!key.example_active(),"Invalid Morse example partially played");
    }
    key.play_example("ae t",start);
    require(key.example_active()&&pcm.empty()&&key.text().empty(),"Example was echoed before rendering");
    key.tick(start+100ms);
    require(key.marks()=="."&&key.text().empty(),"Current character did not follow rendered marks");
    for(int i=2;i<=22;++i)key.tick(start+i*100ms);
    require(!key.example_active()&&key.text()=="AE T"&&key.estimated_wpm()==0,
            "Example timing readout lost text or taught Auto a speed");
    // Untrained Auto uses 15 WPM. Measure the tone itself, including the
    // one-, three- and seven-unit gaps and the final release.
    constexpr std::string_view units="x xxx   x       xxx ";
    for(std::size_t i=0;i<units.size();++i) {
        const auto block=std::span(pcm).subspan(i*640+64,512);
        const auto count=std::ranges::count_if(block,[](float x){return std::abs(x)>.04f;});
        require(units[i]=='x'?count>250:count==0,"Incorrect Morse example mark or space duration");
    }
    key.clear();key.configure(60,900);
    const std::string phrase(90,'S'); // More marks than the entire event queue.
    key.play_example(phrase,start+3s);
    for(int i=1;i<=150;++i)key.tick(start+3s+i*100ms);
    require(!key.example_active()&&key.text()==phrase&&key.error().empty(),"Long example failed to refill");
    key.play_example(phrase,start+19s);
    key.tick(start+19s+50ms);
    key.key(true,start+19s+60ms);
    require(key.down()&&!key.example_active(),"Straight key failed to take over the example");
    key.key(false,start+19s+100ms);key.tick(start+20s);
    require(std::ranges::all_of(std::span(pcm).last(6000),[](float x){return x==0;}),
            "Old example queued more audio after takeover");
    key.observe({},start+20s);
}
void passage_timing() {
    const auto plan=MorsePractice::passage_at(" \ta\r\n  b  ",20);
    require(plan.text=="A B"&&plan.spans.size()==3&&plan.dot_samples==480&&plan.samples==10080,
            "Passage did not normalize words or use 20 WPM timing");
    require(plan.spans[0].begin==0&&plan.spans[0].end==2400&&
            plan.spans[1].begin==2400&&plan.spans[1].end==5760&&
            plan.spans[2].begin==5760&&plan.spans[2].end==10080,
            "Passage character boundaries differ from Morse spacing");
    require(MorsePractice::preview(" \ta\r\n b\t") == ".- / -... /",
            "Preview did not preserve normalized word gaps");
    require(MorsePractice::passage_at(" \r\n\t",20).samples==0,
            "Whitespace acquired a passage duration");
    std::string words;
    for(int i=0;i<99;++i)words+="PARIS ";
    const auto below=MorsePractice::passage_at(words+"PARIST",20);
    const auto above=MorsePractice::passage_at(words+"PARIS E",20);
    constexpr std::uint64_t five_minutes=300*8000;
    require(below.samples==five_minutes-480&&above.samples==five_minutes+480,
            "Five-minute passage threshold does not follow PARIS timing");
    require(above.text.size()>512&&above.spans.size()==above.text.size(),
            "Long passage lacks character boundaries");
    MorsePractice practice;
    practice.configure_auto(700);
    require(practice.passage("E").samples==640&&practice.passage("E").dot_samples==640,
            "Auto passage did not use 15 WPM fallback");
    practice.configure(60,700);
    require(practice.passage("E").samples==160&&practice.passage("E").dot_samples==160,
            "Fixed passage did not use selected WPM");
    const auto maximum=MorsePractice::passage_at(std::string(MorsePractice::example_limit,'E'),40);
    require(maximum.spans.size()==MorsePractice::example_limit,
            "Maximum length passage was truncated");
    for(const auto& invalid:{std::string("A#"),std::string(MorsePractice::example_limit+1,'E')}) {
        bool rejected=false;
        try {MorsePractice::passage_at(invalid,20);}catch(const std::invalid_argument&) {rejected=true;}
        require(rejected,"Invalid passage accepted");
    }
    for(unsigned speed:{0u,4u,61u}) {
        bool rejected=false;
        try {MorsePractice::passage_at("E",speed);}catch(const std::invalid_argument&) {rejected=true;}
        require(rejected,"Invalid passage speed accepted");
    }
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

// Measure the actual sidetone envelope, using a virtual audio clock. Sampling
// in 2 ms windows allows for the renderer's short attack and release ramps.
using datapump::legacy::MorseKeyer;
struct PaddleRun {
    std::vector<float> pcm;
    MorsePractice key;
    const MorsePractice::Clock::time_point start{1s};
    MorsePractice::Clock::time_point now=start;
    explicit PaddleRun(MorseKeyer mode,unsigned wpm=20,bool automatic=false) {
        if(automatic)key.configure_auto(700);else key.configure(wpm,700);
        key.select_keyer(mode);
        key.observe([this](auto block,auto,auto) {pcm.insert(pcm.end(),block.begin(),block.end());},start);
    }
    void until(int ms) {
        const auto target=start+std::chrono::milliseconds(ms);
        require(target>=now,"Paddle test clock moved backwards");
        while(now<target) {
            now=std::min(now+20ms,target);
            key.tick(now);
        }
    }
    void paddle(int ms,bool dash,bool down) {
        until(ms);
        key.paddle(dash,down,now);
    }
    std::vector<std::pair<int,int>> marks() const {
        std::vector<std::pair<int,int>> result;
        constexpr std::size_t frame=16; // 2 ms at 8 kHz
        bool on=false;
        for(std::size_t i=0;i+frame<=pcm.size();i+=frame) {
            const auto samples=std::span(pcm).subspan(i,frame);
            const bool tone=std::ranges::any_of(samples,[](float x){return std::abs(x)>.015f;});
            if(tone&&!on)result.emplace_back(static_cast<int>(i/8),-1);
            if(!tone&&on)result.back().second=static_cast<int>(i/8);
            on=tone;
        }
        require(!on,"Paddle still sounding at end of test");
        return result;
    }
    void expect(std::string_view name,std::initializer_list<std::pair<int,int>> expected) const {
        const auto actual=marks();
        bool ok=actual.size()==expected.size();
        if(ok) {
            auto it=expected.begin();
            for(const auto& [begin,end]:actual) {
                if(std::abs(begin-it->first)>3||std::abs(end-it->second)>4)ok=false;
                ++it;
            }
        }
        if(!ok) {
            std::string message=std::string(name)+" PCM marks";
            for(auto [begin,end]:actual)message+=" ["+std::to_string(begin)+","+std::to_string(end)+"]";
            throw std::runtime_error(message);
        }
    }
};
void paddle_keyers() {
    // A single-lever key repeats the first paddle while it is held, then
    // uses the remaining paddle. Holding an OS key must not create edges.
    {
        PaddleRun run(MorseKeyer::single);
        run.paddle(0,false,true);run.paddle(30,true,true);
        run.paddle(50,false,true); // repeated down
        run.paddle(260,false,false);run.paddle(500,true,false);run.until(850);
        run.expect("single",{{0,60},{120,180},{240,300},{360,540}});
        require(!run.key.down(),"Single lever remained down");
    }
    // Both squeeze modes alternate. Release during the second element of an
    // established squeeze and check the extra element specific to mode B.
    for(auto mode:{MorseKeyer::iambic_a,MorseKeyer::iambic_b}) {
        PaddleRun run(mode);
        run.paddle(0,false,true);run.paddle(0,true,true);
        run.paddle(170,false,false);run.paddle(170,true,false);run.until(800);
        if(mode==MorseKeyer::iambic_a) {
            run.expect("iambic A",{{0,60},{120,300}});
            require(run.key.text()=="A","Iambic A readout");
        } else {
            run.expect("iambic B",{{0,60},{120,300},{360,420}});
            require(run.key.text()=="R","Iambic B readout");
        }
    }
    // Opposite-paddle taps are retained during both a mark and its gap,
    // including in A mode, where no sustained squeeze was requested.
    for(int tap:{20,75}) {
        PaddleRun run(MorseKeyer::iambic_a);
        run.paddle(0,false,true);run.paddle(10,false,false);
        run.paddle(tap,true,true);run.paddle(tap+5,true,false);run.until(650);
        run.expect("iambic opposite tap",{{0,60},{120,300}});
        require(run.key.text()=="A","Iambic tap readout");
    }
    {
        PaddleRun run(MorseKeyer::ultimatic);
        run.paddle(0,false,true);run.paddle(30,true,true);
        run.paddle(530,true,false);run.paddle(700,false,false);run.until(1000);
        run.expect("ultimatic",{{0,60},{120,300},{360,540},{600,660}});
    }
    {
        PaddleRun run(MorseKeyer::bug);
        run.paddle(0,false,true);run.paddle(170,false,false);
        run.paddle(300,true,true);run.paddle(480,true,false);run.until(800);
        run.expect("bug",{{0,60},{120,180},{300,480}});
    }
    {
        PaddleRun run(MorseKeyer::bug);
        run.paddle(0,false,true);run.paddle(5,false,false);
        run.paddle(10,true,true);run.paddle(50,true,false); // entirely inside the dot
        run.paddle(200,true,true);run.paddle(344,true,false);
        run.paddle(374,true,true);run.paddle(500,true,false);run.until(800);
        run.expect("bug manual timing",{{0,60},{120,160},{200,344},{374,500}});
    }
    {
        PaddleRun run(MorseKeyer::sideswiper);
        run.paddle(0,false,true);run.paddle(40,true,true);
        run.paddle(100,false,false);run.paddle(180,true,false);run.until(450);
        run.expect("sideswiper",{{0,180}});
        require(run.key.text()=="T","Sideswiper did not time the combined manual hold");
    }
    {
        PaddleRun run(MorseKeyer::iambic_b,60);
        run.paddle(0,true,true);run.paddle(5,true,false);run.until(250);
        run.expect("60 WPM tap",{{0,60}});
        require(run.key.text()=="T","Fast paddle tap readout");
    }
    {
        PaddleRun run(MorseKeyer::iambic_b,20,true);
        run.paddle(0,false,true);run.paddle(190,false,false);run.until(650);
        run.expect("untrained Auto",{{0,80},{160,240}});
        require(run.key.estimated_wpm()==0&&run.key.text()=="I",
                "Automatic paddle marks trained Auto");
    }
    {
        MorsePractice key;
        auto now=MorsePractice::Clock::time_point{1s};
        key.configure_auto(700);
        for(int i=0;i<3;++i) {
            key.key(true,now);key.key(false,now+60ms);now+=120ms;
        }
        now+=1500ms;key.tick(now);
        key.select_keyer(MorseKeyer::single);
        require(std::abs(key.estimated_wpm()-20)<.1,"Keyer change lost the straight-key estimate");
        for(int i=0;i<2;++i) {
            key.paddle(false,true,now);key.paddle(false,false,now+150ms);
            key.tick(now+600ms);
            require(!key.paddles_active(),"Idle paddles retained the practice clock");
            now+=5s;
        }
        require(key.text()=="S I I"&&std::abs(key.estimated_wpm()-20)<.1,
                "Paddles did not use learned timing across idle periods");
    }
    {
        PaddleRun run(MorseKeyer::single,60);
        run.paddle(0,false,true);run.paddle(3610,false,false);run.until(4000);
        const auto repeated=run.marks();
        require(repeated.size()==91&&repeated.back().first==3600&&!run.key.down(),
                "A serviced long hold expired or added trailing elements");
    }
    {
        PaddleRun run(MorseKeyer::iambic_b);
        run.paddle(0,false,true);run.paddle(0,true,true);run.until(150);
        run.key.select_keyer(MorseKeyer::bug);
        const auto boundary=run.pcm.size();
        run.until(600);
        require(!run.key.down()&&std::ranges::all_of(std::span(run.pcm).subspan(boundary),
            [](float x){return std::abs(x)<.001f;}),"Changing keyers left a paddle sounding");
    }
}
// PARIS is 50 Morse timing units including the following word space.
// The fixture supplies physical key edges and an independently written alphabet.
struct SendingRun {
    MorsePractice key;
    MorsePractice::Clock::time_point now{1s};
    std::chrono::microseconds dot;
    explicit SendingRun(unsigned speed):dot(1200000/speed) {
        key.configure(speed,700);
        key.observe([](auto,auto,auto) {},now);
    }
    void wait(std::chrono::microseconds duration) {
        // Service long silences often enough to keep the audio clock alive.
        const auto end=now+duration;
        while(now+1s<end) {now+=1s;key.tick(now);}
        now=end;
    }
    void letter(char c) {
        std::string_view code;
        switch(c) {
        case 'P': code=".--.";break;
        case 'A': code=".-";break;
        case 'R': code=".-.";break;
        case 'I': code="..";break;
        case 'S': code="...";break;
        case 'E': code=".";break;
        default: throw std::runtime_error("Unknown sending fixture letter");
        }
        for(std::size_t i=0;i<code.size();++i) {
            key.key(true,now);
            wait(dot*(code[i]=='-'?3:1));
            key.key(false,now);
            if(i+1<code.size())wait(dot);
        }
    }
    void word(std::string_view word) {
        for(std::size_t i=0;i<word.size();++i) {
            letter(word[i]);
            if(i+1<word.size())wait(3*dot);
        }
    }
};
std::string paris_passage(unsigned words) {
    std::string result;
    for(unsigned i=0;i<words;++i) {
        if(i)result+=' ';
        result+="PARIS";
    }
    return result;
}
void sending_proficiency() {
    {
        SendingRun run(20);
        bool rejected=false;
        try {run.key.start_sending_check("PARIS",run.now);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected&&!run.key.sending_check().active,"Short sending target accepted");
        run.key.start_sending_check(paris_passage(105),run.now);
        rejected=false;
        try {run.key.play_example("PARIS",run.now);}catch(const std::logic_error&){rejected=true;}
        require(rejected&&!run.key.example_active(),"Reference playback was allowed to earn credit");
        run.letter('P');run.wait(7*run.dot);run.letter('A');run.wait(3*run.dot);run.key.tick(run.now);
        require(run.key.sending_check().errors==1,"An extra word space got credit");
        run.key.tick(run.now+4s);
        require(run.key.sending_check().interrupted&&!run.key.sending_check().passed,
                "Lost practice audio left an eligible score");
    }
    {
        SendingRun run(20);
        run.key.start_sending_check(paris_passage(105),run.now);
        run.dot=75ms; // 16 WPM despite the selected 20 WPM character speed.
        for(int i=0;i<82;++i) {run.word("PARIS");run.wait(7*run.dot);}
        run.key.tick(run.now);
        auto slow=run.key.sending_check();
        require(!slow.passed&&!slow.errors&&slow.elapsed_samples>=300*8000&&slow.clean_samples==0&&
                std::abs(slow.wpm-16)<.01,"Slow but accurate sending received the selected speed");
        run.dot=60ms;
        for(int i=0;i<21;++i) {run.word("PARIS");run.wait(7*run.dot);}
        run.key.tick(run.now);
        const auto late=run.key.sending_check();
        require(!late.passed&&late.clean_samples>=60*8000&&!late.errors,
                "A correct slow start hid a later full-speed clean minute");
    }
    {
        SendingRun run(25);
        run.key.start_sending_check(paris_passage(130),run.now);
        for(int i=0;i<128;++i) {
            // Every 24 s a substitution breaks the clean interval.
            run.word(i%10?"PARIS":"EARIS");run.wait(7*run.dot);
        }
        run.key.tick(run.now);
        const auto errors=run.key.sending_check();
        require(!errors.passed&&errors.wpm>20&&errors.elapsed_samples>=300*8000&&
                errors.clean_samples<60*8000&&errors.errors==13,"Unconnected correct fragments earned a pass");
    }
    // A fixed speed is a training condition. The report must use the
    // elapsed time of actual marks and gaps, including the word spaces.
    for(unsigned speed:{20u,40u}) {
        SendingRun run(speed);
        const auto passage=paris_passage(speed==20?105:205);
        run.key.start_sending_check(passage,run.now);
        require(run.key.sending_check().active&&!run.key.sending_check().passed,
                "Sending check started as a pass");
        for(std::size_t i=0;i<passage.size();i+=6) {
            run.word("PARIS");
            if(i+6<passage.size())run.wait(7*run.dot);
        }
        run.wait(8*run.dot);run.key.tick(run.now);
        const auto report=run.key.sending_check();
        require(report.passed&&!report.interrupted&&report.errors==0,
                "Correct sustained sending did not pass");
        require(report.target_wpm==speed&&std::abs(report.wpm-speed)<1.0&&
                report.elapsed_samples>=300*8000&&report.clean_samples>=60*8000&&
                report.next==speed*5*6+1,"Sending report has incorrect timing or progress");
    }
    {
        SendingRun run(20);
        const auto passage=paris_passage(105);
        run.key.start_sending_check(passage,run.now);
        // Deliberately send E for the first P, then send the remainder.
        run.letter('E');run.wait(3*run.dot);run.word("ARIS");
        for(unsigned i=1;i<105;++i) {run.wait(7*run.dot);run.word("PARIS");}
        run.wait(8*run.dot);run.key.tick(run.now);
        const auto report=run.key.sending_check();
        require(report.errors>0,"A wrong letter was counted as correct");
    }
    {
        SendingRun run(20);
        run.key.start_sending_check(paris_passage(105),run.now);
        run.wait(10s);run.key.tick(run.now);
        require(!run.key.sending_check().passed&&run.key.sending_check().elapsed_samples==0,
                "Idle time counted as sending");
        run.letter('P');run.key.stop_sending_check();
        const auto report=run.key.sending_check();
        require(!report.active&&!report.passed,"Stopped sending check passed");
    }
    {
        SendingRun run(20);
        run.key.select_keyer(MorseKeyer::single);
        run.key.start_sending_check(paris_passage(105),run.now);
        // At 20 WPM the three onsets are 0, 120 and 240 ms.
        run.key.paddle(false,true,run.now);run.wait(260ms);
        run.key.paddle(false,false,run.now);run.wait(500ms);run.key.tick(run.now);
        const auto report=run.key.sending_check();
        require(!report.passed&&report.next==1&&report.errors==1&&report.elapsed_samples==5*480,
                "The paddle score did not measure the three rendered dots");
        run.key.stop_sending_check();
    }
}
}
int main() {
    try {straight_key();explicit_elements();blind_elements();safety();inverted_mark();fast_keying();automatic_keying();automatic_buttons();hesitant_dots();hand_sent_phrases();changing_speed();practice_after_bursts();observed_pcm();observation_resets();practice_example();passage_timing();paddle_keyers();sending_proficiency();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Legacy Morse practice checks passed\n";
}
