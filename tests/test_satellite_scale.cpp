#include "../src/gui/satellite_scale.hpp"
#include "../src/gui/matrix/satellite_link.hpp"
#include "datapump/legacy/frequencies.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump;
using namespace datapump::gui;
namespace {
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
BitmapImage render(const BitmapSource& source,unsigned w,unsigned h,PixelFormat format,bool tiled) {
    BitmapImage image(w,h,format);
    const auto draw=[&](PixelRect damage) {
        BitmapRequest request{w,h,damage,1,format==PixelFormat::mono1,format==PixelFormat::rgb24};
        source.paint(request,[&](unsigned x,unsigned y,PixelBlock b) {
            check(x>=damage.x&&y>=damage.y&&x+b.width<=damage.x+damage.width&&
                  y+b.height<=damage.y+damage.height,"paint outside damage");
            check((format==PixelFormat::rgb24)==(b.format==PixelFormat::rgb24),"color mode");
            image.blit(x,y,b);
        });
    };
    if(!tiled)draw({0,0,w,h});
    else for(unsigned y=0;y<h;y+=19)for(unsigned x=0;x<w;x+=157)
        draw({x,y,std::min(157u,w-x),std::min(19u,h-y)});
    return image;
}

void check_points(const satellite::Mode& m,unsigned width) {
    bool ft=false,matrix=false,primary=false,aux=false,gap=false,mid=false,top=false;
    double last=0;
    for(unsigned x=0;x<width;++x) {
        const auto point=satellite_scale_pick(m,x,width);
        const auto hover=satellite_scale_hover(m,x,width);
        if(!point) {gap=true;check(hover.empty(),"gap has hover");continue;}
        const auto& p=*point;
        check(p.downlink_hz>=last,"non-monotone sweep");
        last=p.downlink_hz;
        check(hover.find("DL ")!=std::string::npos&&hover.find(" MHz")!=std::string::npos,
              "missing absolute downlink");
        check((hover.find("UL ")!=std::string::npos)==(p.uplink_hz!=0),"missing or spurious uplink");
        if(p.mark==ScaleMark::fm) {
            check(m.fm_only&&p.uplink_hz==(m.norad==25544?145990000.:145850000.),"FM pairing");
            continue;
        }
        if(p.mark==ScaleMark::beacon||p.mark==ScaleMark::auxiliary) {
            check(p.uplink_hz==0,"beacon cannot have an uplink");
            primary|=p.downlink_hz==m.beacon_hz;
            mid|=p.downlink_hz==10489750000.;
            top|=p.downlink_hz==10490000000.;
            if(p.mark==ScaleMark::auxiliary) {
                check(p.downlink_hz==m.auxiliary_beacon_hz,"wrong auxiliary channel");
                aux=true;
            }
            continue;
        }
        const auto dl=p.downlink_hz-m.downlink_hz;
        check(!m.receive_only()&&std::abs(dl)<=m.bandwidth_hz/2,"point outside relay");
        check(p.uplink_hz==m.uplink_hz+(m.inverting?-dl:dl),"translation sense");
        if(p.mark==ScaleMark::ft) {
            ft=true;
            const auto presets=legacy::frequencies();
            const auto it=std::find_if(presets.begin(),presets.end(),[&](const auto& f) {
                return f.satellite_norad==m.norad&&f.profile==legacy::Mode::ft4&&
                    static_cast<double>(f.dial_hz)+f.audio_hz==p.downlink_hz;
            });
            check(it!=presets.end()&&it->receive_only==(hover.find("RX only")!=std::string::npos),
                  "wrong FT dial, tone offset or receive-only status");
            if(m.norad==44909)
                check(hover.find("DL 435.613500 MHz")!=std::string::npos&&
                      hover.find("UL 145.991500 MHz")!=std::string::npos&&
                      hover.find("435.612000 MHz")!=std::string::npos,"RS-44 RF and dial");
        }
        if(p.mark==ScaleMark::matrix) {
            matrix=true;
            check(p.uplink_hz==m.uplink_hz+matrix_ui::matrix_channel(m).offset_hz,
                  "Matrix mark disagrees with scheduler");
        }
    }
    check(ft==!m.receive_only()&&matrix==!m.receive_only(),"missing or unexpected rendezvous");
    check(primary==(m.beacon_hz>0)&&aux==(m.auxiliary_beacon_hz>0),"missing reference pad");
    if(!m.receive_only())check(gap,"linear display should have separate reference pads");
    if(m.norad==43700)check(mid&&top,"QO-100 reference pads");
}

void check_wheel(const satellite::Mode& m) {
    check(!satellite_scale_step(m,std::numeric_limits<double>::quiet_NaN(),1)&&
          !satellite_scale_step(m,m.downlink_hz,0),"invalid wheel inputs");
    if(m.norad==27607) {
        const auto other=satellite_scale_step(m,m.downlink_hz,1);
        check(other&&other->mark==ScaleMark::fm&&other->downlink_hz==436800000&&
              other->uplink_hz==145850000,"SO-50 alternate receive");
    }
    if(m.norad==43700) {
        const auto mid=satellite_scale_step(m,10489745000.,1);
        const auto next=satellite_scale_step(m,10489750000.,1);
        check(mid&&mid->mark==ScaleMark::beacon&&mid->uplink_hz==0&&next&&
              next->downlink_hz==10489755000.&&next->uplink_hz==2400255000.,
              "QO-100 wheel crosses a protected reference");
    }
    if(m.receive_only())return;
    const auto known=m.uplink_hz+matrix_ui::matrix_channel(m).offset_hz;
    const double center=m.downlink_hz+(m.inverting?-1:1)*(known-m.uplink_hz);
    const auto up=satellite_scale_step(m,center,2);
    check(up&&up->downlink_hz==center+200&&up->uplink_hz==known+(m.inverting?-200:200),
          "wheel direction or pairing");
    const auto back=satellite_scale_step(m,up->downlink_hz,-2);
    check(back&&back->mark==ScaleMark::matrix&&back->uplink_hz==known,"wheel round-trip");
}

void check_grid() {
    satellite::Mode m{999999,"Test",145000000.,1000000.,2000.,true,0.,""};
    const auto fine=satellite_scale_pick(m,10,121);
    const auto coarse=satellite_scale_pick(m,10,120);
    check(fine&&fine->downlink_hz==999150.&&coarse&&coarse->downlink_hz==999200.,
          "grid should switch at three pixels per 50 Hz");
    const auto up=satellite_scale_step(m,999100.,1,121);
    const auto wide=satellite_scale_step(m,999100.,1,120);
    const auto down=satellite_scale_step(m,999123.5,-1,121);
    check(up&&up->downlink_hz==999150.&&wide&&wide->downlink_hz==999200.&&
          down&&down->downlink_hz==999100.,"wheel grid or off-grid direction");
    const auto exact=satellite_scale_at(m,999123.5);
    check(exact&&exact->downlink_hz==999123.5&&exact->uplink_hz==145000876.5,
          "exact lookup must preserve the requested frequency and inversion");
    check(!satellite_scale_at(m,998999.)&&!satellite_scale_at(m,1001001.)&&
          !satellite_scale_at(m,std::numeric_limits<double>::infinity())&&
          !satellite_scale_step(m,999100.,1,0),"invalid lookup or width");
}

void check_references() {
    for(const auto& m:satellite::catalog()) {
        if(m.beacon_hz>0)check(!satellite_scale_at(m,m.beacon_hz),"beacon accepted as relay");
        if(m.auxiliary_beacon_hz>0)
            check(!satellite_scale_at(m,m.auxiliary_beacon_hz),"auxiliary accepted as relay");
        if(m.receive_only())check(!satellite_scale_at(m,m.downlink_hz),"receive-only lookup");
        if(m.norad==43700)
            check(!satellite_scale_at(m,10489747500.)&&!satellite_scale_at(m,10489750000.)&&
                  !satellite_scale_at(m,10489752500.),"protected QO-100 gap lookup");
    }
}

void check_preset_snap() {
    const auto& rs=satellite::catalog().front();
    for(const unsigned width:{640u,4000u}) {
        unsigned ft=0,matrix=0;
        for(unsigned x=0;x<width;++x) {
            const auto p=satellite_scale_pick(rs,x,width);
            if(!p)continue;
            if(p->mark==ScaleMark::ft) {
                ++ft;
                check(p->downlink_hz==435613500.&&
                      satellite_scale_hover(rs,x,width).find("435.613500 MHz")!=std::string::npos,
                      "FT snap and hover must agree across the entire preset");
            } else if(p->mark==ScaleMark::matrix)++matrix;
            else if(p->mark==ScaleMark::tuning)
                check(std::fmod(p->downlink_hz,width==640?100.:50.)==0,"Off-grid passband click");
        }
        check(ft>=13&&matrix>=13,"The grid narrowed the FT or Matrix preset snap zone");
    }
    const auto& jo=satellite::catalog()[1];
    unsigned ft=0;
    for(unsigned x=0;x<4000;++x) {
        const auto p=satellite_scale_pick(jo,x,4000);
        if(p&&p->mark==ScaleMark::ft)++ft;
    }
    check(ft>=29,"Preset lost its wider reach on a high-resolution JO-97 strip");
}
}

int main() try {
    check_grid();
    check_references();
    check_preset_snap();
    for(const auto& m:satellite::catalog()) {
        check(!satellite_scale_pick(m,0,0)&&!satellite_scale_pick(m,512,512),"outside bar");
        for(const unsigned width:{257,641})check_points(m,width);
        check_wheel(m);
        const auto source=satellite_scale(m,m.downlink_hz);
        for(auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1}) {
            const unsigned h=format==PixelFormat::gray8?20:38;
            const auto full=render(source,653,h,format,false);
            check(full.pixels()==render(source,653,h,format,true).pixels(),"inconsistent tiled repaint");
            check(full.pixels()!=render(satellite_scale(m,0),653,h,format,false).pixels(),
                  "current tuning needle missing");
        }
    }
    std::cout<<"Satellite scale checks passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
