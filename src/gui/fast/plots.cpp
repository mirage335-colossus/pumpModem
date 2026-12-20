#include "plots.hpp"
#include "../theme.hpp"
#include "../waterfall_break.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <span>
#include <sstream>
#include <vector>

namespace datapump::gui::fast_ui {
namespace {
using B=ui::Bitmap;
std::string number(double value,int precision=1) {
    std::ostringstream out;out<<std::fixed<<std::setprecision(precision)<<value;return out.str();
}
double finite_sample(float value) {return std::isfinite(value)?std::clamp(static_cast<double>(value),-1.,1.):0.;}
enum class SymbolView {input,preamble,payload};
SymbolView symbol_view(const fast::Diagnostics& d) {
    if(!d.transmitting&&!d.fsk&&!d.acquired&&d.opening.stage==fast::OpeningStage::searching&&
       d.input_count&&d.input_sample>=d.preamble_sample&&
       (!d.constellation_count||d.input_sample>d.constellation_sample))return SymbolView::input;
    if(!d.transmitting&&d.preamble_count&&(!d.constellation_count||d.preamble_sample>d.constellation_sample))
        return SymbolView::preamble;
    if(!d.transmitting&&!d.fsk&&!d.constellation_count)return SymbolView::input;
    return SymbolView::payload;
}
std::span<const std::complex<float>> display_points(const fast::Diagnostics& d) {
    switch(symbol_view(d)) {
    case SymbolView::input:return std::span(d.input_points).first(std::min(d.input_count,d.input_points.size()));
    case SymbolView::preamble:return std::span(d.preamble_points).first(std::min(d.preamble_count,d.preamble_points.size()));
    case SymbolView::payload:return std::span(d.constellation_points).first(std::min(d.constellation_count,d.constellation_points.size()));
    }
    return {};
}
std::complex<double> fsk_ideal(unsigned tone,unsigned tones) {
    if(tones==2)return {tone?1.:-1.,0.};
    constexpr std::array<std::complex<double>,4> corners{{{-1.,-1.},{1.,-1.},{1.,1.},{-1.,1.}}};
    return corners[tone];
}
bool older_points(const fast::Diagnostics& d) {
    if(display_points(d).empty())return false;
    const auto view=symbol_view(d);
    const auto last=view==SymbolView::input?d.input_sample:
        view==SymbolView::preamble?d.preamble_sample:d.constellation_sample;
    return d.samples>last&&d.samples-last>std::uint64_t{2}*d.sample_rate;
}
std::string input_scale(double value) {
    std::ostringstream out;out<<std::setprecision(2)<<value;return out.str();
}
template<class Sample>
void paint_rows(const BitmapRequest& request,const BitmapSink& sink,bool color,Sample sample) {
    if(!request.width||!request.height||!request.damage.width||!request.damage.height)return;
    if(request.width>16384||request.height>16384)throw std::invalid_argument("Fast plot dimensions exceed the display bound");
    if(request.damage.x>=request.width||request.damage.y>=request.height)return;
    const unsigned columns=std::min(request.damage.width,request.width-request.damage.x);
    const unsigned rows=std::min(request.damage.height,request.height-request.damage.y);
    const auto format=request.monochrome?PixelFormat::mono1:color?PixelFormat::rgb24:PixelFormat::gray8;
    std::vector<unsigned char> row(pixel_row_bytes(columns,format));
    constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    for(unsigned y=request.damage.y;y<request.damage.y+rows;++y) {
        std::fill(row.begin(),row.end(),0);
        for(unsigned i=0;i<columns;++i) {
            const auto x=request.damage.x+i;const auto pixel=sample(x,y);
            if(format==PixelFormat::rgb24) {row[3*i]=pixel.red;row[3*i+1]=pixel.green;row[3*i+2]=pixel.blue;}
            else if(format==PixelFormat::gray8)row[i]=pixel.red;
            else if(pixel.red>=bayer[y%4][x%4]*16+8)row[i/8]|=static_cast<unsigned char>(0x80U>>(i%8));
        }
        sink(request.damage.x,y,{columns,1,row.size(),format,row.data()});
    }
}
}
struct FastPlots::Frame {
    struct Row {
        std::array<float,256> bins;
        unsigned break_before=0;
    };
    std::shared_ptr<const fast::Diagnostics> diagnostics;
    std::vector<Row> history;
    std::uint32_t history_rate=0;
    std::uint64_t history_stream=0;
    WaterfallBreak gap;
    bool active=false,stale=false,unknown_gap=false;
    double extent=1.5;
    void mark_unmeasured(Clock::time_point now) {
        // A new clock or axis cannot tell us the duration of a gap, but
        // it need not discard the time of an explicit stop either.
        if(history.empty()||gap.pending())return;
        gap.start(now);unknown_gap=true;
    }
};
bool owns(B id) {return id==B::fast_waveform||id==B::fast_waterfall||id==B::fast_constellation||id==B::fast_qr;}
FastPlots::FastPlots():frame_(std::make_shared<Frame>()) {}
void FastPlots::reset() {
    if(frame_->diagnostics)ignored_stream_=frame_->diagnostics->stream_id;
    frame_=std::make_shared<Frame>();++revision_;
}
void FastPlots::interrupt(Clock::time_point now) {
    if(frame_->history.empty()||frame_->gap.pending())return;
    auto next=std::make_shared<Frame>(*frame_);
    next->gap.start(now);
    frame_=std::move(next);++revision_;
}
void FastPlots::begin_stream(Clock::time_point now) {
    // Session startup may happen between polls, so record the stop here as
    // well. Ignore any late diagnostics from the previous session.
    if(frame_->diagnostics)ignored_stream_=frame_->diagnostics->stream_id;
    auto next=std::make_shared<Frame>(*frame_);
    next->mark_unmeasured(now);
    next->diagnostics.reset();next->active=false;next->stale=false;
    frame_=std::move(next);++revision_;
}
bool FastPlots::update(std::shared_ptr<const fast::Diagnostics> diagnostics,bool active,Clock::time_point now) {
    if(diagnostics&&diagnostics->stream_id==ignored_stream_)diagnostics.reset();
    const auto previous=frame_->diagnostics;
    const bool new_stream=diagnostics&&(!previous||diagnostics->stream_id!=previous->stream_id);
    const bool received=diagnostics&&(new_stream||diagnostics->revision!=previous->revision);
    const bool new_pcm=received&&diagnostics->waveform_count&&(new_stream||diagnostics->samples!=previous->samples);
    if(new_stream||new_pcm||(active&&!frame_->active))last_pcm_=now;
    const bool stale=active&&(diagnostics||previous)&&now-last_pcm_>std::chrono::seconds(2);
    if(!received&&frame_->active==active&&frame_->stale==stale)return false;
    auto next=std::make_shared<Frame>(*frame_);next->active=active;next->stale=stale;
    if(received) {
        if(previous&&previous->stream_id!=diagnostics->stream_id)next->mark_unmeasured(now);
        // Different rates use different frequency axes. Do not mix their
        // bins in one plot; retain the boundary as the first new row.
        if(next->history_rate&&next->history_rate!=diagnostics->sample_rate&&!next->history.empty()) {
            next->mark_unmeasured(now);
            next->history.clear();
        }
        next->diagnostics=std::move(diagnostics);
        if(next->diagnostics->spectrum_valid&&(!previous||previous->stream_id!=next->diagnostics->stream_id||
            !previous->spectrum_valid||previous->samples!=next->diagnostics->samples)) {
            if(next->history.size()==history_capacity)next->history.erase(next->history.begin());
            // A stop request may precede the last published PCM. Keep the
            // boundary at the head until the next capture contributes a row.
            const bool resumed=next->history.empty()||next->history_stream!=next->diagnostics->stream_id||
                               (active&&!frame_->active);
            unsigned gap_height=0;
            if(resumed&&next->gap.pending()) {
                gap_height=next->gap.finish(now);
                if(next->unknown_gap)gap_height=theme::waterfall_break_height;
                next->unknown_gap=false;
            }
            next->history.push_back({next->diagnostics->spectrum_db,gap_height});
            next->history_rate=next->diagnostics->sample_rate;
            next->history_stream=next->diagnostics->stream_id;
        }
        const bool input=symbol_view(*next->diagnostics)==SymbolView::input;
        next->extent=input?1e-6:1.5;
        for(const auto point:display_points(*next->diagnostics)) {
            const auto maximum=std::max(std::abs(static_cast<double>(point.real())),std::abs(static_cast<double>(point.imag())));
            if(std::isfinite(maximum))next->extent=std::max(next->extent,input?maximum*1.1:std::ceil(maximum*2)/2);
        }
    }
    // The final published samples may arrive in the same poll that reports
    // the stop. Put the boundary after them.
    if(!active&&frame_->active&&!next->history.empty())next->gap.start(now);
    frame_=std::move(next);++revision_;return true;
}
std::size_t FastPlots::history_size() const {return frame_->history.size();}
std::string FastPlots::title(B id,bool loopback_test) const {
    const auto& d=frame_->diagnostics;
    const auto prefix=!d?"":frame_->stale?"Stalled ":!d->waveform_count?"":!frame_->active?"Retained ":
        id==B::fast_constellation&&older_points(*d)?"Last ":"Live ";
    const auto direction=d?(d->transmitting?"TX ":"RX "):"";
    const std::string test=loopback_test?"LOOPBACK TEST · ":"";
    if(id==B::fast_waveform)return test+prefix+direction+"waveform";
    if(id==B::fast_waterfall)return test+prefix+direction+"waterfall";
    if(id==B::fast_constellation) {
        if(!d)return test+"constellation";
        const auto view=symbol_view(*d);
        const auto label=d->fsk?"FSK constellation":
            view==SymbolView::input?"input I/Q":
            view==SymbolView::preamble?"preamble I/Q":d->transmitting?"constellation":"equalized constellation";
        return test+prefix+direction+label;
    }
    return {};
}
std::string FastPlots::caption(B id,unsigned width) const {
    const auto& d=frame_->diagnostics;
    if(!d)return "Waiting for Fast audio";
    if(id==B::fast_waveform) {
        if(!d->waveform_count||!d->sample_rate)return "Waiting for PCM samples";
        const auto level=number(20*std::log10(std::max(1e-6,static_cast<double>(d->waveform_rms))),0);
        return number(1000.*std::min(d->waveform_count,d->waveform.size())/d->sample_rate)+" ms · "+
            (width<340?"":"PCM ±1 · "+number(d->sample_rate/1000.,1)+" kHz · ")+
            "RMS "+level+" dBFS"+(d->waveform_peak>=.999?" · CLIPPING":"");
    }
    if(id==B::fast_waterfall) {
        if(frame_->history.empty())return "Waiting for 512 PCM samples";
        return "0–"+number(d->sample_rate/2000.,0)+(width<340?"kHz · −120…0dBFS · ↑new":" kHz · −120…0 dBFS · newest at top");
    }
    if(id==B::fast_constellation) {
        const auto view=symbol_view(*d);
        const auto count=display_points(*d).size();
        const bool retained=!frame_->active||frame_->stale||older_points(*d);
        const auto acquisition=d->acquired?(retained?"Past acquisition":"Opening verified"):
            retained?"Opening unverified":fast::opening_status(d->opening.stage);
        if(d->fsk) {
            if(d->transmitting)return count?"Mapped tones":"Waiting for mapped FSK tones";
            if(!count)return std::string(acquisition)+(d->acquired&&!retained?" · awaiting DATA":"");
            const auto axes=d->constellation==2?(width<360?" · Leakage ↑":" · Tone balance · Leakage ↑"):
                " · Tone balance";
            return std::string(acquisition)+axes;
        }
        if(view==SymbolView::input&&count) {
            const auto status=!d->acquired&&d->opening.stage==fast::OpeningStage::searching?"Unsynchronized":acquisition;
            return std::string(status)+(d->acoustic_ofdm?" · sampled · auto ±":" · auto ±")+input_scale(frame_->extent);
        }
        if(view==SymbolView::preamble)
            return std::string(acquisition)+" · "+std::to_string(count)+(count==1?" preamble point":" preamble points")+
                " · I/Q ±"+number(frame_->extent);
        if(!count)return d->transmitting?"Waiting for mapped payload symbols":
            std::string(acquisition);
        return std::to_string(count)+(d->acoustic_ofdm?" sampled points · I/Q ±":" points · I/Q ±")+
            number(frame_->extent)+(!d->transmitting&&!retained?(d->acquired?" · acquired":" · reacquiring"):"");
    }
    return {};
}
BitmapSource FastPlots::source(B id) const {
    if(!owns(id)||id==B::fast_qr)return {};
    return BitmapSource([frame=frame_,id](const BitmapRequest& request,const BitmapSink& sink,bool preference) {
        if(!request.width||!request.height||!request.damage.width||!request.damage.height)return;
        if(request.width>16384||request.height>16384)throw std::invalid_argument("Fast plot dimensions exceed the display bound");
        const bool color=preference&&request.supports_rgb24&&!request.monochrome;
        const auto trace=theme::data_rgb(color),grid=theme::grayscale(theme::grid),background=theme::grayscale(theme::background);
        const auto& d=frame->diagnostics;
        std::vector<bool> break_rows(id==B::fast_waterfall?request.height:0,false);
        if(id==B::fast_waterfall) {
            const auto mark=[&](unsigned top,unsigned thickness) {
                const auto height=std::min(request.height,thickness);
                for(unsigned y=top;y<request.height&&y-top<height;++y)break_rows[y]=true;
            };
            if(frame->gap.pending())mark(0,theme::waterfall_break_height);
            for(std::size_t age=0;age<frame->history.size();++age)
                if(frame->history[frame->history.size()-1-age].break_before)
                    mark(static_cast<unsigned>(age*request.height/history_capacity),
                         frame->history[frame->history.size()-1-age].break_before);
        }
        const bool fsk=d&&d->fsk&&id==B::fast_constellation;
        const unsigned tones=fsk?(d->constellation==4?4U:2U):0;
        std::vector<std::pair<int,int>> waveform(id==B::fast_waveform?request.width:0,{-1,-1});
        std::vector<std::vector<int>> points(id==B::fast_constellation?request.height:0);
        const double mid_x=(request.width-1)*.5,mid_y=(request.height-1)*.5;
        const auto waveform_y=[&](double sample) {return static_cast<int>(std::lround(mid_y*(1.-sample)));};
        if(d&&id==B::fast_waveform) {
            const auto count=std::min(d->waveform_count,d->waveform.size());
            for(unsigned x=0;count&&x<request.width;++x) {
                double low=0,high=0;
                if(count>=request.width) {
                    const auto first=static_cast<std::size_t>(x)*count/request.width;
                    const auto last=static_cast<std::size_t>(x+1)*count/request.width;
                    low=1;high=-1;
                    for(auto sample=first;sample<last;++sample) {const auto value=finite_sample(d->waveform[sample]);low=std::min(low,value);high=std::max(high,value);}
                } else {
                    const double at=request.width>1?static_cast<double>(x)*(count-1)/(request.width-1):0.;
                    const auto first=static_cast<std::size_t>(at),last=std::min(first+1,count-1);
                    low=high=finite_sample(d->waveform[first])*(1-(at-first))+finite_sample(d->waveform[last])*(at-first);
                }
                waveform[x]={waveform_y(high),waveform_y(low)};
            }
        }
        const double aspect=std::isfinite(request.sample_aspect_ratio)&&request.sample_aspect_ratio>0?request.sample_aspect_ratio:1.;
        const double radius=std::max(0.,std::min(mid_x*aspect,mid_y)-3);
        const auto fsk_position=[&](std::complex<double> point) {
            const auto x=mid_x+std::clamp(point.real(),-1.,1.)*(tones==2?.84*mid_x:.86*radius/aspect);
            const auto y=tones==2?mid_y*(1.82-1.64*std::clamp(point.imag(),0.,1.)):
                mid_y-.86*radius*std::clamp(point.imag(),-1.,1.);
            return std::pair{static_cast<int>(std::lround(x)),static_cast<int>(std::lround(y))};
        };
        std::array<std::pair<int,int>,4> references{};
        for(unsigned tone=0;tone<tones;++tone)references[tone]=fsk_position(fsk_ideal(tone,tones));
        if(d&&id==B::fast_constellation)for(const auto point:display_points(*d)) {
            if(!std::isfinite(point.real())||!std::isfinite(point.imag()))continue;
            int x,y;
            if(fsk) {
                std::complex<double> observed=point;
                if(d->transmitting) {
                    const auto tone=static_cast<unsigned>(std::lround((finite_sample(point.real())+1.)*(tones-1)/2.));
                    observed=fsk_ideal(tone,tones);
                }
                const auto xy=fsk_position(observed);
                x=xy.first;y=xy.second;
            } else {
                x=static_cast<int>(std::lround(mid_x+point.real()/frame->extent*radius/aspect));
                y=static_cast<int>(std::lround(mid_y-point.imag()/frame->extent*radius));
            }
            for(int dy=-1;dy<=1;++dy)if(y+dy>=0&&y+dy<static_cast<int>(request.height))
                for(int dx=-1;dx<=1;++dx)if(x+dx>=0&&x+dx<static_cast<int>(request.width))points[static_cast<std::size_t>(y+dy)].push_back(x+dx);
        }
        for(auto& row:points)std::sort(row.begin(),row.end());
        paint_rows(request,sink,color,[&](unsigned x,unsigned y) {
            if(id==B::fast_waterfall) {
                if(break_rows[y])return color?theme::waterfall_break:theme::grayscale(255);
                const auto age=static_cast<std::size_t>(y)*history_capacity/request.height;
                if(age>=frame->history.size())return background;
                const auto& bins=frame->history[frame->history.size()-1-age].bins;
                const auto first=static_cast<std::size_t>(x)*bins.size()/request.width;
                const auto last=std::min(bins.size(),std::max(first+1,static_cast<std::size_t>(x+1)*bins.size()/request.width));
                float peak=-120;for(auto bin=first;bin<last;++bin)if(std::isfinite(bins[bin]))peak=std::max(peak,bins[bin]);
                const auto level=static_cast<unsigned char>(std::lround(std::clamp((peak+120.)/120.,0.,1.)*255));
                return color?theme::waterfall_palette[level]:theme::grayscale(level);
            }
            if(id==B::fast_waveform&&waveform[x].first>=0&&static_cast<int>(y)>=waveform[x].first&&static_cast<int>(y)<=waveform[x].second)return trace;
            if(id==B::fast_constellation&&std::binary_search(points[y].begin(),points[y].end(),static_cast<int>(x)))return trace;
            if(fsk) {
                for(const auto [tone_x,tone_y]:std::span(references).first(tones)) {
                    const auto dx=std::abs(static_cast<int>(x)-tone_x),dy=std::abs(static_cast<int>(y)-tone_y);
                    if((dx==0&&dy<=4)||(dy==0&&dx<=4))return grid;
                }
                return background;
            }
            const bool center=std::abs(static_cast<double>(y)-mid_y)<.6||
                (id==B::fast_constellation&&std::abs(static_cast<double>(x)-mid_x)<.6);
            return center?grid:background;
        });
    });
}
}
