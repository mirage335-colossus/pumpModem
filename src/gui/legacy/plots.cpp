#include "plots.hpp"
#include "../theme.hpp"
#include "../waterfall_break.hpp"
#include "../framebuffer_font.hpp"
#include "datapump/legacy/sos.hpp"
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
constexpr std::uint64_t row_samples=Waterfall::row_samples;
int visible_rows(unsigned height,int row_pixels) {
    if(!height)return Waterfall::history_capacity;
    return std::clamp((int(height)-marker_height)/row_pixels,1,int(Waterfall::retained_rows));
}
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
    int newest,count;
    bool confirmation=false;
    bool cap_top=true,cap_bottom=true;
};
// The raw observation remains in the reader. Only its position is
// reused on the plot, and all glyphs and hits come from the signed copy.
struct Placement {
    std::size_t content;
    int shift=0;
    int skip=0;
    bool confirmation=false;
    std::string badge{};
};
unsigned frequency_x(double hz,unsigned width) {
    if(width<2||!std::isfinite(hz))return 0;
    return static_cast<unsigned>(std::lround(std::clamp(hz,0.,4000.)*(width-1)/4000.));
}
bool retained(const Annotation& message,std::uint64_t age) {
    return !message.text.empty()&&age<Waterfall::retained_rows&&
        message.config.carrier_hz>=0&&message.config.carrier_hz<=4000;
}
bool displayable(const Annotation& message,std::uint64_t age) {
    return message.visible&&retained(message,age);
}
// With a 32 ms spectrum hop, four pixels per row are exactly eight
// pixels per Olivia-4/2k character. PSK varicode lengths vary. Use a
// steady scale for the profile, never a new scale for each text batch.
int text_speed(legacy::Mode mode) {
    if(mode==legacy::Mode::olivia4_2000||legacy::psk_baud(mode)==125)return 4;
    if(legacy::psk_baud(mode)==62.5)return 2;
    return 1;
}
struct Track {
    std::size_t annotation;
    int top,bottom;
    std::vector<Label> parts;
};
// Keep the whole line in one column. Compute vertical coordinates in
// retained audio before clipping, so seeking never changes the layout.
std::vector<Track> arrange(const std::vector<Annotation>& messages,const Anchors& anchors,
                           const std::vector<Placement>& placement,std::uint64_t current_row,
                           int offset,int row_pixels) {
    std::vector<Track> tracks;
    if(std::ranges::none_of(messages,&Annotation::visible))return tracks;

    for(std::size_t i=0;i<messages.size();++i) {
        const auto& use=placement[i];
        const auto& message=messages[use.content];
        if(use.confirmation||anchors[i].empty()||!retained(message,current_row-anchors[i].back().row))continue;
        Track track{i,0,0,{}};
        if(message.sos_snr_db) {
            // Keep the prosign together at its last mark even for very
            // slow keying. The other timestamps delimit the replay. Put
            // the badge on the older side so it is visible immediately,
            // including when the last mark ends at the capture head.
            const auto& last=anchors[i].back();
            if(!last.visible_end(offset))continue;
            track.top=int(current_row-last.row)*row_pixels;
            const int count=int(message.text.size()),digits=int(use.badge.size());
            const int body=count*glyph_w+2*padding,badge=digits*glyph_w+2*padding;
            track.parts.push_back({0,track.top,body,i,count-1,count});
            track.parts.push_back({0,track.top+body,badge,i,digits-1,digits,true});
            track.bottom=track.top+body+badge;
            tracks.push_back(std::move(track));
            continue;
        }
        // Slower signals on a shared, faster time scale have real gaps.
        int slack=row_pixels>1&&row_pixels==text_speed(message.config.mode)?glyph_w:0;
        for(const auto& segment:std::views::reverse(anchors[i])) {
            const int end=segment.visible_end(offset);
            const int first=std::max(segment.first,use.skip);
            if(end<=first)continue;
            const auto age=current_row-segment.row;
            if(age>=Waterfall::retained_rows)break;
            const int count=end-first;
            int top=int(age)*row_pixels;
            bool joined=false;
            if(!track.parts.empty()) {
                auto& newer=track.parts.back();
                int next=newer.y+newer.h-2*padding;
                // A callback can straddle a spectrum hop. Also, the last
                // Olivia block can contain a letter and a line break.
                // Allow at most one character of timing slack in total
                // to close these false spaces without stretching a line.
                if(track.parts.size()==1&&top>next&&top-next<=slack) {
                    slack-=top-next;newer.y+=top-next;track.top=newer.y;next=top;
                }
                // Pack decoder bursts without overprinting. Small variations
                // in callback timing should not split a word into boxes.
                if(top<=next) {
                    newer.h+=count*glyph_w;newer.count+=count;
                    track.bottom=newer.y+newer.h;
                    continue;
                }
                // Leave a real pause in place. Bridge short inter-character
                // gaps on the same black backing instead of using a new lane.
                if(top<=next+glyph_w*2) {
                    top=std::max(top,newer.y+newer.h);
                    newer.h=top-newer.y;
                    newer.cap_bottom=false;
                    joined=true;
                }
            } else track.top=top;
            const int h=count*glyph_w+2*padding;
            track.parts.push_back({0,top,h,use.content,end-1+use.shift,count});
            track.parts.back().cap_top=!joined;
            track.bottom=top+h;
        }
        if(!track.parts.empty())tracks.push_back(std::move(track));
    }
    std::ranges::stable_sort(tracks,[&](const Track& a,const Track& b) {
        const auto& lhs=messages[a.annotation];
        const auto& rhs=messages[b.annotation];
        if(lhs.sos_snr_db.has_value()!=rhs.sos_snr_db.has_value())return lhs.sos_snr_db.has_value();
        if(lhs.key.empty()!=rhs.key.empty())return rhs.key.empty();
        return lhs.serial<rhs.serial;
    });
    // Neighbouring lines of the same stream can share a decoder block.
    // Fit a short overlap at the line break vertically. Otherwise a few
    // pixels of box padding on a previous, now off-screen line would
    // push every subsequent letter away from the carrier.
    std::map<std::pair<legacy::Mode,double>,const Track*> following;
    for(auto& track:std::views::reverse(tracks)) {
        const auto& message=messages[track.annotation];
        if(!message.serial||message.observation||message.sos_snr_db||!message.key.empty())continue;
        auto& newer=following[{message.config.mode,message.config.carrier_hz}];
        if(newer&&track.top>newer->top) {
            const int overlap=newer->bottom-track.top;
            if(overlap>0&&overlap<=2*glyph_w+2*padding) {
                for(auto& part:track.parts)part.y+=overlap;
                track.top+=overlap;track.bottom+=overlap;
            }
        }
        newer=&track;
    }
    // Filtering the wire must not move the words at its line break.
    // Hidden lines participate in timing only, never in hits or lane use.
    std::erase_if(tracks,[&](const Track& track) {
        return !messages[placement[track.annotation].content].visible;
    });
    return tracks;
}
std::vector<Label> label_layout(const std::vector<Annotation>& messages,const Anchors& anchors,
                               const std::vector<Placement>& placement,std::uint64_t current_row,
                               int offset,int width,int height,int row_pixels) {
    std::vector<Label> labels;
    if(width<strip_width||height-marker_height<glyph_w+2*padding)return labels;
    auto tracks=arrange(messages,anchors,placement,current_row,offset,row_pixels);
    // Acquisition can deliver the banner and the first words at the
    // same sample. Give the words the carrier even before verification.
    // Keep the banner readable beside them if the two overlap.
    std::ranges::stable_partition(tracks,[&](const Track& track) {
        const auto& raw=messages[track.annotation];
        return !raw.key.empty()||raw.text!="-signed- SQIsign";
    });
    std::vector<std::map<int,int>> occupied(width);
    const auto reserve=[&](int x,int top,int bottom) {
        for(int j=std::max(0,x-strip_width);j<std::min(width,x+strip_width+1);++j) {
            const auto& slots=occupied[j];
            const auto after=slots.lower_bound(bottom);
            if(after!=slots.begin()&&std::prev(after)->second>top)return false;
        }
        occupied[x].emplace(top,bottom);
        return true;
    };
    constexpr int pitch=strip_width+2;
    const int origin=marker_height-offset*row_pixels;
    const int oldest=std::max(height-marker_height,int(std::min<std::uint64_t>(current_row,Waterfall::retained_rows))*row_pixels);
    for(auto& track:tracks) {
        const auto& message=messages[track.annotation];
        // At the very start of the recording there may never be enough
        // older rows for a badge. Keep the mark inside its label and
        // put the badge on the newer side instead. Decide before viewport
        // clipping, independent of where the operator has scrolled.
        if(message.sos_snr_db&&track.bottom>oldest&&track.bottom-track.top<=oldest&&track.top>=track.parts[1].h) {
            auto& body=track.parts[0];
            auto& badge=track.parts[1];
            body.y=std::min(track.top,oldest-body.h);
            badge.y=body.y-badge.h;
            track.top=badge.y;track.bottom=body.y+body.h;
        }
        const int x=std::clamp(int(frequency_x(message.config.carrier_hz,width))-strip_width/2,0,width-strip_width);
        const int direction=x<(width-strip_width)/2?1:-1;
        for(int lane=0;lane<=2*width/pitch+2;++lane) {
            const int column=x+(lane%2?1:-1)*direction*((lane+1)/2)*pitch;
            if(column<0||column+strip_width>width||!reserve(column,track.top,track.bottom))continue;
            for(auto part:track.parts) {
                part.x=column;part.y+=origin;
                if(part.y>=height||part.y+part.h<=marker_height)continue;
                labels.push_back(part);
            }
            break;
        }
    }
    // A small check at the packet boundary identifies the signer on
    // hover and selects this message for replay when pressed.
    // It takes no space from the signature or the original text. Place it
    // in the clear space above the wire, or beside it on a busy channel.
    for(std::size_t i=0;i<messages.size();++i) {
        if(!placement[i].confirmation||anchors[i].empty())continue;
        const auto& end=anchors[i].back();
        const auto age=current_row-end.row;
        if(!end.visible_end(offset)||!displayable(messages[i],age))continue;
        const int x=std::clamp(int(frequency_x(messages[i].config.carrier_hz,width))-strip_width/2,0,width-strip_width);
        const int top=int(age)*row_pixels-strip_width;
        if(top+origin>=height||top+origin+strip_width<=marker_height)continue;
        for(int at:{x,x+pitch,x-pitch}) {
            if(at<0||at+strip_width>width||!reserve(at,top,top+strip_width))continue;
            labels.push_back({at,top+origin,strip_width,i,0,0,true});
            break;
        }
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
        unsigned break_height=0;
        std::array<float,256> bins;
    };
    // A scroll or text update only needs new coordinates. Share immutable
    // spectra with the already presented revisions and detached monitor.
    std::deque<std::shared_ptr<const Row>> rows;
    AudioSegment last_segment;
    std::uint64_t last_sample=0;
    WaterfallBreak interruption;
    std::vector<Annotation> messages;
    Anchors anchors;
    std::vector<Placement> placement;
    void bind_verified(const Frame& previous,const std::unordered_map<std::uint64_t,std::size_t>& prior) {
        placement.clear();
        std::unordered_map<std::uint64_t,std::size_t> index;
        for(std::size_t i=0;i<messages.size();++i) {
            placement.push_back({i});
            if(messages[i].sos_snr_db)placement.back().badge=legacy::sos_snr_label(*messages[i].sos_snr_db);
            if(messages[i].serial)index.emplace(messages[i].serial,i);
        }
        for(std::size_t i=0;i<messages.size();++i) {
            const auto& body=messages[i];
            if(body.key.empty()||body.timing_sources.empty())continue;
            // Recheck that the referenced raw labels still exist and
            // have not grown or changed since packet assembly. Never
            // associate by searching the band for similar-looking text.
            const auto available=[&](const Annotation::TimingSource& part) {
                if(!part.serial||part.first>=part.end||part.end>body.text.size()||part.skip>1)return false;
                const auto found=index.find(part.serial);
                if(found==index.end())return false;
                const auto j=found->second;
                const auto& raw=messages[j];
                return raw.key.empty()&&!raw.observation&&!raw.sos_snr_db&&raw.config.mode==body.config.mode&&
                    placement[j].content==j&&!anchors[j].empty()&&
                    raw.text.size()==part.end-part.first+part.skip&&
                    body.text.compare(part.first,part.end-part.first,raw.text,part.skip)==0;
            };
            if(!std::ranges::all_of(body.timing_sources,available)) {
                // Once the original words leave the bounded label cache,
                // do not resurrect them at a different time. Their signed
                // copy still belongs in the reader and chat.
                const auto was=prior.find(body.serial);
                if(was!=prior.end()&&previous.placement[was->second].confirmation&&
                   std::ranges::any_of(body.timing_sources,[&](const auto& part){return !index.contains(part.serial);}))
                    placement[i].confirmation=true;
                continue;
            }
            // When the preview had already expired at completion there
            // are no original coordinates to inspect. Use the known
            // completion instead, without inventing earlier spectrum.
            const auto last=index.at(body.timing_sources.back().serial);
            if(anchors[i].back().row>=anchors[last].back().row+Waterfall::retained_rows)continue;
            for(const auto& part:body.timing_sources)
                placement[index.at(part.serial)]={i,int(part.first)-int(part.skip),int(part.skip)};
            placement[i].confirmation=true;
        }
    }
    std::uint64_t current_row=0;
    int offset=0,page_rows=history_capacity,row_pixels=1;
    // A message can begin less than a screen after capture starts. Let
    // replay show that partial page, even if the window then grows taller.
    // Keep the same boundary for manual inspection until returning live.
    int oldest_page_rows=retained_rows;
    int maximum() const {return std::max(0,int(rows.size())-std::min(page_rows,oldest_page_rows));}
    struct Span {std::size_t content;int top,bottom;};
    std::optional<Span> verified_span(std::uint64_t serial=0) const {
        std::optional<Span> span;
        // Include all lines of one message, even when the current history
        // snapshot predates verification. Use the same bounds as painting.
        for(const auto& track:arrange(messages,anchors,placement,current_row,0,row_pixels)) {
            const auto i=placement[track.annotation].content;
            const auto& body=messages[i];
            if(body.key.empty()||(serial&&body.serial!=serial))continue;
            if(!span||body.serial>messages[span->content].serial)
                span=Span{i,track.top,track.bottom};
            else if(i==span->content) {
                span->top=std::min(span->top,track.top);
                span->bottom=std::max(span->bottom,track.bottom);
            }
        }
        return span;
    }
    void admit_labels() {
        for(auto& line:anchors)for(auto& segment:line)segment.inspected_end=segment.end;
    }
    std::uint64_t arrival(const Annotation::Arrival& stamp,bool historical) const {
        if(!stamp.sample_end)return current_row;
        // Use the first spectrum window ending at or after this batch.
        // A decoder can briefly lead the display by part of a window.
        auto nearest=current_row;
        bool found=!historical;
        for(std::size_t n=0;n<rows.size();++n) {
            const auto& row=*rows[rows.size()-1-n];
            // A history search can finish after a change of audio source.
            // Search only the newest contiguous run of its own segment.
            if(!found) {
                if(row.segment!=stamp.segment||!row.sample_end)continue;
                nearest=current_row-n;
                found=true;
            }
            if(row.segment!=stamp.segment||!row.sample_end)break;
            if(row.sample_end<stamp.sample_end)break;
            nearest=current_row-n;
        }
        // If no part of that capture remains, assign an already-expired
        // age (row differences are unsigned), never a different source.
        return found?nearest:current_row-retained_rows;
    }
    double carrier_hz=1500;
    bool active=false,transmitting=false;
};
Waterfall::Waterfall():frame_(std::make_shared<Frame>()) {}
bool Waterfall::reached(const Annotation::Arrival& mark) const {
    // The final partial FFT hop may never produce a later row.
    return !frame_->rows.empty()&&frame_->last_segment==mark.segment&&
           mark.sample_end<frame_->last_sample+row_samples;
}
std::uint64_t Waterfall::overlay(double carrier_hz,std::vector<Annotation> messages,legacy::Mode mode) {
    // Bound retained display data even if a producer presents a large batch.
    if(messages.size()>annotation_capacity)messages.resize(annotation_capacity);
    std::size_t remaining=text_budget;
    for(auto& message:messages) {
        const auto limit=std::min(message_limit,remaining);
        if(message.text.size()>limit)message.text.resize(limit);
        remaining-=message.text.size();
        if(message.sos_snr_db) {
            message.key.clear();
            message.timing_sources.clear();
        } else if(message.key.size()>256)message.key.resize(256);
    }
    if(!std::isfinite(carrier_hz))carrier_hz=1500;
    carrier_hz=std::clamp(carrier_hz,0.,4000.);
    const auto same=[](const Annotation& a,const Annotation& b) {
        return a.config.mode==b.config.mode&&a.config.carrier_hz==b.config.carrier_hz&&
            a.config.squelch==b.config.squelch&&a.config.historical_search==b.config.historical_search&&
            a.text==b.text&&a.key==b.key&&a.serial==b.serial&&a.visible==b.visible&&a.updates==b.updates&&
            a.observation==b.observation&&a.received_at==b.received_at&&a.timing_sources==b.timing_sources&&
            a.sos_snr_db==b.sos_snr_db;
    };
    // Keep a constant time scale during inspection and through pauses.
    // A newly discovered faster signal can raise it once, never per byte.
    int speed=frame_->row_pixels;
    if(!frame_->offset&&!drag_) {
        speed=std::max(speed,text_speed(mode));
        for(const auto& message:messages)
            if(message.visible&&!message.observation)speed=std::max(speed,text_speed(message.config.mode));
    }
    if(speed==frame_->row_pixels&&carrier_hz==frame_->carrier_hz&&messages.size()==frame_->messages.size()&&
       std::equal(messages.begin(),messages.end(),frame_->messages.begin(),same))return 0;
    auto next=std::make_shared<Frame>(*frame_);
    next->row_pixels=speed;next->page_rows=visible_rows(viewport_height_,speed);
    next->anchors.clear();
    std::vector<bool> used(frame_->messages.size());
    std::unordered_map<std::uint64_t,std::size_t> prior;
    for(std::size_t i=0;i<frame_->messages.size();++i)
        if(frame_->messages[i].serial)prior.emplace(frame_->messages[i].serial,i);
    std::uint64_t verified=0;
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
            else if(it==prior.end()&&message.visible&&message.received_at&&!message.key.empty())
                verified=std::max(verified,message.serial);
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
            if(through>start)append(frame_->arrival(stamp,message.sos_snr_db.has_value()),through);
        }
        message.arrivals.clear();
        if(start<end||anchors.empty()) {
            auto arrival=frame_->current_row;
            if(message.sos_snr_db) {
                // A late capture may no longer have a matching sample
                // clock. Its transcript alert must not replay other audio.
                arrival-=retained_rows;
            } else if(message.received_at) {
                // Signature verification cannot change the age of a packet
                // or promote a conflicting, unverified preview to trusted.
                const auto after=std::ranges::upper_bound(frame_->rows,*message.received_at,{},&Frame::Row::observed);
                arrival-=static_cast<std::uint64_t>(frame_->rows.end()-after);
            }
            append(arrival,end);
        }
    }
    next->carrier_hz=carrier_hz;next->messages=std::move(messages);
    next->bind_verified(*frame_,prior);
    if(replaying())next->admit_labels();
    frame_=std::move(next);++revision_;
    return verified;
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
std::optional<Waterfall::Hit> Waterfall::hit(unsigned x,unsigned y,unsigned width,unsigned height) const {
    if(x>=width||y<marker_height||y>=height||width>16384||height>16384)return {};
    for(const auto& label:label_layout(frame_->messages,frame_->anchors,frame_->placement,frame_->current_row,frame_->offset,width,height,frame_->row_pixels))
        if(int(x)>=label.x&&int(x)<label.x+strip_width&&int(y)>=label.y&&int(y)<label.y+label.h)
            return Hit{frame_->messages[label.annotation],label.confirmation};
    return {};
}
bool Waterfall::update(std::span<const float> samples,std::uint64_t audio_revision,bool active,bool transmitting,
                       Clock::time_point now,AudioSegment segment,std::uint64_t sample_end) {
    const bool timed=sample_end>=samples.size()&&sample_end!=0;
    const bool state_new=active!=frame_->active||transmitting!=frame_->transmitting;
    bool audio_new=(!have_audio_revision_||audio_revision!=audio_revision_||state_new)&&samples.size()>=512;
    std::uint64_t first=0;
    if(timed) {
        // Display consecutive 32 ms intervals even when several are ready
        // at a single poll. Never synthesize a spectrum for missing PCM.
        const auto earliest=sample_end-samples.size()+512;
        first=((earliest+row_samples-1)/row_samples)*row_samples;
        if(frame_->last_segment==segment&&frame_->last_sample)
            first=std::max(first,frame_->last_sample+row_samples);
        audio_new=samples.size()>=512&&first<=sample_end;
    } else if(have_audio_revision_&&!state_new&&now-last_update_<std::chrono::milliseconds(32))audio_new=false;
    // A stopped stream may still expose its last PCM snapshot. Do not
    // append it again merely because the active state changed.
    if(!active&&have_audio_revision_&&audio_revision==audio_revision_)audio_new=false;
    if(!audio_new&&!state_new)return false;
    auto next=std::make_shared<Frame>(*frame_);next->active=active;next->transmitting=transmitting;
    if(audio_new) {
        unsigned break_height=next->interruption.finish(now);
        if(!break_height&&!next->rows.empty()) {
            if(next->last_segment!=segment) {
                // A direct owner handoff may skip the inactive poll. Sample
                // clocks from different owners cannot be subtracted.
                break_height=next->last_segment.external!=segment.external||
                    frame_->transmitting!=transmitting
                    ?WaterfallBreak::height(now-last_update_):theme::waterfall_break_height;
            } else if(timed&&next->last_sample&&first>next->last_sample+row_samples) {
                break_height=WaterfallBreak::sample_gap(first-next->last_sample-row_samples,legacy::sample_rate);
            }
        }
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
            next->rows.push_back(std::make_shared<const Frame::Row>(Frame::Row{now,segment,end,break_height,bins}));
            break_height=0;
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
    // Keep the marker at the capture head until the next real spectrum
    // arrives, then attach it to that first row for history and replay.
    if(frame_->active&&!active&&!next->rows.empty())next->interruption.start(now);
    frame_=std::move(next);++revision_;return true;
}
std::size_t Waterfall::history_size() const {return frame_->rows.size();}
bool Waterfall::viewport(unsigned height) {
    if(!height||height>16384||drag_||height==viewport_height_)return false;
    viewport_height_=height;
    const int page=visible_rows(height,frame_->row_pixels);
    if(page==frame_->page_rows)return false;
    auto next=std::make_shared<Frame>(*frame_);
    next->page_rows=page;
    next->offset=std::min(next->offset,next->maximum());
    frame_=std::move(next);++revision_;return true;
}
int Waterfall::page_size() const {return frame_->page_rows;}
bool Waterfall::scroll(int pages) {
    return scroll_rows(std::clamp(pages,-int(retained_rows),int(retained_rows))*page_size());
}
bool Waterfall::scroll_rows(int rows) {
    return seek(position()+std::clamp(rows,-maximum(),maximum()));
}
int Waterfall::maximum() const {return drag_?drag_->maximum:frame_->maximum();}
int Waterfall::position() const {return drag_?drag_->position:frame_->offset;}
bool Waterfall::seek(int position,bool dragging) {
    const bool stopped=replaying();
    replay_.reset();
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
    return set_offset(next,!frame_->offset&&next)||transition||dragging||stopped;
}
void Waterfall::end_drag() {
    if(drag_)seek(position());
}
bool Waterfall::set_offset(int next,bool admit) {
    if(!admit&&next==frame_->offset)return false;
    auto updated=std::make_shared<Frame>(*frame_);
    if(admit)updated->admit_labels();
    if(!next)updated->oldest_page_rows=retained_rows;
    else if(admit&&replaying())updated->oldest_page_rows=int(updated->rows.size())-next;
    updated->offset=next;
    frame_=std::move(updated);++revision_;return true;
}
bool Waterfall::live() {return seek(0);}
bool Waterfall::has_verified() const {
    for(std::size_t i=0;i<frame_->placement.size();++i) {
        const auto& use=frame_->placement[i];
        const auto& body=frame_->messages[use.content];
        if(!use.confirmation&&!body.key.empty()&&
           displayable(body,frame_->current_row-frame_->anchors[i].back().row))return true;
    }
    return false;
}
bool Waterfall::find_verified() {
    const auto& f=*frame_;
    const auto latest=f.verified_span();
    if(!latest)return false;
    // Center a short message. For a long one reveal the beginning near
    // the bottom, so scrolling toward Live follows it in reading order.
    const int page=f.page_rows*f.row_pixels;
    const auto [content,top,bottom]=*latest;
    const int y=bottom-top<page?(top+bottom-page)/2:bottom-page+padding;
    const int position=std::clamp((y+f.row_pixels-1)/f.row_pixels,0,f.maximum());
    // Explicit navigation also admits messages received during inspection.
    const bool changed=live();
    return seek(position)||changed;
}
bool Waterfall::replay_verified(std::uint64_t serial,Clock::time_point now) {
    if(!serial||drag_)return false;
    const auto& f=*frame_;
    const auto span=f.verified_span(serial);
    if(!span)return false;
    // The first glyph is at the bottom of its track. Start with it just
    // below the marker, and let the last glyph pass before speeding up.
    const int start=(span->bottom-2*padding-glyph_w)/f.row_pixels;
    const int finish=(span->top-glyph_w)/f.row_pixels;
    return begin_replay(serial,now,start,finish,
                        f.placement[span->content].confirmation?ReplayKind::verified:ReplayKind::packet_end);
}
bool Waterfall::replay_sos(std::uint64_t serial,Clock::time_point now) {
    if(!serial||drag_)return false;
    const auto& f=*frame_;
    const auto record=std::ranges::find(f.messages,serial,&Annotation::serial);
    if(record==f.messages.end()||!record->sos_snr_db)return false;
    const auto& marks=f.anchors[record-f.messages.begin()];
    const auto finish=f.current_row-marks.back().row;
    if(!displayable(*record,finish))return false;
    const auto start=std::min<std::uint64_t>(f.current_row-marks.front().row,retained_rows);
    return begin_replay(serial,now,int(start),int(finish),ReplayKind::sos);
}
bool Waterfall::begin_replay(std::uint64_t serial,Clock::time_point now,int start,int finish,ReplayKind kind) {
    start=std::clamp(start,0,std::max(0,int(frame_->rows.size())-1));
    // A distress report can arrive in the newest row. Keep a replay
    // even at Live so its dwell is not lost before the next capture.
    if(!start&&kind!=ReplayKind::sos)return false;
    replay_=Replay{serial,frame_->current_row-start,std::max(1,start-std::max(0,finish)),now,kind};
    return set_offset(start,true);
}
bool Waterfall::on_verification(std::uint64_t serial,Clock::time_point now) {
    if(!serial||drag_)return false;
    if(!replay_)return replay_verified(serial,now);
    // Finish the operator's current replay. A busy band cannot build a
    // queue of old presentations that keeps us away from Live.
    if(serial!=replay_->serial) {
        const auto record=std::ranges::find(frame_->messages,serial,&Annotation::serial);
        if(record!=frame_->messages.end()&&record->visible&&!record->key.empty())replay_->pending=serial;
    }
    return false;
}
bool Waterfall::advance_replay(Clock::time_point now) {
    if(!replay_)return false;
    auto& play=*replay_;
    // Source time is independent of both the capture head and repaint
    // cadence. Carry the part of a late tick beyond the speed change
    // into catch-up. One 32 ms row spans exactly 32,000 microseconds.
    constexpr std::int64_t row_us=row_samples*1000000/legacy::sample_rate;
    const auto elapsed=std::max<std::int64_t>(0,
        std::chrono::duration_cast<std::chrono::microseconds>(now-play.started).count());
    const auto whole=2*row_us*play.slow_rows;
    constexpr std::int64_t sos_hold_us=10000000;
    const auto hold=play.kind==ReplayKind::sos?sos_hold_us*3:0;
    const bool holding=hold&&elapsed*3>=whole&&elapsed*3<whole+hold;
    const bool fast=elapsed*3>=whole+hold;
    const auto moved=fast?play.slow_rows+(elapsed*3-whole-hold)*10/(3*row_us):
        holding?play.slow_rows:elapsed*3/(2*row_us);
    const auto distance=frame_->current_row-play.first_row;
    // The first words can age out after we have already passed them.
    // Check the record itself so that catch-up is uninterrupted while
    // the same detection or trusted message is still visible.
    const auto record=std::ranges::find(frame_->messages,play.serial,&Annotation::serial);
    if(((fast||play.kind!=ReplayKind::sos)&&std::uint64_t(moved)>=distance)||
       record==frame_->messages.end()||!record->visible||
       (play.kind==ReplayKind::sos?!record->sos_snr_db:record->key.empty())) {
        const auto next=play.pending;
        replay_.reset();
        if(next&&replay_verified(next,now))return true;
        set_offset(0,false);
        return true;
    }
    const bool transition=play.fast!=fast||play.holding!=holding;
    play.fast=fast;
    play.holding=holding;
    const auto behind=std::min<std::uint64_t>(distance-std::min<std::uint64_t>(distance,moved),frame_->maximum());
    return set_offset(int(behind),false)||transition;
}
void Waterfall::clear() {
    auto next=std::make_shared<Frame>();
    next->carrier_hz=frame_->carrier_hz;
    next->page_rows=visible_rows(viewport_height_,next->row_pixels);
    next->active=frame_->active;
    next->transmitting=frame_->transmitting;
    // The PCM snapshot overlaps prior polls. Do not repaint pre-clear
    // spectrum windows when capture next supplies the same sample tail.
    next->last_segment=frame_->last_segment;next->last_sample=frame_->last_sample;
    frame_=std::move(next);
    drag_.reset();
    replay_.reset();
    have_audio_revision_=false;
    last_update_={};
    ++revision_;
}
std::size_t Waterfall::pages_back() const {return (frame_->offset+page_size()-1)/page_size();}
bool Waterfall::can_scroll_back() const {return position()<maximum();}
std::string Waterfall::caption() const {
    if(frame_->rows.empty())return "Waiting for audio · 0–4 kHz";
    if(replay_&&replay_->holding)return "SOS · Holding distress signal";
    if(frame_->offset) {
        const auto ms=frame_->offset*row_samples*1000/legacy::sample_rate;
        const auto hundredths=(ms+5)/10;
        const auto label=!replay_?"0–4 kHz · History":replay_->fast?"Catch up 10×":
            replay_->kind==ReplayKind::packet_end?"Replay 1.5× · packet end":
            replay_->kind==ReplayKind::sos?"SOS replay 1.5×":"Replay 1.5×";
        return std::string(label)+" · "+std::to_string(hundredths/100)+"."+
            (hundredths%100<10?"0":"")+std::to_string(hundredths%100)+" s back";
    }
    return "0–4 kHz · −120…0 dBFS · newest at top";
}
std::string Waterfall::title() const {
    return std::string(replaying()?"Replay ":frame_->offset?"History ":frame_->active?"Live ":"Retained ")+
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
        const auto labels=label_layout(frame->messages,frame->anchors,frame->placement,frame->current_row,frame->offset,r.width,r.height,frame->row_pixels);
        const auto marker=frequency_x(frame->carrier_hz,r.width);
        // Boundaries travel with their first post-interruption spectrum row.
        // Compute in viewport coordinates so even a one-pixel audio hop
        // retains a visible, fixed-height bar when scrolled or repainted.
        std::vector<bool> breaks(height,false);
        const auto mark_break=[&](int top,int thickness) {
            // In a very short bitmap, allow the bar to use the carrier
            // marker area so it remains visible.
            const int head=std::min(int(marker_height),std::max(0,int(r.height)-thickness));
            if(r.height<=marker_height+thickness&&top<=marker_height+frame->row_pixels)
                top=std::min(top,head);
            for(int y=std::max(head,top);
                y<std::min(int(r.height),top+thickness);++y)
                if(y>=int(r.damage.y)&&y<int(r.damage.y+height))breaks[unsigned(y)-r.damage.y]=true;
        };
        if(frame->interruption.pending()&&!frame->offset)mark_break(marker_height,theme::waterfall_break_height);
        const int first_age=std::max(0,frame->offset-1-int(theme::waterfall_break_height)/frame->row_pixels);
        const int last_age=std::min(int(frame->rows.size())-1,frame->offset+int(r.height)/frame->row_pixels);
        for(int age=first_age;age<=last_age;++age) {
            if(const auto pixels=frame->rows[frame->rows.size()-1-age]->break_height)
                mark_break(marker_height+(age-frame->offset+1)*frame->row_pixels,pixels);
        }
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
                const auto x=r.damage.x+i,age=static_cast<unsigned>(frame->offset+(y<=marker_height?0:(y-marker_height)/frame->row_pixels));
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
            // Preserve the text and replay controls over the gap stripe.
            if(breaks[y-r.damage.y])for(unsigned x=r.damage.x;x<r.damage.x+width;++x)
                ink(x,theme::waterfall_break,255);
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
                const bool sos=annotation.sos_snr_db.has_value();
                const bool authenticated=!annotation.key.empty();
                const auto text=sos?theme::sos_text:authenticated?theme::auth_text:theme::unsigned_text;
                const auto& glyphs=label.confirmation?frame->placement[label.annotation].badge:annotation.text;
                for(int x=label.x;x<label.x+strip_width;++x) {
                    const int dx=x-label.x,dy=int(y)-label.y;
                    if((authenticated||(sos&&label.confirmation))&&(dx==0||dx+1==strip_width||
                       (dy==0&&label.cap_top)||(dy+1==label.h&&label.cap_bottom))) {
                        ink(x,theme::auth_outline,255);
                    } else {
                        unsigned coverage=0;
                        if(label.confirmation&&!sos) {
                            if(dx>=4&&dx<=17&&std::abs(dy-(15-std::abs(dx-9)))<=1)coverage=255;
                        } else if(dx>=padding&&dx<padding+glyph_h&&dy>=padding&&dy<padding+label.count*glyph_w) {
                            const int offset=dy-padding;
                            const auto ch=glyphs[label.newest-offset/glyph_w];
                            coverage=glyph_coverage(static_cast<unsigned char>(ch),dx-padding,offset%glyph_w);
                        }
                        const auto blend=[coverage](unsigned char component) {
                            return static_cast<unsigned char>((component*coverage+127)/255);
                        };
                        ink(x,{blend(text.red),blend(text.green),blend(text.blue)},
                            blend(sos?255:authenticated?230:220));
                    }
                }
            }
            sink(r.damage.x,y,{width,1,row.size(),format,row.data()});
        }
    });
}
}
