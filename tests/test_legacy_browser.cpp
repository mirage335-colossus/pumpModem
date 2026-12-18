#include "datapump/legacy/browser.hpp"
#include "legacy_psk_fixture.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <stdexcept>

using namespace datapump::legacy;
namespace {
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
struct Found {Config config;std::string text;};
using Results=std::vector<Found>;
void receive(Results& result,Config config,std::string_view text) {
    for(auto& entry:result)if(entry.config.mode==config.mode&&entry.config.carrier_hz==config.carrier_hz) {entry.text+=text;return;}
    result.push_back({config,std::string(text)});
}
std::vector<float> wave(Config config,std::string text) {
    Transmitter tx(config,std::move(text));std::vector<float> result,block(193);
    while(auto count=tx.read(block))result.insert(result.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
    return result;
}
Results browse(std::span<const float> pcm,std::size_t chunk=317) {
    Results result;SignalBrowser receiver(1,[&](auto c,auto text){receive(result,c,text);});
    for(std::size_t at=0;at<pcm.size();at+=chunk)receiver.push(pcm.subspan(at,std::min(chunk,pcm.size()-at)));
    receiver.flush();require(receiver.track_count()<=SignalBrowser::track_limit,"Browser exceeded its decoder bound");
    return result;
}
const Found& find(const Results& result,Mode mode,double carrier) {
    for(const auto& entry:result)if(entry.config.mode==mode&&std::abs(entry.config.carrier_hz-carrier)<80)return entry;
    for(const auto& entry:result)std::cerr<<mode_name(entry.config.mode)<<" @ "<<entry.config.carrier_hz<<" "<<entry.text<<'\n';
    throw std::runtime_error("Browser omitted expected mode/carrier");
}
void psk_mixture() {
    const Config a{Mode::bpsk31,737.25},b{Mode::bpsk125,2813.6};
    const std::string first="CQ de N0CALL browser alpha 123\n",second="CQ second station 456\n";
    auto mixed=wave(a,first);const auto other=wave(b,second);
    const std::size_t offset=1731;
    mixed.resize(std::max(mixed.size(),offset+other.size())+8000);
    for(std::size_t i=0;i<other.size();++i)mixed[offset+i]+=.6f*other[i];
    const auto result=browse(mixed);
    if(result.size()!=2)for(const auto& entry:result)std::cerr<<mode_name(entry.config.mode)<<" @ "<<entry.config.carrier_hz<<" = "<<entry.text<<'\n';
    require(find(result,a.mode,a.carrier_hz).text==first,"Browser lost/repeated mixed PSK31 text");
    require(find(result,b.mode,b.carrier_hz).text==second,"Browser lost/repeated mixed PSK125 text");
    require(result.size()==2,"Mixed PSK manufactured extra mode/carrier text");
}
void independent() {
    const auto directory=std::filesystem::path(__FILE__).parent_path()/"fixtures/legacy";
    for(const auto mode:{Mode::bpsk31,Mode::bpsk125}) {
        std::ifstream file(directory/(mode==Mode::bpsk31?"bpsk31-fldigi-4.2.06.s16le":"bpsk125-fldigi-4.2.06.s16le"),std::ios::binary);
        require(bool(file),"Independent FLDigi browser fixture missing");
        std::vector<float> pcm;unsigned char bytes[2];
        while(file.read(reinterpret_cast<char*>(bytes),2)) {
            const unsigned bits=static_cast<unsigned>(bytes[0])|(static_cast<unsigned>(bytes[1])<<8);
            pcm.push_back(static_cast<float>((bits<32768?static_cast<int>(bits):static_cast<int>(bits)-65536)/32760.));
        }
        auto result=browse(pcm);
        if(result.size()!=1)for(const auto& entry:result)std::cerr<<mode_name(entry.config.mode)<<" @ "<<entry.config.carrier_hz<<" = "<<entry.text<<'\n';
        require(find(result,mode,1500).text=="CQ de N0CALL Test 123 % Z p","Independent FLDigi browser decode differs");
        require(result.size()==1,"Independent PSK generated duplicate browser text");
    }
}
void olivia() {
    const Config c{Mode::olivia4_2000,1637.5};
    const std::string message="CQ de TEST browser Olivia 123\n";
    auto result=browse(wave(c,message));
    if(result.size()!=1)for(const auto& entry:result)std::cerr<<mode_name(entry.config.mode)<<" @ "<<entry.config.carrier_hz<<" = "<<entry.text<<'\n';
    require(find(result,c.mode,c.carrier_hz).text==message,"Off-grid Olivia browser decode differs");
    require(result.size()==1,"Olivia generated duplicate browser tracks");
}
void silence_noise_and_reset() {
    Results result;SignalBrowser receiver(1,[&](auto c,auto text){receive(result,c,text);});
    std::vector<float> block(4093);std::mt19937 random(534);std::normal_distribution<float> noise(0,.05f);
    receiver.push(std::vector<float>(sample_rate*2));
    for(unsigned n=0;n<60;++n) {for(auto& sample:block)sample=noise(random);receiver.push(block);}
    receiver.flush();require(result.empty(),"Silence/noise produced browser text");
    require(receiver.track_count()<=SignalBrowser::track_limit,"Noise exceeded track bound");
    receiver.reset();require(receiver.track_count()==0&&!receiver.overloaded(),"Capture gap retained decoder state");
    const Config c{Mode::bpsk31,1423.2};receiver.push(wave(c,"after real gap\n"));receiver.flush();
    require(find(result,c.mode,c.carrier_hz).text=="after real gap\n","Browser failed to restart after capture gap");
}
void psk63_center_and_long_line() {
    const Config config{Mode::bpsk63,2000.};
    std::string message="\n\n\nDPF1.";
    for(unsigned i=0;i<192;++i)message+="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"[i%38];
    message+='\n';
    const auto result=browse(wave(config,message),113);
    require(find(result,config.mode,config.carrier_hz).text==message,"PSK63 lost bytes/LF in a long signed-style line at the square-law fold");
    require(result.size()==1,"PSK63 produced duplicate long-line text");
}
void morse() {
    const Config config{Mode::morse,2291.7};
    const std::string message="CQ DE N0CALL 123";
    auto result=browse(wave(config,message));
    require(find(result,config.mode,config.carrier_hz).text==message,"Off-grid Morse browser decode differs");
    require(result.size()==1,"Morse produced another mode's text");
    // Independently keyed ITU SOS timing, including slow and fast operators.
    // This uses neither the production transmitter nor a decoded dictionary.
    const std::pair<unsigned,unsigned> marks[]={{1,1},{1,1},{1,3},{3,1},{3,1},{3,3},{1,1},{1,1},{1,7}};
    for(const double wpm:{8.,35.,50.}) {
        const auto unit=static_cast<unsigned>(std::lround(sample_rate*1.2/wpm));
        std::vector<float> pcm(4*unit);std::mt19937 random(1251);std::normal_distribution<float> noise(0,.015f);
        for(const auto& [on,off]:marks) {
            for(unsigned i=0;i<(on+off)*unit;++i) {
                const double envelope=i<on*unit?std::min({1.,i/40.,(on*unit-1-i)/40.}):0.;
                pcm.push_back(static_cast<float>(.7*envelope*std::sin(2*3.141592653589793*1512*pcm.size()/sample_rate))+noise(random));
            }
        }
        const auto found=browse(pcm);
        require(find(found,Mode::morse,1512).text=="SOS","Blind Morse discovery failed independent operator timing");
        require(found.size()==1,"Independent Morse manufactured another mode's text");
    }
}
void olivia_reacquisition() {
    const Config first{Mode::olivia4_2000,1317.5},second{Mode::olivia4_2000,2242.5};
    const std::string a="first Olivia station 123\n",b="second Olivia station 456\n";
    auto pcm=wave(first,a);const auto tail=wave(second,b);
    pcm.resize(pcm.size()+sample_rate*5);pcm.insert(pcm.end(),tail.begin(),tail.end());
    const auto result=browse(pcm);
    if(result.size()!=2)for(const auto& entry:result)std::cerr<<mode_name(entry.config.mode)<<" @ "<<entry.config.carrier_hz<<" = "<<entry.text<<'\n';
    require(find(result,first.mode,first.carrier_hz).text==a,"First Olivia station changed during reacquisition");
    require(find(result,second.mode,second.carrier_hz).text==b,"Olivia exploration failed to reacquire another operator");
    require(result.size()==2,"Olivia reacquisition produced duplicate/false text");
}
void short_messages() {
    for(const auto mode:{Mode::bpsk31,Mode::bpsk63,Mode::bpsk125,Mode::olivia4_2000,Mode::morse}) {
        const Config config{mode,1512};
        const std::string message=mode==Mode::morse?"CQ":"OK\n";
        auto pcm=wave(config,message);pcm.resize(pcm.size()+sample_rate*5);
        const auto result=browse(pcm);
        require(find(result,mode,config.carrier_hz).text==message,"Short chat was discarded despite physical signal evidence");
        require(result.size()==1,"Short chat manufactured another mode's text");
    }
}
void adjacent_station_and_mode_changes() {
    const Config first{Mode::bpsk125,1500};
    const std::string a="CQ first station ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789\n",b="CQ second station 123\n";
    for(const auto second:{Config{Mode::bpsk31,1620},Config{Mode::bpsk125,1620},Config{Mode::bpsk31,1500}}) {
        auto pcm=wave(first,a);const auto next=wave(second,b);
        pcm.resize(pcm.size()+sample_rate);pcm.insert(pcm.end(),next.begin(),next.end());pcm.resize(pcm.size()+sample_rate*2);
        const auto result=browse(pcm);
        std::string found_a,found_b;
        for(const auto& entry:result) {
            if(entry.config.mode==first.mode&&std::abs(entry.config.carrier_hz-first.carrier_hz)<3)found_a+=entry.text;
            else if(entry.config.mode==second.mode&&std::abs(entry.config.carrier_hz-second.carrier_hz)<3)found_b+=entry.text;
            else throw std::runtime_error("Station change created a false mode or carrier label");
        }
        require(found_a==a&&found_b==b,"Station or mode change lost prefix, repeated text, or kept a stale carrier");
    }
}
void qpsk31() {
    const auto wikipedia=legacy_test::wikipedia_psk();
    constexpr std::string_view sentence="Welcome to Wikipedia, the free encyclopedia that anyone can edit.";
    const auto full=browse(wikipedia,137);
    require(full.size()==1&&find(full,Mode::qpsk31,1006.6).text==sentence,
        "Wikipedia QPSK31 was missed, misclassified or truncated in the spectrum browser");
    const auto joined=browse(std::span<const float>(wikipedia).subspan(5*sample_rate+117),509);
    require(joined.size()==1&&sentence.ends_with(find(joined,Mode::qpsk31,1006.6).text)&&
        find(joined,Mode::qpsk31,1006.6).text.ends_with("that anyone can edit."),
        "Fourth-harmonic QPSK discovery failed while joining an ongoing message");
    for(const double carrier:{512.3,1512.,2000.,2800.}) {
        const Config config{Mode::qpsk31,carrier};
        const std::string text="CQ QPSK31 de N0CALL 123\n";
        auto pcm=wave(config,text);pcm.resize(pcm.size()+sample_rate*2);
        const auto result=browse(pcm);
        require(result.size()==1&&find(result,config.mode,config.carrier_hz).text==text,
            "Off-grid QPSK discovery lost text or manufactured another mode");
    }
}
void same_baud_alphabet_changes() {
    const std::string a="CQ FIRST STATION 123\n",b="CQ SECOND STATION 456\n";
    for(const auto mode:{Mode::bpsk31,Mode::qpsk31})for(const auto gap:{0u,2000u,8000u}) {
        const Config first{mode,1512},second{mode==Mode::bpsk31?Mode::qpsk31:Mode::bpsk31,1512};
        auto pcm=wave(first,a);const auto next=wave(second,b);
        pcm.resize(pcm.size()+gap);pcm.insert(pcm.end(),next.begin(),next.end());pcm.resize(pcm.size()+sample_rate*2);
        const auto result=browse(pcm);
        require(result.size()==2&&find(result,first.mode,1512).text==a&&find(result,second.mode,1512).text==b,
            "BPSK31/QPSK31 switch kept a stale decoder, lost text or repeated a prior tail");
    }
}
void qpsk_fold_joins() {
    const std::string text="CQ DE N0CALL 123 TEST QPSK31 the quick brown fox jumps over the lazy dog.\n";
    for(const double carrier:{1000.,1500.,2000.,3000.}) {
        const Config config{Mode::qpsk31,carrier};
        auto pcm=wave(config,text);pcm.resize(pcm.size()+sample_rate*2);
        // Begin inside text. There is no idle pair from which to discover the
        // carrier. Three cases put the fourth harmonic at Nyquist or DC.
        const auto result=browse(std::span<const float>(pcm).subspan(8192+5*256+117));
        const auto& found=find(result,config.mode,carrier).text;
        require(result.size()==1&&text.ends_with(found)&&found.ends_with("the quick brown fox jumps over the lazy dog.\n"),
            "Late QPSK discovery failed at a fourth-harmonic fold or rejected a concentrated spectrum");
    }
}
}
int main() {
    try {same_baud_alphabet_changes();qpsk_fold_joins();qpsk31();psk_mixture();independent();olivia();silence_noise_and_reset();psk63_center_and_long_line();morse();olivia_reacquisition();short_messages();adjacent_station_and_mode_changes();std::cout<<"Legacy continuous spectrum browser checks passed\n";return 0;}
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
