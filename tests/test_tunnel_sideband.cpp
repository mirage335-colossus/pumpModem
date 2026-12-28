#include "datapump/tunnel/receiver.hpp"
#include "datapump/tunnel/security.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/stream.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/tracking.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace datapump::tunnel;
namespace {
using Clock=std::chrono::steady_clock;
void check(bool ok,std::string_view message) {
    if(!ok)throw std::runtime_error(std::string(message));
}
std::vector<std::uint8_t> source_bytes(unsigned width) {
    std::vector<std::uint8_t> result(width);
    for(std::size_t i=0;i<result.size();++i)result[i]=std::uint8_t(19+73*i);
    return result;
}
std::vector<float> regenerate(std::span<const std::uint8_t> payload,DownlinkConfig config,
                              double initial_phase=0,bool modest_audio_tilt=false) {
    auto rf=transmit("DP0SNX","DP0SNX",payload,
        TransmitOptions{.path_repeated=true,.opening_flags=4,.closing_flags=4,
                        .initial_phase=initial_phase});
    if(modest_audio_tilt) {
        // A gentle first-order audio roll-off gives the 2200-Hz tone about
        // one dB less gain than 1200 Hz, with continuous filter state.
        constexpr double cutoff=4000.;
        const double alpha=1-std::exp(-2*std::numbers::pi*cutoff/sample_rate);
        double state=0;
        for(auto& sample:rf) {
            state+=alpha*(sample-state);
            sample=static_cast<float>(state);
        }
    }
    auto channel=simulate_downlink(rf,config);
    check(!channel.telemetry.cancelled&&!channel.samples.empty(),"FM RF channel returned no capture");
    return std::move(channel.samples);
}
DownlinkConfig sideband(double deviation=2000,double offset=550,double cn0=52) {
    DownlinkConfig c;
    c.front_end=FrontEnd::usb;c.deviation_hz=deviation;c.rf_offset_hz=offset;
    c.rf_drift_hz_s=0;c.spread=Spread::none;c.loss_db=30+164-cn0;
    c.relay_power_dbm=30;c.noise_density_dbm_hz=-164;c.add_noise=true;
    c.reply_delay_seconds=0;c.seed=0x53b44d;c.scenario_time_seconds=0;
    return c;
}
DownlinkConfig discriminator(DownlinkConfig c) {
    c.front_end=FrontEnd::fm;c.rf_offset_hz=0;c.rf_drift_hz_s=0;
    return c;
}
void stripe_case(unsigned divider,bool page,double deviation,double offset,double cn0) {
    const auto bytes=source_bytes(stripe_bytes(divider,page));
    const unsigned ordinal=page?std::min(13u,unsigned(page_record_bytes/stripe_bytes(divider,true)-1)):7;
    const auto encoded=encode_payload(divider,ordinal,bytes,0,false,page);
    const auto capture=regenerate(encoded,sideband(deviation,offset,cn0));
    const Search search{.frequency_radius_hz=3,.intensive=true,.workers=2,
        .page=page,.ssb=true,.ssb_radius_hz=450};
    const auto begin=Clock::now();
    const auto found=detect(capture,divider,search);
    const double elapsed=std::chrono::duration<double>(Clock::now()-begin).count();
    check(found.has_value(),"USB-D did not recover the known FM-AFSK stripe");
    check(found->ordinal==ordinal&&found->record_slot==0&&found->data==bytes,
          "USB-D returned a wrong fixed stripe");
    check(found->end_sample-found->start_sample==encoded.size()*samples_per_character,
          "USB-D changed fixed stripe extent");
    std::cout<<"ssb stripe "<<divider<<"x page="<<page<<" deviation="<<deviation
        <<" offset="<<offset<<" C/N0="<<cn0<<" dB-Hz decoded=1 seconds="<<elapsed
        <<" input_seconds="<<double(capture.size())/sample_rate<<'\n';
}
void phase_tilt_case(unsigned divider,double initial_phase) {
    const auto bytes=source_bytes(stripe_bytes(divider,true));
    const unsigned ordinal=23;
    const auto encoded=encode_payload(divider,ordinal,bytes,0,false,true);
    const auto capture=regenerate(encoded,sideband(2000,550,33),initial_phase,true);
    const auto found=detect(capture,divider,Search{.page=true,.ssb=true,.ssb_radius_hz=450});
    check(found&&found->ordinal==ordinal&&found->data==bytes,
          "USB-D failed weak page after regenerated AFSK phase and audio tilt");
    std::cout<<"ssb weak phase="<<initial_phase<<" radians divider="<<divider
        <<"x tilt=~1dB C/N0=33 dB-Hz exact=1\n";
}
void false_signal_checks() {
    const Search search{.frequency_radius_hz=3,.intensive=true,.workers=1,
        .page=true,.ssb=true,.ssb_radius_hz=450};
    std::vector<float> line(sample_rate*4);
    double phase=0;
    for(auto& v:line) {
        v=.25f*std::sin(float(2*std::numbers::pi*2150*phase/sample_rate));
        ++phase;
    }
    check(!detect(line,50,search),"Steady SSB carrier falsely became a page stripe");
    std::mt19937_64 rng(0x657461626c65);
    std::normal_distribution<float> noise(0,.02f);
    for(auto& v:line)v=noise(rng);
    check(!detect(line,50,search),"SSB noise falsely became a page stripe");
    std::stop_source cancelled;cancelled.request_stop();
    check(!detect(line,50,search,cancelled.get_token()),"Cancelled SSB search returned a stripe");
}
void tracked_reply() {
    for(double slew:{-112.,112.}) {
        const auto bytes=source_bytes(stripe_bytes(100,true));
        const auto payload=encode_payload(100,21,bytes,0,false,true);
        const double initial=-slew;
        auto config=sideband(2000,ssb_carrier_hz+initial+43.25,33);
        config.rf_drift_hz_s=slew;
        auto pcm=regenerate(payload,config);
        SidebandTracker tracker;
        // Independent radio time stamps, irregular callback sizes and a
        // residual shift that cannot be learned from the orbit.
        for(std::size_t at=0;at<pcm.size();) {
            const std::size_t n=std::min<std::size_t>(1871,pcm.size()-at);
            tracker.correct(std::span(pcm).subspan(at,n),initial+slew*at/sample_rate,
                            initial+slew*(at+n)/sample_rate);
            at+=n;
        }
        auto result=detect(pcm,100,Search{.page=true,.ssb=true});
        check(result&&result->ordinal==21&&result->data==bytes&&result->intensive,
              "Tracked USB-D reply lost its frequency or phase");
        // A quarter-second hop sees the pilot early. Wait for all the
        // evidence, including the suffix just before this dial change.
        Receiver stream(Keys{},"0",100,Search{.page=true,.ssb=true});
        stream.consume(std::span(pcm).first(84000));
        check(!stream.stripes_received(),"Premature USB-D acceptance lost the real pilot");
        stream.consume(std::span(pcm).subspan(84000));
        stream.finish_capture();
        check(stream.stripes_received()==1&&!stream.buffered_samples(),"Unscored end of capture");
        pcm.resize(131073); // Non-aligned tail after an exact FFT boundary.
        result=detect(pcm,100,Search{.page=true,.ssb=true});
        check(result&&result->ordinal==21&&result->data==bytes,"Partial decimation tail changed the stripe");
    }
}
void monitor() {
    std::vector<Receiver> receivers;
    for(auto d:{50u,100u})for(bool page:{true,false})
        receivers.emplace_back(Keys{},"0",d,Search{.page=page,.ssb=true});
    std::vector<Receiver*> group;
    for(auto& rx:receivers)group.push_back(&rx);
    std::mt19937_64 random(182082);
    std::normal_distribution<float> noise(0,.01f);
    std::array<float,12000> block{};
    // A strong line exactly where Auto expects the carrier exercises
    // the line-corroborated gates, unlike an out-of-band steady tone.
    for(bool line:{false,true}) {
        const auto begin=Clock::now();
        std::size_t tick=0;
        for(unsigned i=0;i<48;++i) {
            for(auto& sample:block) {
                sample=noise(random);
                if(line)sample+=.01f*std::sin(2*std::numbers::pi*ssb_carrier_hz*tick++/sample_rate);
            }
            Receiver::consume_group(group,block);
        }
        std::size_t candidates=0;
        for(auto& rx:receivers) {
            rx.finish_capture();candidates+=rx.stripes_received();
            check(rx.take_messages().empty(),"Unmodulated input delivered a message");
        }
        const auto wall=std::chrono::duration<double>(Clock::now()-begin).count();
        std::cout<<"Auto 4-profile RX: 12 s "<<(line?"carrier + noise":"noise")
                 <<", wall "<<wall<<" s, stripes="<<candidates<<'\n';
        check(!candidates,"Unmodulated input generated candidate stripes");
    }
    std::vector<float> active;
    for(unsigned i=0;i<6;++i) {
        unsigned d=i%2?50:100;
        auto payload=encode_payload(d,i,source_bytes(stripe_bytes(d,true)),0,false,true);
        auto config=sideband(2000,550,33);
        config.scenario_time_seconds=i*3.17;
        config.reply_delay_seconds=.35;
        auto signal=regenerate(payload,config);
        active.insert(active.end(),signal.begin(),signal.end());
    }
    const auto start=Clock::now();
    SidebandTracker tracker;
    for(std::size_t i=0;i<active.size();i+=block.size()) {
        auto pcm=std::span(active).subspan(i,std::min(block.size(),active.size()-i));
        tracker.correct(pcm,0,0);
        Receiver::consume_group(group,pcm);
    }
    for(auto& rx:receivers)rx.finish_capture();
    const auto elapsed=std::chrono::duration<double>(Clock::now()-start).count();
    std::cout<<"Auto 4-profile RX: "<<double(active.size())/sample_rate<<" s alternating, wall "<<elapsed<<" s, stripes";
    for(auto& rx:receivers)std::cout<<' '<<rx.stripes_received();
    std::cout<<'\n';
    check(receivers[0].stripes_received()==3&&receivers[2].stripes_received()==3&&
          !receivers[1].stripes_received()&&!receivers[3].stripes_received(),
          "Alternating stripes lost or credited to a different geometry");
}
void drift() {
    for(unsigned d:{50u,100u})for(double slew:{-3.,-1.,1.,3.}) {
        const auto bytes=source_bytes(stripe_bytes(d,true));
        auto c=sideband(2000,632,33);
        c.rf_drift_hz_s=slew;
        auto x=regenerate(encode_payload(d,11,bytes,0,false,true),c);
        auto found=detect(x,d,Search{.page=true,.ssb=true});
        check(found&&found->ordinal==11&&found->data==bytes,"Residual Doppler slope lost a page stripe");
        std::cout<<d<<"x "<<slew<<" Hz/s, exact="<<1<<'\n';
    }
}
void smoke() {
    for(const auto divider:{5u,10u,25u,50u,100u})
        stripe_case(divider,true,2000,550,52);
    // Both FM frequency offsets are physically the same RF capture, but
    // the receiver's held USB dial can sit above or below its usual value.
    stripe_case(50,true,1800,380,52);
    stripe_case(100,true,2600,720,52);
    // Exercise the acquisition edges. At 120 Hz the center line is
    // below the simulated filter while both modulation tones remain.
    stripe_case(50,true,2000,120,33);
    stripe_case(100,true,2000,980,33);
    stripe_case(25,false,2000,550,52);
    false_signal_checks();
    tracked_reply();
    stripe_case(100,true,2000,550,33);
    for(const auto divider:{50u,100u})
        for(const double phase:{.37,1.123,2.4})phase_tilt_case(divider,phase);
}
void compare(double cn0=48) {
    std::size_t usb_ok=0,fm_ok=0;
    double usb_seconds=0,fm_seconds=0,usb_input=0,fm_input=0;
    unsigned cases=0;
    // A bounded discriminator control checks identical bit decisions,
    // channel seed, RF power and RF noise density across real FM sideband
    // and ordinary FM recovery. It is not a receiver sensitivity campaign.
    for(const auto divider:{50u,100u})for(const auto deviation:{1500.,2000.,2500.,3000.}) {
        const auto bytes=source_bytes(stripe_bytes(divider,true));
        const unsigned ordinal=31;
        const auto encoded=encode_payload(divider,ordinal,bytes,0,false,true);
        auto usb_capture=regenerate(encoded,sideband(deviation,550,cn0));
        auto fm_capture=regenerate(encoded,discriminator(sideband(deviation,0,cn0)));
        Search usb_search{.frequency_radius_hz=3,.intensive=true,.workers=2,
            .page=true,.ssb=true,.ssb_radius_hz=450};
        Search fm_search{.frequency_radius_hz=3,.intensive=true,.workers=2,.page=true};
        auto start=Clock::now();
        auto usb=detect(usb_capture,divider,usb_search);
        usb_seconds+=std::chrono::duration<double>(Clock::now()-start).count();
        usb_input+=double(usb_capture.size())/sample_rate;
        start=Clock::now();
        auto fm=detect(fm_capture,divider,fm_search);
        fm_seconds+=std::chrono::duration<double>(Clock::now()-start).count();
        fm_input+=double(fm_capture.size())/sample_rate;
        usb_ok+=usb&&usb->ordinal==ordinal&&usb->data==bytes;
        fm_ok+=fm&&fm->ordinal==ordinal&&fm->data==bytes;
        ++cases;
    }
    std::cout<<cn0<<" dB-Hz matched FM controls "<<usb_ok<<'/'<<cases<<" USB-D and "
        <<fm_ok<<'/'<<cases<<" FM, USB wall/input="<<usb_seconds/usb_input
        <<" FM wall/input="<<fm_seconds/fm_input<<'\n';
    if(cn0>=48)check(usb_ok==cases&&fm_ok==cases,"Matched clean SSB/FM control did not recover every stripe");
}
void stress() {
    for(unsigned d:{50u,100u})for(double cn0:{42.,33.,30.,27.}) {
        unsigned detected=0,identified=0,correct=0;
        for(unsigned k=0;k<24;++k) {
            auto bytes=source_bytes(stripe_bytes(d,true));
            for(auto& b:bytes)b^=std::uint8_t(k*101);
            auto encoded=encode_payload(d,k,bytes,0,false,true);
            auto c=sideband(1500.+(k%4)*500,380.+k*14,cn0);
            c.seed+=k*101;
            auto v=transmit(k%2?"DP0SNX":"AB3PI","DP0SNX",encoded,
                TransmitOptions{.path_repeated=true,.opening_flags=std::uint8_t(4+k),.closing_flags=4});
            auto signal=simulate_downlink(v,c).samples;
            auto found=detect(signal,d,Search{.page=true,.ssb=true});
            detected+=found.has_value();
            identified+=found&&found->ordinal==k;
            correct+=found&&found->ordinal==k&&found->data==bytes;
        }
        std::cout<<d<<"x "<<cn0<<" dB-Hz found="<<detected<<" id="<<identified<<" exact="<<correct<<"/24\n";
    }
}
void late_repair_delivery() {
    // A receiver behind an obstruction hears only the first 26 replies
    // of the incremental sweep, with another two gaps. No initial stripe,
    // packet boundary hint, clear-text content or transmitter cursor.
    const std::vector<std::uint8_t> source(page_source_bytes,'Z');
    Sender tx(seal_page(Keys{},"0",source,1766700000),50,2,0,true);
    Receiver rx(Keys{},"0",50,Search{.workers=2,.page=true,.ssb=true});
    unsigned delivered=0;
    for(unsigned index=40;index<66;++index) {
        if(index==45||index==57)continue;
        auto config=sideband(2000,550,33);
        config.scenario_time_seconds=index*6.68;
        config.seed+=index;
        const auto pcm=regenerate(tx.payload_at(index),config);
        rx.discontinuity();rx.consume(pcm);rx.finish_capture();
        for(const auto& msg:rx.take_messages()) {
            check(msg.bytes==source&&!msg.authenticated&&!msg.save_allowed(),
                  "late-only SSB repair changed the content or privileges");
            ++delivered;
        }
    }
    check(delivered==1,"partial 50x incremental sweep did not recover a late-only SSB page");
    std::cout<<"SSB 50x repair only: "<<rx.stripes_received()<<" of 24, delivered once\n";
}
// A finite pass with the same encrypted page, visibility and downlink
// conditions for both Auto choices. Never supply arrival or content hints.
void obstructed_pass(double cn0,unsigned capacity=short_page_bits,const char* fixture=nullptr,
                     unsigned period=6,unsigned noise_trial=0) {
    const std::string_view text=capacity==nano_page_bits?"ab3pi":capacity==18?"ab3pi 1":
        capacity==micro_page_bits?"ab3pj":capacity==tiny_page_bits?"ab3pj 1":"ab3pj 1 go";
    const std::vector<std::uint8_t> source(text.begin(),text.end());
    const auto bits=text_layout(source).dictionary_bits;
    check(bits==capacity,"unexpected obstructed pass dictionary size");
    Record record{};
    if(fixture) {
        // Use the same public test record as test_tunnel_sensitivity. It
        // drives only the transmitter. Acquisition receives no side data.
        std::ifstream input(fixture,std::ios::binary);
        input.read(reinterpret_cast<char*>(record.data()),record.size());
        check(input&&input.peek()==std::char_traits<char>::eof(),"wrong RF fixture size");
        const auto message=open_page(Keys{},"0",record);
        check(message&&message->bytes==source,"wrong RF fixture page");
    } else record=seal_page(Keys{},"0",source,1766700000);
    bool complete=true;
    for(unsigned d:{50u,100u}) {
        Sender sender(record,d,d==50?2:1,0,true);
        Receiver receiver(Keys{},"0",d,Search{.page=true,.ssb=true});
        unsigned heard=0,delivered=0;
        // A 60-exchange pass loses six at each horizon and every fourth or sixth
        // remaining reply. Frequency and phase vary between regenerations.
        for(unsigned i=6;i<54;++i) {
            if(i%period==2)continue;
            auto config=sideband(2000,400+5*i,cn0);
            config.seed+=i*101+10007ULL*noise_trial;config.scenario_time_seconds=i*6.68;
            config.rf_drift_hz_s=i%2?1.:-1.;
            const auto capture=regenerate(sender.payload_at(i),config,.37*(i%13),true);
            receiver.consume(capture);receiver.finish_capture();
            ++heard;
            for(const auto& msg:receiver.take_messages()) {
                check(msg.bytes==source&&!msg.authenticated&&!msg.file&&!msg.save_allowed(),
                      "obstructed USB-D pass changed page content or privileges");
                ++delivered;
            }
        }
        check(heard==48-48/period&&delivered<=1,"interrupted pass accounting or duplicate delivery");
        std::cout<<"USB-D "<<cn0<<" dB-Hz "<<d<<"x: "<<bits<<" bits, 60 exchanges, "<<heard<<" visible, "
                 <<receiver.stripes_received()<<" detections, "<<delivered<<" delivered"<<std::endl;
        complete&=delivered==1;
    }
    check(complete,"at least one obstructed USB-D pass did not deliver its page");
}
void page_delivery(double cn0=52,bool shortest=false,bool compact=false) {
    const std::string_view text=compact?"ab3pj 1 go":"CQ AB3PI EM10 73";
    const std::vector<std::uint8_t> source(text.begin(),text.end());
    check(compact?text_layout(source).dictionary_bits==short_page_bits:text.size()==page_source_bytes,
          "unexpected sideband page size");
    for(const auto divider:{50u,100u}) {
        const auto sealed=seal_page(Keys{},"0",source,1766700000);
        Sender sender(sealed,divider,1,0,true);
        Receiver receiver(Keys{},"0",divider,Search{.frequency_radius_hz=3,
            .intensive=true,.workers=2,.page=true,.ssb=true,.ssb_radius_hz=450});
        const std::size_t total=shortest&&divider==100?minimum_slow_page_exchanges:sender.payloads_total();
        const std::size_t edge=compact?0:total/10;
        std::vector<std::uint8_t> available(total,1);
        for(std::size_t i=0;i<total;++i)
            if(compact?i<(divider==50?22u:26u):(i<edge||i>=total-edge||i%17==9))available[i]=0;
        const auto projection=project_record_erasures(divider,available,true);
        if(compact)check(projection.compact_page_feasible&&!projection.feasible,
                         "missed opening did not require the 50-bit page's additional parity");
        std::cout<<"erasure projection "<<divider<<"x feasible="<<projection.feasible
            <<" compact="<<projection.compact_page_feasible<<" missing initialization="<<projection.missing_initialization_coordinates<<" erasures="<<projection.erased_inner_symbols<<'\n';
        std::size_t delivered=0,kept=0;
        for(std::size_t i=0;i<total;++i) {
            auto payload=sender.payload_at(i);
            if(!available[i])continue;
            auto config=sideband(2000,550,cn0);
            config.scenario_time_seconds=i*6.68;
            const auto capture=regenerate(payload,config);
            receiver.discontinuity();
            receiver.consume(capture);
            receiver.finish_capture();
            for(const auto& msg:receiver.take_messages()) {
                check(msg.bytes==source&&!msg.authenticated&&!msg.file&&!msg.save_allowed(),
                      "SSB page failed its public unsigned read-only contract");
                ++delivered;
            }
            ++kept;
        }
        check(kept==projection.available_exchanges,"Page erasure fixture accounting failed");
        std::cout<<"received "<<receiver.stripes_received()<<" of "<<kept<<" observed replies\n";
        check(delivered==1,"SSB historical stripe collection did not complete the page");
        std::cout<<"ssb page "<<divider<<"x exchanged="<<total<<" edge_erased="<<(compact?total-kept:2*edge)
            <<" kept="<<kept<<" delivered="<<delivered<<'\n';
    }
}
}

int main(int argc,char** argv) try {
    if(argc==1) {
        smoke();drift();monitor();page_delivery(33,true);late_repair_delivery();page_delivery(33,true,true);
        obstructed_pass(30,nano_page_bits,nullptr,4);
    }
    else if(argc==2&&std::string_view(argv[1])=="--compare")for(double cn0:{48.,40.,36.,33.,30.,27.})compare(cn0);
    else if(argc==2&&std::string_view(argv[1])=="--page")page_delivery();
    else if(argc==2&&std::string_view(argv[1])=="--stress")stress();
    else if(argc==2&&std::string_view(argv[1])=="--pass")obstructed_pass(27);
    else if(argc==2&&std::string_view(argv[1])=="--edge-pass")obstructed_pass(24);
    else if(argc==2&&std::string_view(argv[1])=="--micro-pass")obstructed_pass(24,micro_page_bits);
    else if(argc==2&&std::string_view(argv[1])=="--nano-pass")obstructed_pass(24,nano_page_bits);
    else if(argc==2&&std::string_view(argv[1])=="--periodic-pass")obstructed_pass(30,nano_page_bits,nullptr,4);
    else if((argc==5||argc==6)&&std::string_view(argv[1])=="--rf-pass") {
        const auto cn0=std::stod(argv[2]);
        check(cn0>=10&&cn0<=60,"RF C/N0 outside test range");
        const auto trial=argc==6?std::stoul(argv[5]):0UL;
        check(trial<=1000000,"RF trial outside test range");
        std::cout<<"RF noise trial "<<trial<<'\n';
        obstructed_pass(cn0,std::stoul(argv[3]),argv[4],6,static_cast<unsigned>(trial));
    }
    else if(argc==2&&std::string_view(argv[1])=="--weak")page_delivery(33);
    else if(argc==2&&std::string_view(argv[1])=="--monitor")monitor();
    else if(argc==2&&std::string_view(argv[1])=="--short")page_delivery(33,true);
    else if(argc==2&&std::string_view(argv[1])=="--50-bit")page_delivery(33,true,true);
    else if(argc==2&&std::string_view(argv[1])=="--drift")drift();
    else throw std::invalid_argument("usage: test_tunnel_sideband [--compare|--page|--pass|--edge-pass|--micro-pass|--nano-pass|--periodic-pass|--rf-pass CN0 BITS FIXTURE [TRIAL]|--weak|--stress|--monitor|--short|--50-bit|--drift]");
    std::cout<<"Tunnel USB-D sideband checks passed\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';return 1;
}
