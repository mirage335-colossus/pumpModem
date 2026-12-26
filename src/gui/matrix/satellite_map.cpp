#include "satellite_map.hpp"
#include "planetarium.hpp"
#include "datapump/satellite/station_time.hpp"
#include "../legacy/world_map.hpp"
#include "datapump/satellite/illumination.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <utility>

namespace datapump::gui::matrix_ui {
namespace {
constexpr double rad=std::numbers::pi/180.;
constexpr auto max_satellites=SatelliteGlobe::max_satellites,max_track=SatelliteGlobe::max_track;
using Point=MapPoint3;
struct Rect:legacy_ui::MapViewport {
    const SatelliteGlobe* globe;
    const Pointing* local=nullptr;
    bool sky() const {return local&&local->sky_view;}
    bool wraps() const {return !globe&&!local;}
};
Rect viewport(unsigned w,unsigned h,bool expanded,const SatelliteGlobe& camera,const Pointing* local) {
    if(local)return {{0,0,w,h},nullptr,local};
    if(camera.surface.radius>0)return {{0,0,w,h},&camera};
    return {legacy_ui::map_viewport(w,h,expanded),nullptr};
}
struct Color {double r,g,b;};
constexpr Color dark{10,18,28},white{246,249,252},cyan{106,217,249};
constexpr Color red{255,95,94},yellow{255,212,82},green{71,224,129};
constexpr Color site_amber{255,170,72};
constexpr Color reception_violet{235,147,255};
constexpr double earth_km=6371.,km_per_mile=1.609344;
constexpr double reception_earth_km=6371.0088;
Color blend(Color a,Color b,double t) {
    t=std::clamp(t,0.,1.);
    return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};
}
unsigned char byte(double v) {return static_cast<unsigned char>(std::lround(std::clamp(v,0.,255.)));}
// The twilight band is a visual approximation to atmospheric scattering.
// Keep the night side legible and paint overlays after the illumination.
Color sunlight(Color surface,double cosine,double coverage=1.) {
    const double t=std::clamp((cosine+.105)/.21,0.,1.); // civil twilight
    const double daylight=t*t*(3.-2.*t);
    const Color night{surface.r*.38+2.,surface.g*.43+4.,surface.b*.53+9.};
    return blend(surface,night,(1.-daylight)*coverage);
}
struct DiskSun {double east,north,forward;};
DiskSun disk_sun(const legacy_ui::EarthDisk& disk,const satellite::SolarDirection& sun) {
    const double lat=disk.latitude_deg*rad,lon=disk.longitude_deg*rad;
    const double sl=std::sin(lat),cl=std::cos(lat),so=std::sin(lon),co=std::cos(lon);
    const double meridian=sun.x*co+sun.y*so;
    return {-sun.x*so+sun.y*co,-sl*meridian+cl*sun.z,cl*meridian+sl*sun.z};
}
Color illuminate_disk(Color p,const legacy_ui::EarthDisk& disk,DiskSun sun,unsigned x,unsigned y) {
    if(!(disk.radius>0))return p;
    const double dx=double(x)-disk.x,dy=disk.y-double(y),r=disk.radius;
    // Relief can project beyond sea level. Shade its silhouette with the
    // grazing normal as well, without painting a second disk into space.
    if((p.r==7&&p.g==15&&p.b==26)||dx*dx+dy*dy>(1.1*r+3.)*(1.1*r+3.))return p;
    const double distance=std::sqrt(dx*dx+dy*dy);
    const double coverage=std::min(1.,std::numbers::pi*r*r);
    // Clamp the antialiased limb to the surface normal at the horizon.
    const double scale=std::max(r,distance),east=dx/scale,north=dy/scale;
    const double forward=std::sqrt(std::max(0.,1.-east*east-north*north));
    return sunlight(p,east*sun.east+north*sun.north+forward*sun.forward,coverage);
}
// Only coastlines, relief and stereo depend on the camera alone. Keep one
// bounded background per painting thread. Never cache sunlight, station
// marks, tracks or clock, and render partial damage directly on a miss.
void globe_row(const SatelliteGlobe& camera,Rect r,double terrain,bool stereo,
               unsigned left,unsigned y,std::span<unsigned char> pixels) {
    struct Key {
        legacy_ui::EarthDisk orbit,surface;
        unsigned width,height;
        double terrain;
        bool stereo;
        bool operator==(const Key&) const = default;
    };
    struct Cache {
        Key key{};
        std::vector<unsigned char> bytes,valid;
    };
    static thread_local Cache cache;
    const Key key{camera.orbit,camera.surface,r.width,r.height,terrain,stereo};
    const auto stride=3*r.width;
    if(key==cache.key&&cache.valid[y]) {
        std::copy_n(cache.bytes.data()+stride*y+3*left,pixels.size(),pixels.data());
        return;
    }
    legacy_ui::earth_row(camera.orbit,left,y,pixels,terrain,stereo);
    if(camera.split)legacy_ui::earth_row(camera.surface,left,y,pixels,terrain,stereo);
    if(pixels.size()!=stride||std::size_t(stride)*r.height>8*1024*1024)return;
    if(key!=cache.key) {
        if(cache.bytes.size()!=stride*r.height)
            cache.bytes=std::vector<unsigned char>(stride*r.height);
        cache.valid.assign(r.height,0);
        cache.key=key;
    }
    std::copy(pixels.begin(),pixels.end(),cache.bytes.data()+stride*y);
    cache.valid[y]=1;
}
// While dragging, sample the Earth on a coarse, globally aligned grid.
// Orbit geometry, picking, text and mouse coordinates stay at native scale.
// The preview is local to a paint and cannot evict the settled background.
struct GlobePreview {
    unsigned step,previous=~0u;
    std::vector<unsigned char> samples;

    void paint(const SatelliteGlobe& camera,unsigned left,unsigned y,std::span<unsigned char> row) {
        const unsigned x0=left/step;
        if(previous!=y/step) {
            previous=y/step;
            const auto size=(left+row.size()/3-1)/step+1-x0;
            samples.resize(size*3);
            for(std::size_t i=0;i<size;++i) {
                samples[i*3]=7;samples[i*3+1]=15;samples[i*3+2]=26;
            }
            auto earth=[&](legacy_ui::EarthDisk disk) {
                disk.x=(disk.x+.5)/step-.5;disk.y=(disk.y+.5)/step-.5;
                disk.radius/=step;
                legacy_ui::earth_row(disk,x0,previous,samples,0.,false);
            };
            earth(camera.orbit);
            if(camera.split)earth(camera.surface);
        }
        for(unsigned i=0;i<row.size()/3;++i)
            std::copy_n(samples.data()+3*((left+i)/step-x0),3,row.data()+3*i);
    }
};

bool valid(double lat,double lon) {
    return std::isfinite(lat)&&std::isfinite(lon)&&lat>=-90&&lat<=90&&lon>=-180&&lon<=180;
}
Point project(Rect r,double lat,double lon) {
    if(r.local)return r.local->project(lat,lon);
    if(r.globe)return r.globe->project(r.globe->surface,lat,lon);
    return {r.x+(lon+180)*(r.width-1)/360.,r.y+(90-lat)*(r.height-1)/180.};
}
bool inside(Rect r,int x,int y) {
    return r.width&&x>=static_cast<int>(r.x)&&y>=static_cast<int>(r.y)&&
        x<static_cast<int>(r.x+r.width)&&y<static_cast<int>(r.y+r.height);
}
Color status(int evidence) {return evidence<0?cyan:evidence>=2?green:evidence==1?yellow:red;}
struct Segment {
    Point a,b;
    Color color;
    double opacity;
    double half_width=1.;
    bool elevated=false;
    int eye=0;
};
// Project the orbital arcs and geographic rings for the same two eyes as
// the Earth. Text and selection symbols stay at their central hit positions.
void stereo_lines(std::vector<Segment>& lines,const SatelliteGlobe& camera) {
    const auto count=lines.size();
    lines.reserve(count*2);
    for(std::size_t i=0;i<count;++i) {
        auto& red_eye=lines[i];
        const double radius=red_eye.elevated?camera.orbit.radius:camera.surface.radius;
        const double a=legacy_ui::eye_offset(red_eye.a.z,radius);
        const double b=legacy_ui::eye_offset(red_eye.b.z,radius);
        if(a==0&&b==0)continue;
        auto cyan_eye=red_eye;
        red_eye.a.x+=a;red_eye.b.x+=b;red_eye.eye=1;
        cyan_eye.a.x-=a;cyan_eye.b.x-=b;cyan_eye.eye=-1;
        lines.push_back(cyan_eye);
    }
}
void segment(std::vector<Segment>& out,Rect r,Point a,Point b,Color color,double opacity,
             double half_width=1.) {
    if(r.local&&!r.sky()) {
        // Azimuth is discontinuous at the antipode. Never connect its two
        // branches across the middle of a selected regional footprint.
        if(std::hypot(b.x-a.x,b.y-a.y)<std::numbers::pi*r.local->scale)
            out.push_back({a,b,color,opacity,half_width});
        return;
    }
    if(r.globe||r.sky()) {
        if(r.sky()&&(a.z==-180||b.z==-180))return;
        // Surface arcs stop at the apparent horizon. A footprint may be
        // partially visible even when the spacecraft itself is hidden.
        if(a.z<0&&b.z<0)return;
        if((a.z<0)!=(b.z<0)) {
            const auto t=a.z/(a.z-b.z);
            (a.z<0?a:b)=Point{std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),0};
        }
        out.push_back({a,b,color,opacity,half_width});
        return;
    }
    // Shortest longitude difference. Duplicate a crossing at the opposite
    // edge so that no line crosses the entire map at the date line.
    const double period=r.width-1.;
    if(b.x-a.x>period/2)b.x-=period;
    if(a.x-b.x>period/2)b.x+=period;
    for(const double offset:{-period,0.,period}) {
        Point c{a.x+offset,a.y},d{b.x+offset,b.y};
        if(std::max(c.x,d.x)<r.x-1.||std::min(c.x,d.x)>r.x+period+1.)continue;
        out.push_back({c,d,color,opacity,half_width});
    }
}
struct RadiusDisplay {
    bool geographic=false,symbol=false;
    unsigned steps=0;
};
RadiusDisplay radius_display(Rect r,const satellite::Site& site,unsigned miles) {
    if(r.sky()||!r.width||!r.height||miles<=5||!valid(site.latitude_deg,site.longitude_deg))return {};
    const double distance=miles*km_per_mile/earth_km;
    if(distance>=std::numbers::pi)return {};
    if(r.local)return {distance*r.local->scale>=8,distance*r.local->scale<8,180};
    // Estimate projected extent in pixels. Small circles receive a clearly
    // symbolic marker around the station, with the actual radius in the label.
    if(r.globe) {
        const double extent=std::sin(distance)*r.globe->surface.radius;
        return {extent>=8,extent<8,180};
    }
    const double dy=distance/rad*(r.height-1)/180.;
    const double cos_lat=std::abs(std::cos(site.latitude_deg*rad));
    const double dlon=cos_lat<=std::sin(distance)?std::numbers::pi:
        std::asin(std::clamp(std::sin(distance)/cos_lat,-1.,1.));
    const double dx=dlon*(r.width-1)/(2*std::numbers::pi);
    const double extent=std::max(dx,dy);
    if(extent<8.)return {false,true,0};
    return {true,std::min(dx,dy)<8.,
            static_cast<unsigned>(std::clamp(std::ceil(2*std::numbers::pi*extent/2),32.,360.))};
}
// Great-circle destination. The vector basis stays defined at either pole,
// where longitude is arbitrary.
auto circle_points(Rect r,double latitude,double longitude,double distance) {
    const double lat=latitude*rad,lon=longitude*rad;
    const double cl=std::cos(lat),sl=std::sin(lat),co=std::cos(lon),so=std::sin(lon);
    const double cd=std::cos(distance),sd=std::sin(distance);
    return [=](double bearing) {
        const double north=std::cos(bearing)*sd,east=std::sin(bearing)*sd;
        const double x=cl*co*cd-sl*co*north-so*east;
        const double y=cl*so*cd-sl*so*north+co*east;
        const double z=sl*cd+cl*north;
        return project(r,std::atan2(z,std::hypot(x,y))/rad,std::atan2(y,x)/rad);
    };
}
void site_radius(std::vector<Segment>& out,Rect r,const satellite::Site& site,unsigned miles,
                 unsigned steps) {
    if(miles<=5||!valid(site.latitude_deg,site.longitude_deg))return;
    const double distance=miles*km_per_mile/earth_km;
    if(distance>=std::numbers::pi||!steps)return;
    const auto point=circle_points(r,site.latitude_deg,site.longitude_deg,distance);
    // Two strokes keep the selected area distinct from orbital tracks and
    // footprints even on a monochrome display. The seam is split by segment().
    for(const bool outline:{true,false}) {
        Point previous=point(0);
        for(unsigned i=1;i<=steps;++i) {
            const Point next=point(i*2*std::numbers::pi/steps);
            segment(out,r,previous,next,outline?dark:site_amber,
                    outline?1.:.98,outline?2.2:1.);
            previous=next;
        }
    }
}
void reception_radius(std::vector<Segment>& out,Rect r,const MapReception& reception) {
    const auto& site=reception.center;
    if(!reception.radius_miles||!valid(site.latitude_deg,site.longitude_deg))return;
    const double distance=reception.radius_miles*km_per_mile/reception_earth_km;
    if(distance>=std::numbers::pi)return;
    const auto point=circle_points(r,site.latitude_deg,site.longitude_deg,distance);
    // A dashed violet outline identifies the scheduled receiver region.
    // segment() splits the line at the date line.
    constexpr int steps=240;
    for(const bool outline:{true,false}) {
        Point previous=point(0);
        for(int i=1;i<=steps;++i) {
            const Point next=point(i*2*std::numbers::pi/steps);
            if((i-1)%10<6)
                segment(out,r,previous,next,outline?dark:reception_violet,
                        outline?1.:.98,outline?2.2:1.);
            previous=next;
        }
    }
}
double footprint_pixels(Rect r,const MapSatellite& s) {
    if(!(s.coverage_rad>0&&s.coverage_rad<=std::numbers::pi/2))return 0;
    if(r.local)return s.coverage_rad*r.local->scale;
    if(r.globe)return std::sin(s.coverage_rad)*r.globe->surface.radius;
    return s.coverage_rad*std::min((r.width-1.)/2,r.height-1.)/std::numbers::pi;
}
void footprint(std::vector<Segment>& out,Rect r,const MapSatellite& s) {
    const auto extent=footprint_pixels(r,s);
    if(!(extent>0))return;
    const auto point=circle_points(r,s.latitude_deg,s.longitude_deg,s.coverage_rad);
    // Separate the geographic ring from tracks and coastlines. A fixed
    // count of tiny dashes would blend into a solid stroke at small sizes.
    const int dashes=std::clamp(int(std::round(2*std::numbers::pi*extent/10)),4,24);
    for(const bool outline:{true,false}) {
        Point prev=point(0);
        for(int i=1;i<=120;++i) {
            const Point next=point(i*2*std::numbers::pi/120);
            if(!s.relay_off||((i-1)*dashes)%120<72)
                segment(out,r,prev,next,outline?dark:s.active?cyan:Color{178,237,211},
                        outline?(s.enabled?.85:.34):(s.enabled?.88:.22),outline?1.7:.9);
            prev=next;
        }
    }
}
// A compact 5 by 7 font for labels, stored as five column bitmaps.
std::array<unsigned char,5> glyph(char c) {
    static constexpr std::array<std::array<unsigned char,5>,26> letters{{
      {{0x7e,0x11,0x11,0x11,0x7e}},{{0x7f,0x49,0x49,0x49,0x36}},
      {{0x3e,0x41,0x41,0x41,0x22}},{{0x7f,0x41,0x41,0x22,0x1c}},
      {{0x7f,0x49,0x49,0x49,0x41}},{{0x7f,0x09,0x09,0x09,0x01}},
      {{0x3e,0x41,0x49,0x49,0x7a}},{{0x7f,0x08,0x08,0x08,0x7f}},
      {{0x00,0x41,0x7f,0x41,0x00}},{{0x20,0x40,0x41,0x3f,0x01}},
      {{0x7f,0x08,0x14,0x22,0x41}},{{0x7f,0x40,0x40,0x40,0x40}},
      {{0x7f,0x02,0x0c,0x02,0x7f}},{{0x7f,0x04,0x08,0x10,0x7f}},
      {{0x3e,0x41,0x41,0x41,0x3e}},{{0x7f,0x09,0x09,0x09,0x06}},
      {{0x3e,0x41,0x51,0x21,0x5e}},{{0x7f,0x09,0x19,0x29,0x46}},
      {{0x46,0x49,0x49,0x49,0x31}},{{0x01,0x01,0x7f,0x01,0x01}},
      {{0x3f,0x40,0x40,0x40,0x3f}},{{0x1f,0x20,0x40,0x20,0x1f}},
      {{0x3f,0x40,0x38,0x40,0x3f}},{{0x63,0x14,0x08,0x14,0x63}},
      {{0x07,0x08,0x70,0x08,0x07}},{{0x61,0x51,0x49,0x45,0x43}}
    }};
    static constexpr std::array<std::array<unsigned char,5>,10> digits{{
      {{0x3e,0x51,0x49,0x45,0x3e}},{{0x00,0x42,0x7f,0x40,0x00}},
      {{0x42,0x61,0x51,0x49,0x46}},{{0x21,0x41,0x45,0x4b,0x31}},
      {{0x18,0x14,0x12,0x7f,0x10}},{{0x27,0x45,0x45,0x45,0x39}},
      {{0x3c,0x4a,0x49,0x49,0x30}},{{0x01,0x71,0x09,0x05,0x03}},
      {{0x36,0x49,0x49,0x49,0x36}},{{0x06,0x49,0x49,0x29,0x1e}}
    }};
    if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
    if(c>='A'&&c<='Z')return letters[c-'A'];
    if(c>='0'&&c<='9')return digits[c-'0'];
    if(c==':')return {{0,0x36,0x36,0,0}};
    if(c=='.')return {{0,0x60,0x60,0,0}};
    if(c=='/')return {{0x40,0x30,0x08,0x06,0x01}};
    if(c=='-')return {{0x08,0x08,0x08,0x08,0x08}};
    if(c=='+')return {{0x08,0x08,0x3e,0x08,0x08}};
    return {};
}
struct Label {
    int x,y;
    std::string name;
    Color color;
    bool station=false;
    int scale=1;
    bool outline=false;
    int width() const {return int(name.size())*6*scale+4;}
    int height() const {return 7*scale+4;}
};
void paint_label(const Label& l,unsigned left,unsigned y,std::vector<Color>& row) {
    const int yy=int(y)-l.y;
    if(yy<0||yy>=l.height())return;
    const auto ink=[&](int x,int y) {
        if(x<0||y<0||y>=7*l.scale)return false;
        x/=l.scale;
        return x/6<int(l.name.size())&&x%6<5&&(glyph(l.name[x/6])[x%6]&(1U<<(y/l.scale)));
    };
    const int end=std::min(int(left+row.size()),l.x+l.width());
    for(int x=std::max(int(left),l.x);x<end;++x) {
        auto& p=row[x-left];
        const int gx=x-l.x-2,gy=yy-2;
        if(!l.outline)p=blend(p,dark,.86);
        if(ink(gx,gy))p=blend(p,l.station?l.color:white,l.outline?.88:.97);
        else if(l.outline) {
            bool edge=false;
            for(int j=-1;j<=1&&!edge;++j)for(int i=-1;i<=1;++i)if(ink(gx+i,gy+j)){edge=true;break;}
            if(edge)p=blend(p,{0,0,0},.84);
        }
    }
}
bool overlap(int x,int y,int w,int h,const Label& l) {
    return x<l.x+l.width()&&x+w>l.x&&y<l.y+l.height()&&y+h>l.y;
}
// A geographic compass rose stays in the corner of the regional map.
void compass_rose(const Pointing& camera,Rect r,std::vector<Segment>& lines,std::vector<Label>& labels) {
    if(r.height<95||r.width<110)return;
    auto tick=[&](double az,double distance) {
        const double theta=(az-camera.bearing_deg)*rad;
        return Point{r.width-45.+distance*std::sin(theta),45.-distance*std::cos(theta)};
    };
    for(int i=0;i<360;i+=5) {
        lines.push_back({tick(i,25),tick(i+5,25),cyan,.8,.9});
        if(i%45)continue;
        lines.push_back({tick(i,0),tick(i,25),i?white:cyan,.74,.55});
        const auto text=MapView::bearings[i/45];
        const auto p=tick(i,37);
        labels.push_back({int(std::lround(p.x))-int(text.size())*3-2,
                          int(std::lround(p.y))-5,std::string(text),i?white:cyan,true,1,true});
    }
}

void sky_guides(const Pointing& camera,const Planetarium& scene,Rect r,
                std::vector<Segment>& lines,std::vector<Label>& labels) {
    for(const auto& [a,b]:scene.outlines)segment(lines,r,a,b,{166,202,255},.36,.6);
    // The horizon and elevation guides rotate with the observer. Keep the
    // displayed bearings absolute, even while tracking a moving target.
    for(double el:{0.,30.,60.}) {
        auto previous=camera.sky({0,el});
        for(int i=1;i<=360;++i) {
            auto next=camera.sky({double(i),el});
            if(!el||i%4<2)segment(lines,r,previous,next,cyan,el?.23:.86,el?.5:.9);
            previous=next;
        }
    }
    if(r.width<140||r.height<75)return;
    auto label=[&](Point p,std::string text,Color color) {
        const int w=int(text.size())*6+4,x=int(std::lround(p.x))-w/2,y=int(std::lround(p.y))-5;
        if(p.z>=0&&inside(r,x,y)&&inside(r,x+w-1,y+10)&&
           !std::ranges::any_of(labels,[&](const Label& l){return overlap(x,y,w,11,l);}))
            labels.push_back({x,y,std::move(text),color,true,1,true});
    };
    for(int i=0;i<360;i+=5) {
        const auto horizon=camera.sky({double(i),0});
        const auto tip=camera.sky({double(i),i%15==0?2.5:1.});
        segment(lines,r,horizon,tip,white,.75,.6);
        if(i%15||(i%45&&camera.focal<150.))continue;
        auto where=horizon;
        where.y+=12.;
        const auto direction=i%45?"":std::string(MapView::bearings[i/45])+" ";
        label(where,direction+std::to_string(i),i%45?Color{154,187,203}:white);
    }
    for(double el:{30.,60.})label(camera.sky({camera.bearing_deg-36.,el}),
        std::to_string(int(el)),cyan);
}
struct Marker {Point p;Color color;bool active,enabled;std::size_t index;bool subpoint=false;};
std::vector<Marker> markers(std::span<const MapSatellite> sats,Rect r) {
    std::vector<Marker> out;
    if(!r.width)return out;
    for(std::size_t i=0;i<std::min(sats.size(),max_satellites);++i) {
        const auto& s=sats[i];
        if(!valid(s.latitude_deg,s.longitude_deg))continue;
        if(r.sky()) {
            if(!SatelliteGlobe::altitude_valid(s.altitude_km))continue;
            const auto look=r.local->look({s.latitude_deg,s.longitude_deg,s.altitude_km*1000.});
            const auto p=r.local->sky(look);
            if(p.z>=0&&p.x>=0&&p.y>=0&&p.x<r.width&&p.y<r.height)
                out.push_back({p,status(s.evidence),s.active,s.enabled,i});
            continue;
        }
        const auto ground=project(r,s.latitude_deg,s.longitude_deg);
        if(r.local&&(ground.x<0||ground.y<0||ground.x>=r.width||ground.y>=r.height))continue;
        if(!r.globe)out.push_back({ground,status(s.evidence),s.active,s.enabled,i});
        else if(SatelliteGlobe::altitude_valid(s.altitude_km)) {
            const auto p=r.globe->project(r.globe->orbit,s.latitude_deg,s.longitude_deg,s.altitude_km);
            if(r.globe->visible(p))out.push_back({p,status(s.evidence),s.active,s.enabled,i});
            if(r.globe->split&&ground.z>=0)
                out.push_back({ground,status(s.evidence),s.active,s.enabled,i,true});
        }
    }
    return out;
}
// Most track segments touch only a handful of rows. Bin them in paint
// order, with at most 64 bands even for unusually tall displays.
struct SegmentBands {
    unsigned rows;
    std::vector<std::vector<const Segment*>> bands;
    SegmentBands(const std::vector<Segment>& lines,unsigned height)
        :rows(std::max(12u,(height+63)/64)),bands((height+rows-1)/rows) {
        for(const auto& s:lines) {
            const auto reach=s.half_width+.5;
            const auto first=std::max(0.,std::min(s.a.y,s.b.y)-reach);
            const auto last=std::min(double(height-1),std::max(s.a.y,s.b.y)+reach);
            if(!(first<=last))continue;
            for(unsigned i=unsigned(first)/rows;i<=unsigned(last)/rows;++i)bands[i].push_back(&s);
        }
    }
    const auto& at(unsigned y) const {return bands[y/rows];}
};

void draw_segment(const Segment& s,unsigned y,unsigned left,unsigned width,Rect r,std::vector<Color>& row) {
    const double reach=s.half_width+.5;
    if(y<std::min(s.a.y,s.b.y)-reach||y>std::max(s.a.y,s.b.y)+reach)return;
    const double dx=s.b.x-s.a.x,dy=s.b.y-s.a.y,len=dx*dx+dy*dy;
    const int start=std::max({static_cast<int>(left),static_cast<int>(r.x),
                             static_cast<int>(std::floor(std::min(s.a.x,s.b.x)-reach))});
    const int end=std::min({static_cast<int>(left+width),static_cast<int>(r.x+r.width),
                            static_cast<int>(std::ceil(std::max(s.a.x,s.b.x)+reach))});
    for(int x=start;x<end;++x) {
        const double t=len?std::clamp(((x-s.a.x)*dx+(y-s.a.y)*dy)/len,0.,1.):0.;
        if(s.elevated&&std::lerp(s.a.z,s.b.z,t)<0) {
            const auto& disk=r.globe->orbit;
            if(std::hypot(x-disk.x,y-disk.y)<disk.radius)continue;
        }
        const double d=std::hypot(x-s.a.x-t*dx,y-s.a.y-t*dy);
        if(d>=reach)continue;
        auto& pixel=row[x-left];
        const auto c=blend(pixel,s.color,s.opacity*std::clamp(reach-d,0.,1.));
        if(s.eye>=0)pixel.r=c.r;
        if(s.eye<=0){pixel.g=c.g;pixel.b=c.b;}
    }
}
}

double visibility_radius(double h,double minimum_deg) {
    if(!(std::isfinite(h)&&h>0&&minimum_deg>=0&&minimum_deg<90))return 0;
    constexpr double radius=6371.;
    const double angle=minimum_deg*std::numbers::pi/180.;
    // The angle at Earth's center between the subpoint and a receiver
    // at the specified elevation, on the same sphere drawn by the map.
    return std::max(0.,std::acos(radius*std::cos(angle)/(radius+h))-angle);
}

std::optional<satellite::Site> satellite_site(unsigned x,unsigned y,unsigned width,unsigned height,bool expanded,
                                              MapView view,std::span<const MapSatellite> sats) {
    if(x>=width||y>=height||width>16384||height>16384||view.sky)return {};
    if(view.compass>=0)return Pointing(width,height,view,sats.first(std::min(sats.size(),max_satellites))).location(x,y);
    if(view.globe)return SatelliteGlobe(width,height,view,sats).location(x,y);
    const auto p=legacy_ui::map_location(x,y,width,height,expanded);
    if(!p)return {};
    return satellite::Site{p->latitude,p->longitude,0};
}
std::optional<std::size_t> satellite_hit(std::span<const MapSatellite> sats,unsigned x,unsigned y,
                                         unsigned width,unsigned height,bool expanded,MapView view) {
    if(x>=width||y>=height||width>16384||height>16384)return {};
    const SatelliteGlobe camera(width,height,view,sats);
    std::optional<Pointing> local;
    if(view.sky||view.compass>=0)local.emplace(width,height,view,sats.first(std::min(sats.size(),max_satellites)));
    const auto r=viewport(width,height,expanded,camera,local?&*local:nullptr);
    if(!inside(r,static_cast<int>(x),static_cast<int>(y)))return {};
    std::optional<std::size_t> best;
    double dist=12.;
    bool active=false;
    for(const auto& m:markers(sats,r)) {
        const double dx=std::abs(m.p.x-x),period=r.width-1.;
        const double d=std::hypot(!r.wraps()?dx:std::min(dx,std::abs(period-dx)),m.p.y-y);
        if(d<dist-1e-6||(std::abs(d-dist)<1e-6&&m.active&&!active)) {
            dist=d;best=m.index;active=m.active;
        }
    }
    return best;
}

std::vector<satellite::Site> future_track(double utc,double period_seconds,
    const std::function<std::optional<satellite::Position>(double)>& project_position,MapView view) {
    std::vector<satellite::Site> track;
    if(view.sky) {
        // Include the approach as well as the continuation. Preserve gaps
        // when a fit is unavailable, instead of joining unrelated arcs.
        constexpr int side=120;
        track.reserve(2*side+1);
        for(int j=-side;j<=side;++j) {
            if(const auto p=project_position(utc+j*9.))
                track.push_back({p->latitude_deg,p->longitude_deg,p->altitude_km*1000.});
            else track.push_back({0,0,-1});
        }
        return track;
    }
    constexpr int subdivisions=120;
    const int steps=view.globe?subdivisions:90;
    const double dt=(view.globe?period_seconds:std::min(7200.,period_seconds))/subdivisions;
    track.reserve(steps+1);
    for(int j=0;j<=steps;++j) {
        // Earth turns during a revolution. Sample the actual endpoint
        // instead of joining the last point back to the current position.
        const double when=utc+(j==subdivisions?period_seconds:j*dt);
        if(const auto pos=project_position(when))
            track.push_back({pos->latitude_deg,pos->longitude_deg,pos->altitude_km*1000.});
    }
    return track;
}

BitmapSource satellite_map(std::vector<MapSatellite> sats,std::optional<satellite::Site> site,
                           unsigned radius_miles,std::span<const satellite::Site> decoded,bool expanded,
                           std::optional<MapReception> reception,MapView view,double utc) {
    if(sats.size()>max_satellites)sats.resize(max_satellites);
    for(auto& s:sats)if(s.track.size()>max_track)s.track.resize(max_track);
    // The presentation owns a bounded snapshot. The caller may replace its
    // observation history while a previous map frame is still being painted.
    constexpr std::size_t max_decoded=256;
    if(decoded.size()>max_decoded)decoded=decoded.last(max_decoded);
    std::vector<satellite::Site> stations(decoded.begin(),decoded.end());
    const auto sun=satellite::solar_direction(utc);
    auto clock=satellite::station_time(site.value_or(satellite::Site{0,0,0}),utc);
    if(const auto end=clock.find(" (UTC");end!=std::string::npos)clock.resize(end);
    else clock.clear();
    if(site)view.observer=*site;
    else if(view.sky)sats.clear(); // No local horizon until a station is set.
    return BitmapSource([sats=std::move(sats),site,radius_miles,stations=std::move(stations),expanded,reception,view,sun,utc,clock=std::move(clock)](const BitmapRequest& req,const BitmapSink& sink,bool preference) {
        const auto& d=req.damage;
        if(!req.width||!req.height||!d.width||!d.height||d.x>=req.width||d.y>=req.height)return;
        if(req.width>16384||req.height>16384)throw std::invalid_argument("Satellite map exceeds display bounds");
        const unsigned width=std::min(d.width,req.width-d.x),height=std::min(d.height,req.height-d.y);
        const SatelliteGlobe camera(req.width,req.height,view,sats);
        std::optional<Pointing> local;
        if(view.sky||view.compass>=0)local.emplace(req.width,req.height,view,sats);
        const auto r=viewport(req.width,req.height,expanded,camera,local?&*local:nullptr);
        const auto orbital_sun=sun&&r.globe?disk_sun(camera.orbit,*sun):DiskSun{};
        const auto surface_sun=sun&&r.globe?disk_sun(camera.surface,*sun):DiskSun{};
        // Precompute the equatorial projection once per column. Damage
        // rectangles use global coordinates so tiled paints match full paints.
        std::vector<double> solar_columns(width);
        if(sun&&r.wraps()&&r.width>1)for(unsigned i=0;i<width;++i) {
            const double lon=(-180.+360.*(double(d.x+i)-r.x)/(r.width-1))*rad;
            solar_columns[i]=sun->x*std::cos(lon)+sun->y*std::sin(lon);
        }
        const auto pins=markers(sats,r);
        std::vector<Segment> lines,rings;
        std::vector<Label> labels;
        if(!clock.empty()&&r.width>=clock.size()*6+14&&r.height>=22) {
            const bool clear_horizon=!r.sky()||r.width>=2*(clock.size()*12+55);
            const int size=clear_horizon&&r.width>=clock.size()*12+(local?105:30)&&r.height>=200?2:1;
            labels.push_back({int(r.x)+5,int(r.y)+5,clock,white,true,size,true});
        }
        std::optional<Planetarium> sky;
        if(r.sky()) {
            sky.emplace(*local,utc,r.width,r.height);
            if(r.width>=220&&r.height>=90) {
                const auto az=(std::lround(local->bearing_deg)+360)%360;
                const std::string pointing="TRUE AZ "+std::to_string(az)+"  EL "+std::to_string(std::lround(local->pitch_deg));
                labels.push_back({5,int(r.height)-17,site?pointing:"SET SELF POSITION",site?cyan:yellow,true,1,true});
            }
            // Reserve the readout before placing bearings in the same strip.
            sky_guides(*local,*sky,r,lines,labels);
        } else if(local)compass_rose(*local,r,lines,labels);
        const auto radius=site?radius_display(r,*site,radius_miles):RadiusDisplay{};
        // Project all points once per paint, including reception reports.
        const auto ground=[&](const satellite::Site& s)->std::optional<Point> {
            if(r.sky()||!valid(s.latitude_deg,s.longitude_deg))return {};
            const auto p=project(r,s.latitude_deg,s.longitude_deg);
            if(p.z<0||(r.local&&(p.x<0||p.y<0||p.x>=r.width||p.y>=r.height)))return {};
            return p;
        };
        const auto station=site?ground(*site):std::nullopt;
        const auto rx=reception?ground(reception->center):std::nullopt;
        std::vector<Point> dots;
        for(const auto& s:stations)if(const auto p=ground(s))dots.push_back(*p);
        if(r.width) {
            // An orbit can come into view while its pin is behind Earth.
            for(const auto& s:sats) {
                if(!valid(s.latitude_deg,s.longitude_deg)||
                   (r.globe&&!SatelliteGlobe::altitude_valid(s.altitude_km)))continue;
                if(!r.sky())footprint(rings,r,s);
                const auto color=s.active?cyan:Color{141,174,215};
                const auto alpha=s.active?.94:s.enabled?.48:.16;
                if(r.globe) {
                    const auto base=camera.project(camera.orbit,s.latitude_deg,s.longitude_deg);
                    const auto pin=camera.project(camera.orbit,s.latitude_deg,s.longitude_deg,s.altitude_km);
                    // A fine radial line identifies the direction of the
                    // subpoint, including in the separate orbital view.
                    if(camera.visible(pin))lines.push_back({base,pin,color,alpha*.62,.65,true});
                }
                std::optional<Point> prev;
                for(const auto& p:s.track) {
                    const double km=p.altitude_m/1000.;
                    if(!valid(p.latitude_deg,p.longitude_deg)||((r.globe||r.sky())&&!SatelliteGlobe::altitude_valid(km))) {
                        prev.reset();continue;
                    }
                    const auto next=r.sky()?local->sky(local->look(p)):r.globe?camera.project(camera.orbit,p.latitude_deg,p.longitude_deg,km):
                        project(r,p.latitude_deg,p.longitude_deg);
                    if(prev) {
                        if(r.globe)lines.push_back({*prev,next,color,alpha,.85,true});
                        else segment(lines,r,*prev,next,color,alpha);
                    }
                    prev=next;
                }
            }
            if(site&&radius.geographic)site_radius(lines,r,*site,radius_miles,radius.steps);
            if(!r.sky()&&reception)reception_radius(lines,r,*reception);
            // Place the station label first so satellite labels avoid it.
            // At the map seam, prefer the side that remains inside the map.
            if(station&&radius_miles>0) {
                const auto before=labels.size();
                const auto p=*station;
                const auto name=std::to_string(radius_miles)+" MI";
                const int w=static_cast<int>(name.size())*6+4;
                const int mx=static_cast<int>(std::lround(p.x)),my=static_cast<int>(std::lround(p.y));
                for(const auto& [x,y]:std::array<std::pair<int,int>,4>{{
                        {mx+12,my-5},{mx-w-12,my-5},{mx+10,my+8},{mx-w-10,my+8}}}) {
                    if(!inside(r,x,y)||!inside(r,x+w-1,y+10))continue;
                    if(std::ranges::any_of(labels,[&](const Label& l){return overlap(x,y,w,11,l);}))continue;
                    labels.push_back({x,y,name,site_amber,true});break;
                }
                // A small viewport may leave no room beside the marker.
                // Place a label within the map if its complete text fits.
                if(labels.size()==before&&int(r.width)>=w&&r.height>=11) {
                    const int x=std::clamp(mx-w/2,int(r.x),int(r.x+r.width)-w);
                    const int y=std::clamp(my+10,int(r.y),int(r.y+r.height)-11);
                    if(!std::ranges::any_of(labels,[&](const Label& l){return overlap(x,y,w,11,l);}))
                        labels.push_back({x,y,name,site_amber,true});
                }
            }
            if(rx) {
                const auto p=*rx;
                const int mx=static_cast<int>(std::lround(p.x)),my=static_cast<int>(std::lround(p.y));
                constexpr int w=16;
                for(const auto& [x,y]:std::array<std::pair<int,int>,4>{{
                        {mx+12,my-5},{mx-w-12,my-5},{mx+10,my+8},{mx-w-10,my+8}}}) {
                    if(!inside(r,x,y)||!inside(r,x+w-1,y+10))continue;
                    if(std::any_of(labels.begin(),labels.end(),[&](const Label& l){return overlap(x,y,w,11,l);}))continue;
                    labels.push_back({x,y,"RX",reception_violet,true});break;
                }
            }
            if(r.globe&&r.width>=155&&r.height>=50) {
                if(camera.split) {
                    const int x=camera.side_by_side?int(r.width/2)+6:6;
                    const int y=camera.side_by_side?5:int(r.height/2)+5;
                    labels.push_back({x,y,"SURFACE",cyan,true});
                    const double cut=camera.side_by_side?r.width*.5:r.height*.5;
                    if(camera.side_by_side)lines.push_back({{cut,0},{cut,double(r.height)},cyan,.25,.5});
                    else lines.push_back({{0,cut},{double(r.width),cut},cyan,.25,.5});
                    // At extreme scales the physical Earth disk can be
                    // subpixel. This small reference cross marks the origin.
                    const auto& d=camera.orbit;
                    if(d.radius<2.) {
                        lines.push_back({{d.x-3,d.y},{d.x+3,d.y},cyan,1.,.75});
                        lines.push_back({{d.x,d.y-3},{d.x,d.y+3},cyan,1.,.75});
                    }
                }
            }
            auto ordered=pins;
            std::stable_sort(ordered.begin(),ordered.end(),[](const Marker& a,const Marker& b) {
                if(a.active!=b.active)return a.active>b.active;
                return a.enabled>b.enabled;
            });
            std::vector<Point> labelled;
            for(const auto& m:ordered) {
                if(m.subpoint)continue;
                // Multiple transponder modes can share the same spacecraft.
                if(!r.wraps()&&std::ranges::any_of(labelled,[&](Point p) {
                    return p.x==m.p.x&&p.y==m.p.y&&p.z==m.p.z;
                }))continue;
                auto name=sats[m.index].name.substr(0,20);
                if(r.sky()) {
                    const auto& s=sats[m.index];
                    const auto a=local->look({s.latitude_deg,s.longitude_deg,s.altitude_km*1000.});
                    name=name.substr(0,name.find(' '))+" AZ "+std::to_string(std::lround(a.azimuth_deg)%360)+
                        " EL "+std::to_string(std::lround(a.elevation_deg));
                } else if(r.globe) {
                    // Keep the physical altitude legible at every scale.
                    name=name.substr(0,name.find(' '))+" "+std::to_string(std::lround(sats[m.index].altitude_km))+" KM";
                }
                if(name.empty())continue;
                const int w=static_cast<int>(name.size())*6+4;
                const int mx=static_cast<int>(std::lround(m.p.x)),my=static_cast<int>(std::lround(m.p.y));
                for(const auto& [x,y]:std::array<std::pair<int,int>,4>{{{mx+10,my-13},{mx-w-9,my-13},
                                                                       {mx+10,my+4},{mx-w-9,my+4}}}) {
                    if(!inside(r,x,y)||!inside(r,x+w-1,y+10))continue;
                    if(std::any_of(labels.begin(),labels.end(),[&](const Label& l){return overlap(x,y,w,11,l);}))continue;
                    if(camera.split&&(camera.side_by_side?x+w>int(req.width/2):y+11>int(req.height/2)))continue;
                    if(r.globe&&std::ranges::any_of(pins,[&](const Marker& other) {
                        return other.p.x>=x-6&&other.p.x<x+w+6&&other.p.y>=y-6&&other.p.y<y+17;
                    }))continue;
                    if(!r.wraps())labelled.push_back(m.p);
                    labels.push_back({x,y,std::move(name),m.color});break;
                }
            }
        }
        // Place sky reference names last. Pointing data always gets priority.
        if(sky&&r.width>=200) {
            const auto caption=[&](Point p,std::string_view text,Color color,double radius=0.) {
                if(p.z<0||p.x<0||p.x>=r.width||p.y<0||p.y>=r.height)return;
                const int w=int(text.size())*6+4,dx=int(std::lround(p.x)),dy=int(std::lround(p.y));
                const int gap=8+int(std::ceil(radius));
                // Try another side when a planet is near the horizon or
                // a satellite label. Keep all pointing marks unobscured.
                for(const auto& [x,y]:std::array<std::pair<int,int>,4>{{
                        {dx-w/2,dy+gap},{dx-w/2,dy-gap-11},{dx+gap,dy-5},{dx-gap-w,dy-5}}}) {
                    if(!inside(r,x,y)||!inside(r,x+w-1,y+10))continue;
                    if(std::ranges::any_of(labels,[&](const Label& l){return overlap(x,y,w,11,l);}))continue;
                    if(std::ranges::any_of(pins,[&](const Marker& m) {
                        return m.p.x>x-7&&m.p.x<x+w+7&&m.p.y>y-7&&m.p.y<y+18;
                    }))continue;
                    labels.push_back({x,y,std::string(text),color,true,1,true});
                    break;
                }
            };
            caption(sky->sun,"SUN",{255,228,158},sky->radius);
            caption(sky->moon,"MOON",white,sky->radius);
            for(const auto& c:sky->captions)caption(c.p,c.name,c.planet?Color{255,221,151}:Color{141,178,214});
        }
        const bool rgb=preference&&req.supports_rgb24&&!req.monochrome;
        if(rgb&&r.globe&&!view.rotating) {stereo_lines(lines,camera);stereo_lines(rings,camera);}
        const SegmentBands paths(lines,req.height),circles(rings,req.height);
        const auto format=req.monochrome?PixelFormat::mono1:rgb?PixelFormat::rgb24:PixelFormat::gray8;
        std::vector<unsigned char> out(pixel_row_bytes(width,format));
        std::vector<Color> row(width);
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        // Reuse the same coastline and projection as the legacy map. Request
        // RGB internally so the final conversion is identical for all hosts.
        BitmapRequest base{req.width,req.height,{d.x,d.y,width,height},1,false,true};
        const std::array offsets{-double(r.width-1),0.,double(r.width-1)};
        const auto wrap=std::span(offsets).subspan(r.wraps()?0:1,r.wraps()?3:1);
        auto paint_row=[&](unsigned left,unsigned y,PixelBlock block) {
            for(unsigned i=0;i<width;++i)row[i]={double(block.pixels[3*i]),double(block.pixels[3*i+1]),double(block.pixels[3*i+2])};
            if(r.width&&y>=r.y&&y<r.y+r.height) {
                if(sun) {
                    if(r.globe) {
                        for(unsigned i=0;i<width;++i) {
                            row[i]=illuminate_disk(row[i],camera.orbit,orbital_sun,left+i,y);
                            if(camera.split)row[i]=illuminate_disk(row[i],camera.surface,surface_sun,left+i,y);
                        }
                    } else if(r.wraps()&&r.height>1) {
                        const double lat=(90.-180.*(double(y)-r.y)/(r.height-1))*rad;
                        const double cl=std::cos(lat),sz=std::sin(lat)*sun->z;
                        for(unsigned i=0;i<width;++i)if(left+i>=r.x&&left+i<r.x+r.width)
                            row[i]=sunlight(row[i],cl*solar_columns[i]+sz);
                    }
                }
                for(const auto* line:paths.at(y))draw_segment(*line,y,left,width,r,row);
                auto marker=[&](Point m,Color color,bool active,bool enabled,bool station,double extent,bool backing) {
                    // On the inline map some real service radii are smaller
                    // than a pin. Fit the glyph inside them, never enlarge
                    // the geographic range to accommodate the symbol.
                    const double scale=extent>0?std::clamp((extent-1.25)/5.7,.45,1.):1.;
                    if(std::abs(m.y-y)>11)return;
                    for(const double ox:wrap) {
                        const double mx=m.x+ox,my=m.y;
                        const int start=std::max({int(left),int(r.x),int(std::floor(mx-11))});
                        const int end=std::min({int(left+width),int(r.x+r.width),int(std::ceil(mx+11))});
                        for(int x=start;x<end;++x) {
                            const double dx=x-mx,dy=y-my,dist=std::hypot(dx,dy);
                            auto& p=row[x-left];
                            const double strength=enabled||station?1.:.57;
                            if(backing) {
                                if(active&&(extent==0||extent>12)&&dist>8&&dist<11)
                                    p=blend(p,cyan,strength*std::clamp(1.5-std::abs(dist-9.5),0.,1.));
                                if(dist<8)p=blend(p,dark,strength*std::clamp(8.-dist,0.,1.));
                                continue;
                            }
                            // The x and plus remain distinguishable without color.
                            const bool cross=station?(std::abs(dx)+std::abs(dy)<5):
                                color.r==red.r&&color.g==red.g?
                                  (std::abs(std::abs(dx)-std::abs(dy))<std::max(.85,1.2*scale)&&dist<5.7*scale):
                                  (std::min(std::abs(dx),std::abs(dy))<std::max(.8,1.35*scale)&&dist<5.7*scale);
                            if(cross)p=blend(p,color,strength);
                        }
                    }
                };
                const auto satellites=[&](bool backing) {
                    for(const bool active:{false,true})for(const auto& m:pins)
                        if(m.active==active)marker(m.p,m.color,m.active,m.enabled,false,
                                                  r.globe&&!m.subpoint?0:footprint_pixels(r,sats[m.index]),backing);
                };
                satellites(true);
                if(station)
                    marker(*station,white,false,true,true,0,true);
                for(const auto* ring:circles.at(y))draw_segment(*ring,y,left,width,r,row);
                for(const auto& l:labels)if(!l.outline)paint_label(l,left,y,row);
                satellites(false);
                if(station) {
                    const auto p=*station;
                    if(radius.symbol) {
                        // A symbolic ring denotes a radius smaller than the
                        // map can resolve. Its size is not a geographic scale.
                        for(const double ox:wrap) {
                            const int start=std::max({int(left),int(r.x),int(std::floor(p.x+ox-12))});
                            const int end=std::min({int(left+width),int(r.x+r.width),int(std::ceil(p.x+ox+12))});
                            for(int x=start;x<end;++x) {
                                const double d=std::abs(std::hypot(x-p.x-ox,y-p.y)-9.5);
                                if(d<2.5)row[x-left]=blend(row[x-left],dark,std::clamp(2.5-d,0.,1.));
                                if(d<1.3)row[x-left]=blend(row[x-left],site_amber,std::clamp(1.3-d,0.,1.));
                            }
                        }
                    }
                    marker(p,white,false,true,true,0,false);
                }
                // Recent decoded locations are small green dots, distinct
                // from the plus and cross used for spacecraft evidence.
                const auto center=station.value_or(Point{-1e6,-1e6});
                for(const auto& p:dots) {
                    if(std::abs(p.y-y)>5)continue;
                    for(const double ox:wrap) {
                        const int start=std::max({int(left),int(r.x),int(std::floor(p.x+ox-5))});
                        const int end=std::min({int(left+width),int(r.x+r.width),int(std::ceil(p.x+ox+5))});
                        for(int x=start;x<end;++x) {
                            if(std::abs(x-center.x)+std::abs(y-center.y)<2.5)continue;
                            const double d=std::hypot(x-p.x-ox,y-p.y);
                            auto& pixel=row[x-left];
                            if(d<3.5)pixel=blend(pixel,dark,std::clamp(3.5-d,0.,1.));
                            if(d<2.5)pixel=blend(pixel,green,std::clamp(2.5-d,0.,1.));
                        }
                    }
                }
                if(rx) {
                    const auto p=*rx;
                    if(std::abs(p.y-y)<=11) {
                        // A hollow diamond leaves an overlapping station
                        // marker visible. Duplicate at the map seam.
                        for(const double ox:wrap) {
                            const int start=std::max({int(left),int(r.x),int(std::floor(p.x+ox-11))});
                            const int end=std::min({int(left+width),int(r.x+r.width),int(std::ceil(p.x+ox+11))});
                            for(int x=start;x<end;++x) {
                                const double d=std::abs(std::abs(x-p.x-ox)+std::abs(y-p.y)-7.5);
                                auto& pixel=row[x-left];
                                if(d<2.5)pixel=blend(pixel,dark,std::clamp(2.5-d,0.,1.));
                                if(d<1.35)pixel=blend(pixel,reception_violet,std::clamp(1.35-d,0.,1.));
                            }
                        }
                    }
                }
            }
            for(const auto& l:labels)if(l.outline)paint_label(l,left,y,row);
            std::fill(out.begin(),out.end(),0);
            for(unsigned i=0;i<width;++i) {
                const auto p=row[i];
                if(format==PixelFormat::rgb24) {
                    out[3*i]=byte(p.r);out[3*i+1]=byte(p.g);out[3*i+2]=byte(p.b);
                } else {
                    const auto gray=byte(.2126*p.r+.7152*p.g+.0722*p.b);
                    if(format==PixelFormat::gray8)out[i]=gray;
                    else if(gray>=bayer[y%4][(left+i)%4]*16+8)
                        out[i/8]|=static_cast<unsigned char>(0x80U>>(i%8));
                }
            }
            sink(left,y,{width,1,out.size(),format,out.data()});
        };
        if(r.wraps())legacy_ui::world_map({},expanded).paint(base,paint_row);
        else {
            std::vector<unsigned char> space(3*width);
            GlobePreview preview{std::clamp((std::min(r.width,r.height)+229)/230,2u,5u),~0u,{}};
            for(unsigned y=d.y;y<d.y+height;++y) {
                for(unsigned i=0;i<width;++i) {
                    space[3*i]=7;space[3*i+1]=15;space[3*i+2]=26;
                }
                if(r.globe) {
                    if(view.rotating)preview.paint(camera,d.x,y,space);
                    else globe_row(camera,r,view.terrain_scale,rgb,d.x,y,space);
                } else if(sky) {
                    sky->paint(*local,d.x,y,space);
                } else if(local) {
                    for(unsigned i=0;i<width;++i)if(const auto p=local->location(d.x+i,y)) {
                        const auto base=legacy_ui::earth_color(p->latitude_deg,p->longitude_deg);
                        Color c{double(base[0]),double(base[1]),double(base[2])};
                        if(sun) {
                            const double lat=p->latitude_deg*rad,lon=p->longitude_deg*rad;
                            c=sunlight(c,std::cos(lat)*(sun->x*std::cos(lon)+sun->y*std::sin(lon))+sun->z*std::sin(lat));
                        }
                        space[3*i]=byte(c.r);space[3*i+1]=byte(c.g);space[3*i+2]=byte(c.b);
                    }
                }
                paint_row(d.x,y,{width,1,space.size(),PixelFormat::rgb24,space.data()});
            }
        }
    });
}
}
