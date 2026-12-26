#include "../src/gui/matrix/satellite_map.hpp"
#include "../src/gui/matrix/satellite_globe.hpp"
#include "../src/gui/legacy/world_map.hpp"
#include "datapump/satellite/illumination.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump::gui;
using namespace datapump::gui::matrix_ui;
namespace {
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
BitmapImage render(const BitmapSource& source,unsigned w,unsigned h,PixelFormat format,bool tiled) {
    BitmapImage image(w,h,format);
    auto draw=[&](PixelRect rect) {
        BitmapRequest req{w,h,rect,1,format==PixelFormat::mono1,format==PixelFormat::rgb24};
        source.paint(req,[&](unsigned x,unsigned y,PixelBlock b) {image.blit(x,y,b);});
    };
    if(!tiled)draw({0,0,w,h});
    else for(unsigned y=0;y<h;y+=37)for(unsigned x=0;x<w;x+=53)
        draw({x,y,std::min(53u,w-x),std::min(37u,h-y)});
    return image;
}
std::pair<unsigned,unsigned> project(double lat,double lon,unsigned w,unsigned h) {
    const auto r=legacy_ui::map_viewport(w,h);
    return {unsigned(std::lround(r.x+(lon+180)*(r.width-1)/360.)),
            unsigned(std::lround(r.y+(90-lat)*(r.height-1)/180.))};
}
std::array<int,3> rgb(const BitmapImage& image,unsigned x,unsigned y) {
    const auto& p=image.pixels();const auto i=(y*image.width()+x)*3;
    return {p[i],p[i+1],p[i+2]};
}
int difference_near(const BitmapImage& a,const BitmapImage& b,unsigned x,unsigned y) {
    int best=0;
    for(unsigned yy=y-1;yy<=y+1;++yy)for(unsigned xx=x-1;xx<=x+1;++xx) {
        const auto p=rgb(a,xx,yy),q=rgb(b,xx,yy);
        best=std::max(best,std::abs(p[0]-q[0])+std::abs(p[1]-q[1])+std::abs(p[2]-q[2]));
    }
    return best;
}
void globe() {
    using datapump::satellite::Site;
    constexpr unsigned w=601,h=321;
    constexpr double pi=std::numbers::pi;
    const auto pixel=[](double v){return unsigned(std::lround(v));};
    // At 100 degrees the subpoint is behind Earth. An 800 km spacecraft
    // still clears the limb. At 180 degrees it is occulted at every scale.
    std::vector<MapSatellite> pins{{"hidden",0,180,800,true,false,1,{}},
                                   {"limb",0,100,800,true,true,2,{{0,100,800000},{20,100,700000}}},
                                   {"front",25,-35,625,true,false,1,{}}};
    pins[1].coverage_rad=.52;
    const MapView view{true,0,0};
    const SatelliteGlobe camera(w,h,view,pins);
    const auto& d=camera.orbit;
    check(!camera.split,"LEO globe unnecessarily split the view");
    const auto pin=camera.project(d,0,100,800);
    check(std::abs((pin.x-d.x)/d.radius-std::sin(100*pi/180)*(1+800./6371))<1e-8&&
          std::abs(pin.y-d.y)<1e-8&&pin.z<0,"Incorrect physical 3D radial projection");
    check(satellite_hit(pins,pixel(pin.x),pixel(pin.y),w,h,false,view)==1&&
          !satellite_hit(pins,pixel(d.x),pixel(d.y),w,h,false,view),"Earth occlusion or elevated hit testing");
    const auto& s=camera.surface;
    check(!satellite_site(0,0,w,h,false,view,pins),"Space accepted as a station");
    const auto p=camera.project(s,25,-35);
    const auto at=satellite_site(pixel(p.x),pixel(p.y),w,h,false,view,pins);
    check(at&&std::abs(at->latitude_deg-25)<.6&&std::abs(at->longitude_deg+35)<.6,"Surface pick mismatch");
    const auto image=render(satellite_map(pins,{},5,{},false,{},view),w,h,PixelFormat::rgb24,false);
    check(rgb(image,pixel(pin.x),pixel(pin.y))==std::array<int,3>{71,224,129},"Limb marker missing");
    const auto no_hidden=render(satellite_map({pins[1],pins[2]}, {},5,{},true,{},view),w,h,PixelFormat::rgb24,false);
    check(image.pixels()==no_hidden.pixels(),"Occulted satellite painted through Earth");
    const MapView polar{true,78,175};
    auto polar_pins=pins;
    polar_pins.push_back({"GEO",0,90,35786,true,false,0,{}});
    const SatelliteGlobe vertical(260,475,polar,polar_pins);
    const auto pt=vertical.project(vertical.surface,62,-150);
    const auto inv=vertical.location(pt.x,pt.y);
    check(vertical.split&&!vertical.side_by_side&&inv&&std::abs(inv->latitude_deg-62)<1e-8&&
          std::abs(inv->longitude_deg+150)<1e-8,"Tilted polar date line projection");
    const std::array<Site,2> reports{{{50,140,0},{-70,-5,0}}};
    const auto source=satellite_map(polar_pins,Site{65,-170,0},250,reports,true,MapReception{{50,-139,0},200},polar);
    for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1})
        check(render(source,260,475,format,false).pixels()==render(source,260,475,format,true).pixels(),
              "Partial damage changed globe rendering");
    const MapView geo{true,0,0};
    const std::vector<MapSatellite> high{{"GEO",0,90,35786,true,false,0,{}}};
    const SatelliteGlobe large(w,h,geo,high);
    const auto point=large.project(large.orbit,0,90,35786);
    check(large.split&&large.orbit.radius>0&&point.x<w/2&&
          satellite_hit(high,pixel(point.x),pixel(point.y),w,h,true,geo)==0,"Extreme GEO scale clipped satellite");
    check(!satellite_site(1,1,20000,20000,false,geo,high),"Oversized globe pick");
    // QO-100 is an attended target and can be disabled for TX by default.
    // Its physical coverage footprint must still be drawable on the GEO map.
    std::vector<MapSatellite> qo{{"QO-100",0,0,35786,false,false,0,{}}};
    const auto qo_without=render(satellite_map(qo,{},5,{},true,{},geo),w,h,PixelFormat::rgb24,false);
    qo[0].coverage_rad=30*pi/180;
    const auto qo_coverage=render(satellite_map(qo,{},5,{},true,{},geo),w,h,PixelFormat::rgb24,false);
    const SatelliteGlobe qo_camera(w,h,geo,qo);
    const auto qo_edge=qo_camera.project(qo_camera.surface,0,30);
    check(difference_near(qo_coverage,qo_without,pixel(qo_edge.x),pixel(qo_edge.y))>0,
          "Disabled GEO target footprint was suppressed");
    // A track crossing behind Earth must be clipped even if both endpoints
    // are visible above opposite limbs.
    std::vector<MapSatellite> crossing{{"back",0,180,800,true,false,0,{{0,105,800000},{0,-105,800000}}}};
    const MapView flat_on{true,0,0};
    auto with_track=render(satellite_map(crossing,{},5,{},false,{},flat_on),w,h,PixelFormat::rgb24,false);
    crossing[0].track.clear();
    auto without=render(satellite_map(crossing,{},5,{},false,{},flat_on),w,h,PixelFormat::rgb24,false);
    check(difference_near(with_track,without,w/2,h/2)==0&&with_track.pixels()!=without.pixels(),
          "Back arc not clipped to Earth");
}
void solar_shading() {
    constexpr double j2000=946728000.,half_day=43200.;
    const auto noon=datapump::satellite::solar_direction(j2000);
    const auto midnight=datapump::satellite::solar_direction(j2000+half_day);
    check(noon&&midnight&&std::abs(std::hypot(noon->x,noon->y,noon->z)-1)<1e-12&&
          noon->x>.90&&noon->z<-.38&&noon->z>-.40&&midnight->x<-.90,
          "Solar direction disagrees with J2000 near-solstice position");
    check(!datapump::satellite::solar_direction(std::numeric_limits<double>::quiet_NaN())&&
          !datapump::satellite::solar_direction(4133980800.),"Invalid solar epoch accepted");
    constexpr unsigned w=640,h=360;
    const auto flat=satellite_map({}, {},5,{},false,{}, {},j2000);
    const auto later=satellite_map({}, {},5,{},false,{}, {},j2000+half_day);
    const auto base=satellite_map({}, {});
    const auto day=render(flat,w,h,PixelFormat::rgb24,false);
    const auto night=render(later,w,h,PixelFormat::rgb24,false);
    const auto unshaded=render(base,w,h,PixelFormat::rgb24,false);
    const auto [noon_x,noon_y]=project(0,0,w,h);
    const auto [night_x,night_y]=project(0,170,w,h);
    check(rgb(day,noon_x,noon_y)==rgb(unshaded,noon_x,noon_y)&&
          rgb(night,noon_x,noon_y)[1]<rgb(day,noon_x,noon_y)[1]-15&&
          rgb(day,night_x,night_y)[1]<rgb(unshaded,night_x,night_y)[1]-15,
          "Flat map did not move the day/night boundary with UTC");
    for(const auto view:{MapView{},MapView{true,-23,0},MapView{true,23,-179},
                         MapView{true,78,175}}) {
        const auto source=satellite_map({}, {},5,{},true,{},view,j2000);
        for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1})
            check(render(source,w,h,format,false).pixels()==render(source,w,h,format,true).pixels(),
                  "Partial sunlight repaint mismatch");
    }
    for(const auto view:{MapView{true,-23,0},MapView{true,23,-179}}) {
        const auto shaded=render(satellite_map({}, {},5,{},true,{},view,j2000),w,h,PixelFormat::rgb24,false);
        const auto plain=render(satellite_map({}, {},5,{},true,{},view),w,h,PixelFormat::rgb24,false);
        const auto& a=rgb(shaded,w/2,h/2);
        const auto& b=rgb(plain,w/2,h/2);
        check(view.latitude_deg<0?a==b:a[1]<b[1]-15,"Globe camera did not rotate sunlight with Earth");
    }
}
}
int main() {
    try {
        globe();
        solar_shading();
        // Live and historical views both pass the displayed UTC. No points
        // may precede it, even when the simulation has advanced since seek.
        for(const double displayed:{1800000000.,1800000500.,1799990000.}) {
            std::vector<double> samples;
            const auto track=future_track(displayed,6000.,[&](double t) {
                samples.push_back(t);
                return std::optional<datapump::satellite::Position>{
                    {t-displayed,0,500,0,0,0,0}};
            });
            check(track.front().altitude_m==500000&&track.back().altitude_m==500000,"Future orbit heights lost");
            check(track.size()==91&&samples.front()==displayed&&samples.back()==displayed+4500.,
                  "Track does not start at displayed UTC or preserve future extent");
            check(std::is_sorted(samples.begin(),samples.end())&&track.front().latitude_deg==0,
                  "Track contains a past segment");
        }
        const auto long_period=future_track(100.,86400.,[](double t) {
            return std::optional<datapump::satellite::Position>{{0,t,500,0,0,0,0}};
        });
        check(long_period.size()==91&&long_period.back().longitude_deg==5500.,
              "Long-period track sampling bound changed");
        // Globe tracks include the final quarter of a LEO pass and are
        // not subject to the flat map's 90-minute limit for long periods.
        for(const double period:{6000.,6753.471,86164.09}) {
            constexpr double displayed=1800000123.25;
            std::vector<double> times;
            const auto orbit=future_track(displayed,period,[&](double t) {
                times.push_back(t);
                return std::optional<datapump::satellite::Position>{
                    {0,30*(t-displayed)/period,500+100*(t-displayed)/period,0,0,0,0}};
            },MapView{.globe=true});
            check(orbit.size()==121&&times.front()==displayed&&times.back()==displayed+period&&
                  std::is_sorted(times.begin(),times.end()),"Globe did not sample one future orbit");
            check(std::abs(orbit.back().longitude_deg-30)<1e-6&&std::abs(orbit.back().altitude_m-600000)<.001,
                  "Globe closed the orbit artificially or lost its final altitude");
        }
        constexpr unsigned w=640,h=360;
        const auto [x,y]=project(35,-80,w,h);
        std::vector<MapSatellite> sats{
            {"RS-44",35,-80,800,true,true,2,{{30,170,0},{32,179,0},{35,-175,0}}},
            {"JO-97",-30,130,600,true,false,1,{}},
            {"AO-7",10,20,700,false,false,0,{}},
            {"invalid",std::numeric_limits<double>::quiet_NaN(),0,10,true,false,0,{}}
        };
        check(satellite_hit(sats,x,y,w,h)==0,"Satellite hit failed");
        const auto [u,v]=project(-30,130,w,h);
        check(satellite_hit(sats,u,v,w,h)==1,"Second satellite hit failed");
        auto duplicate=sats;duplicate.push_back(sats[0]);duplicate.back().active=false;
        check(satellite_hit(duplicate,x,y,w,h)==0,"Active tie failed");
        check(!satellite_hit(sats,0,0,w,h)&&!satellite_hit(sats,w,0,w,h),"Invalid hit");
        check(!satellite_site(0,0,w,h)&&!satellite_site(0,0,20000,20000),"Invalid site");
        const auto site=satellite_site(x,y,w,h);
        check(site&&std::abs(site->latitude_deg-35)<.5&&std::abs(site->longitude_deg+80)<.5,"Site roundtrip failed");
        const auto source=satellite_map(sats,datapump::satellite::Site{0,0,0});
        for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1}) {
            auto full=render(source,w,h,format,false);
            auto partial=render(source,w,h,format,true);
            check(full.pixels()==partial.pixels(),"Partial damage changed map");
            check(std::any_of(full.pixels().begin(),full.pixels().end(),[](auto b){return b!=0;}),"Empty map");
        }
        const auto image=render(source,w,h,PixelFormat::rgb24,false);
        check(rgb(image,x,y)==std::array<int,3>{71,224,129},"Decoded marker not green");
        check(rgb(image,u,v)==std::array<int,3>{255,212,82},"Power marker not yellow");
        // A date-line crossing must never draw a track through Greenwich.
        std::vector<MapSatellite> seam{{"S",0,179,0,true,false,0,{{0,179,0},{0,-179,0}}}};
        auto crossing=render(satellite_map(seam,{}),w,h,PixelFormat::rgb24,false);
        auto empty=render(legacy_ui::world_map({}),w,h,PixelFormat::rgb24,false);
        const auto [mid,eq]=project(0,0,w,h);
        check(rgb(crossing,mid,eq)==rgb(empty,mid,eq),"Date-line track crossed map");
        const auto [edge,eq2]=project(0,-179,w,h);
        check(satellite_hit(seam,edge,eq2,w,h)==0,"Date-line hit failed");
        // The supplied FSK radius controls the footprint independently of
        // satellite altitude. Missing and invalid radii must draw no ring.
        const double degree=std::acos(-1.)/180.;
        std::vector<MapSatellite> coverage{{"S",0,179,800,true,true,0,{}}};
        const auto no_coverage=render(satellite_map(coverage,{}),w,h,PixelFormat::rgb24,false);
        for(const double invalid:{-1.,std::numeric_limits<double>::quiet_NaN(),
                                  std::numeric_limits<double>::infinity(),2.}) {
            coverage[0].coverage_rad=invalid;
            check(render(satellite_map(coverage,{}),w,h,PixelFormat::rgb24,false).pixels()==
                  no_coverage.pixels(),"Invalid coverage produced a footprint");
        }
        coverage[0].coverage_rad=10*degree;
        const auto coverage_source=satellite_map(coverage,{});
        const auto usable=render(coverage_source,w,h,PixelFormat::rgb24,false);
        for(const auto [lat,lon]:std::array<std::pair<double,double>,3>{{
                {10,179},{0,169},{0,-171}}}) {
            const auto [px,py]=project(lat,lon,w,h);
            check(difference_near(usable,no_coverage,px,py)>60,"Usable coverage missing");
        }
        check(rgb(usable,mid,eq)==rgb(no_coverage,mid,eq),"Coverage crossed Greenwich");
        const auto [outside_x,outside_y]=project(20,179,w,h);
        check(rgb(usable,outside_x,outside_y)==rgb(no_coverage,outside_x,outside_y),
              "Footprint extended beyond supplied radius");
        for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1})
            check(render(coverage_source,w,h,format,false).pixels()==
                  render(coverage_source,w,h,format,true).pixels(),"Partial coverage repaint mismatch");
        // Disabled targets keep a fainter ring. Simulated downtime shows a
        // dashed nominal ring, distinguishable from active or absent service.
        auto preview=coverage;
        preview[0].enabled=false;
        preview[0].active=false;
        const auto faint=render(satellite_map(preview,{}),w,h,PixelFormat::rgb24,false);
        preview[0].coverage_rad=0;
        const auto absent=render(satellite_map(preview,{}),w,h,PixelFormat::rgb24,false);
        const auto [ring_top_x,ring_top_y]=project(10,179,w,h);
        const auto contrast=difference_near(faint,absent,ring_top_x,ring_top_y);
        check(contrast>0&&contrast<difference_near(usable,no_coverage,ring_top_x,ring_top_y),
              "Disabled relay lost its subdued range");
        preview=coverage;
        preview[0].relay_off=true;
        const auto dashed=render(satellite_map(preview,{}),w,h,PixelFormat::rgb24,false);
        check(dashed.pixels()!=usable.pixels()&&dashed.pixels()!=no_coverage.pixels(),
              "Simulated outage did not distinguish potential coverage");
        // This is roughly the TO-108 service radius at the equator. An
        // opaque 8-pixel pin used to hide it completely on the inline map.
        for(const bool active:{false,true})for(const bool off:{false,true}) {
            constexpr unsigned sw=545,sh=249;
            MapSatellite small{"TO-108 U/v",0,0,620,true,active,active?2:0,{},3.5*degree,off};
            const auto picture=render(satellite_map({small},{}),sw,sh,PixelFormat::rgb24,false);
            const auto viewport=legacy_ui::map_viewport(sw,sh);
            const double cx=viewport.x+(viewport.width-1)*.5,cy=viewport.y+(viewport.height-1)*.5;
            const double radius=3.5*(viewport.height-1)/180.;
            check(radius<6,"test needs a sub-marker footprint");
            const auto center=rgb(picture,unsigned(std::lround(cx)),unsigned(std::lround(cy)));
            check(center==(active?std::array<int,3>{71,224,129}:std::array<int,3>{255,95,94}),
                  "Small coverage erased the evidence symbol");
            int lit=0;
            for(int sy=int(cy)-10;sy<=cy+10;++sy)for(int sx=int(cx)-10;sx<=cx+10;++sx) {
                const auto px=rgb(picture,sx,sy);
                if(px[1]<175||px[2]<170)continue;
                const auto distance=std::hypot(sx-cx,sy-cy);
                if(std::abs(distance-radius)<1.5)++lit;
                check(distance<=radius+1.6||sx>=cx+9,"Small footprint inflated to pin size");
            }
            check(lit>=12,"Small coverage hidden by pin or glyph");
            const auto overhead=render(satellite_map({small},datapump::satellite::Site{0,0,0}),sw,sh,PixelFormat::rgb24,false);
            int visible=0;
            for(int sy=int(cy)-6;sy<=cy+6;++sy)for(int sx=int(cx)-6;sx<=cx+6;++sx) {
                const auto px=rgb(overhead,sx,sy);
                if(px[0]<205&&px[1]>175&&px[2]>170)++visible;
            }
            check(visible>=6,"Station background hid an overhead satellite's range");
        }
        // Pole-centered circles retain the same latitude at every longitude.
        for(const double pole:{-90.,90.}) {
            coverage[0].latitude_deg=pole;
            coverage[0].longitude_deg=40;
            const auto polar=render(satellite_map(coverage,{}),w,h,PixelFormat::rgb24,false);
            coverage[0].coverage_rad=0;
            const auto polar_base=render(satellite_map(coverage,{}),w,h,PixelFormat::rgb24,false);
            for(const double lon:{-120.,-20.,80.,160.}) {
                const auto [px,py]=project(pole>0?80.:-80.,lon,w,h);
                check(difference_near(polar,polar_base,px,py)>60,"Polar coverage missing");
            }
            coverage[0].coverage_rad=10*degree;
        }
        coverage[0].latitude_deg=89.;
        coverage[0].longitude_deg=179.;
        const auto near_pole=satellite_map(coverage,{},5,{},true);
        for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1})
            check(render(near_pole,1000,300,format,false).pixels()==
                  render(near_pole,1000,300,format,true).pixels(),"Expanded polar repaint mismatch");
        // The five-mile choice is a point. Larger choices follow great-circle
        // distance and wrap at the date line, including at high latitudes.
        using datapump::satellite::Site;
        const Site roaming{0,179,0};
        const auto point=render(satellite_map({},roaming),w,h,PixelFormat::rgb24,false);
        check(point.pixels()==render(satellite_map({},roaming,5),w,h,PixelFormat::rgb24,false).pixels(),
              "Default is not point");
        const auto [station_x,station_y]=project(0,0,w,h);
        const auto point_center=render(satellite_map({},Site{0,0,0},5),w,h,PixelFormat::rgb24,false);
        auto amber_near_station=[&](const BitmapImage& image) {
            int count=0;
            for(int dy=-11;dy<=11;++dy)for(int dx=-11;dx<=11;++dx) {
                const double d=std::hypot(dx,dy);
                if(d<8||d>11)continue;
                const auto p=rgb(image,station_x+dx,station_y+dy);
                if(p[0]>220&&p[1]>130&&p[1]<210&&p[2]<130)++count;
            }
            return count;
        };
        for(unsigned miles:{10u,25u,50u,100u,250u}) {
            const auto small=render(satellite_map({},Site{0,0,0},miles),w,h,PixelFormat::rgb24,false);
            check(amber_near_station(small)>12,"Subpixel radius hidden by station marker");
            check(rgb(small,station_x,station_y)==rgb(point_center,station_x,station_y),
                  "Radius obscured station");
        }
        check(amber_near_station(point_center)<5,"Point unexpectedly has radius symbol");
        // Tiny displays and seam/pole labels must remain safe even when the
        // full label cannot fit in the viewport.
        for(const Site corner:{Site{90,180,0},Site{-90,-180,0},Site{89,179,0}}) {
            for(const auto dimensions:{std::pair{12u,8u},std::pair{100u,50u}}) {
                const auto [cw,ch]=dimensions;
                const auto small=satellite_map({},corner,25);
                for(const auto format:{PixelFormat::rgb24,PixelFormat::mono1})
                    check(render(small,cw,ch,format,false).pixels()==render(small,cw,ch,format,true).pixels(),
                          "Corner radius changed on partial damage");
            }
        }
        const auto ring_source=satellite_map({},roaming,500);
        const auto ring=render(ring_source,w,h,PixelFormat::rgb24,false);
        const double degrees=500*1.609344/6371.*180./std::acos(-1.);
        const auto [north_x,north_y]=project(degrees,179,w,h);
        const auto [west_x,west_y]=project(0,179-degrees,w,h);
        const auto [east_x,east_y]=project(0,179+degrees-360,w,h);
        check(difference_near(ring,point,north_x,north_y)>60&&
              difference_near(ring,point,west_x,west_y)>60&&
              difference_near(ring,point,east_x,east_y)>60,"Geographic radius or seam missing");
        check(rgb(ring,mid,eq)==rgb(point,mid,eq),"Radius crossed Greenwich");
        for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1})
            check(render(ring_source,w,h,format,false).pixels()==render(ring_source,w,h,format,true).pixels(),
                  "Partial damage changed radius");
        // A scheduling region is independent of the station uncertainty and
        // the satellite's nominal footprint. Its marker survives a coincident
        // station, and its geographic outline wraps across the date line.
        const auto base_source=satellite_map(sats,Site{0,179,0},500);
        const auto base=render(base_source,w,h,PixelFormat::rgb24,false);
        const auto no_rx=render(satellite_map(sats,Site{0,179,0},500,{},false,{}),
                                w,h,PixelFormat::rgb24,false);
        check(base.pixels()==no_rx.pixels(),"Absent RX changed the map");
        const auto invalid_rx=render(satellite_map(sats,Site{0,179,0},500,{},false,
            MapReception{Site{std::numeric_limits<double>::quiet_NaN(),0,0},500}),
            w,h,PixelFormat::rgb24,false);
        check(base.pixels()==invalid_rx.pixels(),"Invalid RX changed the map");
        const auto point_rx=render(satellite_map(sats,Site{0,179,0},500,{},false,
            MapReception{Site{0,179,0},0}),w,h,PixelFormat::rgb24,false);
        const auto [rx_x,rx_y]=project(0,179,w,h);
        check(rgb(point_rx,rx_x,rx_y)==rgb(base,rx_x,rx_y),
              "RX marker obscured the station");
        check(difference_near(point_rx,base,rx_x-7,rx_y)>60,"Point RX marker missing");
        const auto rx_source=satellite_map(sats,Site{0,179,0},500,{},false,
                                           MapReception{Site{0,179,0},500});
        const auto rx=render(rx_source,w,h,PixelFormat::rgb24,false);
        const double rx_degrees=500*1.609344/6371.0088*180./std::acos(-1.);
        for(const auto [lat,lon]:std::array<std::pair<double,double>,3>{{
                {rx_degrees,179},{0,179-rx_degrees},{0,179+rx_degrees-360}}}) {
            const auto [px,py]=project(lat,lon,w,h);
            check(difference_near(rx,base,px,py)>60,"RX outline or date-line wrap missing");
        }
        check(rgb(rx,mid,eq)==rgb(base,mid,eq),"RX outline crossed Greenwich");
        for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1})
            check(render(rx_source,w,h,format,false).pixels()==render(rx_source,w,h,format,true).pixels(),
                  "RX partial repaint mismatch");
        for(const auto [cw,ch]:std::array<std::pair<unsigned,unsigned>,2>{{{12,8},{100,50}}}) {
            const auto polar_rx=satellite_map({},Site{90,180,0},25,{},true,
                                              MapReception{Site{89,179,0},500});
            check(render(polar_rx,cw,ch,PixelFormat::mono1,false).pixels()==
                  render(polar_rx,cw,ch,PixelFormat::mono1,true).pixels(),"Polar RX repaint mismatch");
        }
        const auto pole_point=render(satellite_map({},Site{90,40,0}),w,h,PixelFormat::rgb24,false);
        const auto pole=render(satellite_map({},Site{90,40,0},500),w,h,PixelFormat::rgb24,false);
        for(double lon:{-120.,-20.,80.,160.}) {
            const auto [px,py]=project(90-degrees,lon,w,h);
            check(difference_near(pole,pole_point,px,py)>60,"Polar radius missing");
        }
        // The expanded projection is shared by coastlines, overlays and input.
        constexpr unsigned ew=1000,eh=300;
        const auto normal=legacy_ui::map_viewport(ew,eh);
        const auto expanded=legacy_ui::map_viewport(ew,eh,true);
        check(expanded.width>normal.width&&expanded.width<=3*expanded.height,
              "Expanded aspect ratio outside limits");
        const auto tall=legacy_ui::map_viewport(450,650,true);
        check(tall.height>tall.width/2&&tall.height<=tall.width*3/4,"Expanded vertical stretch");
        auto project_expanded=[&](double lat,double lon) {
            return std::pair{unsigned(std::lround(expanded.x+(lon+180)*(expanded.width-1)/360.)),
                             unsigned(std::lround(expanded.y+(90-lat)*(expanded.height-1)/180.))};
        };
        for(const Site s:{Site{35,-80,0},Site{-30,130,0},Site{90,180,0},Site{-90,-180,0}}) {
            const auto [px,py]=project_expanded(s.latitude_deg,s.longitude_deg);
            const auto back=satellite_site(px,py,ew,eh,true);
            check(back&&std::abs(back->latitude_deg-s.latitude_deg)<.5&&
                  std::abs(back->longitude_deg-s.longitude_deg)<.5,"Expanded site roundtrip");
        }
        const auto [ex,ey]=project_expanded(35,-80);
        check(satellite_hit(sats,ex,ey,ew,eh,true)==0,"Expanded satellite hit");
        const std::array<Site,2> decoded{{{0,0,0},{std::numeric_limits<double>::quiet_NaN(),0,0}}};
        auto expanded_source=satellite_map(sats,Site{0,179,0},500,decoded,true);
        const auto expanded_image=render(expanded_source,ew,eh,PixelFormat::rgb24,false);
        const auto [cx,cy]=project_expanded(0,0);
        check(rgb(expanded_image,cx,cy)==std::array<int,3>{71,224,129},"Decoded station dot missing");
        for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1})
            check(render(expanded_source,ew,eh,format,false).pixels()==
                  render(expanded_source,ew,eh,format,true).pixels(),"Expanded partial repaint mismatch");
        // A local reported grid is only a few pixels from the station.
        const std::array<Site,1> local{{{31.5,-101,0}}};
        const auto nearby=render(satellite_map({},Site{30.2672,-97.7431,0},5,local),
                                 535,260,PixelFormat::rgb24,false);
        const auto [near_x,near_y]=project(31.5,-101,535,260);
        check(rgb(nearby,near_x,near_y)==std::array<int,3>{71,224,129},"Station hid nearby FT grid");
        bool rejected=false;
        try {source.paint({20000,20,{0,0,1,1}},[](unsigned,unsigned,PixelBlock){});}
        catch(const std::invalid_argument&) {rejected=true;}
        check(rejected,"Oversized map accepted");
        std::cout<<"Satellite map checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<"\n";return 1;}
}
