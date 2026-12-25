#include "initial.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::gui::recovery_ui {
namespace {
using satellite::Orbit;
using satellite::Site;
constexpr double pi=std::numbers::pi,rad=pi/180.,turn=2*pi,day=86400.;
constexpr double mu=398600.8,earth=6378.135,light=299792.458,j2=.001082616;
constexpr double low=11.5,high=16.35;
constexpr unsigned max_arcs=maximum_arcs,points=9;
using Params=std::array<double,6>; // mean latitude, rev/day, i, node, e cos w, e sin w
constexpr Params scales{1.,.005,2.,3.,.004,.004};
struct Seed {double score;Params q;};
double wrap(double x) {return x-360.*std::floor(x/360.);}
double radius(double motion) {return std::cbrt(mu/std::pow(motion*turn/day,2));}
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
    std::array<double,max_arcs*points+4> r{};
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
    Orbit orbit(const Params& q) const {
        const double w=std::atan2(q[5],q[4])/rad;
        return Orbit::from_mean_elements(id,epoch,q[2],wrap(q[3]),std::hypot(q[4],q[5]),wrap(w),wrap(q[0]-w),q[1]);
    }
    bool evaluate(const Params& q,Residual& out) const {
        if(!std::ranges::all_of(q,[](double x){return std::isfinite(x);})||
           q[1]<low||q[1]>high||q[2]<.01||q[2]>179.99||std::hypot(q[4],q[5])>.06||
           radius(q[1])*(1.-std::hypot(q[4],q[5]))<earth+130.)return false;
        try {
            auto o=orbit(q);
            std::array<double,max_arcs*points> errors;
            BandsHz sum{};
            std::array<unsigned,2> count{};
            unsigned n=0;
            for(const auto& p:data) {
                const auto pos=o.at(p.utc,site);
                if(!pos||pos->elevation_deg<-16)return false;
                out.visible&=pos->elevation_deg>=-1.;
                const double reference=refs[p.band];
                const double error=p.hz-reference+pos->range_rate_km_s*reference/light;
                sum[p.band]+=error;++count[p.band];errors[n++]=error;
            }
            // Project out one offset per transponder. An unchecked
            // free offset on every short arc would hide cycle aliases.
            for(unsigned b=0;b<count.size();++b)
                if(count[b])out.bias[b]=sum[b]/count[b];
            for(unsigned i=0;i<n;++i)out.push(errors[i]-out.bias[data[i].band]);
            out.rms=std::sqrt(out.cost/n);
            for(unsigned b=0;b<count.size();++b)
                if(count[b])out.push(out.bias[b]*.1);
            out.push(500.*q[4]);out.push(500.*q[5]);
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
    if(stop.stop_requested()||!current.visible||current.rms>65.||std::ranges::any_of(current.bias,[](double b){return std::abs(b)>600.;}))return {};
    return InitialOrbit{fit.orbit(q),current.bias,current.rms,fit.mask};
}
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
