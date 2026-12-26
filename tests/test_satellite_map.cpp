#include "../src/gui/matrix/satellite_map.hpp"
#include "../src/gui/matrix/satellite_globe.hpp"
#include "../src/gui/matrix/planetarium.hpp"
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
    // Reuse the camera between paints. Relief changes must invalidate its
    // background, while sunlight continues to follow the time cursor.
    MapView relief=view;
    auto frame=[&](double utc,bool tiled=false) {
        return render(satellite_map(pins,{},5,{},true,{},relief,utc),w,h,PixelFormat::rgb24,tiled);
    };
    const auto initial=frame(1800000000.);
    relief.terrain_scale=50.;
    const auto changed=frame(1800000000.);
    check(initial.pixels()!=changed.pixels()&&changed.pixels()==frame(1800000000.,true).pixels()&&
          changed.pixels()!=frame(1800043200.).pixels(),"Globe cache retained stale terrain or sunlight");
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

datapump::satellite::Site offset_site(datapump::satellite::Site origin,double bearing_deg,
                                      double distance_rad,double altitude_m=0) {
    constexpr double deg=std::numbers::pi/180.;
    const double lat1=origin.latitude_deg*deg,lon1=origin.longitude_deg*deg;
    const double bearing=bearing_deg*deg;
    const double lat2=std::asin(std::sin(lat1)*std::cos(distance_rad)+
        std::cos(lat1)*std::sin(distance_rad)*std::cos(bearing));
    const double lon2=lon1+std::atan2(std::sin(bearing)*std::sin(distance_rad)*std::cos(lat1),
        std::cos(distance_rad)-std::sin(lat1)*std::sin(lat2));
    return {lat2/deg,std::remainder(lon2/deg,360.),altitude_m};
}

void pointing_geometry() {
    constexpr unsigned w=501,h=401;
    datapump::satellite::Site observer{68.2,179.6,312};
    std::vector<MapSatellite> sats{
        {"low",observer.latitude_deg,observer.longitude_deg,500,true,false,0,{}},
        {"selected",72.1,-179.2,750,true,true,0,{}}
    };
    sats[1].coverage_rad=.24;
    // Each of the eight zoom choices puts its named direction at the top.
    // The round-trip also checks the inverse at a high-latitude date line.
    for(int compass=0;compass<8;++compass) {
        MapView view;
        view.compass=compass;
        view.observer=observer;
        const Pointing camera(w,h,view,sats);
        const auto center=camera.project(sats[1].latitude_deg,sats[1].longitude_deg);
        check(std::hypot(center.x-camera.cx,center.y-camera.cy)<1e-6,
              "Selected satellite did not own the regional map center");
        const auto target=offset_site({sats[1].latitude_deg,sats[1].longitude_deg,0},
                                      compass*45.,.035);
        const auto projected=camera.project(target.latitude_deg,target.longitude_deg);
        check(projected.y<camera.cy&&std::abs(projected.x-camera.cx)<1e-5,
              "Compass orientation did not place requested bearing at north");
        const auto inverse=camera.location(projected.x,projected.y);
        check(inverse&&std::abs(inverse->latitude_deg-target.latitude_deg)<1e-7&&
              std::abs(std::remainder(inverse->longitude_deg-target.longitude_deg,360.))<1e-7,
              "Zoom-map inverse pick lost a date-line or compass bearing");
    }

    MapView no_selection;
    no_selection.observer=observer;
    auto unselected=sats;
    unselected[1].active=false;
    const Pointing highest(w,h,no_selection,unselected);
    const auto highest_center=highest.project(sats[0].latitude_deg,sats[0].longitude_deg);
    check(std::hypot(highest_center.x-highest.cx,highest_center.y-highest.cy)<1e-6,
          "Regional map did not center the highest satellite when none is selected");

    // At the equator, equal-latitude and equal-longitude satellites provide
    // clean east and north azimuth checks. A same-location orbit is zenith.
    datapump::satellite::Site equator{0,0,100};
    MapView sky;
    sky.sky=true;
    sky.observer=equator;
    const Pointing dome(w,h,sky,{});
    const auto overhead=dome.look({0,0,1000000});
    const auto east=dome.look({0,1,500000});
    const auto north=dome.look({1,0,500000});
    const auto far=dome.look({0,30,500000});
    const auto horizon=dome.sky({0,0});
    const auto below=dome.sky({0,-12});
    const auto centre=dome.sky({0,dome.pitch_deg});
    check(overhead.elevation_deg>89.99&&east.azimuth_deg>89&&east.azimuth_deg<91&&
          (north.azimuth_deg<1||north.azimuth_deg>359)&&north.elevation_deg>0&&
          far.elevation_deg<0,"Topocentric azimuth/elevation failed cardinal or horizon checks");
    check(std::hypot(centre.x-dome.cx,centre.y-dome.cy)<1e-8&&horizon.y>.9*h&&horizon.y+17<h&&
          below.y>horizon.y&&dome.sky({20,25}).x>dome.cx&&dome.sky({180,0}).z<0&&
          std::abs(dome.sky_height(horizon.x,horizon.y))<1e-8&&
          dome.sky_height(below.x,below.y)<0,"First-person horizon or handedness is wrong");
    // A low centre alone is insufficient. The old tilted view exposed
    // a large wedge of ground on either side, especially in short panes.
    for(const auto [width,height]:{std::pair{595u,128u},{800u,700u},{1920u,970u}}) {
        auto north=sky;
        north.rotate_sky("home");
        north.rotate_sky("east");
        const Pointing frame(width,height,north,{});
        for(const double x:{0.,frame.cx,double(width-1)}) {
            const double y=height-19.5;
            check(std::abs(frame.sky_height(x,y))<1e-9&&frame.sky_height(x,y-1)>0&&
                  frame.sky_height(x,y+1)<0,"Ground rose above the compass strip");
        }
        for(double delta:{-50.,0.,50.}) {
            const auto p=frame.sky({frame.bearing_deg+delta,0});
            check(std::abs(p.y-(height-19.5))<1e-8,"Bearing tick detached from the horizon");
        }
        north.rotate_sky("up");
        const Pointing lifted(width,height,north,{});
        const auto center=lifted.sky({lifted.bearing_deg,lifted.pitch_deg});
        check(std::abs(center.y-lifted.cy)<1e-8&&
              std::abs(lifted.sky_height(center.x,center.y)-
                       std::sin(lifted.pitch_deg*std::numbers::pi/180))<1e-8,
              "Tilted planetarium readout disagrees with the centre of the image");
    }
    const Pointing narrow(595,128,sky,{});
    const auto low=narrow.sky({0,0});
    std::vector<MapSatellite> high{{"Overhead",0,0,500,true,true}};
    const Pointing following(595,128,sky,high);
    const auto zenith=following.sky({following.bearing_deg,90});
    check(low.y>105&&low.y<111&&zenith.y>=10&&zenith.y<64,
          "Shallow inline map lost the horizon or overhead satellite");
    for(int i=0;i<6;++i)sky.rotate_sky("east");
    const Pointing turned(w,h,sky,{});
    check(turned.sky({0,30}).x<turned.cx&&std::abs(turned.sky({90,25}).x-turned.cx)<1e-7,
          "Planetarium rotation did not turn the sky with the view");
    auto manual=sky;
    manual.drag_from(sky,15.,25.,1.);
    check(manual.pitch_deg==MapView::horizon_pitch+25&&manual.azimuth_deg==75&&!manual.follow_sky,
          "Vertical drag did not change elevation or release auto-follow");
    manual.rotate_sky("zenith");
    const Pointing upward(w,h,manual,{});
    check(std::abs(upward.sky({60,90}).y-upward.cy)<1e-7,"Cannot look straight up");

    // Focus is chosen from public display flags and does not alter observer
    // geometry or pass prediction inputs.
    check(std::isfinite(dome.radius)&&dome.radius>0&&
          std::abs(dome.observer.latitude_deg-equator.latitude_deg)<1e-12&&
          std::abs(dome.look({0,1,500000}).elevation_deg-east.elevation_deg)<1e-8,
          "Planetarium lost the configured ground observer");
}

void celestial_references() {
    using datapump::satellite::Site;
    // Independent USNO altitude and azimuth checks. See planetarium-bodies.md.
    auto near=[](Pointing::Look a,double az,double el) {
        return std::abs(a.azimuth_deg-az)<.45&&std::abs(a.elevation_deg-el)<.45;
    };
    const auto texas=sky_bodies({32.976292,-96.582335,156},1712601792.5);
    const auto sf=sky_bodies({37.76,-122.44,0},1741924542.);
    check(texas&&near(texas->sun,188.8,64.4)&&near(texas->moon,188.8,64.4)&&texas->illuminated<.001&&
          sf&&near(sf->moon,103.3,21.1)&&sf->sun.elevation_deg<0&&sf->illuminated>.999,
          "Sun or Moon bearing, parallax or phase disagrees with USNO eclipse circumstances");
    check(!sky_bodies({91,0,0},1712601792.5)&&!sky_bodies({},std::numeric_limits<double>::quiet_NaN()),
          "Invalid sky epoch or observer accepted");
    bool orion=false,dipper=false,crux=false;
    sky_figures({30,168.33232,0},946728000.,[&](const SkyFigure& f) {
        for(const auto& [a,b]:f.lines)check(a<f.stars.size()&&b<f.stars.size(),"Bad star index");
        if(f.name=="Orion")orion=f.stars.size()>=7&&near(f.stars.front().look,180.,67.407);
        if(f.name=="Big Dipper")dipper=f.stars.size()==7&&f.lines.size()==7;
    });
    sky_figures({-30,-93.81106,0},946728000.,[&](const SkyFigure& f) {
        if(f.name=="Southern Cross")crux=near(f.stars.front().look,180.,56.901);
    });
    check(orion&&dipper&&crux,"Lost the urban asterisms or the J2000 meridian");
    constexpr unsigned w=641,h=401;
    MapView sky;sky.sky=true;sky.follow_sky=false;
    sky.observer={30.5,-97.8,0};sky.azimuth_deg=130.;sky.pitch_deg=40;
    constexpr double night=1798257600.,day=1798308000.;
    const Pointing view(w,h,sky,{});
    const Planetarium dark(view,night,w,h),bright(view,day,w,h);
    check(dark.sun.z<0&&dark.stars.size()>=7&&
          std::ranges::any_of(dark.captions,[](auto c){return c.name=="Orion";})&&
          bright.sun.z>0&&bright.stars.empty(),"Local day, night or star visibility incorrect");
    // Geometric alt/az from independent 2025-01-01 00 UTC ephemerides.
    // See planetarium-planets.md for the source and rounding limits.
    constexpr double epoch=1735689600.;
    const Site greenwich{51.5,0,0};
    const auto planets=sky_planets(greenwich,epoch);
    check(near(planets[0].look,38.11,-55.91)&&near(planets[1].look,295.11,-35.17)&&
          near(planets[2].look,136.97,56.37)&&near(planets[3].look,227.92,52.80)&&
          near(planets[4].look,284.57,-21.25),"Bright-planet directions disagree with ephemerides");
    sky.observer=greenwich;sky.azimuth_deg=180.;sky.pitch_deg=50.;
    const Planetarium winter(Pointing(w,h,sky,{}),epoch,w,h);
    check(std::ranges::count_if(winter.captions,[](auto c){return c.planet;})==2&&
          std::ranges::any_of(winter.captions,[](auto c){return c.name=="Jupiter";})&&
          std::ranges::any_of(winter.captions,[](auto c){return c.name=="Mars";}),
          "Planetarium should show only Mars and Jupiter above this winter horizon");
    sky.observer={30.5,-97.8,0};
    // Point directly at each body and verify the disk reaches the actual bitmap.
    const auto body_at=[&](Site site,double utc,Pointing::Look a) {
        sky.observer=site;sky.azimuth_deg=a.azimuth_deg;sky.pitch_deg=a.elevation_deg;
        const auto map=render(satellite_map({},site,5,{},true,{},sky,utc),w,h,PixelFormat::rgb24,false);
        const auto c=rgb(map,w/2,h/2);
        return c[0]>210&&c[1]>210&&c[2]>150;
    };
    check(body_at(sky.observer,day,sky_bodies(sky.observer,day)->sun)&&
          body_at({37.76,-122.44,0},1741924542.,sf->moon)&&
          body_at(greenwich,epoch,planets[3].look),"Sun, full Moon or Jupiter missing from sky");
}

void pointing_rendering() {
    constexpr unsigned w=601,h=401;
    constexpr double utc=1800000010.;
    const datapump::satellite::Site home{30,-97,210};
    MapView compass;
    compass.observer=home;
    compass.compass=1;
    std::vector<MapSatellite> sat{{"RS-44",32,-95,800,true,true,2,
        {{30,-97,800000},{31,-96,810000},{32,-95,800000}}}};
    sat[0].coverage_rad=.35;
    auto colored=render(satellite_map(sat,home,5,{},true,{},compass,utc),w,h,PixelFormat::rgb24,false);
    auto blank=render(satellite_map({},home,5,{},true,{},MapView{.observer=home},utc),w,h,PixelFormat::rgb24,false);
    check(colored.pixels()!=blank.pixels(),"Regional satellite view omitted the active track");
    for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1}) {
        const auto source=satellite_map(sat,home,5,{},true,{},compass,utc);
        check(render(source,w,h,format,false).pixels()==render(source,w,h,format,true).pixels(),
              "Compass zoom changed across tiled map damage");
    }
    MapView north_view;north_view.observer=home;north_view.compass=0;
    const auto north_map=render(satellite_map(sat,home,5,{},true,{},north_view,utc),
                                w,h,PixelFormat::rgb24,false);
    check(north_map.pixels()!=colored.pixels(),"Compass dropdown did not rotate the regional map");

    // Only objects above the observer's horizon belong in the planetarium.
    const datapump::satellite::Site equator{0,0,100};
    MapView sky;sky.sky=true;sky.observer=equator;
    std::vector<MapSatellite> above{{"above",0,1,500,true,true,0,{{0,.5,500000},{0,1.5,500000}}}};
    std::vector<MapSatellite> hidden{{"below",0,30,500,true,true,0,{{0,29,500000},{0,30,500000}}}};
    const Pointing sky_camera(w,h,sky,above);
    const auto at=sky_camera.look({above[0].latitude_deg,above[0].longitude_deg,
                                   above[0].altitude_km*1000.});
    const auto marker=sky_camera.sky(at);
    check(at.elevation_deg>0&&satellite_hit(above,unsigned(std::lround(marker.x)),
          unsigned(std::lround(marker.y)),w,h,true,sky)==0,
          "Planetarium marker hit did not follow its topocentric sky position");
    check(!satellite_site(unsigned(w/2),unsigned(h/2),w,h,true,sky,above),
          "Planetarium click was treated as a ground coordinate");
    auto empty_sky=render(satellite_map({},equator,5,{},true,{},sky,utc),w,h,PixelFormat::rgb24,false);
    auto hidden_sky=render(satellite_map(hidden,equator,5,{},true,{},sky,utc),w,h,PixelFormat::rgb24,false);
    check(hidden_sky.pixels()==empty_sky.pixels(),"Below-horizon satellite appeared in the planetarium");
    MapView unknown;unknown.sky=true;
    const auto no_site=render(satellite_map(above,{},5,{},true,{},unknown,utc),w,h,PixelFormat::rgb24,false);
    const auto no_site_empty=render(satellite_map({}, {},5,{},true,{},unknown,utc),w,h,PixelFormat::rgb24,false);
    check(no_site.pixels()==no_site_empty.pixels()&&!satellite_hit(above,unsigned(marker.x),unsigned(marker.y),w,h,true,unknown),
          "A missing site created a spurious view from the equator");
    for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1}) {
        const auto source=satellite_map(above,equator,5,{},true,{},sky,utc);
        check(render(source,w,h,format,false).pixels()==render(source,w,h,format,true).pixels(),
              "Planetarium changed across tiled map damage");
    }
    auto sky_with_track=render(satellite_map(above,equator,5,{},true,{},sky,utc),w,h,PixelFormat::rgb24,false);
    auto sky_without_track=above;
    sky_without_track[0].track.clear();
    auto point_only=render(satellite_map(sky_without_track,equator,5,{},true,{},sky,utc),w,h,PixelFormat::rgb24,false);
    check(sky_with_track.pixels()!=point_only.pixels(),"Visible planetarium orbit arc was omitted");

    // A second of simulated time should alter the transparent on-map clock
    // while leaving the comparison window limited to its top-left overlay.
    const auto clock_a=render(satellite_map({},home,5,{},true,{},MapView{.observer=home},utc),
                              w,h,PixelFormat::rgb24,false);
    const auto clock_b=render(satellite_map({},home,5,{},true,{},MapView{.observer=home},utc+1),
                              w,h,PixelFormat::rgb24,false);
    bool clock_changed=false;
    const auto area=legacy_ui::map_viewport(w,h,true);
    for(unsigned y=area.y;y<area.y+24&&!clock_changed;++y)for(unsigned x=area.x;x<area.x+280;++x)
        if(rgb(clock_a,x,y)!=rgb(clock_b,x,y)){clock_changed=true;break;}
    check(clock_changed,"On-map clock did not track a one-second preview step");

    using legacy_ui::EarthDisk;
    check(legacy_ui::eye_offset(1,100)>0&&legacy_ui::eye_offset(-1,100)<0&&
          legacy_ui::eye_offset(1000,100)==2.5&&legacy_ui::eye_offset(-1000,100)==-2.5,
          "Anaglyph disparity was not signed and bounded");
    constexpr unsigned size=321;
    const EarthDisk disk{160,160,145,20,-30};
    auto relief_image=[&](double scale,bool stereo) {
        BitmapImage image(size,size,PixelFormat::rgb24);
        std::vector<unsigned char> row(size*3,7);
        for(unsigned y=0;y<size;++y) {
            std::fill(row.begin(),row.end(),7);
            legacy_ui::earth_row(disk,0,y,row,scale,stereo);
            image.blit(0,y,{size,1,row.size(),PixelFormat::rgb24,row.data()});
        }
        return image;
    };
    // At longitude 88° E, the north limb seen from 60° S crosses
    // Tibet. A visible raised summit must be connected to the globe.
    for(const bool stereo:{false,true}) {
        std::vector<unsigned char> row(3*size,7);
        bool space=false;
        for(int y=16;y>=0;--y) {
            std::fill(row.begin(),row.end(),7);
            legacy_ui::earth_row({160,160,145,-60,88},0,unsigned(y),row,50,stereo);
            const bool empty=row[480]==7&&row[481]==7&&row[482]==7;
            check(!space||empty,"Floating terrain beyond the globe edge");
            space|=empty;
            if(y==10)check(!space,"No mountain relief above the sea-level limb");
        }
        check(space,"Exaggerated terrain extends past the expected bound");
    }
    const auto relief_one=relief_image(1,false);
    const auto relief_many=relief_image(25,false);
    const auto plain=relief_image(10,false);
    const auto stereo=relief_image(10,true);
    check(relief_one.pixels()!=relief_many.pixels()&&stereo.pixels()!=plain.pixels(),
          "Terrain exaggeration or anaglyph globe rendering had no visible effect");
    MapView drag;
    drag.globe=true;
    drag.drag_from(MapView{.globe=true},20.,-28.,1.);
    const auto preview=satellite_map({},home,5,{},true,{},drag,utc);
    const auto quick=render(preview,w,h,PixelFormat::rgb24,false);
    check(drag.rotating&&quick.pixels()==render(preview,w,h,PixelFormat::rgb24,true).pixels()&&
          drag.finish_rotation()&&!drag.finish_rotation(),"Globe drag lost tiled sampling or failed to settle");
    const auto settled=satellite_map({},home,5,{},true,{},drag,utc);
    check(quick.pixels()!=render(settled,w,h,PixelFormat::rgb24,false).pixels(),
          "Globe preview did not return to detailed rendering");
    // Also exercise partial rows within a single land-bearing eye pair.
    const auto tiles=render(BitmapSource([&](const BitmapRequest& req,const BitmapSink& sink,bool) {
        for(unsigned y=req.damage.y;y<req.damage.y+req.damage.height;++y) {
            std::vector<unsigned char> row(req.damage.width*3,7);
            legacy_ui::earth_row(disk,req.damage.x,y,row,10,true);
            sink(req.damage.x,y,{req.damage.width,1,row.size(),PixelFormat::rgb24,row.data()});
        }
    }),size,size,PixelFormat::rgb24,true);
    check(tiles.pixels()==stereo.pixels(),"Stereo globe had seams across partial damage");

}
}
int main() {
    try {
        globe();
        solar_shading();
        pointing_geometry();
        celestial_references();
        pointing_rendering();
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
