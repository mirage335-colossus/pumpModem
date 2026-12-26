#include "satellite_clock_evidence.hpp"
#include "datapump/receive_tuning.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/session.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::gui {
namespace {
// The notice itself lasts three hours. A single isolated pass needs
// enough headroom to remain eligible when the operator's wait ends.
constexpr double lifetime=6*3600.,fresh=4*3600.;
constexpr int spread_ms=200;
// 50 ppm over a day. A 7.5 s FT4 phase closer than this allowance
// to either adjacent slot cannot resolve the sign of an adjustment.
constexpr int maximum_ms=4320;
constexpr double drift=.050; // 50 ppm in ms/s
constexpr double rate_band=.006; // 6 ppm accepted returning-caller dispersion
constexpr double coast_limit=8*3600.;
constexpr double broadcast_lifetime=6*3600.;
constexpr double broadcast_fresh=4*3600.;
constexpr int broadcast_spread_ms=200;
bool sane(double utc) {return utc>0&&utc<253402300800.;}
bool broadcast_frequency(unsigned source,unsigned hz) {
    switch(source) {
    case SatelliteClockEvidence::wwv_wwvh:
        return hz==2500000||hz==5000000||hz==10000000||hz==15000000||hz==20000000||hz==25000000;
    case SatelliteClockEvidence::wwvb: return hz==60000;
    case SatelliteClockEvidence::dcf77: return hz==77500;
    case SatelliteClockEvidence::msf: return hz==60000;
    case SatelliteClockEvidence::jjy: return hz==40000||hz==60000;
    case SatelliteClockEvidence::mikes: return hz==25000000;
    case SatelliteClockEvidence::bpc: return hz==68500;
    case SatelliteClockEvidence::als162: return hz==162000;
    case SatelliteClockEvidence::rbu_rtz: return hz==66667||hz==50000;
    case SatelliteClockEvidence::pcsk225: return hz==225000;
    default: return false;
    }
}
}

void SatelliteClockEvidence::observe(const satellite::Detection& d,double range_km,double utc) {
    using satellite::Detection;
    const bool ft4=d.kind==Detection::ft4;
    if((!ft4&&d.kind!=Detection::ft8)||!d.track)return;
    const auto& fit=*d.track;
    // Only whole, data-aided bursts with a usable fit on both halves.
    // snr_db is deliberately NaN for FT and is not the track quality.
    if(!(fit.duration_s>=(ft4?3.5:9.)&&fit.duration_s<=(ft4?5.04:12.64))||
       !(fit.uncertainty_hz_s>0&&fit.uncertainty_hz_s<=(ft4?.4:.15))||
       !(fit.coherent_snr_db>=6.&&fit.coherent_snr_db<=100.)||
       !(std::abs(fit.drift_hz_s)<=250.))return;
    record(ft4,fit.caller,d.utc,range_km,utc);
}

void SatelliteClockEvidence::observe_legacy(bool ft4,std::uint32_t caller,double midpoint_utc,
        double timing_error_samples,double range_km,double utc) {
    // A failed Legacy waveform fit gives a full-symbol uncertainty.
    // Exclude this coarse decoder-grid timing from unattended changes.
    if(!(timing_error_samples>0&&timing_error_samples<=(ft4?192.:400.)))return;
    record(ft4,caller,midpoint_utc,range_km,utc);
}

void SatelliteClockEvidence::observe_broadcast(unsigned source,unsigned frequency_hz,int ms,
        double fix_utc,double host_now) {
    if(source<wwv_wwvh||source>pcsk225||!broadcast_frequency(source,frequency_hz)||
       !sane(fix_utc)||!sane(host_now)||ms< -maximum_ms||ms>maximum_ms)return;

    // The full UTC decoded by a broadcast and the scanner's integer offset
    // must describe the same observation. The residual is decoder/dispatch
    // age; reject stale callbacks and inconsistent numeric inputs early.
    const double observed_host=fix_utc-.001*ms;
    const double callback_age=host_now-observed_host;
    // A dated LF code may refer to the start of the preceding minute.
    if(callback_age<-.250||callback_age>90.||observed_host<=discard_through_)return;

    auto station=std::ranges::find(broadcast_,source,&BroadcastStation::source);
    if(station==broadcast_.end()) {
        station=std::ranges::find(broadcast_,0u,&BroadcastStation::source);
        if(station==broadcast_.end())station=std::ranges::min_element(broadcast_,{},[](const auto& s){
            double latest=0;for(const auto& f:s.frequencies) {
                for(const auto& p:f.recent)latest=std::max(latest,p.host);
                for(const auto& p:f.anchors)latest=std::max(latest,p.host);
            }
            return latest;
        });
        *station={};station->source=source;
    }
    auto series=std::ranges::find(station->frequencies,frequency_hz,&BroadcastSeries::frequency_hz);
    if(series==station->frequencies.end()) {
        series=std::ranges::find(station->frequencies,0u,&BroadcastSeries::frequency_hz);
        if(series==station->frequencies.end())series=std::ranges::min_element(station->frequencies,{},[](const auto& f){
            double latest=0;for(const auto& p:f.recent)latest=std::max(latest,p.host);
            for(const auto& p:f.anchors)latest=std::max(latest,p.host);return latest;
        });
        *series={};series->frequency_hz=frequency_hz;
    }
    // Keep one point per observation second, bounded to four numeric samples
    // per band. Repeated decodes of a cached frame cannot manufacture votes.
    if(std::ranges::any_of(series->recent,[&](const auto& p){
        return p.host&&std::abs(p.host-observed_host)<.5;
    }))return;
    const auto latest_recent=std::max_element(series->recent.begin(),series->recent.end(),
                                               [](auto a,auto b){return a.host<b.host;})->host;
    if(latest_recent&&observed_host<=latest_recent)return;
    // One corrupt calendar edge would contaminate many slope pairs for
    // hours. Suspend the band's OS vote immediately, but let a second
    // service corroborate its *previous* RX estimate without refreshing
    // that estimate. A distinct, second contradiction revokes it entirely.
    if(series->disputed&&observed_host-series->disputed<.5)return;
    const auto& prior=series->fit;
    const bool against_fit=prior.span&&observed_host-prior.host<=broadcast_fresh&&
        std::abs(ms-prior.ms-prior.rate*(observed_host-prior.host))>broadcast_spread_ms;
    const bool against_coast=!prior.span&&coast_.utc&&observed_host-coast_.newest<=coast_limit&&
        std::abs(ms-coast_.ms-coast_rate_*(observed_host-coast_.utc))>broadcast_spread_ms;
    if(against_fit||against_coast) {
        // The first calendar after an OS step can itself be corrupt. It
        // cannot confirm a step or restart a vote. Two contradicting
        // calendars, even on different services, end receive holdover.
        for(const auto& s:broadcast_)for(const auto& b:s.frequencies)
            if(b.disputed&&observed_host-b.disputed<=broadcast_fresh)coast_={};
        if(!series->disputed) {
            series->disputed=observed_host;
            return;
        }
        if(against_fit) {
            // Freeze the last good history, wholly ineligible for RX and
            // OS use. An outlier must not become the sole new rate anchor
            // and cycle RX on and off at the ten-minute single-fix limit.
            series->quarantined=true;
            series->disputed=observed_host;
            return;
        }
        *series={};series->frequency_hz=frequency_hz;
    }
    if(series->quarantined&&observed_host-prior.host>broadcast_fresh) {
        *series={};series->frequency_hz=frequency_hz;
    }
    series->quarantined=false;
    series->disputed=0;
    if(coast_.utc&&std::abs(ms-coast_.ms-coast_rate_*(observed_host-coast_.utc))>100.)
        coast_={};
    *std::ranges::min_element(series->recent,{},&BroadcastSample::host)={observed_host,ms};
    const auto latest_anchor=std::max_element(series->anchors.begin(),series->anchors.end(),
                                               [](auto a,auto b){return a.host<b.host;})->host;
    if(!latest_anchor||observed_host-latest_anchor>=600.)
        *std::ranges::min_element(series->anchors,{},&BroadcastSample::host)={observed_host,ms};
    fit_broadcast(*series,{observed_host,ms});
}

void SatelliteClockEvidence::fit_broadcast(BroadcastSeries& band,BroadcastSample latest) {
    band.fit={latest.host,double(latest.ms)};
    std::array<BroadcastSample,28> samples{};
    unsigned count=0;
    const auto collect=[&](const auto& group) {
        for(const auto& p:group)if(p.host>0&&latest.host-p.host<=broadcast_lifetime)
            samples[count++]=p;
    };
    collect(band.recent);
    collect(band.anchors);
    std::sort(samples.begin(),samples.begin()+count,[](auto a,auto b){return a.host<b.host;});
    // The two histories may contain the exact same admitted sample.
    const auto end=std::unique(samples.begin(),samples.begin()+count,[](auto a,auto b){
        return a.host==b.host;
    });
    count=unsigned(end-samples.begin());
    if(count<3)return;

    // Arrival jitter of 20 ms over 600 s looks like 33 ppm. Prefer the
    // longer baselines once they exist, retaining short visits for phase.
    const double baseline=std::max(600.,(latest.host-samples[0].host)/3.);
    std::array<double,378> rates{};
    unsigned nr=0;
    for(unsigned i=0;i<count;++i)for(unsigned j=i+1;j<count;++j) {
        const double dt=samples[j].host-samples[i].host;
        if(dt>=baseline)rates[nr++]=(samples[j].ms-samples[i].ms)/dt;
    }
    if(!nr)return;
    const auto median=[](auto& a,unsigned n) {
        std::sort(a.begin(),a.begin()+n);
        return (a[(n-1)/2]+a[n/2])*.5;
    };
    const double measured=median(rates,nr);
    // As for returning FT callers, allow 5 ppm of measurement scatter at
    // the model boundary. Never project faster than the 50 ppm ceiling.
    if(std::abs(measured)>drift+.005)return;
    const double rate=std::clamp(measured,-drift,drift);
    const auto stable=std::count_if(rates.begin(),rates.begin()+nr,[&](double x){
        return std::abs(x-rate)<=.020;
    });
    if(stable*3<2*nr)return;
    std::array<double,28> projected{};
    for(unsigned i=0;i<count;++i)
        projected[i]=samples[i].ms+rate*(latest.host-samples[i].host);
    const double phase=median(projected,count);
    const auto support=std::count_if(projected.begin(),projected.begin()+count,[&](double x){
        return std::abs(x-phase)<=broadcast_spread_ms/2;
    });
    if(support<3||support*3<2*count||std::abs(latest.ms-phase)>broadcast_spread_ms/2)return;
    band.fit={latest.host,phase,rate,latest.host-samples[0].host};
}

void SatelliteClockEvidence::observe_vlf_tick(unsigned converter_id,unsigned frequency_hz,
        int phase_ms,double host_now) {
    // The converter selector is explicit and maps to the two supported
    // local-oscillator plans. This numeric path never accepts an epoch.
    constexpr std::array<unsigned,5> carriers{20500,23000,25000,25100,25500};
    if((converter_id!=1&&converter_id!=2)||std::ranges::find(carriers,frequency_hz)==carriers.end()||
       phase_ms< -500||phase_ms>500||!sane(host_now)||host_now<=discard_through_)return;
    if(std::ranges::any_of(vlf_ticks_,[&](const auto& p){
        return p.converter==converter_id&&p.frequency_hz==frequency_hz&&
               p.host&&std::abs(p.host-host_now)<.5;
    }))return;
    auto replace=std::ranges::min_element(vlf_ticks_,{},&VlfTick::host);
    *replace={converter_id,frequency_hz,host_now,phase_ms};
}

void SatelliteClockEvidence::record(bool ft4,std::uint32_t caller,double midpoint_utc,
        double range_km,double utc) {
    if(!caller||!sane(utc)||!sane(midpoint_utc)||midpoint_utc>utc||utc-midpoint_utc>90.||
       !(range_km>=100.&&range_km<=45000.))return;
    const auto mode=ft4?legacy::Mode::ft4:legacy::Mode::ft8;
    const auto period=legacy::FtSlot::period(mode).count();
    // The detector timestamps the fitted waveform midpoint, including
    // FT4's leading ramp. Approximate both radio legs by the local range.
    // Uplink geometry, buffering and transmitter clock error are unknown.
    const double half_ms=legacy::ftx_waveform_samples(mode)/16.;
    // Historical decodes can arrive after Clear received. Require the
    // entire received burst to have started after the operator's cut.
    if(midpoint_utc-half_ms*.001<=discard_through_)return;
    const auto middle_ms=legacy::FtSlot::offset(mode).count()+half_ms;
    const double boundary=midpoint_utc*1000.-middle_ms-2000.*range_km/299792.458;
    auto slot=std::llround(boundary/period)*period;
    if(ft4||anchor_.utc) {
        // Caller diversity cannot disambiguate a whole slot shared by
        // every sender. Start conservatively. Once anchored, allow a
        // crossing only if exactly one branch fits elapsed clock drift.
        if(!anchor_.utc) {
            if(std::abs(slot-boundary)>3000.)return;
        } else {
            const double tolerance=spread_ms+drift*std::abs(midpoint_utc-anchor_.utc);
            const auto near=std::llround((boundary+anchor_.ms)/period)*period;
            const double distance=std::abs(near-boundary-anchor_.ms);
            if(period-distance<=tolerance)return;
            if(distance<=tolerance)slot=near;
            else if(ft4&&std::abs(slot-boundary)>3000.)return;
            // A contrary, unambiguous small vote still counts against
            // consensus. Dropping such votes would conceal disagreement.
        }
    }
    const double correction=slot-boundary;
    if(std::abs(correction)>maximum_ms)return;
    const int ms=static_cast<int>(std::lround(correction));

    auto sender=std::ranges::find(senders_,caller,&Sender::caller);
    if(sender==senders_.end()) {
        sender=std::ranges::min_element(senders_,{},&Sender::latest);
        *sender={};
        sender->caller=caller;
    }
    if(sender->disputed_until>utc)return;
    for(const auto& sample:sender->samples)if(sample.utc&&sample.slot==slot) {
        // Duplicate FFT banks and intensive replay cannot add votes. A
        // conflicting duplicate must not win merely by arriving first.
        if(std::abs(sample.ms-ms)>spread_ms) {
            sender->disputed_until=utc+lifetime;
            sender->samples={};
            coast_={};
        }
        return;
    }
    auto replace=std::ranges::min_element(sender->samples,{},&Sample::utc);
    if(midpoint_utc<=replace->utc)return;
    // Do not let five CQs on one visit erase all leverage from an
    // earlier orbit. Prefer the older of two nearby samples over a
    // solitary pass, independent of the correction's sign and value.
    if(replace->utc&&utc-replace->utc<=lifetime) {
        double gap=600.;
        for(auto i=sender->samples.begin();i!=sender->samples.end();++i) {
            if(i->utc>=midpoint_utc)continue;
            for(const auto& j:sender->samples)
                if(j.utc>i->utc&&j.utc-i->utc<gap) {
                    replace=i;
                    gap=j.utc-i->utc;
                }
        }
    }
    *replace={midpoint_utc,slot,ms};
    sender->latest=std::max(sender->latest,midpoint_utc);
    track(utc,*replace);
    update_coast(utc,*replace);
}

bool SatelliteClockEvidence::has_observations() const {
    return coast_.utc||has_broadcast()||std::ranges::any_of(senders_,[](const Sender& sender){return sender.caller!=0;});
}

bool SatelliteClockEvidence::has_broadcast() const {
    for(const auto& station:broadcast_)if(station.source)
        for(const auto& band:station.frequencies)if(band.frequency_hz&&
           (std::ranges::any_of(band.recent,[](const auto& p){return p.host!=0;})||
            std::ranges::any_of(band.anchors,[](const auto& p){return p.host!=0;})))return true;
    return false;
}

void SatelliteClockEvidence::adjusted(double utc,int step_ms) {
    // A delayed burst can still carry the original system timestamp.
    // On a backward step the old clock was ahead of the new one.
    const double before=utc-.001*step_ms;
    auto coast=coast_;
    auto rate=coast_rate_;
    // The OS step retires *all* UTC votes. A corroborated oscillator rate
    // can still date RX while the next two calendars are being acquired.
    // Require two services with independent hour-long fits, close to the
    // accepted step, with at most 6 ppm disagreement across all of them.
    if(step_ms&&sane(utc)&&has_broadcast()) {
        double low=drift,high=-drift,oldest=before,sum=0;
        unsigned sources=0;
        for(const auto& station:broadcast_) {
            BroadcastFit best{};
            for(const auto& band:station.frequencies) {
                const auto& fit=band.fit;
                if(!band.disputed&&fit.span>=3600.&&fit.host>best.host&&fit.host<=before&&
                   before-fit.host<=broadcast_fresh&&
                   std::abs(fit.ms+fit.rate*(before-fit.host)-step_ms)<=100.)best=fit;
            }
            if(!best.host)continue;
            low=std::min(low,best.rate);high=std::max(high,best.rate);
            oldest=std::min(oldest,best.host);
            sum+=best.rate;++sources;
        }
        if(sources>=2&&high-low<=rate_band) {
            coast={before,step_ms,oldest,100};
            rate=sum/sources;
        }
    }
    reset(utc+.001*std::max(0.,-double(step_ms)));
    if(sane(utc))anchor_={utc,0};
    // No old votes may support another change. A completed adjustment
    // cancels phase, not oscillator drift. Retain the previous observation
    // date as the expiry origin. Never extend it by stepping the clock.
    if(step_ms&&coast.utc&&sane(utc)&&before>=coast.utc&&before-coast.newest<=fresh&&
       std::abs(coast.ms+rate*(before-coast.utc)-step_ms)<=100.) {
        coast_={utc,0,coast.newest+.001*step_ms,coast.spread};
        coast_rate_=rate;
    }
}

void SatelliteClockEvidence::track_returning_callers(double utc,const Sample& latest) {
    // Sparse passes can see only one or two transmitters each. Differences
    // within a caller cancel fixed transmitter latency. Each returning
    // caller gets one median rate regardless of its transmission count.
    if(latest.utc<=anchor_.utc)return;
    std::array<double,std::tuple_size_v<decltype(senders_)>> votes{};
    unsigned n=0;
    for(const auto& sender:senders_) {
        if(!sender.caller||sender.disputed_until>utc)continue;
        constexpr auto size=std::tuple_size_v<decltype(sender.samples)>;
        std::array<double,size*(size-1)/2> pairs{};
        unsigned count=0;
        for(const auto& a:sender.samples) {
            if(!a.utc||utc-a.utc>lifetime)continue;
            for(const auto& b:sender.samples)if(b.utc<=utc&&b.utc-a.utc>=3600.) {
                pairs[count++]=(b.ms-a.ms)/(b.utc-a.utc);
                for(auto j=count-1;j&&pairs[j]<pairs[j-1];--j)std::swap(pairs[j],pairs[j-1]);
            }
        }
        if(!count)continue;
        votes[n++]=(pairs[(count-1)/2]+pairs[count/2])/2.;
    }
    if(n<3)return;
    std::sort(votes.begin(),votes.begin()+n);
    const double median=(votes[(n-1)/2]+votes[n/2])/2.;
    if(std::abs(median)>drift+.005)return;
    const double rate=std::clamp(median,-drift,drift);
    const auto agree=std::count_if(votes.begin(),votes.begin()+n,[&](double v){
        return std::abs(v-rate)<=rate_band;
    });
    if(agree<3||agree*3<2*n)return;
    // A plausible slope alone cannot supply the time. Require the normal
    // caller and slot quorum after projection, including this new burst.
    const auto fit=consensus(utc,lifetime,rate,false);
    if(!fit)return;
    const int ms=fit->ms-int(std::lround(rate*(utc-latest.utc)));
    if(std::abs(ms-latest.ms)>spread_ms/2||
       (anchor_.utc&&std::abs(ms-anchor_.ms)>spread_ms+drift*(latest.utc-anchor_.utc)))return;
    anchor_={latest.utc,ms};
    slope_=rate;
    repeated_rate_=true;
}

void SatelliteClockEvidence::track(double utc,const Sample& latest) {
    // At 50 ppm a ten-minute group moves at most 30 ms. Fit only
    // non-overlapping groups, with at least an hour of leverage.
    auto sample=consensus(utc,600.,0.,false);
    if(!sample) {
        if(!slope_||repeated_rate_||utc-anchor_.utc>fresh)track_returning_callers(utc,latest);
        return;
    }
    if(sample->utc<=anchor_.utc)return;
    if(anchor_.utc&&std::abs(sample->ms-anchor_.ms)>spread_ms+drift*(sample->utc-anchor_.utc))return;
    anchor_=*sample;
    if(history_.back().utc&&sample->utc-history_.back().utc<1800.)return;
    std::shift_left(history_.begin(),history_.end(),1);
    history_.back()=*sample;
    slope_=0.;
    repeated_rate_=false;
    constexpr auto capacity=std::tuple_size_v<decltype(history_)>;
    std::array<double,capacity*(capacity-1)/2> slopes{};
    std::size_t count=0;
    for(const auto& p:history_) {
        if(!p.utc||sample->utc-p.utc>lifetime)continue;
        for(const auto& q:history_)if(q.utc-p.utc>=1800.)
            slopes[count++]=(q.ms-p.ms)/(q.utc-p.utc);
    }
    if(count<3) {
        // A single busy pass does not yet establish an independent rate.
        // Keep using qualified cross-pass differences during that handoff.
        track_returning_callers(utc,latest);
        return;
    }
    std::sort(slopes.begin(),slopes.begin()+count);
    const double rate=(slopes[(count-1)/2]+slopes[count/2])/2.;
    if(std::abs(rate)>drift+.005)return;
    // At least two thirds of the intervals must agree with the fit
    // at the latest pass. One timing jump is not a drift measurement.
    unsigned points=0,agree=0;
    for(const auto& p:history_)if(p.utc&&sample->utc-p.utc<=lifetime) {
        ++points;
        if(std::abs(p.ms+rate*(sample->utc-p.utc)-sample->ms)<=100.)++agree;
    }
    if(agree>=3&&agree*3>=points*2)slope_=std::clamp(rate,-drift,drift);
}

std::optional<SatelliteClockEvidence::Point> SatelliteClockEvidence::consensus(
        double utc,double age,double slope,bool deadband) const {
    if(!sane(utc))return {};
    struct Vote {int ms;const Sender* sender;};
    std::array<Vote,32> votes{};
    unsigned n=0;
    const auto valid=[&](const Sample& s){return s.utc>0&&s.utc<=utc&&utc-s.utc<=age;};
    const auto phase=[&](const Sample& s){return s.ms+int(std::lround(slope*(utc-s.utc)));};
    for(const auto& sender:senders_) {
        if(!sender.caller||sender.disputed_until>utc)continue;
        std::array<int,5> phases{};
        unsigned count=0;
        for(const auto& s:sender.samples)if(valid(s)) {
            phases[count++]=phase(s);
            for(auto j=count-1;j&&phases[j]<phases[j-1];--j)std::swap(phases[j],phases[j-1]);
        }
        if(!count)continue;
        // Require a majority of this caller's own slots to agree. Two
        // separated values must not create a fictitious midpoint vote.
        const int median=(phases[count/2]+phases[(count-1)/2])/2;
        if(std::count_if(phases.begin(),phases.begin()+count,[&](int v){
            return std::abs(v-median)<=spread_ms/2;
        })*2<=count)continue;
        votes[n++]={median,&sender};
    }
    if(n<3)return {};
    std::sort(votes.begin(),votes.begin()+n,[](Vote a,Vote b){return a.ms<b.ms;});
    // As for Legacy FT review, keep only the shared core when several
    // compact clusters tie. Never choose between two separate credible
    // populations even when one has more callers.
    unsigned best=0,low=0,high=0;
    std::optional<int> first_high;
    for(unsigned i=0;i<n;++i) {
        unsigned j=i+1;
        while(j<n&&votes[j].ms-votes[i].ms<=spread_ms)++j;
        if(j-i>=3) {
            if(first_high&&votes[i].ms-*first_high>spread_ms)return {};
            if(!first_high)first_high=votes[j-1].ms;
        }
        if(j-i>best) {best=j-i;low=i;high=j;}
        else if(j-i==best) {low=std::max(low,i);high=std::min(high,j);}
    }
    if(high<low+3||(high-low)*2<=n)return {};
    int sum=0;
    for(unsigned i=low;i<high;++i)sum+=votes[i].ms;
    const auto correction=static_cast<int>(std::lround(double(sum)/(high-low)));
    // A small apparent offset may be nothing more than receive buffering,
    // propagation asymmetry or the sender's own timing. Require the entire
    // cluster to be on one side of this engineering deadband.
    const bool outside=votes[low].ms>100||votes[high-1].ms< -100;
    if(deadband&&!outside)return {};
    std::optional<std::int64_t> first;
    bool diverse=false,recent=false;
    double sum_utc=0,newest=0;
    unsigned samples=0;
    for(unsigned i=low;i<high;++i)for(const auto& s:votes[i].sender->samples) {
        if(!valid(s)||std::abs(phase(s)-votes[i].ms)>spread_ms/2||std::abs(phase(s)-correction)>spread_ms)continue;
        if(first&&*first!=s.slot)diverse=true;
        first=s.slot;
        sum_utc+=s.utc;++samples;
        newest=std::max(newest,s.utc);
        recent|=utc-s.utc<=fresh;
    }
    if(!diverse||!recent)return {};
    return Point{sum_utc/samples,correction,newest,votes[high-1].ms-votes[low].ms,outside};
}

std::optional<SatelliteClockEvidence::Point> SatelliteClockEvidence::broadcast_consensus(
        double utc,double age,bool deadband) const {
    if(!sane(utc)||!(age>0))return {};
    struct Vote {int ms=0;double newest=0;bool supported=false;};
    std::array<Vote,10> source_votes{};
    unsigned sources=0;
    for(const auto& station:broadcast_) {
        if(!station.source)continue;
        std::array<Vote,8> band_votes{};
        unsigned bands=0;
        for(const auto& band:station.frequencies) {
            const auto& fit=band.fit;
            if(band.quarantined||!fit.host||utc<fit.host||utc-fit.host>age||
               (deadband&&band.disputed)||(!fit.span&&utc-fit.host>600.))continue;
            const double projected=fit.ms+fit.rate*(utc-fit.host);
            band_votes[bands++]={int(std::lround(projected)),fit.host,!band.disputed};
        }
        if(!bands)continue;
        // Eight band slots is an intentionally tiny fixed bound. Keep this
        // insertion sort explicit; std::sort's implementation emits an
        // overflow warning for this partial small-array range on some builds.
        for(unsigned i=1;i<bands;++i) {
            const auto value=band_votes[i];
            unsigned j=i;
            while(j&&value.ms<band_votes[j-1].ms){band_votes[j]=band_votes[j-1];--j;}
            band_votes[j]=value;
        }
        // Two disagreeing WWV outlets must not break a tie by whichever
        // signed correction happens to sort first, or refresh an old fit.
        const int median=int(std::lround(.5*(band_votes[(bands-1)/2].ms+band_votes[bands/2].ms)));
        unsigned support=0;
        bool confirmed=false;
        double latest=0;
        for(unsigned i=0;i<bands;++i)if(std::abs(band_votes[i].ms-median)<=broadcast_spread_ms/2) {
            latest=std::max(latest,band_votes[i].newest);
            confirmed|=band_votes[i].supported;
            ++support;
        }
        if(support*2>bands)source_votes[sources++]={median,latest,confirmed};
    }
    if(sources<2)return {};
    std::sort(source_votes.begin(),source_votes.begin()+sources,[](auto a,auto b){return a.ms<b.ms;});
    unsigned best=0,low=0,high=0;
    for(unsigned i=0;i<sources;++i) {
        unsigned j=i+1;
        while(j<sources&&source_votes[j].ms-source_votes[i].ms<=broadcast_spread_ms)++j;
        if(j-i>best){best=j-i;low=i;high=j;}
        else if(j-i==best){low=std::max(low,i);high=std::min(high,j);}
    }
    if(high<low+2||(high-low)*2<=sources||
       std::none_of(source_votes.begin()+low,source_votes.begin()+high,[](auto v){return v.supported;}))return {};
    int sum=0;
    double newest=0;
    for(unsigned i=low;i<high;++i){sum+=source_votes[i].ms;newest=std::max(newest,source_votes[i].newest);}
    int correction=int(std::lround(double(sum)/(high-low)));
    const bool outside=source_votes[low].ms>100||source_votes[high-1].ms< -100;
    if(std::abs(correction)>maximum_ms||(deadband&&!outside))return {};
    // VLF carrier ticks can refine only the fractional phase of a full UTC
    // consensus. Require two recent ticks from one explicit converter/freq
    // group and keep the nearest whole-second branch fixed.
    std::array<int,32> refined{};
    unsigned nr=0;
    const int whole=int(std::lround(double(correction)/1000.))*1000;
    for(unsigned i=0;i<vlf_ticks_.size();++i) {
        const auto& first=vlf_ticks_[i];
        if(!first.converter||std::ranges::any_of(vlf_ticks_.begin(),vlf_ticks_.begin()+i,[&](const auto& p){
            return p.converter==first.converter&&p.frequency_hz==first.frequency_hz;
        }))continue;
        std::array<int,32> phases{};
        unsigned count=0;
        for(const auto& tick:vlf_ticks_)if(tick.converter==first.converter&&
           tick.frequency_hz==first.frequency_hz&&tick.host>0&&tick.host<=utc&&utc-tick.host<=65.) {
            phases[count++]=tick.phase_ms;
        }
        if(count<2)continue;
        std::sort(phases.begin(),phases.begin()+count);
        const int phase=(phases[(count-1)/2]+phases[count/2])/2;
        const int candidate=whole+phase;
        if(std::abs(candidate-correction)<=200&&std::abs(candidate)<=maximum_ms&&
           std::llround(double(candidate)/1000.)==std::llround(double(whole)/1000.))
            refined[nr++]=candidate;
    }
    if(nr) {
        std::sort(refined.begin(),refined.begin()+nr);
        const int candidate=refined[(nr-1)/2];
        if(std::abs(candidate)<=maximum_ms&&
           std::llround(double(candidate)/1000.)==std::llround(double(whole)/1000.))correction=candidate;
    }
    return Point{newest,correction,newest,
                 source_votes[high-1].ms-source_votes[low].ms,outside};
}

void SatelliteClockEvidence::update_coast(double utc,const Sample& sample) {
    // Only a corroborated rate and a tight, recently supported phase
    // may bridge a gap. A new outlier cannot renew the old estimate.
    if(slope_&&utc>=anchor_.utc&&utc-anchor_.utc<=fresh) {
        const auto fit=consensus(utc,lifetime,slope_,false);
        if(fit&&fit->spread<=100&&std::abs(fit->ms)<=maximum_ms&&
           std::abs(sample.ms+slope_*(utc-sample.utc)-fit->ms)<=100.) {
            coast_={utc,fit->ms,fit->newest,fit->spread};
            coast_rate_=slope_;
            return;
        }
    }
    // Do not extrapolate through disagreement. In particular a second
    // population must not be bypassed when the vote becomes ambiguous.
    if(coast_.utc&&std::abs(sample.ms-coast_.ms-coast_rate_*(sample.utc-coast_.utc))>100.)
        coast_={};
}

std::optional<int> SatelliteClockEvidence::receive_ms(double utc) const {
    if(!sane(utc))return {};
    if(auto fit=broadcast_consensus(utc,broadcast_fresh,false)) {
        if(std::abs(fit->ms)<=100||std::abs(fit->ms)>audio::max_capture_correction_ms)return {};
        return fit->ms;
    }
    const bool recent=anchor_.utc<=utc&&utc-anchor_.utc<=fresh;
    if(recent||!slope_) {
        if(auto fit=consensus(utc,lifetime,recent?slope_:0.,false)) {
            if(std::abs(fit->ms)>audio::max_capture_correction_ms)return {};
            if(!fit->outside_deadband)return {};
            return fit->ms;
        }
    }
    // Eight hours at the admitted rate dispersion adds up to 173 ms.
    // Stop sooner if the observed scatter consumes the 250 ms budget.
    if(!coast_.utc||utc<coast_.utc||utc-coast_.newest>coast_limit||
       coast_.spread+rate_band*(utc-coast_.newest)>250.)return {};
    const double ms=coast_.ms+coast_rate_*(utc-coast_.utc);
    if(std::abs(ms)<=100||std::abs(ms)>audio::max_capture_correction_ms)return {};
    return int(std::lround(ms));
}

std::optional<int> SatelliteClockEvidence::proposal(double utc) const {
    if(auto fit=broadcast_consensus(utc,broadcast_fresh,true))return fit->ms;
    const double rate=anchor_.utc<=utc&&utc-anchor_.utc<=fresh?slope_:0.;
    const auto fit=consensus(utc,lifetime,rate,true);
    if(!fit)return {};
    if(std::abs(fit->ms)<=maximum_ms)return fit->ms;
    // All actual votes passed the hard bound in record(). With a slow
    // 50 ppm clock the previous receipt becomes 24 h old 4.32 s late.
    // Allow a bounded step when only extrapolation (incl. rounding) has
    // just crossed the edge. Require a recent, independent, in-range
    // quorum close to the limit. Never clip an out-of-range measurement.
    if(!rate)return {};
    // Staggered sparse passes may never supply three transmitters within
    // 15 minutes. Require a tight repeated-caller fit and recent support
    // on the measured side of the limit. At most 20 ms of extrapolation
    // uncertainty may straddle the edge. Never extend the step itself.
    const double uncertainty=std::min(20.,.5*fit->spread+rate_band*(utc-fit->utc)+1.);
    if(repeated_rate_&&fit->spread<=50&&utc-fit->newest<=2*3600.&&
       std::abs(fit->ms)<=maximum_ms+uncertainty&&
       std::abs(fit->ms-rate*(utc-fit->utc))<=maximum_ms)
        return std::clamp(fit->ms,-maximum_ms,maximum_ms);
    if(std::abs(fit->ms)>maximum_ms+5)return {};
    const auto recent=consensus(utc,900.,0.,true);
    if(!recent||std::abs(fit->ms-recent->ms)>50)return {};
    return std::clamp(fit->ms,-maximum_ms,maximum_ms);
}

} // namespace datapump::gui
