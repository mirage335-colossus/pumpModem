#include "../src/gui/legacy/plots.hpp"
#include "../src/gui/theme.hpp"
#include "../src/gui/framebuffer_font.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>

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
bool pixel(const BitmapImage& image,unsigned x,unsigned y,theme::Rgb color) {
    return pixel(image,x,y,color.red,color.green,color.blue);
}
// Sample the horizontal atlas directly. Each original column in a
// counterclockwise glyph maps to a row, rightmost at the top.
bool match(const BitmapImage& image,unsigned left,unsigned top,char ch,bool white=false) {
    const auto size=framebuffer::font::sizes[1];
    for(int row=0;row<size.height;++row)for(int col=0;col<size.width;++col) {
        const auto at=size.offset+((ch-32)*size.height+row)*size.width+col;
        const auto bits=framebuffer::font::pixels[at/2];
        const unsigned alpha=((at%2)?bits&15:bits>>4)*17;
        if(white) {
            if(!pixel(image,left+row,top+size.width-1-col,alpha,alpha,alpha))return false;
        } else if(!pixel(image,left+row,top+size.width-1-col,0,(114*alpha+127)/255,(178*alpha+127)/255))return false;
    }
    return true;
}
void close_arrivals() {
    // Straddle one glyph of separation on either side of the merge
    // boundary. A third letter can be much closer than the first two.
    for(const auto [width,height,left]:{std::array{358,120,125},std::array{400,297,141}}) {
        for(int gap=1;gap<=13;++gap) {
            Waterfall plot;
            Annotation line{{},"A","signer",1};
            unsigned row=0;
            const std::vector<float> samples(512);
            auto tick=[&] {
                ++row;
                plot.update(samples,row,true,false,Waterfall::Clock::time_point{}+std::chrono::milliseconds(100*row));
            };
            const auto position=[&](char ch) {
                const auto frame=paint(plot.source(),width,height);
                for(int x:{left,left+24,left-24})for(int y=11;y+8<=height;++y)if(match(frame,x,y,ch))return y;
                throw std::runtime_error("An incremental letter disappeared from the carrier");
            };
            plot.overlay(1500,{line});
            for(int i=0;i<gap;++i)tick();
            const auto a=position('A');
            line.text+="B";++line.updates;plot.overlay(1500,{line});
            check(position('A')>=a&&position('B')==11,"An append moved the earlier glyph up");
            const auto joined=paint(plot.source(),width,height);
            const int bottom=position('A')+8;
            for(int y=10;y<=bottom;++y) {
                check(pixel(joined,left-2,y,255,255,255)&&pixel(joined,left+19,y,255,255,255)&&
                      !pixel(joined,left-1,y,255,255,255),
                      "A short decoder gap broke the continuous outline or added an internal border");
            }
            tick();
            const auto b=position('B'),older=position('A');
            line.text+="C";++line.updates;plot.overlay(1500,{line});
            check(position('C')==11&&position('B')>=b&&position('A')>=older,
                  "A later burst collapsed a pause between two earlier letters");
        }
    }
}
void falling_letters() {
    Waterfall plot;
    Annotation line{{},"A","signer",27};
    unsigned row=0;
    const std::vector<float> silence(512);
    auto advance=[&](unsigned rows) {
        while(rows--) {
            ++row;
            plot.update(silence,row,true,false,Waterfall::Clock::time_point{}+std::chrono::milliseconds(row*100));
        }
    };
    advance(200);
    plot.overlay(1500,{line});
    check(match(paint(plot.source(),400,297),141,11,'A'),"The first letter did not start at the top");
    advance(24);
    const auto down=paint(plot.source(),400,297);
    check(!plot.hit(150,12,400,297)&&match(down,141,35,'A'),"Audio did not carry the first letter down");
    line.text+="B";++line.updates;plot.overlay(1500,{line});
    const auto pair=paint(plot.source(),400,297);
    check(match(pair,141,11,'B')&&match(pair,141,35,'A'),"An append pulled the older letter away from its audio");
    advance(24);
    line.text+="CD";++line.updates;plot.overlay(1500,{line});
    const auto live=paint(plot.source(),400,297);
    check(match(live,141,11,'D')&&match(live,141,19,'C')&&match(live,141,35,'B')&&match(live,141,59,'A'),
          "Arrival order or spacing changed across a batched decode");
    check(plot.seek(24),"Could not reach the original audio row");
    const auto inspected=paint(plot.source(),400,297);
    // Only the former end cap may differ. B now continues into CD
    // immediately above the viewport, without a white divider.
    auto expected=pair.pixels();
    for(int x=140;x<160;++x)std::fill_n(expected.begin()+3*(9*400+x),3,0);
    check(inspected.pixels()==expected,
          "Looking back did not recover the letters at their original audio rows");
    advance(12);line.text+="E";++line.updates;plot.overlay(1500,{line});
    check(paint(plot.source(),400,297).pixels()==inspected.pixels(),"Newly arriving text disturbed inspection");
    plot.live();
    check(match(paint(plot.source(),400,297),141,11,'E'),"Live did not show the newest letter");
    // A twelve-row gap is 12 pixels. Padding belongs to
    // the box, so merging it must never pull D back toward newer audio.
    const auto resumed=paint(plot.source(),400,297);
    check(match(resumed,141,23,'D')||match(resumed,141,24,'D')||match(resumed,141,25,'D'),
          "The next letter pulled the previous reception up by its box padding");
    // The viewport clips a passing label without pinning it to the edge.
    line.text=std::string(96,'X');++line.serial;plot.overlay(1500,{line});
    for(unsigned age=0;age<96;++age) {
        const auto frame=paint(plot.source(),358,120);
        const unsigned y=9+age;
        if(y+10<=120)check(match(frame,125,y+2,'X'),"The letter left its audio row near the edge");
        check(plot.hit(130,y,358,120)&&pixel(frame,123,y,255,255,255),"The visible box lost its hit target");
        advance(1);
    }
    check(plot.scroll(1)&&match(paint(plot.source(),358,120),125,11,'X'),"An aged message was lost from history");
    plot.live();
    line.text="V";++line.serial;
    line.received_at=Waterfall::Clock::time_point{}+std::chrono::milliseconds(row*100);
    advance(12);plot.overlay(1500,{line});
    check(!plot.hit(150,11,400,297)&&match(paint(plot.source(),400,297),141,23,'V'),
          "Verification delay made a signed message appear to come from newer audio");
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
    const auto second=plot.hit(169,18,400,320);
    check(second&&second->key.empty()&&second->text=="OTHER CQ","Overlapping label hit failed");
    const auto far=plot.hit(350,20,400,320);
    check(far&&far->config.carrier_hz==3500,"Frequency-anchored label hit failed");
    check(!plot.hit(400,20,400,320)&&!plot.hit(0,0,0,0),"Out-of-range hit");
    bool blue=false,orange=false;
    for(unsigned y=10;y<300;++y)for(unsigned x=0;x<400;++x) {
        blue|=pixel(image,x,y,0,114,178);
        orange|=pixel(image,x,y,theme::unsigned_text);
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
    std::vector<float> silence(512);
    for(int i=-99;i<=0;++i)scrolling.update(silence,i+100,true,false,
        Waterfall::Clock::time_point{}+std::chrono::milliseconds(i*100));
    scrolling.overlay(1500,{signed_message});
    for(unsigned i=1;i<=15;++i)
        scrolling.update(silence,i,true,false,Waterfall::Clock::time_point{}+std::chrono::milliseconds(i*100));
    check(!scrolling.hit(145,12,400,320)&&scrolling.hit(145,25,400,320),
        "Label did not scroll with its associated audio");
    scrolling.overlay(1600,{signed_message});
    check(!scrolling.hit(145,12,400,320)&&scrolling.hit(145,25,400,320),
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
    check(!scrolling.hit(145,105,400,320),"The old prefix jumped back to the live view with the suffix");
    check(scrolling.scroll(1)&&scrolling.hit(145,25,400,320)&&scrolling.live(),
          "Continuing a stream erased its original history anchor");
    Waterfall crowded;
    crowded.overlay(1500,{{{},std::string(80,'A'),"",3},{{},std::string(70,'B'),"id",2},{{},"LAST","",1}});
    for(unsigned height:{80U,153U,320U}) {
        bool seen[4]{};
        for(unsigned x=0;x<400;++x)if(auto hit=crowded.hit(x,12,400,height))seen[hit->serial]=true;
        check(seen[1]&&seen[2]&&seen[3],"A long same-frequency message covered an earlier click target");
    }
    auto next=signed_message;++next.serial;
    scrolling.overlay(1600,{next});
    check(scrolling.hit(145,12,400,320).has_value(),"New reception of identical text inherited an expired label's age");
}
void long_messages() {
    Waterfall plot;
    Annotation message{{},std::string(Waterfall::message_limit,' '),"signer",1};
    message.text[0]='A';message.text[1]='B';message.text[8190]='B';
    for(unsigned at:{64U,256U,4096U,8191U})message.text[at]='Z';
    plot.overlay(1500,{message});
    check(!plot.maximum()&&!plot.scroll(1),"A message invented rows of audio");
    const auto first=paint(plot.source(),400,800);
    check(match(first,141,11,'Z')&&match(first,141,19,'B')&&!match(first,141,11,'A'),
        "The newest character must enter above earlier letters");
    // A recovered body with no matching preview has a single known
    // completion time. Clipping it must never create sideways copies.
    const auto compact=paint(plot.source(),400,320);
    check(match(compact,141,11,'Z')&&!plot.hit(166,12,400,320),"Verified fallback wrapped sideways");
    const auto narrow=paint(plot.source(),22,320);
    const auto last_strip=plot.hit(10,315,22,320);
    check(pixel(narrow,0,315,255,255,255)&&last_strip&&last_strip->text==message.text,
          "A narrow view lost the full signed hit target");
    const auto all=plot.retained_labels();
    check(all.size()==1&&all[0].key=="signer"&&all[0].text==message.text,"Full label snapshot lost text past the raster");
    const auto saved=plot.source();
    message.visible=false;plot.overlay(1500,{message});
    check(plot.retained_labels().empty()&&!plot.hit(145,12,400,800),"Hidden continuation remained interactive");
    check(paint(saved,400,320).pixels()==compact.pixels(),"New display changed a retained snapshot");
    // Even a carrier with more co-channel traffic than available columns
    // exposes every character and each signer in the full label reader.
    for(const int count:{3,7,11,16}) {
        Waterfall busy;
        std::vector<Annotation> lines;
        for(int i=0;i<count;++i) {
            std::string body;
            for(int j=0;j<96;++j)body+="ABZ"[(j+i)%3];
            lines.push_back({{},body,"key"+std::to_string(i),std::uint64_t(i+1)});
        }
        busy.overlay(1500,lines);
        const auto snapshot=busy.retained_labels();
        check(!busy.maximum()&&snapshot.size()==lines.size(),"Crowded labels changed the audio range or lost a message");
        for(int i=0;i<count;++i)check(snapshot[i].text==lines[i].text&&snapshot[i].key==lines[i].key,
            "An occluded label was truncated or assigned a different signer");
        for(const auto [width,height]:{std::array{365,150},std::array{400,320}}) {
            const auto image=paint(busy.source(),width,height);
            std::vector<bool> seen(count);
            for(int x=0;x<width-21;++x)if(pixel(image,x,9,255,255,255)) {
                const auto hit=busy.hit(x,11,width,height);
                check(hit&&hit->serial&&hit->serial<=unsigned(count),"Missing co-channel click target");
                const auto i=hit->serial-1;
                check(hit->key==lines[i].key&&hit->text==lines[i].text,"Co-channel hit selected a different signer");
                if(!seen[i])seen[i]=match(image,x+2,11,lines[i].text.back());
                x+=21;
            }
            check(std::ranges::count(seen,true)>=std::min(count,11),"Primary strips were displaced by continuations");
        }
    }
}
void continuous_stream() {
    // The screenshot's 530 x 322 plot used to scatter a single attachment
    // across most of the band. Require a single, ordered, carrier-width
    // ribbon throughout reception and at arbitrary history offsets.
    using datapump::legacy::Mode;
    for(const int batch:{1,2})for(const auto [width,height]:{std::array{358,120},std::array{530,322},std::array{760,516}}) {
        Waterfall plot;plot.viewport(height);
        const auto mode=batch==1?Mode::qpsk63:Mode::olivia4_2000;
        Annotation message{{mode,1500},"","",1};
        const int pitch=batch*2,center=int(std::lround(1500.*(width-1)/4000));
        const int page=(height-9)/pitch;
        plot.overlay(1500,{},mode);
        check(plot.page_size()==page,"The scrollbar did not match the visible duration");
        std::vector<float> pcm(4096);
        constexpr unsigned rows=2600;
        const auto stamp=[](unsigned row){return (row+1)*Waterfall::row_samples;};
        const std::string alphabet="DPF1.-signature-.aab/123ABC987xy";
        for(unsigned row=1;row<=rows;row+=4) {
            const auto last=row+3;
            const auto end=stamp(last);
            plot.update(std::span(pcm).first(std::min(pcm.size(),end)),last,true,false,
                        Waterfall::Clock::time_point{}+std::chrono::milliseconds(last*32),4,end);
            for(int n=0;n<batch;++n)message.text+=alphabet[message.text.size()%alphabet.size()];
            ++message.updates;
            message.arrivals={{message.text.size(),4,end}};
            plot.overlay(1500,{message},mode);
            check(plot.maximum()==std::max(0,int(last)-page),"Radio text expanded the scroll range");
        }
        check(plot.history_size()==rows&&plot.maximum()==int(rows)-page,"Long signal lost PCM history");
        // Validate the complete glyphs, in sequence, right under the carrier.
        // Each four spectrum rows contain one PSK or two Olivia letters.
        const auto verify=[&](int offset) {
            const auto image=paint(plot.source(),width,height);
            const int first=(offset*pitch+7)/8;
            for(int cell=first;11+8*cell-offset*pitch+8<=height;++cell) {
                const int y=11+8*cell-offset*pitch;
                const auto ch=message.text[message.text.size()-1-cell];
                const auto size=framebuffer::font::sizes[1];
                for(int r=0;r<size.height;++r)for(int c=0;c<size.width;++c) {
                    const auto at=size.offset+((ch-32)*size.height+r)*size.width+c;
                    const auto bits=framebuffer::font::pixels[at/2];
                    const unsigned alpha=((at%2)?bits&15:bits>>4)*17;
                    check(pixel(image,center-9+r,y+size.width-1-c,(theme::unsigned_text.red*alpha+127)/255,
                                (theme::unsigned_text.green*alpha+127)/255,(theme::unsigned_text.blue*alpha+127)/255),
                          "Carrier ribbon lost the reading order or a character");
                }
            }
            return image;
        };
        verify(0);
        for(int offset:{3,61,170,470,708,2190}) {
            plot.seek(offset);auto a=verify(offset);
            for(int step=1;step<=8;++step) {
                plot.seek(offset+step);
                const auto b=verify(offset+step);
                unsigned ink=0;
                for(int y=9;y+pitch<height;++y)for(int x=0;x<width;++x) {
                    if(!pixel(b,x,y,theme::unsigned_text))continue;
                    ++ink;
                    check(std::abs(x-center)<=11&&pixel(a,x,y+pitch,theme::unsigned_text),
                          "A single signal scattered across the band or reflowed on a one-row move");
                }
                check(ink>=8,"A long transmission left an empty page between its start and end");
                a=b;
            }
        }
        const auto before=paint(plot.source(),width,height);
        const auto inspection=plot.retained_labels();
        message.text+="NEW";++message.updates;message.arrivals.clear();
        plot.overlay(1500,{{{.carrier_hz=2450},"Another signal","",2},message},mode);
        check(before.pixels()==paint(plot.source(),width,height).pixels()&&
              plot.retained_labels().size()==1&&plot.retained_labels().front().text==inspection.front().text,
              "New arrivals changed a historical display");
        plot.live();
        check(plot.retained_labels().size()==2&&plot.retained_labels().back().text.ends_with("NEW"),
              "Live lost a suffix received during inspection");
    }
}
void verified_positions() {
    using datapump::legacy::Mode;
    constexpr int width=530,height=322,x=198;
    const std::string body="the quick brown fox jumps over the lazy dog";
    for(const int batch:{1,2}) {
        const auto mode=batch==1?Mode::qpsk63:Mode::olivia4_2000;
        const int pitch=batch*2,delay=batch==1?3750:1536;
        const int first=150,last=first+4*((int(body.size())-1)/batch);
        const auto stamp=[](int row){return (row+1)*Waterfall::row_samples;};
        Waterfall plot;plot.viewport(height);
        const std::vector<float> pcm(stamp(last+delay));
        plot.update(pcm,1,true,false,Waterfall::Clock::time_point{},7,pcm.size());
        Annotation preview{{mode,1500},body,"",10};
        for(int n=0;n<int(body.size());n+=batch)
            preview.arrivals.push_back({std::min(body.size(),std::size_t(n+batch)),7,stamp(first+4*n/batch)});
        // Callback boundaries may divide the last Olivia block's spare
        // character cell between two adjacent four-pixel gaps.
        if(batch==2)preview.arrivals[preview.arrivals.size()-2].sample_end+=Waterfall::row_samples;
        Annotation wire{{mode,1500},"DPF1.-signature-.DATA","",11};
        wire.arrivals={{wire.text.size(),7,stamp(last+delay-4)}};
        Annotation other{{mode,3100},"OTHER","",12};
        other.arrivals={{5,7,stamp(last)}};
        plot.overlay(1500,{other,wire,preview},mode);
        preview.arrivals.clear();wire.arrivals.clear();other.arrivals.clear();
        check(!plot.has_verified()&&plot.seek(delay),"Unverified content enabled history navigation");
        const auto original=plot.source();
        const auto before=paint(original,width,height);
        const auto plain=plot.hit(x,14+(batch-1)*8,width,height);
        check(plain&&plain->key.empty(),"Plaintext was missing or began with trust");
        Annotation canonical{{mode,1500},body,"trusted",13};
        canonical.timing_sources={{10,0,body.size()}};
        plot.overlay(1500,{canonical,other,wire,preview},mode);
        const auto now=paint(plot.source(),width,height);
        const auto neighbour=plot.hit(410,14,width,height);
        check(plot.has_verified()&&plot.position()==delay&&neighbour&&neighbour->text=="OTHER",
              "Verification moved the inspected signal or a second station");
        check(paint(original,width,height).pixels()==before.pixels(),"Verification changed a historical bitmap revision");
        const auto compare=[&](const BitmapImage& image,int offset) {
            int seen=0;
            for(int n=0;n<int(body.size());++n) {
                const int last_in_batch=(n/batch+1)*batch-1;
                const int y=11+(last-first-4*(n/batch)-(offset-delay))*pitch+8*(last_in_batch-n);
                if(y<9||y+8>height)continue;
                const auto hit=plot.hit(x,y,width,height);
                check(match(image,x-9,y,body[n])&&hit&&hit->key=="trusted"&&hit->text==body,
                      "One verified sentence lost its original timing, reading order or signer");
                check(!plot.hit(x-24,y,width,height)&&!plot.hit(x+24,y,width,height),
                      "The verified message was repeated or split across columns");
                ++seen;
            }
            check(seen>30,"The sentence was not reachable in this viewport");
        };
        compare(now,delay);
        for(int y=9;y<height;++y)for(int dx=-9;dx<=8;++dx) {
            if(pixel(before,x+dx,y,theme::unsigned_text))
                check(pixel(now,x+dx,y,0,114,178),"Authentication moved a letter off its original audio pixel");
        }
        check(plot.live(),"Live failed after inspection");
        const auto wire_hit=plot.hit(x,9+4*pitch+3,width,height);
        check(wire_hit&&wire_hit->key.empty(),"An orange signature byte disappeared or inherited trust");
        check(!plot.hit(x-24,80,width,height)&&!plot.hit(x+24,80,width,height),
              "A second sentence was drawn alongside the signature");
        check(plot.find_verified()&&plot.position()>delay,"Verified did not find the original first word");
        compare(paint(plot.source(),width,height),plot.position());
        // The wider 1244 x 800 Console has room to show all 43 letters.
        constexpr int tall=373;
        plot.viewport(tall);
        plot.find_verified();
        const auto full=paint(plot.source(),width,tall);
        for(int n=0;n<int(body.size());++n) {
            const int last_in_batch=(n/batch+1)*batch-1;
            const int y=11+(last-first-4*(n/batch)-(plot.position()-delay))*pitch+8*(last_in_batch-n);
            check(y>=11&&y+8<=tall-2&&match(full,x-9,y,body[n]),"Verified clipped the sentence in the desktop view");
        }
        plot.viewport(height);plot.find_verified();
        preview.visible=wire.visible=false;
        plot.overlay(1500,{canonical,other,wire,preview},mode);
        compare(paint(plot.source(),width,height),plot.position());
        canonical.key.clear();canonical.timing_sources.clear();canonical.visible=false;
        plot.overlay(1500,{canonical,other,wire,preview},mode);
        check(!plot.has_verified()&&!plot.hit(x,150,width,height),"A revoked key left a trusted hover or jump target");
        preview.visible=true;plot.overlay(1500,{other,wire,preview},mode);
        const auto untrusted=plot.hit(x,150,width,height);
        check(untrusted&&untrusted->key.empty(),"A raw preview disappeared or acquired permanent trust");
    }
}
void verified_line_breaks() {
    using datapump::legacy::Mode;
    constexpr int width=530,height=322,x=198;
    Waterfall plot;plot.viewport(height);
    const std::vector<float> pcm(200*Waterfall::row_samples);
    plot.update(pcm,1,true,false,Waterfall::Clock::time_point{},3,pcm.size());
    Annotation banner{{Mode::olivia4_2000,1500},"-signed- SQIsign","",1};
    Annotation body{banner.config,"CQ TEST","",2};
    Annotation wire{banner.config,"DP","",3};
    Annotation canonical{banner.config,body.text,"trusted",4};
    canonical.timing_sources={{body.serial,0,body.text.size()}};
    for(auto* line:{&body,&banner,&wire})line->arrivals={{line->text.size(),3,
        (line==&wire?161U:160U)*Waterfall::row_samples}};
    plot.overlay(1500,{wire,body,banner},banner.config.mode);
    const auto plain=plot.hit(x,195,width,height);
    check(plain&&plain->text==body.text&&plain->key.empty(),"An acquisition banner displaced the received words");
    plot.overlay(1500,{canonical,wire,body,banner},banner.config.mode);
    const auto before=paint(plot.source(),width,height);
    const auto hit=plot.hit(x,195,width,height);
    const auto checkmark=plot.hit(x,14,width,height);
    check(hit&&hit->key=="trusted"&&(!checkmark||checkmark->key.empty()),
          "The signing header displaced the verified words or verification repainted them at completion");
    wire.visible=body.visible=banner.visible=false;
    plot.overlay(1500,{canonical,wire,body,banner},banner.config.mode);
    const auto blocked=paint(plot.source(),width,height);
    for(int y=185;y<245;++y)for(int dx=-11;dx<=10;++dx) {
        const auto i=3*(y*width+x+dx);
        check(std::equal(before.pixels().begin()+i,before.pixels().begin()+i+3,blocked.pixels().begin()+i),
              "Blocking the adjacent attachment moved a verified line");
    }
    plot.overlay(1500,{canonical,wire},banner.config.mode);
    check(!plot.hit(x,14,width,height)&&!plot.has_verified(),
          "Eviction redrew an old sentence at the time of packet completion");
    const auto labels=plot.retained_labels();
    check(labels.size()==1&&labels.front().key=="trusted","Eviction erased the independent verified copy");
    plot.update(pcm,2,true,false,Waterfall::Clock::time_point{},3,pcm.size()+12*Waterfall::row_samples);
    const auto tick=plot.hit(x,45,width,height);
    check(tick&&tick->key=="trusted"&&tick->config.carrier_hz==1500&&
          !plot.hit(x,58,width,height)&&!plot.hit(x,34,width,height),
          "The small completion check lost its signer, carrier or bounds");

    // If the preview was already older than the ring when the packet
    // finished, show the verified body exactly once at completion.
    Waterfall expired;expired.viewport(height);
    body.visible=true;body.arrivals.clear();
    expired.overlay(1500,{body},body.config.mode);
    const std::vector<float> history((Waterfall::retained_rows+1)*Waterfall::row_samples);
    expired.update(history,1,true,false,Waterfall::Clock::time_point{},4,history.size());
    expired.overlay(1500,{canonical,body},body.config.mode);
    const auto fallback=expired.hit(x,14,width,height);
    check(expired.has_verified()&&fallback&&fallback->text==body.text&&fallback->key=="trusted"&&
          match(paint(expired.source(),width,height),x-9,11,'T'),
          "A late verification borrowed expired geometry or lost the recovered message");
    check(expired.replay_verified(canonical.serial)&&expired.caption().find("packet end")!=std::string::npos,
          "Replay misrepresented the timing of an expired preview");
}
void verified_replay() {
    using namespace std::chrono_literals;
    using datapump::legacy::Mode;
    constexpr unsigned width=530,height=322,x=198;
    const auto start=Waterfall::Clock::time_point{};
    const auto stamp=[](int row){return (row+1)*Waterfall::row_samples;};
    const std::vector<float> samples(stamp(8450));
    Waterfall plot;plot.viewport(height);
    const auto capture=[&](int row) {
        const auto size=stamp(row);
        plot.update(std::span(samples).first(size),row,true,false,start,7,size);
    };
    capture(1000);
    Annotation first{{Mode::qpsk63,1500},"ABCDEFGHIJKL","",10};
    Annotation signed_first{first.config,first.text,"alice",11};
    signed_first.received_at=start;signed_first.timing_sources={{10,0,first.text.size()}};
    signed_first.arrivals={{first.text.size(),7,stamp(500)}};
    for(int i=0;i<12;++i)first.arrivals.push_back({std::size_t(i+1),7,stamp(200+4*i)});
    check(plot.overlay(1500,{first},first.config.mode)==0&&plot.seek(77),
          "Plaintext unexpectedly started playback");
    const auto id=plot.overlay(1500,{signed_first,first},first.config.mode);
    check(id==11&&plot.on_verification(id,start)&&plot.position()==800&&plot.replaying(),
          "Verification did not bring the first letter to the top during inspection");
    check(!plot.overlay(1500,{signed_first,first},first.config.mode)&&
          match(paint(plot.source(),width,height),x-9,11,'A'),"Replay restarted or hid the first letter");
    const auto second_window=plot;
    // A tall monitor can cover more than all available history. The
    // beginning still enters at the marker for the full slow interval.
    auto early=plot;
    early.live();
    early.viewport(2500);
    check(!early.maximum()&&early.replay_verified(id,start)&&early.position()==800&&
          early.maximum()>=early.position()&&match(paint(early.source(),width,height),x-9,11,'A'),
          "A short preamble clipped the beginning of replay to a full page");
    early.viewport(2700);
    early.advance_replay(start+640ms);
    check(early.position()==770&&early.caption().find("Replay 1.5")!=std::string::npos,
          "Changing the page size cut short a replay near the oldest audio");
    early.scroll_rows(-3);
    check(!early.replaying()&&early.position()==767&&early.live()&&!early.maximum(),
          "Manual control jumped at the edge of a partial page");
    // A 12-letter line spans 48 rows. At 1.5x those take 1024 ms.
    // Both the spectrum and its labels move by 30 rows in 640 ms while
    // capture adds 20. Irregular paints must neither lose nor add time.
    plot.advance_replay(start+13ms);
    plot.advance_replay(start+197ms);
    capture(1020);
    plot.advance_replay(start+640ms);
    check(plot.position()==790&&plot.caption().find("Replay 1.5")!=std::string::npos&&
          match(paint(plot.source(),width,height),x-9,71,'A')&&
          match(paint(second_window.source(),width,height),x-9,11,'A')&&
          !plot.advance_replay(start+640ms),"Replay speed depended on capture or presentation count");
    auto stopped=plot;
    stopped.advance_replay(start+1023ms);
    check(stopped.position()==773&&stopped.caption().find("Replay 1.5")!=std::string::npos,
          "Stopped capture changed the end of the slow interval");
    stopped.advance_replay(start+1024ms);
    check(stopped.position()==772&&stopped.caption().find("Catch up 10")!=std::string::npos&&
          match(paint(stopped.source(),width,height),x-9,19,'L'),
          "Fast scrolling began before the last verified letter passed the marker");
    stopped.advance_replay(start+1344ms);
    check(stopped.position()==672,"Catch-up required new audio or ran at the wrong rate");
    stopped.advance_replay(start+4s);
    check(!stopped.replaying()&&!stopped.position(),"Stopped capture never reached the newest available row");
    capture(1034);
    plot.advance_replay(start+1104ms); // 48 slow rows and 25 fast rows.
    check(plot.position()==761,"A delayed poll discarded elapsed time at the speed change");
    capture(1044);
    plot.advance_replay(start+1424ms);
    check(plot.position()==671,"10x playback did not close the gap to moving Live at 9x");
    capture(1125);
    plot.advance_replay(start+4s);
    check(!plot.replaying()&&!plot.position()&&plot.title().starts_with("Live"),"Replay did not return to Live");

    // A click arrives against a painted older mark after another
    // verification. Resolve the serial on that paint, not the newest one.
    plot.seek(610);
    const auto painted=plot;
    Annotation second{first.config,"MNOP","",20};
    second.arrivals={{4,7,stamp(612)}};
    Annotation signed_second{first.config,second.text,"bob",21};
    signed_second.received_at=start;signed_second.timing_sources={{20,0,4}};
    signed_second.arrivals={{4,7,stamp(1100)}};
    const auto newest=plot.overlay(1500,{signed_second,second,signed_first,first},first.config.mode);
    const auto tick=painted.hit(x,25,width,height);
    check(newest==21&&tick&&tick->confirmation&&tick->serial==11&&
          plot.replay_verified(tick->serial,start)&&plot.position()==925,
          "An older checkmark replayed the wrong message");
    const auto word=plot.hit(x,14,width,height);
    check(word&&!word->confirmation&&word->key=="alice","Verified words lost their normal tuning target");
    auto pending=plot;
    pending.on_verification(newest,start+100ms);
    check(pending.position()==925,"A new verification interrupted a selected message");
    pending.advance_replay(start+5s);
    check(pending.replaying()&&pending.position()==525,"Pending verified words were skipped");
    pending.advance_replay(start+10s);
    check(!pending.replaying()&&!pending.position(),"A pending replay restarted indefinitely");
    for(int action:{0,1,2,3,4,5}) {
        auto manual=plot;
        manual.on_verification(newest,start+1ms);
        if(action==0)manual.scroll_rows(-3);
        if(action==1)manual.scroll(-1);
        if(action==2)manual.live();
        if(action==3) {manual.seek(98,true);manual.end_drag();}
        if(action==4)manual.find_verified();
        if(action==5)manual.clear();
        const auto position=manual.position();
        check(!manual.replaying()&&!manual.advance_replay(start+10s)&&manual.position()==position,
              "Manual navigation did not stop both current and pending replay");
    }
    auto dragging=plot;
    dragging.seek(61,true);
    check(!dragging.on_verification(newest,start)&&dragging.position()==61&&!dragging.replaying(),
          "Verification took control of a moving scrollbar");
    auto recent=plot;
    plot.live();
    plot.overlay(1500,{signed_first,first},first.config.mode);
    capture(8200);
    check(plot.replay_verified(id,start)&&plot.position()==8000,"Could not replay near the history limit");
    capture(8450);
    plot.advance_replay(start+8s); // 48 slow rows, 2180 fast rows, 250 new rows.
    check(!plot.has_verified()&&plot.replaying()&&plot.position()==6022&&!plot.replay_verified(id,start+8s),
          "Expiry of already played words interrupted catch-up or allowed a new replay");
    plot=recent;
    signed_first.key.clear();signed_first.timing_sources.clear();
    plot.overlay(1500,{signed_second,second,signed_first,first},first.config.mode);
    plot.advance_replay(start+10ms);
    check(!plot.replaying()&&!plot.position()&&!plot.replay_verified(tick->serial,start),
          "A revoked or stale checkmark selected another signer");
}
void sos_alerts() {
    using namespace std::chrono_literals;
    using datapump::legacy::Mode;
    constexpr unsigned width=400,height=105,x=150;
    const auto now=Waterfall::Clock::time_point{};
    const auto stamp=[](int row){return (row+1)*Waterfall::row_samples;};
    const std::vector<float> samples(stamp(400));
    Waterfall plot;
    plot.viewport(height);
    plot.update(samples,1,true,false,now,7,samples.size());
    Annotation ordinary{{Mode::morse,1500},"SOS","",9};
    ordinary.arrivals={{3,7,stamp(220)}};
    Annotation sos{ordinary.config,"SOS","",10};
    sos.sos_snr_db=-18;
    sos.arrivals={{1,7,stamp(160)},{2,7,stamp(190)},{3,7,stamp(220)}};
    // Even accidental signature metadata must never turn a detection
    // into a signer, or provide a timing source for signed plaintext.
    sos.key="alice";sos.received_at=now;sos.timing_sources={{9,0,3}};
    check(!plot.overlay(700,{ordinary,sos})&&!plot.replaying()&&!plot.has_verified()&&
          !plot.find_verified()&&!plot.on_verification(10,now)&&!plot.replay_verified(10,now)&&
          !plot.replay_sos(9,now),"An SOS candidate and a verified message shared an identity or action");
    check(!plot.hit(x,12,width,height)&&plot.seek(160),"Late SOS discovery was painted at the live head");
    const auto image=paint(plot.source(),width,height);
    check(pixel(image,139,29,0,0,0)&&match(image,141,31,'S',true)&&match(image,141,39,'O',true)&&
          match(image,141,47,'S',true),"SOS did not stay white on black at the end of the keyed signal");
    const auto badge_matches=[](const BitmapImage& raster,unsigned top,std::string_view expected) {
        for(unsigned i=0;i<expected.size();++i)
            if(!match(raster,141,top+2+i*8,expected[expected.size()-1-i],true))return false;
        return true;
    };
    check(pixel(image,139,57,255,255,255)&&badge_matches(image,57,"-18dB"),"Expected a white SNR badge in place of a check");
    const auto label=plot.hit(x,56,width,height),badge=plot.hit(x,57,width,height);
    const auto cochannel=plot.hit(174,33,width,height);
    check(label&&label->serial==10&&!label->confirmation&&label->key.empty()&&label->sos_snr_db==-18&&
          badge&&badge->serial==10&&badge->confirmation&&badge->key.empty()&&badge->sos_snr_db==-18&&
          cochannel&&cochannel->serial==9&&!cochannel->sos_snr_db&&!cochannel->confirmation&&
          !plot.hit(x,28,width,height)&&!plot.hit(x,101,width,height),
          "SOS text, SNR and ordinary co-channel Morse did not get distinct hit targets");
    check(plot.scroll_rows(1)&&badge_matches(paint(plot.source(),width,height),56,"-18dB"),
          "One row of scrolling detached the SOS badge from its signal");
    sos.sos_snr_db=3;
    plot.overlay(700,{ordinary,sos});
    check(badge_matches(paint(plot.source(),width,height),56,"+03dB"),"An SNR update lost the positive sign or moved the label");
    check(plot.replay_sos(badge->serial,now)&&plot.position()==240&&plot.caption().find("SOS")!=std::string::npos,
          "SOS replay did not start at the first recorded mark");
    plot.advance_replay(now+640ms);
    check(plot.replaying()&&plot.position()==210,"An unverified SOS could not be replayed at 1.5×");
    plot.advance_replay(now+1280ms);
    check(plot.position()==180&&plot.caption().find("Holding")!=std::string::npos,
          "SOS replay did not hold at the last recorded mark");
    plot.advance_replay(now+11279ms);
    check(plot.replaying()&&plot.position()==180&&plot.caption().find("Holding")!=std::string::npos,
          "SOS replay ended its visible dwell early");
    plot.advance_replay(now+11344ms);
    check(plot.position()==160&&plot.caption().find("10×")!=std::string::npos,
          "SOS replay did not catch up at 10x after the dwell");
    sos.visible=false;
    plot.overlay(700,{ordinary,sos});plot.advance_replay(now+11400ms);
    check(!plot.replaying()&&!plot.position()&&!plot.replay_sos(10,now),"Hidden SOS retained a replay target");
    sos.visible=true;
    Annotation signed_text{ordinary.config,"SOS","alice",11};
    signed_text.timing_sources={{10,0,3}};
    plot.overlay(700,{sos,signed_text});
    const auto signed_hit=plot.hit(x,11,width,height);
    check(signed_hit&&signed_hit->serial==11&&!signed_hit->sos_snr_db&&signed_hit->key=="alice"&&
          !plot.replay_sos(11,now),"A signed line reused the SOS location or action");

    // Two independent calls on the same carrier, with the ordinary
    // decoder also publishing text over the older one.
    Waterfall pair;
    pair.viewport(344);
    pair.update(samples,1,true,false,now,7,samples.size());
    Annotation first{ordinary.config,"SOS","",15},second{ordinary.config,"SOS","",16};
    first.sos_snr_db=21;first.arrivals={{1,7,stamp(60)},{3,7,stamp(140)}};
    second.sos_snr_db=53;second.arrivals={{1,7,stamp(300)},{3,7,stamp(380)}};
    ordinary.arrivals=first.arrivals;
    pair.overlay(700,{ordinary,first,second});
    const auto both=paint(pair.source(),width,344);
    const auto older=pair.hit(x,297,width,344),newer=pair.hit(x,57,width,344);
    check(badge_matches(both,297,"+21dB")&&badge_matches(both,57,"+53dB")&&
          older&&older->serial==15&&newer&&newer->serial==16,
          "Successive SOS calls lost a badge or shared a replay target");
    check(pair.replay_sos(15,now)&&pair.replay_sos(16,now+100ms)&&pair.position()<200,
          "A new SOS did not preempt the previous replay");
    check(pair.live()&&!pair.replaying()&&!pair.advance_replay(now+20s),
          "Live did not cancel an SOS replay");
    check(pair.replay_sos(15,now)&&pair.seek(20)&&!pair.replaying()&&
          !pair.advance_replay(now+20s)&&pair.position()==20,
          "Manual history navigation did not cancel SOS replay");
    Annotation signed_message{{Mode::bpsk31,1700},"Hello","alice",17};
    signed_message.received_at=now;
    signed_message.arrivals={{5,7,stamp(200)}};
    pair.overlay(700,{ordinary,first,second,signed_message});
    check(pair.replay_verified(17,now)&&pair.replay_sos(16,now+100ms)&&
          pair.caption().find("SOS")!=std::string::npos,
          "A distress call did not preempt a verified replay");

    // A report at the newest row must still hold when capture advances.
    Waterfall recent;
    recent.viewport(height);
    recent.update(samples,1,true,false,now,{7,true},samples.size());
    Annotation newest{ordinary.config,"SOS","",13};
    newest.sos_snr_db=5;newest.arrivals={{3,{7,true},stamp(400)}};
    recent.overlay(700,{newest});
    check(recent.replay_sos(13,now)&&recent.replaying(),
          "A just-arrived SOS could not start a replay at Live");
    const std::vector<float> extended(stamp(440));
    recent.update(extended,2,true,false,now+1s,{7,true},extended.size());
    recent.advance_replay(now+1s);
    const int held=recent.position();
    recent.advance_replay(now+9s);
    check(recent.replaying()&&held>0&&recent.position()==held&&
          recent.caption().find("Holding")!=std::string::npos,
          "A live SOS drifted away during its dwell");
    recent.advance_replay(now+20s);
    check(!recent.replaying()&&!recent.position(),"SOS replay did not return to Live");

    // A delayed report may belong to an earlier producer with the same
    // numeric sample counter. Neither end of history may lose the badge.
    Waterfall edges;
    edges.viewport(height);
    edges.update(samples,1,true,false,now,7,samples.size());
    edges.update(samples,2,true,false,now,{7,true},samples.size());
    Annotation early{ordinary.config,"SOS","",12};
    early.sos_snr_db=0;early.arrivals={{1,7,stamp(2)},{2,7,stamp(15)},{3,7,stamp(28)}};
    Annotation late{ordinary.config,"SOS","",13};
    late.sos_snr_db=5;late.arrivals={{3,{7,true},stamp(400)}};
    Annotation absent{ordinary.config,"SOS","",14};
    absent.sos_snr_db=-2;absent.arrivals={{3,8,stamp(400)}};
    Annotation undated{ordinary.config,"SOS","",17};
    undated.sos_snr_db=-1;
    edges.overlay(700,{undated});
    check(!edges.replay_sos(17,now)&&edges.retained_labels().empty(),
          "An SOS without its original capture clock replayed unrelated audio");
    edges.overlay(700,{early,late,absent});
    check(edges.retained_labels().size()==2&&badge_matches(paint(edges.source(),width,height),37,"+05dB")&&
          !edges.replay_sos(14,now),"A missing capture was relabeled or the live SOS badge was clipped");
    check(edges.seek(edges.maximum())&&badge_matches(paint(edges.source(),width,height),33,"+00dB")&&
          match(paint(edges.source(),width,height),141,79,'S',true)&&
          edges.replay_sos(12,now)&&edges.position()==798,"Early SOS lost its badge or jumped to the wrong audio segment");
    edges.clear();
    check(!edges.replaying()&&!edges.replay_sos(12,now)&&!edges.hit(x,12,width,height),"Clear left a stale SOS target");
}
void adjacent_lines() {
    // A line break and the first byte(s) of the next line can be
    // delivered a callback apart. Their box padding must not displace
    // the rest of a long transmission, even after the body scrolls out.
    using datapump::legacy::Mode;
    for(unsigned gap:{1,2,3,4}) {
        Waterfall plot;
        plot.viewport(322);
        Annotation body{{Mode::olivia4_2000,1500},"CQ TEST 73","",1};
        Annotation wire{body.config,"DP","",2};
        // Include a preamble so the oldest page can show the whole body.
        const std::vector<float> pcm(101*Waterfall::row_samples);
        auto update=[&](unsigned row) {
            const auto end=(row+1)*Waterfall::row_samples;
            plot.update(pcm,row,true,false,Waterfall::Clock::time_point{},3,end);
            return end;
        };
        body.arrivals={{body.text.size(),3,update(100)}};
        plot.overlay(1500,{body},body.config.mode);
        body.arrivals.clear();
        for(unsigned n=0;n<100;++n) {
            if(n) {wire.text+="XY";++wire.updates;}
            wire.arrivals={{wire.text.size(),3,update(100+gap+n*4)}};
            plot.overlay(1500,{wire,body},body.config.mode);
            const auto hit=plot.hit(198,14,530,322);
            check(hit&&hit->serial==wire.serial,"Previous line pushed the rest of the attachment off carrier");
        }
        plot.seek(390);
        const auto older=plot.hit(198,70,530,322);
        check(older&&older->serial==body.serial,"Keeping the wire on carrier erased its plaintext");
    }
}
void simultaneous_streams() {
    using datapump::legacy::Mode;
    Waterfall plot;
    plot.viewport(322);
    Annotation wide{{Mode::olivia4_2000,1500},"","",1};
    Annotation narrow{{Mode::qpsk63,3100},"","",2};
    const std::vector<float> pcm(1280);
    for(unsigned n=1;n<=128;++n) {
        const auto end=256+n*1024;
        plot.update(pcm,n,true,false,Waterfall::Clock::time_point{},1,end);
        wide.text+="AB";narrow.text+="Q";
        for(auto* a:{&wide,&narrow}) {
            ++a->updates;a->arrivals={{a->text.size(),1,end}};
        }
        plot.overlay(1500,{narrow,wide},wide.config.mode);
    }
    for(int offset:{0,1,72,401}) {
        plot.seek(offset);
        for(int y:{14,97,223,302}) {
            const auto a=plot.hit(198,y,530,322),b=plot.hit(410,y,530,322);
            check(a&&a->text==wide.text&&a->config.mode==wide.config.mode&&a->config.carrier_hz==1500&&
                  b&&b->text==narrow.text&&b->config.mode==narrow.config.mode&&b->config.carrier_hz==3100,
                  "Concurrent signals lost independent tuning targets in live or historical audio");
            check(!plot.hit(304,y,530,322),"A real second signal caused a stray label between carriers");
        }
    }
}
void capture_and_drag() {
    Waterfall plot;
    const std::vector<float> pcm(1280);
    const auto stamp=[](unsigned n){return 256+1024*n;};
    const auto time=Waterfall::Clock::time_point{};
    for(unsigned i=1;i<=50;++i)
        plot.update(pcm,i,true,false,time,5,stamp(i));
    check(plot.history_size()==200&&plot.maximum()==104,"A batched poll lost audio rows");
    check(!plot.update(pcm,51,true,false,time,5,stamp(50)),"The same samples scrolled twice");
    Annotation replay{{},"AB","signer",1};
    replay.arrivals={{1,5,181*256},{2,5,195*256}};
    plot.overlay(1500,{replay});
    const auto live=paint(plot.source(),400,297);
    check(match(live,141,31,'A')&&match(live,141,17,'B'),"A discovery replay collapsed several observations into now");
    check(plot.scroll_rows(Waterfall::wheel_rows)&&plot.position()==3,"Wheel failed to move exactly three rows");
    check(plot.seek(10,true),"Could not begin thumb gesture");
    const auto initial=paint(plot.source(),400,297);
    for(unsigned i=51;i<=55;++i)plot.update(pcm,i,true,false,time,5,stamp(i));
    plot.seek(10,true);
    check(plot.position()==10&&plot.maximum()==104&&initial.pixels()==paint(plot.source(),400,297).pixels(),
          "New PCM moved the thumb or the selected audio under a stationary pointer");
    plot.seek(11,true);
    check(match(paint(plot.source(),400,297),141,20,'A'),"Gesture forgot its original audio row");
    check(plot.seek(11,false)&&plot.position()==31&&plot.maximum()==124&&
          match(paint(plot.source(),400,297),141,20,'A'),"Release changed the selected sample");
    plot.seek(5,true);plot.update(pcm,56,true,false,time,5,stamp(56));plot.seek(0,false);
    check(!plot.position()&&plot.maximum()==128,"Moving the thumb to zero failed to follow live audio");
    plot.clear();
    check(!plot.update(pcm,56,true,false,time,5,stamp(56))&&!plot.history_size(),"Clear replayed previously sampled rows");
    check(plot.update(pcm,57,true,false,time,5,stamp(56)+256)&&plot.history_size()==1,"Clear dropped new PCM or repeated old windows");
    // Borrow an independent external capture with the same numeric
    // counter, then return to a short local segment with the same number.
    check(plot.update(pcm,1,true,false,time,{5,true},1280)&&plot.history_size()==5,
          "Session sample position froze an independent monitor clock");
    Annotation borrowed{{},"A","signer",2};
    borrowed.arrivals={{1,{5,true},512}};
    plot.overlay(1500,{borrowed});
    check(match(paint(plot.source(),400,297),141,14,'A'),"External label attached to an older Session row");
    check(plot.update(pcm,2,true,false,time,5,1280)&&plot.history_size()==9,
          "Returning from the monitor lost the first Session rows");
    Annotation returned{{},"B","signer",3};
    returned.arrivals={{1,5,512}};
    plot.overlay(1500,{returned});
    check(match(paint(plot.source(),400,297),141,14,'B'),"Session label crossed a producer change");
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
    check(plot.position()==0&&plot.can_scroll_back()&&plot.scroll(1)&&plot.position()==96&&plot.pages_back()==1,"Could not scroll one page");
    check(plot.caption().find("History · 3.07 s back")!=std::string::npos,"History did not show the actual audio offset");
    auto hit=plot.hit(145,18,400,320);
    check(hit&&hit->key=="signer","Historical signer hit failed");
    const auto snapshot=paint(plot.source(),400,320).pixels();
    const auto revision=plot.revision();
    push(201,205);
    check(plot.position()==101&&plot.pages_back()==2&&plot.revision()>revision,"Historical view did not remain anchored");
    check(snapshot==paint(plot.source(),400,320).pixels(),"Incoming audio moved the historical viewport");
    hit=plot.hit(145,18,400,320);
    check(hit&&hit->key=="signer","Historical hit moved after new audio");
    auto hidden=old;hidden.visible=false;
    plot.overlay(1500,{hidden});
    check(!plot.hit(145,18,400,320),"Hidden historical label remains selectable");
    auto revoked=old;revoked.key.clear();
    Annotation fresh{{}, "LIVE", "",2};fresh.updates=1;
    plot.overlay(1500,{fresh,revoked});
    hit=plot.hit(145,18,400,320);
    check(hit&&hit->key.empty()&&hit->text=="OLDER","Historical trust update moved the label");
    check(!plot.hit(145,12,400,320),"New label appeared in old viewport");
    check(plot.live()&&plot.pages_back()==0,"Return to live failed");
    check(plot.hit(145,12,400,320)->text=="LIVE","Live label not restored");
    auto oldest=fresh;oldest.serial=3;oldest.text=std::string(96,'X');oldest.key="oldest signer";
    plot.overlay(1500,{oldest});
    push(206,205+Waterfall::retained_rows-100);
    check(plot.history_size()==Waterfall::retained_rows,"History retention bound incorrect");
    const int limit=Waterfall::retained_rows-96;
    check(plot.maximum()==limit,"A long message extended the scrollbar past the audio boundary");
    plot.seek(limit);
    const auto label=plot.hit(145,12,400,320);
    check(label&&label->key==oldest.key&&plot.retained_labels().front().text==oldest.text,
          "Oldest annotation was cut off at the audio boundary");
    check(plot.live(),"Oldest annotation was stuck in history");
    plot.overlay(1500,{});
    const auto pages=(limit+95)/96;
    check(plot.scroll(100)&&plot.pages_back()==pages&&!plot.can_scroll_back(),
        "Oldest retained page was not reachable");
    check(!plot.scroll(1)&&plot.scroll(-1)&&plot.pages_back()==pages-1,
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
void interruptions() {
    Waterfall plot;
    plot.viewport(40);
    const std::vector<float> pcm(512);
    using namespace std::chrono_literals;
    auto now=Waterfall::Clock::time_point{};
    const auto red_rows=[](const BitmapImage& image) {
        std::vector<unsigned> rows;
        for(unsigned y=0;y<image.height();++y) {
            unsigned x=0;
            while(x<image.width()&&pixel(image,x,y,theme::waterfall_break))++x;
            if(x==image.width())rows.push_back(y);
        }
        return rows;
    };
    const auto bar=[](const BitmapImage& image,unsigned top) {
        for(unsigned y=top;y<top+5;++y)for(unsigned x=0;x<image.width();++x)
            if(!pixel(image,x,y,255,0,0))return false;
        return true;
    };
    const auto has_bar=[&](const BitmapImage& image) {
        for(unsigned y=0;y+5<=image.height();++y)if(bar(image,y))return true;
        return false;
    };
    std::uint64_t revision=0;
    const auto push=[&](AudioSegment segment,std::uint64_t end) {
        plot.update(pcm,++revision,true,false,now,segment,end);
    };
    // Startup and quiet PCM remain a continuous spectrum.
    for(unsigned i=0;i<60;++i)push(1,512+i*256);
    check(!has_bar(paint(plot.source(),80,40)),"Startup or silence produced an interruption");
    plot.update({},revision,false,false,now,1);
    check(bar(paint(plot.source(),80,40),9),"Stopping capture did not mark the live head");
    // Several rows arrive together after the restart. The bar stays with
    // the first new row and can be reached in history.
    now+=1s;
    for(unsigned i=0;i<8;++i)push(2,512+i*256);
    const auto live=paint(plot.source(),80,40);
    check(bar(live,17),"Restart bar did not follow its first new row");
    check(plot.seek(7)&&bar(paint(plot.source(),80,40),10),
          "Scrolling did not preserve the interruption");
    check(plot.live()&&bar(paint(plot.source(),140,60),17),
          "Resizing lost the interruption");
    // A different PCM owner can change without an inactive poll.
    now+=2s;
    push(AudioSegment{2,true},512);
    check(bar(paint(plot.source(),80,40),10),"Changing audio owner did not mark the boundary");
    // A missing timed hop is also a discontinuity in the same segment.
    push(AudioSegment{2,true},512+33*256);
    check(bar(paint(plot.source(),80,40),10),"Missing PCM did not mark the boundary");
    plot.clear();
    check(!has_bar(paint(plot.source(),80,40)),"Clear retained an interruption");
    push(3,512);
    check(red_rows(paint(plot.source(),80,40)).empty(),"First capture after Clear produced an interruption");
    for(unsigned i=1;i<45;++i)push(3,512+i*256);
    plot.update({},revision,false,false,now,3);
    const auto stopped=plot.source();
    now+=999ms;
    push(4,512);
    const auto line=[&](unsigned y) {
        return red_rows(paint(plot.source(),80,40))==std::vector<unsigned>{y};
    };
    check(line(10)&&bar(paint(stopped,80,40),9),"999ms gap or immutable pending bar had wrong size");
    for(unsigned i=1;i<8;++i)push(4,512+i*256);
    check(line(17)&&plot.seek(7)&&line(10)&&plot.live()&&
          red_rows(paint(plot.source(),140,60))==std::vector<unsigned>{17},
          "A short interruption moved or grew when scrolling or resizing");
    plot.clear();
    push(5,512);
    push(5,512+3*256);
    check(line(10),"Short missing PCM interval missing its one-pixel line");
    plot.clear();
    push(6,512);
    now+=80ms;
    push({6,true},512);
    check(line(10),"Rapid audio owner handoff did not leave a thin line");
    plot.clear();
    push(7,512);
    push(8,512);
    check(bar(paint(plot.source(),80,40),10),"An unmeasured device change lost its thick bar");
}
}
int main() {
    try {run();falling_letters();close_arrivals();long_messages();history();continuous_stream();verified_positions();verified_line_breaks();verified_replay();sos_alerts();adjacent_lines();simultaneous_streams();capture_and_drag();interruptions();std::cout<<"Legacy waterfall overlays and history passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
