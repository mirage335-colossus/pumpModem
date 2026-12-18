#include "../src/gui/legacy/world_map.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace datapump::gui;
using namespace datapump::gui::legacy_ui;
namespace {
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
struct Image {
    unsigned w,h,channels,stride;
    std::vector<unsigned char> pixels;
    Image(unsigned width,unsigned height,unsigned components):w(width),h(height),
        channels(components),stride(components?width*components:(width+7)/8),pixels(stride*height,0) {}
    void paint(const BitmapSource& source,PixelRect damage,bool mono=false,bool rgb=true) {
        BitmapRequest request{w,h,damage,1,mono,rgb};
        source.paint(request,[&](unsigned x,unsigned y,PixelBlock block) {
            check(x==damage.x&&y<h&&block.height==1,"Unexpected map damage block");
            if(channels==0) {
                check(block.format==PixelFormat::mono1,"Expected packed monochrome map");
                for(unsigned i=0;i<block.width;++i) {
                    const bool bit=block.pixels[i/8]&(0x80>>(i%8));
                    const auto mask=static_cast<unsigned char>(0x80>>( (x+i)%8 ));
                    auto& value=pixels[y*stride+(x+i)/8];
                    if(bit)value|=mask;else value&=static_cast<unsigned char>(~mask);
                }
            } else {
                check(block.format==(channels==3?PixelFormat::rgb24:PixelFormat::gray8),"Unexpected map format");
                std::copy_n(block.pixels,block.width*channels,pixels.begin()+y*stride+x*channels);
            }
        });
    }
    std::array<int,3> at(unsigned x,unsigned y) const {
        check(channels==3&&x<w&&y<h,"Invalid RGB sample");
        const auto i=y*stride+x*3;
        return {pixels[i],pixels[i+1],pixels[i+2]};
    }
    void ppm(const char* path) const {
        std::ofstream out(path,std::ios::binary);
        out<<"P6\n"<<w<<" "<<h<<"\n255\n";
        out.write(reinterpret_cast<const char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));
        check(static_cast<bool>(out),"Unable to write map preview");
    }
};
// Independent reference for the 800x420 layout, including the 12-pixel margin.
std::pair<unsigned,unsigned> project(double lat,double lon) {
    return {static_cast<unsigned>(std::lround(12+(lon+180)*775/360)),
            static_cast<unsigned>(std::lround(16+(90-lat)*387/180))};
}
void check_map(const char* preview) {
    constexpr unsigned w=800,h=420;
    const std::vector<MapPoint> points{{40.7,-74,true,true},{51.5,-.12,false,false},
        {-33.86,151.2,true,false},{std::numeric_limits<double>::quiet_NaN(),0,true,false},
        {91,0,true,false}};
    const auto source=world_map(points);
    Image image(w,h,3);image.paint(source,{0,0,w,h});
    const auto [s_x,s_y]=project(22,16); // Sahara
    const auto [o_x,o_y]=project(0,-140); // Pacific
    const auto land=image.at(s_x,s_y),ocean=image.at(o_x,o_y);
    check(land[1]>land[2]&&ocean[2]>ocean[1],"Coastline misregistered land and ocean");
    const auto [x,y]=project(40.7,-74);
    check(image.at(x,y)==std::array<int,3>{0,114,178},"Authenticated marker color changed");
    check(map_hit(points,x,y,w,h)==0,"Selected marker hit failed");
    const auto [u,v]=project(51.5,-.12);
    check(image.at(u,v)==std::array<int,3>{213,94,0},"Unsigned marker color changed");
    check(map_hit(points,u,v,w,h)==1,"Unsigned marker hit failed");
    check(!map_hit(points,1,1,w,h)&&!map_hit(points,w,0,w,h),"Blank map area was clickable");
    check(!map_hit(points,1,1,20000,20000),"Oversized map was clickable");
    auto duplicate=points;duplicate.push_back(points.front());duplicate.back().selected=false;
    check(map_hit(duplicate,x,y,w,h)==0,"Selected marker lost an exact-position tie");
    for(const bool rgb:{false,true}) {
        const unsigned components=rgb?3:1;
        Image complete(w,h,components),partial(w,h,components);
        complete.paint(source,{0,0,w,h},false,rgb);
        for(unsigned top=0;top<h;top+=37)for(unsigned left=0;left<w;left+=71)
            partial.paint(source,{left,top,std::min(71u,w-left),std::min(37u,h-top)},false,rgb);
        check(complete.pixels==partial.pixels,"Damaged map repaint differs from full repaint");
    }
    Image mono(w,h,0),mono_partial(w,h,0);
    mono.paint(source,{0,0,w,h},true,false);
    for(unsigned top=0;top<h;top+=47)for(unsigned left=0;left<w;left+=67)
        mono_partial.paint(source,{left,top,std::min(67u,w-left),std::min(47u,h-top)},true,false);
    check(mono.pixels==mono_partial.pixels,"Packed monochrome damage changed map pixels");
    check(std::any_of(mono.pixels.begin(),mono.pixels.end(),[](auto p){return p!=0;}),"Monochrome map is empty");
    unsigned calls=0;
    source.paint({0,0,{}},[&](unsigned,unsigned,PixelBlock){++calls;});
    check(calls==0,"Empty damage produced pixels");
    bool rejected=false;
    try {source.paint({20000,20,{0,0,1,1}},[](unsigned,unsigned,PixelBlock){});}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"Oversized map was not rejected");
    if(preview)image.ppm(preview);
}
}
int main(int argc,char** argv) {
    try {
        check_map(argc==2?argv[1]:nullptr);
        std::cout<<"Offline world map projection, markers, damage and formats passed\n";
    }catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
