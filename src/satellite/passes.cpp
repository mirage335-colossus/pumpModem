#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/region.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace datapump::satellite {
namespace {
bool valid_site(Site s) {
    return std::isfinite(s.latitude_deg)&&std::abs(s.latitude_deg)<=90&&
        std::isfinite(s.longitude_deg)&&std::abs(s.longitude_deg)<=180&&
        std::isfinite(s.altitude_m)&&std::abs(s.altitude_m)<=1e7;
}

struct Sample {
    double t, elevation;
};

template<class Elevation>
Sample peak(Elevation&& elevation,double a,double b) {
    // A local maximum is bracketed by adjacent coarse samples. For a common
    // pass the lower envelope can have a corner, so use ternary search.
    for(int i=0;i<36;++i) {
        const double x=a+(b-a)/3,y=b-(b-a)/3;
        if(elevation(x)<elevation(y))a=x;
        else b=y;
    }
    const double t=(a+b)*.5;
    return {t,elevation(t)};
}

template<class Elevation>
double crossing(Elevation&& elevation,double a,double b,double threshold,bool rising) {
    for(int i=0;i<40&&b-a>.01;++i) {
        const double mid=(a+b)*.5;
        if((elevation(mid)>=threshold)==rising)b=mid;
        else a=mid;
    }
    return (a+b)*.5;
}

std::vector<Pass> segment(const Orbit& orbit,Site tx,std::optional<Site> rx,
                          double from,double horizon,Adjustment adjustment,double minimum,
                          unsigned reception_radius,
                          bool clip_start=false,bool clip_end=false) {
    std::vector<Pass> result;
    if(!valid_site(tx)||(rx&&!valid_site(*rx))||!std::isfinite(from)||
       !std::isfinite(horizon)||horizon<=0||!std::isfinite(minimum)||
       minimum<-90||minimum>90)return result;
    horizon=std::min(horizon,pass_forecast_seconds);
    const double end=from+horizon;
    if(!std::isfinite(end)||end<=from)return result;
    auto elevation=[&](double t) {
        const auto a=adjusted_position(orbit,t,tx,adjustment);
        if(!a)return -std::numeric_limits<double>::infinity();
        if(!rx)return a->elevation_deg;
        const auto b=adjusted_position(orbit,t,*rx,adjustment);
        const auto bound=b?reception_bound(*b,*rx,reception_radius):std::nullopt;
        return bound?std::min(a->elevation_deg,bound->elevation_deg):
                 -std::numeric_limits<double>::infinity();
    };

    // Include a bounded margin so an ongoing LEO pass keeps its actual
    // rise and peak. A persistent GEO window is clipped at the horizon.
    const double period=orbit.period_seconds();
    if(!std::isfinite(period)||period<=0)return result;
    const double margin=std::min(period,7200.);
    const double begin=clip_start?from:from-margin,finish=clip_end?end:end+margin;
    const double step=std::clamp(period/100.,15.,300.);
    const auto count=static_cast<std::size_t>(std::ceil((finish-begin)/step));
    std::vector<Sample> coarse;
    coarse.reserve(count+1);
    for(std::size_t i=0;i<=count;++i) {
        const double t=std::min(finish,begin+i*step);
        coarse.push_back({t,elevation(t)});
    }
    // A short grazing window can fall between consecutive below-threshold
    // samples. Include refined local maxima as well as the original samples.
    std::vector<Sample> samples=coarse;
    for(std::size_t i=1;i+1<coarse.size();++i) {
        const auto& p=coarse[i];
        if(std::isfinite(p.elevation)&&p.elevation>coarse[i-1].elevation&&
           p.elevation>=coarse[i+1].elevation&&
           p.elevation>=minimum-10)
            samples.push_back(peak(elevation,coarse[i-1].t,coarse[i+1].t));
    }
    std::sort(samples.begin(),samples.end(),[](auto a,auto b){return a.t<b.t;});
    std::optional<Pass> current;
    if(samples.front().elevation>=minimum)
        current=Pass{begin,finish,begin,samples.front().elevation,true};
    for(std::size_t i=1;i<samples.size();++i) {
        const auto a=samples[i-1],b=samples[i];
        const bool was=a.elevation>=minimum,is=b.elevation>=minimum;
        if(!was&&is) {
            const double rise=crossing(elevation,a.t,b.t,minimum,true);
            current=Pass{rise,finish,b.t,b.elevation,false};
        } else if(was&&!is&&current) {
            current->end_utc=crossing(elevation,a.t,b.t,minimum,false);
            current->continuous=false;
            if(current->end_utc>=from&&current->start_utc<=end)
                result.push_back(*current);
            current.reset();
        }
        if(current&&is&&b.elevation>current->peak_elevation_deg) {
            current->peak_utc=b.t;
            current->peak_elevation_deg=b.elevation;
        }
    }
    if(current&&current->end_utc>=from&&current->start_utc<=end) {
        // The entire padded interval was above the threshold.
        if(current->continuous) {
            current->start_utc=from;
            current->end_utc=end;
            if(clip_start||clip_end)current->continuous=false;
        } else current->end_utc=end;
        result.push_back(*current);
    }
    return result;
}

std::vector<Pass> forecast(const Orbit& orbit,Site tx,std::optional<Site> rx,
                           double from,double horizon,Adjustment a,double minimum,
                           unsigned reception_radius) {
    if(!std::isfinite(horizon)||horizon<=0)return {};
    if((a.shift_seconds==0&&a.rate==0)||!a.current(from))
        return segment(orbit,tx,rx,from,horizon,{},minimum,reception_radius);
    // A train must stay on a single forecast. Never interpolate a crossing
    // or estimate a peak across the change back to the parent ephemeris.
    const double expiry=a.reference_utc+Adjustment::lifetime;
    const double end=from+std::min(horizon,pass_forecast_seconds);
    const bool clip=expiry<=end+7200;
    const double last=std::min(end,std::nextafter(expiry,from));
    auto result=segment(orbit,tx,rx,from,last-from,a,minimum,reception_radius,false,clip);
    if(end>expiry) {
        auto later=segment(orbit,tx,rx,expiry,end-expiry,{},minimum,reception_radius,true,false);
        result.insert(result.end(),later.begin(),later.end());
    }
    return result;
}
}

std::vector<Pass> predict_passes(const Orbit& orbit,Site site,double from,double horizon,
                                 Adjustment adjustment,double minimum) {
    return forecast(orbit,site,{},from,horizon,adjustment,minimum,0);
}

PassUncertainty pass_uncertainty(const Orbit& orbit,Site site,double now,std::optional<Pass> pass,
        double minimum,unsigned radius,Adjustment fit,std::optional<Recovery::Spread> spread,
        AreaVelocity area) {
    PassUncertainty result;
    if(!valid_site(site)||!std::isfinite(now)||!std::isfinite(minimum))return result;
    if(!fit.current(now))fit={};
    const auto model=[&](double t) {
        // The planner extends an ongoing corrected pass back to its rise.
        return t<fit.reference_utc+Adjustment::lifetime?fit:Adjustment{};
    };
    const auto phase=[&](double t,const Position& p,Adjustment a) {
        if(a==Adjustment{}||!spread)return phase_seconds(orbit,p.altitude_km,t-orbit.epoch_utc());
        const double dt=std::abs(t-a.reference_utc);
        // Allow both extrapolation of the measured rate error and fresh
        // along-track growth since validation. Keep the one-km floor.
        const double base=phase_seconds(orbit,p.altitude_km,0);
        const double growth=phase_seconds(orbit,p.altitude_km,dt)-base;
        return std::max(base,spread->seconds)+dt*spread->rate+growth;
    };
    const double t=pass&&!pass->continuous?pass->peak_utc:now;
    const auto peak=model(t);
    if(peak!=Adjustment{})result.source=spread?PassUncertainty::measured:PassUncertainty::corrected;
    const auto p=adjusted_position(orbit,t,site,peak);
    if(!p)return result;
    const double seconds=phase(t,*p,peak);
    if(!(seconds>0&&seconds<orbit.period_seconds()/4))return result;
    const auto displacement=forecast_displacement(orbit,
        peak!=Adjustment{}&&spread?std::abs(t-peak.reference_utc):t-orbit.epoch_utc());
    result.historical=displacement.historical;
    if(area==AreaVelocity::projected_terrain&&(site.altitude_m< -1000||site.altitude_m>10000))return result;
    const auto regional=[&](const Position& position) {
        return area==AreaVelocity::projected_terrain?
            projected_rate_error_km_s(position,radius):rx_region_bounds(position,radius).rate_error_km_s;
    };
    double orbit_rate=spatial_rate_error_km_s(orbit,*p,displacement),site_rate=regional(*p);
    for(double sign:{-1.,1.}) {
        auto alternate=peak;
        alternate.shift_seconds+=sign*seconds;
        const auto q=adjusted_position(orbit,t,site,alternate);
        if(!q)return result;
        orbit_rate=std::max(orbit_rate,std::abs(q->range_rate_km_s-p->range_rate_km_s));
        site_rate=std::max(site_rate,regional(*q));
    }
    // A rate error changes the line-of-sight speed even at the anchor.
    if(peak!=Adjustment{}&&spread)orbit_rate+=spread->rate/phase_seconds(orbit,p->altitude_km,0);
    if(std::isfinite(orbit_rate+site_rate)) {
        result.orbit_rate_km_s=orbit_rate;
        result.site_rate_km_s=site_rate;
        result.rate_km_s=orbit_rate+site_rate;
    }
    if(!pass||pass->continuous)return result;
    const auto edge_uncertainty=[&](double edge,bool rising)->std::optional<double> {
        const auto edge_model=model(edge);
        if(rising&&edge_model!=peak)result.source=PassUncertainty::mixed;
        const auto reference=adjusted_position(orbit,edge,site,edge_model);
        // A clipped segment at a model transition is not a sky crossing.
        if(!reference||std::abs(reference->elevation_deg-minimum)>.02)return {};
        const double dt=phase(edge,*reference,edge_model);
        const double span=std::min(900.,orbit.period_seconds()*.2);
        const double lo=rising?edge-span:std::max(edge-span,t);
        const double hi=rising?std::min(edge+span,t):edge+span;
        if(!(dt>0&&dt<span&&(rising?hi>edge:lo<edge)))return {};
        // Bound each physical crossing separately. Local geometry and phase
        // growth at set need not match their values at rise.
        const bool spatial=edge_model==Adjustment{}&&
            forecast_displacement(orbit,edge-orbit.epoch_utc()).spatial;
        double largest=0;
        for(double sign:{-1.,1.})for(double side:{-1.,1.}) {
            if(spatial&&sign!=side)continue;
            auto trial=edge_model;
            if(!spatial)trial.shift_seconds+=sign*dt;
            bool valid=true;
            const auto elevation=[&](double utc) {
                const auto q=adjusted_position(orbit,utc,site,trial);
                if(!q){valid=false;return -90.;}
                double angle=region_bounds(*q,radius).elevation_error_deg;
                if(spatial) {
                    const double km=forecast_displacement(orbit,utc-orbit.epoch_utc()).km;
                    const double nearest=q->range_km-1.007*1.609344*radius;
                    if(!(nearest>km)){valid=false;return -90.;}
                    angle+=std::asin(km/nearest)*180./std::numbers::pi;
                }
                return q->elevation_deg+side*angle;
            };
            // A missing bracket can mean that the pass disappeared. Never
            // replace this pass with a crossing from another orbit.
            if(rising?!(elevation(lo)<minimum&&elevation(hi)>=minimum):
                      !(elevation(lo)>=minimum&&elevation(hi)<minimum))return {};
            const double shifted=crossing(elevation,lo,hi,minimum,rising);
            if(!valid||model(shifted)!=edge_model)return {};
            largest=std::max(largest,std::abs(shifted-edge));
            if(!radius&&!spatial)break;
        }
        return largest;
    };
    result.start_seconds=edge_uncertainty(pass->start_utc,true);
    result.end_seconds=edge_uncertainty(pass->end_utc,false);
    return result;
}
std::vector<Pass> predict_common_passes(const Orbit& orbit,Site tx,Site rx,double from,
                                        double horizon,Adjustment adjustment,double minimum,
                                        unsigned reception_radius) {
    return forecast(orbit,tx,rx,from,horizon,adjustment,minimum,reception_radius);
}
std::optional<Pass> next_excellent_pass(std::span<const Pass> passes,double now,double minimum) {
    if(!std::isfinite(now)||!std::isfinite(minimum))return {};
    for(const auto& p:passes)
        if(p.peak_elevation_deg>=minimum&&p.end_utc>=now&&(p.continuous||p.peak_utc>=now))
            return p;
    return {};
}
}
