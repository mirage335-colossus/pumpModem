#include "../replay/receiver.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace datapump::tunnel;

int main(int argc,char** argv) try {
    std::cout<<std::setprecision(12);
    const bool control=argc==4 && std::string_view(argv[3])=="--control";
    if(argc!=3&&!control) throw std::runtime_error("usage: replay PROJECTED_12KHZ_F32LE PROJECTION_MAP.tsv [--control]");
    std::ifstream pcm(argv[1],std::ios::binary|std::ios::ate);
    if(!pcm)throw std::runtime_error("PCM open failed");
    const auto bytes=pcm.tellg();
    if(bytes<0||bytes%4)throw std::runtime_error("PCM length is not float32 aligned");
    pcm.seekg(0);
    std::vector<float> audio(static_cast<std::size_t>(bytes)/4);
    if(!pcm.read(reinterpret_cast<char*>(audio.data()),bytes))throw std::runtime_error("PCM read failed");
    std::ifstream map(argv[2]);if(!map)throw std::runtime_error("projection map open failed");
    std::string line;double epoch=0,origin=0,rate=0;std::size_t source_samples=0;
    while(std::getline(map,line)) {
        std::istringstream row(line);std::string key;row>>key;
        if(key=="output_epoch_utc")row>>epoch;
        else if(key=="source_origin_utc")row>>origin;
        else if(key=="source_clock_hz")row>>rate;
        else if(key=="source_samples")row>>source_samples;
    }
    if(!(epoch>0&&origin>0&&rate>0&&source_samples>0))
        throw std::runtime_error("projection provenance is incomplete");
    // The native projection output is 12 kHz FM discriminator audio. The
    // production PageReceiver receives 48 kHz and averages each group of four.
    // Repeat each discriminator sample four times so that production averaging
    // recovers the exact projected sequence.
    const double captured_begin=std::max(epoch,origin);
    const double captured_end=std::min(epoch+double(audio.size())/12000.,
                                       origin+double(source_samples)/rate);
    if(!(captured_end>captured_begin))throw std::runtime_error("No recording overlap");
    const auto first=static_cast<std::size_t>(std::ceil((captured_begin-epoch)*12000.));
    const auto last=static_cast<std::size_t>(std::floor((captured_end-epoch)*12000.));
    if(last<=first)throw std::runtime_error("projection has no real captured audio in its output interval");
    std::size_t rows=0,covered=0,hits=0,strong_hits=0,verified=0;
    std::optional<sonate::Reception> latest;
    ReplayReceiver receiver;
    constexpr std::size_t block12=3000;
    for(std::size_t offset=first;offset<last;) {
        const auto n=std::min(block12,last-offset);
        std::vector<float> upsampled(n*4);
        for(std::size_t i=0;i<n;++i)
            std::fill_n(upsampled.begin()+4*i,4,audio[offset+i]);
        // UTC precision is derived from the projection's stated uniform
        // output clock, rather than the receiver's callback arrival clock.
        // The independent negative control observes audio 1.10 s later.
        const double utc=epoch+static_cast<double>(offset)/12000.-(control?1.10:0.);
        auto got=receiver.consume(utc,upsampled,offset==first,sonate::Input::fm);
        ++rows;covered+=upsampled.size();
        offset+=n;
        if(got) {
            latest=std::move(got);++hits;
            strong_hits+=latest->decision.strong();
            verified+=bool(latest->message);
            std::cout<<"slot_utc="<<latest->slot.utc<<" strong="<<latest->strong
                     <<" field_strong="<<latest->decision.strong()
                     <<" position="<<latest->slot.position<<" value="<<latest->decision.value
                     <<" vote="<<latest->decision.vote<<" ratio="<<latest->decision.ratio
                     <<" delay_s="<<latest->decision.delay<<" tone_hz="<<latest->decision.hz
                     <<" page_verified="<<bool(latest->message)<<'\n';
        }
    }
    auto final=receiver.finish_pass();
    const auto padded=std::size_t(std::count(audio.begin(),audio.end(),0.f));
    std::cout<<"capture_utc_begin="<<captured_begin<<" capture_utc_end="<<captured_end
             <<" projected_epoch_utc="<<epoch<<" source_clock_hz="<<rate<<" control="<<control
             <<" blocks="<<rows<<" samples="<<covered<<" seconds="<<double(covered)/48000.
             <<" completed_fields="<<hits<<" strong_fields="<<strong_hits
             <<" verified_messages_during_stream="<<verified
             <<" verified_at_finish="<<bool(final&&final->message)
             <<" zero_samples_in_projected_file="<<padded<<'\n';
    if(final&&final->message)
        std::cout<<"verified_bytes="<<final->message->bytes.size()
                 <<" signed="<<final->message->authenticated<<'\n';
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 2;}
