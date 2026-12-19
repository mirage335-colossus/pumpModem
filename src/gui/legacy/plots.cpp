#include "plots.hpp"
#include "../theme.hpp"
#include "../framebuffer_font.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <map>
#include <numbers>
#include <ranges>
#include <unordered_map>
namespace datapump::gui::legacy_ui {
namespace {
// A run keeps the row on which its last byte was decoded. Letters sharing
// an anchor read from bottom to top, in the direction of older to newer PCM.
constexpr int glyph_w=8,glyph_h=18,padding=2,marker_height=9;
constexpr int strip_width=glyph_h+2*padding;
constexpr int page_rows=Waterfall::history_capacity;
constexpr std::uint64_t row_samples=legacy::sample_rate/10;
struct Segment {
    std::uint64_t row;
    int first,end;
    int inspected_end=0;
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
    // Never wrap against the bottom of the *current viewport*. That moves
    // every subsequent character sideways on a one-row scroll. Build short
    // runs in reception order, on the retained audio timeline, then clip.
    struct Run {
        std::size_t annotation;
        int age,oldest,top,first,end,lane=0;
        std::size_t last=std::string::npos;
    };
    std::vector<Run> runs;
    const int capacity=(usable-2*padding)/glyph_w;
    const int burst=std::min(capacity,2*std::clamp(usable/96,2,4));
    for(std::size_t i=0;i<messages.size();++i) {
        const auto& message=messages[i];
        if(!message.visible||message.text.empty()||!(message.config.carrier_hz>=0&&message.config.carrier_hz<=4000))continue;
        // Keep the beginning of an active stream in the layout even as it
        // ages out of the audio ring. Dropping one character at a time here
        // would regroup every still-visible burst on multi-minute messages.
        if(anchors[i].empty()||current_row-anchors[i].back().row>=Waterfall::retained_rows)continue;
        for(const auto& segment:anchors[i]) {
            const auto age=current_row-segment.row;
            const int end=segment.visible_end(offset);
            if(end<=segment.first||age>Waterfall::message_limit+Waterfall::retained_rows)continue;
            // A genuine pause survives even if followed by a dense burst.
            // Bound each burst so a stream cannot push its oldest letter
            // indefinitely away from the signal that produced it.
            if(!runs.empty()) {
                auto& prior=runs.back();
                const int advance=(end-segment.first)*glyph_w*page_rows;
                const int top=std::max(int(age)*usable,prior.top-advance);
                // A slightly slower stream can leave a small gap between
                // glyphs. Allow one cell of slack for a live PSK/Olivia run,
                // without ever dragging the preceding letters upward.
                const int slack=message.key.empty()&&legacy::carries_signed_text(message.config.mode)?glyph_w*page_rows:0;
                if(prior.annotation==i&&prior.end==segment.first&&end-prior.first<=burst&&
                   top-int(age)*usable<=slack&&(prior.age-int(age))*usable<=advance+slack/2) {
                    prior.end=end;prior.age=int(age);prior.top=top;continue;
                }
            }
            runs.push_back({i,int(age),int(age),int(age)*usable,segment.first,end});
        }
    }
    // Reserve one strip per run before filling spare space with long
    // batches. Give the separate, verified copy first use of its carrier.
    // This order is independent of how far the user has scrolled.
    std::ranges::stable_sort(runs,[&](const Run& a,const Run& b) {
        const auto& lhs=messages[a.annotation];
        const auto& rhs=messages[b.annotation];
        if(lhs.key.empty()!=rhs.key.empty())return rhs.key.empty();
        if(a.oldest!=b.oldest)return a.oldest>b.oldest;
        return lhs.serial>rhs.serial;
    });
    // Index occupied time intervals by horizontal position. Work in
    // 1/96 pixels so rounding a one-row move never changes a collision.
    std::vector<std::map<int,int>> occupied(width);
    const auto reserve=[&](int x,int top,int bottom,int room) {
        for(int j=std::max(0,x-strip_width);j<std::min(width,x+strip_width+1);++j) {
            const auto& slots=occupied[j];
            const auto after=slots.lower_bound(room);
            if(after!=slots.begin()&&std::prev(after)->second>top)return false;
        }
        occupied[x].emplace(top,bottom);
        return true;
    };
    for(bool continuation:{false,true})for(auto& run:runs) {
        if(run.end<=run.first)continue;
        const auto& message=messages[run.annotation];
        const int x=std::clamp(int(frequency_x(message.config.carrier_hz,width))-strip_width/2,0,width-strip_width);
        const int top=run.top;
        const int scaled=top-offset*usable;
        const int y=marker_height+(scaled>=0?scaled:scaled-page_rows+1)/page_rows;
        constexpr int pitch=strip_width+2;
        int target=x;
        const auto mode=message.config.mode;
        const bool stream=message.key.empty()&&!message.received_at&&!message.observation&&
            legacy::carries_signed_text(mode)&&run.end-run.first<=burst;
        if(stream) {
            // Walk consecutive short strips left to right around the
            // carrier. Size the group from the modulation as a hint only.
            // Varicode length varies, and Olivia delivers several characters
            // per Walsh block. Placement in time always uses observed PCM.
            const auto tones=legacy::mfsk_tones(mode);
            const auto rate=tones?std::log2(tones)*legacy::mfsk_bandwidth(mode)/(64*tones):legacy::psk_baud(mode)/8;
            const int left=x/pitch,right=(width-strip_width-x)/pitch;
            const int columns=std::min(left+1+right,1+int(std::ceil(
                rate*page_rows*row_samples*(burst*glyph_w+2*padding)/(legacy::sample_rate*double(usable)*burst))));
            const int center=std::clamp(columns/2,std::max(0,columns-1-right),left);
            target+=((run.first/burst+center)%columns-center)*pitch;
        }
        const int direction=target<(width-strip_width)/2?1:-1;
        // Alternate between the closest free strips on either side. The
        // carrier stays the tuning target, whatever the screen column.
        while(run.end>run.first&&run.lane<=2*width/pitch+2) {
            const int index=run.lane++;
            const int column=target+(index%2?1:-1)*direction*((index+1)/2)*pitch;
            if(column<0||column+strip_width>width)continue;
            const int count=std::min(run.end-run.first,capacity);
            const int h=count*glyph_w+2*padding;
            // Allow room for the remaining letters when choosing a lane.
            // Appending a pair must never bounce its prefix across the band.
            const int bottom=stream?run.oldest*usable+(burst*glyph_w+2*padding)*page_rows:top+h*page_rows;
            if(!reserve(column,top,top+h*page_rows,bottom))continue;
            if(run.age<int(Waterfall::retained_rows)&&y<height&&y+h>marker_height) {
                run.last=labels.size();
                labels.push_back({column,y,h,run.annotation,run.end-1});
            }
            run.end-=count;
            if(!continuation)break;
        }
        if(continuation&&run.end>run.first&&run.last!=std::string::npos)labels[run.last].overflow=true;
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
    struct Row {
        Clock::time_point observed;
        AudioSegment segment;
        std::uint64_t sample_end;
        std::array<float,256> bins;
    };
    // A scroll or text update only needs new coordinates. Share immutable
    // spectra with the already presented revisions and detached monitor.
    std::deque<std::shared_ptr<const Row>> rows;
    AudioSegment last_segment;
    std::uint64_t last_sample=0;
    std::vector<Annotation> messages;
    Anchors anchors;
    std::uint64_t current_row=0;
    int offset=0;
    int maximum() const {return std::max(0,int(rows.size())-page_rows);}
    std::uint64_t arrival(const Annotation::Arrival& stamp) const {
        if(!stamp.sample_end)return current_row;
        // Use the first spectrum window ending at or after this batch.
        // A decoder can briefly lead the display by part of a window.
        auto nearest=current_row;
        for(std::size_t n=0;n<rows.size();++n) {
            const auto& row=*rows[rows.size()-1-n];
            if(row.segment!=stamp.segment||!row.sample_end)break;
            if(row.sample_end<stamp.sample_end)break;
            nearest=current_row-n;
        }
        return nearest;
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
    for(auto& message:messages) {
        auto& anchors=next->anchors.emplace_back();
        const int end=int(message.text.size());
        int start=0;
        const auto retain=[&](std::size_t i) {
            const auto& previous=frame_->messages[i];
            if(message.updates==previous.updates||message.text.starts_with(previous.text)) {
                anchors=frame_->anchors[i];
                while(anchors.size()>1&&anchors.back().first>=end)anchors.pop_back();
                anchors.back().end=std::min(anchors.back().end,end);
                start=anchors.back().end;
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
        const auto append=[&](std::uint64_t row,int through) {
            if(through<=start&&!anchors.empty())return;
            if(!anchors.empty()&&anchors.back().row>=row)anchors.back().end=through;
            else anchors.push_back({row,start,through});
            start=through;
        };
        for(const auto& stamp:message.arrivals) {
            const int through=int(std::min(stamp.end,message.text.size()));
            if(through>start)append(frame_->arrival(stamp),through);
        }
        message.arrivals.clear();
        if(start<end||anchors.empty()) {
            auto arrival=frame_->current_row;
            if(message.received_at) {
                // Signature verification cannot change the age of a packet
                // or promote a conflicting, unverified preview to trusted.
                const auto after=std::ranges::upper_bound(frame_->rows,*message.received_at,{},&Frame::Row::observed);
                arrival-=static_cast<std::uint64_t>(frame_->rows.end()-after);
            }
            append(arrival,end);
        }
    }
    next->carrier_hz=carrier_hz;next->messages=std::move(messages);
    frame_=std::move(next);++revision_;
}
std::vector<Annotation> Waterfall::retained_labels() const {
    std::vector<Annotation> result;
    for(std::size_t i=0;i<frame_->messages.size();++i) {
        const auto& message=frame_->messages[i];
        for(const auto& segment:std::views::reverse(frame_->anchors[i])) {
            const int end=segment.visible_end(frame_->offset);
            if(end<=segment.first||!displayable(message,frame_->current_row-segment.row))continue;
            result.push_back(message);
            result.back().text.resize(end);
            break;
        }
    }
    return result;
}
std::optional<Annotation> Waterfall::hit(unsigned x,unsigned y,unsigned width,unsigned height) const {
    if(x>=width||y<marker_height||y>=height||width>16384||height>16384)return {};
    for(const auto& label:label_layout(frame_->messages,frame_->anchors,frame_->current_row,frame_->offset,width,height))
        if(int(x)>=label.x&&int(x)<label.x+strip_width&&int(y)>=label.y&&int(y)<label.y+label.h)
            return frame_->messages[label.annotation];
    return {};
}
bool Waterfall::update(std::span<const float> samples,std::uint64_t audio_revision,bool active,bool transmitting,
                       Clock::time_point now,AudioSegment segment,std::uint64_t sample_end) {
    const bool timed=sample_end>=samples.size()&&sample_end!=0;
    const bool state_new=active!=frame_->active||transmitting!=frame_->transmitting;
    bool audio_new=(!have_audio_revision_||audio_revision!=audio_revision_||state_new)&&samples.size()>=512;
    std::uint64_t first=0;
    if(timed) {
        // Display consecutive 100 ms intervals even when several are ready
        // at a single poll. Never synthesize a spectrum for missing PCM.
        const auto earliest=sample_end-samples.size()+512;
        first=((earliest+row_samples-1)/row_samples)*row_samples;
        if(frame_->last_segment==segment&&frame_->last_sample)
            first=std::max(first,frame_->last_sample+row_samples);
        audio_new=samples.size()>=512&&first<=sample_end;
    } else if(have_audio_revision_&&!state_new&&now-last_update_<std::chrono::milliseconds(100))audio_new=false;
    if(!audio_new&&!state_new)return false;
    auto next=std::make_shared<Frame>(*frame_);next->active=active;next->transmitting=transmitting;
    if(audio_new) {
        const auto insert=[&](std::span<const float> block,std::uint64_t end) {
            std::array<std::complex<double>,512> fft{};
            for(std::size_t i=0;i<512;++i) {
                unsigned reversed=0;for(unsigned bit=0;bit<9;++bit)reversed=(reversed<<1)|((i>>bit)&1);
                fft[reversed]=(std::isfinite(block[i])?block[i]:0.)*(.5-.5*std::cos(2*std::numbers::pi*i/511));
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
            next->rows.push_back(std::make_shared<const Frame::Row>(Frame::Row{now,segment,end,bins}));
            next->last_segment=segment;next->last_sample=end;
            ++next->current_row;
            if(next->offset)next->offset=std::min(next->offset+1,next->maximum());
        };
        if(timed) {
            for(auto end=first;end<=sample_end;end+=row_samples)
                insert(samples.subspan(samples.size()-(sample_end-end)-512,512),end);
        } else insert(samples.last(512),0);
        audio_revision_=audio_revision;have_audio_revision_=true;last_update_=now;
    }
    frame_=std::move(next);++revision_;return true;
}
std::size_t Waterfall::history_size() const {return frame_->rows.size();}
bool Waterfall::scroll(int pages) {
    return scroll_rows(std::clamp(pages,-int(scrollback_pages),int(scrollback_pages))*page_rows);
}
bool Waterfall::scroll_rows(int rows) {
    return seek(position()+std::clamp(rows,-maximum(),maximum()));
}
int Waterfall::maximum() const {return drag_?drag_->maximum:frame_->maximum();}
int Waterfall::position() const {return drag_?drag_->position:frame_->offset;}
bool Waterfall::seek(int position,bool dragging) {
    const bool transition=dragging!=drag_.has_value();
    if(dragging&&!drag_)drag_=Drag{frame_->current_row,frame_->maximum(),frame_->offset};
    int next=std::clamp(position,0,maximum());
    if(drag_) {
        // Keep the thumb and pointer in the scale at mouse-down. Convert
        // that gesture's target to the same retained audio on every move,
        // including release. Zero always requests Live.
        drag_->position=next;
        if(next)next+=int(std::min<std::uint64_t>(frame_->current_row-drag_->row,retained_rows));
        next=std::min(next,frame_->maximum());
        if(!dragging)drag_.reset();
    }
    if(next==frame_->offset)return transition||dragging;
    auto updated=std::make_shared<Frame>(*frame_);
    if(!frame_->offset&&next) {
        for(auto& line:updated->anchors)for(auto& segment:line)segment.inspected_end=segment.end;
    }
    updated->offset=next;
    frame_=std::move(updated);++revision_;return true;
}
bool Waterfall::live() {return seek(0);}
void Waterfall::clear() {
    auto next=std::make_shared<Frame>();
    next->carrier_hz=frame_->carrier_hz;
    next->active=frame_->active;
    next->transmitting=frame_->transmitting;
    // The PCM snapshot overlaps prior polls. Do not repaint pre-clear
    // spectrum windows when capture next supplies the same sample tail.
    next->last_segment=frame_->last_segment;next->last_sample=frame_->last_sample;
    frame_=std::move(next);
    drag_.reset();
    have_audio_revision_=false;
    last_update_={};
    ++revision_;
}
std::size_t Waterfall::pages_back() const {return (frame_->offset+history_capacity-1)/history_capacity;}
bool Waterfall::can_scroll_back() const {return position()<maximum();}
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
                const auto x=r.damage.x+i,age=static_cast<unsigned>(frame->offset+(y<=marker_height?0:(y-marker_height)*history_capacity/(r.height-marker_height)));
                unsigned char level=theme::background;
                if(age<frame->rows.size()) {
                    const auto& bins=frame->rows[frame->rows.size()-1-age]->bins;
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
                if(y<marker_height||int(y)<label.y||int(y)>=label.y+label.h)continue;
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
