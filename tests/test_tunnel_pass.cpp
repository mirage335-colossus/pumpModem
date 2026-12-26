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

using namespace datapump::tunnel;
namespace {
void check(bool okay,const char* why) {if(!okay)throw std::runtime_error(why);}

// One fixed-size page is carried in one sweep. The simulated spacecraft
// regenerates the standard outer packet, while the receiver sees raw PCM only.
void page_pass(unsigned divider,std::size_t burst_start) {
    constexpr std::string_view text="CQ AB3PI EM10 73";
    static_assert(text.size()==page_source_bytes);
    const std::vector<std::uint8_t> source(text.begin(),text.end());
    const auto record=seal_page(Keys{},"0",source,1766700000);
    Search search;search.page=true;
    Receiver receiver(Keys{},"0",divider,search);
    Sender sender(record,divider,1,0,true);

    DownlinkConfig channel;
    channel.spread=Spread::none;channel.add_noise=false;
    channel.reply_delay_seconds=.35;channel.seed=0x108000+divider;
    channel.scenario_time_seconds=0;
    const auto exchange=exchange_seconds(divider,.35,true);
    const auto count=divider==100?minimum_slow_page_exchanges:sender.payloads_total();
    check(exchange*count<=415.0,
          "compact page does not fit a 415-second pass at the selected divider");

    unsigned lost=0,delivered=0;
    for(std::size_t n=0;n<count;++n) {
        auto payload=sender.next_payload();check(payload.has_value(),"page sender ended early");
        // A one-in-ten blackout and a distinct four-exchange burst exercise
        // separated and adjacent erasures in the same bounded pass.
        const bool periodic=(n==3)||(divider>=50&&n%10==3);
        const bool outage=periodic||(n>=burst_start&&n<burst_start+4);
        if(outage) {++lost;receiver.discontinuity();continue;}
        auto regenerated=transmit("DP0SNX","DP0SNX",*payload,
            TransmitOptions{.path_repeated=true,.opening_flags=4});
        channel.scenario_time_seconds=n*exchange;
        auto down=simulate_downlink(regenerated,channel);
        receiver.consume(down.samples);
        receiver.consume(std::array<float,12000>{});
        for(const auto& message:receiver.take_messages()) {
            check(message.bytes==source&&!message.authenticated&&!message.file&&
                  !message.save_allowed(),"unsigned page integrity or read-only contract failed");
            ++delivered;
        }
        receiver.discontinuity();
    }
    check(lost>=5,"outage fixture did not remove enough replies");
    check(delivered==1,"interleaved single-pass page was lost or delivered twice");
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
        throughput_profile();
        std::cout<<"Tunnel page pass, interruption and 1x geometry checks passed\n";
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
