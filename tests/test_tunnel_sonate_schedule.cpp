#include "gui/tunnel/session.hpp"
#include "gui/tunnel/coverage.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/station_time.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <stop_token>
#include <thread>
#include <vector>

namespace {
using namespace datapump;
using namespace datapump::gui::tunnel_ui;
namespace matrix_ui=datapump::gui::matrix_ui;
using datapump::satellite::Pass;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}

struct Ref {
    double open=0,close=0,edge=0,peak=0;
    unsigned fresh=0,count=0;
};

bool preferred(const Ref& a,const Ref& b) {
    if(a.fresh!=b.fresh)return a.fresh>b.fresh;
    if(a.count!=b.count)return a.count>b.count;
    if(std::abs(a.edge-b.edge)>1e-6)return a.edge>b.edge;
    return a.peak<b.peak;
}

std::optional<Ref> brute(const Pass& pass,double ready,unsigned budget,unsigned needed,
                         const std::bitset<150>* attempted=nullptr) {
    std::optional<Ref> best;
    for(double key=2.;key+4<=pass.end_utc;key+=4) {
        if(key+1e-6<std::max(pass.start_utc,ready))continue;
        const unsigned cap=std::min<unsigned>({96,budget,
            unsigned(std::floor((pass.end_utc-key+1e-6)/4))});
        for(unsigned n=1;n<=cap;++n) {
            unsigned fresh=0;
            for(unsigned i=0;i<n;++i) {
                const auto coordinate=tunnel::sonate::slot_at(key+i*4).position;
                if(!attempted||!attempted->test(coordinate))++fresh;
            }
            Ref candidate{key,key+n*4,std::min(key-pass.start_utc,pass.end_utc-key-n*4),
                std::abs(key+n*2-pass.peak_utc),fresh,n};
            if(n>=needed&&(!best||preferred(candidate,*best)))best=candidate;
        }
    }
    if(best&&best->count>=needed)return best;
    return {};
}

void compare(const Schedule& actual,const Ref& expected) {
    check(actual.window.repetitions==1,"expected an admitted scheduled window");
    check(std::abs(actual.window.open-expected.open)<1e-6&&
          actual.exchanges()==expected.count&&
          std::abs(actual.window.close-expected.close)<1e-6&&
          actual.fresh_positions==expected.fresh,
          "production schedule differed from brute-force candidate order");
}

void approved_offer_is_concrete_and_frozen() {
    constexpr satellite::Site cedar{30.5052,-97.8203,240};
    tunnel::Mission mission;
    mission.station(cedar);
    const auto* sonate=tunnel::relay("sonate-2");
    check(sonate,"missing SONATE-2 relay");
    const auto epoch=mission.orbit(sonate->norad)->epoch_utc();
    Settings settings;
    settings.live=true;
    settings.select_gain(0.); // Declared vertical for live offers, 0 dBi in the scalar reference.
    settings.site=cedar;
    settings.callsign="AB3PI";
    settings.target="auto";
    const auto link=tunnel::link_budget(budget(settings,*sonate));
    check(settings.downlink.loss_db==145&&settings.downlink.margin_db==3&&
          settings.downlink.indoor_loss_db==0&&settings.downlink.antenna_gain_db==0&&
          std::abs(link.cn0_db_hz-46)<.02&&std::abs(link.planning_cn0_db_hz-43)<.02&&
          std::abs(link.planning_cn0_db_hz-tunnel::sonate::planning_cn0-19)<.02,
          "typical SONATE-2 budget lost its independent operator reserve or scheduling headroom");
    using tunnel::sonate::Profile;
    for(const auto profile:{Profile::balanced,Profile::extended,Profile::alternating}) {
        auto paired=settings;
        paired.sonate_profile=profile;
        check(tunnel::sonate::planning_threshold(profile)==32.&&
              offer_pass(mission,paired,epoch,5,false).has_value(),
              "default live budget should still admit the narrower paired USB estimate");
        paired.downlink.loss_db=156; // 31.99 dB-Hz with the active 3 dB default.
        check(!offer_pass(mission,paired,epoch,5,false),
              "paired planning assumed only the energy-per-bit penalty");
        paired.sonate_profile=Profile::sensitive;
        check(offer_pass(mission,paired,epoch,5,false).has_value(),
              "paired acquisition penalty leaked into Sensitive");
    }
    const auto automatic=offer_pass(mission,settings,epoch,5,false);
    check(automatic&&automatic->relay_id=="sonate-2",
          "default Auto selected a disabled ISS service");
    check(automatic->site==cedar,"approved pass lost its local timezone site");
    const auto* selected=tunnel::relay(automatic->relay_id);
    check(automatic->plan.window.repetitions&&automatic->end()>automatic->plan.window.open&&
          automatic->plan.rf&&automatic->plan.rf->fits()&&
          automatic->receiver==mission.receiver(),
          "live Auto returned an incomplete or unbound approved pass");
    auto automatic_antenna=settings;
    automatic_antenna.select_gain(std::nullopt);
    const auto matched=offer_pass(mission,automatic_antenna,epoch,5,false);
    check(matched&&matched->relay_id==automatic->relay_id&&
          matched->plan.window.open==automatic->plan.window.open&&matched->end()==automatic->end()&&
          matched->plan.sonate_profile==automatic->plan.sonate_profile&&matched->plan.rf&&
          matched->plan.rf->uplink_margin_db==automatic->plan.rf->uplink_margin_db&&
          matched->plan.rf->downlink_margin_db==automatic->plan.rf->downlink_margin_db,
          "Declared 0 dBi and Auto produced different approved SONATE-2 links");
    const auto parent=mission.orbit(selected->norad);
    check(parent&&parent->gp()==automatic->orbit.gp(),
          "approved pass did not retain its selected orbit");

    settings.auto_relays.clear();
    check(!offer_pass(mission,settings,epoch,5,false),"empty Auto list still offered a pass");
    settings.target=automatic->relay_id;
    const auto explicit_target=offer_pass(mission,settings,epoch,5,false);
    check(explicit_target&&explicit_target->relay_id==automatic->relay_id&&
          explicit_target->plan.window.open==automatic->plan.window.open&&
          explicit_target->plan.exchanges()==automatic->plan.exchanges(),
          "explicit target preview differed from the approved Auto offer");

    settings.target="auto";
    settings.auto_relays={"iss-vhf","iss-uhf","sonate-2"};
    const auto all=offer_pass(mission,settings,epoch,5,false);
    check(bool(all),"enabling ISS lost a usable SONATE-2 pass");
    bool iss=false;
    for(const auto& r:tunnel::relays()) {
        settings.auto_relays={std::string(r.id)};
        const auto single=offer_pass(mission,settings,epoch,5,false);
        settings.target=r.id;
        const auto pinned=offer_pass(mission,settings,epoch,5,false);
        settings.target="auto";
        check(bool(single)==bool(pinned),"one-service Auto disagreed with an explicit target");
        if(!single)continue;
        check(single->relay_id==r.id&&single->plan.window.open==pinned->plan.window.open,
              "one-service Auto leaked to a different pass");
        iss|=r.norad==25544;
        check((!all->plan.partial&&single->plan.partial)||
              (all->plan.partial==single->plan.partial&&all->plan.window.open<=single->plan.window.open),
              "Auto skipped an earlier usable pass of an enabled service");
    }
    check(iss,"fixture did not include a usable ISS opportunity");
    settings.auto_relays={"iss-vhf","iss-uhf","sonate-2"};
    Outgoing resume;
    resume.records.resize(1);
    resume.page=true;
    resume.sonate_required=54;
    resume.attempted.set(0);
    resume.relay_id=sonate->id;
    settings.target="auto";
    const auto resumed=offer_pass(mission,settings,epoch,2,false,&resume);
    check(resumed&&resumed->relay_id==resume.relay_id,
          "approved continuation changed relay while resolving its pass");
}

void wait_for_same_station_and_cancel() {
    constexpr satellite::Site cedar{30.5052,-97.8203,240};
    tunnel::Mission mission;
    mission.station(cedar);
    const auto* relay=tunnel::relay("sonate-2");
    const double epoch=mission.orbit(relay->norad)->epoch_utc();
    mission.receiver(satellite::beacon_receiver_tag("fixture-radio"));
    ApprovedPass pass{std::string(relay->id),{},*mission.orbit(relay->norad),
                      mission.correction(relay->norad,epoch),mission.receiver()};
    pass.site=cedar;
    pass.plan.divider=100;
    pass.plan.train={96,1,4.,true,54};
    pass.plan.sonate_required=54;
    pass.plan.window={epoch+40.,epoch+440.,1,96};
    check(mission.reference_current(relay->norad,pass.plan.window.open,pass.end()),
          "fixture pass exceeded the bundled prediction validity");

    const auto make_station=[](std::string serial,std::string generation) {
        return matrix_ui::Ic7100Usb{.port="/dev/ttyUSB-fixture",.pcm="hw:fixture",
            .serial=std::move(serial),.generation=std::move(generation)};
    };
    std::atomic<unsigned> discoveries=0;
    std::atomic<unsigned> discoveries_while_busy=0;
    Memory memory;
    memory.station_available=false;
    matrix_ui::SatelliteHardware hardware;
    const auto clock_origin=std::chrono::steady_clock::now();
    hardware.satellite_clock=[epoch,clock_origin] {
        return epoch+std::chrono::duration<double>(std::chrono::steady_clock::now()-clock_origin).count();
    };
    hardware.elapsed_clock=[] {return std::chrono::steady_clock::now();};
    hardware.discover=[&](std::string_view,std::string_view) {
        ++discoveries;
        if(!memory.station_available)++discoveries_while_busy;
        return make_station("fixture-radio","generation-2");
    };
    Events events;
    std::string status;
    events.status=[&](std::string text){status=std::move(text);};
    std::stop_source stop;
    std::jthread release_owner([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        memory.station_available=true;
    });
    const auto attached=await_station(pass,hardware,memory,events,stop.get_token());
    release_owner.join();
    check(attached&&attached.serial=="fixture-radio"&&
          attached.generation=="generation-2"&&discoveries>0&&discoveries_while_busy==0,
          "waiting schedule did not admit the same radio after a pre-acquisition reboot");
    check(status.find("Waiting")!=std::string::npos,
          "station ownership wait did not report its blocked state");
    check(status.find(schedule_window_label(cedar,pass.plan.window.open,pass.end()))!=std::string::npos&&
          status.find("CST (UTC-06:00)")!=std::string::npos&&status.find(" UTC")!=std::string::npos,
          "waiting offer omitted mapped local time or its UTC counterpart");

    hardware.discover=[&](std::string_view,std::string_view) {
        ++discoveries;
        return make_station("different-radio","generation-1");
    };
    bool changed=false;
    try {(void)await_station(pass,hardware,memory,events,stop.get_token());}
    catch(const Error& error){changed=std::string_view(error.what()).find("changed")!=std::string_view::npos;}
    check(changed,"waiting approval silently attached a different physical radio");

    hardware.discover=[&](std::string_view,std::string_view) {
        return make_station("fixture-radio","generation-2");
    };
    hardware.satellite_clock=[epoch]{return epoch+600.;};
    bool expired=false;
    try {(void)await_station(pass,hardware,memory,events,stop.get_token());}
    catch(const Error& error){expired=std::string_view(error.what()).find("expired")!=std::string_view::npos;}
    check(expired,"expired approved window still acquired the station");

    // At +123 the next usable key is +124. Of the 96 approved keys
    // starting at +40, 75 remain. They carry the page but span only 300 s.
    auto late=pass;
    late.plan.single_pass=true;
    late.plan.minimum_span_seconds=300.5;
    hardware.satellite_clock=[epoch]{return epoch+123.;};
    expired=false;
    try {(void)await_station(late,hardware,memory,events,stop.get_token());}
    catch(const Error& error){expired=std::string_view(error.what()).find("expired")!=std::string_view::npos;}
    check(expired,"late station acquisition bypassed the approved Auto duration floor");

    unsigned clock_reads=0;
    hardware.satellite_clock=[&epoch,&clock_reads] {
        return epoch+(clock_reads++?80.:40.);
    };
    bool jumped=false;
    try {(void)await_station(pass,hardware,memory,events,stop.get_token());}
    catch(const Error& error){jumped=std::string_view(error.what()).find("Clock changed")!=std::string_view::npos;}
    check(jumped,"clock jump while waiting retained an old approved window");

    stop.request_stop();
    hardware.discover=[&](std::string_view,std::string_view) -> matrix_ui::Ic7100Usb {
        ++discoveries;
        return {.error="Disconnected fixture"};
    };
    const auto before=discoveries.load();
    const auto cancelled=await_station(pass,hardware,memory,events,stop.get_token());
    check(!cancelled&&discoveries==before,
          "cancelled wait performed radio discovery or continued acquiring");
}

void local_schedule_time() {
    constexpr satellite::Site cedar{30.5052,-97.8203,240};
    const auto winter=schedule_time_label(cedar,1798624800.);
    const auto summer=schedule_time_label(cedar,1814400000.);
    check(winter.find("CST (UTC-06:00)")!=std::string::npos&&
          summer.find("CDT (UTC-05:00)")!=std::string::npos,
          "station schedule labels ignored seasonal civil-time offsets");
    check(winter.ends_with("12-30 10:00:00 UTC")&&summer.ends_with("07-01 00:00:00 UTC"),
          "station schedule labels omitted UTC reference");
    check(schedule_window_label(cedar,1798624800.,1798624860.)==
          "2026-12-30 04:00:00–04:01:00 CST (UTC-06:00) · 12-30 10:00:00–10:01:00 UTC",
          "Local schedule endpoints were separated or repeated the same date and offset");
    const auto midnight=schedule_window_label(cedar,1798610340.,1798610460.);
    check(midnight.starts_with("2026-12-29 23:59:00 CST")&&midnight.find("2026-12-30 00:01:00 CST")!=midnight.npos,
          "An overnight schedule hid the station date change");
    const auto dst=schedule_window_label(cedar,1805011140.,1805011260.);
    check(dst.find("01:59:00 CST (UTC-06:00)")!=dst.npos&&dst.find("03:01:00 CDT (UTC-05:00)")!=dst.npos,
          "A pass crossing the daylight saving transition hid the offset change");
    const auto fallback=schedule_time_label({0.,-150.,0.},1798624800.);
    check(fallback.find("[local zone unresolved]")!=std::string::npos&&
          fallback.find("1798624800")==std::string::npos,
          "unresolved map position did not label its UTC fallback");
}

void paired_profile_calendar() {
    using tunnel::sonate::Profile;
    for(const auto profile:{Profile::balanced,Profile::extended,Profile::alternating}) {
        unsigned active=0,positions=0;
        for(std::int64_t i=0;i<96;++i) {
            const auto slot=tunnel::sonate::slot_at(tunnel::sonate::phase+i*tunnel::sonate::spacing);
            const auto plan=tunnel::sonate::field_plan(slot,profile);
            check(plan.count==(plan.active?2u:0u),"paired profile returned a malformed active field");
            if(plan.active) {
                ++active;positions+=plan.count;
                check(plan.positions[0]<150&&plan.positions[1]<150&&
                      plan.positions[1]==plan.positions[0]+1,
                      "paired field selected invalid public coordinates");
            }
            if(profile==Profile::balanced&&i%3==2)
                check(!plan.active,"balanced profile did not leave its third slot quiet");
            if(profile==Profile::alternating&&i%2==1)
                check(!plan.active,"alternating profile did not preserve quiet intervals");
        }
        const unsigned expected=profile==Profile::alternating?48u:64u;
        check(active==expected&&positions==2*active,
              "profile capacity did not match its absolute quiet-slot pattern");
    }
    const auto first=tunnel::sonate::slot_at(tunnel::sonate::phase);
    const auto wrap=tunnel::sonate::slot_at(tunnel::sonate::phase+225*tunnel::sonate::spacing);
    check(tunnel::sonate::field_plan(first,Profile::balanced).positions==
          tunnel::sonate::field_plan(wrap,Profile::balanced).positions,
          "balanced global calendar did not wrap predictably");
}

void field_link_thresholds() {
    using namespace tunnel::sonate;
    // Balanced alternates two paired fields and one quiet key. Exactly
    // twenty-seven successful fields deliver the minimum 54 positions.
    Schedule plan;
    plan.sonate_profile=Profile::balanced;
    plan.sonate_required=54;
    plan.single_pass=true;
    plan.train={96,1,4.,true,27};
    plan.window={phase,phase+40*spacing,1,40};
    std::vector<ExchangeMargins> margins(plan.exchanges(),{0.,0.,145.});
    for(unsigned i=2;i<margins.size();i+=3)margins[i]={-100.,-100.,145.};
    const auto exact=field_budget(plan,margins);
    check(exact.fits()&&exact.required==54&&exact.viable==54&&
          exact.uplink_margin_db==0&&exact.downlink_margin_db==0,
          "Quiet keys affected the RF budget or an exactly usable paired field was dropped");
    margins.front()={-.01,10.,135.};
    const auto tx=field_budget(plan,margins);
    margins.front()={10.,-.01,145.01};
    const auto rx=field_budget(plan,margins);
    check(!tx.fits()&&!rx.fits()&&tx.viable==52&&rx.viable==52&&
          tx.uplink_margin_db<0&&rx.downlink_margin_db<0,
          "A strong leg compensated for the other leg missing a complete field");
}

void automatic_profile() {
    using tunnel::sonate::Profile;
    const auto* relay=tunnel::relay("sonate-2");
    check(relay,"missing SONATE-2 relay");
    Settings s;
    s.live=true;
    s.antenna=Antenna::reference; // No orbit in this scalar threshold fixture.
    // Preserve the historical profile-boundary example independently of the
    // new fresh-GUI reserve.
    s.downlink.margin_db=6;
    s.sonate_auto=true;
    const std::vector<Pass> full{{1001,1600,1300,35}};
    const auto plan=[&](const Outgoing* prior=nullptr) {
        return schedule(s,*relay,full,1000,5,false,prior);
    };
    const auto rapid=plan();
    // 256 transmitted bytes contain 106 second visits. With 32 of 64
    // replies, the expected overlap is 106 * 32 * 31 / (64 * 63).
    check(!rapid.rf&&rapid.sonate_profile==Profile::rapid&&rapid.train.minimum_stripes==15&&
          rapid.exchanges()==96&&rapid.active_fields==64&&rapid.available_positions==150&&
          rapid.fresh_positions==150&&rapid.expected_positions==101&&!rapid.reply_risk&&
          rapid.expected_after_23>=58&&rapid.expected_after_23<rapid.expected_after_14&&
          rapid.expected_after_14<101&&rapid.interruption_positions==64,
          "Rapid Auto counted repeat visits as fresh coordinates or lost the interruption reserve");
    s.usable_reply_percent=40;
    const auto field_case=plan();
    check(field_case.sonate_profile==Profile::rapid&&field_case.expected_positions==84&&
          field_case.window.open==rapid.window.open&&field_case.active_fields==64,
          "Rapid forecast did not round whole replies before subtracting repeated positions");
    s.usable_reply_percent=100;
    check(plan().expected_positions==150,"a perfect pass exceeded its distinct page dimension");
    s.usable_reply_percent=50;
    s.downlink.loss_db=147; // 37.99 dB-Hz, just under the Rapid reference.
    const auto balanced=plan();
    check(!balanced.rf&&s.downlink.margin_db==6&&s.usable_reply_percent==50&&
          balanced.sonate_profile==Profile::balanced&&balanced.train.minimum_stripes==29&&
          balanced.active_fields==64&&balanced.expected_positions==64&&balanced.reply_risk,
          "Auto did not preserve the paired calendar just below the Rapid reference");
    s.usable_reply_percent=10;
    const auto fewer=plan();
    check(fewer.sonate_profile==Profile::balanced&&fewer.expected_positions==12&&
          fewer.window.open==balanced.window.open&&s.downlink.margin_db==6,
          "reply losses changed the waveform or spent the operator's downlink reserve");
    s.usable_reply_percent=50;
    s.downlink.loss_db=153; // 31.99 dB-Hz after the explicit 6 dB reserve.
    const auto sensitive=plan();
    check(sensitive.sonate_profile==Profile::sensitive&&sensitive.train.minimum_stripes==58&&
          sensitive.active_fields==96&&sensitive.expected_positions==48,
          "Auto failed to fall back to the one-byte calendar just below the paired requirement");
    Outgoing old;
    old.sonate_required=58;old.page=true;old.divider=100;
    old.sonate_profile=Profile::balanced;
    old.records.resize(1);old.attempted.set(5);
    bool declined=false;
    try {(void)plan(&old);}
    catch(const Error& e) {declined=std::string_view(e.what()).find("32.0 dB-Hz required")!=std::string_view::npos;}
    check(declined,"Auto silently downgraded a pending paired page after loss increased");
    s.downlink.loss_db=145;
    old.sonate_profile=Profile::sensitive;
    check(plan(&old).sonate_profile==Profile::sensitive,
          "Auto upgraded a pending one-byte page after the link improved");
    old.sonate_profile=Profile::balanced;
    check(plan(&old).sonate_profile==Profile::balanced,
          "Auto lost the paired continuation despite a sufficient current budget");
    old.sonate_profile=Profile::rapid;
    check(plan(&old).sonate_profile==Profile::rapid&&plan(&old).fresh_positions==149,
          "Rapid continuation counted a repeat visit to an attempted coordinate");
    s.downlink.loss_db=147;
    declined=false;
    try {(void)plan(&old);}
    catch(const Error& e) {declined=std::string_view(e.what()).find("38.0 dB-Hz required")!=std::string_view::npos;}
    check(declined,"Auto switched a pending Rapid page to a slower calendar");
    s.downlink.loss_db=161; // 23.99 dB-Hz. Never round up for admission.
    declined=false;
    try {(void)plan();}
    catch(const Error& e) {declined=std::string_view(e.what()).find("24.0 dB-Hz required")!=std::string_view::npos;}
    check(declined,"Auto admitted a live pass below both USB-D references");
    s.live=false;s.simulation_seconds=400;
    const auto weak=plan();
    check(weak.window.repetitions&&!weak.rf&&weak.sonate_profile==Profile::sensitive,
          "Auto prohibited a weak-link simulation at the live admission boundary");

    s.live=true;s.downlink.loss_db=145;s.multipass=true;
    // The first window is a single quiet Balanced key. Only Sensitive
    // can make progress there. A later complete page must still win.
    const std::vector<Pass> passes{{10,14,12,35},full.front()};
    const auto first=std::span(passes).first(1);
    const auto partial=schedule_sonate(s,*relay,first,10,5,nullptr,nullptr,first);
    check(partial.partial&&partial.sonate_profile==Profile::sensitive&&partial.active_fields==1,
          "Auto offered a quiet-only paired interval instead of the eligible one-byte key");
    const auto complete=schedule_sonate(s,*relay,passes,10,5,nullptr,nullptr,passes);
    check(!complete.partial&&complete.window.open>=1001&&complete.sonate_profile==Profile::rapid,
          "an earlier fallback fragment displaced a complete Rapid page");
    s.multipass=false;s.sweep_policy=SweepPolicy::pass_budget;s.pass_percent=25;
    const auto percent=plan();
    check(percent.sonate_profile==Profile::balanced&&percent.exchanges()==37&&
          percent.window.close-percent.window.open<=.25*(full[0].end_utc-full[0].start_utc),
          "Auto profile selection exceeded the operator's pass-use percentage");
}

void automatic_local_span() {
    using tunnel::sonate::Profile;
    const auto* relay=tunnel::relay("sonate-2");
    check(relay,"missing SONATE-2 relay");
    Settings s;
    s.live=s.sonate_auto=true;
    s.downlink.loss_db=135;
    s.usable_reply_percent=100;
    // The local interval is 601 s. The full 300.5 s minimum requires
    // 76 four-second keys, even on a strong link with no assumed losses.
    const std::vector<Pass> one{{1001,1602,1300,35}};
    const auto plan=[&](double ready,const Outgoing* resume=nullptr) {
        return schedule(s,*relay,one,ready,2,false,resume);
    };
    const auto fit=plan(1298);
    check(fit.window.repetitions&&fit.sonate_profile==Profile::rapid&&
          fit.minimum_span_seconds==300.5&&fit.exchanges()==76&&
          fit.window.open==1298&&fit.window.close==1602&&
          fit.active_fields<fit.exchanges()&&fit.available_positions>=54,
          "Auto failed to round the local visibility floor up to whole UTC keys");
    check(!plan(1298.01).window.repetitions,
          "a late start recomputed half the local duration from the remaining time");
    const std::vector<Pass> two{one.front(),{2002,2402,2202,45}};
    const auto later=schedule(s,*relay,two,1302,2,false);
    check(later.window.repetitions&&later.window.open>=2002&&later.minimum_span_seconds==200,
          "Auto failed to move an undersized late proposal to the next local pass");

    Outgoing pending;
    pending.page=true;pending.sonate_required=54;pending.sonate_profile=Profile::balanced;
    pending.records.resize(1);pending.attempted.set(5);pending.last_key=1298;
    s.multipass=true;
    check(!plan(1001,&pending).window.repetitions,
          "a pending page bypassed the local duration floor after its previous key");
    s.multipass=false;
    s.sweep_policy=SweepPolicy::page;
    const auto page=plan(1302);
    check(page.window.repetitions&&page.exchanges()==75&&page.minimum_span_seconds==0,
          "explicit Page inherited the Auto floor despite enough remaining coordinates");
    s.sweep_policy=SweepPolicy::pass_budget;s.pass_percent=25;
    const auto quarter=plan(1001);
    check(quarter.window.repetitions&&quarter.exchanges()==37&&quarter.minimum_span_seconds==0,
          "explicit pass-use budget was rounded up to the Auto minimum");

    s.sweep_policy=SweepPolicy::automatic;s.pass_percent=0;
    std::vector<Pass> cap{{1002,1770,1386,60}};
    const auto full=schedule(s,*relay,cap,1002,2,false);
    check(full.window.repetitions&&full.minimum_span_seconds==384&&full.exchanges()==96,
          "Auto rejected the exact 96-key half-pass boundary");
    cap.front().end_utc+=.01;
    check(!schedule(s,*relay,cap,1002,2,false).window.repetitions,
          "Auto silently reduced its minimum to the 96-key calendar cap");
}

void checks() {
    const auto* relay=tunnel::relay("sonate-2");
    check(relay,"missing SONATE-2 relay");
    Settings s;s.live=true;s.pass_percent=0;
    const Pass long_pass{1001,1600,1300,35};
    const std::vector<Pass> one{long_pass};
    auto actual=schedule_sonate(s,*relay,one,1000,5,nullptr,nullptr,one);
    auto expected=brute(long_pass,1000,96,58);
    check(expected.has_value(),"reference failed to find the long-pass fit");
    compare(actual,*expected);
    check(actual.divider==100&&actual.train.page&&actual.train.exchange==4&&
          actual.sonate_required==58&&!actual.partial,
          "fixed analog field train metadata changed");
    check(actual.exchanges()==expected->count,
          "scheduled window length disagreed with its approved field count");
    const std::vector<Pass> both_long{{1000,1500,1300,35},{2000,2600,2300,35}};
    const auto first_qualified=schedule_sonate(s,*relay,both_long,1000,5,nullptr,nullptr,both_long);
    check(first_qualified.window.open<2000&&first_qualified.reply_risk,
          "reply risk changed the established first qualifying pass without clearing its risk");

    // Physical Auto exposes a separate successful-reply expectation and a
    // 14/23-slot full-interruption stress case. The stress warning is not a
    // nominal downlink veto and does not assert that such an outage occurs.
    s.sonate_profile=tunnel::sonate::Profile::balanced;
    actual=schedule_sonate(s,*relay,one,1000,5,nullptr,nullptr,one);
    check(actual.exchanges()==96&&actual.active_fields==64&&
          actual.available_positions==128&&s.usable_reply_percent==50&&actual.expected_positions==64&&
          actual.interruption_positions==32&&actual.expected_after_14==54&&
          actual.expected_after_23==48&&actual.reply_risk&&
          actual.sonate_profile==s.sonate_profile,
          "physical Auto hid expected reply loss or the 14/23-slot interruption reserve");
    for(const unsigned percent:{25u,10u,45u}) {
        s.usable_reply_percent=percent;
        const auto yield=schedule_sonate(s,*relay,one,1000,5,nullptr,nullptr,one);
        check(yield.expected_positions==2*(64*percent/100)&&yield.reply_risk&&
              yield.window.open==actual.window.open&&yield.active_fields==actual.active_fields&&
              s.downlink.margin_db==3,
              "reply percentage changed the downlink margin or the approved calendar");
    }
    s.usable_reply_percent=80;
    const auto better_reply=schedule_sonate(s,*relay,one,1000,5,nullptr,nullptr,one);
    check(!better_reply.reply_risk&&better_reply.expected_positions>actual.expected_positions,
          "reply expectation did not independently clear a feasible paired plan");
    s.usable_reply_percent=45;
    s.multipass=true;
    const std::vector<Pass> tiny{{2,14,8,8}};
    const auto partial=schedule_sonate(s,*relay,tiny,2,5,nullptr,nullptr,tiny);
    check(partial.partial&&partial.exchanges()==3&&partial.active_fields==2&&
          partial.available_positions==4&&!partial.single_pass&&
          partial.interruption_positions==4&&partial.reply_risk,
          "explicit multipass did not retain distinct partial active positions");
    s.multipass=false;
    const auto no_partial=schedule_sonate(s,*relay,tiny,2,5,nullptr,nullptr,tiny);
    check(!no_partial.window.repetitions&&no_partial.single_pass,
          "one-pass Auto admitted an incomplete paired page");
    s.sonate_profile=tunnel::sonate::Profile::sensitive;

    // A first pass can make partial progress while a later pass can fit the
    // complete protected page. The planner must search before returning it.
    const std::vector<Pass> two{{1000,1180,1090,20},{2000,2420,2210,40}};
    actual=schedule_sonate(s,*relay,two,1000,5,nullptr,nullptr,two);
    expected=brute(two[1],1000,96,58);
    check(expected.has_value(),"later complete reference was not feasible");
    compare(actual,*expected);
    check(actual.window.open>=2000,"partial earlier pass displaced a complete later pass");

    // Auto declines a pass that cannot hold the source. An explicit
    // percentage still preserves the available public UTC slots.
    const std::vector<Pass> short_pass{{1000,1199,1099,15}};
    actual=schedule_sonate(s,*relay,short_pass,1111,5,nullptr,nullptr,short_pass);
    check(!actual.window.repetitions&&actual.single_pass,
          "Auto admitted an incomplete source in a short pass");
    s.sweep_policy=SweepPolicy::pass_budget;s.pass_percent=100;
    actual=schedule_sonate(s,*relay,short_pass,1111,5,nullptr,nullptr,short_pass);
    check(actual.partial&&actual.exchanges()==21&&actual.window.open==1114&&
          actual.window.close==1198&&actual.fresh_positions==21,
          "late short pass did not preserve public slot boundaries");
    s.sweep_policy=SweepPolicy::page;
    const auto declined=schedule_sonate(s,*relay,short_pass,1111,5,nullptr,nullptr,short_pass);
    check(!declined.window.repetitions&&declined.sonate_required==58,
          "explicit Page policy admitted a partial protected page");

    // Pass-use is an airtime ceiling and never rounds a request beyond it.
    s.sweep_policy=SweepPolicy::pass_budget;s.pass_percent=50;
    const std::vector<Pass> percentage{{1000,1400,1200,15}};
    actual=schedule_sonate(s,*relay,percentage,1000,5,nullptr,nullptr,percentage);
    check(actual.partial&&actual.exchanges()==50&&
          actual.window.close-actual.window.open<=200.000001,
          "SONATE schedule exceeded its requested pass-use percentage");

    // Attempts are not reception evidence. A previously attempted public
    // coordinate can still be scheduled when no new coordinate is available.
    Outgoing resume;resume.page=true;resume.sonate_required=58;
    resume.attempted.set();
    s.pass_percent=0;s.sweep_policy=SweepPolicy::automatic;
    const std::vector<Pass> resume_pass{{3000,3230,3115,15}};
    actual=schedule_sonate(s,*relay,resume_pass,3000,5,&resume,nullptr,resume_pass);
    check(actual.partial&&actual.window.repetitions&&actual.fresh_positions==0&&
          actual.exchanges()==57,
          "previously attempted coordinates were incorrectly treated as received");
    resume.sonate_profile=tunnel::sonate::Profile::balanced;
    bool profile_change_rejected=false;
    try {(void)schedule_sonate(s,*relay,resume_pass,3000,5,&resume,nullptr,resume_pass);}
    catch(const Error&) {profile_change_rejected=true;}
    check(profile_change_rejected,
          "continuation silently reinterpreted attempted positions under a new field profile");
    resume.sonate_profile=tunnel::sonate::Profile::sensitive;

    // A continuation starts after the last public key already scheduled even
    // when its input-ready time is earlier. This is independent of coordinate
    // attempts, which remain eligible to repair a missed observation.
    resume.last_key=4010;
    const std::vector<Pass> resumed_later{{4000,4230,4115,15}};
    actual=schedule_sonate(s,*relay,resumed_later,4000,5,&resume,nullptr,resumed_later);
    check(actual.window.repetitions&&actual.window.open==4014&&actual.fresh_positions==0,
          "resume timeline did not advance past its previous public key");

    // Compare the public scheduler to exhaustive selection with an
    // asymmetric set of attempts. More opportunities near the peak can
    // duplicate earlier positions, even though a later interval is fresh.
    resume.last_key=0;
    resume.divider=100;
    resume.records.resize(1);
    resume.attempted.reset();
    check(!resume.pending(),"never-played scheduled page left a pending send");
    for(unsigned i=0;i<65;++i)
        resume.attempted.set(tunnel::sonate::slot_at(1002.+4.*i).position);
    check(resume.pending(),"approved continuation lost the sealed record");
    expected=brute(long_pass,1000,96,58,&resume.attempted);
    check(expected.has_value(),"no reference for asymmetrical continuation");
    compare(schedule(s,*relay,one,1000,5,false,&resume),*expected);

    // Integration controls exercise the same entry point as GUI preview.
    check(!schedule(s,*relay,one,1000,5,false,nullptr,true).sonate_required&&
          !schedule(s,*relay,one,1000,17,false).sonate_required&&
          !schedule(s,*relay,one,1000,2,true).sonate_required,
          "noise, larger messages or files entered the scheduled text profile");
    s.divider=50;
    check(!schedule(s,*relay,one,1000,5,false).sonate_required,"manual rate was ignored");
    s.divider=0;
    s.downlink.loss_db=170;
    bool insufficient=false;
    try {(void)schedule(s,*relay,one,1000,5,false);}
    catch(const Error&) {insufficient=true;}
    check(insufficient,"live scheduled profile dropped the operator reserve");
    s.live=false;
    s.simulation_seconds=400;
    auto fixture=schedule(s,*relay,{},1000,5,false);
    check(fixture.sonate_required==58&&fixture.exchanges()==96&&!fixture.predicted_geometry&&
          !fixture.reply_risk&&fixture.single_pass,
          "fixed-duration simulation used predicted geometry or the live reserve");

    bool rejected=false;
    try { (void)schedule_sonate(s,*tunnel::relay("iss-vhf"),one,1000,5,nullptr,nullptr,one); }
    catch(const Error&) {rejected=true;}
    check(rejected,"SONATE analog scheduler accepted a different relay");
}
}

int main() try {
    checks();
    paired_profile_calendar();
    field_link_thresholds();
    automatic_profile();
    automatic_local_span();
    approved_offer_is_concrete_and_frozen();
    local_schedule_time();
    wait_for_same_station_and_cancel();
    std::cout<<"SONATE-2 scheduled pass checks passed\n";return 0;
}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
