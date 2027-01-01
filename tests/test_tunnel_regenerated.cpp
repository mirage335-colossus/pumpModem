// The satellite regenerates AX.25. Only the printable information bytes
// carry over, so compare fresh Bell 202 transmissions, never uplink PCM.
#include "tunnel_regenerated_field.hpp"
#include "tunnel_inverse_design.hpp"
#include "tunnel_inverse_comb.hpp"
#include "tunnel_inverse_periodic.hpp"
#include "tunnel_energy_reference.hpp"
#include "tunnel_inverse_concentration.hpp"
#include "tunnel_regenerated_screen.hpp"

#include "datapump/tunnel/simulation.hpp"
#include "gui/tunnel/pass_recording.hpp"
#include "gui/tunnel/pass_replay.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "tunnel/rf_exciter.hpp"
#include "tunnel/sonate_history.hpp"
#include "tunnel/sonate_matched.hpp"

#include <chrono>
#include <iostream>
#include <random>

namespace {
using namespace datapump;
using namespace datapump::tunnel;
namespace sn=datapump::tunnel::sonate;
namespace inv=datapump::tunnel::inverse_test;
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

// Exhaustive two-character cross-check of both endpoint constraints.
// The complete 10/11-character search uses the same additive recurrence.
void check_inverse() {
    require(inv::edges()[0].size()==89,"wrong no-stuffing alphabet");
    bool rejected=false;
    try { (void)inv::design({1700.,10.},inv::Objective::paired); }
    catch(const std::invalid_argument&) { rejected=true; }
    require(rejected,"out-of-band complemented grid accepted");
    for(bool close:{false,true})for(bool mark:{true,false}) {
        inv::Projection p(2,mark,1361.,.337);
        inv::Scores scores{};
        const auto direction=std::polar(1.,.419);
        p.add(scores,2,direction);
        const auto path=inv::solve(scores,2,close);
        double exact=-1;
        for(const auto& a:inv::edges()[0])for(const auto& b:inv::edges()[a.next]) {
            if(close&&(b.next!=0||b.letter==' '))continue;
            double v=0;
            for(unsigned k=0;k<8;++k)v+=scores[k][a.bits[k]]+scores[k+8][b.bits[k]];
            exact=std::max(exact,v);
        }
        require(std::abs(path.support-exact)<1.e-12&&
                std::abs((direction*p.evaluate(path)).real()-exact)<1.e-12,
                "trellis failed exhaustive support check");
        const auto bracket=inv::bound(p,2,64,close);
        require(bracket.upper>=bracket.achieved-1.e-12&&
                bracket.upper<=1.00242*bracket.achieved,"invalid support bracket");
    }
}

void ceilings(inv::Grid grid) {
    // A different word is allowed for each known launch phase, state,
    // length and tone. This is an optimistic bound for fixed codebooks.
    struct Row { double closed{},upper{},open{},peak{}; };
    std::array<Row,32> rows{};
    datapump::tunnel::detail::search_tasks<8>(32,[&](unsigned worker,unsigned stride) {
        for(unsigned j=worker;j<32;j+=stride) {
            const auto length=10+j/16;
            auto& r=rows[j];
            for(bool mark:{false,true})for(unsigned k=0;k<12;++k) {
                inv::Projection p(length,mark,inv::frequency(grid,length,j%16,mark),tau*k/12.);
                const auto a=inv::bound(p,length,64,true),b=inv::bound(p,length,64,false);
                require(a.achieved<=a.upper+1.e-12&&a.upper<=a.achieved*1.00242&&
                        a.upper<=b.upper+1.e-12,"inconsistent line-power ceiling");
                r.closed+=a.achieved/24.;r.upper+=a.upper/24.;r.open+=b.upper/24.;
                r.peak=std::max(r.peak,b.upper);
            }
        }
    });
    Row mean;
    for(const auto& r:rows) {
        mean.closed+=r.closed/32.;mean.upper+=r.upper/32.;mean.open+=r.open/32.;
        mean.peak=std::max(mean.peak,r.peak);
    }
    std::cout<<"bound "<<grid.center<<'/'<<grid.spacing<<" closed "<<mean.closed
             <<" upper "<<mean.upper<<" free "<<mean.open<<" max-free "<<mean.peak<<std::endl;
}

// Launch whole regenerated frames, including the actual pilot and FCS.
// This is a concentration and interference measurement at the true symbol
// boundaries. Only the separate page experiment has to acquire those.
void matrix(const inv::Book& book,unsigned repeats,bool standard_field=false) {
    unsigned count=0;
    std::array<unsigned,3> correct{};
    double upper=0,lower=0,better=0;
    std::vector<double> paired;
    std::array<std::array<unsigned,16>,4> coverage{};
    for(unsigned run=0;run<repeats;++run)for(unsigned base=0;base<16;++base) {
        Values data{};
        for(unsigned i=0;i<4;++i)data[i]=((base+3*i+run)%16)*16+(base*7+i+run)%16;
        const unsigned pilot=(base*13+run*5)%sn::slots;
        const auto bytes=standard_field?sn::rapid_field(pilot,data):inv::field(book,pilot,data);
        for(const auto* call:calls) {
            const auto phase=tau*(run+.237)/repeats;
            const auto dev=std::array{1250.,1650.,1875.}[run%3];
            const auto frame=study::regenerate(bytes,call,"DP0SNX",phase);
            const auto z=rf(frame,dev);
            const auto tones=transmit_tones(call,"DP0SNX",bytes,{true,18,4,phase});
            unsigned offset=unsigned(frame.data_sample);
            unsigned spaces=unsigned(std::count(tones.begin(),tones.begin()+offset/inv::samples_per_bit,1));
            for(unsigned j=0;j<8;++j) {
                const unsigned length=inv::lengths[j],n=length*samples_per_character;
                const unsigned nibble=(data[j/2]>>(j%2?0:4))&15u;
                const bool mark=frame.initial_mark;
                ++coverage[2*(length-10)+unsigned(mark)][nibble];
                const auto power=inv::lines(std::span(z).subspan(offset,n),sample_rate,0,mark,book.grid);
                const double a=power.upper[nibble],b=power.lower[nibble];
                if(!standard_field&&run==0) {
                    const auto& word=book.word(length,nibble);
                    const double f=inv::frequency(book.grid,length,nibble,mark);
                    const double start=phase-tau*(spaces%6)/6.;
                    const auto v=inv::project(word,mark,f,dev,start);
                    const auto w=inv::project(word,mark,-f,dev,start);
                    require(std::abs(a-std::norm(v))<.00004&&std::abs(b-std::norm(w))<.00004,
                            "inverse projection disagrees with AX.25 / Bell 202 / RF generation");
                    require(tones[(offset+n)/inv::samples_per_bit-1]==unsigned(!mark),
                            "inverse symbol changed NRZI state");
                }
                spaces+=unsigned(std::count(tones.begin()+offset/inv::samples_per_bit,
                                            tones.begin()+(offset+n)/inv::samples_per_bit,1));
                double other_a=0,other_b=0,other_sum=0;
                for(unsigned k=0;k<16;++k)if(k!=nibble) {
                    other_a=std::max(other_a,double(power.upper[k]));
                    other_b=std::max(other_b,double(power.lower[k]));
                    other_sum=std::max(other_sum,double(power.upper[k]+power.lower[k]));
                }
                correct[0]+=a>other_a;
                correct[1]+=b>other_b;
                correct[2]+=a+b>other_sum;
                upper+=a;lower+=b;better+=std::max(a,b);
                paired.push_back(a+b);
                ++count;
                offset+=n;
            }
        }
    }
    for(const auto& row:coverage)require(std::ranges::min(row)>0,"missing inverse symbol");
    std::ranges::sort(paired);
    std::cout<<(standard_field?"control ":book.goal==inv::Objective::distance?"distance ":
                book.goal==inv::Objective::paired?"paired ":"dominant ")
             <<book.grid.center<<'/'<<book.grid.spacing<<" upper "<<upper/count<<" lower "<<lower/count
             <<" better "<<better/count<<" both "<<(upper+lower)/count<<" p10 "<<paired[count/10]
             <<" correct "<<correct[0]<<' '<<correct[1]<<' '<<correct[2]<<'/'<<count<<std::endl;
    if(!standard_field&&book.grid.center==1700&&book.grid.spacing==1&&book.goal==inv::Objective::paired)
        require(correct[2]*100>=count*99,"inverse RF grid confused healthy symbols");
}

// The two lanes in each length class take complementary halves of
// the byte alphabet. Exercise all 256 joins in both entering states.
void joined_words(const inv::Book& book,unsigned batches) {
    const inv::Templates waves(book);
    for(unsigned i=0;i<batches;++i)for(const auto* call:calls) {
        Values data{i,i,i+128,i+128};
        const auto frame=study::regenerate(inv::field(book,23,data),call,"DP0SNX",.337);
        const auto z=rf(frame,1650.);
        std::array<Complex,sn::extent> input{};
        for(unsigned n=0;n<input.size();++n)input[n]=z[frame.data_sample+4*n-4*sn::training];
        const auto rank=inv::detect(input,0,frame.initial_mark,book.grid);
        for(unsigned j=0;j<4;++j)
            require(rank.lane[j].best()==data[j],"joined inverse tones changed byte");
        if(i==0) {
            auto shifted=input;
            for(unsigned n=0;n<shifted.size();++n)
                shifted[n]*=std::polar(1.f,float(tau*8*n/sn::sample_rate));
            const auto swept=inv::detect(shifted,0,frame.initial_mark,book.grid,true);
            for(unsigned j=0;j<4;++j) {
                const auto& lane=swept.lane[j];
                require(lane.best()==data[j]&&lane.hits[data[j]].hz==8,
                        "shared RF offset lost a joined byte");
            }
            const auto matched=waves.detect(input);
            for(unsigned j=0;j<4;++j)
                require(matched.lane[j].best()==data[j]&&matched.character[j].best()==data[j]&&
                        matched.half[j].best()==data[j],"joined inverse waveform changed byte");
        }
    }
}

void inverse_screen() {
    check_inverse();
    for(double center:{1200.,1700.})ceilings({center,1.});
    for(auto grid:{inv::Grid{1200.,1.},inv::Grid{1200.,2.},inv::Grid{1450.,1.},
                   inv::Grid{1700.,1.},inv::Grid{1700.,2.},inv::Grid{1700.,5.},inv::Grid{1700.,9.}}) {
        const auto book=inv::design(grid,inv::Objective::paired);
        if(grid.spacing==1&&grid.center!=1450.)matrix(book,12,true);
        if(grid.spacing==1&&grid.center==1700.)joined_words(book,128);
        matrix(book,12);
        matrix(inv::design(grid,inv::Objective::dominant),12);
    }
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

// Sealed amateur pages, fixed after generation to pair every noise draw
// and candidate against the exact same protected data. Receiver input below
// is restricted to the map, PCM, public UTC, IF mode and gap indication.
struct Fixture {
    Bytes message;
    Bytes prefix;
};
const Fixture original{{'a','b','3','p','i'},{
        124,21,55,35,25,47,75,39,162,40,54,134,80,19,112,237,204,151,
        198,25,31,151,19,116,246,198,14,131,180,83,173,219,229,123,210,197,
        9,159,131,233,55,178,104,43,196,102,250,156,222,39,44,27,179,5}};
// Literal "cq" uses the 58-coordinate class. Its two raw bytes are
// not a nano dictionary token. Only the transmitter uses the prefix size.
const Fixture holdback{{'c','q'},{
    71,80,212,198,249,34,211,145,162,173,179,175,71,228,22,29,144,33,45,150,
    183,54,165,26,216,92,124,97,249,85,123,222,69,180,207,158,142,97,57,111,
    48,139,226,218,12,200,228,207,174,33,4,146,207,113,176,138,62,0}};
Bytes page(const Fixture& fixture) {
    const auto& prefix=fixture.prefix;
    sn::Observations obs;
    for(unsigned i=0;i<prefix.size();++i)obs.at[i]=prefix[i];
    const auto decoded=sn::recover(obs,{},"0",unsigned(prefix.size()));
    require(decoded&&decoded->message.bytes==fixture.message,"bad generated page fixture");
    return sn::encode(decoded->record,unsigned(prefix.size()));
}

struct Outcome {
    unsigned verified=0,consensus=0,admitted=0;
    std::array<unsigned,3> banks{};
    unsigned long_pilots{},long_verified{},adaptive_pilots{},adaptive_verified{};
};
struct Alternative {
    const inv::Book* book{};
    sn::IfComparison::Scorer rank;
    std::string_view name;
};

Alternative tones(const inv::Book& book,bool sweep=false) {
    return {&book,[grid=book.grid,sweep](auto data,unsigned,float hz,bool mark) {
        return inv::detect(data,hz,mark,grid,sweep);
    },sweep?"offsets":"lines"};
}

Outcome trial(const Map& map,int cn0,unsigned seed,unsigned replies,
              Alternative alternative={},bool automatic=false,const Fixture& fixture=original,
              bool extended=false,gui::tunnel_ui::PassRecording* capture=nullptr) {
    const auto code=page(fixture);
    const auto* book=alternative.book;
    require(!(automatic&&extended),"incompatible receiver comparison");
    auto rx=extended?sn::IfComparison::compare(book?alternative.rank:
        sn::IfComparison::Scorer([](auto x,unsigned j,float hz,bool) {
            return sn::match_rapid_if_fine(x,j,hz);
        }),sn::IfTrials::extended):automatic?sn::IfComparison::make(sn::IfTrials::automatic):
        book?sn::IfComparison::compare(alternative.rank):sn::IfComparison::regenerated(map);
    unsigned admitted=0,verified=0,off=0,consensus=0,bits=0;
    unsigned long_pilots=0,long_verified=0,adaptive_pilots=0;
    bool invalid_trace=false;
    std::array<unsigned,3> long_correct{},long_total{},long_banks{};
    std::array<unsigned,3> adaptive_correct{},adaptive_total{},adaptive_banks{};
    std::array<unsigned,3> correct{},total{},decoded{};
    std::array<std::array<sn::Decision,sn::coordinates>,3> displaced{};
    rx->trace([&](sn::Slot slot,std::string_view stage,unsigned lane,const sn::Decision& d) {
        if(stage=="clock-consensus")consensus=unsigned(d.pilot_score);
        if(stage=="match-pilot")++admitted;
        if(stage=="long-pilot")++long_pilots;
        if(stage=="adaptive-pilot")++adaptive_pilots;
        constexpr std::array adaptive_label{"adaptive-character","adaptive-half","adaptive-lane"};
        constexpr std::array adaptive_success{"verified-adaptive-character","verified-adaptive-half","verified-adaptive-lane"};
        constexpr std::array long_label{"long-character","long-half","long-lane"};
        constexpr std::array long_success{"verified-long-character","verified-long-half","verified-long-lane"};
        for(unsigned j=0;j<3;++j) {
            if(stage==long_success[j]){++long_verified;++long_banks[j];}
            if(stage==adaptive_success[j])++adaptive_banks[j];
            if(stage==long_label[j]||stage==adaptive_label[j]) {
                // Observers are isolated from the receiver. Defer any
                // failure until after finish_pass so it cannot be swallowed.
                if(lane>=4||d.strong()||d.weak()||d.vote!=0) {invalid_trace=true;return;}
                const bool adaptive=stage==adaptive_label[j];
                ++(adaptive?adaptive_total:long_total)[j];
                (adaptive?adaptive_correct:long_correct)[j]+=
                    d.value==code[sn::field_plan(slot,sn::Profile::rapid).positions.at(lane)];
            }
        }
        if(stage=="off-lane")++off;
        constexpr std::array label{"match-character","match-half","match-lane"};
        constexpr std::array success{"verified-character","verified-half","verified-lane"};
        constexpr std::array control{"off-character","off-half","off-lane"};
        for(unsigned j=0;j<3;++j) {
            if(stage==success[j])++decoded[j];
            if(stage==control[j]) {
                auto& pick=displaced[j][sn::field_plan(slot,sn::Profile::rapid).positions.at(lane)];
                if(d.separation>pick.separation)pick=d;
            }
        }
        for(unsigned j=0;j<3;++j)if(stage==label[j]) {
            ++total[j];
            correct[j]+=d.value==code[sn::field_plan(slot,sn::Profile::rapid).positions.at(lane)];
        }
    });
    const auto accept=[&](const std::optional<sn::Reception>& r) {
        if(r&&r->message) {
            require(r->message->bytes==fixture.message&&!r->message->file&&!r->message->save_allowed(),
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
            const auto bytes=book?inv::field(*book,slot.pilot,values):field(map,slot.pilot,values);
            const auto frame=study::regenerate(bytes,calls[index%2],
                                                "DP0SNX",std::fmod(.137+2.39*index,tau));
            require(frame.audio.size()%inv::samples_per_bit==0,"fractional Bell 202 bit");
            bits+=unsigned(frame.audio.size()/inv::samples_per_bit);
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
        if(capture) {
            // The simulator uses unit RF power before noise. Apply one
            // fixed ADC gain to signal and noise together for both paths.
            for(auto& x:audio)x*=1.f/32;
            require(std::ranges::all_of(audio,[](float x){return std::abs(x)<=1.f;}),
                    "weak IF recording would clip");
            for(unsigned second=0;second<3;++second)
                capture->audio(slot.utc+1.+second,145815200.,"IF",second==0,
                               std::span(audio).subspan(second*sample_rate,sample_rate));
        }
        for(unsigned i=0;i<audio.size();i+=960)
            accept(rx->consume(slot.utc+1.+double(i)/sample_rate,std::span(audio).subspan(i,960),
                               i==0,sn::Input::if12));
    }
    accept(rx->finish_pass());
    require(!invalid_trace,"tentative IF vote promoted or invalid lane");
    if(long_verified)for(auto n:long_total)
        require(n==4*long_pilots,"missing extended IF data lanes");
    if(std::ranges::any_of(adaptive_banks,[](auto n){return n!=0;}))
        for(auto n:adaptive_total)require(n==4*adaptive_pilots,"missing adaptive IF data lanes");
    for(const auto& bank:displaced) {
        std::vector<unsigned> order;
        for(unsigned j=0;j<bank.size();++j)if(bank[j].separation>0)order.push_back(j);
        std::stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b) {
            return bank[a].separation>bank[b].separation;
        });
        sn::Observations obs;
        for(auto pos:order) {
            obs.at[pos]=bank[pos].value;
            if(obs.count()>=sn::source_count&&obs.count()%2==0)
                require(!obs.verify(),"displaced ranked samples verified a message");
        }
    }
    std::cout<<"page ";
    std::cout<<std::string(fixture.message.begin(),fixture.message.end())<<' ';
    if(book) {
        std::cout<<alternative.name<<' ';
        if(book->goal==inv::Objective::periodic)std::cout<<"periodic";
        else if(book->goal==inv::Objective::distance)std::cout<<"distance";
        else std::cout<<book->grid.center<<"/"<<book->grid.spacing
                      <<(book->goal==inv::Objective::paired?" paired":" dominant");
    }
    else std::cout<<(automatic?"integrated-Rapid":extended?"extended-Rapid":std::string(map.begin(),map.end()));
    std::cout<<" cn0 "<<cn0<<" seed "<<seed<<" consensus "<<consensus
             <<" pilots "<<admitted<<'/'<<replies<<" displaced "<<off<<" correct";
    for(unsigned k=0;k<3;++k)std::cout<<' '<<correct[k]<<'/'<<total[k];
    std::cout<<" banks "<<decoded[0]<<decoded[1]<<decoded[2];
    if(extended||automatic) {
        std::cout<<" long-pilots "<<long_pilots<<" correct";
        for(unsigned k=0;k<3;++k)std::cout<<' '<<long_correct[k]<<'/'<<long_total[k];
        std::cout<<" banks "<<long_banks[0]<<long_banks[1]<<long_banks[2];
    }
    if(automatic) {
        std::cout<<" adaptive-pilots "<<adaptive_pilots<<" correct";
        for(unsigned k=0;k<3;++k)std::cout<<' '<<adaptive_correct[k]<<'/'<<adaptive_total[k];
        std::cout<<" banks "<<adaptive_banks[0]<<adaptive_banks[1]<<adaptive_banks[2];
    }
    std::cout<<" bits "<<bits<<" verified "<<verified<<std::endl;
    require(verified<=1,"duplicate delivery");
    if(cn0==0)require(!verified&&!admitted&&!consensus&&!long_pilots&&!adaptive_pilots,"noise-only admission");
    if(cn0==60&&!automatic)
        require(verified&&off>=sn::source_count,"clean page failed control or verification");
    require(unsigned(admitted>0)+unsigned(long_pilots>0)+unsigned(adaptive_pilots>0)<=1,
            "a segment ran more than one detailed waveform search");
    return {verified,consensus,admitted,decoded,long_pilots,long_verified,adaptive_pilots,
            adaptive_banks[0]+adaptive_banks[1]+adaptive_banks[2]};
}

// These comparisons share the native IF alignment, verification and delayed
// control paths. The callback receives the observation, never field truth.
template<class Detector>
Alternative whole(const inv::Book& book,const Detector& detector,std::string_view name) {
    return {&book,[&detector](auto data,unsigned,float,bool) {
        return detector.detect(data);
    },name};
}

void comb_joins(const inv::Book& book,const inv::Comb& comb) {
    std::array<unsigned,3> correct{};
    for(unsigned i=0;i<128;++i)for(const auto* call:calls) {
        const Values data{i,i,i+128,i+128};
        const auto frame=study::regenerate(inv::field(book,23,data),call,"DP0SNX",.337);
        const auto z=rf(frame,1650.);
        std::array<Complex,sn::extent> input{};
        for(unsigned n=0;n<input.size();++n)input[n]=z[frame.data_sample+4*n-4*sn::training];
        const auto rank=comb.detect(input);
        for(unsigned j=0;j<4;++j) {
            correct[0]+=rank.character[j].best()==data[j];
            correct[1]+=rank.half[j].best()==data[j];
            correct[2]+=rank.lane[j].best()==data[j];
        }
    }
    std::cout<<"clean byte joins "<<correct[0]<<' '<<correct[1]<<' '<<correct[2]<<"/1024"<<std::endl;
}

void comb_screen() {
    for(const auto& book:{inv::design({1700.,1.},inv::Objective::paired),inv::periodic_book()}) {
        const inv::Templates full(book);
        for(auto kind:{inv::Comb::Support::individual,inv::Comb::Support::shared}) {
            std::cout<<(book.goal==inv::Objective::periodic?"periodic":"1700/1")
                     <<(kind==inv::Comb::Support::shared?" shared":" individual")<<std::endl;
            const inv::Comb comb(full,kind);
            inv::concentration(book,comb);
            comb_joins(book,comb);
        }
    }
}

void comb_sides() {
    const auto book=inv::design({1700.,1.},inv::Objective::paired);
    const inv::Templates full(book);
    const inv::Comb sides(full,inv::Comb::Support::sides);
    const auto compare=whole(book,sides,"upper/lower/both");
    for(int cn0:{60,34,30})trial(standard,cn0,9317,18,compare);
    for(unsigned seed:{9419,9539})trial(standard,29,seed,26,compare);
    // A separately sealed two-letter message and fresh noise realizations.
    trial(standard,32,10103,18,compare,false,holdback);
    for(unsigned seed:{10103,10211}) {
        trial(standard,29,seed,26,{},false,holdback);
        trial(standard,29,seed,26,compare,false,holdback);
        trial(standard,29,seed,26,whole(book,full,"templates"),false,holdback);
    }
}

// A wider support prefix challenges the observed 32-pair misses and
// two untouched draws. Keep its evidence separate from the first screen.
void comb_wide() {
    const auto book=inv::design({1700.,1.},inv::Objective::paired);
    const inv::Templates full(book);
    const inv::Comb wide(full,inv::Comb::Support::wide);
    const auto compare=whole(book,wide,"48/64/96");
    trial(standard,29,10211,26,compare,false,holdback);
    for(unsigned seed:{10477,10561}) {
        trial(standard,29,seed,26,{},false,holdback);
        trial(standard,29,seed,26,compare,false,holdback);
        trial(standard,29,seed,26,whole(book,full,"templates"),false,holdback);
    }
    const auto periodic=inv::periodic_book();
    const inv::Comb repeat(inv::Templates{periodic},inv::Comb::Support::wide);
    trial(standard,30,9317,18,whole(periodic,repeat,"48/64/96"));
    trial(standard,29,9539,26,whole(periodic,repeat,"48/64/96"));
}

void comb_pages(bool edge) {
    for(const auto& book:{inv::design({1700.,1.},inv::Objective::paired),inv::periodic_book()}) {
        const inv::Templates full(book);
        const inv::Comb sparse(full),shared(full,inv::Comb::Support::shared);
        const auto compare=[&](int cn0,unsigned seed,unsigned count) {
            trial(standard,cn0,seed,count,whole(book,sparse,"comb"));
            trial(standard,cn0,seed,count,whole(book,shared,"shared"));
            trial(standard,cn0,seed,count,whole(book,full,"templates"));
        };
        if(edge)for(unsigned seed:{9419,9539,9689})compare(29,seed,26);
        else for(int cn0:{60,38,34,32,30,26,0})compare(cn0,9317,18);
    }
}

// Compare every coherent score, including losers, against the time-domain
// matched filter. This checks the DFT sign, DC and energy normalization,
// both lengths and the carried boundary across unequal words.
void check_comb(const inv::Book& book,const inv::Templates& full,const inv::Comb& sparse) {
    const inv::Comb all(full,inv::Comb::Support::complete);
    for(const auto* call:calls) {
        constexpr Values data{0x7c,0x15,0x37,0xed};
        const auto frame=study::regenerate(inv::field(book,23,data),call,"DP0SNX",.337);
        const auto z=rf(frame,1650.);
        std::array<Complex,sn::extent> input{};
        for(unsigned i=0;i<input.size();++i)
            input[i]=z[frame.data_sample+4*i-4*sn::training]*std::polar(1.f,float(tau*8*i/sn::sample_rate));
        const auto joined=sparse.detect(input);
        const auto single=sparse.detect(input,1);
        for(unsigned j=0;j<4;++j) {
            require(joined.lane[j].best()==data[j],"clean comb byte mismatch");
            for(unsigned b=0;b<256;++b)
                require(joined.half[j].hits[b].vote==single.half[j].hits[b].vote,
                        "shared support prefix changed vote");
        }
        std::mt19937 rng(4351);
        std::normal_distribution<float> noise(0,.75f);
        for(auto& x:input)x+=Complex{noise(rng),noise(rng)};
        const auto a=full.detect(input),b=all.detect(input,2);
        for(unsigned j=0;j<4;++j) {
            require(a.lane[j].best()==b.lane[j].best(),"all-bin DFT changed winner");
            for(unsigned v=0;v<256;++v) {
                const float expected=a.lane[j].hits[v].vote;
                require(std::abs(expected-b.lane[j].hits[v].vote)<.0001f*(1+expected),
                        "all-bin DFT changed coherent vote");
            }
        }
    }
}

void comb_cost() {
    using Clock=std::chrono::steady_clock;
    const auto book=inv::design({1700.,1.},inv::Objective::paired);
    const auto t0=Clock::now();
    const inv::Templates full(book);
    const auto t1=Clock::now();
    const inv::Comb sparse(full);
    const auto t2=Clock::now();
    const inv::Comb wide(full,inv::Comb::Support::wide);
    auto millis=[](auto dt){return std::chrono::duration<double,std::milli>(dt).count();};
    std::cout<<"setup ms templates "<<millis(t1-t0)<<" extra comb "<<millis(t2-t1)<<'\n';
    std::mt19937 rng(42335);
    std::normal_distribution<float> noise;
    std::array<Complex,sn::extent> input;
    std::array<std::vector<double>,9> elapsed;
    float checksum=0;
    for(unsigned rep=0;rep<=11;++rep) {
        for(auto& z:input)z={noise(rng),noise(rng)};
        for(unsigned i=0;i<elapsed.size();++i) {
            const unsigned j=(rep+i)%elapsed.size();
            const auto start=Clock::now();
            const auto rank=j==0?inv::detect(input,0,true,book.grid,true):
                            j==1?full.detect(input):j<6?sparse.detect(input,int(j)-3):
                            wide.detect(input,int(j)-6);
            const double ms=millis(Clock::now()-start);
            if(rep)elapsed[j].push_back(ms);
            for(auto* group:{&rank.character,&rank.half,&rank.lane})
                for(const auto& lane:*group)for(const auto& hit:lane.hits)checksum+=hit.vote;
        }
    }
    std::cout<<"median ms lines / templates / all three / 4 / 12 / 32 / 48 / 64 / 96";
    for(auto& times:elapsed) {
        std::ranges::sort(times);
        std::cout<<' '<<times[times.size()/2];
    }
    std::cout<<" checksum "<<checksum<<std::endl;
}

enum class Compare { fixed,offsets,templates };
void inverse_pages(Compare mode) {
    const bool full=mode==Compare::templates;
    const bool sweep=mode==Compare::offsets;
    const auto strong=inv::design({1200.,1.},inv::Objective::paired);
    const auto spread=inv::design({1700.,1.},inv::Objective::paired);
    std::optional<inv::Templates> a,b;
    if(full) {a.emplace(strong);b.emplace(spread);}
    for(int cn0:{60,38,34,32,30,26,0}) {
        if(mode==Compare::fixed)trial(standard,cn0,9317,18);
        trial(standard,cn0,9317,18,full?whole(strong,*a,"templates"):tones(strong,sweep));
        trial(standard,cn0,9317,18,full?whole(spread,*b,"templates"):tones(spread,sweep));
    }
}

// Pair noise realizations with the same 26-reply edge case as the
// original map study. Keep admission separate from subsequent scoring.
void inverse_edge() {
    const auto book=inv::design({1700.,1.},inv::Objective::paired);
    const inv::Templates waves(book);
    for(unsigned seed:{9419,9539,9689}) {
        trial(standard,29,seed,26);
        trial(standard,29,seed,26,tones(book));
        trial(standard,29,seed,26,whole(book,waves,"templates"));
    }
}

// Keep the original isolated long-reference success as a separate check.
// The unified receiver must pick a clock before scoring the data once.
void gui_retry() {
    namespace ui=gui::tunnel_ui;
    namespace fs=std::filesystem;
    struct Temporary {
        fs::path root=fs::temp_directory_path()/("rapid-retry-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        Temporary(){require(fs::create_directory(root),"cannot create IF retry directory");}
        ~Temporary(){std::error_code error;fs::remove_all(root,error);}
    } tmp;
    ui::PassRecording capture(tmp.root/"recording");
    const auto original_fit=trial(standard,28,9833,26,{},false,original,true);
    require(original_fit.verified==1&&original_fit.long_verified>=1&&original_fit.long_pilots>=14,
            "extended IF pilot search failed to recover a weak page");
    const auto rescued=trial(standard,28,9833,26,{},true,original,false,&capture);
    require(rescued.verified==1&&rescued.adaptive_verified==1&&rescued.adaptive_pilots>=14,
            "unified IF pilot selection lost a weak page");
    const auto status=capture.finish();
    require(status.find("saved")!=status.npos&&status.find("missing")==status.npos,
            "incomplete weak IF pass recording");
    ui::Settings settings;
    settings.sonate_auto=true;
    ui::Events events;
    unsigned deliveries=0;
    events.received=[&](Message msg) {
        require(msg.bytes==original.message&&!msg.file&&!msg.authenticated&&!msg.save_allowed(),
                "Auto replay altered the weak IF page or its trust");
        ++deliveries;
    };
    events.playback_complete=[] {throw std::runtime_error("receive-only replay attempted TX");};
    const auto summary=ui::replay_pass(capture.directory()/"capture.tsv",settings,events,{});
    std::cout<<summary<<std::endl;
    auto rapid=summary.find("Rapid ");
    require(deliveries==1&&rapid!=summary.npos&&summary.find("1 verified",rapid)!=summary.npos,
            "Auto replay did not deliver a single verified Rapid page");
}

void energy_pages() {
    const auto paired=inv::design({1700.,1.},inv::Objective::paired);
    const auto shaped=inv::distance_book();
    const inv::Templates a(paired),b(shaped);
    joined_words(shaped,2);
    matrix(shaped,1);
    for(auto [level,seed]:std::array{std::pair{28,9833},std::pair{27,9419},std::pair{27,9539}}) {
        // Fresh AX.25 framing may change the FCS stuffing count. Report
        // the complete bit budget separately from the equal data windows.
        trial(standard,level,seed,26,{},false,original,true);
        trial(standard,level,seed,26,whole(paired,a,"templates"),false,original,true);
        trial(standard,level,seed,26,whole(shaped,b,"templates"),false,original,true);
    }
    trial(standard,0,9539,26,{},false,original,true);
}
void sensitivity_trials() {
    for(unsigned seed:{9419,9539,9833,9689,11213,12347,12373,12401,12413})
        trial(standard,27,seed,26,{},true);
    for(unsigned seed:{12347,12373})trial(standard,26,seed,26,{},true);
    for(unsigned seed:{12401,12413})trial(standard,27,seed,26,{},true,holdback);
    trial(standard,0,12413,26,{},true);
}
void clock_trials() {
    for(unsigned seed:{9419,9317,9539,9689}) {
        trial(standard,29,seed,26);
        trial(standard,29,seed,26,{},true);
    }
    for(unsigned seed:{9419,9689,9833})trial(standard,28,seed,26,{},true);
    trial(standard,0,9419,26,{},true);
}
} // namespace

int main(int argc,char** argv) try {
    if(argc==1) {
        check_inverse();
        const auto book=inv::design({1700.,1.},inv::Objective::paired);
        matrix(book,1);
        joined_words(book,1);
        const auto periodic=inv::periodic_book();
        const inv::Templates full(periodic);
        const inv::Comb sparse(full);
        check_comb(periodic,full,sparse);
        trial(standard,60,9317,18,whole(periodic,sparse,"comb"));
        const inv::Comb sides(inv::Templates{book},inv::Comb::Support::sides);
        const auto weak_comb=trial(standard,29,9539,26,whole(book,sides,"upper/lower/both"));
        require(weak_comb.verified==1&&weak_comb.banks[2]==1,"coherent comb failed a weak page");
        trial(standard,0,9317,18,whole(book,sides,"upper/lower/both"));
        trial(standard,60,9317,18,tones(book));
        const auto weak=trial(standard,29,9419,26);
        require(weak.consensus>=5&&weak.admitted>=14&&weak.verified==1,
                "Rapid IF marker consensus failed to recover the weak page");
        gui_retry();
        exact();
        census(false);
        trial(four,60,9121,16);
        trial(four,0,9121,16);
    } else if(argc==2&&std::string_view(argv[1])=="--inverse")inverse_screen();
    else if(argc==2&&std::string_view(argv[1])=="--inverse-pages")inverse_pages(Compare::fixed);
    else if(argc==2&&std::string_view(argv[1])=="--inverse-templates")inverse_pages(Compare::templates);
    else if(argc==2&&std::string_view(argv[1])=="--inverse-offsets")inverse_pages(Compare::offsets);
    else if(argc==2&&std::string_view(argv[1])=="--inverse-edge")inverse_edge();
    else if(argc==2&&std::string_view(argv[1])=="--comb")comb_screen();
    else if(argc==2&&std::string_view(argv[1])=="--comb-wide")comb_wide();
    else if(argc==2&&std::string_view(argv[1])=="--comb-sides")comb_sides();
    else if(argc==2&&std::string_view(argv[1])=="--comb-pages")comb_pages(false);
    else if(argc==2&&std::string_view(argv[1])=="--comb-edge")comb_pages(true);
    else if(argc==2&&std::string_view(argv[1])=="--comb-cost")comb_cost();
    else if(argc==2&&std::string_view(argv[1])=="--gui-retry")gui_retry();
    else if(argc==2&&std::string_view(argv[1])=="--energy-reference")inv::energy_reference();
    else if(argc==2&&std::string_view(argv[1])=="--filtered-reference")inv::filtered_reference();
    else if(argc==2&&std::string_view(argv[1])=="--energy-pages")energy_pages();
    else if(argc==2&&std::string_view(argv[1])=="--sensitivity")sensitivity_trials();
    else if(argc==2&&std::string_view(argv[1])=="--clock")clock_trials();
    else if(argc==2&&std::string_view(argv[1])=="--screen")census(true);
    else if(argc==2&&std::string_view(argv[1])=="--pages") {
        for(int cn0:{60,32,31,30,29,26})for(auto map:finalists)trial(map,cn0,9317,18);
    } else if(argc==2&&std::string_view(argv[1])=="--edge") {
        // Keep the rate and channel fixed. Repeat the first draw over a
        // longer pass, then change only the noise in two untouched draws.
        for(unsigned seed:{9317,9419,9539})
            for(auto map:{standard,two,four,band,asym})trial(map,29,seed,26);
    } else throw std::runtime_error("usage: test_tunnel_regenerated [--screen|--pages|--edge|--inverse|--inverse-pages|--inverse-templates|--inverse-offsets|--inverse-edge|--comb|--comb-wide|--comb-sides|--comb-pages|--comb-edge|--comb-cost|--clock|--gui-retry|--energy-reference|--filtered-reference|--energy-pages|--sensitivity]");
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
