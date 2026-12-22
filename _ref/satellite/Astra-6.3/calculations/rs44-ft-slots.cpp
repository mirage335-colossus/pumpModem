// Replay the single retained D3 segment through the application monitor.
// The capture's original times are data. This never sets a clock, opens
// audio, starts a radio controller or regenerates a corrected dial.
#include "gui/legacy/ft_slots.hpp"
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <thread>

int main(int argc,char** argv) try {
    using namespace datapump::legacy;
    using namespace std::chrono;
    static_assert(std::endian::native==std::endian::little&&sizeof(float)==4);
    if(argc!=3)throw std::runtime_error("Expected d3.f32 and d3.samples");
    std::ifstream pcm(argv[1],std::ios::binary),blocks(argv[2]);
    if(!pcm||!blocks)throw std::runtime_error("Missing D3 recording or block log");
    Monitor monitor;
    monitor.configure(true,1,false,Monitor::Scope::satellite);
    auto send=monitor.timed_observer();
    const auto wall=system_clock::now();
    const auto tick=steady_clock::now();
    const auto deadline=tick+90s;
    std::size_t total=0,offset,count;
    int rate;
    double utc;
    unsigned live=0,deep=0;
    auto pump=[&](bool history) {
        for(;;) {
            const auto state=monitor.poll();
            if(state.loss||steady_clock::now()>deadline)throw std::runtime_error(state.status);
            for(const auto& d:state.detections) {
                if(!is_ft(d.config.mode))continue;
                if(!d.ft_start_utc)throw std::runtime_error("Lost D3 sample time");
                const auto label=datapump::gui::legacy_ui::ft_rx_label(d,false);
                const auto t=*d.ft_start_utc-FtSlot::offset(d.config.mode);
                const auto slot=FtSlot::boundary_at(d.config.mode,t+FtSlot::period(d.config.mode)/2);
                std::cout<<label<<mode_name(d.config.mode)<<(d.config.historical_search?" deep ":" live ")
                         <<std::fixed<<std::setprecision(3)<<duration<double>(t-slot).count()<<" s  "<<d.text<<'\n';
                ++(d.config.historical_search?deep:live);
            }
            if(!history&&state.sample_end==total)return;
            if(history&&state.ft_status.find(" deep")!=std::string::npos&&
               state.ft_status.find("pending")==std::string::npos)return;
            std::this_thread::sleep_for(1ms);
        }
    };
    bool closed=false;
    while(blocks>>utc>>offset>>count>>rate) {
        if(closed||offset!=total||count>16000||count+total>287748||!std::isfinite(utc)||
           utc<1797902924||utc>1797902961)throw std::runtime_error("Unexpected D3 timeline");
        const auto end=tick+duration_cast<steady_clock::duration>(duration<double>(utc)-wall.time_since_epoch());
        if(!count) {
            if(total)closed=true;
            else send({},sample_rate,end);
            continue;
        }
        std::vector<float> block(count);
        if(rate!=sample_rate||!pcm.read(reinterpret_cast<char*>(block.data()),count*sizeof(float)))
            throw std::runtime_error("Missing D3 samples");
        total+=count;
        send(block,rate,end);
        pump(false);
    }
    if(!closed||total!=287748||pcm.peek()!=EOF)throw std::runtime_error("Expected one complete D3 segment");
    // Search only audio retained before the final segment boundary.
    monitor.configure(true,1,true,Monitor::Scope::satellite);
    pump(true);
    std::cout<<total<<" samples, "<<live<<" live, "<<deep<<" additional deep\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
