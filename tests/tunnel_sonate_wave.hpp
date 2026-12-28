#pragma once

#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/stream.hpp"
#include "datapump/tunnel/transmit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace sonate_test {

// Simulate a complete series of packet attempts and blind SSB reception.
// The RF link and retransmission gate come from SONATE's physical scenario.
// The decoder receives only the sampled returned waveform.
inline bool waveform(const datapump::satellite::Orbit& orbit,
                     datapump::satellite::Site station,double open_utc,
                     unsigned divider,unsigned count,unsigned bits,
                     const datapump::tunnel::SonateScenario& scenario,
                     datapump::tunnel::DownlinkConfig channel) {
    using namespace datapump::tunnel;
    if((divider!=50&&divider!=100)||count>80||
       !std::isfinite(open_utc)||open_utc<0)
        throw std::invalid_argument("Invalid SONATE-2 Tunnel waveform trial geometry");
    if((divider==50&&count<40)||(divider==100&&count<60))
        throw std::invalid_argument("SONATE-2 page trial is shorter than the coded train");
    std::string_view text;
    if(bits==nano_page_bits)text="ab3pi";
    else if(bits==18)text="ab3pi 1";
    else if(bits==short_page_bits)text="ab3pj 1 go";
    else throw std::invalid_argument("Unsupported SONATE-2 page size");
    const std::vector<std::uint8_t> source(text.begin(),text.end());
    if(text_layout(source).dictionary_bits!=bits)
        throw std::logic_error("SONATE-2 test page does not match the shared dictionary");

    constexpr std::string_view channel_id="0";
    const auto record=seal_page(Keys{},channel_id,source,
        static_cast<std::int64_t>(std::floor(open_utc)));
    const unsigned sweeps=divider==50?2u:1u;
    Sender sender(record,divider,sweeps,0,true);
    const double exchange=exchange_seconds(divider,.35,true);
    Receiver receiver(Keys{},std::string(channel_id),divider,
        Search{.frequency_radius_hz=3,.intensive=true,.workers=2,
               .page=true,.ssb=true,.ssb_radius_hz=450});

    std::size_t repeated=0,unavailable=0,below_horizon=0,greeting=0,busy=0,weak_uplink=0;
    std::size_t detections=0,delivered=0;
    bool message_contract_ok=true;
    double weakest_cn0=std::numeric_limits<double>::infinity();
    double strongest_cn0=-std::numeric_limits<double>::infinity();
    for(unsigned i=0;i<count;++i) {
        const double at=open_utc+1.+i*exchange;
        const auto uplink=transmit("AB3PI","DP0SNX",sender.payload_at(i));
        const double phase=std::fmod(.731*i,2*std::numbers::pi);
        const auto downlink=transmit("AB3PI","DP0SNX",sender.payload_at(i),
            TransmitOptions{.path_repeated=true,.opening_flags=18,.closing_flags=4,
                            .initial_phase=phase});
        const double up_seconds=double(uplink.size())/sample_rate;
        const double down_seconds=double(downlink.size())/sample_rate;
        auto geometry=sonate_geometry(orbit,{},station,station,at,
                                      up_seconds,down_seconds,.35);
        auto result=sonate_exchange(geometry,scenario,channel);
        switch(result.status) {
        case SonateStatus::repeated:
            ++repeated;
            weakest_cn0=std::min(weakest_cn0,result.cn0_db_hz);
            strongest_cn0=std::max(strongest_cn0,result.cn0_db_hz);
            result.channel.front_end=FrontEnd::usb;
            result.channel.rf_offset_hz=ssb_carrier_hz+43.;
            result.channel.rf_drift_hz_s=(i%2)?1.:-1.;
            {
                const auto output=simulate_downlink(downlink,result.channel);
                receiver.discontinuity();
                receiver.consume(output.samples);
                receiver.finish_capture();
                for(const auto& message:receiver.take_messages()) {
                    ++delivered;
                    if(message.bytes!=source||message.file||message.authenticated||message.save_allowed())
                        message_contract_ok=false;
                }
            }
            break;
        case SonateStatus::inactive:++unavailable;break;
        case SonateStatus::horizon:++below_horizon;break;
        case SonateStatus::greeting:++greeting;break;
        case SonateStatus::busy:++busy;break;
        case SonateStatus::weak_uplink:++weak_uplink;break;
        }
    }
    detections=receiver.stripes_received();
    std::cout<<"SONATE-2 "<<divider<<"x "<<bits<<"-bit page · "<<count
        <<" exchanges · repeated "<<repeated<<" · inactive "<<unavailable
        <<" · horizon "<<below_horizon<<" · greeting "<<greeting
        <<" · busy "<<busy<<" · weak uplink "<<weak_uplink
        <<" · decoded stripes "<<detections<<" · delivered "<<delivered
        <<" · midpoint C/N0 ";
    if(repeated)std::cout<<std::fixed<<std::setprecision(1)<<weakest_cn0
                         <<".."<<strongest_cn0<<" dB-Hz";
    else std::cout<<"unavailable";
    const bool complete=message_contract_ok&&delivered==1;
    std::cout<<" · complete "<<(complete?"yes":"no")<<std::endl;
    if(!message_contract_ok||delivered>1)
        throw std::runtime_error("SONATE-2 simulation violated the exact unsigned read-only page contract");
    return complete;
}

} // namespace sonate_test
