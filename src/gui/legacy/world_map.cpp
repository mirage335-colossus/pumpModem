#include "world_map.hpp"
#include "datapump/satellite/terrain.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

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

// The globe uses a fixed, offline equirectangular texture made from the same
// coastline as the flat map. Scan conversion happens once, independently of
// camera orientation, and retains holes and small islands where resolvable.
struct EarthTexture {
    static constexpr unsigned width=1440,height=720;
    struct Texel {unsigned char land,grid;};
    std::vector<Texel> pixels;
    EarthTexture():pixels(width*height) {
        const MapRect rect{0,0,width+1,height+1};
        std::vector<float> coverage(width);
        CoastSweep coast;
        for(unsigned y=0;y<height;++y) {
            std::fill(coverage.begin(),coverage.end(),0);
            const double lat=90.-180.*y/height;
            for(const double offset:{-.25,.25})
                coast.accumulate(lat-180.*offset/height,rect,0,width,coverage);
            for(unsigned x=0;x<width;++x) {
                const double lon=-180.+360.*x/width;
                // A narrow graticule baked into the texture stays continuous
                // through the date line and foreshortens at the limb.
                const double grid=std::min(grid_distance(lon,30.,1.),grid_distance(lat,30.,1.));
                pixels[y*width+x]={byte(255.*coverage[x]),byte(255.*std::clamp(1.-grid/.42,0.,1.))};
            }
        }
    }
    std::pair<double,double> sample(double lat,double lon) const {
        double px=(lon+180.)*(width/360.);
        px-=std::floor(px/width)*width;
        const double py=std::clamp((90.-lat)*(height/180.),0.,double(height-1));
        const auto whole_x=static_cast<unsigned>(px);
        const auto x0=whole_x%width,x1=(x0+1)%width;
        const auto y0=static_cast<unsigned>(py),y1=std::min(y0+1,height-1);
        const double fx=px-whole_x,fy=py-y0;
        const auto a=pixels[y0*width+x0],b=pixels[y0*width+x1];
        const auto c=pixels[y1*width+x0],d=pixels[y1*width+x1];
        auto interpolate=[&](double aa,double bb,double cc,double dd) {
            return ((aa+(bb-aa)*fx)*(1.-fy)+(cc+(dd-cc)*fx)*fy)/255.;
        };
        return {interpolate(a.land,b.land,c.land,d.land),
                interpolate(a.grid,b.grid,c.grid,d.grid)};
    }
};
const EarthTexture& earth_texture() {
    static const EarthTexture texture;
    return texture;
}
struct ColorSample {double r,g,b;};
ColorSample surface_color(double land,double grid,double light) {
    const auto mix=[](ColorSample a,ColorSample b,double t) {
        return ColorSample{a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};
    };
    auto c=mix({23,67,96},{89,128,110},land);
    c=mix(c,{139,181,185},.24*grid);
    return {c.r*light,c.g*light,c.b*light};
}
struct ReliefTexture {
    static constexpr unsigned width=720,height=360;
    std::vector<std::int16_t> metres;
    ReliefTexture():metres(width*height) {
        for(unsigned y=0;y<height;++y) {
            const double lat=90.-180.*(double(y)+.5)/height;
            for(unsigned x=0;x<width;++x) {
                const double lon=-180.+360.*(double(x)+.5)/width;
                metres[y*width+x]=static_cast<std::int16_t>(std::clamp(
                    std::lround(satellite::terrain_height_m(lat,lon)),-12000L,12000L));
            }
        }
    }
    double sample(double lat,double lon) const {
        // Stored values describe cell centres, not the north/west edges.
        double px=(lon+180.)*(width/360.)-.5;
        px-=std::floor(px/width)*width;
        const double py=std::clamp((90.-lat)*(height/180.)-.5,0.,double(height-1));
        const auto ix=static_cast<unsigned>(std::floor(px)),iy=static_cast<unsigned>(std::floor(py));
        const unsigned x0=ix%width,x1=(x0+1)%width,y0=iy,y1=std::min(iy+1,height-1);
        const double fx=px-ix,fy=py-iy;
        const double a=metres[y0*width+x0],b=metres[y0*width+x1];
        const double c=metres[y1*width+x0],d=metres[y1*width+x1];
        return (a+(b-a)*fx)*(1.-fy)+(c+(d-c)*fx)*fy;
    }
};
const ReliefTexture& relief_texture() {
    static const ReliefTexture texture;
    return texture;
}
// Project a small radial mesh from the near pole of the camera out past
// the limb. Each spoke is filled continuously, front to back. Only portions
// extending beyond the previous silhouette can contribute. Inverting a
// local height guess per pixel instead can leave holes below raised peaks.
struct ReliefProjection {
    static constexpr unsigned count=720,resolution=256;
    struct Spoke {
        double edge=1.;
        std::array<float,284> height{}; // 1 + 12 km at 50x < 1.1 radii
    };
    std::vector<Spoke> spokes;
    double latitude=0,longitude=0,scale=0;

    void prepare(const EarthDisk& disk,double exaggeration) {
        if(scale==exaggeration&&latitude==disk.latitude_deg&&longitude==disk.longitude_deg)return;
        spokes.resize(count);
        scale=exaggeration;latitude=disk.latitude_deg;longitude=disk.longitude_deg;
        const double rad=std::numbers::pi/180.;
        const double sl=std::sin(latitude*rad),cl=std::cos(latitude*rad);
        const auto& terrain=relief_texture();
        // At 50x even a 12 km summit more than 25° behind the
        // geometric limb cannot extend beyond the sea-level disk.
        for(unsigned i=0;i<count;++i) {
            const double a=i*2*std::numbers::pi/count;
            const double east=std::cos(a),north=std::sin(a);
            auto& spoke=spokes[i];
            double last=-1.,previous=0.;
            unsigned next=0;
            for(int step=0;step<=230;++step) {
                const double r=std::sin(step*.5*rad),z=std::cos(step*.5*rad);
                const double lat=std::asin(std::clamp(north*r*cl+z*sl,-1.,1.))/rad;
                const double lon=longitude+std::atan2(east*r,z*cl-north*r*sl)/rad;
                const double h=std::max(0.,terrain.sample(lat,lon));
                const double projected=r*(1.+scale*h/6371000.);
                if(projected>last) {
                    while(next<=projected*resolution&&next<spoke.height.size()) {
                        const auto t=(double(next)/resolution-last)/(projected-last);
                        spoke.height[next++]=float(std::lerp(previous,h,t));
                    }
                    last=projected;
                }
                previous=h;
            }
            std::fill(spoke.height.begin()+next,spoke.height.end(),spoke.height[next-1]);
            spoke.edge=std::max(1.,last);
        }
    }
    std::pair<double,double> sample(double x,double y,double distance) const {
        double u=std::atan2(y,x)*(count/(2.*std::numbers::pi));
        if(u<0)u+=count;
        const unsigned i=unsigned(u)%count;
        const auto& a=spokes[i];const auto& b=spokes[(i+1)%count];
        const double v=std::min(distance*resolution,double(a.height.size()-2));
        const unsigned j=unsigned(v);
        const auto height=[&](const Spoke& s) {return std::lerp(s.height[j],s.height[j+1],v-j);};
        const double t=u-std::floor(u);
        return {std::lerp(a.edge,b.edge,t),std::lerp(height(a),height(b),t)};
    }
};

}

void earth_row(const EarthDisk& disk,unsigned left,unsigned y,std::span<unsigned char> rgb,
               double terrain_scale,bool stereo) {
    if(rgb.size()<3||rgb.size()%3)return;
    // Bound the disk before projection to keep all arithmetic finite.
    if(!std::isfinite(disk.x)||!std::isfinite(disk.y)||!std::isfinite(disk.radius)||
       !std::isfinite(disk.latitude_deg)||!std::isfinite(disk.longitude_deg)||
       disk.radius<1e-9||disk.radius>1e6||std::abs(disk.x)>1e7||std::abs(disk.y)>1e7||
       std::abs(disk.latitude_deg)>90||std::abs(disk.longitude_deg)>180)return;
    const double dy=double(y)-disk.y,r=disk.radius;
    terrain_scale=std::clamp(std::isfinite(terrain_scale)?terrain_scale:1.,0.,50.);
    const double max_radius=r*(1.+12000.*terrain_scale/6371000.)+3.;
    if(std::abs(dy)>max_radius)return;
    const double lat0=disk.latitude_deg*std::numbers::pi/180.;
    const double sl=std::sin(lat0),cl=std::cos(lat0);
    constexpr double degrees=180./std::numbers::pi;
    const auto& texture=earth_texture();
    static thread_local ReliefProjection relief;
    if(terrain_scale>0)relief.prepare(disk,terrain_scale);
    constexpr std::size_t halo=3; // eye_offset is bounded to 2.5 pixels.
    thread_local std::vector<ColorSample> pixels;
    thread_local std::vector<double> depth;
    const std::size_t count=rgb.size()/3;
    pixels.resize(count+halo*2);
    depth.assign(count+halo*2,0.);
    // The halo is projected using absolute screen x, so a split damage row
    // gets the same stereo samples as a full-width paint. Outside the
    // caller's row, extend its existing background edge color.
    for(std::size_t i=0;i<pixels.size();++i) {
        const auto source=std::clamp<std::ptrdiff_t>(
            static_cast<std::ptrdiff_t>(i)-static_cast<std::ptrdiff_t>(halo),0,
            static_cast<std::ptrdiff_t>(count?count-1:0));
        pixels[i]={double(rgb[3*static_cast<std::size_t>(source)]),
                   double(rgb[3*static_cast<std::size_t>(source)+1]),
                   double(rgb[3*static_cast<std::size_t>(source)+2])};
    }
    for(std::size_t i=0;i<pixels.size();++i) {
        const double absolute_x=double(left)+double(i)-double(halo);
        const double dx=absolute_x-disk.x;
        if(std::abs(dx)>max_radius)continue;
        const double distance=std::hypot(dx,dy);
        if(distance>=max_radius)continue;
        ColorSample pixel=pixels[i];
        // A very small Earth can be smaller than a pixel. Limit its total
        // coverage rather than turning it into an oversized opaque marker.
        const double area_scale=std::min(1.,std::numbers::pi*r*r);
        const auto [extent,terrain_m]=terrain_scale>0?relief.sample(dx,-dy,distance/r):std::pair{1.,0.};
        const double actual_radius=r*extent;
        const double rim=std::clamp(1.-std::max(0.,distance-actual_radius)/3.,0.,1.);
        const double limb=.36*rim*rim*area_scale;
        pixel={pixel.r+(64.-pixel.r)*limb,
               pixel.g+(176.-pixel.g)*limb,
               pixel.b+(224.-pixel.b)*limb};
        if(distance<actual_radius+.5) {
            const double local_radius=std::max(distance,r*(1.+terrain_scale*terrain_m/6371000.));
            const double ex=dx/local_radius,ny=-dy/local_radius;
            const double z=std::sqrt(std::max(0.,1.-ex*ex-ny*ny));
            const double lat=std::asin(std::clamp(ny*cl+z*sl,-1.,1.))*degrees;
            const double lon=disk.longitude_deg+std::atan2(ex,z*cl-ny*sl)*degrees;
            auto [land,grid]=texture.sample(lat,lon);
            if(distance>r&&terrain_m>0.)land=1.;
            // Keep ridges darker than the orbit overlays, even at 50x.
            const double light=std::clamp(.41+.45*z-.12*ex+.15*ny-.08*land+
                                          std::min(.22,terrain_m*terrain_scale/1100000.),.23,.98);
            const auto surface=surface_color(land,grid,light);
            const double edge_coverage=std::clamp(actual_radius+.5-distance,0.,1.)*area_scale;
            pixel={pixel.r+(surface.r-pixel.r)*edge_coverage,
                   pixel.g+(surface.g-pixel.g)*edge_coverage,
                   pixel.b+(surface.b-pixel.b)*edge_coverage};
            depth[i]=z*local_radius;
        }
        pixels[i]=pixel;
    }
    for(std::size_t i=0;i<count;++i) {
        const std::size_t center=i+halo;
        const double offset=stereo?eye_offset(depth[center],r):0.;
        if(offset==0.) {
            rgb[3*i]=byte(pixels[center].r);rgb[3*i+1]=byte(pixels[center].g);
            rgb[3*i+2]=byte(pixels[center].b);continue;
        }
        // Interpolate subpixel disparities to avoid stair steps on coasts.
        const auto channel=[&](double offset,double ColorSample::*component) {
            const double x=double(center)+offset;
            const auto a=static_cast<std::size_t>(x);
            return byte(std::lerp(pixels[a].*component,pixels[a+1].*component,x-a));
        };
        rgb[3*i]=channel(-offset,&ColorSample::r);
        rgb[3*i+1]=channel(offset,&ColorSample::g);
        rgb[3*i+2]=channel(offset,&ColorSample::b);
    }
}

std::array<unsigned char,3> earth_color(double latitude_deg,double longitude_deg) {
    if(!std::isfinite(latitude_deg)||!std::isfinite(longitude_deg)||
       std::abs(latitude_deg)>90||std::abs(longitude_deg)>180)return {23,67,96};
    const auto [land,grid]=earth_texture().sample(latitude_deg,longitude_deg);
    const auto c=surface_color(land,grid,.78);
    return {byte(c.r),byte(c.g),byte(c.b)};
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

namespace {
struct ApproximateRegion {double latitude,longitude,radius_km;};

BitmapSource map_snapshot(std::vector<MapPoint> points,bool expanded,std::optional<BitmapSource> background,
                          std::optional<ApproximateRegion> region={}) {
    if(points.size()>max_points)points.resize(max_points);
    return BitmapSource([points=std::move(points),expanded,background=std::move(background),region](
            const BitmapRequest& request,const BitmapSink& sink,bool preference) {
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
        const double px_per_lon=rect.w>1?(rect.w-1)/360.:0;
        const double px_per_lat=rect.h>1?(rect.h-1)/180.:0;
        const double region_tolerance_deg=rect.w>1&&rect.h>1?
            std::hypot(1./px_per_lat,1./px_per_lon)*.7:0.;
        // Compare dot products to two constant contour levels. Evaluate
        // longitude once per column rather than trig functions per pixel.
        constexpr double radians=std::numbers::pi/180.;
        std::vector<double> cos_delta;
        double sin_center=0,cos_center=0,outer=0,inner=0;
        if(region&&rect.w) {
            const double radius=region->radius_km/6371.0088;
            sin_center=std::sin(radians*region->latitude);
            cos_center=std::cos(radians*region->latitude);
            outer=std::cos(std::min(std::numbers::pi,radius+region_tolerance_deg*radians));
            inner=std::cos(std::max(0.,radius-region_tolerance_deg*radians));
            cos_delta.resize(width);
            for(unsigned i=0;i<width;++i) {
                const double lon=-180.+(double(d.x+i)-rect.x)/px_per_lon;
                cos_delta[i]=std::cos((lon-region->longitude)*radians);
            }
        }
        std::vector<unsigned char> row(pixel_row_bytes(width,format));
        std::vector<Color> colors(width);
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        const auto finish_row=[&](unsigned y) {
            const bool in_row=rect.w&&y>=rect.y&&y<rect.y+rect.h;
            std::fill(row.begin(),row.end(),0);
            // Work only on the small boxes intersecting this row.
            if(region&&in_row) {
                const double latitude=(90.-(y-rect.y)/px_per_lat)*radians;
                const double a=std::sin(latitude)*sin_center,b=std::cos(latitude)*cos_center;
                if(a+b>=outer)for(unsigned i=0;i<width;++i) {
                    const unsigned x=d.x+i;
                    if(x<rect.x||x>=rect.x+rect.w)continue;
                    const double cosine=a+b*cos_delta[i];
                    if(cosine<outer)continue;
                    const bool rim=cosine<=inner;
                    colors[i]=blend(colors[i],rim?Color{255,192,70}:Color{242,173,40},rim?.93:.25);
                }
                const double center_x=rect.x+(region->longitude+180.)*px_per_lon;
                const double center_y=rect.y+(90.-region->latitude)*px_per_lat;
                // Keep both copies of a reticle whose uncertainty disk
                // crosses the map seam.
                for(const double shifted_x:{center_x-rect.w+1.,center_x,center_x+rect.w-1.}) {
                    if(shifted_x<double(d.x)-6||shifted_x>=d.x+width+6||
                       std::abs(double(y)-center_y)>6)continue;
                    const int left=std::max(0,static_cast<int>(std::floor(shifted_x-5))-static_cast<int>(d.x));
                    const int right=std::min(static_cast<int>(width),static_cast<int>(std::ceil(shifted_x+6))-static_cast<int>(d.x));
                    for(int i=left;i<right;++i) {
                        const double x=d.x+static_cast<unsigned>(i);
                        if(x<rect.x||x>=rect.x+rect.w)continue;
                        const double hx=std::abs(x-shifted_x),vy=std::abs(double(y)-center_y);
                        if((hx<=5&&vy<.8)||(vy<=5&&hx<.8))
                            colors[static_cast<unsigned>(i)]=blend(colors[static_cast<unsigned>(i)],
                                {255,226,145},.96);
                    }
                }
            }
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
        };
        if(background) {
            // Composite after sunlight, tracks and labels. Keep only the
            // current damage row and convert for the host after drawing pins.
            auto base=request;
            base.monochrome=false;base.supports_rgb24=true;
            background->paint(base,[&](unsigned x,unsigned y,PixelBlock block) {
                validate_pixel_block(block);
                if(x!=d.x||y<d.y||y>=d.y+height||block.format!=PixelFormat::rgb24||
                   block.width!=width||block.height!=1)
                    throw std::invalid_argument("World map background must supply RGB damage rows");
                for(unsigned i=0;i<width;++i)
                    colors[i]={double(block.pixels[3*i]),double(block.pixels[3*i+1]),double(block.pixels[3*i+2])};
                finish_row(y);
            });
            return;
        }
        std::vector<float> coverage(width);
        CoastSweep coast;
        for(unsigned y=d.y;y<d.y+height;++y) {
            std::fill(coverage.begin(),coverage.end(),0);
            const bool in_row=rect.w&&y>=rect.y&&y<rect.y+rect.h;
            double lat=0;
            if(in_row) {
                lat=90.-180.*(static_cast<double>(y)-rect.y)/(rect.h-1);
                for(const double offset:{-.25,.25})
                    coast.accumulate(lat-180.*offset/(rect.h-1),rect,d.x,width,coverage);
            }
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
            finish_row(y);
        }
    });
}
}

BitmapSource world_map(std::vector<MapPoint> points,bool expanded) {
    return map_snapshot(std::move(points),expanded,{});
}
BitmapSource world_map_reports(BitmapSource background,std::vector<MapPoint> points) {
    if(points.empty())return background;
    return map_snapshot(std::move(points),false,std::move(background));
}
BitmapSource world_map_region(std::optional<BitmapSource> background,std::vector<MapPoint> points,
        double latitude,double longitude,unsigned radius_miles) {
    constexpr double maximum_surface_miles=std::numbers::pi*6371.0088/1.609344;
    if(!std::isfinite(latitude)||!std::isfinite(longitude)||latitude< -90||latitude>90||
       longitude< -180||longitude>180||!radius_miles||radius_miles>maximum_surface_miles)
        return map_snapshot(std::move(points),false,std::move(background));
    return map_snapshot(std::move(points),false,std::move(background),
        ApproximateRegion{latitude,longitude,radius_miles*1.609344});
}
}
