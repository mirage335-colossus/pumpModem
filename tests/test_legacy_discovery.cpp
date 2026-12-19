#include "datapump/legacy/browser.hpp"
#include "legacy_recordings.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
#include <tuple>

using namespace datapump::legacy;
namespace {
using Tracks=std::map<std::pair<Mode,double>,std::string>;
Tracks browse(std::span<const float> audio) {
    Tracks tracks;
    SignalBrowser browser(1,[&](Config c,std::string_view text){tracks[{c.mode,c.carrier_hz}]+=text;});
    while(!audio.empty()) {
        auto part=audio.first(std::min<std::size_t>(audio.size(),317));
        browser.push(part);audio=audio.subspan(part.size());
        if(browser.track_count()>SignalBrowser::track_limit)throw std::runtime_error("Track limit exceeded");
    }
    browser.flush();
    return tracks;
}
std::string_view found(const Tracks& tracks, Mode mode, double center, double tolerance) {
    for(const auto& [key,text]:tracks)
        if(key.first==mode&&std::abs(key.second-center)<=tolerance)return text;
    throw std::runtime_error("Missing "+std::string(mode_name(mode))+" near "+std::to_string(center)+" Hz");
}
std::vector<float> waveform(Config config,std::string text) {
    Transmitter tx(config,std::move(text));
    std::vector<float> pcm,block(193);
    while(auto n=tx.read(block))pcm.insert(pcm.end(),block.begin(),block.begin()+n);
    return pcm;
}
void independent() {
    for(auto [mode,name]:legacy_test::mfsk_profiles) {
        const auto pcm=legacy_test::fixture(std::string(name)+"-fldigi-4.2.06.s16le");
        const auto result=browse(pcm);
        const auto text=found(result,mode,1500.,6.);
        const auto expected=is_contestia(mode)?"CQ DE K1ABC TEST 123 QTH FN42\n":"CQ de K1ABC Test 123 QTH FN42\r\n";
        if(text!=expected||result.size()!=1)
            throw std::runtime_error(std::string(name)+" blind recording generated missing, extra or duplicate text");
    }
}
void mixed_stations() {
    for(auto mode:{Mode::olivia8_250, Mode::contestia8_250, Mode::contestia16_500,
                   Mode::olivia16_1000, Mode::olivia32_1000, Mode::contestia64_2000}) {
        const std::string first="CQ ALPHA 73\n",second="CQ BRAVO 42\n";
        auto mix=waveform({mode,1821.3},first);
        const auto psk=waveform({Mode::bpsk31,495.7},second);
        const std::size_t shift=2*sample_rate;
        mix.resize(std::max(mix.size(),shift+psk.size())+2*sample_rate);
        for(std::size_t i=0;i<psk.size();++i)mix[shift+i]+=.6f*psk[i];
        const auto tracks=browse(mix);
        if(found(tracks,mode,1821.3,7.)!=first||found(tracks,Mode::bpsk31,495.7,2.)!=second||tracks.size()!=2)
            throw std::runtime_error(std::string(mode_name(mode))+" with later BPSK31 generated missing, extra or duplicate text");
    }
}
void crowded_psk(int count) {
    // The doubled-frequency products from a regular comb can obscure
    // its individual carrier lines even on an otherwise noiseless path.
    const auto message=[](int i){return "CQ TEST STATION "+std::to_string(i)+" 123456 73\n";};
    const auto carrier=[count](int i){
        return count==16?163.+232.5*i:102.85+177.2*i+1.3*((i+3)%4);
    };
    std::vector<float> mix(18*sample_rate);
    for(int i=0;i<count;++i) {
        const auto pcm=waveform({Mode::bpsk31,carrier(i)},message(i));
        const std::size_t offset=count==16?400*(i%5):139*(i%7);
        const float gain=count==16?.05f:.032f+.005f*((i+3)%5);
        if(offset+pcm.size()>mix.size())throw std::runtime_error("Crowded PSK input truncated");
        for(std::size_t j=0;j<pcm.size();++j)mix[offset+j]+=gain*pcm[j];
    }
    const auto tracks=browse(mix);
    for(int i=0;i<count;++i)if(found(tracks,Mode::bpsk31,carrier(i),2.)!=message(i))
        throw std::runtime_error("Simultaneous PSK idle pairs lost or repeated text");
    if(tracks.size()!=static_cast<std::size_t>(count))throw std::runtime_error("Crowded PSK generated spurious tracks");
}
void cw_at_idle_spacing() {
    auto mix=waveform({Mode::morse,1447.65},"CQ ALPHA 73");
    const auto other=waveform({Mode::morse,1572.65},"CQ BRAVO 42");
    mix.resize(std::max(mix.size(),other.size())+3*sample_rate);
    for(std::size_t i=0;i<other.size();++i)mix[i]+=other[i];
    const auto tracks=browse(mix);
    if(tracks.size()!=2||found(tracks,Mode::morse,1447.65,3.)!="CQ ALPHA 73"||
       found(tracks,Mode::morse,1572.65,3.)!="CQ BRAVO 42")
        throw std::runtime_error("Two CW stations mistaken for a BPSK125 idle pair");
}
void recorded_cw() {
    // These recordings contain an unkeyed beacon lead-in and a teaching
    // demonstration respectively. Keep the original audio, including the
    // lead-in, in both the tuned and blind paths.
    for(const auto& [filename,carrier,expected,size]:{
            std::tuple{"NonDirectional-Beacon-WG.s16le",412.,"WG",97141u},
            std::tuple{"hand-sending-we-do.s16le",780.,"WE DO",28800u}}) {
        auto audio=legacy_test::fixture(filename,32768.);
        if(audio.size()!=size)throw std::runtime_error("Recorded CW fixture length changed");
        // Continue capture after the excerpt, so the last character can
        // finish on observed silence without an end-of-stream flush.
        audio.resize(audio.size()+6*sample_rate);
        std::string tuned;
        Receiver receiver({Mode::morse,carrier},[&](std::string_view s){tuned+=s;});
        for(std::size_t at=0;at<audio.size();at+=317)
            receiver.push(std::span(audio).subspan(at,std::min<std::size_t>(317,audio.size()-at)));
        if(tuned!=expected)throw std::runtime_error(std::string(filename)+" tuned CW: "+tuned);

        Tracks tracks;
        std::vector<std::uint64_t> stamps;
        std::size_t supplied=0;
        SignalBrowser browser(1,[&](Config c,std::string_view s){tracks[{c.mode,c.carrier_hz}]+=s;},
            [&](Config c,std::string_view s,std::uint64_t end) {
                if(!end||end>supplied)throw std::runtime_error("Recorded CW timestamp outside capture");
                if(c.mode==Mode::morse&&std::abs(c.carrier_hz-carrier)<5)
                    for(char ch:s)if(ch>='A'&&ch<='Z')stamps.push_back(end);
            });
        while(supplied<audio.size()) {
            const auto count=std::min<std::size_t>(317,audio.size()-supplied);
            const auto at=supplied;supplied+=count;
            browser.push(std::span(audio).subspan(at,count));
        }
        if(tracks.size()!=1||found(tracks,Mode::morse,carrier,5.)!=expected)
            throw std::runtime_error(std::string(filename)+" blind CW differed or duplicated");
        if(std::string_view(expected)=="WG") {
            constexpr std::uint64_t ends[]{63400,75840};
            if(stamps.size()!=2)throw std::runtime_error("Beacon CW timestamps missing");
            for(unsigned i=0;i<2;++i)
                if(std::abs(double(stamps[i])-double(ends[i]))>sample_rate*.035)
                    throw std::runtime_error("Beacon CW timestamp lost its audio position");
        }
    }
}
void harmonic_cw() {
    // Two independent stations an octave apart must survive harmonic
    // rejection when their keying differs. The upper station is weaker.
    auto mix=waveform({Mode::morse,700},"CQ ALPHA 73");
    const auto upper=waveform({Mode::morse,1400},"CQ BRAVO 42");
    constexpr std::size_t delay=sample_rate*3/10;
    mix.resize(std::max(mix.size(),delay+upper.size())+6*sample_rate);
    for(std::size_t i=0;i<upper.size();++i)mix[delay+i]+=.3f*upper[i];
    const auto tracks=browse(mix);
    if(tracks.size()!=2||found(tracks,Mode::morse,700,3.)!="CQ ALPHA 73"||
       found(tracks,Mode::morse,1400,3.)!="CQ BRAVO 42")
        throw std::runtime_error("Independent octave-separated CW stations were suppressed or duplicated");
}
void alphabet_changes() {
    // Identical tone grids, different codebooks. Both directions must
    // retain the initial character without replaying the old track.
    for(auto a:{Mode::olivia8_250,Mode::contestia8_250}) {
        const auto b=is_olivia(a)?Mode::contestia8_250:Mode::olivia8_250;
        auto audio=waveform({a,1702.7},"CQ FIRST 73\n");
        const auto next=waveform({b,1702.7},"CQ SECOND 73\n");
        audio.insert(audio.end(),next.begin(),next.end());
        audio.resize(audio.size()+7*sample_rate);
        const auto tracks=browse(audio);
        if(tracks.size()!=2||found(tracks,a,1702.7,7.)!="CQ FIRST 73\n"||
           found(tracks,b,1702.7,7.)!="CQ SECOND 73\n")
            throw std::runtime_error("Olivia/Contestia alphabet change lost or repeated text");
    }
}
void overlapping_cw() {
    // No verified transcript. Check repeatable fragments from two different
    // carriers in the entire independent 40 m recording, without hints.
    const auto tracks=browse(legacy_test::wikipedia_cw());
    const auto primary=found(tracks,Mode::morse,1607.4,5.);
    const auto secondary=found(tracks,Mode::morse,1999.,5.);
    if(primary.find("K9JM 228 U")==primary.npos||secondary.find("K7NT")==secondary.npos||
       secondary.find("EWA")==secondary.npos)throw std::runtime_error("Lost a recorded CW station");
    for(const auto& [key,text]:tracks)if(key.first!=Mode::morse||text.size()>1024)
        throw std::runtime_error("Unexpected mode or excessive text in the recorded CW mixture");
}
void repeated_cw() {
    // Give both onsets the same silent lead-in and FFT alignment so the
    // exact estimated carrier recurs. Starting at sample zero instead
    // gives two distinct estimates because the first FFT lacks pre-roll.
    const auto cw=waveform({Mode::morse,1702.7},"CQ TEST");
    constexpr auto lead=8*2048;
    std::vector<float> audio(lead);
    audio.insert(audio.end(),cw.begin(),cw.end());
    audio.resize(lead+(cw.size()+7*sample_rate+2047)/2048*2048);
    audio.insert(audio.end(),cw.begin(),cw.end());
    audio.resize(audio.size()+7*sample_rate);
    const auto tracks=browse(audio);
    if(tracks.size()!=1||found(tracks,Mode::morse,1702.7,3.)!="CQ TEST\nCQ TEST")
        throw std::runtime_error("Retired Morse track did not separate repeated messages");
}
}
int main() {
    try {
        crowded_psk(16);crowded_psk(20);cw_at_idle_spacing();repeated_cw();
        alphabet_changes();independent();mixed_stations();overlapping_cw();recorded_cw();harmonic_cw();
        std::cout<<"Legacy automatic discovery, independent recordings and mixed stations passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
