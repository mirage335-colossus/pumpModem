#include "tracker.hpp"
#include "datapump/satellite/catalog.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace datapump::gui::recovery_ui {
namespace {
using Hit=legacy::Ft4Evidence;
bool valid(const Hit& h) {
    return std::isfinite(h.utc)&&h.utc>=0&&std::isfinite(h.rf_hz)&&h.rf_hz>0&&h.rf_hz<=1e11&&
        std::isfinite(h.drift_hz_s)&&std::abs(h.drift_hz_s)<=5000&&
        h.symbols>=std::max(14u,h.data_symbols()/6)&&h.symbols<=h.data_symbols()&&
        h.observations&&h.observations<=12&&h.path_consistent;
}
bool standalone(const Hit& h) {
    // The erasure-aware path also verifies individual incomplete frames.
    return !h.message.empty()&&h.symbols>=h.checked_symbols()&&h.observations==1;
}
}

Tracker::Tracker():banks_(satellite::catalog().size()) {}
void Tracker::clear() {std::fill(banks_.begin(),banks_.end(),std::array<Bank,2>{});}

std::optional<Forecast> Tracker::Track::project(double when) const {
    const double age=when-utc;
    if(!bursts||!std::isfinite(age)||age<0||age>(bursts==1?45.:120.))return {};
    // Linear chirp over a short arc with a bounded curvature estimate.
    // The search allowance includes a tone bin, recent innovations, a
    // rate error and unresolved curvature. It isn't a confidence interval.
    const double error=21.+residual+age*((bursts==1?7.:2.)+
        (.08+std::abs(acceleration)*.25)*age);
    const double hz_next=hz+(rate+.5*acceleration*age)*age;
    if(error>1100||hz_next<=0||hz_next>1e11)return {};
    return Forecast{hz_next,rate+acceleration*age,error,bursts,validations};
}

double Tracker::Track::priority(double when) const {
    const auto forecast=project(when);
    if(!forecast)return -1;
    double weight=std::min(bursts,4u)+2.*std::min(validations,3u)+
        (decoded?2.:combined?1.:0.);
    if(bursts==1&&!decoded&&!combined) {
        // Recency alone promotes the last alias in a crowded visit.
        // Reward measured support without penalizing genuinely high drift.
        const double evidence=double(symbols)/std::max(1u,(ft8?58u:87u)/3);
        weight=std::min(1.5,.5*evidence*evidence);
    }
    return weight/(1.+forecast->error_hz/250.+(when-utc)/30.);
}

std::optional<Forecast> Tracker::predict(unsigned target,double utc) const {
    if(target>=banks_.size())return {};
    const Track* best=nullptr;
    double score=0;
    for(const auto& bank:banks_[target])for(const auto& tr:bank) {
        if(tr.bursts==1&&!tr.combined&&tr.symbols<std::max(14u,(tr.ft8?58u:87u)/3))continue;
        const double rank=tr.priority(utc);
        if(rank>score){best=&tr;score=rank;}
    }
    return best?best->project(utc):std::nullopt;
}

void Tracker::observe(unsigned target,std::span<const Hit> hits) {
    if(target>=banks_.size())return;
    // Single bounded batch of numeric measurements, never message bytes.
    std::array<const Hit*,64> order{};
    unsigned n=0;
    for(const auto& hit:hits.first(std::min(hits.size(),order.size())))
        if(valid(hit))order[n++]=&hit;
    std::sort(order.begin(),order.begin()+n,[](auto a,auto b){return a->utc<b->utc;});
    for(unsigned first=0;first<n;) {
        unsigned end=first+1;
        while(end<n&&order[end]->utc-order[first]->utc<
              std::min(order[first]->slot_seconds(),order[end]->slot_seconds())/2)++end;
        // Visit the strongest independent observations first. Two Costas
        // peaks from one waveform cannot corroborate one another.
        std::sort(order.begin()+first,order.begin()+end,[](auto a,auto b) {
            if(standalone(*a)!=standalone(*b))return standalone(*a);
            if(a->message.empty()!=b->message.empty())return b->message.empty();
            return a->symbols>b->symbols;
        });
        for(unsigned i=first;i<end;++i) {
            const auto& hit=*order[i];
            auto& bank=banks_[target][hit.ft8?1:0];
            const auto t=hit.utc;
            Track* best=nullptr;
            double cost=std::numeric_limits<double>::infinity(),second=cost;
            bool duplicate=false;
            for(auto& tr:bank) {
                if(!tr.bursts)continue;
                const double period=hit.slot_seconds();
                const double dt=t-tr.utc;
                if(std::abs(dt)<period/2&&std::abs(hit.rf_hz-tr.hz-tr.rate*dt)<24&&
                   std::abs(hit.drift_hz_s-tr.rate)<5) {
                    duplicate=true;break;
                }
                // Wrong Costas alignments can steal a track just before
                // its next slot. Require unverified hits to preserve the
                // observed slot phase, independent of the wall clock.
                if(dt<period/2||std::abs(std::remainder(dt,period))>(standalone(hit)?1.:.4))continue;
                const auto ahead=tr.project(t);
                if(!ahead)continue;
                const double df=std::abs(hit.rf_hz-ahead->tone0_hz);
                const double dr=std::abs(hit.drift_hz_s-ahead->drift_hz_s);
                // The ordinary decoder may lack a measured slope. Give
                // the second observation room to establish a secant.
                const bool unknown=tr.bursts==1&&tr.decoded&&tr.rate==0;
                const double band=unknown?std::max(800.,ahead->error_hz):ahead->error_hz;
                const bool slope=!(standalone(hit)&&hit.drift_hz_s==0)&&!unknown;
                const double rate_band=6.+1.5*dt;
                if(df>band||(slope&&dr>rate_band))continue;
                const double candidate=df/band+(slope?dr/rate_band:0.);
                if(candidate<cost) {second=cost;cost=candidate;best=&tr;}
                else second=std::min(second,candidate);
            }
            if(duplicate)continue;
            if(!best) {
                auto victim=std::find_if(bank.begin(),bank.end(),[](const auto& tr){return !tr.bursts;});
                if(victim==bank.end())victim=std::min_element(bank.begin(),bank.end(),[t](const auto& a,const auto& b) {
                    const auto rank=[t](const auto& tr) {
                        return tr.utc>t?std::numeric_limits<double>::infinity():tr.priority(t);
                    };
                    return rank(a)<rank(b);
                });
                // Do not let a delayed visit or a crowd of one-off peaks
                // overwrite fresher, better supported alternatives.
                Track seed;
                seed.utc=t;seed.hz=hit.rf_hz;seed.rate=hit.drift_hz_s;seed.bursts=1;
                seed.symbols=hit.symbols;seed.decoded=standalone(hit);
                seed.combined=hit.observations>1;seed.ft8=hit.ft8;
                if(!victim->bursts||(t>victim->utc&&seed.priority(t)>victim->priority(t)))*victim=seed;
                continue;
            }
            auto& tr=*best;
            const double dt=t-tr.utc;
            const auto ahead=*tr.project(t);
            const double error=std::abs(hit.rf_hz-ahead.tone0_hz);
            // Score the frozen prediction BEFORE fitting this slot. A
            // combined codeword depends on previous evidence and does
            // not count as a new independent confirmation.
            if(tr.bursts>=2&&standalone(hit)&&second>cost+.2&&
               error<=std::min(80.,ahead.error_hz)&&
               std::abs(std::remainder(dt,hit.slot_seconds()))<=.4)
                ++tr.validations;
            const double secant=(hit.rf_hz-tr.hz)/dt;
            const bool unknown=tr.bursts==1&&tr.decoded&&tr.rate==0;
            const bool measured=!(standalone(hit)&&hit.drift_hz_s==0);
            const double acceleration=unknown?0.:std::clamp(
                (measured?hit.drift_hz_s-tr.rate:2.*(secant-tr.rate))/dt,-2.,2.);
            const double rate=secant+.5*acceleration*dt;
            tr.rate=measured?.5*(hit.drift_hz_s+rate):rate;
            tr.acceleration=acceleration;
            tr.residual=unknown?21.:std::min(180.,.5*(tr.residual+error));
            tr.utc=t;tr.hz=hit.rf_hz;++tr.bursts;
            tr.decoded|=standalone(hit);tr.combined|=hit.observations>1;
        }
        first=end;
    }
}
}
