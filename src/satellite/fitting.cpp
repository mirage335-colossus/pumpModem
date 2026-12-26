#include "datapump/satellite/fitting.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::satellite::fitting {
namespace {
using satellite::Orbit;
using satellite::Site;
constexpr double pi=std::numbers::pi,rad=pi/180.,turn=2*pi,day=86400.;
constexpr double mu=398600.8,earth=6378.135,light=299792.458,j2=.001082616;
constexpr double low=11.5,high=16.35;
constexpr unsigned max_arcs=maximum_arcs,points=9;
// Blind fits sample nine points per arc. Refinement can retain all
// sixteen observations from each of two bands on four training passes.
constexpr unsigned max_readings=std::max(max_arcs*points,4u*2u*16u);
using Params=std::array<double,6>; // mean latitude, rev/day, i, node, e cos w, e sin w
constexpr Params scales{1.,.005,2.,3.,.004,.004};
struct Seed {double score;Params q;};
double wrap(double x) {return x-360.*std::floor(x/360.);}
double radius(double motion) {return std::cbrt(mu/std::pow(motion*turn/day,2));}
// A finite-difference trial may cross the anchor when close to it.
// Keep a full step for conditioning, but turn inward at either hard limit.
// The step is at most 5% of the reference, well inside the 40% envelope
// whenever it crosses the anchor. The fitted update itself is never clipped.
constexpr double published_drag_step(double current,double reference) {
    const double step=std::min(1.e-5,.05*reference);
    return current+step>.001||(current>=reference&&current-step>Orbit::max_observed_bstar)
        ? -step : step;
}
static_assert(published_drag_step(.000995,.001)<0.);
static_assert(published_drag_step(.000205,.000201)>0.);
static_assert(published_drag_step(.00031,.0004)>0.&&published_drag_step(.00049,.0004)<0.);

struct Anchor {double utc,longitude,speed;};
struct Projected {
    double angle,range,rate;
};

// Project the rotating site onto a trial orbital plane. Estimate the
// argument of latitude at the observed range rate on the visible branch.
// This spherical, near-circular approximation is only a seed generator.
Projected project(Anchor s,double cos_lat,double sin_lat,double ci,double si,
                  double node,double node_rate,double axis,double speed) {
    const auto l=s.longitude-node;
    const double x=cos_lat*std::cos(l),y=cos_lat*std::sin(l);
    const double a=x,b=y*ci+sin_lat*si,da=-y*(7.292115e-5-node_rate),db=x*ci*(7.292115e-5-node_rate);
    const double r=std::hypot(a,b);
    if(r<.67)return {0,1.e6,0};
    const double h=std::sqrt(std::max(1.,axis*axis+earth*earth-2*axis*earth*r));
    const double relative=speed-(a*db-b*da)/(r*r);
    const double v0=-axis*earth*(a*da+b*db)/(r*h);
    const double gradient=axis*earth*r*relative/h;
    const double delta=std::clamp((s.speed-v0)/gradient,-.3,.3);
    return {std::atan2(b,a)+delta,h,gradient};
}

// The first and last near-center observations enumerate integer revolution
// alternatives. Test intermediate arcs, including Earth rotation and secular
// nodal motion, before the expensive full SGP4 refinements. The seed plane
// spans both directions and every azimuth at the first station.
std::vector<Seed> seeds(Site site,BandsHz refs,std::span<const Arc> arcs,std::stop_token stop) {
    std::vector<Anchor> centers;
    for(const auto& arc:arcs) {
        const auto ref=refs[arc.front().band];
        const auto& p=*std::ranges::min_element(arc,{},[&](auto a){return std::abs(a.hz-ref);});
        centers.push_back({p.utc,Orbit::sidereal_rad(p.utc)+site.longitude_deg*rad,(ref-p.hz)*light/ref});
    }
    const auto first=centers.front(),last=centers.back();
    const double duration=last.utc-first.utc;
    const double lat=std::atan(.99330562*std::tan(site.latitude_deg*rad));
    const double cl=std::cos(lat),sl=std::sin(lat);
    std::vector<Seed> ranked;
    for(int bearing=0;bearing<360;bearing+=3) {
        if(stop.stop_requested())return {};
        const double east=std::sin(bearing*rad),north=std::cos(bearing*rad);
        for(int cross=-36;cross<=36;cross+=2) {
            // Plane normal = cos(cross) * (up X direction) + sin(cross) * up
            const double m=std::cos(cross*rad),p=std::sin(cross*rad);
            const double ci=m*east*cl+p*sl,si=std::sqrt(std::max(0.,1-ci*ci));
            if(si<.01)continue;
            const double node=first.longitude+std::atan2(-m*east*sl+p*cl,m*north);
            const double inc=std::acos(ci)/rad;
            for(int rev=int(low*duration/day)-1;rev<=int(high*duration/day)+1;++rev) {
                double rate=std::clamp(rev*day/duration,low,high)*turn/day;
                double axis=0,precession=0,phase=0,correction=0;
                bool outside=false;
                for(int step=0;step<3;++step) {
                    axis=std::cbrt(mu/(rate*rate));
                    const double k=.75*j2*std::pow(earth/axis,2)*rate;
                    precession=-2*k*ci;
                    correction=k*(5*ci*ci-1);
                    const auto a=project(first,cl,sl,ci,si,node,precession,axis,rate);
                    const auto b=project(last,cl,sl,ci,si,node+duration*precession,precession,axis,rate);
                    if(std::max(a.range,b.range)>std::sqrt(std::max(0.,axis*axis-earth*earth))+1200.) {
                        outside=true;break;
                    }
                    phase=a.angle;
                    rate=(turn*rev+std::remainder(b.angle-phase,turn))/duration;
                    if(rate<11.*turn/day||rate>17.*turn/day) {outside=true;break;}
                }
                const double motion=(rate-correction)*day/turn;
                if(outside||motion<low-.05||motion>high+.05)continue;
                double score=0;
                for(unsigned j=0;j<arcs.size();++j) {
                    const auto& s=centers[j];
                    const double dt=s.utc-first.utc;
                    const auto a=project(s,cl,sl,ci,si,node+dt*precession,precession,axis,rate);
                    const double offset=std::remainder(phase+dt*rate-a.angle,turn);
                    if(std::abs(offset)>.30||a.range>std::sqrt(axis*axis-earth*earth)+800.) {outside=true;break;}
                    const auto& arc=arcs[j];
                    const double slope=(arc.front().hz-arc.back().hz)*light/refs[arc.front().band]/(arc.back().utc-arc.front().utc);
                    const double scale=std::max(.004,slope);
                    score+=std::pow(offset/.03,2)+std::pow(std::log(a.rate*rate/scale)/.40,2);
                }
                if(!outside&&std::isfinite(score))
                    ranked.push_back({score,{phase/rad,motion,inc,node/rad,.0001,.0001}});
            }
        }
    }
    std::ranges::sort(ranked,{},&Seed::score);
    std::vector<Seed> result;
    for(const auto& candidate:ranked) {
        const auto& q=candidate.q;
        if(std::ranges::any_of(result,[&](const Seed& s){
            return std::abs(q[1]-s.q[1])<std::min(.04,.35*day/duration)&&std::abs(q[2]-s.q[2])<3.5&&
                std::abs(std::remainder(q[3]-s.q[3],360.))<5.&&
                std::abs(std::remainder(q[0]-s.q[0],360.))<4.;
        }))continue;
        result.push_back(candidate);
        if(result.size()==48)break;
    }
    return result;
}

struct Residual {
    std::array<double,max_readings+8> r{};
    unsigned n=0;
    BandsHz bias{};
    double cost=0,rms=0;
    bool visible=true;
    void push(double x) {r[n++]=x;cost+=x*x;}
};

struct Fit {
    int id;
    Site site;
    BandsHz refs;
    double epoch;
    unsigned mask=0;
    std::vector<Reading> data;
    const Params* prior=nullptr;
    double bstar=0.;
    bool transient=false;
    const Orbit* fixed_drag=nullptr;
    const Orbit* drag_anchor=nullptr;
    // Fixed before solving, derived from the duration of incomplete packet
    // visits. Empty for normal beacon, mixed-band and blind recovery fits.
    std::array<double,max_readings> weights{};
    double weight(unsigned i) const {return weights[i]>0.?weights[i]:1.;}
    Orbit orbit(const Params& q) const {
        const double w=std::atan2(q[5],q[4])/rad;
        const satellite::MeanElements elements{q[2],wrap(q[3]),std::hypot(q[4],q[5]),
            wrap(w),wrap(q[0]-w),q[1]};
        if(drag_anchor)return Orbit::from_published_drag(*drag_anchor,epoch,elements,bstar);
        return transient?Orbit::receive_curve(id,epoch,elements,bstar):
                         Orbit::from_observed_elements(id,epoch,elements,bstar,fixed_drag);
    }
    bool evaluate(const Params& q,Residual& out) const {
        if(!std::ranges::all_of(q,[](double x){return std::isfinite(x);})||
           q[1]<low||q[1]>high||q[2]<.01||q[2]>179.99||std::hypot(q[4],q[5])>.06||
           radius(q[1])*(1.-std::hypot(q[4],q[5]))<earth+130.)return false;
        try {
            auto o=orbit(q);
            std::array<double,max_readings> errors;
            BandsHz sum{};
            BandsHz count{};
            unsigned n=0;
            for(const auto& p:data) {
                const auto pos=o.at(p.utc,site);
                if(!pos||pos->elevation_deg<-16)return false;
                out.visible&=pos->elevation_deg>=-1.;
                const double reference=refs[p.band];
                const double error=p.hz-reference+pos->range_rate_km_s*reference/light;
                sum[p.band]+=weight(n)*error;
                count[p.band]+=weight(n);
                errors[n++]=error;
            }
            // Project out one offset per transponder. An unchecked
            // free offset on every short arc would hide cycle aliases.
            for(unsigned b=0;b<count.size();++b)
                if(count[b])out.bias[b]=sum[b]/count[b];
            for(unsigned i=0;i<n;++i)
                out.push(std::sqrt(weight(i))*(errors[i]-out.bias[data[i].band]));
            out.rms=std::sqrt(out.cost/(count[0]+count[1]));
            if(prior) {
                // In a short update preserve poorly observed elements near
                // their propagated values. No penalty on the phase or on a
                // known offset such as RS-44's displaced beacon.
                // Eccentricity and period are easily traded on short arcs.
                // A 1e-4 eccentricity excursion (around 0.7 km at LEO)
                // costs roughly one half-bin of the beacon detector. This
                // is soft regularization, not an assumed physical limit.
                constexpr Params widths{0.,.005,.1,.3,.000025,.000025};
                for(unsigned i=1;i<6;++i)out.push((q[i]-(*prior)[i])/widths[i]);
            } else {
                for(unsigned b=0;b<count.size();++b)
                    if(count[b])out.push(out.bias[b]*.1);
                out.push(500.*q[4]);out.push(500.*q[5]);
            }
            return std::isfinite(out.cost);
        } catch(const std::invalid_argument&) {return false;}
    }
};

// Dimensionless damped least squares. Normal equations have only six
// columns, including the two nonsingular eccentricity coordinates.
bool solve(double (&a)[6][7],Params& delta) {
    for(int i=0;i<6;++i) {
        int best=i;
        for(int j=i+1;j<6;++j)if(std::abs(a[j][i])>std::abs(a[best][i]))best=j;
        for(int j=i;j<=6;++j)std::swap(a[i][j],a[best][j]);
        const auto diagonal=a[i][i];
        if(!(std::abs(diagonal)>1.e-12))return false;
        for(int j=i;j<=6;++j)a[i][j]/=diagonal;
        for(int k=0;k<6;++k)if(k!=i) {
            const auto value=a[k][i];
            for(int j=i;j<=6;++j)a[k][j]-=value*a[i][j];
        }
    }
    for(int i=0;i<6;++i)delta[i]=a[i][6];
    return true;
}
std::optional<InitialOrbit> refine(const Fit& fit,Params q,std::stop_token stop) {
    Residual current;
    if(!fit.evaluate(q,current))return {};
    double damping=.01;
    for(int iteration=0;iteration<30&&!stop.stop_requested();++iteration) {
        std::array<Residual,6> side{};
        constexpr double h=1.e-4;
        for(int j=0;j<6;++j) {
            auto x=q;x[j]+=h*scales[j];
            if(!fit.evaluate(x,side[j]))return {};
        }
        double normal[6][7]{};
        for(unsigned i=0;i<current.n;++i) {
            Params row;
            for(int j=0;j<6;++j)row[j]=(side[j].r[i]-current.r[i])/h;
            for(int j=0;j<6;++j) {
                for(int k=0;k<6;++k)normal[j][k]+=row[j]*row[k];
                normal[j][6]-=row[j]*current.r[i];
            }
        }
        for(int j=0;j<6;++j)normal[j][j]+=damping*(normal[j][j]+1.);
        Params delta;
        if(!solve(normal,delta))return {};
        auto next=q;
        for(int j=0;j<6;++j)next[j]+=scales[j]*delta[j];
        Residual trial;
        if(fit.evaluate(next,trial)&&trial.cost<current.cost) {
            const double improvement=current.cost-trial.cost;
            current=trial;q=next;
            if(improvement<1.e-6*(1+current.cost))break;
            damping=std::max(1.e-8,damping*.25);
        } else if((damping*=10.)>1.e8)break;
    }
    if(stop.stop_requested()||!current.visible||current.rms>65.)return {};
    if(fit.prior) {
        for(unsigned b=0;b<fit.refs.size();++b)
            if((fit.mask&(1u<<b))&&!satellite::beacon_bias_in_window(fit.id,fit.refs[b],current.bias[b],1000.))
                return {};
    } else if(std::ranges::any_of(current.bias,[](double b){return std::abs(b)>600.;}))return {};
    return InitialOrbit{fit.orbit(q),current.bias,current.rms,fit.mask};
}

struct PassTracks {
    double first,last;
    std::array<Arc,2> bands;
};

std::optional<InitialOrbit> refresh_known(const Orbit& parent,Site site,BandsHz refs,unsigned bands,
        std::span<const Reading> samples,std::stop_token stop,const Orbit* seed,
        std::optional<ReceiveCurve>* receive,PublicationCheck confirmation,bool packets=false) {
    if(receive)receive->reset();
    if(parent.receive_only()||(seed&&seed->receive_only()))return {};
    if(stop.stop_requested()||samples.size()>96*bands||samples.size()<18||
       !(std::abs(site.latitude_deg)<=90)||!(std::abs(site.longitude_deg)<=180)||
       !(site.altitude_m>=-1000&&site.altitude_m<=10000)||parent.norad()>339999)return {};
    for(unsigned b=0;b<bands;++b)if(!(refs[b]>=1.e7&&refs[b]<=1.e9))return {};
    if(bands==2&&refs[0]==refs[1])return {};
    std::vector<PassTracks> arcs;
    std::array<unsigned,2> counts{};
    std::array<double,2> last_sample{};
    double previous=0;
    const double gap=std::max(1800.,.4*parent.period_seconds());
    for(const auto& p:samples) {
        if(p.band>=bands||++counts[p.band]>96||!(p.utc>=previous&&p.utc>last_sample[p.band]&&p.utc<7.e9)||
           !satellite::plausible_beacon_sample(parent.norad(),refs[p.band],p.hz))return {};
        if(arcs.empty()||p.utc-previous>gap)arcs.push_back({p.utc,p.utc,{}});
        arcs.back().last=last_sample[p.band]=previous=p.utc;
        arcs.back().bands[p.band].push_back(p);
    }
    // Merge the two rolling six-pass histories by physical pass, before
    // reserving holdouts. Never choose which passes to keep from residuals.
    if(arcs.size()>(packets?maximum_arcs:6*bands)||arcs.size()<5)return {};
    if(!packets&&arcs.size()>6)arcs.erase(arcs.begin(),arcs.end()-6);
    if(previous-arcs.front().first>arc_history_seconds)return {};
    const auto train=arcs.size()-2;
    unsigned pairs=0;
    for(std::size_t i=0;i<arcs.size();++i) {
        const auto& pass=arcs[i];
        if(pass.last-pass.first>2400.)return {};
        for(const auto& arc:pass.bands)if(!arc.empty()) {
            if(packets&&i<train&&arc.size()==2) {
                if(pass.last-pass.first<20.||pass.last-pass.first>90.||
                   arc.front().hz-arc.back().hz<80.)return {};
                ++pairs;
                continue;
            }
            if(packets&&arc.front().hz-arc.back().hz<80.)return {};
            if(arc.size()<3||arc.size()>16||arc.back().utc-arc.front().utc<15.||
               arc.front().hz-arc.back().hz<8.)return {};
        }
    }
    // At least one complete training pass and two separate pairs for
    // each missing pass. Never use two-point evidence as a validation.
    if(packets&&(!pairs||pairs>=train||train-pairs+pairs/2<3))return {};
    const double first=arcs.front().first,last=arcs[train-1].last;
    if(last-first<2*3600.)return {};
    const double epoch=(first+last)*.5;
    if(seed&&seed->norad()!=parent.norad())return {};
    const auto mean=(seed?*seed:parent).mean_elements_at(epoch);
    if(!mean||mean->revs_per_day<low||mean->revs_per_day>high)return {};
    const auto parameters=[](const satellite::MeanElements& m) {
        return Params{wrap(m.mean_anomaly_deg+m.perigee_deg),m.revs_per_day,m.inclination_deg,m.node_deg,
            m.eccentricity*std::cos(m.perigee_deg*rad),m.eccentricity*std::sin(m.perigee_deg*rad)};
    };
    const Params prior=parameters(*mean);
    Fit fit{parent.norad(),site,refs,epoch,(1u<<bands)-1,{},&prior};
    BandsHz parent_bias{};
    std::array<bool,2> parent_visible{true,true};
    bool can_confirm=confirmation!=PublicationCheck::none&&parent.published()&&parent.gp().bstar>=0.&&parent.gp().bstar<=.001;
    for(unsigned b=0;b<bands;++b) {
        double n=0.;
        unsigned visits=0;
        bool extended=false;
        for(std::size_t i=0;i<train;++i) {
            const auto& track=arcs[i].bands[b];
            if(track.empty())continue;
            ++visits;
            extended|=track.back().utc-track.front().utc>=40.&&track.front().hz-track.back().hz>=80.;
            // Paired bursts have less leverage than a confirmed arc.
            // Wide spacing improves slope resolution but cannot cross
            // half weight per observation, even at the longest baseline.
            const double weight=track.size()==2?
                std::clamp((track.back().utc-track.front().utc)/120.,.25,.5):1.;
            for(const auto& p:track) {
                n+=weight;
                if(fit.data.size()>=max_readings)return {};
                fit.weights[fit.data.size()]=weight;
                fit.data.push_back(p);
                auto pos=parent.at(p.utc,site);
                if(!pos||pos->elevation_deg< -1.)parent_visible[b]=false;
                else parent_bias[b]+=weight*(p.hz-refs[b]+refs[b]*pos->range_rate_km_s/light);
            }
        }
        // A single brief visit cannot calibrate an independent oscillator.
        // Neither can two halves of one pass serve as two later checks.
        if(n<(packets?12:6)||(visits<2&&!extended)||
           (arcs[train].bands[b].empty()&&arcs[train+1].bands[b].empty()))return {};
        parent_bias[b]/=n;
        can_confirm&=parent_visible[b]&&satellite::beacon_bias_in_window(parent.norad(),refs[b],parent_bias[b],500.);
    }
    if(fit.data.size()<12||fit.data.size()>max_readings)return {};

    // An old publication can still be excellent. A fixed intercept from
    // training must predict *every* arc, including two later passes with
    // appreciable Doppler motion. Do not reward a needless parameter fit.
    if(can_confirm) {
        double worst=0.;
        // Dense returns can show that the publication is still adequate
        // even when one arc lies above the half-bin refit veto. Require
        // six passes, and a precise independent check. Never change the
        // orbital elements on the basis of this extra evidence.
        bool repeated=confirmation==PublicationCheck::packet&&bands==1&&arcs.size()==6;
        bool precise_check=false;
        for(const auto& pass:arcs)for(const auto& arc:pass.bands)if(!arc.empty()) {
            if(arc.front().hz-arc.back().hz<80.) {worst=1.e9;break;}
            double error=0.;
            for(const auto& sample:arc) {
                const auto p=parent.at(sample.utc,site);
                if(!p||p->elevation_deg<0.) {error=1.e18;break;}
                const auto b=sample.band;
                const auto dh=sample.hz-refs[b]+refs[b]*p->range_rate_km_s/light-parent_bias[b];
                error+=dh*dh;
            }
            const auto rms=std::sqrt(error/arc.size());
            worst=std::max(worst,rms);
            const double span=arc.back().utc-arc.front().utc;
            repeated&=(arc.size()>=6&&span>=40.&&rms<10.)||
                (pass.first==arcs.back().first&&arc.size()>=3&&span>=70.&&rms<6.);
            if(pass.first>last&&rms<7.8125/2.)precise_check=true;
        }
        if(worst<7.8125/2.||(repeated&&precise_check&&worst<10.)) {
            auto checked=Orbit::from_observed_elements(parent.norad(),parent.epoch_utc(),
                parent.mean_elements(),parent.gp().bstar,&parent);
            return InitialOrbit{std::move(checked),parent_bias,worst,fit.mask,previous-last};
        }
    }

    // Select the training solution without looking at either later pass.
    // When the parent has lost phase, sweep it through one revolution at
    // the propagated plane. Limit the rate span to avoid whole-turn aliases.
    // Alternating references can require days of training even on a low
    // orbiter. A zero-drag prerequisite would reject such a trajectory
    // before the fixed published BSTAR could ever be tested. Freeze that
    // existing value up front when it exceeds the fitted-drag range.
    if(bands==2&&parent.gp().bstar>Orbit::max_observed_bstar&&parent.gp().bstar<=.001) {
        fit.fixed_drag=&parent;
        fit.bstar=parent.gp().bstar;
    }
    const double change=std::min(.05,.45*day/(last-first));
    auto best=refine(fit,prior,stop);
    // Widely spaced packet visits can span weeks before the fifth pass.
    // A zero-drag training fit can then fail before we even compare drag
    // models. Try the existing, fixed BSTAR before the broad phase sweep.
    // No later pass is consulted to choose the training hypothesis.
    if((!best||best->rms_hz>12.)&&!fit.fixed_drag&&
       last-first>(parent.gp().bstar>Orbit::max_observed_bstar?1.:2.)*day&&
       parent.gp().bstar>0.&&parent.gp().bstar<=.001) {
        auto inherited=fit;
        inherited.fixed_drag=&parent;
        inherited.bstar=parent.gp().bstar;
        auto trial=refine(inherited,prior,stop);
        if(trial&&trial->rms_hz<=12.) {
            fit=std::move(inherited);
            best=std::move(trial);
        }
    }
    if(!best||best->rms_hz>12.) {
        std::vector<Seed> starts;
        for(int phase=-60;phase<60;++phase) {
            if(stop.stop_requested())return {};
            for(int j=-4;j<=4;++j) {
                auto q=prior;
                q[0]+=phase*3.;q[1]+=change*j/4.;
                Residual r;
                if(fit.evaluate(q,r))starts.push_back({r.cost,q});
            }
        }
        std::ranges::sort(starts,{},&Seed::score);
        best.reset();
        for(std::size_t j=0;j<std::min<std::size_t>(8,starts.size());++j) {
            auto trial=refine(fit,starts[j].q,stop);
            if(!trial||trial->rms_hz>12.)continue;
            if(best) {
                const auto a=best->orbit.mean_elements(),b=trial->orbit.mean_elements();
                if(std::abs(a.revs_per_day-b.revs_per_day)>.001||
                   std::abs(std::remainder(a.node_deg-b.node_deg,360.))>.25||
                   std::abs(a.inclination_deg-b.inclination_deg)>.1)return {};
            }
            if(!best||trial->rms_hz<best->rms_hz)best=std::move(trial);
        }
    }
    if(!best||stop.stop_requested())return {};
    const auto plausible=[&](const InitialOrbit& candidate) {
        const auto found=candidate.orbit.mean_elements();
        return candidate.rms_hz<=12.&&std::abs(found.revs_per_day-prior[1])<=change&&
            std::abs(found.inclination_deg-prior[2])<=.3&&
            std::abs(std::remainder(found.node_deg-prior[3],360.))<=3.&&
            std::abs(found.eccentricity-mean->eccentricity)<=.01;
    };
    if(!plausible(*best))return {};
    if(packets) {
        // A low weight must not hide an unrelated pair. Reject the entire
        // attempt before opening either holdout, without cherry picking.
        for(std::size_t i=0;i<fit.data.size();++i)if(fit.weight(i)<1.) {
            const auto& p=fit.data[i];
            const auto pos=best->orbit.at(p.utc,site);
            if(!pos||pos->elevation_deg<0.||
               std::abs(p.hz-refs[0]+refs[0]*pos->range_rate_km_s/light-best->bias_hz[0])>12.)return {};
        }
    }
    // Drag needs curvature, not just a change in phase or mean motion.
    // Require four training passes over days, including an interior arc.
    // Estimate one bounded BSTAR by differentiating the training residuals
    // *after* reoptimizing the six elements and removing the carrier bias.
    // A signed effective term can also represent a short-lived change
    // in motion. Never interpret it as a physical negative drag or persist
    // it. Estimate it from training only, before opening either holdout.
    std::optional<InitialOrbit> fixed_comparison;
    enum class Drag { ordinary, published, receive };
    const auto fit_drag=[&](Drag mode) -> std::optional<InitialOrbit> {
        const bool transient=mode==Drag::receive, anchored=mode==Drag::published;
        if(packets||train<4||last-first<(transient?.25:anchored?1.:2.)*day||
           !std::ranges::any_of(fit.data,[&](const auto& p) {
               return std::abs(p.utc-epoch)<(transient?.45:.3)*(last-first);
           }))return {};
        Fit curve=fit;
        curve.transient=transient;
        auto q=parameters(best->orbit.mean_elements());
        if(anchored) {
            // Four well sampled arcs constrain curvature separately from
            // the clock and mean motion. Short packet pairs cannot vote.
            if(!parent.published()||bands!=1||curve.data.size()<18||!(parent.gp().bstar>Orbit::max_observed_bstar&&
               parent.gp().bstar<=.001))return {};
            for(std::size_t i=0;i<train;++i) {
                const auto& arc=arcs[i].bands[0];
                if(arc.size()<4||arc.back().utc-arc.front().utc<25.||
                   arc.front().hz-arc.back().hz<80.)return {};
            }
            curve.drag_anchor=&parent;
            curve.bstar=parent.gp().bstar;
            fixed_comparison=refine(curve,q,stop);
            if(!fixed_comparison)return {};
            q=parameters(fixed_comparison->orbit.mean_elements());
        }
        std::optional<InitialOrbit> result;
        for(unsigned iteration=0;iteration<(transient||anchored?3u:1u);++iteration) {
            Residual base,offset;
            if(!curve.evaluate(q,base))return {};
            const double previous=curve.bstar;
            const double step=anchored?published_drag_step(previous,parent.gp().bstar):5.e-5;
            curve.bstar+=step;
            auto trial=refine(curve,q,stop);
            if(!trial||!curve.evaluate(parameters(trial->orbit.mean_elements()),offset))return {};
            double slope=0.,norm=0.;
            for(std::size_t i=0;i<curve.data.size();++i) {
                const double delta=offset.r[i]-base.r[i];
                slope+=delta*base.r[i];
                norm+=delta*delta;
            }
            if(!(norm>1.e-6))return {};
            curve.bstar=previous-step*slope/norm;
            if(!anchored&&(transient?!(std::abs(curve.bstar)<=Orbit::max_receive_bstar):
                         !(curve.bstar>0.&&curve.bstar<=Orbit::max_observed_bstar)))return {};
            result=refine(curve,q,stop);
            if(!result||!plausible(*result))return {};
            if(std::abs(curve.bstar-previous)<1.e-6)break;
            q=parameters(result->orbit.mean_elements());
        }
        if(!result||result->rms_hz+.025>=.9*best->rms_hz)return {};
        if(anchored&&result->rms_hz+.025>=.9*fixed_comparison->rms_hz)return {};
        if(transient&&(std::abs(curve.bstar)<=Orbit::max_observed_bstar||
           result->rms_hz+.1>=.65*best->rms_hz))return {};
        return result;
    };
    auto drag=fit.fixed_drag?std::nullopt:fit_drag(Drag::ordinary);
    // A short arc cannot independently estimate drag. A fast-decaying
    // spacecraft can nevertheless need the published value even across
    // five consecutive passes. Freeze it before fitting the training arcs.
    // Retain this hypothesis only if both later passes also prefer it.
    if (!packets && !fit.fixed_drag && !drag && parent.gp().bstar>0. && parent.gp().bstar<=.001) {
        Fit inherited=fit;
        inherited.fixed_drag=&parent;
        inherited.bstar=parent.gp().bstar;
        auto candidate=refine(inherited,prior,stop);
        if (candidate&&plausible(*candidate)&&candidate->rms_hz+.025<.9*best->rms_hz)
            drag=std::move(candidate);
    }
    auto anchored=fit_drag(Drag::published);
    auto transient=receive&&!drag&&best->rms_hz>.5?fit_drag(Drag::receive):std::nullopt;
    if(stop.stop_requested())return {};
    // The two checks use the frozen training intercept and compare the
    // propagated parent on exactly the same observations. Poor geometry,
    // changing frequency bias or an already good parent can veto a change.
    bool base_ok=true;
    // Do not let a strong band average away a failed secondary holdout.
    for(std::size_t i=train;i<arcs.size();++i)for(unsigned b=0;b<bands;++b) {
        const auto& track=arcs[i].bands[b];
        if(track.empty())continue;
        const double ref=refs[b];
        const auto rms=[&](const Orbit& orbit,double bias) {
            double error=0;
            for(const auto& p:track) {
                const auto pos=orbit.at(p.utc,site);
                if(!pos||pos->elevation_deg< -1.)return 1.e9;
                const double delta=p.hz-ref+ref*pos->range_rate_km_s/light-bias;
                error+=delta*delta;
            }
            return std::sqrt(error/track.size());
        };
        const double original=parent_visible[b]?rms(parent,parent_bias[b]):1.e9;
        // A transmitter wandering by a few hertz can mimic an orbital
        // change, particularly at HF. Retain a publication already within
        // half a power-spectrum bin on either check. A rolling observed
        // orbit still needs its independent renewal checks.
        if(parent.published()&&original<7.8125/2.)return {};
        const double base=rms(best->orbit,best->bias_hz[b]);
        base_ok&=base<=15.&&base+1.<original;
        best->rms_hz=std::max(best->rms_hz,base);
        // Both later passes must also independently prefer the extra
        // parameter. Neither is used to choose a drag coefficient.
        if(anchored) {
            const double error=rms(anchored->orbit,anchored->bias_hz[b]);
            const double fixed=std::min(base,rms(fixed_comparison->orbit,fixed_comparison->bias_hz[b]));
            if(!(error<10.&&error+1.<original&&error+1.<.75*fixed))anchored.reset();
            else anchored->rms_hz=std::max(anchored->rms_hz,error);
        }
        if(drag) {
            const double error=rms(drag->orbit,drag->bias_hz[b]);
            if(!(error<=15.&&error+1.<original&&error+.5<.9*base))drag.reset();
            else drag->rms_hz=std::max(drag->rms_hz,error);
        }
        if(transient) {
            const double error=rms(transient->orbit,transient->bias_hz[b]);
            if(!(error<=15.&&error+1.<original&&error+1.<.75*base))transient.reset();
            else transient->rms_hz=std::max(transient->rms_hz,error);
        }
    }
    // Capture only the out-of-training span. An old parent epoch or a
    // long gap inside the training set provides no extra validation.
    for(auto* solution:{&best,&drag,&anchored})
        if(*solution)(*solution)->tested_span_seconds=previous-last;
    if(anchored&&(!drag||anchored->rms_hz<drag->rms_hz))return anchored;
    if(drag)return drag;
    if(!base_ok&&transient&&receive) {
        // Permit a long inter-pass gap only for exceptional matches and
        // never extrapolate farther than the observed training baseline.
        const double horizon=transient->rms_hz<3.?std::min(.75*day,last-first):
                                                  std::min(.25*day,.25*(last-first));
        receive->emplace(ReceiveCurve{transient->orbit,transient->bias_hz[0],previous,previous+horizon});
    }
    return base_ok?best:std::nullopt;
}

} // namespace

std::optional<InitialOrbit> refresh_orbit(const Orbit& parent,Site site,double ref,
        std::span<const std::pair<double,double>> samples,std::stop_token stop,const Orbit* seed,
        std::optional<ReceiveCurve>* receive,PublicationCheck confirmation) {
    if(receive)receive->reset();
    if(samples.size()>96)return {};
    std::array<Reading,96> data;
    for(std::size_t i=0;i<samples.size();++i)data[i]={samples[i].first,samples[i].second};
    return refresh_known(parent,site,{ref,0.},1,std::span(data).first(samples.size()),stop,
                         seed,receive,confirmation);
}

std::optional<InitialOrbit> refresh_packet_orbit(const Orbit& parent,Site site,double ref,
        std::span<const std::pair<double,double>> samples,const Orbit* seed) {
    if(samples.size()>96)return {};
    std::array<Reading,96> data;
    for(std::size_t i=0;i<samples.size();++i)data[i]={samples[i].first,samples[i].second};
    return refresh_known(parent,site,{ref,0.},1,std::span(data).first(samples.size()),{},
                         seed,nullptr,PublicationCheck::none,true);
}

std::optional<InitialOrbit> refresh_orbit_pair(const Orbit& parent,Site site,BandsHz refs,
        std::span<const Reading> samples,std::stop_token stop,const Orbit* seed,
        std::optional<ReceiveCurve>* receive,bool confirm_unchanged) {
    return refresh_known(parent,site,refs,2,samples,stop,seed,receive,
        confirm_unchanged?PublicationCheck::narrow:PublicationCheck::none);
}

std::vector<InitialOrbit> fit_initial(int norad,Site site,BandsHz refs,std::span<const Arc> arcs,std::stop_token stop) {
    if(arcs.size()<4||arcs.size()>max_arcs||!std::isfinite(site.altitude_m)||
       !std::isfinite(site.latitude_deg)||std::abs(site.latitude_deg)>90||
       !std::isfinite(site.longitude_deg)||std::abs(site.longitude_deg)>180)return {};
    Fit fit{norad,site,refs,0,0,{}};
    double previous=0;
    for(const auto& arc:arcs) {
        if(arc.size()<2||arc.size()>128||arc.front().utc<previous+1200.)return {};
        const auto b=arc.front().band;
        if(b>=refs.size()||!std::isfinite(refs[b])||refs[b]<1.e7||refs[b]>1.e9||
           arc.back().utc-arc.front().utc>2400.)return {};
        fit.mask|=1u<<b;
        const auto ref=refs[b];
        for(const auto& p:arc) {
            if(p.band!=b||!std::isfinite(p.utc)||p.utc<=previous||p.utc>7.e9||
               !std::isfinite(p.hz)||std::abs(p.hz-ref)>ref*35.e-6)return {};
            previous=p.utc;
        }
        const auto n=std::min<unsigned>(points,arc.size());
        for(unsigned i=0;i<n;++i)fit.data.push_back(arc[(arc.size()-1)*i/(n-1)]);
    }
    if(previous-fit.data.front().utc>arc_history_seconds||previous-fit.data.front().utc<6*3600.)return {};
    const double ref=refs[arcs.front().front().band];
    fit.epoch=std::ranges::min_element(arcs.front(),{},[&](Reading r){return std::abs(r.hz-ref);})->utc;
    std::vector<InitialOrbit> solutions;
    for(auto seed:seeds(site,refs,arcs,stop)) {
        if(stop.stop_requested())return {};
        if(auto candidate=refine(fit,seed.q,stop))solutions.push_back(*candidate);
    }
    std::ranges::sort(solutions,{},&InitialOrbit::rms_hz);
    return solutions;
}
}
