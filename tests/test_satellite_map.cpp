#include "../src/gui/matrix/satellite_map.hpp"
#include "../src/gui/legacy/world_map.hpp"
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
}
int main() {
    try {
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
        bool rejected=false;
        try {source.paint({20000,20,{0,0,1,1}},[](unsigned,unsigned,PixelBlock){});}
        catch(const std::invalid_argument&) {rejected=true;}
        check(rejected,"Oversized map accepted");
        std::cout<<"Satellite map checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<"\n";return 1;}
}
