// Full-pass operating-path regression for original 48 kHz SONATE-2 IF.
// The replay decoder sees only PCM, UTC and IF mode. No side tables, prior
// bytes, FM demodulation or transmitted payload enter receiver processing.
#include "gui/tunnel/pass_replay.hpp"
#include "gui/tunnel/radio.hpp"
#include "tunnel_fixed_if_input.hpp"
#include "tunnel_recorded_windows.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/sonate_projection.hpp"
#include "tunnel/sonate_history.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace fs=std::filesystem;
using namespace datapump;
using namespace datapump::gui::tunnel_ui;
using namespace sonate_capture;
namespace sn=tunnel::sonate;
constexpr std::size_t block_samples=960;
constexpr std::int64_t message_utc=1798801510;
constexpr double clean=-std::numeric_limits<double>::infinity();

void require(bool ok,std::string_view reason) {
    if(!ok)throw std::runtime_error(std::string(reason));
}

struct TemporaryDirectory {
    fs::path path=fs::temp_directory_path()/(
        "datapump-sonate-if-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TemporaryDirectory(){require(fs::create_directory(path),"cannot create IF replay test directory");}
    ~TemporaryDirectory(){std::error_code error;fs::remove_all(path,error);}
};

void save_pcm(const fs::path& directory,std::vector<float> pcm,double dial,double sample_time_shift) {
    require(pcm.size()==pass_samples,"wrong IF replay sample count");
    little_endian(std::span(pcm));
    std::ofstream raw(directory/"capture.f32le",std::ios::binary);
    std::ofstream map(directory/"capture.tsv");
    require(raw&&map,"cannot create the temporary IF capture pair");
    map<<"seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples\n"<<std::setprecision(17);
    for(std::size_t offset=0,sequence=0;offset<pcm.size();offset+=block_samples,++sequence) {
        const auto utc=opening+sample_time_shift+double(offset)/rate;
        map<<sequence<<'\t'<<utc<<'\t'<<dial<<"\tIF\t"<<(offset==0)<<'\t'<<offset
           <<'\t'<<block_samples<<'\n';
        raw.write(reinterpret_cast<const char*>(pcm.data()+offset),
                  std::streamsize(block_samples*sizeof(float)));
    }
    raw.close();map.close();
    require(bool(raw)&&bool(map),"short temporary IF pair write");
}

void save_pair(const fs::path& directory,std::span<const std::int16_t> input,
               double dial,double noise_db,unsigned seed,bool cut,double sample_time_shift) {
    require(input.size()==pass_samples,"wrong full-pass PCM sample count");
    auto pcm=prepare(input,noise_db,seed,cut);
    save_pcm(directory,std::move(pcm),dial,sample_time_shift);
}

// A half-duplex station listens from +1.25 to +2.58 s on active keys.
// Before a quiet key it can continue listening all the way through
// quiet +2.58. Keep original IF and timestamps, with no padded holes.
template<class F> void echo_blocks(F consume) {
    std::uint64_t packed=0,sequence=0;
    double previous_end=0;
    unsigned explicit_gaps=0,active=0,quiet=0;
    for(unsigned k=0;k<96;++k) {
        const double nominal_key=opening+4.*k;
        const auto slot=sn::slot_at(nominal_key);
        const bool is_active=sn::field_plan(slot,sn::Profile::rapid).active;
        is_active?++active:++quiet;
        const std::size_t base=std::size_t(k)*4*rate;
        const std::size_t end=base+std::size_t(2.58*rate);
        require(is_active||k,"quiet key would precede the archive");
        const std::size_t first=is_active?base+rate*5/4:end-4*rate;
        for(std::size_t offset=first;offset<end;) {
            // Exact boundaries can make the last active block shorter than 20 ms.
            const auto count=std::min(block_samples,end-offset);
            const double utc=opening+double(offset)/rate;
            const bool discontinuity=!sequence||utc-previous_end>sn::capture_gap_seconds;
            if(discontinuity&&sequence)++explicit_gaps;
            const bool adjacent=k+1<sn::slots&&
                sn::field_plan(sn::slot_at(nominal_key+sn::spacing),sn::Profile::rapid).active;
            consume(sequence++,utc,discontinuity,packed,offset,count,adjacent);
            offset+=count;packed+=count;
            previous_end=opening+double(offset)/rate;
        }
    }
    require(active==64&&quiet==32&&explicit_gaps==63&&packed==10'229'760,
            "echo-geometry recording did not preserve the expected slots, gaps and samples");
    std::cout<<"echo geometry active "<<active<<" quiet "<<quiet<<" captured-samples "<<packed
             <<" explicit-gaps "<<explicit_gaps<<" sample-time-shift-s 0\n";
}

void save_echo_geometry(const fs::path& directory,std::span<const std::int16_t> input,
                        double dial) {
    require(input.size()==pass_samples,"wrong full-pass PCM sample count");
    auto pcm=prepare(input,clean,7112,false);
    little_endian(std::span(pcm));
    std::ofstream raw(directory/"capture.f32le",std::ios::binary);
    std::ofstream map(directory/"capture.tsv");
    require(raw&&map,"cannot create the temporary echo-geometry capture pair");
    map<<"seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples\n"<<std::setprecision(17);
    echo_blocks([&](auto sequence,double utc,bool discontinuity,auto packed,auto offset,auto count,bool) {
        map<<sequence<<'\t'<<utc<<'\t'<<dial<<"\tIF\t"<<discontinuity<<'\t'<<packed<<'\t'<<count<<'\n';
        raw.write(reinterpret_cast<const char*>(pcm.data()+offset),std::streamsize(count*sizeof(float)));
    });
    raw.close();map.close();
    require(bool(raw)&&bool(map),"short echo-geometry capture write");
}

// Synthesize independently predicted receive dials at the remote site.
// The two-second point approximates the middle of a Rapid reply. Hold
// across the quiet key, with changes only during a real PTT gap.
std::vector<double> echo_dials(std::string_view site) {
    const auto orbit=sonate_capture::detail::restore_doppler(site);
    std::vector<double> dials(sn::slots);
    for(unsigned k=0;k<dials.size();++k) {
        const auto slot=sn::slot_at(opening+4.*k);
        if(sn::field_plan(slot,sn::Profile::rapid).active)
            dials[k]=std::round(145825000.+orbit[4*k+2]*(145825000./145813000.));
        else dials[k]=dials.at(k-1);
    }
    const auto [low,high]=std::minmax_element(dials.begin(),dials.end());
    require(*low<145825000.&&*high>145825000.,"missing Doppler reversal");
    std::cout<<"tracked dial Hz "<<std::fixed<<std::setprecision(0)<<*low<<" to "<<*high
             <<std::defaultfloat<<std::setprecision(7)<<'\n';
    return dials;
}

// DSP timing only. Charge actual consume calls to a 20 ms input timeline.
// Do not bank idle time. A deadline miss invalidates a timing claim even
// if the decoder recovers from a recording that contains every field.
void echo_service(std::string_view mode) {
    using Clock=std::chrono::steady_clock;
    using Work=sn::PageReceiver::PilotWork;
    const auto original=input_pcm("nm");
    const bool tracked=mode=="tracked-service";
    const bool modeled=tracked||mode=="fixed-service";
    const auto dials=tracked?echo_dials("nm"):std::vector<double>{};
    for(const auto db:{clean,modeled?9.:15.}) {
        const auto seed=modeled?8473u:7501u;
        const double shift=tracked?(db==clean?-4000.:4000.):(db==clean?5500.:4422.);
        const auto pcm=modeled?model_if(original,"nm",tracked||db==clean,shift,db,seed,dials):
                             prepare(original,db,seed,false);
        sn::PageReceiver rx({},"0",{},false,{},sn::Profile::rapid);
        double available=0.,slowest=0.,least_slack=4.;
        unsigned keys=0,due=0,late=0,delivered=0;
        const auto check_page=[&](const sn::Reception& r) {
            if(!r.message)return;
            const auto& m=*r.message;
            require(!delivered++&&m.bytes==Bytes{'a','b','3','p','i'}&&m.utc==message_utc&&
                    !m.file&&!m.authenticated&&!m.save_allowed(),"unexpected echo service page");
        };
        echo_blocks([&](auto,double utc,bool gap,auto,auto at,auto count,bool adjacent) {
            const auto start=Clock::now();
            const auto elapsed=[&]{return std::chrono::duration<double>(Clock::now()-start).count();};
            const double end=utc+double(count)/rate;
            available=std::max(available,end);
            const double next=sn::slot_at(utc).utc+sn::spacing;
            const auto result=rx.consume(utc,std::span(pcm).subspan(at,count),gap,sn::Input::if12,{},
                [&]{return available-end+elapsed()>=radio_refinement_limit||
                           (adjacent&&available+elapsed()>=next-1.15);},
                adjacent?Work::defer:Work::immediate);
            available+=elapsed();
            if(!result)return;
            require(result->slot.utc==opening+4.*keys++,"echo receiver lost a key");
            check_page(*result);
            if(!adjacent)return;
            ++due;
            slowest=std::max(slowest,available-end);
            least_slack=std::min(least_slack,next-.95-available);
            late+=available>next-.95;
        });
        if(const auto r=rx.finish_pass())check_page(*r);
        require(keys==96&&due==63&&(db!=clean||delivered==1),"echo service lost the schedule or clean page");
        std::cout<<"Rapid echo 1x DSP db "<<db<<" seed "<<seed<<" "<<mode<<" reviewed "<<keys<<" before-key "<<due
                 <<" peak-lag-s "<<slowest<<" min-slack-s "<<least_slack<<" late "<<late
                 <<" verified "<<delivered<<" strong "<<rx.last_pass_strong()<<std::endl;
        if(modeled)require(delivered==1,"modeled IF service missed the page");
        require(!late,"echo DSP missed a transmit preparation deadline");
    }
}

unsigned run_replay(const fs::path& directory,bool expect_page) {
    Settings settings;
    settings.sonate_auto=true;
    Events events;
    unsigned deliveries=0;
    events.received=[&](tunnel::Message message) {
        ++deliveries;
        require(message.bytes==Bytes{'a','b','3','p','i'},
                "recorded IF delivered unexpected page contents");
        require(message.utc==message_utc&&!message.file&&!message.authenticated&&
                !message.save_allowed(),"recorded IF changed message time or trust attributes");
    };
    events.playback_complete=[] {throw std::runtime_error("receive replay attempted TX completion");};
    const auto result=replay_pass(directory/"capture.tsv",settings,events,{});
    std::cout<<result<<std::endl;
    if(expect_page)
        require(deliveries==1&&result.find("Rapid ")!=result.npos&&
                result.find("Rapid ")+6<result.size()&&
                result.find("1 verified",result.find("Rapid "))!=result.npos,
                "Auto replay did not verify exactly one unsigned Rapid message");
    else
        require(deliveries==0,"negative IF control delivered a page");
    return deliveries;
}

void echo_geometry() {
    TemporaryDirectory output;
    save_echo_geometry(output.path,input_pcm("nm"),145815200.);
    (void)run_replay(output.path,true);
}

void case_replay(std::string_view mode,std::string_view site,bool expect_page,unsigned seed=7112) {
    std::cout<<mode;
    if(mode=="nm14"||mode=="nm15")std::cout<<" seed "<<seed;
    std::cout<<": "<<std::flush;
    TemporaryDirectory output;
    auto pcm=input_pcm(site);
    const double noise_db=mode=="nm9"?9.:mode=="nm14"?14.:mode=="nm15"?15.:clean;
    const double shift=mode=="nm-late"?-1.10:0.;
    save_pair(output.path,pcm,site=="nm"?145815200.:145814690.,noise_db,
              mode=="nm9"?7101:seed,mode=="nm-cut",shift);
    (void)run_replay(output.path,expect_page);
}

// Bounded cost diagnostic. Do not treat short, cold measurements or
// nominally independent stages as a whole-pass throughput guarantee.
void cost(bool noisy) {
    const auto pcm=prepare(input_pcm("nm"),noisy?14.:clean,7112,false);
    constexpr unsigned first=30,last=42; // eight active Rapid keys, no complete page
    const auto window=[&](unsigned k){return std::span(pcm).subspan((4*k+1)*rate,3*rate);};
    const auto measure=[](const char* name,auto&& run) {
        const auto wall=std::chrono::steady_clock::now();
        const auto cpu=std::clock();
        run();
        const auto seconds=double(std::clock()-cpu)/CLOCKS_PER_SEC;
        std::cout<<name<<" cpu-s "<<seconds<<" wall-s "
                 <<std::chrono::duration<double>(std::chrono::steady_clock::now()-wall).count()<<'\n';
    };
    measure("project_if",[&] {
        for(unsigned k=first;k<last;++k) {
            const auto n=std::size_t(std::llround((sn::end_audio-sn::begin_audio)*rate));
            require(!sn::project_if(window(k).first(n),false,sn::begin_audio).pcm.empty(),
                    "missing IF projection");
        }
    });
    const auto feed=[&](auto& receiver) {
        for(unsigned k=first;k<last;++k) {
            const auto samples=window(k);
            for(unsigned i=0;i<samples.size();i+=block_samples)
                (void)receiver.consume(opening+4.*k+1.+double(i)/rate,
                    samples.subspan(i,block_samples),i==0,sn::Input::if12);
        }
        (void)receiver.finish_pass();
    };
    measure("carrier-only Rapid",[&] {feed(*sn::IfComparison::make(sn::IfTrials::reference));});
    constexpr std::array profiles{sn::Profile::sensitive,sn::Profile::balanced,sn::Profile::rapid};
    constexpr std::array names{"Sensitive","Balanced","Rapid"};
    std::array<unsigned,3> strong{};
    const auto coverage=[](const sn::PageReceiver& rx) {
        const auto& pass=rx.last_pass();
        require(pass.fields+pass.quiet==last-first,"incomplete timing slice");
        return pass.strong();
    };
    for(unsigned i=0;i<profiles.size();++i)measure(names[i],[&] {
        sn::PageReceiver rx({},"0",{},false,{},profiles[i]);
        feed(rx);
        strong[i]=coverage(rx);
    });
    measure("Auto",[&] {
        sn::ProfileReceiver rx({},"0",false,sn::Profile::rapid,true);
        feed(rx);
        for(unsigned i=0;i<profiles.size();++i)
            require(coverage(rx.at(i))==strong[i],"Auto changed single-profile coverage");
    });
}

// One serial Auto receiver, continuous 20 ms input and no sleeps. A block
// arrives every 20 ms at 1x. Charge each complete call against that interval,
// retaining any debt into the next block, including across both rollovers.
// This models the DSP queue only. It cannot certify hardware capture service.
void boundaries() {
    using Clock=std::chrono::steady_clock;
    const auto input=input_pcm("nm");
    const auto noise=prepare(input,0.,7201,false,true);
    const auto recorded=prepare(input,15.,7501,false);
    sn::ProfileReceiver rx({},"0",false,sn::Profile::rapid,true);
    constexpr double interval=double(block_samples)/rate;
    constexpr double limit=radio_refinement_limit;
    constexpr unsigned tail_keys=9;
    static_assert(pass_samples==sn::slots*4*rate&&pass_samples%block_samples==0);
    double debt=0,peak=0;
    unsigned deliveries=0,keys=0;
    const auto inspect=[&](const sn::ProfileReceiver::Results& results,bool finish) {
        for(unsigned i=0;i<rx.size();++i) {
            const auto& r=results[i];
            if(!finish)require(bool(r)==bool(results[0]),"Auto profiles lost field alignment");
            if(!r)continue;
            if(!finish)require(r->slot.utc==opening+(double(keys)-sn::slots)*sn::spacing,
                               "Auto skipped or repeated a scheduled key");
            if(!r->message)continue;
            const auto& m=*r->message;
            require(keys>=sn::slots&&rx.at(i).profile()==sn::Profile::rapid&&
                    m.bytes==Bytes{'a','b','3','p','i'}&&m.utc==message_utc&&
                    !m.file&&!m.authenticated&&!m.save_allowed(),"unexpected boundary delivery");
            require(++deliveries==1,"duplicate boundary delivery");
        }
        if(!finish&&results[0])++keys;
    };
    const auto feed=[&](std::string_view name,std::span<const float> pcm,bool finish) {
        const unsigned before=keys;
        const auto wall=Clock::now();
        const auto cpu=std::clock();
        double longest=0,local_peak=debt,finish_s=0;
        auto start=wall;
        const auto elapsed=[&]{return std::chrono::duration<double>(Clock::now()-start).count();};
        // The pressure predicate is read-only while the joined DSP workers
        // are running. No virtual idle time can be banked for later work.
        const sn::PageReceiver::Pressure pressure=[&]{return debt+elapsed()>=limit;};
        for(std::size_t i=0;i<pcm.size();i+=block_samples) {
            const double utc=opening+(double(before)-sn::slots)*sn::spacing+double(i)/rate;
            debt=std::max(0.,debt-interval);
            start=Clock::now();
            const auto result=rx.consume(utc,pcm.subspan(i,block_samples),!before&&!i,
                                         sn::Input::if12,{},pressure);
            const auto seconds=elapsed();
            longest=std::max(longest,seconds);
            debt+=seconds;
            local_peak=std::max(local_peak,debt);
            inspect(result,false);
        }
        require(keys-before==pcm.size()/(4*rate),"incomplete boundary segment");
        if(finish) {
            start=Clock::now();
            const auto result=rx.finish_pass(pressure);
            finish_s=elapsed();
            debt+=finish_s;
            local_peak=std::max(local_peak,debt);
            inspect(result,true);
        }
        peak=std::max(peak,local_peak);
        bool limited=false;
        for(unsigned i=0;i<rx.size();++i) {
            const auto& summary=finish?rx.at(i).last_pass():rx.at(i).pass();
            require(summary.fields+summary.quiet==keys,"Auto boundary count lost a key");
            limited|=summary.refinement_limited;
        }
        std::cout<<"Auto 1x DSP model "<<name<<" keys "<<keys-before
                 <<" wall-s "<<std::chrono::duration<double>(Clock::now()-wall).count()
                 <<" cpu-s "<<double(std::clock()-cpu)/CLOCKS_PER_SEC
                 <<" max-consume-s "<<longest<<" finish-s "<<finish_s
                 <<" peak-debt-s "<<local_peak<<" tail-debt-s "<<debt
                 <<" limited-so-far "<<limited<<" verified-so-far "<<deliveries<<std::endl;
    };
    // First block of the next field triggers refinement of the preceding
    // segment when its acquisition interval completes. The tail also gives
    // the last burst time to drain, then exercises an explicit pass end.
    feed("synthetic noise 7201",noise,false);
    feed("Alamogordo IF +15 dB 7501",recorded,false);
    feed("synthetic noise tail",std::span(noise).first(tail_keys*4*rate),true);
    std::cout<<"Auto 1x DSP model peak-debt-s "<<peak<<" limit-s "<<limit
             <<" four-second-overflow "<<(peak*radio_sample_rate>=radio_queue_samples)
             <<" verified "<<deliveries<<std::endl;
}

// Two chronological stretches of the same pass. Each contains only 12
// active fields, hence at most 48 of the minimum 54 page coordinates.
// Force the fitted matcher to establish its continuation independently of
// any successful ordinary receiver on the same PCM.
void matched_continuation(sn::IfTrials trial=sn::IfTrials::matched) {
    const auto pcm=prepare(input_pcm("nm"),clean,7201,false);
    const auto rx=sn::IfComparison::make(trial);
    // Move by a multiple of both the 96-pilot and 225-key coordinate
    // periods. The same two halves would verify if stale evidence leaked.
    constexpr double later=7*7200*sn::spacing;
    struct Segment {unsigned first; double shift; bool delivers;};
    for(auto [first,shift,delivers]:std::array<Segment,4>{{
            {18,0,false},{36,later,false},{18,0,false},{36,0,true}}}) {
        unsigned active=0;
        for(unsigned k=first;k<first+18;++k) {
            const auto slot=sn::slot_at(opening+shift+4.*k);
            active+=sn::field_plan(slot,sn::Profile::rapid).active;
            for(unsigned i=0;i<3*rate;i+=block_samples) {
                const auto offset=(4*k+1)*rate+i;
                const auto result=rx->consume(slot.utc+1.+double(i)/rate,
                    std::span(pcm).subspan(offset,block_samples),i==0,sn::Input::if12);
                require(!result||!result->message,"matched continuation delivered before fitting");
            }
        }
        require(active==12,"unexpected split-window geometry");
        const auto hit=rx->finish_pass();
        if(!delivers)require(!hit||!hit->message,"matched half-pass used stale evidence");
        else {
            require(hit&&hit->continuation&&hit->refined&&hit->ranked&&hit->message,
                    "two partial matched histories failed to verify together");
            const auto& m=*hit->message;
            require(m.bytes==Bytes{'a','b','3','p','i'}&&m.utc==message_utc&&
                    !m.file&&!m.authenticated&&!m.save_allowed(),"invalid matched continuation");
        }
    }
}

// Each trial acquires its own center and timing from identical samples.
// Compare positives only after the ordinary decoder has emitted a message.
// A negative control must deliver nothing on any path.
void compare(std::string_view mode,double db,unsigned seed,sn::IfTrials trial) {
    const bool extended=trial==sn::IfTrials::extended;
    const bool adaptive=trial==sn::IfTrials::adaptive;
    const bool match=extended||adaptive||trial==sn::IfTrials::matched;
    const bool integrated=trial==sn::IfTrials::automatic;
    const bool noise=mode=="noise",late=mode=="late";
    const bool masked=mode=="intermittent",whole=mode=="whole";
    const bool cut=mode=="cut"||late||mode=="half"||mode=="quarter"||masked;
    require(cut||noise||whole||mode=="nm"||mode=="fw","unknown paired IF impairment");
    require((std::isfinite(db)&&db>=-50&&db<=30)||(!noise&&db==clean),"invalid noise level");
    const auto gain=masked?1.:mode=="half"?.5:mode=="quarter"?.25:0.;
    auto pcm=prepare(input_pcm(mode=="fw"?"fw":"nm"),db,seed,cut,noise,gain,masked);
    if(whole) {
        require(db==clean,"whole recording fade expects -inf added noise");
        for(std::size_t i=0;i<pcm.size();++i)pcm[i]*=float(sonate_capture::detail::carrier_envelope(i));
    }
    const auto reference=sn::IfComparison::make(trial);
    const auto history=sn::IfComparison::make(sn::IfTrials::history);
    const auto joint=sn::IfComparison::make(sn::IfTrials::coherent);
    struct Counts {
        unsigned strong=0,quiet=0,delivered=0,first=0;
        sn::Evidence broad,fitted;
    };
    Counts a,b,c;
    const auto trace=[](Counts& c) {
        return [&c](sn::Slot slot,std::string_view stage,unsigned lane,const sn::Decision& d) {
            const auto field=sn::field_plan(slot,sn::Profile::rapid);
            if(!field.active||lane>=field.count)return;
            if(stage=="scheduled")c.broad.add(field.positions[lane],d);
            if(stage=="fit-history"||stage=="fit-coherent")c.fitted.add(field.positions[lane],d);
        };
    };
    std::array<std::array<sn::Decision,sn::coordinates>,3> picks{};
    decltype(picks) off{};
    std::array<std::vector<float>,3> gaps,control;
    std::array<unsigned,3> verified{};
    unsigned pilots=0,long_pilots=0,adaptive_pilots=0;
    std::string verified_stage;
    if(integrated)reference->trace([&](sn::Slot,std::string_view stage,unsigned,const sn::Decision&) {
        if(stage=="match-pilot")++pilots;
        if(stage=="long-pilot")++long_pilots;
        if(stage=="adaptive-pilot")++adaptive_pilots;
        if(stage.starts_with("verified-"))verified_stage=stage;
    });
    else if(match)reference->trace([&](sn::Slot slot,std::string_view stage,unsigned lane,const sn::Decision& d) {
        if(stage==(adaptive?"adaptive-pilot":extended?"long-pilot":"match-pilot"))++pilots;
        const auto labels=adaptive?std::array{"adaptive-character","adaptive-half","adaptive-lane"}:
                          extended?std::array{"long-character","long-half","long-lane"}:
                                   std::array{"match-character","match-half","match-lane"};
        constexpr std::array background{"off-character","off-half","off-lane"};
        const auto passes=adaptive?std::array{"verified-adaptive-character","verified-adaptive-half","verified-adaptive-lane"}:
                          extended?std::array{"verified-long-character","verified-long-half","verified-long-lane"}:
                                   std::array{"verified-character","verified-half","verified-lane"};
        const auto field=sn::field_plan(slot,sn::Profile::rapid);
        for(unsigned j=0;j<labels.size();++j) {
            if(stage==passes[j])++verified[j];
            const bool displaced=stage==background[j];
            if((stage!=labels[j]&&!displaced)||lane>=field.count)continue;
            (displaced?control:gaps)[j].push_back(d.separation);
            auto& pick=(displaced?off:picks)[j][field.positions[lane]];
            if(d.separation>pick.separation)pick=d;
        }
    });
    else reference->trace(trace(a));
    history->trace(trace(b));
    joint->trace(trace(c));
    const auto result=[&](Counts& counts,unsigned k,const sn::Reception& r) {
        counts.strong=std::max(counts.strong,r.strong);
        if(r.quiet&&(r.decision.strong()||r.second.strong()||r.third.strong()||r.fourth.strong()))
            ++counts.quiet;
        if(!r.message)return;
        const auto& m=*r.message;
        require(!noise&&!late&&m.bytes==Bytes{'a','b','3','p','i'}&&m.utc==message_utc&&
            !m.file&&!m.authenticated&&!m.save_allowed(),"unexpected paired delivery");
        require(!counts.delivered++,"duplicate paired delivery");
        counts.first=k;
    };
    const auto samples=std::span(pcm);
    for(unsigned k=0;k<sn::slots;++k) {
        const auto slot=sn::slot_at(opening+4.*k);
        const auto offset=std::size_t((4*k+1)*rate)+(late?52800:0);
        // Do not extend the shifted control by padding a partial tail.
        for(unsigned start=0;start+block_samples<=3*rate&&offset+start+block_samples<=pcm.size();
            start+=block_samples) {
            const auto feed=[&](sn::PageReceiver& rx,Counts& c) {
                if(auto r=rx.consume(slot.utc+1.+double(start)/rate,
                    samples.subspan(offset+start,block_samples),start==0,sn::Input::if12))
                    result(c,k+1,*r);
            };
            feed(*reference,a);
            if(!match&&!integrated){feed(*history,b);feed(*joint,c);}
        }
    }
    const auto began=std::chrono::steady_clock::now();
    if(auto hit=reference->finish_pass())result(a,sn::slots,*hit);
    const auto finish=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
    if(integrated) {
        require(unsigned(pilots>0)+unsigned(long_pilots>0)+unsigned(adaptive_pilots>0)<=1,
                "receiver ran multiple detailed waveform searches on the same segment");
        std::cout<<mode<<' '<<db<<' '<<seed<<" Rapid pilots "<<pilots<<" long-pilots "<<long_pilots
                 <<" adaptive-pilots "<<adaptive_pilots
                 <<" verified "<<a.delivered<<" first "<<a.first<<" finish-s "<<finish<<' '
                 <<verified_stage<<'\n';
        return;
    }
    if(auto hit=history->finish_pass())result(b,sn::slots,*hit);
    if(auto hit=joint->finish_pass())result(c,sn::slots,*hit);
    // Ground truth for post-decode error accounting only.
    std::array<unsigned,sn::coordinates> truth{};
    std::ifstream table(fs::path(SONATE_IF_ARCHIVE)/"replay/positions.tsv");
    std::string row;
    require(bool(std::getline(table,row))&&row.find("verified_word")!=row.npos,"missing audit header");
    for(unsigned i=0;i<truth.size();++i) {
        require(bool(std::getline(table,row)),"missing audit row");
        std::istringstream fields(row);
        unsigned pos;
        std::string skip;
        require(bool(fields>>pos>>skip>>skip>>skip>>skip>>skip>>truth[i])&&pos==i&&truth[i]<256,
                "invalid position audit");
    }
    if(match) {
        constexpr std::array names{"character","half","lane"};
        require(bool(a.delivered)==(verified[0]+verified[1]+verified[2]!=0),"matched verification mismatch");
        for(unsigned j=0;j<3;++j) {
            const auto& bank=picks[j];
            if((mode=="nm"||mode=="fw")&&db==clean)
                require(control[j].size()>=sn::source_count,
                        "original-audio pass omitted the displaced waveform challenge");
            const auto quantile=[](std::vector<float>& samples,unsigned percentile) {
                if(samples.empty())return 0.f;
                std::ranges::sort(samples);
                return samples[(samples.size()-1)*percentile/100];
            };
            // Even if we donate the on-time pilot and omit the usual
            // marker rejection, no displaced ranked page may verify.
            std::vector<unsigned> null_order;
            for(unsigned pos=0;pos<off[j].size();++pos)
                if(off[j][pos].separation>0)null_order.push_back(pos);
            if((mode=="nm"||mode=="fw")&&db==clean)
                require(null_order.size()>=sn::source_count,"too few distinct displaced positions");
            std::stable_sort(null_order.begin(),null_order.end(),[&](unsigned x,unsigned y) {
                return off[j][x].separation>off[j][y].separation;
            });
            const auto reject_displaced=[&] {
                sn::Observations background;
                for(unsigned pos:null_order) {
                    background.at[pos]=off[j][pos].value;
                    if(background.count()>=sn::source_count&&background.count()%2==0)
                        require(!background.verify(),"displaced matched control verified");
                }
            };
            reject_displaced();
            std::vector<unsigned> order;
            for(unsigned pos=0;pos<bank.size();++pos)if(bank[pos].separation>0)order.push_back(pos);
            std::stable_sort(order.begin(),order.end(),[&](unsigned x,unsigned y) {
                return bank[x].separation>bank[y].separation;
            });
            unsigned wrong=0,head=0;
            for(unsigned i=0;i<order.size();++i)if(bank[order[i]].value!=truth[order[i]]) {
                ++wrong;
                if(i<sn::source_count)++head;
            }
            std::cout<<mode<<' '<<db<<' '<<seed<<(adaptive?" adaptive ":extended?" extended ":" ")<<names[j]<<" pilots "<<pilots<<" choices "
                     <<order.size()<<" wrong "<<wrong<<" wrong-in-first-54 "<<head
                     <<" verified "<<verified[j]
                     <<" median "<<quantile(gaps[j],50)
                     <<" off-count "<<control[j].size()<<" off-median "<<quantile(control[j],50)
                     <<" off-p90 "<<quantile(control[j],90)<<" finish-s "<<finish<<'\n';
        }
        // A successful delivery can mask a loss in one independent ranking.
        // Preserve all three results and displaced checks in the failure log.
        if((mode=="nm"||mode=="fw")&&db==clean)
            require(verified==std::array<unsigned,3>{1,1,1},
                    "an independent matched IF trial failed on original audio");
        return;
    }
    const auto errors=[&](const sn::Evidence& evidence) {
        unsigned n=0;
        for(unsigned i=0;i<sn::coordinates;++i) {
            const auto& d=evidence.decisions[i];
            if(d.strong()&&d.value!=truth[i])++n;
        }
        return n;
    };
    const auto print=[&](std::string_view name,const Counts& counts) {
        std::cout<<mode<<' '<<db<<' '<<seed<<' '<<name<<" strong "<<counts.strong
                 <<" broad "<<counts.broad.strong()<<" wrong "<<errors(counts.broad);
        if(name!="reference")std::cout<<" fit "<<counts.fitted.strong()<<" fit-wrong "<<errors(counts.fitted);
        std::cout<<" quiet "<<counts.quiet<<" verified "<<counts.delivered<<" first "<<counts.first<<'\n';
    };
    print("reference",a);print("history",b);print("coherent",c);
}
}

int main(int argc,char** argv)try {
    // Translate a whole continuous recording before applying any PTT cuts.
    // The fresh GUI Auto receiver sees only a capture pair. An optional
    // new directory retains that same pair for opening in the desktop GUI.
    const bool negative=argc==6&&std::string_view(argv[1])=="tracked-negative";
    const bool tracked=negative||((argc==6||argc==7)&&std::string_view(argv[1])=="tracked");
    if(tracked||((argc==8||argc==9)&&std::string_view(argv[1])=="fixed")) {
        const std::string_view site=argv[2],motion=tracked?"orbit":argv[3],windows=tracked?"station":argv[4];
        const int arg=tracked?3:5;
        require((motion=="raw"||motion=="shift"||motion=="orbit")&&
                (windows=="full"||windows=="station"),"invalid IF recording geometry");
        const double hz=std::stod(argv[arg]),db=std::stod(argv[arg+1]);
        const unsigned seed=std::stoul(argv[arg+2]);
        const auto raw=input_pcm(site);
        require(motion!="raw"||hz==0,"raw input cannot be translated");
        const auto dials=tracked?echo_dials(site):std::vector<double>{};
        auto pcm=motion=="raw"?prepare(raw,db,seed,false):model_if(raw,site,motion=="orbit",hz,db,seed,dials);
        TemporaryDirectory scratch;
        const fs::path out=argc==arg+4?fs::path(argv[arg+3]):scratch.path;
        if(argc==arg+4)require(fs::create_directory(out),"capture destination must be new");
        std::cout<<"source "<<site<<" motion "<<motion<<" windows "<<windows<<" added-Hz "<<hz
                 <<" dB "<<db<<" seed "<<seed<<std::endl;
        if(windows=="station")save_station_windows(out,pcm,145825000.,dials);
        else save_pcm(out,std::move(pcm),145825000.,0.);
        const auto start=std::chrono::steady_clock::now();
        run_replay(out,!negative);
        std::cout<<"Auto replay wall-s "<<std::chrono::duration<double>(
            std::chrono::steady_clock::now()-start).count()<<std::endl;
        return 0;
    }
    if(argc==1) {
        case_replay("nm","nm",true);
        echo_geometry();
        case_replay("fw","fw",true);
        case_replay("nm-cut","nm",true);
        case_replay("nm14","nm",true);
        // On the held-out draw none of the three ordinary Rapid trials
        // verified independently. Exercise the unified waveform search.
        case_replay("nm14","nm",true,7501);
        // These +15 dB samples missed on both previous waveform fits.
        case_replay("nm15","nm",true,7501);
        // The undamaged Auto replays deliver before refinement. Also
        // exercise the real template fallback and its off-time controls.
        compare("nm",clean,7201,sn::IfTrials::matched);
        matched_continuation();
        compare("nm",clean,7201,sn::IfTrials::extended);
        matched_continuation(sn::IfTrials::extended);
        compare("nm",clean,7201,sn::IfTrials::adaptive);
        matched_continuation(sn::IfTrials::adaptive);
        return 0;
    }
    if(argc==5) {
        const std::string_view command=argv[1];
        require(command=="compare"||command=="match"||command=="extended"||command=="adaptive"||command=="integrated",
                "unknown IF receiver comparison");
        const auto trial=command=="compare"?sn::IfTrials::reference:
                         command=="match"?sn::IfTrials::matched:
                         command=="adaptive"?sn::IfTrials::adaptive:
                         command=="extended"?sn::IfTrials::extended:sn::IfTrials::automatic;
        compare(argv[2],std::stod(argv[3]),std::stoul(argv[4]),trial);
        return 0;
    }
    if(argc==3&&(std::string_view(argv[1])=="nm14"||std::string_view(argv[1])=="nm15")) {
        case_replay(argv[1],"nm",true,std::stoul(argv[2]));
        return 0;
    }
    require(argc==2,"usage: test_tunnel_sonate_if_recording [nm|fw|nm-cut|nm9|nm14 [SEED]|nm15 [SEED]|nm-late|echo-geometry|echo-service|fixed-service|tracked-service|split|cost|cost-weak|boundaries] "
            "or tracked nm|fw HZ DB SEED [NEW_DIRECTORY] or tracked-negative nm|fw HZ DB SEED or fixed nm|fw raw|shift|orbit station|full HZ DB SEED [NEW_DIRECTORY] "
            "or compare|match|extended|adaptive|integrated nm|fw|half|quarter|intermittent|whole|cut|noise|late DB SEED");
    const std::string_view mode=argv[1];
    if(mode=="nm")case_replay(mode,"nm",true);
    else if(mode=="nm-cut")case_replay(mode,"nm",true);
    else if(mode=="fw")case_replay(mode,"fw",true);
    else if(mode=="nm9"||mode=="nm14")case_replay(mode,"nm",true);
    else if(mode=="nm15")case_replay(mode,"nm",true,7501);
    else if(mode=="nm-late")case_replay(mode,"nm",false);
    else if(mode=="echo-geometry")echo_geometry();
    else if(mode=="echo-service"||mode=="fixed-service"||mode=="tracked-service")echo_service(mode);
    else if(mode=="split")matched_continuation();
    else if(mode=="boundaries")boundaries();
    else if(mode=="cost"||mode=="cost-weak")cost(mode=="cost-weak");
    else throw std::runtime_error("unknown IF recording test mode");
    return 0;
}catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
