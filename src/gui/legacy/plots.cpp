#include "plots.hpp"
#include "../theme.hpp"
#include "../framebuffer_font.hpp"
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <numbers>
#include <unordered_map>
namespace datapump::gui::legacy_ui {
namespace {
// The label reads from top to bottom, with each glyph rotated clockwise.
// Labels stay on their frequency and move down only when another label
// occupies the same space. The newest entries should be supplied first.
struct Label {
    unsigned x,y,w,h,characters;
    std::size_t annotation;
};
constexpr unsigned glyph_w=8,glyph_h=18,padding=2,marker_height=9;
unsigned frequency_x(double hz,unsigned width) {
    if(width<2||!std::isfinite(hz))return 0;
    return static_cast<unsigned>(std::lround(std::clamp(hz,0.,4000.)*(width-1)/4000.));
}
std::vector<Label> label_layout(const std::vector<Annotation>& messages,
                               const std::vector<std::uint64_t>& rows,std::uint64_t current_row,
                               unsigned width,unsigned height) {
    std::vector<Label> labels;
    if(width<glyph_h+2*padding||height<marker_height+glyph_w+2*padding)return labels;
    const unsigned w=glyph_h+2*padding;
    const auto label_x=[&](const Annotation& message) {
        const unsigned center=frequency_x(message.config.carrier_hz,width);
        return std::min(center>w/2?center-w/2:0,width-w);
    };
    for(std::size_t i=0;i<messages.size();++i) {
        const auto& message=messages[i];
        if(!message.visible||message.text.empty()||!std::isfinite(message.config.carrier_hz)||
           message.config.carrier_hz<0||message.config.carrier_hz>4000||rows[i]>current_row)continue;
        const auto age=current_row-rows[i];
        if(age>=Waterfall::history_capacity)continue;
        auto count=static_cast<unsigned>(std::min<std::size_t>(64,message.text.size()));
        const unsigned x=label_x(message);
        // A long new line must leave room for recent observations sharing
        // its frequency. Isolated messages can use the full plot height.
        unsigned sharing=1;
        for(std::size_t j=i+1;j<messages.size()&&sharing<3;++j) {
            const auto& older=messages[j];
            if(!older.visible||older.text.empty()||rows[j]>current_row||current_row-rows[j]>=Waterfall::history_capacity||
               !std::isfinite(older.config.carrier_hz)||older.config.carrier_hz<0||older.config.carrier_hz>4000)continue;
            const auto other=label_x(older);
            if(x<other+w+1&&other<x+w+1)++sharing;
        }
        unsigned y=std::max(marker_height,static_cast<unsigned>(age*height/Waterfall::history_capacity));
        unsigned characters=0,h=0;
        for(;;) {
            if(y>=height||height-y<2*padding+glyph_w)break;
            const auto lane_height=(height-y+2)/sharing;
            const unsigned budget=lane_height>2*padding+2?(lane_height-2*padding-2)/glyph_w:0;
            characters=std::min(count,std::max(1U,budget));
            h=characters*glyph_w+2*padding;
            unsigned next=y;
            for(const auto& previous:labels) {
                if(x<previous.x+previous.w+1&&previous.x<x+w+1&&
                   y<previous.y+previous.h+1&&previous.y<y+h+1)
                    next=std::max(next,previous.y+previous.h+2);
            }
            if(next==y)break;
            y=next;
            characters=0; // Recompute the remaining space after each collision.
        }
        if(characters&&y<=height&&h<=height-y)labels.push_back({x,y,w,h,characters,i});
    }
    return labels;
}
unsigned glyph_coverage(unsigned char ch,unsigned x,unsigned y) {
    // x/y address the rotated glyph. Reuse the shared DejaVu Sans Mono atlas.
    if(ch<32||ch>126)ch='?';
    const auto size=framebuffer::font::sizes[1];
    const unsigned row=glyph_h-1-x,col=y;
    const auto index=size.offset+static_cast<std::size_t>(ch-32)*size.width*size.height+
        static_cast<std::size_t>(row*size.width+col);
    const auto packed=framebuffer::font::pixels[index/2];
    return ((index%2)?packed&15:packed>>4)*17U;
}
}
struct Waterfall::Frame {
    std::deque<std::array<float,256>> rows;
    std::vector<Annotation> messages;
    std::vector<std::uint64_t> message_rows;
    std::uint64_t current_row=0;
    std::size_t offset=0;
    double carrier_hz=1500;
    bool active=false,transmitting=false;
};
Waterfall::Waterfall():frame_(std::make_shared<Frame>()) {}
void Waterfall::overlay(double carrier_hz,std::vector<Annotation> messages) {
    // Bound retained display data even if a producer presents a large batch.
    if(messages.size()>annotation_capacity)messages.resize(annotation_capacity);
    for(auto& message:messages) {
        if(message.text.size()>256)message.text.resize(256);
        if(message.key.size()>256)message.key.resize(256);
    }
    if(!std::isfinite(carrier_hz))carrier_hz=1500;
    carrier_hz=std::clamp(carrier_hz,0.,4000.);
    const auto same=[](const Annotation& a,const Annotation& b) {
        return a.config.mode==b.config.mode&&a.config.carrier_hz==b.config.carrier_hz&&
            a.config.squelch==b.config.squelch&&a.config.historical_search==b.config.historical_search&&
            a.text==b.text&&a.key==b.key&&a.serial==b.serial&&a.visible==b.visible&&a.updates==b.updates&&
            a.observation==b.observation;
    };
    if(carrier_hz==frame_->carrier_hz&&messages.size()==frame_->messages.size()&&
       std::equal(messages.begin(),messages.end(),frame_->messages.begin(),same))return;
    auto next=std::make_shared<Frame>(*frame_);
    next->message_rows.clear();
    std::vector<bool> used(frame_->messages.size());
    std::unordered_map<std::uint64_t,std::size_t> prior;
    for(std::size_t i=0;i<frame_->messages.size();++i)
        if(frame_->messages[i].serial)prior.emplace(frame_->messages[i].serial,i);
    for(const auto& message:messages) {
        auto row=frame_->current_row;
        // Hiding, blocking or downgrading a label must not make an old
        // observation appear live again when its visibility changes.
        const auto retain=[&](std::size_t i) {
            if(message.updates==frame_->messages[i].updates)row=frame_->message_rows[i];
            used[i]=true;
        };
        if(message.serial) {
            const auto it=prior.find(message.serial);
            if(it!=prior.end()&&!used[it->second])retain(it->second);
        } else {
            for(std::size_t i=0;i<frame_->messages.size();++i)if(!used[i]&&same(message,frame_->messages[i])) {
                retain(i);break;
            }
        }
        next->message_rows.push_back(row);
    }
    next->carrier_hz=carrier_hz;next->messages=std::move(messages);
    frame_=std::move(next);++revision_;
}
std::optional<Annotation> Waterfall::hit(unsigned x,unsigned y,unsigned width,unsigned height) const {
    if(x>=width||y>=height||width>16384||height>16384)return {};
    for(const auto& label:label_layout(frame_->messages,frame_->message_rows,frame_->current_row-frame_->offset,width,height))
        if(x>=label.x&&x<label.x+label.w&&y>=label.y&&y<label.y+label.h)
            return frame_->messages[label.annotation];
    return {};
}
bool Waterfall::update(std::span<const float> samples,std::uint64_t audio_revision,bool active,bool transmitting,Clock::time_point now) {
    const bool audio_new=(!have_audio_revision_||audio_revision!=audio_revision_)&&samples.size()>=512;
    const bool state_new=active!=frame_->active||transmitting!=frame_->transmitting;
    if(!audio_new&&!state_new)return false;
    if(audio_new&&have_audio_revision_&&!state_new&&now-last_update_<std::chrono::milliseconds(100))return false;
    auto next=std::make_shared<Frame>(*frame_);next->active=active;next->transmitting=transmitting;
    if(audio_new) {
        std::array<std::complex<double>,512> fft{};
        samples=samples.last(512);
        for(std::size_t i=0;i<512;++i) {
            unsigned reversed=0;for(unsigned bit=0;bit<9;++bit)reversed=(reversed<<1)|((i>>bit)&1);
            fft[reversed]=(std::isfinite(samples[i])?samples[i]:0.)*(.5-.5*std::cos(2*std::numbers::pi*i/511));
        }
        for(std::size_t size=2;size<=512;size*=2) {
            const auto step=std::polar(1.,-2*std::numbers::pi/size);
            for(std::size_t start=0;start<512;start+=size) {
                std::complex<double> phase=1;
                for(std::size_t offset=0;offset<size/2;++offset) {
                    const auto even=fft[start+offset],odd=phase*fft[start+offset+size/2];
                    fft[start+offset]=even+odd;fft[start+offset+size/2]=even-odd;phase*=step;
                }
            }
        }
        std::array<float,256> bins{};
        for(std::size_t i=0;i<bins.size();++i)bins[i]=static_cast<float>(20*std::log10(std::max(1e-6,std::abs(fft[i])/128.)));
        if(next->rows.size()==retained_rows)next->rows.pop_front();
        next->rows.push_back(bins);++next->current_row;audio_revision_=audio_revision;have_audio_revision_=true;last_update_=now;
        // A historical view remains on the same samples as live audio arrives.
        // Once the oldest retained page expires, keep the nearest available page.
        if(next->offset)next->offset=std::min(next->offset+1,
            next->rows.size()>history_capacity?next->rows.size()-history_capacity:0);
    }
    frame_=std::move(next);++revision_;return true;
}
std::size_t Waterfall::history_size() const {return frame_->rows.size();}
bool Waterfall::scroll(int pages) {
    const auto limit=frame_->rows.size()>history_capacity?frame_->rows.size()-history_capacity:0;
    const auto next=static_cast<std::size_t>(std::clamp(
        static_cast<std::int64_t>(frame_->offset)+static_cast<std::int64_t>(pages)*static_cast<std::int64_t>(history_capacity),
        std::int64_t{0},static_cast<std::int64_t>(limit)));
    if(next==frame_->offset)return false;
    auto updated=std::make_shared<Frame>(*frame_);
    updated->offset=next;frame_=std::move(updated);++revision_;return true;
}
bool Waterfall::live() {return scroll(-static_cast<int>(scrollback_pages+1));}
void Waterfall::clear() {
    auto next=std::make_shared<Frame>();
    next->carrier_hz=frame_->carrier_hz;
    next->active=frame_->active;
    next->transmitting=frame_->transmitting;
    frame_=std::move(next);
    // The next update may carry the same audio revision as the cleared view.
    have_audio_revision_=false;
    last_update_={};
    ++revision_;
}
std::size_t Waterfall::pages_back() const {return (frame_->offset+history_capacity-1)/history_capacity;}
bool Waterfall::can_scroll_back() const {return frame_->rows.size()>history_capacity&&frame_->offset<frame_->rows.size()-history_capacity;}
std::string Waterfall::caption() const {
    if(frame_->rows.empty())return "Waiting for audio · 0–4 kHz";
    if(frame_->offset)return "0–4 kHz · History · "+std::to_string(pages_back())+" page(s) back";
    return "0–4 kHz · −120…0 dBFS · newest at top";
}
std::string Waterfall::title() const {
    return std::string(frame_->offset?"History ":frame_->active?"Live ":"Retained ")+
        (frame_->transmitting?"TX waterfall":"RX waterfall");
}
BitmapSource Waterfall::source() const {
    return BitmapSource([frame=frame_](const BitmapRequest& r,const BitmapSink& sink,bool preference) {
        if(!r.width||!r.height||!r.damage.width||!r.damage.height||r.damage.x>=r.width||r.damage.y>=r.height)return;
        if(r.width>16384||r.height>16384)throw std::invalid_argument("Legacy waterfall exceeds display bounds");
        const bool color=preference&&r.supports_rgb24&&!r.monochrome;
        const auto format=r.monochrome?PixelFormat::mono1:color?PixelFormat::rgb24:PixelFormat::gray8;
        const auto width=std::min(r.damage.width,r.width-r.damage.x),height=std::min(r.damage.height,r.height-r.damage.y);
        std::vector<unsigned char> row(pixel_row_bytes(width,format));
        const auto labels=label_layout(frame->messages,frame->message_rows,frame->current_row-frame->offset,r.width,r.height);
        const auto marker=frequency_x(frame->carrier_hz,r.width);
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        for(unsigned y=r.damage.y;y<r.damage.y+height;++y) {
            std::fill(row.begin(),row.end(),0);
            const auto ink=[&](unsigned x,theme::Rgb rgb,unsigned char gray) {
                if(x<r.damage.x||x>=r.damage.x+width)return;
                const auto i=x-r.damage.x;
                if(format==PixelFormat::rgb24) {row[3*i]=rgb.red;row[3*i+1]=rgb.green;row[3*i+2]=rgb.blue;}
                else if(format==PixelFormat::gray8)row[i]=gray;
                else {
                    const auto mask=static_cast<unsigned char>(0x80U>>(i%8));
                    if(gray>=128)row[i/8]|=mask;
                    else row[i/8]&=static_cast<unsigned char>(~mask);
                }
            };
            for(unsigned i=0;i<width;++i) {
                const auto x=r.damage.x+i,age=static_cast<unsigned>(y*history_capacity/r.height+frame->offset);
                unsigned char level=theme::background;
                if(age<frame->rows.size()) {
                    const auto& bins=frame->rows[frame->rows.size()-1-age];
                    const auto first=static_cast<std::size_t>(x)*bins.size()/r.width;
                    const auto last=std::min(bins.size(),std::max(first+1,static_cast<std::size_t>(x+1)*bins.size()/r.width));
                    float peak=-120;for(auto bin=first;bin<last;++bin)peak=std::max(peak,bins[bin]);
                    level=static_cast<unsigned char>(std::lround(std::clamp((peak+120.)/120.,0.,1.)*255));
                }
                if(format==PixelFormat::rgb24) {const auto p=theme::waterfall_palette[level];row[3*i]=p.red;row[3*i+1]=p.green;row[3*i+2]=p.blue;}
                else if(format==PixelFormat::gray8)row[i]=level;
                else if(level>=bayer[y%4][x%4]*16+8)row[i/8]|=static_cast<unsigned char>(0x80U>>(i%8));
            }
            // A thin red line preserves the spectrum on either side. Its
            // triangular head remains visible even before audio arrives.
            ink(marker,{255,0,0},255);
            if(y<marker_height) {
                const unsigned radius=(marker_height-1-y)/2;
                for(unsigned d=1;d<=radius;++d) {
                    if(marker>=d)ink(marker-d,{255,0,0},255);
                    if(d<r.width-marker)ink(marker+d,{255,0,0},255);
                }
            }
            for(const auto& label:labels) {
                if(y<label.y||y>=label.y+label.h)continue;
                const auto& annotation=frame->messages[label.annotation];
                const bool authenticated=!annotation.key.empty();
                const auto text=authenticated?theme::auth_text:theme::unsigned_text;
                for(unsigned x=label.x;x<label.x+label.w;++x) {
                    const auto dx=x-label.x,dy=y-label.y;
                    if(authenticated&&(dx==0||dy==0||dx+1==label.w||dy+1==label.h)) {
                        ink(x,theme::auth_outline,255);
                    } else {
                        unsigned coverage=0;
                        if(dx>=padding&&dx<padding+glyph_h&&dy>=padding&&dy<label.h-padding) {
                            const unsigned offset=dy-padding,index=offset/glyph_w;
                            const bool clipped=label.characters<annotation.text.size()&&label.characters>=4;
                            const auto ch=clipped&&index+2>=label.characters?'.':annotation.text[index];
                            coverage=glyph_coverage(static_cast<unsigned char>(ch),dx-padding,offset%glyph_w);
                        }
                        const auto blend=[coverage](unsigned char component) {
                            return static_cast<unsigned char>((component*coverage+127)/255);
                        };
                        ink(x,{blend(text.red),blend(text.green),blend(text.blue)},
                            blend(authenticated?230:200));
                    }
                }
            }
            sink(r.damage.x,y,{width,1,row.size(),format,row.data()});
        }
    });
}
}
