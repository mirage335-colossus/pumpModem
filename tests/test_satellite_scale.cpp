#include "../src/gui/satellite_scale.hpp"
#include "../src/gui/legacy/ft_calibration_quality.hpp"
#include "../src/gui/matrix/satellite_link.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/satellite/if_acquisition.hpp"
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
            check(m.fm_only&&p.uplink_hz==(m.norad==25544?145990000.:m.norad==101101?145925000.:145850000.),"FM pairing");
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
        check(p.uplink_hz==m.uplink_hz+(m.inverting?-dl:dl)&&
              satellite_uplink_coordinate(m,p.uplink_hz)==p.downlink_hz,"translation sense");
        if(p.mark==ScaleMark::ft) {
            ft=true;
            const auto presets=legacy::frequencies();
            const double placement=m.norad==44909?900.:m.norad==43803?-1200.:0.;
            for(const auto profile:{legacy::Mode::ft4,legacy::Mode::ft8}) {
                const auto it=std::find_if(presets.begin(),presets.end(),[&](const auto& f) {
                    return f.satellite_norad==m.norad&&f.profile==profile&&f.audio_hz==1500&&
                        static_cast<double>(f.dial_hz)+f.audio_hz+placement==p.downlink_hz;
                });
                check(it!=presets.end()&&it->receive_only==(hover.find("RX only")!=std::string::npos),
                      "wrong FT dial, tone offset or receive-only status");
            }
            if(m.norad==44909)
                check(hover.find("DL 435.614400 MHz")!=std::string::npos&&
                      hover.find("UL 145.990600 MHz")!=std::string::npos&&
                      hover.find("435.612900 MHz")!=std::string::npos,"RS-44 RF and dial");
            if(m.norad==43803)
                check(hover.find("DL 145.857300 MHz")!=std::string::npos&&
                      hover.find("UL 435.117700 MHz")!=std::string::npos&&
                      hover.find("145.855800 MHz")!=std::string::npos,"JO-97 RF and dial");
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
    check(back&&back->mark==ScaleMark::tuning&&back->downlink_hz==center&&back->uplink_hz==known,
          "wheel round-trip recalled Matrix instead of tuning");
}

void check_together_path() {
    check(satellite_scale_path(10,40)==ScalePath::downlink&&
          satellite_scale_path(13,40)==ScalePath::together&&
          satellite_scale_path(26,40)==ScalePath::together&&
          satellite_scale_path(27,40)==ScalePath::uplink,
          "central third did not select coordinated tuning");
    check(satellite_scale_path(1,3)==ScalePath::together&&
          satellite_scale_path(0,3)==ScalePath::downlink&&
          satellite_scale_path(2,3)==ScalePath::uplink,
          "small tuner did not retain a center pixel");
    const auto& rs44=satellite::catalog()[0];
    const double current_down=435636500.,current_up=145969000.;
    const auto next=satellite_scale_together_uplink(rs44,current_down,current_up,current_down+500.);
    check(next&&*next==current_up-500.&&
          satellite_uplink_coordinate(rs44,*next)==satellite_uplink_coordinate(rs44,current_up)+500.,
          "inverting relay did not move both needle centers together");
    check(!satellite_scale_together_uplink(rs44,current_down,current_up,
          current_down+rs44.bandwidth_hz+500.),
          "coordinated move escaped the uplink passband");
    check(satellite_scale_together_uplink(rs44,current_down,0.,current_down+500.)==0.,
          "listen-only move invented a reciprocal uplink");
    const auto it=std::ranges::find_if(satellite::catalog(),[](const auto& mode) {
        return !mode.receive_only()&&!mode.fm_only&&!mode.inverting;
    });
    check(it!=satellite::catalog().end(),"no noninverting linear relay");
    const double down=it->downlink_hz,up=it->uplink_hz;
    const auto noninverting=satellite_scale_together_uplink(*it,down,up,down+100.);
    check(noninverting&&*noninverting==up+100.,
          "noninverting relay did not move both needle centers together");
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
    check(up&&up->downlink_hz==999200.&&wide&&wide->downlink_hz==999200.&&
          down&&down->downlink_hz==999023.5,"wheel step depended on width or rounded the starting offset");
    const auto edge=satellite_scale_step(m,999023.5,-1,121);
    check(edge&&edge->downlink_hz==999000.,"wheel skipped past a passband edge");
    const auto& rs=satellite::catalog().front();
    for(unsigned width:{320u,4000u})for(double marker:{435614400.,435636000.}) {
        for(int direction:{-1,1}) {
            const auto land=satellite_scale_step(rs,marker-direction*100.,direction,width);
            const auto cross=satellite_scale_step(rs,marker-direction*37.,direction,width);
            check(land&&land->downlink_hz==marker&&land->mark==ScaleMark::tuning&&
                  cross&&cross->downlink_hz==marker+direction*63.&&cross->mark==ScaleMark::tuning,
                  "wheel recalled or snapped to a preset");
        }
    }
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
                check(p->downlink_hz==435614400.&&
                      satellite_scale_hover(rs,x,width).find("435.614400 MHz")!=std::string::npos,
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

void check_ft_window() {
    auto rs=satellite::catalog().front();
    rs.beacon_hz=0; // 60 kHz continuous strip at 10 Hz per pixel
    const auto preview=render(satellite_scale(rs,0),6001,64,PixelFormat::gray8,false);
    const auto swept=render(satellite_scale(rs,0,{435622900.}),6001,64,PixelFormat::gray8,true);
    const auto level=[](const BitmapImage& im,int x) {return im.pixels()[6001+x];};
    const auto background=level(preview,100),outer=level(preview,300),inner=level(preview,400);
    check(background<outer&&outer<inner,"FT shading should distinguish USB and wider decoder coverage");
    check(satellite_scale_hover(rs,310,6001).find("outside modeled USB")!=std::string::npos&&
          satellite_scale_hover(rs,1350,6001,false,{435622900.}).find("FT search")!=std::string::npos,
          "FT hover lost the preview skirt or current search window");
    for(int x=0;x<=6000;++x) {
        const auto expected=[&](int dial) {
            if(x>=dial+30&&x<=dial+270)return inner;
            if(x>=dial&&x<=dial+390)return outer;
            return background;
        };
        check(level(preview,x)==expected(290)&&level(swept,x)==expected(1290),
              "FT shading did not follow the nominal USB dial or the search limits");
    }
    ScaleWindows wide{435622900.,{},{}};
    wide.ft_search_hz=std::pair{435616900.,435628900.};
    const auto nearest_x=[&](double hz) {
        unsigned best=0;double error=std::numeric_limits<double>::infinity();
        for(unsigned x=0;x<=6000;++x) {
            const auto point=satellite_scale_pick(rs,x,6001);
            if(point&&std::abs(point->downlink_hz-hz)<error) {
                best=x;error=std::abs(point->downlink_hz-hz);
            }
        }
        return best;
    };
    const auto near_low=nearest_x(435617100.);
    const auto near_high=nearest_x(435628700.);
    const auto outside=nearest_x(435615900.);
    const auto low_hint=satellite_scale_hover(rs,near_low,6001,false,wide);
    const auto high_hint=satellite_scale_hover(rs,near_high,6001,true,wide);
    check(low_hint.find("FT search -")!=low_hint.npos&&low_hint.find("435.616900")!=low_hint.npos&&
          high_hint.find("FT search +")!=high_hint.npos&&
          satellite_scale_hover(rs,outside,6001,false,wide).find("FT search")==std::string::npos,
          "wide Legacy FT hover lost actual search bounds or signed virtual-dial offset");
    const auto narrow=render(satellite_scale(rs,0),6001,64,PixelFormat::gray8,false);
    const auto expanded=render(satellite_scale(rs,0,wide),6001,64,PixelFormat::gray8,false);
    check(narrow.pixels()!=expanded.pixels()&&
          render(satellite_scale(rs,0,wide),6001,64,PixelFormat::gray8,false).pixels()==expanded.pixels(),
          "wide Legacy FT bounds were not drawn consistently");
}

void check_split_needle() {
    auto rs=satellite::catalog().front();
    rs.beacon_hz=0; // 100 Hz per pixel, with the FT and Matrix marks at 44 and 260.
    constexpr unsigned w=601,h=39;
    const auto ft=satellite_scale_pick(rs,45,w);
    const auto matrix=satellite_scale_pick(rs,259,w);
    check(ft&&matrix&&ft->mark==ScaleMark::ft&&matrix->mark==ScaleMark::matrix&&
          ft->downlink_hz==435614400.&&matrix->uplink_hz==145969000.,"split snap anchors");
    const auto at=satellite_uplink_coordinate(rs,matrix->uplink_hz);
    const auto step=satellite_scale_step(rs,at,1,w);
    check(step&&step->uplink_hz==matrix->uplink_hz-100.,"uplink wheel direction on an inverting relay");
    check(!satellite_uplink_coordinate(rs,0.)&&!satellite_uplink_coordinate(rs,rs.uplink_hz+30001.)&&
          !satellite_uplink_coordinate(rs,std::numeric_limits<double>::quiet_NaN()),
          "invalid uplink acquired a tuning coordinate");

    const ScaleWindows split{.uplink_hz=matrix->uplink_hz};
    const auto source=satellite_scale(rs,ft->downlink_hz,split);
    const auto image=render(source,w,h,PixelFormat::gray8,false);
    const auto tip=[&](const BitmapImage& im,unsigned x,bool top) {
        return im.pixels()[(top?0:h-1)*w+x]>180;
    };
    check(tip(image,44,true)&&!tip(image,44,false)&&!tip(image,260,true)&&tip(image,260,false),
          "downlink and uplink tips did not follow their own snapped positions");
    const auto off=render(satellite_scale(rs,ft->downlink_hz,{.uplink_hz=0.}),w,h,PixelFormat::gray8,false);
    check(tip(off,44,true)&&!tip(off,44,false),"receive-only tuning drew an uplink");
    for(auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1}) {
        check(render(source,w,h,format,false).pixels()==render(source,w,h,format,true).pixels(),
              "split needle moved during partial repaint");
        const auto joined=render(satellite_scale(rs,matrix->downlink_hz,split),w,h,format,false);
        check(joined.pixels()==render(satellite_scale(rs,matrix->downlink_hz),w,h,format,false).pixels(),
              "snapping back to the paired marker did not reunite the needle");
        check(joined.pixels()!=render(satellite_scale(rs,matrix->downlink_hz+37.,split),w,h,format,false).pixels(),
              "split of less than one pixel was indistinguishable from paired tuning");
    }
    const auto hint=satellite_scale_hover(rs,260,w,true,split,at+100.);
    check(hint.find("DL 435.636100")!=hint.npos&&hint.find("UL 145.969000")!=hint.npos&&
          hint.find("+100 Hz")!=hint.npos,"split advisory lost the tuned pair or signed correction");
}

void check_matrix_window() {
    auto rs=satellite::catalog().front();
    rs.beacon_hz=0;
    // 10 Hz/px and a manually displaced center. The positive and negative
    // tone extents of an even-sized profile differ by one tone.
    ScaleWindows view;
    view.matrix=MatrixScaleSearch{435625000.,300.,435623700.,435626237.5,false};
    const auto source=satellite_scale(rs,0,view);
    const auto im=render(source,6001,64,PixelFormat::gray8,false);
    check(render(source,6001,64,PixelFormat::gray8,true).pixels()==im.pixels(),"tiled Matrix bounds");
    const auto row=[&](int x){return im.pixels()[2*6001+x];};
    check(row(1369)<row(1370)&&row(1370)==row(1469)&&row(1469)<row(1470)&&
          row(1470)==row(1530)&&row(1531)==row(1624)&&row(1624)>row(1625),
          "Matrix carrier search and outer tone range have wrong edges");
    const auto hint=satellite_scale_hover(rs,1500,6001,false,view);
    check(hint.find("Matrix ±300.00 Hz")!=hint.npos&&hint.find("435.623700")!=hint.npos&&
          hint.find("435.626238")!=hint.npos,"Matrix search hover lacks nominal bounds");
    view.matrix->forecast=true;
    check(satellite_scale_hover(rs,1500,6001,true,view).find("forecast")!=std::string::npos&&
          render(satellite_scale(rs,0,view),6001,64,PixelFormat::gray8,false).pixels()!=im.pixels(),
          "Matrix forecast looks like an applied search");
    // An active Legacy IF window can overlap Matrix even when the narrow
    // FT preview is elsewhere. Keep both intervals visible on that column.
    view.ft_search_hz=std::pair{435618000.,435627000.};
    const auto both=render(satellite_scale(rs,0,view),6001,64,PixelFormat::gray8,true);
    view.matrix.reset();
    const auto only_if=render(satellite_scale(rs,0,view),6001,64,PixelFormat::gray8,false);
    check(both.pixels()[2*6001+1500]==only_if.pixels()[2*6001+1500]&&
          both.pixels()[17*6001+1500]!=only_if.pixels()[17*6001+1500],
          "overlap hid the IF coverage or the Matrix forecast");
    // Neither search may color the protected gap or any beacon pad.
    const auto& qo=satellite::catalog()[2];
    const ScaleWindows clipped{10489744000.,{},MatrixScaleSearch{10489745000.,300.,10489743800.,10489746200.,false}};
    const auto before=render(satellite_scale(qo,0),2000,48,PixelFormat::gray8,false);
    const auto after=render(satellite_scale(qo,0,clipped),2000,48,PixelFormat::gray8,true);
    bool changed=false;
    for(unsigned x=0;x<2000;++x) {
        if(before.pixels()[2000+x]==after.pixels()[2000+x])continue;
        const auto p=satellite_scale_pick(qo,x,2000);
        check(p&&p->uplink_hz>0,"search crossed a QO-100 gap or beacon");
        changed=true;
    }
    check(changed,"QO-100 search disappeared instead of clipping at band edge");
}

void check_acquisition(const satellite::Mode& m) {
    constexpr unsigned width=1301;
    ScaleWindows wide{.wide_if=true};
    const double low=m.norad==43700?10489505000.:m.downlink_hz-m.bandwidth_hz/2;
    const double high=m.norad==43700?10489990000.:m.downlink_hz+m.bandwidth_hz/2;
    const auto rx=[&](double hz) {
        const auto p=satellite_scale_at(m,hz,wide);
        return p&&p->mark==ScaleMark::receive&&p->downlink_hz==hz&&p->uplink_hz==0;
    };
    for(bool centered:{false,true}) {
        const auto a=satellite::if_acquisition(m,0.,6000.,centered,m.beacon_only);
        check(rx(low+a.shift_hz+a.band.low-a.band.half_span)&&
              rx(high+a.shift_hz+a.band.high+a.band.half_span),
              "IF acquisition or outer occupied tones are missing");
    }
    for(int direction:{-1,1}) {
        const double edge=direction<0?low:high;
        const auto step=satellite_scale_step(m,edge,direction,width,wide);
        check(step&&step->relative&&step->downlink_hz==edge+direction*100.&&
              step->mark==ScaleMark::receive&&step->uplink_hz==0&&rx(step->downlink_hz),
              "wheel cannot enter a receive-only shoulder");
        const auto back=satellite_scale_step(m,step->downlink_hz,-direction,width,wide);
        check(back&&back->relative&&back->downlink_hz==edge&&
              back->mark==(m.receive_only()?ScaleMark::receive:ScaleMark::tuning)&&
              (back->uplink_hz==0)==m.receive_only(),"wheel snapped or lost a valid paired channel");
        check(!satellite_scale_at(m,edge+direction*100.),"ordinary AF acquired IF shoulders");
    }
    if(m.norad==43700) {
        for(double hz:{10489747500.,10489750000.,10489752500.})
            check(!satellite_scale_at(m,hz,wide),"IF tuning crossed the protected center gap");
    }
    ScaleWindows active=wide;
    active.ft_search_hz=std::pair{low-2500.,low+500.};
    active.matrix=MatrixScaleSearch{high,1000.,high-1500.,high+1500.,false};
    double last=0;
    bool below=false,above=false,ft=false,matrix=false,beacon=false,fm=false,aux=false;
    for(unsigned x=0;x<width;++x) {
        const auto p=satellite_scale_pick(m,x,width,wide);
        const auto moving=satellite_scale_pick(m,x,width,active);
        check(bool(p)==bool(moving),"a live search moved a strip gap");
        if(!p)continue;
        check(p->downlink_hz==moving->downlink_hz&&p->mark==moving->mark&&p->downlink_hz>=last,
              "an active search moved the axis or duplicated frequencies");
        last=p->downlink_hz;
        ft|=p->mark==ScaleMark::ft;
        matrix|=p->mark==ScaleMark::matrix;
        beacon|=p->mark==ScaleMark::beacon;
        fm|=p->mark==ScaleMark::fm;
        aux|=p->mark==ScaleMark::auxiliary;
        if(p->mark!=ScaleMark::receive)continue;
        const auto text=satellite_scale_hover(m,x,width,false,active);
        check(p->uplink_hz==0&&rx(p->downlink_hz)&&text.find("UL ")==text.npos&&
              text.find("RX only")!=text.npos,"side selection advertised an uplink or lost exact tuning");
        below|=p->downlink_hz<low;
        above|=p->downlink_hz>high;
    }
    check(below&&above&&ft==!m.receive_only()&&matrix==!m.receive_only()&&beacon==(m.beacon_hz!=0)&&
          aux==(m.auxiliary_beacon_hz!=0)&&fm==m.fm_only,"expanded scale lost an edge or preset");
    const auto side=satellite_scale(m,high+1000.,active);
    const auto painted=render(side,width,40,PixelFormat::gray8,true);
    check(painted.pixels()==render(side,width,40,PixelFormat::gray8,false).pixels()&&
          painted.pixels()!=render(satellite_scale(m,0.,active),width,40,PixelFormat::gray8,false).pixels(),
          "off-band needle missing or damage-dependent");
}

void check_displaced_search() {
    const auto& ao=satellite::catalog()[5];
    const ScaleWindows fixed{.wide_if=true};
    ScaleWindows active=fixed;
    const auto a=satellite::if_acquisition(ao,0.,6000.,false);
    const double center=ao.downlink_hz+ao.bandwidth_hz/2+a.shift_hz;
    const double end=center+a.band.high+a.band.half_span;
    active.matrix=MatrixScaleSearch{center,a.band.high,center+a.band.low-a.band.half_span,end,false};
    constexpr unsigned width=1201;
    const auto before=render(satellite_scale(ao,0.,fixed),width,40,PixelFormat::gray8,false);
    const auto after=render(satellite_scale(ao,0.,active),width,40,PixelFormat::gray8,false);
    const auto p=satellite_scale_pick(ao,width-1,width,active);
    const auto hint=satellite_scale_hover(ao,width-1,width,false,active);
    check(p&&p->downlink_hz==end&&p->mark==ScaleMark::receive&&!satellite_scale_at(ao,end+1,active)&&
          hint.find("Matrix ±6000.00 Hz")!=hint.npos&&hint.find("RX only")!=hint.npos&&
          before.pixels()[width*2-1]!=after.pixels()[width*2-1],
          "AO-73 displaced acquisition edge not painted and selectable");
    const auto& cw=satellite::catalog()[8];
    ScaleWindows monitor=fixed;
    monitor.ft_search_hz=std::pair{cw.downlink_hz-6000.,cw.downlink_hz+6000.};
    const auto label=satellite_scale_hover(cw,180,width,false,monitor);
    check(label.find("IF search")!=label.npos&&label.find("FT ")==label.npos&&
          render(satellite_scale(cw,0.,fixed),width,40,PixelFormat::gray8,false).pixels()!=
          render(satellite_scale(cw,0.,monitor),width,40,PixelFormat::gray8,true).pixels(),
          "non-FT IF search mislabeled or missing");
    monitor.fast_search=true;
    const auto fast=satellite_scale_hover(cw,180,width,false,monitor);
    check(fast.find("Fast IF search")!=fast.npos&&fast.find("RX only")!=fast.npos&&
          satellite_scale_hover(cw,180,width,false,fixed).find("IF search")==fast.npos,
          "Fast active interval and unsearched receive-only region were indistinguishable");
}
}

int main() try {
    check_together_path();
    using datapump::gui::legacy_ui::detail::ft4_prediction_quality;
    const auto elements=satellite::builtin_elements();
    const satellite::Orbit jo(elements.at(43803)),rs(elements.at(44909));
    check(ft4_prediction_quality(rs,14*86400,false,10,25,24,180)&&
          !ft4_prediction_quality(rs,18*86400,false,10,25,24,180)&&
          !ft4_prediction_quality(rs.with_disagreement(1.),14*86400,false,10,25,24,180)&&
          !ft4_prediction_quality(rs,-86401,true,10,25,24,180)&&
          !ft4_prediction_quality(rs,14*86400,false,10,25,24,251),
          "extended FT4 listen window violated displacement, age or Doppler screen");
    check(ft4_prediction_quality(jo,3600,false,10,25,24,180),
          "fresh LEO FT4 calibration window was rejected");
    check(ft4_prediction_quality(jo,20*86400,true,10,25,24,180),
          "validated passive prediction could not extend stale elements");
    check(!ft4_prediction_quality(jo,8*86400,false,10,25,24,180)&&
          !ft4_prediction_quality(jo,3600,false,10,25,24,251)&&
          !ft4_prediction_quality(jo,3600,false,10,25,9,180),
          "stale, uncertain-Doppler or ending-below-horizon FT4 was admitted");
    check_grid();
    check_references();
    check_preset_snap();
    check_split_needle();
    check_ft_window();
    check_matrix_window();
    check_displaced_search();
    for(const auto& m:satellite::catalog()) {
        check_acquisition(m);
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
