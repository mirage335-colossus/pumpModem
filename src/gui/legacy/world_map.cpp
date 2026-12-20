#include "world_map.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace datapump::gui::legacy_ui {
namespace {
constexpr unsigned max_extent=16384;
constexpr std::size_t max_points=1024;
struct Coordinate {std::int16_t lon,lat;};
constexpr Coordinate land[]={
#include "world_land.inc"
};

struct Edge {double north,south,west_north,west_south;};
const std::vector<Edge>& coastline() {
    static const auto edges=[] {
        std::vector<Edge> result;
        result.reserve(std::size(land));
        Coordinate previous{-32768,0};
        for(const auto current:land) {
            if(previous.lon!=-32768&&current.lon!=-32768&&previous.lat!=current.lat) {
                const auto north=previous.lat>current.lat?previous:current;
                const auto south=previous.lat>current.lat?current:previous;
                result.push_back({north.lat/10.,south.lat/10.,north.lon/10.,south.lon/10.});
            }
            previous=current;
        }
        std::sort(result.begin(),result.end(),[](const Edge& a,const Edge& b){return a.north>b.north;});
        return result;
    }();
    return edges;
}

struct MapRect {
    unsigned x=0,y=0,w=0,h=0;
    double px(double lon) const {return x+(lon+180.)*(w-1)/360.;}
    double py(double lat) const {return y+(90.-lat)*(h-1)/180.;}
};
MapRect layout(unsigned width,unsigned height,bool expanded=false) {
    if(width<4||height<4||width>max_extent||height>max_extent)return {};
    const unsigned margin=std::min({12u,width/12,height/12});
    // Allow up to 50% stretch along either axis on the expanded map.
    const unsigned w=std::min(width-2*margin,(expanded?3u:2u)*(height-2*margin));
    const unsigned h=std::min(height-2*margin,expanded?w*3/4:w/2);
    if(w<2||h<2)return {};
    return {(width-w)/2,(height-h)/2,w,h};
}
bool valid(MapPoint p) {
    return std::isfinite(p.latitude)&&std::isfinite(p.longitude)&&
        p.latitude>=-90&&p.latitude<=90&&p.longitude>=-180&&p.longitude<=180;
}
struct Marker {double x,y;std::size_t index;bool authenticated,selected;};
std::vector<Marker> markers(std::span<const MapPoint> points,MapRect r) {
    std::vector<Marker> result;
    if(!r.w)return result;
    const auto n=std::min(points.size(),max_points);
    result.reserve(n);
    // Selected markers are drawn last so they stay visible over nearby points.
    for(const bool selected:{false,true})for(std::size_t i=0;i<n;++i) {
        const auto p=points[i];
        if(p.selected==selected&&valid(p))
            result.push_back({r.px(p.longitude),r.py(p.latitude),i,p.authenticated,p.selected});
    }
    return result;
}
struct Color {double r,g,b;};
Color blend(Color a,Color b,double t) {
    t=std::clamp(t,0.,1.);
    return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};
}
constexpr Color backdrop{15,24,35},authenticated{0,114,178},unsigned_mark{213,94,0};
constexpr Color white{248,250,253},shadow{10,18,28},selected_ring{142,223,239};
unsigned char byte(double value) {
    return static_cast<unsigned char>(std::lround(std::clamp(value,0.,255.)));
}
double grid_distance(double coordinate,double spacing,double pixels_per_degree) {
    return std::abs(coordinate-std::round(coordinate/spacing)*spacing)*pixels_per_degree;
}

// Even-odd filling at two subpixel scanlines preserves coastlines and holes.
// The edge sweep only visits edges crossing the current latitude. Storage is
// bounded by the fixed Natural Earth geometry and the width of the damage.
class CoastSweep {
public:
    void accumulate(double lat,MapRect rect,unsigned left,unsigned width,std::span<float> coverage) {
        const auto& edges=coastline();
        while(next_<edges.size()&&edges[next_].north>=lat)active_.push_back(&edges[next_++]);
        std::erase_if(active_,[&](const Edge* edge){return edge->south>=lat;});
        intersections_.clear();
        for(const auto* e:active_) {
            const double t=(e->north-lat)/(e->north-e->south);
            intersections_.push_back(rect.px(e->west_north+t*(e->west_south-e->west_north)));
        }
        std::sort(intersections_.begin(),intersections_.end());
        for(std::size_t i=1;i<intersections_.size();i+=2) {
            const double a=std::max(intersections_[i-1],static_cast<double>(left)-.5);
            const double b=std::min(intersections_[i],static_cast<double>(left)+width-.5);
            if(b<=a)continue;
            const auto first=static_cast<unsigned>(std::max(0.,std::floor(a+.5)-left));
            const auto last=std::min(width,static_cast<unsigned>(std::max(0.,std::ceil(b+.5)-left)));
            for(unsigned x=first;x<last;++x) {
                const double center=static_cast<double>(left+x);
                coverage[x]+=static_cast<float>(.5*std::max(0.,std::min(b,center+.5)-std::max(a,center-.5)));
            }
        }
    }
private:
    std::size_t next_=0;
    std::vector<const Edge*> active_;
    std::vector<double> intersections_;
};
}

MapViewport map_viewport(unsigned width,unsigned height,bool expanded) {
    const auto r=layout(width,height,expanded);
    return {r.x,r.y,r.w,r.h};
}
std::optional<MapPoint> map_location(unsigned x,unsigned y,unsigned width,unsigned height,bool expanded) {
    const auto r=layout(width,height,expanded);
    if(!r.w||x<r.x||x-r.x>=r.w||y<r.y||y-r.y>=r.h)return {};
    return MapPoint{90.-180.*(y-r.y)/(r.h-1),-180.+360.*(x-r.x)/(r.w-1)};
}

std::optional<std::size_t> map_hit(std::span<const MapPoint> points,unsigned x,unsigned y,
                                    unsigned width,unsigned height) {
    if(x>=width||y>=height)return {};
    const auto r=layout(width,height);
    if(!r.w)return {};
    std::optional<std::size_t> best;
    double best_distance=std::numeric_limits<double>::infinity();
    bool best_selected=false;
    for(const auto& m:markers(points,r)) {
        const double distance=std::hypot(m.x-x,m.y-y);
        const double radius=m.selected?11.:8.;
        if(distance>radius)continue;
        if(distance<best_distance-1e-6||
           (std::abs(distance-best_distance)<1e-6&&m.selected&&!best_selected)) {
            best=m.index;best_distance=distance;best_selected=m.selected;
        }
    }
    return best;
}

BitmapSource world_map(std::vector<MapPoint> points,bool expanded) {
    if(points.size()>max_points)points.resize(max_points);
    return BitmapSource([points=std::move(points),expanded](const BitmapRequest& request,const BitmapSink& sink,bool preference) {
        const auto& d=request.damage;
        if(!request.width||!request.height||!d.width||!d.height||
           d.x>=request.width||d.y>=request.height)return;
        if(request.width>max_extent||request.height>max_extent)
            throw std::invalid_argument("Legacy world map exceeds display bounds");
        const unsigned width=std::min(d.width,request.width-d.x);
        const unsigned height=std::min(d.height,request.height-d.y);
        const bool color=preference&&request.supports_rgb24&&!request.monochrome;
        const auto format=request.monochrome?PixelFormat::mono1:color?PixelFormat::rgb24:PixelFormat::gray8;
        const auto rect=layout(request.width,request.height,expanded);
        const auto pins=markers(points,rect);
        std::vector<unsigned char> row(pixel_row_bytes(width,format));
        std::vector<float> coverage(width);
        std::vector<Color> colors(width);
        CoastSweep coast;
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        for(unsigned y=d.y;y<d.y+height;++y) {
            std::fill(coverage.begin(),coverage.end(),0);
            const bool in_row=rect.w&&y>=rect.y&&y<rect.y+rect.h;
            double lat=0;
            if(in_row) {
                lat=90.-180.*(static_cast<double>(y)-rect.y)/(rect.h-1);
                for(const double offset:{-.25,.25})
                    coast.accumulate(lat-180.*offset/(rect.h-1),rect,d.x,width,coverage);
            }
            std::fill(row.begin(),row.end(),0);
            for(unsigned i=0;i<width;++i) {
                const unsigned x=d.x+i;
                Color pixel=backdrop;
                if(in_row&&x>=rect.x&&x<rect.x+rect.w) {
                    const double lon=-180.+360.*(static_cast<double>(x)-rect.x)/(rect.w-1);
                    const double pole=std::abs(lat)/90.;
                    pixel=blend({28,53,70},{21,39,55},pole*.75);
                    const auto land_color=blend({81,112,91},{97,121,107},pole);
                    pixel=blend(pixel,land_color,coverage[i]);
                    const double grid=std::min(grid_distance(lon,30.,(rect.w-1)/360.),
                                               grid_distance(lat,30.,(rect.h-1)/180.));
                    if(grid<.65)pixel=blend(pixel,{151,173,183},(.65-grid)*.35);
                    if(x==rect.x||x+1==rect.x+rect.w||y==rect.y||y+1==rect.y+rect.h)
                        pixel=blend(pixel,{116,143,160},.55);
                }
                colors[i]=pixel;
            }
            // Work only on the small boxes intersecting this row.
            for(const auto& p:pins) {
                if(std::abs(static_cast<double>(y)-p.y)>11)continue;
                const auto begin=static_cast<unsigned>(std::max(static_cast<double>(d.x),std::floor(p.x-11)));
                const auto end=static_cast<unsigned>(std::max(0.,std::min(static_cast<double>(d.x)+width,std::ceil(p.x+12))));
                for(unsigned x=begin;x<end;++x) {
                    if(x<rect.x||x>=rect.x+rect.w||!in_row)continue;
                    const double distance=std::hypot(x-p.x,y-p.y);
                    if(distance>11)continue;
                    auto& pixel=colors[x-d.x];
                    if(p.selected&&distance<10)
                        pixel=blend(pixel,selected_ring,std::clamp(10.-distance,0.,1.)*
                            std::clamp(distance-8.,0.,1.));
                    if(distance<8)pixel=blend(pixel,shadow,std::clamp(8.-distance,0.,1.));
                    if(p.authenticated&&distance<6.7)
                        pixel=blend(pixel,white,std::clamp(6.7-distance,0.,1.));
                    if(distance<5.2)
                        pixel=blend(pixel,p.authenticated?authenticated:unsigned_mark,
                                    std::clamp(5.2-distance,0.,1.));
                }
            }
            for(unsigned i=0;i<width;++i) {
                const unsigned x=d.x+i;
                const auto pixel=colors[i];
                if(format==PixelFormat::rgb24) {
                    row[3*i]=byte(pixel.r);row[3*i+1]=byte(pixel.g);row[3*i+2]=byte(pixel.b);
                } else {
                    const auto gray=byte(.2126*pixel.r+.7152*pixel.g+.0722*pixel.b);
                    if(format==PixelFormat::gray8)row[i]=gray;
                    else if(gray>=bayer[y%4][x%4]*16+8)row[i/8]|=static_cast<unsigned char>(0x80U>>(i%8));
                }
            }
            sink(d.x,y,{width,1,row.size(),format,row.data()});
        }
    });
}
}
