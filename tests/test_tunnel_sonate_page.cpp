#include "datapump/tunnel/sonate_page.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "tunnel_slow_page.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump;
using namespace datapump::tunnel;
using namespace datapump::tunnel::sonate;

namespace {
void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

template<class F>
void throws(F&& f, const char* why) {
    try { f(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error(why);
}

void calendar() {
    constexpr double first = 1798584738.;
    const auto at = slot_at(first);
    check(at.utc == first && at.pilot == 0 && at.position == 54,
          "field calendar no longer matches the recorded pass");
    const auto before = slot_at(first - 0.001);
    check(before.utc == first - spacing && before.pilot == slots - 1 &&
          before.position == 53, "calendar boundary did not keep the prior coordinate");
    const auto after = slot_at(first + spacing);
    check(after.utc == first + spacing && after.pilot == 1 && after.position == 55,
          "calendar boundary did not advance both public coordinates");
    check(slot_after(first + 0.1).utc == first + spacing &&
          slot_after(first + spacing).utc == first + spacing,
          "next-slot selection did not round forward at the boundary");
    const auto wrapped = slot_at(first + slots * spacing);
    check(wrapped.pilot == at.pilot && wrapped.position != at.position,
          "pilot identity did not wrap independently of FEC coordinate");
    throws([] { (void)slot_at(-1.); }, "negative time accepted");
    throws([] { (void)slot_after(std::numeric_limits<double>::infinity()); },
           "non-finite time accepted");
}

void explicit_field_profiles() {
    constexpr double first=1798714094.;
    const auto initial=slot_at(first);
    check(field_plan(initial,Profile::sensitive).active&&
          field_plan(initial,Profile::sensitive).count==1&&
          field_plan(initial,Profile::sensitive).positions[0]==initial.position,
          "default sensitive profile lost the established coordinate");
    for(const auto [profile,active]:std::array{
            std::pair{Profile::balanced,64u},std::pair{Profile::extended,64u},
            std::pair{Profile::alternating,48u}}) {
        for(unsigned phase=0;phase<12;++phase) {
            std::array<bool,coordinates> seen{};
            unsigned n=0;
            for(unsigned i=0;i<slots;++i) {
                auto slot=slot_at(first+phase*spacing+i*spacing);
                const auto plan=field_plan(slot,profile);
                if(!plan.active)continue;
                check(plan.count==2&&plan.positions[0]<coordinates&&
                      plan.positions[1]<coordinates&&plan.positions[0]!=plan.positions[1],
                      "paired profile emitted an invalid coordinate pair");
                for(unsigned j=0;j<plan.count;++j) {
                    check(!seen[plan.positions[j]],
                          "profile repeated a coordinate within the pass");
                    seen[plan.positions[j]]=true;
                    ++n;
                }
            }
            check(n==active*2,"quiet calendar delivered the wrong independent information budget");
        }
    }
    for(auto profile:{Profile::balanced,Profile::extended,Profile::alternating}) {
        const auto a=slot_at(first);
        const auto b=slot_at(first+slots*spacing);
        const auto x=field_plan(a,profile),y=field_plan(b,profile);
        check(x.active==y.active&&x.count==y.count&&
              (!x.active||x.positions!=y.positions),
              "absolute calendar profile lost phase or repeated at pilot wrap");
    }
    check(!field_plan(slot_at(first+2*spacing),Profile::balanced).active&&
          !field_plan(slot_at(first+spacing),Profile::extended).active&&
          !field_plan(slot_at(first),Profile::alternating).active,
          "profile did not reserve its public quiet slot");

    // Rapid advances four protected coordinates on the same two-active,
    // one-quiet calendar. Its 256 lane observations wrap over the fixed
    // 150-coordinate page, so the pass must count unique positions only.
    std::array<bool,coordinates> rapid_seen{};
    unsigned rapid_fields=0,rapid_observations=0;
    for(unsigned i=0;i<slots;++i) {
        const auto slot=slot_at(first+i*spacing);
        const auto plan=field_plan(slot,Profile::rapid);
        check(plan.active==(i%3!=2),"Rapid changed Balanced's quiet-slot phase");
        if(!plan.active) {
            check(plan.count==0,"Rapid quiet key exposed positions");
            continue;
        }
        const auto ordinal=2*(slot.index/3)+slot.index%3;
        const auto start=unsigned((4*ordinal)%coordinates);
        check(plan.count==4,"Rapid did not map four protected lanes");
        for(unsigned lane=0;lane<4;++lane) {
            const auto expected=(start+lane)%coordinates;
            check(plan.positions[lane]==expected,
                  "Rapid lost its absolute four-position calendar");
            rapid_seen[expected]=true;
            ++rapid_observations;
        }
        ++rapid_fields;
    }
    check(rapid_fields==64&&rapid_observations==256&&
          std::ranges::count(rapid_seen,true)==coordinates,
          "Rapid did not cover each fixed position while suppressing wrap duplicates");
    const auto rapid_wrap=field_plan(slot_at(first+slots*spacing),Profile::rapid);
    const auto rapid_initial=field_plan(initial,Profile::rapid);
    check(rapid_wrap.active==rapid_initial.active&&rapid_wrap.count==rapid_initial.count&&
          (!rapid_wrap.active||rapid_wrap.positions!=rapid_initial.positions),
          "Rapid reused pilot history instead of advancing its absolute page coordinate");
}

Decision decision_for(Slot slot,unsigned value,double vote=100.) {
    Decision d;
    d.slot=slot.pilot;
    d.value=value;
    d.vote=vote;
    d.ratio=1.4;
    d.delay=1.50;
    d.hz=-14.;
    return d;
}

void paired_profile_page() {
    constexpr double origin=1798714094.;
    const Bytes text{'a','b','3','p','i'};
    const auto record=seal_page({},"0",text,std::int64_t(origin));
    const auto code=encode(record,54);
    PageReceiver receiver({},"0",{},false,{},Profile::balanced);
    std::optional<Message> message;
    unsigned active=0, quiet=0;
    for(unsigned i=0;i<slots;++i) {
        const auto slot=slot_at(origin+i*spacing);
        const auto plan=field_plan(slot,Profile::balanced);
        std::array<Decision,2> pair{
            decision_for(slot,plan.active?code[plan.positions[0]]:0,plan.active?100.:0.),
            decision_for(slot,plan.active?code[plan.positions[1]]:0,plan.active?100.:0.)};
        const auto result=receiver.observe_pair(slot.utc,pair);
        check(result.paired,"paired receive profile emitted a single-byte result");
        if(!plan.active) {
            ++quiet;
            check(result.quiet&&!result.decision.strong()&&!result.second.strong()&&!result.message,
                  "quiet calendar slot was treated as decoded information");
        } else {
            ++active;
            if(result.message)message=result.message;
        }
        if(message)break;
    }
    check(active==27&&quiet==13&&message&&message->bytes==text&&
          message->utc==std::int64_t(origin)&&!message->authenticated&&
          !message->save_allowed(),
          "27 received pair fields did not recover the fixed, unsigned page");

    PageReceiver partial({},"0",{},false,{},Profile::balanced);
    std::optional<Message> false_page;
    unsigned partial_active=0;
    for(unsigned i=0;i<slots;++i) {
        const auto slot=slot_at(origin+i*spacing);
        const auto plan=field_plan(slot,Profile::balanced);
        if(plan.active&&partial_active==27)break;
        if(plan.active)++partial_active;
        std::array<Decision,2> pair{
            decision_for(slot,plan.active?code[plan.positions[0]]:0,plan.active?100.:0.),
            decision_for(slot,plan.active?code[plan.positions[1]]:0,0.)};
        auto result=partial.observe_pair(slot.utc,pair);
        if(result.message)false_page=result.message;
    }
    check(partial_active==27&&!false_page,
          "27 single lanes were counted as 54 protected coordinates");
}

void rapid_profile_page() {
    constexpr double origin=1798714094.;
    const Bytes text{'a','b','3','p','i'};
    const auto code=encode(seal_page({},"0",text,std::int64_t(origin)),54);
    PageReceiver receiver({},"0",{},false,{},Profile::rapid);
    std::optional<Message> message;
    unsigned active=0,quiet=0;
    for(unsigned i=0;i<slots;++i) {
        const auto slot=slot_at(origin+i*spacing);
        const auto plan=field_plan(slot,Profile::rapid);
        std::array<Decision,4> values{};
        for(unsigned lane=0;lane<values.size();++lane)
            values[lane]=decision_for(slot,plan.active?code[plan.positions[lane]]:0,
                                      plan.active?100.:0.);
        const auto result=receiver.observe_rapid(slot.utc,values);
        check(result.paired,"Rapid receive profile emitted a single-byte result");
        if(!plan.active) {
            ++quiet;
            check(result.quiet&&!result.decision.strong()&&!result.second.strong()&&
                  !result.third.strong()&&!result.fourth.strong()&&!result.message,
                  "Rapid quiet key was treated as decoded information");
        } else {
            ++active;
            if(result.message)message=result.message;
        }
        if(message)break;
    }
    check(active==14&&quiet==6&&message&&message->bytes==text&&
          message->utc==std::int64_t(origin)&&!message->authenticated&&
          !message->save_allowed(),
          "14 four-byte Rapid fields did not recover the fixed unsigned page");

    PageReceiver partial({},"0",{},false,{},Profile::rapid);
    std::optional<Message> false_page;
    unsigned partial_active=0;
    for(unsigned i=0;i<slots;++i) {
        const auto slot=slot_at(origin+i*spacing);
        const auto plan=field_plan(slot,Profile::rapid);
        if(plan.active&&partial_active==13)break;
        if(plan.active)++partial_active;
        std::array<Decision,4> values{};
        for(unsigned lane=0;lane<values.size();++lane)
            values[lane]=decision_for(slot,plan.active?code[plan.positions[lane]]:0,
                                      plan.active&&lane<3?100.:0.);
        const auto result=partial.observe_rapid(slot.utc,values);
        if(result.message)false_page=result.message;
    }
    check(partial_active==13&&!false_page&&partial.strong()<=52,
          "13 complete Rapid fields were counted as 56 protected coordinates");
}

// The radio path receives PCM and a public UTC only. Put a deliberate
// valid-looking field in every quiet key, then put a delayed copy in the
// inter-packet gap. Neither may fill a missing page position.
void paired_audio_page() {
    constexpr double first=1798714094.;
    const Bytes text{'a','b','3','p','i'};
    const auto code=encode(seal_page({},"0",text,std::int64_t(first)),54);
    PageReceiver rx({},"0",{},false,{},Profile::balanced);
    unsigned wide=0,narrow=0,controls=0,quiet=0,active=0,deliveries=0;
    rx.trace([&](Slot,std::string_view stage,unsigned,const Decision& d) {
        if(stage=="fit-34ms")++wide;
        if(stage=="fit-12ms")++narrow;
        if(stage=="control-34ms"&&d.strong())++controls;
    });
    DownlinkConfig channel;
    channel.front_end=FrontEnd::fm;
    channel.spread=Spread::none;
    channel.reply_delay_seconds=.2;
    channel.add_noise=false;
    for(unsigned k=0;active<27&&k<slots;++k) {
        const auto slot=slot_at(first+k*spacing);
        const auto plan=field_plan(slot,Profile::balanced);
        const auto a=plan.active?code[plan.positions[0]]:0xa6;
        const auto b=plan.active?code[plan.positions[1]]:0x39;
        const auto chars=paired_field(slot.pilot,a,b);
        const auto frame=transmit("AB3PI","DP0SNX",chars,{true,18,4});
        auto audio=simulate_downlink(frame,channel).samples;
        audio.resize(3*48000);
        // Copy just the signal-bearing part of the first detector window.
        // Preserve the actual sample clock when the second window begins.
        constexpr unsigned shift=63360;
        std::copy_n(audio.begin()+14400,57600,audio.begin()+14400+shift);
        std::optional<Reception> hit;
        for(std::size_t pos=0;pos<audio.size();pos+=960) {
            auto result=rx.consume(slot.utc+1.+pos/48000.,std::span(audio).subspan(pos,960),
                                   pos==0,Input::fm);
            if(result)hit=std::move(result);
        }
        check(hit&&hit->paired&&hit->decision.strong()&&hit->second.strong()&&
              hit->decision.value==unsigned(a)&&hit->second.value==unsigned(b)&&
              hit->decision.delay==hit->second.delay&&hit->decision.hz==hit->second.hz,
              "paired FM relay audio lost its values or common timing");
        if(plan.active)++active;
        else ++quiet;
        check(hit->quiet==!plan.active&&rx.pass_strong()==2*active,
              "quiet interference became page evidence");
        if(hit->message) {
            ++deliveries;
            check(active==27&&hit->message->bytes==text&&!hit->message->save_allowed(),
                  "unverified or premature analog page");
        }
    }
    check(active==27&&quiet==13&&deliveries==1&&!rx.finish_pass(),
          "native analog page missing or duplicated at pass end");
    check(rx.last_pass_strong()==54&&rx.last_pass().fields==27&&rx.last_pass().quiet==13&&
          wide==54&&narrow==54&&controls>2*quiet&&rx.last_pass().control_hits==controls&&
          rx.last_pass().rejected>0,
          "pass summary or matched quiet/background control trial was missing");
    (void)rx.finish_pass();
    check(!rx.last_pass_strong(),"empty pass displayed the previous pass's strong count");
}

// Overload is an input, independent of wall-clock speed on the test host.
// A manual listener may roll over without a scheduled finish_pass call.
void capture_pressure() {
    PageReceiver rx({},"0",{},false,{},Profile::rapid);
    const auto first=slot_at(1798714094.);
    const std::vector<float> silence(48000);
    unsigned limited=0;
    rx.trace([&](Slot,std::string_view stage,unsigned,const Decision&) {
        if(stage=="refinement-limited")++limited;
    });
    const auto feed=[&](unsigned index,bool busy) {
        const double utc=first.utc+index*spacing;
        const auto pressure=[busy]{return busy;};
        check(!rx.consume(utc+1.,silence,true,Input::fm,{},pressure),"early capture result");
        auto hit=rx.consume(utc+2.,silence,false,Input::fm,{},pressure);
        check(hit&&hit->slot.utc==utc&&!hit->message,"pressure lost or invented a field");
    };
    for(unsigned i=0;i<10;++i)feed(i,false);
    feed(slots,true);
    check(limited==1&&rx.pass().refinement_limited&&rx.pass().fields+rx.pass().quiet==11,
          "calendar rollover failed to yield to live capture");
    for(unsigned i=1;i<10;++i)feed(slots+i,false);
    check(!rx.finish_pass([]{return true;})&&rx.last_pass().refinement_limited&&limited==1,
          "live finish failed to report bounded pressure exactly once");
    for(unsigned i=0;i<10;++i)feed(2*slots+i,false);
    check(!rx.finish_pass()&&!rx.last_pass().refinement_limited&&limited==1,
          "a prior capture budget leaked into a later pass");
}

void paired_usb_views() {
    const auto slot=slot_at(1798714094.);
    const auto reply=[&](unsigned pilot,unsigned a,unsigned b) {
        const auto chars=paired_field(pilot,a,b);
        DownlinkConfig channel;
        channel.front_end=FrontEnd::usb;
        channel.spread=Spread::none;
        channel.add_noise=false;
        channel.reply_delay_seconds=.2;
        auto pcm=simulate_downlink(transmit("AB3PI","DP0SNX",chars,{true,18,4}),channel).samples;
        pcm.resize(76800);
        return pcm;
    };
    auto pcm=reply(slot.pilot,0xa6,0x39);
    const auto other=reply((slot.pilot+1)%slots,0x2b,0x6d);
    for(unsigned j=0;j<pcm.size();++j)
        pcm[j]+=float(3.*std::sin(2.*std::numbers::pi*677*j/48000.));
    ProfileReceiver rx({},"0",false,Profile::sensitive,true);
    unsigned requested=0;
    const auto competing=[&](double utc,std::size_t count) {
        ++requested;
        check(utc==slot.utc+1.&&count<=other.size(),"invalid displaced IF request");
        return std::vector<float>(other.begin(),other.begin()+count);
    };
    std::optional<Reception> hit;
    for(std::size_t i=0;i<pcm.size();i+=960) {
        auto r=rx.consume(slot.utc+1.+i/48000.,std::span(pcm).subspan(i,960),i==0,Input::usb,competing);
        if(r[1])hit=std::move(r[1]);
    }
    check(requested==1&&hit&&hit->decision.strong()&&hit->second.strong()&&
          hit->decision.value==0xa6&&hit->second.value==0x39&&rx.at(1).pass_strong()==2&&!hit->message,
          "wrong-pilot IF view or displaced USB carrier hid the nominal pair");
}

void cross_profile_page(Profile source) {
    constexpr double first=1798714094.;
    const Bytes text{'a','b','3','p','i'};
    const auto code=encode(seal_page({},"0",text,std::int64_t(first)),54);
    // Identical RX setup for both sources. Only the branch with a verified
    // page can report delivery, even after 54+ wrong-format strong scores.
    ProfileReceiver rx({},"0",false,Profile::sensitive,true);
    const unsigned match=source==Profile::sensitive?0:source==Profile::balanced?1:2;
    unsigned fields=0,deliveries=0;
    const auto accept=[&](const ProfileReceiver::Results& r) {
        for(unsigned branch=0;branch<r.size();++branch)
            if(branch!=match)check(!r[branch]||!r[branch]->message,
                                   "verified page from mismatched profile");
        if(r[match]&&r[match]->message) {
            const auto& message=*r[match]->message;
            check(message.bytes==text&&message.utc==std::int64_t(first)&&
                  !message.authenticated&&!message.save_allowed(),"wrong Auto delivery or privileges");
            ++deliveries;
        }
    };
    DownlinkConfig channel;
    channel.front_end=FrontEnd::fm;
    channel.spread=Spread::none;
    channel.reply_delay_seconds=.2;
    channel.add_noise=source==Profile::sensitive;
    channel.relay_power_dbm=sonate_output_dbm;
    channel.loss_db=channel.relay_power_dbm-channel.noise_density_dbm_hz-46.;
    for(unsigned k=0;k<slots;++k) {
        const auto slot=slot_at(first+k*spacing);
        const auto plan=field_plan(slot,source);
        if(!plan.active)continue;
        channel.seed=731+k;
        const auto chars=source==Profile::sensitive?field(slot.pilot,code[slot.position]):
            source==Profile::rapid?rapid_field(slot.pilot,{code[plan.positions[0]],
                code[plan.positions[1]],code[plan.positions[2]],code[plan.positions[3]]}):
            paired_field(slot.pilot,code[plan.positions[0]],code[plan.positions[1]]);
        auto pcm=simulate_downlink(transmit("AB3PI","DP0SNX",chars,{true,18,4}),channel).samples;
        pcm.resize(76800);
        for(std::size_t pos=0;pos<pcm.size();pos+=960) {
            const auto r=rx.consume(slot.utc+1.+pos/48000.,std::span(pcm).subspan(pos,960),
                                    pos==0,Input::fm);
            if(r[0]||r[1]||r[2]) {
                check(r[0]&&r[1]&&r[2]&&r[0]->slot.utc==slot.utc&&r[1]->slot.utc==slot.utc&&
                      r[2]->slot.utc==slot.utc,
                      "Auto profile trials did not see the same capture");
                ++fields;
                accept(r);
            }
        }
    }
    auto end=rx.finish_pass();
    for(unsigned branch=0;branch<end.size();++branch)
        if(branch!=match)check(!end[branch],"mismatched profile completed on a fitted trial");
    accept(end);
    check(fields==(source==Profile::sensitive?96u:64u)&&deliveries==1,
          "Auto lost or duplicated a verified page");
    std::cout<<(source==Profile::sensitive?"Sensitive on Auto branches":
               source==Profile::balanced?"Balanced on Auto branches":"Rapid on Auto branches")
             <<" fields: "<<rx.at((match+1)%rx.size()).last_pass_strong()
             <<" strong candidate positions, no verified message\n";
}

void isolated_profiles() {
    constexpr double first=1798714094.;
    const auto code=encode(seal_page({},"0",Bytes{'a','b','3','p','i'},std::int64_t(first)),54);
    unsigned lost=0;
    ProfileReceiver rx({},"0",true,Profile::balanced,true);
    rx.report_losses_on(0,[&](Slot,PageReceiver::CaptureLoss,unsigned){++lost;});
    check(rx.size()==3&&rx.matches(Profile::sensitive,true)&&!rx.matches(Profile::balanced,false)&&
          rx.at(0).profile()==Profile::sensitive&&rx.at(1).profile()==Profile::balanced,
          "automatic receiver followed an outgoing profile choice");
    check(rx.at(2).profile()==Profile::rapid,"Auto omitted the Rapid receive branch");
    ProfileReceiver only({},"0",false,Profile::extended,false);
    check(only.size()==1&&only.matches(Profile::extended,false)&&
          !only.matches(Profile::sensitive,false)&&!only.matches(Profile::extended,true)&&
          only.at(0).profile()==Profile::extended,"explicit profile acquired another branch");
    throws([&]{only.at(1);},"explicit profile exposed an idle branch");
    std::array<float,960> partial{};
    rx.consume(first+1.,partial,false,Input::fm);
    rx.discontinuity();
    check(lost==1,"one capture loss was duplicated or suppressed");
    unsigned echo_lost=0;
    rx.report_losses_on(1,[&](Slot,PageReceiver::CaptureLoss,unsigned){++echo_lost;});
    rx.at(1).consume(first+1.,partial,false,Input::fm);
    rx.discontinuity();
    rx.report_losses_on(0,[&](Slot,PageReceiver::CaptureLoss,unsigned){++lost;});
    rx.consume(first+1.,partial,false,Input::fm);
    rx.discontinuity();
    check(lost==2&&echo_lost==1,"loss reporting followed a stale monitor or echo branch");
    // The union would form a valid page. Neither branch has enough data
    // independently, so no delivery or aggregated count is permitted.
    Observations pooled;
    for(unsigned k=0;k<26;++k) {
        const auto slot=slot_at(first+k*spacing);
        pooled.at[slot.position]=code[slot.position];
        check(!rx.at(0).observe(slot.utc,decision_for(slot,code[slot.position])).message,
              "premature single-byte delivery");
        const auto plan=field_plan(slot,Profile::balanced);
        if(!plan.active||rx.at(1).strong()>=28)continue;
        const auto a=plan.positions[0],b=plan.positions[1];
        pooled.at[a]=code[a];
        pooled.at[b]=code[b];
        check(!rx.at(1).observe_pair(slot.utc,{decision_for(slot,code[a]),decision_for(slot,code[b])}).message,
              "paired branch borrowed Sensitive positions");
    }
    check(pooled.count()==54&&pooled.verify("0")&&rx.strong()==28&&
          rx.at(0).strong()==26&&rx.at(1).strong()==28,"profile isolation fixture lost its discriminator");
    const auto end=rx.finish_pass();
    check(!end[0]&&!end[1]&&rx.at(0).last_pass_strong()==26&&rx.at(1).last_pass_strong()==28,
          "Auto merged independent profile histories");
    rx.rebase(first);
    check(!rx.strong()&&!rx.at(0).last_pass_strong()&&!rx.at(1).last_pass_strong(),
          "clock rewind retained future evidence in a profile");
}

void noisy_acquisition() {
    for(const auto mode:{FrontEnd::usb,FrontEnd::fm})for(const int cn0:{20,27,46}) {
        const auto slot=slot_at(1798714094.);
        DownlinkConfig channel;
        channel.front_end=mode;
        channel.add_noise=true;
        channel.seed=731;
        channel.spread=Spread::none;
        channel.reply_delay_seconds=.2;
        channel.relay_power_dbm=sonate_output_dbm;
        channel.loss_db=channel.relay_power_dbm-channel.noise_density_dbm_hz-cn0;
        const auto field=paired_field(slot.pilot,0xa6,0x39);
        auto pcm=simulate_downlink(transmit("AB3PI","DP0SNX",field,{true,18,4}),channel).samples;
        pcm.resize(76800);
        PageReceiver rx({},"0",{},false,{},Profile::balanced);
        std::optional<Reception> hit;
        for(std::size_t pos=0;pos<pcm.size();pos+=960) {
            auto r=rx.consume(slot.utc+1.+pos/48000.,std::span(pcm).subspan(pos,960),
                              pos==0,mode==FrontEnd::usb?Input::usb:Input::fm);
            if(r)hit=std::move(r);
        }
        check(hit&&!hit->message,"missing noisy interval or premature delivery");
        if(cn0==46)
            check(rx.pass_strong()==2&&hit->decision.value==0xa6&&hit->second.value==0x39,
                  "noise-added paired reception lost its high C/N0 positive control");
        if(cn0==20)check(!rx.pass_strong(),"strong paired evidence on low C/N0 negative control");
        std::cout<<(mode==FrontEnd::usb?"USB":"FM")<<" "<<cn0
                 <<" dB-Hz, strong paired candidates "<<rx.pass_strong()<<'\n';
    }
}

// One bounded 96-key USB-D pass at the planner reference, plus optional
// historical and missing-reply comparisons. The receiver sees only PCM,
// absolute sample times and the locally selected profile.
bool noisy_page(Profile profile,double cn0,bool half_replies,bool evening=false) {
    // Replay the *locations* of the 25 strong reply pairs, never the
    // transmitted values, from 20261231-2326/diagnosis/by-slot.tsv.
    // New PCM and independent receiver noise cannot establish that the
    // satellite would have accepted these different AX.25 packets.
    constexpr std::array<unsigned,25> strong_keys{
        39,47,48,50,51,53,54,56,57,59,60,63,65,66,69,71,72,74,75,77,78,80,87,89,90};
    const double first=evening?1798759606.:1798714094.;
    Bytes text{'a','b','3','p','i'};
    // Use the same page class as the evening attempt. A trailing space
    // moves this synthetic example from the 54- to the 56-position class.
    if(evening)text.push_back(' ');
    const auto code=encode(seal_page({},"0",text,std::int64_t(first)),evening?56:54);
    PageReceiver rx({},"0",{},false,{},profile);
    unsigned sent=0,delivered=0,strong=0,right=0;
    const auto accept=[&](const Reception& r) {
        if(!r.message)return;
        check(r.message->bytes==text&&r.message->utc==std::int64_t(first)&&
              !r.message->authenticated&&!r.message->save_allowed(),
              "noisy scheduled pass produced an incorrect page or privileges");
        ++delivered;
    };
    for(unsigned i=0;i<slots;++i) {
        const auto slot=slot_at(first+i*spacing);
        const auto plan=field_plan(slot,profile);
        const auto a=code[plan.positions[0]],b=code[plan.positions[1]];
        const auto chars=profile==Profile::sensitive?field(slot.pilot,a):
            profile==Profile::rapid?rapid_field(slot.pilot,{a,b,code[plan.positions[2]],code[plan.positions[3]]}):
            paired_field(slot.pilot,a,b);
        DownlinkConfig channel;
        channel.front_end=evening?FrontEnd::fm:FrontEnd::usb;
        channel.add_noise=true;
        channel.seed=731+i;
        channel.spread=Spread::none;
        channel.reply_delay_seconds=.2;
        channel.relay_power_dbm=sonate_output_dbm;
        channel.loss_db=channel.relay_power_dbm-channel.noise_density_dbm_hz-cn0;
        if(!plan.active||(half_replies&&slot.index%3!=0)||
           (evening&&!std::ranges::binary_search(strong_keys,i+1))) {
            // Zero the RF envelope before receiver noise and filtering.
            channel.reply_field={0.,0.,0.};
            channel.reply_field_seconds=2.;
        } else ++sent;
        auto pcm=simulate_downlink(transmit("AB3PI","DP0SNX",chars,{true,18,4}),channel).samples;
        pcm.resize(76800);
        for(std::size_t pos=0;pos<pcm.size();pos+=960) {
            const auto r=rx.consume(slot.utc+1.+pos/48000.,std::span(pcm).subspan(pos,960),
                                    pos==0,evening?Input::fm:Input::usb);
            if(!r)continue;
            accept(*r);
            if(r->quiet)continue;
            for(unsigned lane=0;lane<plan.count;++lane) {
                const auto& d=lane==0?r->decision:lane==1?r->second:lane==2?r->third:r->fourth;
                if(!d.strong())continue;
                ++strong;
                right+=d.value==code[plan.positions[lane]];
            }
        }
    }
    if(const auto last=rx.finish_pass())accept(*last);
    check(delivered<=1,"noisy page redelivered by an alternate fit");
    if(evening)check(sent==strong_keys.size(),"field test erasure mask lost a recorded key");
    std::cout<<profile_name(profile)<<(evening?" FM ":" USB ")<<cn0<<" dB-Hz, "<<sent<<" replies, raw "<<right<<"/"<<strong
             <<" correct strong, end "<<rx.last_pass_strong()<<", verified "<<delivered<<'\n';
    return delivered==1;
}

void map_and_shapes() {
    const std::array<std::pair<Bytes, unsigned>, 5> samples{{
        {Bytes{'a','b','3','p','i'}, 54},
        {Bytes{'a','b','3','p','i',' '}, 56},
        {Bytes{'H','E','L'}, 58},
        {Bytes{'a','b','3','p','j','/','p'}, 60},
        {Bytes(16, '!'), 72}
    }};
    for (const auto& [source, expected] : samples) {
        const auto layout = text_layout(source);
        std::size_t planned = layout.bytes;
        if (layout.nano()) planned = layout.bytes;
        else if (layout.micro()) planned = std::max<std::size_t>(3, layout.bytes);
        else if (layout.tiny()) planned = tiny_page_source_bytes;
        else if (layout.compact()) planned = std::max<std::size_t>(6, layout.bytes);
        else planned = std::max<std::size_t>(8, layout.bytes);
        check(required_positions(planned) == expected,
              "planned bytes selected the wrong fixed page class");

        const auto record = seal_page({}, "0", source, 1798544688);
        const auto code = encode(record, expected);
        check(code.size() == coordinates, "outer code has incorrect fixed length");
        if (expected == source_count) {
            for (unsigned i = 0; i < source_count; ++i)
                check(code[i] == slow_page::fragment(record, i, 8),
                      "the historical 54-position wire map changed");
        }

        Observations received;
        for (unsigned i = 0; i < coordinates; ++i) received.at[i] = code[i];
        const auto recovered = received.verify("0");
        check(recovered && recovered->bytes == source && recovered->utc == 1798544688 &&
              !recovered->authenticated && !recovered->file && !recovered->save_allowed(),
              "fixed-class page did not pass native page verification");
        check(!received.verify("1"), "page passed under another channel");
        check(!received.verify(""), "page passed with an invalid channel");

        // Sparse and permuted windows keep the local FEC coordinate. The
        // erased slots do not shift later observations.
        Observations sparse;
        for (unsigned i = 0; i < coordinates; ++i)
            if (i % 7 != 2) sparse.at[i] = code[i];
        check(sparse.verify("0").has_value(), "sparse fixed coordinates failed recovery");
        Observations parity_heavy;
        for (unsigned i = expected - 2; i < coordinates; ++i)
            parity_heavy.at[i] = code[i];
        check(parity_heavy.count() >= expected && parity_heavy.verify("0").has_value(),
              "late systematic and parity observations were not used for recovery");
    }
    check(required_positions(0) == 54 && required_positions(2) == 54 &&
          required_positions(3) == 56 && required_positions(4) == 56 &&
          required_positions(5) == 58 && required_positions(6) == 60 &&
          required_positions(7) == 60 && required_positions(8) == 72 &&
          required_positions(16) == 72, "page class boundaries changed");
    throws([] { (void)required_positions(17); }, "oversized page was admitted");
    throws([] { (void)encode(Record{}, 55); }, "unsupported page class was admitted");
}

void errors_and_mixing() {
    const Bytes text{'a','b','3','p','i'};
    const auto record = seal_page({}, "0", text, 1798544688);
    const auto code = encode(record);
    Observations corrected;
    for (unsigned i = 0; i < coordinates; ++i) corrected.at[i] = code[i];
    corrected.at[3] = std::uint8_t(*corrected.at[3] ^ 0x53);
    corrected.at[93] = std::uint8_t(*corrected.at[93] ^ 0x91);
    const auto result = corrected.verify("0");
    check(result && result->bytes == text, "bounded unknown errors defeated RS and integrity");

    const Bytes other{'d','a','t','a'};
    const auto other_record = seal_page({}, "0", other, 1798544689);
    const auto other_code = encode(other_record, 58);
    Observations mixed;
    for (unsigned i = 0; i < coordinates; ++i)
        mixed.at[i] = (i % 2) ? code[i] : other_code[i];
    check(!mixed.verify("0"), "different page symbols combined into delivery");

    Observations short_input;
    for (unsigned i = 0; i < source_count - 1; ++i) short_input.at[i] = code[i];
    check(!short_input.verify("0"), "53 observations verified the minimum page");
}
} // namespace

int main() try {
    calendar();
    explicit_field_profiles();
    paired_profile_page();
    rapid_profile_page();
    paired_audio_page();
    capture_pressure();
    paired_usb_views();
    noisy_acquisition();
    check(noisy_page(Profile::balanced,planning_threshold(Profile::balanced),false),
          "Balanced failed the complete USB-D page at the live planning reference");
    check(noisy_page(Profile::rapid,planning_threshold(Profile::rapid),true),
          "Rapid failed the half-reply USB-D page at the provisional planning reference");
    check(noisy_page(Profile::rapid,44.,false,true),
          "Rapid failed the noisy FM-D page under the evening reply pattern");
    if(std::getenv("DATAPUMP_TEST_SONATE_NOISY")) {
        noisy_page(Profile::sensitive,planning_cn0,false);
        for(double cn0:{27.,30.,33.})noisy_page(Profile::balanced,cn0,false);
        for(double cn0:{32.,33.})noisy_page(Profile::balanced,cn0,true);
        check(noisy_page(Profile::balanced,46.,true),
              "missing-reply control failed at the nominal outdoor signal");
    }
    isolated_profiles();
    cross_profile_page(Profile::balanced);
    cross_profile_page(Profile::sensitive);
    cross_profile_page(Profile::rapid);
    map_and_shapes();
    errors_and_mixing();
    std::cout << "SONATE-2 fixed page and calendar checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
