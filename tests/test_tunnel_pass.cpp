#include "gui/tunnel/session.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/simulation.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace datapump::tunnel;
namespace {
void check(bool okay,const char* why) {if(!okay)throw std::runtime_error(why);}

// One fixed-size page is carried in one sweep. The simulated spacecraft
// regenerates the standard outer packet, while the receiver sees raw PCM only.
void page_pass(unsigned divider,std::size_t burst_start,bool leading=false,
               bool trailing=false,bool noisy=false) {
    constexpr std::string_view text="CQ AB3PI EM10 73";
    static_assert(text.size()==page_source_bytes);
    const std::vector<std::uint8_t> source(text.begin(),text.end());
    const auto record=seal_page(Keys{},"0",source,1766700000);
    using namespace datapump::gui::tunnel_ui;
    Settings local;
    Memory memory;
    const auto& target=*relay("iss-vhf");
    const bool automatic=leading&&trailing&&!noisy;
    // The local forecast would select the opposite rate in each case.
    // Feed every profile that would actually be listening to this PCM.
    local.simulation_seconds=divider==100?300:510;
    const auto listeners=automatic?memory.listen_live(local,target):
        Memory::Listeners{&memory.listen_to(local,target,divider,true)};
    // Keep a separate serial reference for the Auto receive group. These
    // receivers see the exact same generated PCM and maintain independent
    // state, so bulk/page hypotheses and their ordered deliveries can be
    // compared with consume_group without relying on a shared workspace.
    Memory reference_memory;
    const auto serial_listeners=automatic?reference_memory.listen_live(local,target):Memory::Listeners{};
    if(automatic)check(schedule(local,target,{},0,source.size(),false).divider!=divider&&
                      std::ranges::count(listeners,nullptr)==0,"missing dual-rate Auto listener");
    Sender sender(record,divider,1,0,true);

    DownlinkConfig channel;
    channel.spread=Spread::none;channel.add_noise=noisy;
    channel.front_end=FrontEnd::usb;
    channel.loss_db=noisy?155:110;
    channel.reply_delay_seconds=.35;channel.seed=0x108000+divider;
    channel.scenario_time_seconds=0;
    const auto exchange=exchange_seconds(divider,.35,true);
    const auto count=divider==100?minimum_slow_page_exchanges:sender.payloads_total();
    const auto edge=std::max<std::size_t>(4,count/10);
    check(exchange*count<=415.0,
          "compact page does not fit a 415-second pass at the selected divider");

    unsigned lost=0,delivered=0,serial_delivered=0;
    for(std::size_t n=0;n<count;++n) {
        auto payload=sender.next_payload();check(payload.has_value(),"page sender ended early");
        // Keep scheduled edge loss separate from interior outage trials.
        const bool edge_case=leading||trailing;
        const bool periodic=!edge_case&&((n==3)||(divider>=50&&n%10==3));
        const bool edge_outage=(leading&&n<edge)||(trailing&&n>=count-edge);
        const bool burst=!edge_case&&n>=burst_start&&n<burst_start+4;
        const bool outage=periodic||burst||edge_outage;
        if(outage) {++lost;continue;}
        auto regenerated=transmit("DP0SNX","DP0SNX",*payload,
            TransmitOptions{.path_repeated=true,.opening_flags=4});
        channel.scenario_time_seconds=n*exchange;
        auto down=simulate_downlink(regenerated,channel);
        Receiver::consume_group(listeners,down.samples);
        for(auto* receiver:serial_listeners)if(receiver)receiver->consume(down.samples);
        for(auto* rx:listeners)if(rx) {
            rx->finish_capture();
            for(const auto& message:rx->take_messages()) {
                check(message.bytes==source&&!message.authenticated&&!message.file&&
                      !message.save_allowed(),"unsigned page integrity or read-only contract failed");
                ++delivered;
            }
        }
        for(auto* rx:serial_listeners)if(rx) {
            rx->finish_capture();
            for(const auto& message:rx->take_messages()) {
                check(message.bytes==source&&!message.authenticated&&!message.file&&
                      !message.save_allowed(),
                      "Serial Auto receiver changed the unsigned page contract");
                ++serial_delivered;
            }
        }
    }
    const auto expected=edge*((leading?1:0)+(trailing?1:0));
    check(lost>=(leading||trailing?expected:5),"outage fixture did not remove enough replies");
    check(delivered==1,"interleaved single-pass page was lost or delivered twice");
    if(automatic) {
        for(std::size_t i=0;i<listeners.size();++i)if(listeners[i]) {
            const auto& grouped=*listeners[i];
            const auto& reference=*serial_listeners.at(i);
            check(grouped.stripes_received()==reference.stripes_received()&&
                  grouped.blocks_received()==reference.blocks_received()&&
                  grouped.assembly_attempts()==reference.assembly_attempts(),
                  "Grouped Auto receiver differed from its isolated serial reference");
        }
        check(serial_delivered==delivered,
              "Grouped Auto delivery differed from isolated serial receivers");
    }
}

void throughput_profile() {
    using datapump::gui::tunnel_ui::Outgoing;
    // Complete a signed file in a single strong, interruption-free pass.
    const Keys key{datapump::Crypto::amateur(),datapump::fast::AmateurKey::generate()};
    std::vector<std::uint8_t> source(8248);
    for(std::size_t i=0;i<source.size();++i)source[i]=static_cast<std::uint8_t>(i*37+11);
    Outgoing tx{seal_message(key,"0",source,true,1766700000,1),1,1,0};
    check(tx.records.size()==22&&tx.total()==88&&tx.total()*exchange_seconds(1)<=600,
          "1x signed file missed its pass budget");
    Receiver receiver(key,"0",1);
    DownlinkConfig channel;channel.spread=Spread::none;channel.loss_db=110;
    unsigned delivered=0;
    while(tx.pending()) {
        channel.scenario_time_seconds=tx.next*exchange_seconds(1);
        const auto down=transmit("DP0SNX","DP0SNX",tx.payload(),{true,18,4});
        const auto reply=simulate_downlink(down,channel);
        receiver.discontinuity();receiver.consume(reply.samples);receiver.consume(std::array<float,12000>{});
        for(const auto& got:receiver.take_messages()) {
            check(got.bytes==source&&got.file&&got.authenticated&&got.save_allowed(),"changed or unsigned 1x file");
            ++delivered;
        }
        ++tx.next;
    }
    check(delivered==1,"1x file delivery count");
    std::cout<<source.size()<<" signed bytes in "<<tx.total()*exchange_seconds(1)<<" modeled seconds\n";
}
}

int main() {
    try {
        page_pass(25,8);
        page_pass(50,18);
        page_pass(100,35);
        page_pass(50,18,true,false);
        page_pass(50,18,false,true);
        page_pass(50,18,true,true);
        page_pass(100,35,true,false);
        page_pass(100,35,false,true);
        page_pass(100,35,true,true);
        page_pass(100,35,true,true,true);
        throughput_profile();
        std::cout<<"Tunnel page pass, interruption and 1x geometry checks passed\n";
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
