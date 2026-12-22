// Compare IC-7100 USB audio with the FT events logged by the independent
// live satellite detector on 2026-12-22 UTC. No radio, inference about
// station identity, or regeneration of the live virtual dial is involved.
// Input is contiguous little-endian float32 mono PCM at 8 kHz, its sample
// log (block-end UTC, sample offset, block count, rate, zero count = gap)
// and the live log ("D UTC dial kind audio snr text [snr ...] [rate ...]").
// Use the two native Legacy browsers with a continuous replay cursor, as if
// historical search was enabled throughout and kept up with the producer.
// This measures offline decoder coverage, not real-time CPU service.
// Match exact text and FT mode, with burst midpoints within one second.
// The two receivers have different tuning, window origins and bank resets.
// A difference in counts cannot be attributed to one of those factors alone.
#include "datapump/legacy/ftx.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
using namespace datapump::legacy;
static_assert(std::endian::native==std::endian::little && sizeof(float)==4);
struct Hit {
    double utc;
    int mode;
    std::string text;
    bool field=false,live=false,history=false;
};
struct Comparison {
    bool gpu=false;
    std::vector<Hit> hits;
    void add(Hit next) {
        for(auto& h:hits) {
            if(h.mode!=next.mode||std::abs(h.utc-next.utc)>=1||h.text!=next.text)continue;
            h.field|=next.field;h.live|=next.live;h.history|=next.history;
            return;
        }
        hits.push_back(std::move(next));
    }
    void field_log(std::istream& input) {
        for(std::string line;std::getline(input,line);) {
            if(!line.starts_with("D "))continue;
            std::istringstream row(line.substr(2));
            std::string dial,audio,snr,text;
            double utc;
            int kind;
            if(!(row>>utc>>dial>>kind>>audio>>snr))throw std::runtime_error("Bad event");
            if(kind!=1&&kind!=2)continue;
            std::getline(row>>std::ws,text);
            for(auto suffix:{" snr "," rate "})if(auto i=text.find(suffix);i!=std::string::npos)text.resize(i);
            if(text.empty())throw std::runtime_error("Missing event text");
            add({utc,kind==1?4:8,std::move(text),true});
        }
    }
    void replay(std::span<const float> samples,double epoch,bool history) {
        FtxBrowser browser(history,[&](Config c,std::string_view text,std::int64_t start,bool) {
            auto duration=c.mode==Mode::ft4?40320:101120;
            if(start+duration<=0)return;
            add({epoch+double(start+duration/2)/sample_rate,c.mode==Mode::ft4?4:8,
                std::string(text),false,!history,history});
        },!history,gpu);
        browser.push(samples);
        if(gpu) {
            const auto stats=browser.statistics();
            std::cerr<<(history?"Intensive":"Ordinary")<<" · "<<stats.gpu_status
                     <<" · "<<stats.gpu_windows<<" GPU searches\n";
            if(stats.windows&&(!stats.gpu_windows||!stats.gpu_status.starts_with("Vulkan")))
                throw std::runtime_error("Physical GPU search requested but unavailable");
        }
    }
    void run(const char* path,const char* blocks,const char* field) {
        std::ifstream raw(path,std::ios::binary),timing(blocks),events(field);
        if(!raw||!timing||!events)throw std::runtime_error("Missing input");
        field_log(events);
        std::vector<float> samples;
        std::size_t count=0,offset=0,n=0;
        double epoch=0,end=0;
        int rate=0;
        while(timing>>end>>offset>>n>>rate) {
            if(offset!=count||n>65536||count+n>600*sample_rate||!std::isfinite(end))
                throw std::runtime_error("Bad sample log");
            if(!n) {
                if(samples.empty())continue;
                std::cout<<"segment "<<epoch<<" offset "<<count-samples.size()<<" samples "<<samples.size()<<'\n';
                replay(samples,epoch,false);
                replay(samples,epoch,true);
                samples.clear();
                continue;
            }
            if(rate!=sample_rate)throw std::runtime_error("Expected 8 kHz");
            if(samples.empty())epoch=end-double(n)/sample_rate;
            if(std::abs(end-(epoch+double(samples.size()+n)/sample_rate))>.25)
                throw std::runtime_error("Missing gap marker");
            const auto pos=samples.size();
            samples.resize(pos+n);
            if(!raw.read(reinterpret_cast<char*>(samples.data()+pos),n*sizeof(float)))
                throw std::runtime_error("Truncated capture");
            count+=n;
        }
        if(!count||!timing.eof()||!samples.empty()||raw.peek()!=EOF)
            throw std::runtime_error("Incomplete capture or sample log");
        std::sort(hits.begin(),hits.end(),[](const Hit& a,const Hit& b){return a.utc<b.utc;});
        for(const auto& h:hits)
            std::cout<<h.utc<<" FT"<<h.mode<<" "<<(h.field?'F':'-')<<(h.live?'L':'-')<<(h.history?'H':'-')
                     <<" "<<h.text<<'\n';
        std::cout<<"summary "<<path<<" seconds "<<double(count)/sample_rate;
        auto tally=[&](auto f){return std::count_if(hits.begin(),hits.end(),f);};
        std::cout<<" field "<<tally([](auto& h){return h.field;})
                 <<" live "<<tally([](auto& h){return h.live;})
                 <<" deep_added "<<tally([](auto& h){return !h.live&&h.history;})
                 <<" overlap_live "<<tally([](auto& h){return h.field&&h.live;})
                 <<" overlap_either "<<tally([](auto& h){return h.field&&(h.history||h.live);})
                 <<" FT8_union "<<tally([](auto& h){return h.mode==8;})<<std::endl;
    }
};
}
int main(int argc,char** argv) try {
    const bool gpu=argc>1&&std::string_view(argv[1])=="--require-gpu";
    const int first=gpu?2:1;
    if(argc<first+3||(argc-first)%3)throw std::runtime_error("Usage: rs44-tracked-replay [--require-gpu] AUDIO.f32 SAMPLES.log PASS.log [...]");
    std::cout<<std::fixed<<std::setprecision(5);
    for(int i=first;i<argc;i+=3)Comparison{gpu}.run(argv[i],argv[i+1],argv[i+2]);
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
