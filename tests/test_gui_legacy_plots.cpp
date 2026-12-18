#include "../src/gui/legacy/plots.hpp"
#include <algorithm>
#include <array>
#include <cmath>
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
    check(!scrolling.hit(145,52,400,320),"The old prefix jumped back to the live view with the suffix");
    check(scrolling.scroll(1)&&scrolling.hit(145,55,400,320)&&scrolling.live(),
          "Continuing a stream erased its original history anchor");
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
void long_messages() {
    Waterfall plot;
    Annotation message{{},std::string(Waterfall::message_limit,' '),"signer",1};
    // Compare actual glyph pixels, not just the string returned by hit testing.
    // Each probe differs from the spaces on either side of it.
    message.text[0]='A';message.text[1]='B';
    for(unsigned at:{64U,256U,4096U,8191U})message.text[at]='Z';
    plot.overlay(1500,{message});
    Waterfall reference;
    reference.overlay(1500,{{{},"ABZ","signer"}});
    const auto expected=paint(reference.source(),400,800);
    auto match=[&](const BitmapImage& image,unsigned left,unsigned top,unsigned glyph) {
        for(unsigned dy=0;dy<8;++dy)for(unsigned dx=0;dx<18;++dx) {
            auto src=(std::size_t(11+8*glyph+dy)*400+141+dx)*3;
            auto dest=(std::size_t(top+dy)*image.width()+left+dx)*3;
            for(int channel=0;channel<3;++channel)
                if(image.pixels()[dest+channel]!=expected.pixels()[src+channel])return false;
        }
        return true;
    };
    // At each scroll step sample the first glyph of every co-channel
    // message. Even a strip which only fits a few letters can be read fully.
    for(const auto [width,height,count]:{std::array{365,150,3},std::array{400,320,7}}) {
        Waterfall compact_plot;
        std::vector<Annotation> lines;
        for(int i=0;i<count;++i) {
            std::string body;
            for(int j=0;j<96;++j)body+="ABZ"[(j+i)%3];
            lines.push_back({{},body,"key"+std::to_string(i),std::uint64_t(i+1)});
        }
        compact_plot.overlay(1500,lines);
        const int maximum=compact_plot.maximum();
        check(maximum==96*count-1,"Overlapping messages did not get independent reading intervals");
        const int x=int(std::lround(1500.*(width-1)/4000.));
        for(int offset=0;offset<96;++offset) {
            compact_plot.seek(maximum-offset);
            const auto image=paint(compact_plot.source(),width,height);
            int n=0;
            for(int y=9;y+11<height;++y) {
                if(!pixel(image,x,y,255,255,255))continue;
                const auto target=compact_plot.hit(x,y,width,height);
                check(n<count&&target&&target->key==lines[n].key&&match(image,x-9,y+2,(offset+n)%3),
                      "Scrollback skipped a crowded message character or selected the wrong signer");
                ++n;
                while(y+1<height&&!pixel(image,x,y+1,255,255,255))++y;
                ++y;
            }
            check(n==count,"Lost a co-channel label while inspecting its continuation");
        }
        const auto before=paint(compact_plot.source(),width,height);
        lines[1].text+='X';++lines[1].updates;std::swap(lines[0],lines[1]);
        compact_plot.overlay(1500,lines);
        check(before.pixels()==paint(compact_plot.source(),width,height).pixels(),
              "A growing co-channel label reordered the inspected display");
        compact_plot.update(std::vector<float>(512),1,true,false);
        lines.insert(lines.begin(),Annotation{{},std::string(500,'N'),"new arrival",30});
        compact_plot.overlay(1500,lines);
        check(before.pixels()==paint(compact_plot.source(),width,height).pixels(),
              "A new message displaced the selected historical text");
        compact_plot.live();
        const auto fresh=compact_plot.hit(x,12,width,height);
        check(fresh&&fresh->key=="new arrival","Live did not restore messages received during inspection");
    }
    // More labels than can be shown even one character high at this
    // carrier. Inspect every byte of each omitted or occluded strip.
    for(const int count:{11,16}) {
        Waterfall busy;
        std::vector<Annotation> lines;
        for(int i=0;i<count;++i) {
            std::string body;
            for(int j=0;j<96;++j)body+="ABZ"[(j+i)%3];
            lines.push_back({{},body,"key"+std::to_string(i),std::uint64_t(i+1)});
        }
        busy.overlay(1500,lines);
        for(int i=0;i<count;++i)for(int j=0;j<96;++j) {
            busy.seek(busy.maximum()-i*96-j);
            const auto target=busy.hit(137,12,365,150);
            check(target&&target->key==lines[i].key&&match(paint(busy.source(),365,150),128,11,(j+i)%3),
                  "A completely occluded message was not fully recoverable by scrolling");
        }
    }
    const auto first=paint(plot.source(),400,800);
    check(match(first,141,11,0)&&match(first,141,19,1)&&!match(first,141,11,1),
        "The first character must be at the top and the next one below it");
    const int range=plot.maximum();
    check(range>0&&plot.position()==range,"Long signed text did not create scrollback");
    for(unsigned at:{64U,256U,4096U,8191U}) {
        plot.seek(range-int(at/96)*96);
        const auto image=paint(plot.source(),400,800);
        const unsigned top=11+8*(at%96);
        check(match(image,141,top,2),"A continuation glyph was clipped, replaced or reordered");
        const auto hit=plot.hit(145,top,400,800);
        check(hit&&hit->key==message.key&&hit->text==message.text&&hit->serial==message.serial,
            "A continuation lost the original message or signer");
    }
    check(plot.seek(0)&&match(paint(plot.source(),400,800),141,11,2)&&
          plot.position()==0&&plot.caption().find("no older audio")!=std::string::npos,
          "Message-only history presented as recorded audio");
    const auto last=plot.source();
    message.visible=false;plot.overlay(1500,{message});
    check(!plot.maximum()&&!plot.position()&&!plot.hit(145,12,400,800),"Hidden continuation remained interactive");
    check(match(paint(last,400,800),141,11,2),"History changes mutated a presented continuation");
    // At this height the first strip fits 38 glyphs and the next begins
    // 24 pixels to its right. Later letters remain selectable after resize.
    message.visible=true;message.text[38]='Z';plot.overlay(1500,{message});
    const auto compact=paint(plot.source(),400,320);
    const auto wrapped=plot.hit(166,12,400,320);
    check(match(compact,165,11,2)&&wrapped&&wrapped->key=="signer","Reflow lost the next downward strip");
    const auto narrow=paint(plot.source(),22,320);
    const auto last_strip=plot.hit(10,315,22,320);
    check(pixel(narrow,10,315,0,114,178)&&last_strip&&last_strip->text==message.text,
          "A crowded plot silently cut off a signed message or lost the overflow target");
    check(plot.seek(range-38)&&match(paint(plot.source(),22,320),2,11,2),
          "A single-strip viewport lost the first character beyond its capacity");
    check(plot.seek(range-1)&&plot.position()==range-1,"Scrollbar ignored a one-row step");
    const auto scrolled=paint(plot.source(),400,800);
    check(match(scrolled,141,11,1),"A one-row scroll lost the portion beginning above the viewport");
    plot.live();
    std::vector<float> samples(512);
    for(unsigned i=1;i<=10;++i)plot.update(samples,i,true,false,Waterfall::Clock::time_point{}+std::chrono::milliseconds(100*i));
    message.text.pop_back();message.serial=2;plot.overlay(1500,{message});
    for(unsigned i=11;i<=20;++i)plot.update(samples,i,true,false,Waterfall::Clock::time_point{}+std::chrono::milliseconds(100*i));
    message.text+='Z';++message.updates;plot.overlay(1500,{message});
    check(!plot.hit(145,12,400,320)&&plot.hit(145,40,400,320),"Appending text pulled the first letter back up to Live");
}
void history() {
    Waterfall plot;
    check(!plot.can_scroll_back()&&!plot.scroll(1)&&!plot.live(),"Empty history scrolled");
    std::vector<float> samples(512);
    for(unsigned i=0;i<samples.size();++i)
        samples[i]=static_cast<float>(std::sin(2*3.141592653589793*1000*i/8000));
    auto push=[&](unsigned first,unsigned last) {
        for(unsigned i=first;i<=last;++i)
            plot.update(samples,i,true,false,Waterfall::Clock::time_point{}+std::chrono::milliseconds(i*100));
    };
    push(1,100);
    Annotation old{{}, "OLDER", "signer",1};
    old.updates=1;
    plot.overlay(1500,{old});
    push(101,200);
    check(plot.can_scroll_back()&&plot.scroll(1)&&plot.pages_back()==1,"Could not scroll one page");
    check(plot.caption().find("History")!=std::string::npos,"History state is not visible");
    auto hit=plot.hit(145,25,400,320);
    check(hit&&hit->key=="signer","Historical signer hit failed");
    const auto snapshot=paint(plot.source(),400,320).pixels();
    const auto revision=plot.revision();
    push(201,205);
    check(plot.pages_back()==2&&plot.revision()>revision,"Historical view did not remain anchored");
    check(snapshot==paint(plot.source(),400,320).pixels(),"Incoming audio moved the historical viewport");
    hit=plot.hit(145,25,400,320);
    check(hit&&hit->key=="signer","Historical hit moved after new audio");
    auto hidden=old;hidden.visible=false;
    plot.overlay(1500,{hidden});
    check(!plot.hit(145,25,400,320),"Hidden historical label remains selectable");
    auto revoked=old;revoked.key.clear();
    Annotation fresh{{}, "LIVE", "",2};fresh.updates=1;
    plot.overlay(1500,{fresh,revoked});
    hit=plot.hit(145,25,400,320);
    check(hit&&hit->key.empty()&&hit->text=="OLDER","Historical trust update moved the label");
    check(!plot.hit(145,12,400,320),"New label appeared in old viewport");
    check(plot.live()&&plot.pages_back()==0,"Return to live failed");
    check(plot.hit(145,12,400,320)->text=="LIVE","Live label not restored");
    auto oldest=fresh;oldest.serial=3;oldest.text=std::string(96,'X');oldest.key="oldest signer";
    plot.overlay(1500,{oldest});
    push(206,1205);
    check(plot.history_size()==Waterfall::retained_rows,"History retention bound incorrect");
    // The oldest message can extend past the last whole page of audio.
    check(plot.maximum()==1095,"An old message's tail was clamped to the audio boundary");
    for(int i=0;i<96;++i) {
        plot.seek(95-i);
        const auto label=plot.hit(145,12,400,320);
        check(label&&label->key==oldest.key,"Oldest annotation was cut off at the audio boundary");
    }
    check(plot.live(),"Oldest annotation was stuck in history");
    plot.overlay(1500,{});
    check(plot.scroll(100)&&plot.pages_back()==Waterfall::scrollback_pages&&!plot.can_scroll_back(),
        "Oldest retained page was not reachable");
    check(!plot.scroll(1)&&plot.scroll(-1)&&plot.pages_back()==Waterfall::scrollback_pages-1,
        "History page limits or forward scroll failed");
    check(plot.live()&&plot.pages_back()==0,"Live did not reset full scrollback");
    const auto retained=plot.source();
    plot.scroll(2);plot.clear();
    check(plot.history_size()==0&&plot.pages_back()==0&&!plot.hit(145,12,400,320),
        "Clear left historical rows or labels");
    check(plot.update(samples,1205,true,false,Waterfall::Clock::time_point{}),
        "Clear failed to accept the current audio revision");
    check(paint(retained,400,320).pixels()!=paint(plot.source(),400,320).pixels(),
        "Clear changed an immutable source");
}
}
int main() {
    try {run();long_messages();history();std::cout<<"Legacy waterfall overlays and history passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
