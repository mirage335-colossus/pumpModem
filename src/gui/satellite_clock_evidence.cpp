#include "satellite_clock_evidence.hpp"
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
bool sane(double utc) {return utc>0&&utc<253402300800.;}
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

void SatelliteClockEvidence::record(bool ft4,std::uint32_t caller,double midpoint_utc,
        double range_km,double utc) {
    if(!caller||!sane(utc)||!sane(midpoint_utc)||midpoint_utc>utc||utc-midpoint_utc>90.||
       !(range_km>=100.&&range_km<=45000.))return;
    const auto mode=ft4?legacy::Mode::ft4:legacy::Mode::ft8;
    const auto period=legacy::FtSlot::period(mode).count();
    // The detector timestamps the fitted waveform midpoint, including
    // FT4's leading ramp. Approximate both radio legs by the local range.
    // Uplink geometry, buffering and transmitter clock error are unknown.
    const auto middle_ms=legacy::FtSlot::offset(mode).count()+legacy::ftx_waveform_samples(mode)/16.;
    const double boundary=midpoint_utc*1000.-middle_ms-2000.*range_km/299792.458;
    const auto slot=std::llround(boundary/period)*period;
    const double correction=slot-boundary;
    if(std::abs(correction)>(ft4?3000:maximum_ms))return;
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
        }
        return;
    }
    auto oldest=std::ranges::min_element(sender->samples,{},&Sample::utc);
    if(midpoint_utc<=oldest->utc)return;
    *oldest={midpoint_utc,slot,ms};
    sender->latest=std::max(sender->latest,midpoint_utc);
}

std::optional<int> SatelliteClockEvidence::proposal(double utc) const {
    if(!sane(utc))return {};
    struct Vote {int ms;const Sender* sender;};
    std::array<Vote,32> votes{};
    unsigned n=0;
    const auto valid=[&](const Sample& s){return s.utc>0&&s.utc<=utc&&utc-s.utc<=lifetime;};
    for(const auto& sender:senders_) {
        if(!sender.caller||sender.disputed_until>utc)continue;
        std::array<int,5> phases{};
        unsigned count=0;
        for(const auto& s:sender.samples)if(valid(s)) {
            phases[count++]=s.ms;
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
    if(votes[low].ms<=100&&votes[high-1].ms>=-100)return {};
    std::optional<std::int64_t> first;
    bool diverse=false,recent=false;
    for(unsigned i=low;i<high;++i)for(const auto& s:votes[i].sender->samples) {
        if(!valid(s)||std::abs(s.ms-votes[i].ms)>spread_ms/2||std::abs(s.ms-correction)>spread_ms)continue;
        if(first&&*first!=s.slot)diverse=true;
        first=s.slot;
        recent|=utc-s.utc<=fresh;
    }
    if(!diverse||!recent)return {};
    return correction;
}

} // namespace datapump::gui
