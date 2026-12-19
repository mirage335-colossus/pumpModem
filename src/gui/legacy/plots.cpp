#include "plots.hpp"
#include "../theme.hpp"
#include "../framebuffer_font.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <numbers>
#include <ranges>
#include <unordered_map>
namespace datapump::gui::legacy_ui {
namespace {
// Each run records the suffix first decoded on one spectrum row. New
// letters enter at the top. A counterclockwise line reads in arrival
// order, from older (lower) audio toward newer (higher) audio.
constexpr int glyph_w=8,glyph_h=18,padding=2,marker_height=9;
constexpr int strip_width=glyph_h+2*padding;
constexpr int page_rows=Waterfall::history_capacity;
constexpr int page_chars=page_rows;
struct Segment {
    std::uint64_t row;
    int first,end;
    // Hold the visible prefix during inspection. Filters and key revocation
    // still apply immediately, even when a message has stopped growing.
    int inspected_end=0,order=0,delay=0;
    int visible_end(int offset) const {return offset?std::min(end,inspected_end):end;}
};
using Anchors=std::vector<std::vector<Segment>>;
struct Label {
    int x,y,h;
    std::size_t annotation;
    int newest;
    bool overflow=false;
};
unsigned frequency_x(double hz,unsigned width) {
    if(width<2||!std::isfinite(hz))return 0;
    return static_cast<unsigned>(std::lround(std::clamp(hz,0.,4000.)*(width-1)/4000.));
}
bool displayable(const Annotation& message,std::uint64_t age) {
    return message.visible&&!message.text.empty()&&age<Waterfall::retained_rows&&
        message.config.carrier_hz>=0&&message.config.carrier_hz<=4000;
}
std::vector<Label> label_layout(const std::vector<Annotation>& messages,
                               const Anchors& anchors,std::uint64_t current_row,
                               int offset,int width,int height) {
    std::vector<Label> labels;
    const int usable=height-marker_height;
    if(width<strip_width||usable<glyph_w+2*padding)return labels;
    struct Chunk {
        int x,y,join_until,first,end;
        std::size_t annotation;
        bool continues;
        int order;
        std::size_t last_label=std::string::npos;
    };
    std::vector<Chunk> chunks;
    for(std::size_t i=0;i<messages.size();++i) {
        const auto& message=messages[i];
        for(const auto& segment:std::views::reverse(anchors[i])) {
            const auto age=current_row-segment.row;
            if(!displayable(message,age))continue;
            const int x=std::clamp(int(frequency_x(message.config.carrier_hz,width))-strip_width/2,0,width-strip_width);
            const int end=segment.visible_end(offset);
            // Keep ordinary labels with their audio. Every segment also
            // gets an interval with first claim on its own carrier. This
            // makes a completely covered message reachable by scrolling.
            const int reading=offset-int(age)-segment.delay;
            const bool priority=reading>=0&&reading<end-segment.first;
            const int relative=priority?-reading:int(age)-offset;
            const int last=end+std::min(0,relative);
            if(last<=segment.first||relative>=page_rows)continue;
            const int row=std::max(0,relative);
            const int y=std::min(height-glyph_w-2*padding,marker_height+row*usable/page_rows);
            // Compare adjacent arrivals before rounding to pixels. A
            // short burst must not close an earlier pause. The time span
            // of a batch excludes box padding and uses 1/page_rows pixels.
            const int start=row*usable;
            const int join_until=start+(last-segment.first)*glyph_w*page_rows;
            if(!chunks.empty()&&chunks.back().annotation==i&&!priority) {
                auto& prior=chunks.back();
                if(prior.first==last&&start<=prior.join_until) {
                    prior.join_until=join_until;
                    prior.first=std::max(segment.first,prior.end-page_chars);
                    prior.continues|=prior.first>segment.first;
                    continue;
                }
            }
            chunks.push_back({x,y,join_until,std::max(segment.first,last-page_chars),last,i,last-segment.first>page_chars,
                              priority?-1:segment.order});
        }
    }
    std::ranges::sort(chunks,[](const Chunk& a,const Chunk& b) {
        return a.y==b.y?a.order<b.order:a.y<b.y;
    });
    const auto overlaps=[](int x,int other){return std::abs(x-other)<strip_width+1;};
    const auto place=[&](Chunk& chunk,int x,int y,int count) {
        const int h=count*glyph_w+2*padding;
        chunk.last_label=labels.size();
        labels.push_back({x,y,h,chunk.annotation,chunk.end-1});
        chunk.end-=count;
    };
    // Reserve the carrier for each signal before placing continuations.
    // Track the bottom of occupied columns to avoid quadratic collision
    // searches when many carriers report small batches at the same time.
    std::vector<int> free_y(width,marker_height);
    for(std::size_t index=0;index<chunks.size();++index) {
        auto& chunk=chunks[index];
        const int y=std::max(chunk.y,free_y[chunk.x]);
        const int room=height-y;
        if(room<glyph_w+2*padding)continue;
        int sharing=1;
        const int max_strips=(room+2)/(glyph_w+2*padding+2);
        for(std::size_t j=index+1;j<chunks.size()&&sharing<max_strips;++j) {
            if(chunks[j].y>=y+(chunk.end-chunk.first)*glyph_w+2*padding+2)break;
            if(overlaps(chunk.x,chunks[j].x))++sharing;
        }
        const int count=std::min(chunk.end-chunk.first,((room+2)/sharing-2*padding-2)/glyph_w);
        place(chunk,chunk.x,y,count);
        const int bottom=y+labels.back().h+2;
        for(int x=std::max(0,chunk.x-strip_width);x<=std::min(width-1,chunk.x+strip_width);++x)
            free_y[x]=std::max(free_y[x],bottom);
    }
    // Fit whole glyphs below the actual anchor. Keep the wrap points
    // stable on descent so an old signal never fans out across the band
    // just because it is near the lower edge.
    for(auto& chunk:chunks) {
        const int direction=chunk.x<(width-strip_width)/2?1:-1;
        const int capacity=(usable-2*padding)/glyph_w;
        const int fits=(height-chunk.y-2*padding)/glyph_w;
        int columns=(chunk.end-chunk.first+capacity-1)/capacity;
        if(chunk.last_label!=std::string::npos&&fits<capacity&&
           labels[chunk.last_label].h==fits*glyph_w+2*padding)
            columns=(chunk.end-chunk.first+fits-1)/capacity;
        for(int side:{direction,-direction}) {
            const int step=side*(strip_width+2);
            for(int x=chunk.x+step;columns>0&&chunk.first<chunk.end&&x>=0&&x+strip_width<=width;x+=step) {
                const int count=std::min(fits,chunk.end-chunk.first);
                const int bottom=chunk.y+count*glyph_w+2*padding;
                if(std::ranges::any_of(labels,[&](const auto& prior) {
                    return overlaps(x,prior.x)&&chunk.y<prior.y+prior.h+1&&prior.y<bottom+1;
                }))continue;
                place(chunk,x,chunk.y,count);
                --columns;
            }
        }
        if((chunk.continues||chunk.first<chunk.end)&&chunk.last_label!=std::string::npos)
            labels[chunk.last_label].overflow=true;
    }
    return labels;
}
unsigned glyph_coverage(unsigned char ch,unsigned x,unsigned y) {
    // x/y address the rotated glyph. Reuse the shared DejaVu Sans Mono atlas.
    if(ch<32||ch>126)ch='?';
    const auto size=framebuffer::font::sizes[1];
    const unsigned row=x,col=glyph_w-1-y;
    const auto index=size.offset+static_cast<std::size_t>(ch-32)*size.width*size.height+
        static_cast<std::size_t>(row*size.width+col);
    const auto packed=framebuffer::font::pixels[index/2];
    return ((index%2)?packed&15:packed>>4)*17U;
}
}
struct Waterfall::Frame {
    struct Row {Clock::time_point observed;std::array<float,256> bins;};
    std::deque<Row> rows;
    std::vector<Annotation> messages;
    Anchors anchors;
    std::uint64_t current_row=0;
    int offset=0;
    void arrange() {
        // A message may be taller than the separation between signals.
        // Assign non-overlapping reading intervals in capture order. Keep
        // the tie-break order when a growing line moves to the front of
        // live traffic. Delay is measured from the original audio row.
        std::vector<Segment*> segments;
        int order=0;
        for(std::size_t i=0;i<messages.size();++i)for(auto& s:std::views::reverse(anchors[i])) {
            if(!offset)s.order=order++;
            if(displayable(messages[i],current_row-s.row)&&s.visible_end(offset)>s.first)
                segments.push_back(&s);
        }
        std::ranges::sort(segments,[](const Segment* a,const Segment* b) {
            return a->row==b->row?a->order<b->order:a->row>b->row;
        });
        int next=0;
        for(auto* segment:segments) {
            const int age=int(current_row-segment->row);
            next=std::max(next,age);
            segment->delay=next-age;
            next+=segment->visible_end(offset)-segment->first;
        }
    }
    int maximum() const {
        int limit=std::max(0,int(rows.size())-page_rows);
        for(std::size_t i=0;i<messages.size();++i)for(const auto& segment:anchors[i]) {
            const auto age=current_row-segment.row;
            if(!displayable(messages[i],age))continue;
            // A strip may only fit a single character on one of the two
            // displays. Let the thumb reach the last character directly.
            const int length=segment.visible_end(offset)-segment.first;
            if(length>0)limit=std::max(limit,int(age)+segment.delay+length-1);
        }
        return limit;
    }
    double carrier_hz=1500;
    bool active=false,transmitting=false;
};
Waterfall::Waterfall():frame_(std::make_shared<Frame>()) {}
void Waterfall::overlay(double carrier_hz,std::vector<Annotation> messages) {
    // Bound retained display data even if a producer presents a large batch.
    if(messages.size()>annotation_capacity)messages.resize(annotation_capacity);
    std::size_t remaining=text_budget;
    for(auto& message:messages) {
        const auto limit=std::min(message_limit,remaining);
        if(message.text.size()>limit)message.text.resize(limit);
        remaining-=message.text.size();
        if(message.key.size()>256)message.key.resize(256);
    }
    if(!std::isfinite(carrier_hz))carrier_hz=1500;
    carrier_hz=std::clamp(carrier_hz,0.,4000.);
    const auto same=[](const Annotation& a,const Annotation& b) {
        return a.config.mode==b.config.mode&&a.config.carrier_hz==b.config.carrier_hz&&
            a.config.squelch==b.config.squelch&&a.config.historical_search==b.config.historical_search&&
            a.text==b.text&&a.key==b.key&&a.serial==b.serial&&a.visible==b.visible&&a.updates==b.updates&&
            a.observation==b.observation&&a.received_at==b.received_at;
    };
    if(carrier_hz==frame_->carrier_hz&&messages.size()==frame_->messages.size()&&
       std::equal(messages.begin(),messages.end(),frame_->messages.begin(),same))return;
    auto next=std::make_shared<Frame>(*frame_);
    next->anchors.clear();
    std::vector<bool> used(frame_->messages.size());
    std::unordered_map<std::uint64_t,std::size_t> prior;
    for(std::size_t i=0;i<frame_->messages.size();++i)
        if(frame_->messages[i].serial)prior.emplace(frame_->messages[i].serial,i);
    for(const auto& message:messages) {
        const auto row=frame_->current_row;
        auto& anchors=next->anchors.emplace_back();
        const auto end=int(message.text.size());
        // Hiding, blocking or downgrading a label must not make an old
        // observation appear live again when its visibility changes.
        const auto retain=[&](std::size_t i) {
            const auto& previous=frame_->messages[i];
            if(message.updates==previous.updates||message.text.starts_with(previous.text)) {
                anchors=frame_->anchors[i];
                if(end>int(previous.text.size())&&row!=anchors.back().row) {
                    // Decoder batches have no individual sample timestamps.
                    // Stamp only the added bytes at their first display row.
                    std::erase_if(anchors,[&](const Segment& s){return row-s.row>=retained_rows;});
                    anchors.push_back({row,int(previous.text.size()),end});
                } else {
                    while(anchors.size()>1&&anchors.back().first>=end)anchors.pop_back();
                    anchors.back().end=end;
                }
            }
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
        if(anchors.empty()) {
            auto arrival=row;
            if(message.received_at) {
                // Signature verification cannot change the age of a packet
                // or promote a conflicting, unverified preview to trusted.
                const auto after=std::ranges::upper_bound(frame_->rows,*message.received_at,{},&Frame::Row::observed);
                arrival-=static_cast<std::uint64_t>(frame_->rows.end()-after);
            }
            anchors.push_back({arrival,0,end});
        }
    }
    next->carrier_hz=carrier_hz;next->messages=std::move(messages);
    next->arrange();
    if(next->offset) {
        next->offset=std::min(next->offset,next->maximum());
        if(!next->offset)next->arrange();
    }
    frame_=std::move(next);++revision_;
}
std::optional<Annotation> Waterfall::hit(unsigned x,unsigned y,unsigned width,unsigned height) const {
    if(x>=width||y>=height||width>16384||height>16384)return {};
    for(const auto& label:label_layout(frame_->messages,frame_->anchors,frame_->current_row,frame_->offset,width,height))
        if(int(x)>=label.x&&int(x)<label.x+strip_width&&int(y)>=label.y&&int(y)<label.y+label.h)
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
        next->rows.push_back({now,bins});++next->current_row;audio_revision_=audio_revision;have_audio_revision_=true;last_update_=now;
        // A historical view remains on the same samples as live audio arrives.
        // Once the oldest retained page expires, keep the nearest available page.
        if(next->offset)next->offset=std::min(next->offset+1,next->maximum());
    }
    frame_=std::move(next);++revision_;return true;
}
std::size_t Waterfall::history_size() const {return frame_->rows.size();}
bool Waterfall::scroll(int pages) {
    const int limit=(maximum()+page_rows-1)/page_rows;
    const int delta=std::clamp(pages,-limit,limit)*page_rows;
    return seek(position()-delta);
}
int Waterfall::maximum() const {return frame_->maximum();}
int Waterfall::position() const {return maximum()-frame_->offset;}
bool Waterfall::seek(int position) {
    const int limit=maximum(),next=limit-std::clamp(position,0,limit);
    if(next==frame_->offset)return false;
    auto updated=std::make_shared<Frame>(*frame_);
    if(!frame_->offset&&next) {
        for(auto& line:updated->anchors)for(auto& segment:line)segment.inspected_end=segment.end;
    }
    updated->offset=next;
    if(!next)updated->arrange();
    frame_=std::move(updated);++revision_;return true;
}
bool Waterfall::live() {return seek(maximum());}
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
bool Waterfall::can_scroll_back() const {return position()>0;}
std::string Waterfall::caption() const {
    if(frame_->offset&&frame_->offset>=int(frame_->rows.size()))return "Message continuation · no older audio";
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
        const auto labels=label_layout(frame->messages,frame->anchors,frame->current_row,frame->offset,r.width,r.height);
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
                    const auto& bins=frame->rows[frame->rows.size()-1-age].bins;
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
                if(int(y)<label.y||int(y)>=label.y+label.h)continue;
                const auto& annotation=frame->messages[label.annotation];
                const bool authenticated=!annotation.key.empty();
                const auto text=authenticated?theme::auth_text:theme::unsigned_text;
                for(int x=label.x;x<label.x+strip_width;++x) {
                    const int dx=x-label.x,dy=int(y)-label.y;
                    if(label.overflow&&dy==label.h-2&&(dx==5||dx==10||dx==15)) {
                        ink(x,text,255);
                    } else if(authenticated&&(dx==0||dy==0||dx+1==strip_width||dy+1==label.h)) {
                        ink(x,theme::auth_outline,255);
                    } else {
                        unsigned coverage=0;
                        if(dx>=padding&&dx<padding+glyph_h&&dy>=padding&&dy<label.h-padding) {
                            const int offset=dy-padding;
                            const auto ch=annotation.text[label.newest-offset/glyph_w];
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
