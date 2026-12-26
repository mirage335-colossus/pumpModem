#include "satellite_clock_evidence.hpp"
#include "datapump/legacy/ftx.hpp"
#include <cmath>
#include <complex>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

using namespace datapump;
using gui::SatelliteClockEvidence;
using satellite::Detection;
namespace {
constexpr double epoch=1800000000.,range=1780.;
void check(bool result,const char* why) {if(!result)throw std::runtime_error(why);}

// Independent transmitter schedule. FT4 uses 105 symbols including
// the ramp that starts 48 ms before the first full sync symbol.
Detection burst(unsigned caller,int slot,int correction,bool ft4=true,double km=range) {
    const double middle=ft4?.5-.048+105*.048/2:.5+79*.160/2;
    Detection d{ft4?Detection::ft4:Detection::ft8,
        epoch+slot*15.+middle+2*km/299792.458-.001*correction,1500.,
        std::numeric_limits<double>::quiet_NaN()};
    d.track=satellite::FrequencyTrack{-13.,.1,15.,ft4?4.48:11.84,caller};
    return d;
}
void add(SatelliteClockEvidence& evidence,const Detection& d,double km=range) {
    evidence.observe(d,km,d.utc+10.);
}
void consensus() {
    SatelliteClockEvidence evidence;
    const auto now=epoch+75.;
    add(evidence,burst(1,0,-350));
    add(evidence,burst(2,0,-360,false));
    add(evidence,burst(3,0,-370));
    check(!evidence.proposal(now),"one slot counted as independent evidence");
    add(evidence,burst(4,1,800,false));
    check(!evidence.proposal(now),"an outlier supplied the second slot");
    add(evidence,burst(3,2,-370,false));
    for(int i=0;i<3;++i)add(evidence,burst(4,i+2,800));
    check(evidence.proposal(now)==-360,"wrong sign or chatty sender displaced consensus");
    check(evidence.proposal(now+3*3600)==-360,"the mandatory three-hour notice lost an isolated pass");
    check(!evidence.proposal(now+4*3600),"stale votes authorized a clock update");
    add(evidence,burst(5,5,810));
    add(evidence,burst(6,6,820));
    check(!evidence.proposal(epoch+120.),"two conflicting populations were accepted");
    add(evidence,burst(7,7,-360));
    check(!evidence.proposal(epoch+120.),"one more caller overcame a credible second group");
    evidence.reset();
    check(!evidence.proposal(now),"reset retained an earlier vote");
}
void boundaries() {
    const auto group=[](int correction,bool ft4) {
        SatelliteClockEvidence evidence;
        for(unsigned i=0;i<3;++i) {
            const double km=ft4?range:39000.;
            add(evidence,burst(i+1,i,correction,ft4,km),km);
        }
        return evidence.proposal(epoch+60.);
    };
    check(group(550,true)==550&&group(-1500,false)==-1500,
          "FT4/FT8 propagation or polarity changed");
    check(!group(99,true)&&!group(-100,false),"receiver latency became a correction");
    check(!group(-4200,true)&&!group(3700,true),"FT4 alias was signed as a unique phase");
    check(group(4319,false)==4319&&!group(4321,false)&&!group(-4500,false),"daily drift cap");
    SatelliteClockEvidence evidence;
    add(evidence,burst(1,0,300));
    add(evidence,burst(2,1,300));
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    auto d=burst(3,2,300);
    add(evidence,d,nan);
    evidence.observe(d,range,d.utc+500.);
    evidence.observe(d,range,d.utc-1.);
    evidence.observe_legacy(true,3,d.utc,384.,range,d.utc+10.);
    d.track->uncertainty_hz_s=nan;add(evidence,d);
    d.track.reset();add(evidence,d);
    d=burst(3,2,300);d.kind=Detection::power;add(evidence,d);
    d=burst(3,2,300);d.utc=nan;add(evidence,d);
    check(!evidence.proposal(epoch+60.),"invalid, coarse, old or incomplete measurements counted");
    d=burst(3,2,300);add(evidence,d);
    check(evidence.proposal(epoch+60.)==300,"valid new slot did not count");
    add(evidence,burst(3,2,-500));
    check(!evidence.proposal(epoch+60.),"conflicting duplicate was accepted");
}

void calibrated_caller(bool ft4) {
    const auto mode=ft4?legacy::Mode::ft4:legacy::Mode::ft8;
    const auto samples=legacy::ftx_baseband(mode,"CQ K1ABC FN42");
    std::vector<float> pcm(2*legacy::sample_rate);
    for(std::size_t n=0;n<samples.size();++n) {
        const auto phase=float(2*std::numbers::pi*1512.5*n/legacy::sample_rate);
        pcm.push_back(.35f*std::imag(samples[n]*std::polar(1.f,phase)));
    }
    pcm.resize(pcm.size()+3*legacy::sample_rate);
    std::uint32_t caller=0;
    legacy::FtxBrowser browser(false,[&](legacy::Config c,std::string_view,std::int64_t,bool,
                                       std::optional<legacy::FtxCalibration> fit){
        if(c.mode==mode&&fit)caller=fit->satellite_caller;
    });
    browser.calibration_enabled(true);
    browser.push(pcm);
    check(caller&&caller==legacy::ftx_caller_hash("K1ABC"),"calibrated sender disagrees with satellite detector");
    SatelliteClockEvidence evidence;
    const auto d=burst(caller,0,440,ft4);
    add(evidence,d);
    add(evidence,burst(2,1,440));
    evidence.observe_legacy(ft4,caller,d.utc,10.,range,d.utc+10.);
    check(!evidence.proposal(epoch+60.),"same transmission across modems added a second vote");
    const auto third=burst(3,2,440,ft4);
    evidence.observe_legacy(ft4,3,third.utc,10.,range,third.utc+10.);
    check(evidence.proposal(epoch+60.)==440,"independent Legacy measurement was lost");
}
void clear_buffered_bursts() {
    for(bool ft4:{true,false}) {
        SatelliteClockEvidence evidence;
        const double cut=epoch+32.;
        evidence.reset(cut);
        for(int slot=0;slot<3;++slot) {
            const auto d=burst(slot+1,slot,-1200,ft4);
            // The last burst starts shortly before the cut and ends after it.
            evidence.observe(d,range,cut+20.);
            evidence.observe_legacy(ft4,slot+4,d.utc,10.,range,cut+20.);
        }
        check(!evidence.has_observations()&&evidence.observation_utc(cut+20.)==cut+20.,
              "historical or overlapping bursts reinstated a discarded correction");
        for(int slot=3;slot<6;++slot)add(evidence,burst(slot+1,slot,600,ft4));
        check(evidence.proposal(epoch+100.)==600,"fresh phase blocked after Clear received");
    }
}
void slot_ambiguity() {
    for(int sign:{-1,1}) {
        SatelliteClockEvidence evidence;
        evidence.adjusted(epoch);
        // 27 hours without signals at 50 ppm. Nearest-slot voting
        // would accept an opposite-sign 2640 ms correction.
        constexpr int slots=27*3600/15;
        for(int i=0;i<4;++i)add(evidence,burst(i+1,slots+i,sign*4860));
        check(!evidence.proposal(epoch+27*3600+90.),"lost FT4 slot count produced a reversed step");
        for(int i=0;i<4;++i)add(evidence,burst(i+1,slots+i,sign*4050,false));
        check(evidence.proposal(epoch+27*3600+90.)==sign*4050,"FT8 did not restore an unambiguous phase");
        // Three days without a reference can lose an entire FT8 slot too.
        evidence.adjusted(epoch);
        constexpr int gap=3*86400/15;
        for(int i=0;i<4;++i)add(evidence,burst(i+1,gap+i,sign*12960,false));
        check(!evidence.has_observations(),"multi-day FT8 alias reversed a clock correction");
    }
}

void returning_callers() {
    // Two callers per pass from alternating sites cannot form a single
    // three-way fix. Repeated measurements one orbit apart constrain the
    // rate. Deliberately vary the absolute phase of each caller.
    constexpr int interval=97*60/15;
    const auto run=[&](int outliers,bool split,bool anonymous){
        SatelliteClockEvidence evidence;
        for(int pass=0;pass<4;++pass)for(int n=0;n<2;++n) {
            const int sender=2*(pass%2)+n;
            const int phase=800+pass*245+sender*8;
            const bool jump=pass>=2&&sender<outliers;
            const auto caller=anonymous?2*pass+n+1:sender+1;
            add(evidence,burst(caller,pass*interval+n,phase+(jump?680:0),pass<2));
            if(split)add(evidence,burst(caller+10,pass*interval+n,phase-1450,pass<2));
        }
        const auto result=evidence.proposal(epoch+4*97*60.);
        check(!evidence.proposal(epoch+11*3600.),"expired cross-pass timing was extrapolated");
        return result;
    };
    const auto fit=run(0,false,false);
    check(fit&&std::abs(*fit-1792)<=4,"staggered FT4 and FT8 observations lost clock rate");
    const auto one_bad=run(1,false,false);
    check(one_bad&&std::abs(*one_bad-1796)<=4,"one changed transmitter skewed the repeated-caller fit");
    check(!run(2,false,false),"two returning callers established a clock rate");
    check(!run(0,true,false),"agreeing drift hid two contradictory phase populations");
    check(!run(0,false,true),"different callers' offsets were mistaken for oscillator drift");
    SatelliteClockEvidence busy;
    for(int pass=0;pass<4;++pass)for(int i=0;i<12;++i) {
        const unsigned caller=1+2*(pass%2)+i%2;
        add(busy,burst(caller,pass*interval+i,800+pass*245+int(std::lround(i*.63))));
    }
    const auto projected=busy.proposal(epoch+4*97*60.);
    check(projected&&std::abs(*projected-1780)<4,
          "repeated CQs on one pass displaced the previous orbit's timing baseline");
}

void buffered_step() {
    SatelliteClockEvidence evidence;
    evidence.adjusted(epoch,-4000);
    // A pre-step FT4 could have started on the ahead clock. Its fitted
    // timestamp is later than the new UTC even though it is old evidence.
    add(evidence,burst(1,0,-1500));
    check(!evidence.has_observations(),"pre-step burst reused after a backward clock step");
    add(evidence,burst(1,1,-1500));
    check(evidence.has_observations(),"post-step burst was blocked");
}
void holdover() {
    for(int sign:{-1,1}) {
        SatelliteClockEvidence evidence;
        // Four stations every hour, with an independent 40 ppm clock.
        // FT8 disambiguates the first observation close to the FT4 wrap.
        for(int pass=0;pass<4;++pass)for(int i=0;i<4;++i)
            add(evidence,burst(i+1,pass*240+i,sign*(3800+144*pass+i),false));
        const double last=epoch+3*3600.+75.;
        const auto initial=evidence.proposal(last);
        check(initial&&std::abs(*initial-sign*4234)<=5,"lost the pre-gap FT8 phase");
        for(int hours:{1,4,7}) {
            const auto now=last+hours*3600.;
            const auto phase=evidence.receive_ms(now);
            check(!evidence.proposal(now)&&phase&&std::abs(*phase-sign*(4234+144*hours))<=8,
                  "an FT outage dropped receive alignment or enabled an excessive system step");
        }
        check(!evidence.receive_ms(last+8*3600.),"stale drift persisted indefinitely");
        auto stepped=evidence;
        const auto corrected=last+.001*initial.value();
        stepped.adjusted(corrected,*initial);
        check(!stepped.proposal(corrected+3600.)&&
              std::abs(stepped.receive_ms(corrected+3600.).value_or(0)-sign*144)<=3,
              "a completed adjustment reused phase or discarded the confirmed oscillator rate");
        stepped.reset(corrected+3600.);
        check(!stepped.receive_ms(corrected+7200.)&&!stepped.has_observations(),
              "Clear received retained the post-adjustment projection");
        // A second credible population vetoes the fresh solution AND
        // any fallback to the previously successful timing fit.
        for(int i=0;i<4;++i)add(evidence,burst(i+10,3*240+5+i,sign*1500,false));
        check(!evidence.receive_ms(last+120.)&&!evidence.receive_ms(last+6*3600.),
              "receive holdover bypassed conflicting callers");
    }
    SatelliteClockEvidence unstable;
    for(int pass=0;pass<4;++pass)for(int i=0;i<4;++i)
        add(unstable,burst(i+1,pass*240+i,1200+310*pass));
    check(!unstable.receive_ms(epoch+8*3600.),"an implausible oscillator rate enabled holdover");
}

void terrestrial_broadcasts() {
    SatelliteClockEvidence evidence;
    const auto at=[&](unsigned source,unsigned hz,int ms,double host) {
        const double fix=epoch+host+.001*ms;
        evidence.observe_broadcast(source,hz,ms,fix,epoch+host+.1);
    };
    at(SatelliteClockEvidence::wwvb,60000,1500,10.);
    check(!evidence.proposal(epoch+11.)&&!evidence.receive_ms(epoch+11.),
          "a single terrestrial transmitter supplied a clock fix");
    at(SatelliteClockEvidence::msf,60000,1520,11.);
    check(evidence.proposal(epoch+12.)==1510&&evidence.receive_ms(epoch+12.)==1510,
          "independent full-UTC broadcasts did not form a correction");

    SatelliteClockEvidence outlier;
    const auto add=[&](SatelliteClockEvidence& e,unsigned source,int ms,double host) {
        e.observe_broadcast(source,source==3?77500:60000,ms,
                            epoch+host+.001*ms,epoch+host+.1);
    };
    add(outlier,2,1100,10.);add(outlier,4,1120,11.);add(outlier,3,-2200,12.);
    check(outlier.proposal(epoch+13.)==1110,
          "one bad terrestrial source defeated two agreeing full-UTC sources");
    SatelliteClockEvidence conflict;
    add(conflict,2,1000,10.);add(conflict,4,-1000,11.);
    check(!conflict.proposal(epoch+12.),"conflicting sources produced a guessed clock step");

    SatelliteClockEvidence drifted;
    const auto drift_at= [&] (unsigned source,unsigned hz,int ms,double host) {
        drifted.observe_broadcast(source,hz,ms,epoch+host+.001*ms,epoch+host+.1);
    };
    drift_at(SatelliteClockEvidence::wwvb,60000,900,0.);
    drift_at(SatelliteClockEvidence::wwvb,60000,915,300.);
    drift_at(SatelliteClockEvidence::wwvb,60000,930,600.);
    drift_at(SatelliteClockEvidence::msf,60000,905,0.);
    drift_at(SatelliteClockEvidence::msf,60000,920,300.);
    drift_at(SatelliteClockEvidence::msf,60000,935,600.);
    check(drifted.proposal(epoch+600.+3*3600.)==1473,
          "measured plausible oscillator drift did not bridge a three-hour inter-pass gap");
    check(!drifted.proposal(epoch+600.+7*3600.),
          "stale terrestrial evidence authorized a clock adjustment");
    drifted.reset(epoch+600.+3*3600.);
    check(!drifted.has_broadcast()&&!drifted.proposal(epoch+600.+3*3600.+1.),
          "Clear received retained terrestrial clock evidence");
    drifted.observe_broadcast(SatelliteClockEvidence::wwvb,60000,900,
                              epoch+600.+3*3600.+.9,epoch+600.+3*3600.+2.);
    check(!drifted.has_broadcast(),"a buffered pre-clear broadcast restored stale clock evidence");
    drift_at(SatelliteClockEvidence::wwvb,60000,900,600.+3*3600.+3.);
    check(drifted.has_broadcast(),"fresh broadcast evidence was blocked after Clear received");

    SatelliteClockEvidence invalid;
    invalid.observe_broadcast(255,60000,500,epoch+.5,epoch+.1);
    invalid.observe_broadcast(SatelliteClockEvidence::wwvb,10000000,500,epoch+.5,epoch+.1);
    invalid.observe_broadcast(SatelliteClockEvidence::wwvb,60000,500,epoch+2.,epoch+.1);
    invalid.observe_broadcast(SatelliteClockEvidence::wwvb,60000,500,epoch+.5,epoch+91.);
    check(!invalid.has_broadcast(),"invalid source, frequency or stale UTC callback was retained");

    SatelliteClockEvidence implausible_rate;
    for(int i=0;i<3;++i) {
        add(implausible_rate,2,1000+i*60,i*600.);
        add(implausible_rate,4,1010+i*60,i*600.);
    }
    check(!implausible_rate.proposal(epoch+1200.+3*3600.),
          "an implausible broadcast-derived oscillator rate was extrapolated");

    SatelliteClockEvidence one_station_many_bands;
    one_station_many_bands.observe_broadcast(SatelliteClockEvidence::wwv_wwvh,2500000,1000,
                                             epoch+11.,epoch+10.1);
    one_station_many_bands.observe_broadcast(SatelliteClockEvidence::wwv_wwvh,10000000,1000,
                                             epoch+12.,epoch+11.1);
    check(!one_station_many_bands.proposal(epoch+13.),
          "multiple bands from one transmitter were counted as independent sources");
    one_station_many_bands.observe_broadcast(SatelliteClockEvidence::wwv_wwvh,2500000,-1500,
                                             epoch+18.5,epoch+20.1);
    add(one_station_many_bands,2,-1500,21.);
    check(!one_station_many_bands.proposal(epoch+22.),
          "the lower of two disagreeing WWV bands broke an independent source tie");

    // A 25 ppm drift observed over two hours, then one erroneous calendar
    // edge. Only an unchallenged second service may corroborate RX. A
    // single disputed service cannot authorize a system adjustment.
    SatelliteClockEvidence rolling;
    for(int i=0;i<=6;++i)for(unsigned source:{2u,4u})
        add(rolling,source,1200+i*30,i*1200.);
    auto disputed=rolling;
    add(disputed,2,2060,8400.);
    add(disputed,2,2060,8400.); // duplicate, not a second contradiction
    check(!disputed.proposal(epoch+8400.)&&disputed.receive_ms(epoch+8400.)==1410,
          "one bad calendar was trusted for the OS or dropped corroborated RX timing");
    auto split=disputed;
    add(split,4,2060,8400.);
    check(!split.receive_ms(epoch+8400.)&&!split.proposal(epoch+8400.),
          "two disputed services corroborated each other's old estimate");
    auto repeated=disputed;
    add(repeated,2,2090,9600.);
    check(!repeated.receive_ms(epoch+9600.)&&!repeated.proposal(epoch+9600.),
          "persistent disagreement was mistaken for a single bad edge");
    add(repeated,2,1470,10800.);
    check(repeated.receive_ms(epoch+12000.)==1500,
          "a rejected calendar replaced the fit and made RX flap at the single-fix timeout");
    add(disputed,2,1440,9600.);
    check(disputed.proposal(epoch+12000.)==1500,
          "one bad edge permanently contaminated the measured oscillator rate");

    const auto after=epoch+7200.+1.380;
    rolling.adjusted(after,1380);
    check(!rolling.has_broadcast()&&!rolling.proposal(after+7200.)&&
          rolling.receive_ms(after+7200.)==180,
          "a completed calendar step reused OS votes or lost the qualified RX rate");
    check(!rolling.receive_ms(after+8*3600.),"calendar rate survived its holdover limit");
    add(rolling,2,830,14401.38);
    check(rolling.receive_ms(after+7200.)==180&&!rolling.proposal(after+7200.),
          "a corrupt first calendar after adjustment displaced calibrated RX");
    add(rolling,4,825,14402.38);
    check(!rolling.receive_ms(after+7201.),"two contrary calendars did not revoke RX holdover");

    SatelliteClockEvidence vlf_only;
    vlf_only.observe_vlf_tick(1,23000,120,epoch+10.);
    vlf_only.observe_vlf_tick(1,23000,120,epoch+11.);
    check(!vlf_only.proposal(epoch+12.),"VLF carrier ticks invented a whole-second UTC source");
    SatelliteClockEvidence vlf;
    vlf.observe_broadcast(SatelliteClockEvidence::wwvb,60000,1515,
                          epoch+11.515,epoch+11.6);
    vlf.observe_broadcast(SatelliteClockEvidence::msf,60000,1515,
                          epoch+12.515,epoch+12.6);
    // Both ticks describe a -480 ms fractional correction. The nearby
    // whole-second branch remains selected by the WWVB/MSF full UTC quorum.
    vlf.observe_vlf_tick(1,23000,-480,epoch+12.6);
    vlf.observe_vlf_tick(1,23000,-480,epoch+43.6);
    check(vlf.proposal(epoch+44.)==1520,
          "VLF phase refinement failed to preserve the established UTC second");
    vlf.reset(epoch+44.);
    check(!vlf.proposal(epoch+45.),"Clear received retained VLF or broadcast phase");

    SatelliteClockEvidence separated_ticks;
    separated_ticks.observe_broadcast(SatelliteClockEvidence::wwvb,60000,1515,
                                      epoch+11.515,epoch+11.6);
    separated_ticks.observe_broadcast(SatelliteClockEvidence::msf,60000,1515,
                                      epoch+12.515,epoch+12.6);
    separated_ticks.observe_vlf_tick(1,23000,-480,epoch+12.6);
    separated_ticks.observe_vlf_tick(1,25000,-480,epoch+13.6);
    check(separated_ticks.proposal(epoch+14.)==1515,
          "phase samples from different VLF carrier frequencies were combined");

    SatelliteClockEvidence boundary_tick;
    boundary_tick.observe_broadcast(SatelliteClockEvidence::wwvb,60000,4319,
                                    epoch+14.319,epoch+14.4);
    boundary_tick.observe_broadcast(SatelliteClockEvidence::msf,60000,4319,
                                    epoch+15.319,epoch+15.4);
    boundary_tick.observe_vlf_tick(2,23000,500,epoch+15.4);
    boundary_tick.observe_vlf_tick(2,23000,500,epoch+16.4);
    check(boundary_tick.proposal(epoch+17.)==4319,
          "fractional VLF phase changed the whole-second branch or exceeded the daily bound");
}
}

int main() try {
    consensus();boundaries();clear_buffered_bursts();slot_ambiguity();returning_callers();buffered_step();holdover();
    terrestrial_broadcasts();
    calibrated_caller(true);calibrated_caller(false);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
