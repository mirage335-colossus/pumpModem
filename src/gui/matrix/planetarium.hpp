#pragma once
#include "sky_bodies.hpp"
#include "sky_planets.hpp"
#include "sky_stars.hpp"
#include <array>
#include <cstdint>

namespace datapump::gui::matrix_ui {

// An offline visual reference. All layers use the same station, displayed
// UTC and camera as the orbital arcs. The horizon is geometric, with no
// refraction or estimated terrestrial obstructions. Disks are enlarged.
struct Planetarium {
    using Pixel=std::array<unsigned char,3>;
    struct Star { MapPoint3 p; double radius; bool planet=false; };
    struct Caption { MapPoint3 p; std::string_view name; bool planet=false; };
    std::vector<Star> stars;
    std::vector<Caption> captions;
    std::vector<std::pair<MapPoint3,MapPoint3>> outlines;
    MapPoint3 sun{0,0,-1},moon{0,0,-1};
    double radius=0,light_x=0,light_y=0,light_z=0;
    std::array<Pixel,513> colors{};

    static Pixel tint(Pixel a,Pixel b,double opacity) {
        const double t=std::clamp(opacity,0.,1.);
        for(int i=0;i<3;++i)a[i]=static_cast<unsigned char>(.5+a[i]+t*(b[i]-a[i]));
        return a;
    }

    Planetarium(const Pointing& camera,double utc,unsigned w,unsigned h) {
        const auto bodies=sky_bodies(camera.observer,utc);
        const double solar=bodies?bodies->sun.elevation_deg:-12.;
        const double daylight=std::clamp((solar+9.)/15.,0.,1.);
        const auto low=tint(tint({37,55,83},{130,177,202},daylight),{236,142,85},
                            .72*std::max(0.,1.-std::abs(solar+1.)/10.));
        const auto high=tint({4,10,24},{16,67,122},daylight);
        const auto ground=tint({8,14,18},{22,39,39},daylight);
        for(int i=-256;i<=256;++i) {
            const double z=i/256.;
            colors[i+256]=i<0?tint(ground,{3,7,11},-z*1.6):
                tint(low,high,1.-std::pow(1.-z,3));
        }
        if(!bodies)return;
        radius=std::clamp(std::min(w,h)*.021,5.,14.);
        sun=camera.sky(bodies->sun);moon=camera.sky(bodies->moon);
        // Project the tangent pointing toward the Sun at the Moon. This
        // preserves crescent orientation even when the Sun is behind us.
        const auto s=camera.ray(bodies->sun),m=camera.ray(bodies->moon);
        const double dot=s.x*m.x+s.y*m.y+s.z*m.z;
        const double x=s.x*(1.+m.z)-m.x*(s.z+dot);
        const double y=s.y*(1.+m.z)-m.y*(s.z+dot);
        light_z=2.*bodies->illuminated-1.;
        const double k=std::sqrt(std::max(0.,1.-light_z*light_z))/std::max(1e-10,std::hypot(x,y));
        light_x=k*x;light_y=k*y;
        // A visual twilight cut, not a prediction of observing conditions.
        // Keep the brightest planets as references when stars fade out.
        if(solar<0.)for(const auto& planet:sky_planets(camera.observer,utc)) {
            if(planet.magnitude>std::min(3.5,-2.-solar))continue;
            const auto p=camera.sky(planet.look);
            if(p.z<0||p.x<0||p.y<0||p.x>=w||p.y>=h)continue;
            stars.push_back({p,std::clamp(2.35-.35*planet.magnitude,1.4,3.6),true});
            captions.push_back({p,planet.name,true});
        }
        if(solar>=-5.)return;
        sky_figures(camera.observer,utc,[&](const SkyFigure& figure) {
            unsigned visible=0;
            MapPoint3 anchor{};
            for(const auto& star:figure.stars) {
                const auto p=camera.sky(star.look);
                if(p.z<0||p.x<0||p.y<0||p.x>=w||p.y>=h)continue;
                stars.push_back({p,std::clamp(1.95-.34*star.magnitude,.64,2.4)});
                if(!visible||anchor.y<p.y)anchor=p;
                ++visible;
            }
            if(visible>=3&&!figure.name.empty())captions.push_back({anchor,figure.name});
            if(visible)for(const auto& [a,b]:figure.lines)
                outlines.emplace_back(camera.sky(figure.stars[a].look),camera.sky(figure.stars[b].look));
        });
    }

    void paint(const Pointing& camera,unsigned left,unsigned y,std::span<unsigned char> row) const {
        const int right=int(left+row.size()/3);
        auto store=[&](int x,Pixel c) {
            const auto i=3*(x-left);
            row[i]=c[0];row[i+1]=c[1];row[i+2]=c[2];
        };
        for(int x=int(left);x<right;++x) {
            const int level=std::clamp(int(256.*camera.sky_height(x,y)+256.),0,512);
            store(x,colors[level]);
        }
        auto disk=[&](MapPoint3 p,double reach,auto shade) {
            if(p.z<0||std::abs(y-p.y)>reach)return;
            for(int x=std::max(int(left),int(std::floor(p.x-reach)));x<right&&x<=p.x+reach;++x) {
                const auto i=3*(x-left);
                if(camera.sky_height(x,y)<0)continue;
                store(x,shade(Pixel{row[i],row[i+1],row[i+2]},x-p.x,y-p.y));
            }
        };
        for(const auto& star:stars)disk(star.p,4.,[&](Pixel c,double x,double y) {
            const double d=std::sqrt(x*x+y*y);
            return tint(c,star.planet?Pixel{255,231,175}:Pixel{235,243,255},std::max(.17*(1.-d/4.),star.radius+.55-d));
        });
        disk(sun,radius*6,[&](Pixel c,double x,double y) {
            const double d=std::hypot(x,y);
            c=tint(c,{255,212,125},.6*std::pow(std::max(0.,1.-d/(6*radius)),3));
            return tint(c,{255,247,202},radius+.5-d);
        });
        disk(moon,radius+1,[&](Pixel c,double x,double y) {
            const double d=std::hypot(x,y),z=std::sqrt(std::max(0.,radius*radius-d*d));
            const double lit=.5+light_x*x+light_y*y+light_z*z;
            return tint(c,tint({54,71,92},{249,244,215},lit),radius+.5-d);
        });
    }
};
}
