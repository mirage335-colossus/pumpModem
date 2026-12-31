#include "../replay/receiver.hpp"
#include "gui/tunnel/packet_carrier.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "matrix_field_capture.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump::tunnel;
using datapump::gui::tunnel_ui::IfAudioProjector;

int main(int argc,char** argv) try {
    std::cout<<std::setprecision(12);
    if(argc<3||argc>6)
        throw std::runtime_error("usage: replay_if INPUT.s16|INPUT.adpcm EAR.map.tsv [--control] [--seconds N]");
    bool control=false;double seconds=0;
    for(int i=3;i<argc;++i) {
        const std::string arg=argv[i];
        if(arg=="--control")control=true;
        else if(arg=="--seconds"&&i+1<argc)seconds=std::stod(argv[++i]);
        else throw std::runtime_error("invalid replay option");
    }
    std::ifstream meta(argv[2]);if(!meta)throw std::runtime_error("ear map open failed");
    double origin=0,rate=0,output_epoch=0,output_rate=0;
    std::size_t source_samples=0,output_samples=0;std::string line;
    while(std::getline(meta,line)) {
        std::istringstream row(line);std::string key;row>>key;
        if(key=="source_origin_utc")row>>origin;
        else if(key=="source_clock_hz")row>>rate;
        else if(key=="source_samples")row>>source_samples;
        else if(key=="output_epoch_utc")row>>output_epoch;
        else if(key=="output_rate_hz")row>>output_rate;
        else if(key=="output_samples")row>>output_samples;
    }
    if(!(origin>0&&rate>0&&source_samples>0&&output_epoch>0&&output_rate>0&&output_samples>0))
        throw std::runtime_error("source clock or output interval missing from projector map");

    std::vector<std::int16_t> samples;
    const std::filesystem::path input=argv[1];
    if(input.extension()==".adpcm")samples=matrix_field::read_adpcm(input);
    else if(input.extension()==".s16") {
        std::ifstream f(input,std::ios::binary|std::ios::ate);
        if(!f)throw std::runtime_error("s16 audio open failed");
        const auto end=f.tellg();
        if(end<0||end%2)throw std::runtime_error("s16 input has incomplete sample");
        samples.resize(static_cast<std::size_t>(end)/2);f.seekg(0);
        if(!samples.empty()&&!f.read(reinterpret_cast<char*>(samples.data()),end))
            throw std::runtime_error("s16 input read failed");
    } else throw std::runtime_error("input must be s16 or adpcm");
    // Recorder maps can describe an earlier immutable snapshot while the
    // capture continues. Never feed samples beyond that timestamped extent.
    if(samples.size()>source_samples)samples.resize(source_samples);
    IfAudioProjector projector;
    ReplayReceiver receiver;
    std::size_t blocks=0,processed=0,fields=0,strong_fields=0,verified=0;
    constexpr std::size_t chunk=12000;
    const auto source_limit=std::min(samples.size(),source_samples);
    const double output_end=output_epoch+static_cast<double>(output_samples)/output_rate;
    const double captured_begin=std::max(origin,output_epoch);
    const double captured_end=std::min(origin+static_cast<double>(source_limit)/rate,output_end);
    if(!(captured_end>captured_begin))throw std::runtime_error("no captured audio overlaps mapped output interval");
    const auto first=std::min(source_limit,static_cast<std::size_t>(
        std::max(0.,std::ceil((captured_begin-origin)*rate))));
    auto last=std::min(source_limit,static_cast<std::size_t>(
        std::max(0.,std::floor((captured_end-origin)*rate))));
    if(seconds>0)last=std::min(last,first+static_cast<std::size_t>(seconds*rate));
    if(last<=first)throw std::runtime_error("mapped capture interval has no complete input samples");
    std::size_t offset=first;
    // Project the samples directly preceding the scored interval to warm the
    // same FIR history the running GUI carries through contiguous capture.
    if(first>0) {
        const auto warm=std::min(chunk,first);
        const auto warm_start=first-warm;
        std::vector<float> raw(warm);
        for(std::size_t i=0;i<warm;++i)raw[i]=static_cast<float>(samples[warm_start+i])/32768.f;
        (void)projector.process(raw,warm_start==0,false);
    }
    for(;offset<last;) {
        const auto n=std::min(chunk,last-offset);
        std::vector<float> raw(n);
        for(std::size_t i=0;i<n;++i)raw[i]=static_cast<float>(samples[offset+i])/32768.f;
        const bool projection_gap=offset==first&&first==0;
        const auto projected=projector.process(raw,projection_gap,false);
        if(projected.size()!=raw.size())
            throw std::runtime_error("GUI IF projector returned a mismatched block size");
        const double utc=origin+static_cast<double>(offset)/rate-(control?1.10:0.);
        auto hit=receiver.consume(utc,projected,offset==first,sonate::Input::usb);
        ++blocks;processed+=projected.size();offset+=n;
        if(hit) {
            ++fields;strong_fields+=hit->decision.strong();verified+=bool(hit->message);
            std::cout<<"slot_utc="<<hit->slot.utc<<" strong="<<hit->strong
                     <<" field_strong="<<hit->decision.strong()
                     <<" position="<<hit->slot.position<<" value="<<unsigned(hit->decision.value)
                     <<" vote="<<hit->decision.vote<<" ratio="<<hit->decision.ratio
                     <<" delay_s="<<hit->decision.delay<<" tone_hz="<<hit->decision.hz
                     <<" page_verified="<<bool(hit->message)<<'\n';
        }
    }
    auto final=receiver.finish_pass();
    std::cout<<"capture_utc_begin="<<captured_begin<<" capture_utc_end="<<captured_end
             <<" output_epoch_utc="<<output_epoch<<" output_end_utc="<<output_end
             <<" source_origin_utc="<<origin<<" source_clock_hz="<<rate
             <<" decoded_samples="<<processed<<" seconds="<<double(processed)/rate
             <<" blocks="<<blocks<<" fields="<<fields<<" strong_fields="<<strong_fields
             <<" verified_messages_during_stream="<<verified
             <<" verified_at_finish="<<bool(final&&final->message)
             <<" control_offset_s="<<(control?1.10:0.)<<'\n';
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 2;}
