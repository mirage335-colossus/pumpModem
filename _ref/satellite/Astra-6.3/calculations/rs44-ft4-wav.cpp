// Replay isolated 7.5 s mono slots or full 8 kHz windows in measurements/rs44-20261222-am.
// No orbital correction is needed or applied to these already corrected files.
#include "datapump/legacy/ftx.hpp"
#include "datapump/modem.hpp"
#include "datapump/offline.hpp"
#include "datapump/resampler.hpp"
#include <array>
#include <bit>
#include <fstream>
#include <iostream>
#include <limits>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace datapump;
int main(int argc,char** argv) try {
    offline::enforce();
    const bool floats=argc>1 && std::string_view(argv[1])=="--f32";
    const int first=floats?2:1;
    if(argc<=first)throw std::invalid_argument("Supply FT4 WAVs or --f32 and 8 kHz recordings");
    for(int i=first;i<argc;++i) {
        std::ifstream stream(argv[i],std::ios::binary);
        if(!stream)throw std::runtime_error("Cannot open input");
        std::cout<<argv[i]<<"\n";
        legacy::FtxBrowser browser(true,[](legacy::Config c,std::string_view text,std::int64_t at,bool){
            std::cout<<legacy::mode_name(c.mode)<<" "<<at/8000.<<" s "<<c.carrier_hz<<" Hz "
                     <<(c.historical_search?"intensive ":"ordinary ")<<text<<"\n";
        },true,false);
        std::array<float,4096> out;
        if(floats) {
            static_assert(std::endian::native==std::endian::little && sizeof(float)==4 &&
                          std::numeric_limits<float>::is_iec559);
            while(stream.read(reinterpret_cast<char*>(out.data()),sizeof(out))||stream.gcount()) {
                if(stream.gcount()%sizeof(float))throw std::runtime_error("Partial 8 kHz sample");
                browser.push(std::span(out).first(stream.gcount()/sizeof(float)));
            }
            if(!stream.eof()||stream.bad())throw std::runtime_error("Recording read failed");
        } else {
            auto wav=modem::read_wav(stream,1024*1024);
            if(wav.sample_rate!=12000||wav.samples.size()!=90000)
                throw std::invalid_argument("Expected one 12 kHz FT4 slot");
            audio::Resampler resample(wav.sample_rate,8000);
            std::span<const float> in(wav.samples);
            while(!resample.finished()) {
                const auto n=resample.process(in,out,true);
                if(!n.consumed&&!n.produced&&!resample.finished())throw std::runtime_error("Resampler stalled");
                browser.push(std::span(out).first(n.produced));
                in=in.subspan(n.consumed);
            }
        }
        browser.push(std::vector<float>(32000));
    }
} catch(const std::exception& error) {
    std::cerr<<error.what()<<"\n";
    return 1;
}
