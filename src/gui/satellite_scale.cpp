#include "satellite_scale.hpp"
#include "satellite_ft.hpp"
#include "framebuffer_font.hpp"
#include "matrix/satellite_link.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/traffic.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace datapump::gui {
namespace {
using satellite::Mode;
using Mark=ScaleMark;

std::string mhz(double hz,int digits=6) {
    char number[48];
    std::snprintf(number,sizeof number,"%.*f",digits,hz/1e6);
    return number;
}

struct Strip {
    double low,high;
    Mark kind=Mark::tuning;
    std::string_view label;
    int left=0,right=0; // [left,right) pixels
    int x(double hz) const {
        if(low==high)return (left+right)/2;
        return left+static_cast<int>(std::lround((right-left-1)*(hz-low)/(high-low)));
    }
    double frequency(int pixel) const {
        if(right-left<=1)return (low+high)/2;
        return low+(high-low)*(pixel-left)/(right-left-1);
    }
    double pixels_per_50_hz() const {
        return high>low?50.*(right-left-1)/(high-low):0.;
    }
    double grid() const {
        // The available width excludes reference pads and gaps. Keep at least
        // three pixels per 50 Hz step when possible.
        return pixels_per_50_hz()>=3.?50.:100.;
    }
    int preset_radius() const {
        // Keep the familiar six-pixel reach on desktop strips, and at
        // least three ordinary grid cells across a preset on wide strips.
        const double reach=std::min(1.5*pixels_per_50_hz(),double(right-left));
        return std::min(std::max(6,static_cast<int>(std::ceil(reach))),(right-left)/28);
    }
    double snap(double hz) const {
        const double step=grid();
        return std::clamp(std::round(hz/step)*step,low,high);
    }
};

// Both drawing and input use exactly these strips. A reference outside the
// passband occupies a pad, not a false extension of the linear transponder.
struct Scale {
    std::array<Strip,5> strips{};
    unsigned count=0;
    double ft=0,matrix=0,dial=0;
    bool ft_rx=false;
    explicit Scale(const Mode& m,int width) {
        if(width<16||!(m.downlink_hz>0))return;
        auto pad=[&](double hz,Mark mark,std::string_view label) {
            if(hz>0)strips[count++]={hz,hz,mark,label};
        };
        int bands=0;
        auto band=[&](double lo,double hi) {
            strips[count++]={lo,hi,Mark::tuning,{}};
            ++bands;
        };
        if(m.fm_only) {
            pad(m.downlink_hz,Mark::fm,"FM");
            if(const double shift=alternate_fm_shift_hz(m))pad(m.downlink_hz+shift,Mark::fm,"FM +5 kHz");
        } else if(m.norad==43700) {
            // AMSAT-DL NB plan. Represent the protected beacon windows as
            // isolated RX targets. Do not interpolate across their guards.
            pad(m.beacon_hz,Mark::beacon,"Lower");
            band(10489505000.,10489745000.);
            pad(10489750000.,Mark::beacon,"BPSK");
            band(10489755000.,10489990000.);
            pad(10490000000.,Mark::beacon,"Upper");
        } else {
            pad(m.beacon_hz,Mark::beacon,m.norad==39444?"BPSK":"CW");
            pad(m.auxiliary_beacon_hz,Mark::auxiliary,m.norad==43803?"BPSK":"Aux");
            if(!m.receive_only()&&m.bandwidth_hz>0)
                band(m.downlink_hz-m.bandwidth_hz/2,m.downlink_hz+m.bandwidth_hz/2);
        }
        if(!count)return;
        std::sort(strips.begin(),strips.begin()+count,[](auto& a,auto& b){return a.low<b.low;});
        const int n=static_cast<int>(count),gap=std::min(6,width/(n*8));
        const int usable=width-gap*(n-1);
        const int pad_width=bands?std::min(76,usable/(n+3)):usable/n;
        const int band_width=bands?(usable-pad_width*(n-bands))/bands:0;
        int left=0;
        for(unsigned i=0;i<count;++i) {
            auto& s=strips[i];
            s.left=left;
            s.right=i+1==count?width:left+(s.kind==Mark::tuning?band_width:pad_width);
            left=s.right+gap;
        }
        if(!bands)return;
        const auto offset=matrix_ui::matrix_channel(m).offset_hz;
        matrix=m.downlink_hz+(m.inverting?-offset:offset);
        if(const auto* p=satellite_ft_preset(m)) {
            ft=satellite_ft_marker_hz(m,*p);
            ft_rx=p->receive_only;
            dial=ft-p->audio_hz;
        }
    }
    const Strip* find(double hz) const {
        for(unsigned i=0;i<count;++i)
            if(hz>=strips[i].low&&hz<=strips[i].high)return &strips[i];
        return nullptr;
    }
    ScalePoint point(const Mode& m,const Strip& s,double hz) const {
        if(s.kind==Mark::fm) {
            // Only the downlink can step. The catalog pair is also shown
            // for monitor-only modes, independently of TX eligibility.
            return {hz,m.uplink_hz,Mark::fm};
        }
        if(s.kind!=Mark::tuning)return {hz,0,s.kind};
        return {hz,m.uplink_hz+(m.inverting?-1:1)*(hz-m.downlink_hz),Mark::tuning};
    }
    std::optional<ScalePoint> pick(const Mode& m,int x) const {
        for(unsigned i=0;i<count;++i) {
            const auto& s=strips[i];
            if(x<s.left||x>=s.right)continue;
            double hz=s.frequency(x);
            if(s.kind==Mark::tuning) {
                hz=s.snap(hz);
                // Named presets retain their exact frequency and a wider
                // capture area than the regular tuning grid.
                int radius=s.preset_radius();
                for(double f:{ft,matrix})if(f>=s.low&&f<=s.high) {
                    const auto distance=std::abs(s.x(f)-x);
                    if(distance<=radius) {hz=f;radius=distance-1;}
                }
            }
            auto picked=point(m,s,hz);
            if(s.kind==Mark::tuning) {
                if(hz==ft)picked.mark=Mark::ft;
                else if(hz==matrix)picked.mark=Mark::matrix;
            }
            return picked;
        }
        return {};
    }
};

using Color=unsigned;
constexpr Color navy=0x0d1e30,ink=0xe6f2ff,muted=0xb1cada,cyan=0x72eeff,
                amber=0xffc16d,mint=0x7ef0c6,needle=0xfffce5;
struct Zone {
    double end;
    std::string_view text,hint;
    Color color;
};
// _ref/satellite/Astra-6.3/matrix-channels.md. The lower-downlink CW
// tendency in LEO is illustrative. Only QO-100 has these formal divisions.
constexpr Zone leo[]={
    {.20,"CW","CW often lower in the passband",0x465389},
    {1.,"SSB","SSB / CW, listen for other users",0x165365}
};
constexpr Zone qo100[]={
    {10489540000.,"CW","CW",0x465389},
    {10489580000.,"Dig","Narrow digital (500 Hz)",0x614986},
    {10489650000.,"Data","Wide digital (2700 Hz)",0x354d86},
    {10489745000.,"SSB","SSB",0x165365},
    {10489850000.,"SSB","SSB",0x165365},
    {10489865000.,"SOS","Emergency / broadcast",0x963c43},
    {10489990000.,"Mixed","Mixed modes",0x275277}
};
double zone_end(const Mode& m,const Zone& zone) {
    return m.norad==43700?zone.end:m.downlink_hz+(zone.end-.5)*m.bandwidth_hz;
}
std::span<const Zone> zones(const Mode& m) {
    return m.norad==43700?std::span<const Zone>(qo100):std::span<const Zone>(leo);
}

struct Label {int left,top;std::string text;Color color;};
struct Rect {int left,top,right,bottom;Color color;};

// A few immutable drawing commands per repaint. Keep temporary pixel
// storage bounded even when the host requests a wide or partial repaint.
struct Drawing {
    std::vector<Label> labels;
    std::vector<Rect> rects;
    framebuffer::font::Size font;
    int height,mid,cursor=-1;
    bool mono;
    Drawing(int h,int width,bool monochrome):font(framebuffer::font::sizes[h>=30&&width>=340?1:0]),
        height(h),mid(h/2),mono(monochrome) {}
    void box(int l,int t,int r,int b,Color color) {
        if(l<r&&t<b)rects.push_back({l,t,r,b,color});
    }
    bool label(int x,bool upper,int l,int r,std::string text,Color color) {
        const int width=static_cast<int>(text.size())*font.advance;
        if(width+4>r-l||height<font.height)return false;
        const int left=std::clamp(x-width/2,l+2,r-width-2);
        const int top=upper?(mid-font.height)/2:mid+(height-mid-font.height)/2;
        for(const auto& other:labels)
            if(other.top==top&&left+width+4>other.left&&
               left<other.left+static_cast<int>(other.text.size())*font.advance+4)return false;
        labels.push_back({left,top,std::move(text),color});
        return true;
    }
    void strip(const Mode& m,const Scale& scale,const Strip& s,const ScaleWindows& windows) {
        const int l=s.left,r=s.right,center=(l+r)/2;
        if(s.kind!=Mark::tuning) {
            box(l,1,r,height-1,0x20314f);
            box(l,mid,r,mid+1,0x6f88a6);
            const bool fm=s.kind==Mark::fm;
            const auto name=std::string(s.label)+(fm?"":" beacon");
            if(!label(center,true,l,r,name,cyan)&&!label(center,true,l,r,std::string(s.label),cyan))
                label(center,true,l,r,fm?"FM":"BCN",cyan);
            // Preserve the 500 Hz digit on AO-7 B's 145.9775 MHz beacon.
            if(!label(center,false,l,r,mhz(s.low,std::fmod(s.low,1000.)?4:3),ink))
                label(center,false,l,r,fm?"RX":"BCN",ink);
            return;
        }
        box(l,1,r,mid,0x172e42);
        // Keep the recall marker fixed while an active search moves. Paint
        // audio relative to the USB dial, not symmetrically about the needle.
        // Never extend the highlight through a beacon pad or a protected gap.
        auto shade=[&](double from,double to,int top,int bottom,Color color) {
            if(!std::isfinite(from)||!std::isfinite(to))return;
            const double lo=std::max(s.low,from),hi=std::min(s.high,to);
            if(lo<=hi)box(s.x(lo),top,s.x(hi)+1,bottom,color);
        };
        const double dial=windows.ft_dial_hz.value_or(scale.dial);
        if(scale.ft&&std::isfinite(dial)) {
            shade(dial,dial+legacy::ftx_search_high_hz,1,mid,0x504333);
            shade(dial+satellite::usb_low_hz,dial+satellite::usb_high_hz,1,mid,0x93652b);
            if(mono) {
                shade(dial,dial+legacy::ftx_search_high_hz,1,2,ink);
                shade(dial+satellite::usb_low_hz,dial+satellite::usb_high_hz,3,4,ink);
            }
        }
        if(scale.ft&&windows.ft_search_hz) {
            const auto [low,high]=*windows.ft_search_hz;
            if(std::isfinite(low)&&std::isfinite(high)&&low<=high) {
                // The wide IF is the active receiver's real acquisition
                // aperture. Keep it distinct from the ordinary FT decoder
                // strip and preserve visible edges when the two overlap.
                shade(low,high,1,mid,0x364b60);
                shade(low,high,1,2,mono?ink:0x9bbad0);
                shade(low,high,mid-1,mid,mono?ink:0x9bbad0);
            }
        }
        if(windows.matrix) {
            const auto& w=*windows.matrix;
            // Share the upper lane when a survey overlaps the Matrix
            // channel. Leave the lower CW/voice band plan readable.
            const bool overlap=scale.ft&&dial<=w.high_hz&&dial+legacy::ftx_search_high_hz>=w.low_hz;
            const int top=overlap?mid/2:1;
            shade(w.low_hz,w.high_hz,top,mid,w.forecast?0x194954:0x14625b);
            shade(w.center_hz-w.radius_hz,w.center_hz+w.radius_hz,top,mid,w.forecast?0x256b69:0x228973);
            // A thin edge remains visible on bands too narrow for a label.
            shade(w.low_hz,w.high_hz,top,top+1,w.forecast?0x519695:mint);
            if(mono)shade(w.center_hz-w.radius_hz,w.center_hz+w.radius_hz,top+2,top+3,ink);
        }
        int begin=l;
        for(const auto& z:zones(m)) {
            const double end=zone_end(m,z);
            if(end<=s.low)continue;
            const int stop=end>=s.high?r:s.x(end);
            box(begin,mid,stop,height-1,z.color);
            label((begin+stop)/2,false,begin,stop,std::string(z.text),ink);
            if(stop>=r)break;
            begin=stop;
        }
        // Lower row divisions follow absolute kHz, including inverting modes.
        const int tick=m.norad==43700?10000:m.bandwidth_hz>50000?5000:1000;
        for(double hz=std::ceil(s.low/tick)*tick;hz<=s.high;hz+=tick) {
            const int x=s.x(hz);
            const bool major=std::fmod(hz,tick*5.)==0;
            box(x,mid-1,x+1,mid+(major?4:2),muted);
        }
        auto preset=[&](double hz,const char* name,const char* short_name,Color color) {
            if(hz<s.low||hz>s.high)return;
            const int x=s.x(hz);
            box(x-1,mid-3,x+2,mid+3,color);
            if(!label(x,true,l,r,name,color))label(x,true,l,r,short_name,color);
        };
        preset(scale.ft,scale.ft_rx?"FT RX":"FT4/8","FT",amber);
        preset(scale.matrix,"Matrix","MX",mint);
        label(l,true,l,r,mhz(s.low,3),muted);
        label(r,true,l,r,mhz(s.high,3),muted);
    }

    static Color mix(Color base,Color text,unsigned alpha) {
        auto blend=[&](int shift) {
            return (((base>>shift)&255)*(15-alpha)+((text>>shift)&255)*alpha)/15;
        };
        return (blend(16)<<16)|(blend(8)<<8)|blend(0);
    }
    void paint(const BitmapRequest& req,const BitmapSink& sink,bool color) const {
        const auto d=req.damage;
        if(d.x>=req.width||d.y>=req.height||!d.width||!d.height)return;
        const int x0=static_cast<int>(d.x),x1=x0+static_cast<int>(std::min(d.width,req.width-d.x));
        const int y0=static_cast<int>(d.y),y1=y0+static_cast<int>(std::min(d.height,req.height-d.y));
        const bool rgb=color&&req.supports_rgb24&&!req.monochrome;
        constexpr int chunk=512;
        std::array<Color,chunk> row;
        std::array<unsigned char,chunk*3> pixels;
        for(int y=y0;y<y1;++y)for(int left=x0;left<x1;left+=chunk) {
            const int right=std::min(left+chunk,x1);
            std::fill_n(row.begin(),right-left,navy);
            auto span=[&](int l,int r,Color c) {
                const int a=std::max(l,left),b=std::min(r,right);
                if(a<b)std::fill_n(row.begin()+(a-left),b-a,c);
            };
            for(const auto& b:rects)
                if(y>=b.top&&y<b.bottom)span(b.left,b.right,b.color);
            bool under_text=false;
            for(const auto& label:labels) {
                const int dy=y-label.top;
                if(dy<0||dy>=font.height)continue;
                int origin=label.left;
                if(cursor>=origin&&cursor<origin+static_cast<int>(label.text.size())*font.advance)
                    under_text=true;
                for(char ch:label.text) {
                    const auto start=font.offset+static_cast<std::size_t>(((ch-32)*font.height+dy)*font.width);
                    for(int x=std::max(origin,left);x<std::min(origin+font.width,right);++x) {
                        const auto index=start+static_cast<std::size_t>(x-origin);
                        const auto packed=framebuffer::font::pixels[index/2];
                        auto& pixel=row[x-left];
                        pixel=mix(pixel,label.color,index%2?packed&15:packed>>4);
                    }
                    origin+=font.advance;
                }
            }
            if(cursor>=0&&(!under_text||y<3||y>=height-3||std::abs(y-mid)<=1)) {
                // Keep the pointer tips and exact center tick visible without
                // striking through the preset name or beacon frequency.
                const int width=std::max(0,5-std::min(y,height-1-y));
                span(cursor-width-1,cursor+width+2,0x030b13);
                span(cursor-width,cursor+width+1,needle);
            }
            unsigned used=0;
            for(int i=0;i<right-left;++i) {
                const unsigned c=row[i],r=c>>16,g=(c>>8)&255,b=c&255;
                if(rgb) {
                    pixels[used++]=static_cast<unsigned char>(r);
                    pixels[used++]=static_cast<unsigned char>(g);
                    pixels[used++]=static_cast<unsigned char>(b);
                } else pixels[used++]=static_cast<unsigned char>((r*54+g*183+b*19)>>8);
            }
            sink(static_cast<unsigned>(left),static_cast<unsigned>(y),
                 {static_cast<unsigned>(right-left),1,used,rgb?PixelFormat::rgb24:PixelFormat::gray8,pixels.data()});
        }
    }
};
constexpr unsigned max_extent=1u<<22;
}

std::optional<ScalePoint> satellite_scale_pick(const Mode& m,unsigned x,unsigned width) {
    if(width>max_extent||x>=width)return {};
    return Scale(m,static_cast<int>(width)).pick(m,static_cast<int>(x));
}

std::optional<ScalePoint> satellite_scale_at(const Mode& m,double hz) {
    if(!std::isfinite(hz)||hz<=0)return {};
    const Scale scale(m,512);
    const auto* s=scale.find(hz);
    if(!s||s->kind!=Mark::tuning)return {};
    return scale.point(m,*s,hz);
}

std::optional<ScalePoint> satellite_scale_step(const Mode& m,double hz,int steps,unsigned width) {
    if(!std::isfinite(hz)||!steps||width>max_extent)return {};
    const Scale scale(m,static_cast<int>(width));
    if(hz<=0)hz=m.downlink_hz;
    const Strip* previous=nullptr;
    for(unsigned i=0;i<scale.count;++i) {
        const auto& s=scale.strips[i];
        if(hz<s.low||(hz==s.low&&steps<0)) {
            if(steps>0)return scale.point(m,s,s.low);
            return previous?scale.point(m,*previous,previous->high):scale.point(m,s,s.low);
        }
        if(hz<s.high||(hz==s.high&&steps<0)) {
            if(s.kind!=Mark::tuning)return scale.point(m,s,hz);
            // Preserve the starting offset from the grid, even on a wide
            // strip. Stop at its edge before visiting a separate segment.
            auto next=scale.point(m,s,std::clamp(hz+100.*steps,s.low,s.high));
            next.relative=true;
            return next;
        }
        previous=&s;
    }
    if(previous)return scale.point(m,*previous,previous->high);
    return {};
}

std::string satellite_scale_hover(const Mode& m,unsigned x,unsigned width,bool compact,ScaleWindows windows) {
    if(x>=width||width>max_extent)return {};
    const Scale scale(m,static_cast<int>(width));
    const auto p=scale.pick(m,static_cast<int>(x));
    if(!p)return {};
    std::string text="DL "+mhz(p->downlink_hz);
    if(p->uplink_hz>0)text+=(compact?" · UL ":" MHz · UL ")+mhz(p->uplink_hz);
    text+=" MHz";
    if(windows.matrix&&(p->mark==Mark::matrix||p->mark==Mark::tuning)) {
        const auto& w=*windows.matrix;
        const auto* strip=scale.find(p->downlink_hz);
        const double raw=strip?strip->frequency(static_cast<int>(x)):p->downlink_hz;
        if((raw>=w.low_hz&&raw<=w.high_hz)||
           (p->downlink_hz>=w.low_hz&&p->downlink_hz<=w.high_hz)) {
            char radius[48];
            std::snprintf(radius,sizeof radius,"%.2f",w.radius_hz);
            text+=w.forecast?" · Matrix forecast":" · Matrix";
            text+=" ±"+std::string(radius)+" Hz";
            if(m.norad==24278)text+=" · SSB/CW only";
            else if(!compact)text+=" · FSK "+mhz(w.low_hz)+"–"+mhz(w.high_hz)+" MHz";
            return text;
        }
    }
    if(p->mark==Mark::tuning&&scale.ft&&windows.ft_search_hz) {
        const auto [low,high]=*windows.ft_search_hz;
        const auto* strip=scale.find(p->downlink_hz);
        const double raw=strip?strip->frequency(static_cast<int>(x)):p->downlink_hz;
        if(std::isfinite(low)&&std::isfinite(high)&&low<=high&&raw>=low&&raw<=high) {
            const double dial=windows.ft_dial_hz.value_or(scale.dial);
            char offset[40];
            std::snprintf(offset,sizeof offset,"%+.0f",raw-dial);
            text+=" · FT search "+std::string(offset)+" Hz from FT dial";
            if(!compact)text+=" · "+mhz(low)+"–"+mhz(high)+" MHz";
            return text;
        }
    }
    if(p->mark==Mark::tuning&&scale.ft) {
        const double dial=windows.ft_dial_hz.value_or(scale.dial);
        const double audio=p->downlink_hz-dial;
        if(audio>=0&&audio<=legacy::ftx_search_high_hz) {
            text+=windows.ft_dial_hz?" · FT search":" · FT preview";
            if(scale.ft_rx)text+=" · RX only";
            if(!compact)text+=audio>=satellite::usb_low_hz&&audio<=satellite::usb_high_hz?
                " · modeled USB passband":" · outside modeled USB";
            return text;
        }
    }
    if(compact) {
        switch(p->mark) {
        case Mark::ft:return text+(scale.ft_rx?" · FT RX only":" · FT4/FT8");
        case Mark::matrix:return text+(m.norad==24278?" · Reference":" · Matrix");
        case Mark::auxiliary:case Mark::beacon:return text+" · Beacon RX only";
        case Mark::fm:return text+" · FM";
        case Mark::tuning:
            for(const auto& z:zones(m))
                if(p->downlink_hz<=zone_end(m,z))return text+" · "+std::string(z.text);
        }
        return text;
    }
    text+=" · nominal RF";
    switch(p->mark) {
    case Mark::ft:
        return text+" · FT4/FT8 preset · USB "+mhz(scale.dial)+" MHz"+(scale.ft_rx?" · RX only":"");
    case Mark::matrix:
        return text+(m.norad==24278?" · Matrix reference only · SSB/CW relay":" · Matrix Auto");
    case Mark::auxiliary:return text+" · auxiliary reference · RX only";
    case Mark::beacon:return text+" · beacon · RX only";
    case Mark::fm:return text+" · FM voice";
    case Mark::tuning:
        for(const auto& z:zones(m))
            if(p->downlink_hz<=zone_end(m,z))return text+" · "+std::string(z.hint);
    }
    return text;
}

BitmapSource fixed_channel_scale(std::string name,ScalePoint nominal,std::optional<ScalePoint> predicted) {
    // The shared glyph atlas holds printable ASCII only.
    std::erase_if(name,[](unsigned char c){return c<32||c>126;});
    return BitmapSource([name=std::move(name),nominal,predicted](const BitmapRequest& req,const BitmapSink& sink,bool color) {
        if(!req.width||!req.height||req.width>max_extent||req.height>max_extent)return;
        const int w=static_cast<int>(req.width),h=static_cast<int>(req.height);
        Drawing d(h,w,req.monochrome);
        if(w<376||h<36)d.font=framebuffer::font::sizes[0];
        const int spacing=d.font.advance;
        const bool show_name=w>=spacing*(int(name.size())+40);
        const int left=show_name?spacing*int(name.size())+14:0;
        if(show_name) {
            d.label(0,true,0,left,name,cyan);
            d.label(0,false,0,left,"Doppler",muted);
        }
        // Hold the scale fixed at ±30 ppm so motion remains visible at
        // culmination. The two paths have opposite Doppler signs.
        const int strip=std::min(w,left+spacing*32+8);
        const auto row=[&](bool up,double center,double shifted) {
            const int top=up?0:d.mid,bottom=up?d.mid:h;
            d.box(left,top,strip,bottom-1,up?0x20314f:0x16404c);
            const std::string tag=up?"UL ":"DL ";
            const auto value=tag+mhz(center)+(predicted?" > "+mhz(shifted):" nominal")+" MHz";
            if(!d.label(left,up,left,strip,value,ink))
                d.label(left,up,left,strip,tag+mhz(shifted),ink);
            if(w-strip<18||center<=0||!std::isfinite(shifted))return;
            const int mid=(strip+w)/2;
            d.box(strip+3,(top+bottom)/2,w-3,(top+bottom)/2+1,muted);
            d.box(mid,top+1,mid+1,bottom-1,cyan);
            if(predicted) {
                const double offset=std::clamp((shifted-center)/(center*30e-6),-1.,1.);
                const int x=mid+int(std::lround(offset*((w-strip)/2-4)));
                d.box(x-1,top+2,x+2,bottom-2,amber);
            }
        };
        const auto tuned=predicted.value_or(nominal);
        row(true,nominal.uplink_hz,tuned.uplink_hz);
        row(false,nominal.downlink_hz,tuned.downlink_hz);
        d.paint(req,sink,color);
    });
}

BitmapSource satellite_scale(const Mode& m,double downlink_hz,ScaleWindows windows) {
    return BitmapSource([m,downlink_hz,windows](const BitmapRequest& req,const BitmapSink& sink,bool color) {
        if(!req.width||!req.height||req.width>max_extent||req.height>max_extent)return;
        const Scale scale(m,static_cast<int>(req.width));
        Drawing drawing(static_cast<int>(req.height),static_cast<int>(req.width),req.monochrome);
        for(unsigned i=0;i<scale.count;++i)drawing.strip(m,scale,scale.strips[i],windows);
        if(const auto* s=scale.find(downlink_hz))drawing.cursor=s->x(downlink_hz);
        drawing.paint(req,sink,color);
    });
}
}
