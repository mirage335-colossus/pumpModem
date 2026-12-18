#include "datapump/legacy/modem.hpp"
#include "../src/legacy/olivia_codec.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include "legacy_recordings.hpp"
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>

using namespace datapump::legacy;
namespace {
void require(bool condition,const char* message) {if(!condition) throw std::runtime_error(message);}
constexpr Config configuration{Mode::olivia4_2000,1500};
std::string decode(std::span<const float> pcm,std::size_t chunk,Config config=configuration) {
    std::string result;
    auto receiver=detail::olivia_receiver(config,[&](auto text){result+=text;});
    for(std::size_t i=0;i<pcm.size();i+=chunk)
        receiver->push(pcm.subspan(i,std::min(chunk,pcm.size()-i)));
    return result;
}
std::vector<float> encode(std::string text,std::size_t chunk,Config config=configuration) {
    std::string echo;
    auto transmitter=detail::olivia_transmitter(config,text,[&](auto characters){echo+=characters;});
    require(echo.empty(),"transmit echo arrived before PCM was emitted");
    std::vector<float> result,buffer(chunk);
    while(auto count=transmitter->read(buffer))
        result.insert(result.end(),buffer.begin(),buffer.begin()+static_cast<std::ptrdiff_t>(count));
    require(echo==text,"transmit echo omitted or reordered text");
    return result;
}
using legacy_test::fixture;
void contestia_sidelobes() {
    // Partial energy from a wider signal could look like two consecutive
    // Walsh blocks near its lower edge, despite a mostly absent first block.
    const auto wider=fixture("olivia16-1000-fldigi-4.2.06.s16le");
    for(double hz:{1067.58,1067.60})
        require(decode(wider,317,{Mode::contestia4_125,hz}).empty(),"Olivia onset manufactured a Contestia message");
    for(const auto* name:{"bpsk31-fldigi-4.2.06.s16le","bpsk125-fldigi-4.2.06.s16le"}) {
        auto pcm=fixture(name);pcm.resize(pcm.size()+4*sample_rate);
        for(const auto mode:{Mode::contestia4_125,Mode::contestia8_250,Mode::contestia32_1000})
            for(double hz:{1484.375,1500.,1515.625})
                require(decode(pcm,317,{mode,hz}).empty(),"Independent PSK manufactured a coincident Contestia block");
    }
    const auto psk=[](Mode mode,std::string message) {
        auto tx=detail::psk_transmitter({mode,1512},std::move(message),{});
        std::vector<float> pcm;std::array<float,319> block;
        while(const auto count=tx->read(block))pcm.insert(pcm.end(),block.begin(),block.begin()+count);
        return pcm;
    };
    auto interference=psk(Mode::bpsk31,"CQ FIRST STATION 123\n");
    const auto second=psk(Mode::qpsk31,"CQ SECOND STATION 456\n");
    interference.resize(interference.size()+2000);
    interference.insert(interference.end(),second.begin(),second.end());
    interference.resize(interference.size()+2*sample_rate);
    for(const auto hz:{1087.52,1143.54,2167.97,3101.}) {
        const Config config{Mode::contestia4_125,hz};
        require(decode(interference,317,config).empty(),"PSK sidelobes manufactured a distant Contestia message");
        const std::string body="DE K1ABC 73\n";
        const auto signal=encode(body,193,config);
        for(const float scale:{.001f,.0001f}) {
            auto mixture=interference;
            mixture.resize(std::max(signal.size(),interference.size()));
            for(std::size_t i=0;i<signal.size();++i)mixture[i]=.5f*(mixture[i]+scale*signal[i]);
            require(decode(mixture,317,config)==body,"Rejected a weak Contestia body or invented a tail beside PSK");
        }
    }
}
void discovery_confirmation() {
    const Config config{Mode::contestia8_250,1500};
    const auto pcm=encode("ONE TWO 73",193,config);
    constexpr auto period=256u,block=period*32;
    const auto body=std::span(pcm).subspan(4*block);
    std::string text;
    Receiver receiver(config,[&](auto bytes){text+=bytes;},Acquisition::discovery);
    receiver.push(body.first(block+2*period));
    require(text.empty(),"Blind discovery announced a single unconfirmed Walsh block");
    receiver.push(body.subspan(block+2*period));
    require(text=="ONE TWO 73","Discovery did not release the held first block exactly once");
    text.clear();receiver.reset();receiver.push(body.first(block+2*period));
    receiver.push(std::vector<float>(sample_rate*5));
    require(text.empty(),"Isolated MFSK block survived a long gap");
    receiver.push(pcm);
    require(text=="ONE TWO 73","Reacquisition replayed an expired candidate");
}
void profile_modes() {
    // Both constants came from the separately compiled upstream encoder for
    // input 'CQ DE '. They exercise diagonal rotation beyond two lanes, the
    // distinct 32-symbol scrambler and every tone of the six-bit alphabet.
    constexpr std::array<unsigned char,64> three_lane{
        7,6,4,3,4,4,4,7,4,6,5,4,3,3,5,1,6,2,7,5,0,3,0,6,0,1,1,5,5,5,6,5,
        6,3,0,4,6,7,7,3,4,4,2,2,5,7,5,0,5,3,4,4,1,0,4,5,4,1,7,7,1,3,5,0};
    constexpr std::array<unsigned char,32> six_lane{
        59,49,14,33,31,39,43,22,61,8,12,57,50,41,3,29,32,21,45,12,41,11,49,11,
        45,24,56,27,26,59,59,30};
    constexpr std::array<unsigned char,3> chars{'C','Q',' '};
    require(detail::olivia::encode(std::span(chars))==three_lane,"Independent three-lane Olivia vector differs");
    constexpr std::array<unsigned char,6> contestia_codes{'C'-32,'Q'-32,59,'D'-32,'E'-32,59};
    const auto actual=detail::olivia::encode(std::span(contestia_codes),true);
    require(std::equal(six_lane.begin(),six_lane.end(),actual.begin()),"Independent Contestia vector differs");

    for(const auto& [mode,name]:legacy_test::mfsk_profiles) {
        const Config config{mode,1500,1};
        const bool contestia=is_contestia(mode);
        const std::string text=contestia?"CQ DE K1ABC TEST 123 QTH FN42\n":"CQ de K1ABC Test 123 QTH FN42\r\n";
        const auto check=[&](bool ok,std::string_view reason) {
            if(!ok)throw std::runtime_error(std::string(name)+" "+std::string(reason));
        };
        auto independent=fixture(std::string(name)+"-fldigi-4.2.06.s16le");
        for(const auto chunk:{73u,1001u})check(decode(independent,chunk,config)==text,"independent FLDigi copy differs");
        auto native=encode(text,317,config);
        check(native==encode(text,59,config),"waveform depends on callback sizes");
        const unsigned period=sample_rate*mfsk_tones(mode)/mfsk_bandwidth(mode);
        for(const unsigned offset:{1u,period/2+3}) {
            auto delayed=native;delayed.insert(delayed.begin(),offset,0);
            delayed.resize(delayed.size()+sample_rate*3);
            check(decode(delayed,137,config)==text,"arbitrary symbol timing lost text or invented a tail");
        }
        auto detuned=config;detuned.carrier_hz+=5;
        check(decode(native,193,detuned)==text,"five hertz receiver offset lost text");
        auto wrong_tone=config;wrong_tone.carrier_hz+=static_cast<double>(mfsk_bandwidth(mode))/mfsk_tones(mode);
        check(decode(native,317,wrong_tone).empty(),"adjacent tone grid generated a false message");
        if(mode==Mode::olivia8_250||mode==Mode::contestia8_250||
           mode==Mode::olivia32_1000||mode==Mode::contestia32_1000) {
            auto wrong_family=config;
            wrong_family.mode=mode==Mode::olivia8_250?Mode::contestia8_250:
                mode==Mode::contestia8_250?Mode::olivia8_250:
                mode==Mode::olivia32_1000?Mode::contestia32_1000:Mode::olivia32_1000;
            check(decode(native,317,wrong_family).empty(),"different Walsh family manufactured a message");
        }
        std::string repertoire;
        for(unsigned c=32;c<=90;++c)repertoire+=static_cast<char>(c);
        if(!contestia)for(unsigned c=128;c<256;++c)repertoire+=static_cast<char>(c);
        check(decode(encode(repertoire,317,config),193,config)==repertoire,"character repertoire or a cross-block escape was lost");
        std::mt19937 random(13291);std::normal_distribution<float> noise(0,.015f);
        for(auto& sample:independent)sample=sample*.2f+noise(random);
        check(decode(independent,317,config)==text,"noisy independent waveform lost text");
        std::vector<float> quiet(sample_rate*5);
        for(auto& sample:quiet)sample=noise(random);
        check(decode(quiet,193,config).empty(),"noise produced text");
        for(std::size_t i=0;i<quiet.size();++i)
            quiet[i]=static_cast<float>(.2*std::cos(2*std::numbers::pi*1500*i/sample_rate));
        check(decode(quiet,193,config).empty(),"unkeyed carrier produced text");
        if(!contestia) {
            const std::string utf8="UTF-8 \xc3\xa9 \xe2\x98\x83\n";
            check(decode(encode(utf8,317,config),193,config)==utf8,"extended byte escape changed text");
        }
    }
    const Config contestia{Mode::contestia8_250,1500,1};
    std::string echo;
    auto tx=detail::olivia_transmitter(contestia,"Mixed case\r\n",[&](auto text){echo+=text;});
    std::array<float,317> samples{};
    while(tx->read(samples)){}
    require(echo=="MIXED CASE\n\n","Contestia transmit echo hid the actual case or line conversion");

    // A bounded matched check protects the useful low-SNR block behavior.
    // This S/N refers to full 0..4 kHz white noise, not the separate Legacy
    // 400..3400 Hz channel fixture or a field receiver's signal meter.
    const Config weak_config{Mode::olivia32_1000,1500,1};
    const std::string weak_text="CQ CQ DE K1ABC TEST 123 FN42 CQ CQ DE K1ABC TEST 123 FN42\n";
    auto weak=encode(weak_text,1024,weak_config);
    double signal_power=0;
    for(const auto sample:weak)signal_power+=sample*sample;
    signal_power/=weak.size();
    std::mt19937 weak_random(119382);
    std::normal_distribution<float> gaussian(0,static_cast<float>(std::sqrt(signal_power*10)));
    for(auto& sample:weak)sample+=gaussian(weak_random);
    weak.resize(weak.size()+16000);
    require(decode(weak,317,weak_config)==weak_text,"Fixed full-band -10 dB Olivia control lost its exact text");
}
}
int main() {try {
    // Independent tone numbers captured from upstream FLDigi's encoder, pinned
    // and reproduced as described alongside the PCM fixture.
    const std::array<std::pair<std::array<unsigned char,2>,std::string_view>,2> vectors{{
        {{{'C','Q'}},"1121222120223313311201030031230211020121222313203322002223321310"},
        {{{0,0}},"3112021200111320201010011133320031312112021033132220112032300212"}
    }};
    for(const auto& [characters,expected]:vectors) {
        const auto tones=detail::olivia::encode(characters);
        for(std::size_t i=0;i<64;++i) require(tones[i]==expected[i]-'0',"independent Olivia wire vector changed");
    }
    // One observed symbol matches many Walsh rows exactly. Peak divided by
    // observed magnitude alone reports confidence one for this erasure case.
    detail::olivia::SoftBlock incomplete{};incomplete[17]={1.,-1.};
    const auto ambiguous=detail::olivia::decode(incomplete,2);
    require(ambiguous.confidence>.99&&ambiguous.separation==0,"Partial Walsh block ambiguity was hidden");
    auto independent=fixture();
    const std::string expected="CQ CQ TEST 123 Hello world\n";
    for(const std::size_t chunk:{1U,17U,513U})
        require(decode(independent,chunk)==expected,"upstream FLDigi PCM failed to decode");
    auto complete_quiet=independent;complete_quiet.resize(complete_quiet.size()+sample_rate*5);
    require(decode(complete_quiet,193)==expected,"Physical silence after independent Olivia manufactured a character");
    const std::string message="CQ de TEST 123\nUTF-8: \xc3\xa9 \xe2\x98\x83\n";
    auto pcm=encode(message,1);
    auto quiet=pcm;quiet.resize(quiet.size()+sample_rate*5);
    require(decode(quiet,193)==message,"Physical silence after native Olivia manufactured a character");
    require(pcm==encode(message,3079),"Olivia transmit waveform depends on read chunk");
    for(unsigned offset=0;offset<16;++offset) {
        auto delayed=pcm;delayed.insert(delayed.begin(),offset,0);
        require(decode(delayed,193)==message,"Olivia sample-phase acquisition failed");
    }
    auto shifted=configuration;shifted.carrier_hz=1637.5;
    require(decode(encode(message,91,shifted),73,shifted)==message,"editable Olivia carrier failed");
    auto detuned=configuration;detuned.carrier_hz+=45;
    require(decode(pcm,91,detuned)==message,"modest carrier mismatch failed");
    std::mt19937 random(92491);
    std::normal_distribution<float> noise(0,0.025F);
    for(auto& sample:independent) sample=sample*0.2F+noise(random);
    require(decode(independent,127)==expected,"independent noisy FLDigi PCM failed");
    std::vector<float> silence(8000*2);
    require(decode(silence,93).empty(),"silence generated Olivia text");
    for(auto& sample:silence)sample=noise(random);
    require(decode(silence,137).empty(),"noise generated Olivia text");
    // Stream text arrives while transmission continues; the receiver has no
    // finish/EOF operation and cannot require one to expose characters.
    std::string received;
    auto receiver=detail::olivia_receiver(configuration,[&](auto text){received+=text;});
    receiver->push(std::span<const float>(pcm).first(8192+1024+128));
    require(!received.empty() && received.size()<message.size(),"Olivia text waited for the full transmission");
    // A completed character must not be echoed before its entire shaped pulse.
    std::string sent;
    auto transmitter=detail::olivia_transmitter(configuration,"ABCD",[&](auto text){sent+=text;});
    std::vector<float> first(8192+1024+15);
    require(transmitter->read(first)==first.size() && sent.empty(),"Olivia character echoed before final pulse");
    std::array<float,1> last{};transmitter->read(last);
    require(sent=="AB","Olivia completed characters not echoed promptly");
    profile_modes();contestia_sidelobes();discovery_confirmation();
    std::cout<<"legacy Olivia: independent vectors, FLDigi PCM, streaming and noise passed\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
