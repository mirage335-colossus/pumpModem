// The satellite regenerates AX.25. Only the printable information bytes
// carry over, so compare fresh Bell 202 transmissions, never uplink PCM.
#include "tunnel_regenerated_field.hpp"
#include "tunnel_regenerated_screen.hpp"

#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "tunnel/rf_exciter.hpp"
#include "tunnel/sonate_history.hpp"
#include "tunnel/sonate_matched.hpp"

#include <iostream>
#include <random>

namespace {
using namespace datapump;
using namespace datapump::tunnel;
namespace sn=datapump::tunnel::sonate;
namespace study=datapump::tunnel::regenerated_test;
using study::Map;
using study::Metrics;
using study::detail::require;
using Complex=std::complex<float>;
using Values=std::array<unsigned,4>;
constexpr double tau=2*std::numbers::pi;
constexpr std::array<unsigned,5> boundary{10,32,53,75,96};
constexpr Map standard{'<','{','{','<'},two{'3','B','B','3'},four{39,'j','V','3'},
              band{'!','f','f','!'},asym{39,'e','t','<'},distance{'<','{','t','3'},
              tail{'3','e','.','3'};
constexpr std::array finalists{standard,two,four,band,asym,distance,tail};
constexpr std::array calls{"W5XYZ","N0CALL-7"};

// Retain all scheduled masks, whitening, signs, pilot and lane boundaries.
Bytes field(const Map& map,unsigned pilot,const Values& values) {
    auto bytes=sn::rapid_field(pilot,values);
    for(unsigned lane=0;lane<4;++lane) {
        unsigned prev=0;
        for(unsigned i=boundary[lane];i<boundary[lane+1];++i) {
            const auto flip=unsigned(bytes[i]==binary_alphabet()[1]);
            require(bytes[i]==binary_alphabet()[flip],"unexpected on-air alphabet");
            const auto next=prev^flip;
            bytes[i]=map[2*prev+next];
            prev=next;
        }
    }
    return bytes;
}

std::vector<Complex> rf(const study::Frame& frame,double deviation) {
    std::vector<Complex> out;
    out.reserve(frame.audio.size());
    double phase=0;
    for(float x:frame.audio)
        out.push_back(datapump::tunnel::detail::fm_sample(phase,x,deviation));
    return out;
}

void print(std::string_view stage,const Map& map,const Metrics& m) {
    std::cout<<stage<<' '<<std::string(map.begin(),map.end())<<" narrow "<<m.narrow_peak
             <<" stronger "<<m.strong_band<<" weaker "<<m.weak_band
             <<" imbalance "<<m.abs_imbalance<<" distance "<<m.separation
             <<" p10 "<<m.separation_p10<<'\n';
}

// Change just one byte. Earlier lanes, address, stuffing and pilot are
// identical in each pair, so all comparisons start at the same Bell phase.
Metrics holdout(const Map& map,unsigned count) {
    std::mt19937 random(653918);
    std::vector<Metrics> observations;
    for(unsigned i=0;i<count;++i) {
        unsigned pilot=random()%sn::slots;
        while(pilot==3||pilot==61||pilot==88||pilot==29)pilot=random()%sn::slots;
        Values a;
        for(auto& v:a)v=random()%256;
        const auto lane=i%4;
        auto b=a;
        b[lane]^=1+random()%255;
        const double phase=tau*(.237+random()%4096)/4096.;
        const double dev=std::array{1250.,1650.,1875.}[(i/4)%3];
        for(const auto* call:calls) {
            const auto x=study::regenerate(field(map,pilot,a),call,"DP0SNX",phase);
            const auto y=study::regenerate(field(map,pilot,b),call,"DP0SNX",phase);
            require(x.data_sample==y.data_sample&&x.initial_mark==y.initial_mark,
                    "regenerated headers diverged");
            const auto u=rf(x,dev),v=rf(y,dev);
            const auto start=x.data_sample+(boundary[lane]-10)*samples_per_character;
            const auto size=(boundary[lane+1]-boundary[lane])*samples_per_character;
            Metrics m;
            study::measure(m,std::span(u).subspan(start,size),std::span(v).subspan(start,size));
            require(m.strong_band>=m.weak_band&&m.narrow_peak<=m.strong_band&&
                    m.strong_band+m.weak_band<=m.separation+.0001,"invalid RF energy partition");
            observations.push_back(m);
        }
    }
    return study::summarize(observations);
}

void census(bool full) {
    const auto results=study::screen(full);
    require(results.size()==(full?7744:3),"incomplete regenerated alphabet screen");
    if(full) {
        const auto winner=[&](const char* objective,double Metrics::*member) {
            const auto& r=*std::ranges::max_element(results,{},[&](const auto& s){return s.metrics.*member;});
            print(objective,r.map,r.metrics);
        };
        winner("line",&Metrics::narrow_peak);
        winner("band",&Metrics::strong_band);
        winner("asymmetry",&Metrics::abs_imbalance);
        winner("distance",&Metrics::separation);
        winner("lower-tail",&Metrics::separation_p10);
    }
    for(const auto& map:finalists) {
        const auto it=std::ranges::find(results,map,&study::Scored::map);
        if(it!=results.end())print("screen",map,it->metrics);
        if(full||map==standard||map==four)print("holdout",map,holdout(map,full?192:4));
    }
}

void exact() {
    constexpr unsigned pilot=23;
    constexpr Values data{17,9,248,153};
    require(field(standard,pilot,data)==sn::rapid_field(pilot,data),"reference mapping changed");
    for(const auto& map:finalists) {
        std::array<bool,2> states{};
        for(const auto* call:calls) {
            const auto bytes=field(map,pilot,data);
            constexpr double initial=.337;
            const auto a=study::regenerate(bytes,call,"DP0SNX",initial);
            const auto b=study::regenerate(bytes,call,"DP0SNX",initial+tau/2);
            states[a.initial_mark]=true;
            const auto x=rf(a,1500.),y=rf(b,1500.);
            require(x.size()==y.size(),"audio phase changed frame length");
            for(unsigned n=0;n<x.size();++n)
                require(std::abs(x[n]-std::conj(y[n]))<.0002f,"polarity no longer swaps RF sides");
            std::array<Complex,sn::extent> z{};
            for(unsigned n=0;n<z.size();++n)z[n]=x[a.data_sample+4*n-4*sn::training];
            const auto ranks=sn::match_rapid_if(z,pilot,0.f,map);
            for(unsigned j=0;j<4;++j)
                require(ranks.lane[j].best()==data[j]&&ranks.half[j].best()==data[j]&&
                        ranks.character[j].best()==data[j],"regenerated RF lane decoding failed");
            if(map==standard) {
                // Exercise the live coherent IF acquisition without supplying
                // the tone state, phase, timing, RF center or a previous fit.
                for(double dev:{1100.,1500.,2000.}) {
                    DownlinkConfig config;
                    config.front_end=FrontEnd::if12;
                    config.add_noise=false;
                    config.spread=Spread::none;
                    config.rf_offset_hz=a.initial_mark?1070.:-1470.;
                    config.rf_drift_hz_s=6.;
                    config.deviation_hz=dev;
                    config.reply_delay_seconds=.26;
                    auto pcm=simulate_downlink(a.audio,config).samples;
                    pcm.resize(74880);
                    const auto result=sn::search_history(pcm,false,1.,pilot,sn::HistoryMode::coherent);
                    for(unsigned j=0;j<4;++j)
                        require(result.lanes[j].strong()&&result.lanes[j].value==data[j],
                                "coherent IF failed regenerated frame");
                }
            }
        }
        require(states[0]&&states[1],"framing did not exercise both entering NRZI states");
    }
    std::array<Complex,sn::extent> zero{};
    for(Map bad:{Map{'<','<','<','<'},Map{'<','{',0,'<'},Map{'<','{','{','G'}}) {
        try { (void)sn::match_rapid_if(zero,pilot,0.f,bad); }
        catch(const std::invalid_argument&) {continue;}
        throw std::runtime_error("invalid transition map accepted");
    }
}

// One sealed amateur page, fixed after generation to pair every noise draw
// and candidate against the exact same protected data. Receiver input below
// is restricted to the map, PCM, public UTC, IF mode and gap indication.
const Bytes message{'a','b','3','p','i'};
Bytes page() {
    constexpr std::array<std::uint8_t,sn::source_count> prefix{
        124,21,55,35,25,47,75,39,162,40,54,134,80,19,112,237,204,151,
        198,25,31,151,19,116,246,198,14,131,180,83,173,219,229,123,210,197,
        9,159,131,233,55,178,104,43,196,102,250,156,222,39,44,27,179,5};
    sn::Observations obs;
    for(unsigned i=0;i<prefix.size();++i)obs.at[i]=prefix[i];
    const auto decoded=sn::recover(obs,{},"0",sn::source_count);
    require(decoded&&decoded->message.bytes==message,"bad generated page fixture");
    return sn::encode(decoded->record);
}

void trial(const Map& map,int cn0,unsigned seed,unsigned replies) {
    const auto code=page();
    auto rx=sn::IfComparison::regenerated(map);
    unsigned admitted=0,verified=0,off=0;
    std::array<unsigned,3> correct{},total{};
    rx->trace([&](sn::Slot slot,std::string_view stage,unsigned lane,const sn::Decision& d) {
        if(stage=="match-pilot")++admitted;
        if(stage=="off-lane")++off;
        constexpr std::array label{"match-character","match-half","match-lane"};
        for(unsigned j=0;j<3;++j)if(stage==label[j]) {
            ++total[j];
            correct[j]+=d.value==code[sn::field_plan(slot,sn::Profile::rapid).positions.at(lane)];
        }
    });
    const auto accept=[&](const std::optional<sn::Reception>& r) {
        if(r&&r->message) {
            require(r->message->bytes==message&&!r->message->file&&!r->message->save_allowed(),
                    "incorrect or trusted experimental message");
            ++verified;
        }
    };
    for(unsigned index=0;index<replies;++index) {
        const auto slot=sn::slot_at(sn::phase+sn::spacing*(index/2*3+index%2));
        const auto plan=sn::field_plan(slot,sn::Profile::rapid);
        require(plan.active&&plan.count==4,"invalid public geometry");
        Values values{};
        for(unsigned lane=0;lane<4;++lane)values[lane]=code[plan.positions[lane]];
        // Independent full-window receiver noise includes the delayed
        // control interval. Add exactly one RF-filtered reply, including
        // its flags, FCS and filter tail. The IF renderer is linear.
        DownlinkConfig config;
        config.front_end=FrontEnd::if12;
        config.spread=Spread::none;
        config.reply_delay_seconds=0;
        config.seed=seed;
        config.scenario_time_seconds=slot.utc+1;
        config.loss_db=config.relay_power_dbm-config.noise_density_dbm_hz-cn0;
        config.outage_period_seconds=1;
        config.outage_fraction=1;
        auto audio=simulate_downlink(std::vector<float>(3*sample_rate),config).samples;
        audio.resize(3*sample_rate);
        if(cn0>0) {
            const auto frame=study::regenerate(field(map,slot.pilot,values),calls[index%2],
                                                "DP0SNX",std::fmod(.137+2.39*index,tau));
            config.outage_fraction=0;
            config.add_noise=false;
            config.deviation_hz=std::array{1250.,1650.,1875.}[index%3];
            config.rf_offset_hz=1070.+2.*index;
            config.rf_drift_hz_s=-2.;
            config.reply_delay_seconds=.26;
            const auto reply=simulate_downlink(frame.audio,config).samples;
            require(reply.size()<audio.size(),"truncated test reply");
            for(unsigned i=0;i<reply.size();++i)audio[i]+=reply[i];
        }
        for(unsigned i=0;i<audio.size();i+=960)
            accept(rx->consume(slot.utc+1.+double(i)/sample_rate,std::span(audio).subspan(i,960),
                               i==0,sn::Input::if12));
    }
    accept(rx->finish_pass());
    std::cout<<"page "<<std::string(map.begin(),map.end())<<" cn0 "<<cn0<<" seed "<<seed
             <<" pilots "<<admitted<<'/'<<replies<<" displaced "<<off<<" correct";
    for(unsigned k=0;k<3;++k)std::cout<<' '<<correct[k]<<'/'<<total[k];
    std::cout<<" verified "<<verified<<std::endl;
    require(verified<=1,"duplicate delivery");
    if(cn0==0)require(!verified&&!admitted,"noise-only admission");
    if(cn0==60)require(verified&&off>=sn::source_count,"clean page failed control or verification");
}
} // namespace

int main(int argc,char** argv) try {
    if(argc==1) {
        exact();
        census(false);
        trial(four,60,9121,16);
        trial(four,0,9121,16);
    } else if(argc==2&&std::string_view(argv[1])=="--screen")census(true);
    else if(argc==2&&std::string_view(argv[1])=="--pages") {
        for(int cn0:{60,32,31,30,29,26})for(auto map:finalists)trial(map,cn0,9317,18);
    } else if(argc==2&&std::string_view(argv[1])=="--edge") {
        // Keep the rate and channel fixed. Repeat the first draw over a
        // longer pass, then change only the noise in two untouched draws.
        for(unsigned seed:{9317,9419,9539})
            for(auto map:{standard,two,four,band,asym})trial(map,29,seed,26);
    } else throw std::runtime_error("usage: test_tunnel_regenerated [--screen|--pages|--edge]");
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
