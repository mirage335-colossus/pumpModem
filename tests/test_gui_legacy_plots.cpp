#include "../src/gui/legacy/plots.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace datapump::gui;
using namespace datapump::gui::legacy_ui;
namespace {
void check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
BitmapImage paint(const BitmapSource& source,unsigned w,unsigned h,bool mono=false,bool color=true) {
    BitmapImage result(w,h);
    source.paint(full_bitmap_request(w,h,mono,color),[&](unsigned x,unsigned y,PixelBlock block) {
        result.blit(x,y,block);
    });
    return result;
}
bool pixel(const BitmapImage& image,unsigned x,unsigned y,unsigned r,unsigned g,unsigned b) {
    const auto i=(static_cast<std::size_t>(y)*image.width()+x)*3;
    const auto& p=image.pixels();
    return p[i]==r&&p[i+1]==g&&p[i+2]==b;
}
void run() {
    Waterfall plot;
    const auto original=plot.source();
    auto image=paint(original,400,320);
    check(pixel(image,150,0,255,0,0)&&pixel(image,150,100,255,0,0),"Missing red carrier marker");
    check(!plot.hit(150,100,400,320),"Marker must not select a message");
    const Annotation signed_message{{}, "CQ TEST", "fingerprint",1};
    Annotation unsigned_message{{}, "OTHER CQ", ""};
    Annotation distant{{}, "FAR", ""};
    distant.config.carrier_hz=3500;
    plot.overlay(1500,{signed_message,unsigned_message,distant});
    const auto revision=plot.revision();
    plot.overlay(1500,{signed_message,unsigned_message,distant});
    check(plot.revision()==revision,"Identical overlay changed the revision");
    image=paint(plot.source(),400,320);
    check(pixel(image,139,9,255,255,255),"Authenticated label lacks white border");
    check(!pixel(image,139,71,255,255,255),"Unsigned label has a white border");
    const auto first=plot.hit(145,18,400,320);
    check(first&&first->key=="fingerprint"&&first->text=="CQ TEST","Authenticated label hit failed");
    const auto second=plot.hit(145,80,400,320);
    check(second&&second->key.empty()&&second->text=="OTHER CQ","Overlapping label hit failed");
    const auto far=plot.hit(350,20,400,320);
    check(far&&far->config.carrier_hz==3500,"Frequency-anchored label hit failed");
    check(!plot.hit(400,20,400,320)&&!plot.hit(0,0,0,0),"Out-of-range hit");
    bool blue=false,orange=false;
    for(unsigned y=10;y<300;++y)for(unsigned x=0;x<400;++x) {
        blue|=pixel(image,x,y,0,114,178);
        orange|=pixel(image,x,y,213,94,0);
    }
    check(blue&&orange,"Text does not use the requested colors");
    check(pixel(paint(original,400,320),150,0,255,0,0),"Retained source changed");
    const auto snapshot=plot.source();
    plot.overlay(0,{});
    check(paint(snapshot,400,320).pixels()==image.pixels(),"Overlay mutated retained snapshot");
    check(pixel(paint(plot.source(),400,320),0,0,255,0,0),"Edge marker missing");
    for(const bool mono:{false,true})for(const bool color:{false,true}) {
        auto request=full_bitmap_request(400,320,mono,color);
        const auto full=paint(snapshot,400,320,mono,color);
        BitmapImage split(400,320);
        for(const auto rect:{PixelRect{0,0,173,137},PixelRect{173,0,227,137},
                             PixelRect{0,137,173,183},PixelRect{173,137,227,183}}) {
            request.damage=rect;
            snapshot.paint(request,[&](unsigned x,unsigned y,PixelBlock block){split.blit(x,y,block);});
        }
        check(full.pixels()==split.pixels(),"Damage repaint differs from full image");
    }
    plot.overlay(4000,{{{.carrier_hz=4000},"EDGE","id"}});
    check(plot.hit(399,12,400,320).has_value(),"Right edge label cannot be selected");
    plot.overlay(1500,{{{.carrier_hz=-1},"Invalid","id"}});
    check(!plot.hit(150,12,400,320),"Invalid carrier should not be displayed");
    check(!plot.hit(0,0,8,8),"Tiny extent should not contain labels");
    Waterfall scrolling;
    scrolling.overlay(1500,{signed_message});
    std::vector<float> silence(512);
    for(unsigned i=1;i<=15;++i)
        scrolling.update(silence,i,true,false,Waterfall::Clock::time_point{}+std::chrono::milliseconds(i*100));
    check(!scrolling.hit(145,12,400,320)&&scrolling.hit(145,55,400,320),
        "Label did not scroll with its associated audio");
    scrolling.overlay(1600,{signed_message});
    check(!scrolling.hit(145,12,400,320)&&scrolling.hit(145,55,400,320),
        "Changing the carrier reset an existing label's age");
    for(unsigned i=16;i<=100;++i)
        scrolling.update(silence,i,true,false,Waterfall::Clock::time_point{}+std::chrono::milliseconds(i*100));
    check(!scrolling.hit(145,310,400,320),"Expired label remained clickable");
    auto hidden=signed_message;hidden.visible=false;
    scrolling.overlay(1600,{hidden});
    scrolling.overlay(1600,{signed_message});
    check(!scrolling.hit(145,12,400,320),"Showing messages made an expired label look live");
    auto growing=signed_message;growing.text+=" 73";++growing.updates;
    scrolling.overlay(1600,{growing});
    check(scrolling.hit(145,12,400,320).has_value(),"An active label did not follow newly decoded text");
    Waterfall crowded;
    crowded.overlay(1500,{{{},std::string(80,'A'),"",3},{{},std::string(70,'B'),"id",2},{{},"LAST","",1}});
    for(unsigned height:{80U,153U,320U}) {
        bool seen[4]{};
        for(unsigned y=9;y<height;++y)if(auto hit=crowded.hit(145,y,400,height))seen[hit->serial]=true;
        check(seen[1]&&seen[2]&&seen[3],"A long same-frequency message covered an earlier click target");
    }
    auto next=signed_message;++next.serial;
    scrolling.overlay(1600,{next});
    check(scrolling.hit(145,12,400,320).has_value(),"New reception of identical text inherited an expired label's age");
}
}
int main() {
    try {run();std::cout<<"Legacy waterfall overlays passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
