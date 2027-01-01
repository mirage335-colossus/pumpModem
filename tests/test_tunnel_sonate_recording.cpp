// Offline replay of the 2026-12-29 continuation. The station clock assigns
// positions. No TX events, received lengths or reference bytes feed acquisition.
#include "tunnel_scheduled96.hpp"
#include "gui/tunnel/pass_replay.hpp"
#include <bit>
#include <bitset>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <tuple>

namespace {
namespace fs=std::filesystem;
using namespace scheduled96;
constexpr double first=1798584738., spacing=4.;
constexpr unsigned input_rate=48000;
static_assert(input_rate==sample_rate*4&&sizeof(float)==4);

void require(bool ok,const char* why) {
    if(!ok)throw std::runtime_error(why);
}

Observations prior(const fs::path& directory) {
    std::ifstream in(directory/"prior.csv");
    Observations result;
    unsigned slot,value;
    for(unsigned i=0;i<25;++i) {
        require((in>>slot>>value)&&slot<source_count&&value<choices&&!result.at[slot],
                "invalid earlier decision");
        result.at[slot]=value;
    }
    require((in>>std::ws).eof(),"extra earlier decisions");
    return result;
}

struct Interval {
    double origin{};
    std::vector<float> pcm;
};

// Preserve the first contiguous recording through 2.34 s per public slot.
// Read the original 48 ksample/s mono samples in capture order. The final
// station slot annotation in rx.tsv is deliberately ignored.
std::array<Interval,slots> read_audio(const fs::path& directory) {
    std::ifstream map(directory/"rx.tsv"),audio(directory/"rx.f32",std::ios::binary);
    std::string line;
    require(audio&&std::getline(map,line)&&line.starts_with("utc\toffset\tcount\trx_hz\tgap"),
            "missing station audio or capture map");
    std::array<Interval,slots> intervals{};
    std::array<float,4800> block{};
    std::size_t cursor=0;
    double previous=0;
    while(std::getline(map,line)) {
        std::istringstream row(line);
        double utc,dial;
        std::size_t offset,count;
        int gap;
        require((row>>utc>>offset>>count>>dial>>gap)&&std::isfinite(utc)&&utc>=previous&&
                offset==cursor&&count>0&&count<=block.size()&&count%4==0&&(gap==0||gap==1),
                "invalid station sample cursor");
        previous=utc;
        require(bool(audio.read(reinterpret_cast<char*>(block.data()),count*sizeof(float))),
                "short station recording");
        cursor+=count;
        if(utc<first||utc>=first+spacing*slots)continue;
        const unsigned i=unsigned((utc-first)/spacing);
        const double relative=utc-(first+i*spacing);
        if(relative<1.||relative>=2.34)continue;
        auto& [origin,pcm]=intervals[i];
        if(gap||pcm.empty()||std::abs(relative-origin-pcm.size()/double(sample_rate))>.05) {
            origin=relative;
            pcm.clear();
        }
        const auto end=std::size_t(std::llround((2.34-origin)*sample_rate));
        if constexpr(std::endian::native==std::endian::big)
            for(auto& x:std::span{block}.first(count)) {
                auto bytes=std::bit_cast<std::array<unsigned char,4>>(x);
                std::reverse(bytes.begin(),bytes.end());
                x=std::bit_cast<float>(bytes);
            }
        for(unsigned j=0;j<count&&pcm.size()<end;j+=4)
            pcm.push_back(.25f*(block[j]+block[j+1]+block[j+2]+block[j+3]));
    }
    require(map.eof()&&audio.peek()==std::char_traits<char>::eof(),"capture map size mismatch");
    return intervals;
}

void check_page(const std::optional<Message>& result) {
    if(result)require(result->bytes==Bytes{'a','b','3','p','i'}&&result->utc==1798544688&&
                      !result->file&&!result->authenticated&&!result->save_allowed(),
                      "unexpected recorded message or trust attributes");
}

// Exercise the application entry point on the original 48 kHz UTC capture.
// The calendar and timestamps bound which analog windows are passed. The
// receiver itself sees only sample blocks, gaps, UTC, and demodulation mode.
std::optional<Message> production_capture(const fs::path& directory,const Observations& earlier,
                                           common::Train& decisions,unsigned& initial_delivery) {
    std::ifstream map(directory/"rx.tsv"),audio(directory/"rx.f32",std::ios::binary);
    std::string line;
    require(audio&&std::getline(map,line),"missing capture for production receiver");
    PageReceiver receiver({},"0",earlier);
    std::array<float,4800> block{};
    std::size_t cursor=0;
    std::optional<Message> delivered;
    while(std::getline(map,line)) {
        std::istringstream row(line);
        double utc,dial;
        std::size_t offset,count;
        int gap;
        require((row>>utc>>offset>>count>>dial>>gap)&&offset==cursor&&
                count>0&&count<=block.size()&&count%4==0,"invalid production capture cursor");
        require(bool(audio.read(reinterpret_cast<char*>(block.data()),count*sizeof(float))),
                "short production capture");
        cursor+=count;
        if(utc<first-.5||utc>=first+slots*spacing)continue;
        if constexpr(std::endian::native==std::endian::big)
            for(auto& sample:std::span{block}.first(count)) {
                auto bytes=std::bit_cast<std::array<unsigned char,4>>(sample);
                std::reverse(bytes.begin(),bytes.end());
                sample=std::bit_cast<float>(bytes);
            }
        auto reception=receiver.consume(utc,std::span{block}.first(count),gap!=0,Input::fm);
        if(!reception)continue;
        decisions.at(reception->slot.pilot)=reception->decision;
        if(reception->message)initial_delivery=reception->slot.pilot+1;
        if(reception->message)delivered=reception->message;
    }
    if(auto last=receiver.finish_pass();last&&last->message)delivered=last->message;
    return delivered;
}

void replay(const fs::path& directory,double rise,unsigned seed) {
    auto intervals=read_audio(directory);
    const auto earlier=prior(directory);
    unsigned initial_delivery=0;
    common::Train captured{};
    Session live(earlier),refined(earlier);
    Detector detector;
    common::Windows windows{};
    common::Train decisions{};
    unsigned strict=0,ranked=0;
    for(unsigned i=0;i<slots;++i) {
        auto& [origin,x]=intervals[i];
        require(x.size()>=extent,"incomplete station interval");
        if(rise>0) {
            const double power=std::inner_product(x.begin(),x.end(),x.begin(),0.)/x.size();
            std::mt19937 rng(seed+10000*i);
            std::normal_distribution<float> noise(0,std::sqrt(power*(std::pow(10.,rise/10.)-1)));
            for(auto& sample:x)sample+=noise(rng);
        }
        windows[i]={x,origin};
        decisions[i]=detector.decide(i,x,origin);
        live.accept(decisions[i]);
        if(live.both&&!strict)strict=i+1;
        if(live.softBoth&&!ranked)ranked=i+1;
    }
    for(const auto& d:common::rescore(windows,decisions))refined.accept(d);
    for(const auto* branch:{&live,&refined}) {
        require(!branch->alone&&!branch->softAlone,"unexpected standalone page");
        check_page(branch->both);
        check_page(branch->softBoth);
    }
    const auto strong=live.independent.count();
    std::cout<<"positions="<<slots<<" prior="<<earlier.count()<<" strong="<<strong
             <<" strict_first="<<strict<<" ranked_first="<<ranked
             <<" replay_verified="<<bool(refined.softBoth);
    if(rise>0) {std::cout<<'\n';return;} // Added noise applies only to the 12 kHz measurement.
    const auto production=production_capture(directory,earlier,captured,initial_delivery);
    const auto production_strong=std::count_if(captured.begin(),captured.end(),[](auto d){return d.strong();});
    check_page(production);
    std::cout<<" production_strong="<<production_strong
             <<" production_first="<<initial_delivery<<" production_verified="<<bool(production)<<'\n';
    require(strong==31&&strict==81&&ranked==81&&refined.both&&refined.softBoth,
            "recorded continuation regression");

    require(!live.combined.verify("1"),"recording verified on a different channel");
    // Evaluate against the historical decisions only after both branches
    // finish. Weak maxima in the empty windows need not be bit-identical.
    std::ifstream reference(directory/"observations.csv");
    std::string line;
    require(bool(std::getline(reference,line)),"missing recorded observations");
    for(const auto& d:decisions) {
        require(bool(std::getline(reference,line)),"short reference");
        std::replace(line.begin(),line.end(),',',' ');
        std::istringstream row(line);
        Decision saved;
        require((row>>saved.slot>>saved.value>>saved.vote>>saved.ratio)&&saved.slot==d.slot&&
                saved.strong()==d.strong()&&(!saved.strong()||saved.value==d.value),
                "changed strong field decision");
        const auto &observed=captured.at(saved.slot);
        require(observed.strong()==saved.strong()&&(!saved.strong()||observed.value==saved.value),
                "UTC capture changed a strong field decision");
    }
    require(production&&production_strong==31&&initial_delivery==81,
            "production receiver did not recover the recorded continuation at 81");
    require(!std::getline(reference,line),"extra reference observations");
}

struct Field {
    double key{};
    double vote{},ratio{};
    unsigned position{},pilot{},value{},strong{};
};

std::vector<Field> fields31(const fs::path& dir) {
    std::ifstream in(dir/"station/preclose/decisions.tsv");
    std::string line;
    require(in&&std::getline(in,line)&&line.starts_with("key_epoch_utc\t"),
            "missing 31-Dec retained GUI decisions");
    std::vector<Field> out;
    unsigned row=0;
    while(std::getline(in,line)) {
        std::istringstream s(line);
        Field f;
        std::string local_time,label;
        double delay,hz,seconds;
        int polarity,tracked;
        require(bool(s>>f.key>>local_time>>label>>f.position>>f.pilot>>f.value>>
                     f.vote>>f.ratio>>delay>>hz>>seconds>>polarity>>tracked>>f.strong),
                "invalid 31-Dec retained decision row");
        const bool is_strong=f.vote>65.&&f.ratio>1.055;
        require((label=="pre"||label==std::to_string(++row))&&f.value<choices&&f.position<150&&f.pilot<slots&&
                (f.strong==0||f.strong==1)&&is_strong==bool(f.strong),
                "invalid decision fields or strong classification");
        if(label!="pre")out.push_back(f);
    }
    require(out.size()==93&&row==93,"31-Dec archive must contain scheduled fields 1–93 only");
    return out;
}

void december31(const fs::path& dir) {
    using namespace datapump::tunnel::sonate;
    const auto fields=fields31(dir);
    PageReceiver receiver({},"0");
    unsigned retained_strong=0;
    for(const auto& f:fields) {
        const auto slot=slot_at(f.key);
        require(slot.position==f.position&&slot.pilot==f.pilot,
                "retained GUI decision does not fit the public UTC calendar");
        Decision d;
        d.slot=f.pilot;d.value=f.value;d.vote=f.vote;d.ratio=f.ratio;
        const auto r=receiver.observe(f.key,d);
        require(!r.message,"incomplete retained GUI pass delivered a page");
        retained_strong+=f.strong;
    }
    require(retained_strong==53&&receiver.pass_strong()==53,
            "31-Dec GUI archive must expose its 53 strong local observations");
    require(!receiver.finish_pass()&&receiver.last_pass_strong()==53,
            "finish-pass statistics lost the 53 recorded positions");
    require(receiver.pass_strong()==0,"finished pass leaked into the next pass");
    const auto accepted_at=[&](double db) {
        return std::ranges::count_if(fields,[&](const Field& f) {
            return f.vote>65.*std::pow(10.,-db/10.)&&f.ratio>1.055;
        });
    };
    require(accepted_at(3.)==66&&accepted_at(6.)==83,
            "retained local relaxed-threshold census changed");

    // Replay just the calendar mask on the measured erasures. These
    // replies used the one-byte waveform. Never infer paired byte values
    // or a paired RF success rate from this counterfactual.
    for(const auto& [profile,period,minimum,maximum]:{
            std::tuple{Profile::balanced,3u,35u,36u},
            std::tuple{Profile::extended,6u,34u,37u},
            std::tuple{Profile::alternating,2u,26u,27u}}) {
        unsigned lo=slots,hi=0;
        for(unsigned phase=0;phase<period;++phase) {
            unsigned count=0;
            for(const auto& f:fields)
                if(f.strong&&field_plan(slot_at(f.key+phase*spacing),profile).active)++count;
            lo=std::min(lo,count);
            hi=std::max(hi,count);
        }
        require(lo==minimum&&hi==maximum,"quiet calendar changed the recorded loss-mask census");
    }

    const auto log_stats=[&](std::string_view stem) {
        std::array<unsigned,2> strong{},relaxed{};
        for(unsigned control=0;control<2;++control) {
            std::ifstream log(dir/"replay"/(std::string(stem)+(control?".control":"")+".log"));
            std::string line;
            unsigned fields=0,verified=0;
            while(std::getline(log,line)) {
                if(line.starts_with("slot_utc=")) {
                    auto token=[&](std::string_view name) {
                        const auto at=line.find(name);
                        require(at!=std::string::npos,"incomplete stored receiver decision");
                        const auto start=at+name.size();
                        const auto end=line.find(' ',start);
                        return std::stod(line.substr(start,end-start));
                    };
                    ++fields;
                    strong[control]+=token("field_strong=")==1.;
                    relaxed[control]+=token("vote=")>65.*std::pow(10.,-.3)&&
                                      token("ratio=")>1.055;
                    verified+=token("page_verified=")==1.;
                } else if(line.starts_with("capture_utc_begin=")) {
                    require(line.find("completed_fields=96")!=std::string::npos,
                            "stored replay did not cover the scheduled pass");
                    const auto at=line.find("strong_fields=");
                    require(at!=std::string::npos&&
                            std::stoul(line.substr(at+14))==strong[control],
                            "stored pass strong counter disagrees with field decisions");
                }
            }
            require(log.eof()&&fields==96&&verified==0,
                    "stored receiver path lost its erasure or page-integrity baseline");
        }
        return std::pair{strong,relaxed};
    };
    const auto fw=log_stats("FW2-SNif-1");
    const auto ntx=log_stats("NTX3-SNif-1");
    require(log_stats("FW2-SNfm-1").first==std::array<unsigned,2>{27,40}&&
            log_stats("NTX3-SNfm-1").first==std::array<unsigned,2>{34,47},
            "server FM off-time false-strong controls changed");
    require(fw.first==std::array<unsigned,2>{4,0}&&
            ntx.first==std::array<unsigned,2>{2,0}&&
            fw.second==std::array<unsigned,2>{51,53}&&
            ntx.second==std::array<unsigned,2>{44,46},
            "saved IF replay/late-control threshold census changed");
    // These counts expose why a relaxed analog gate cannot ship by itself:
    // 6 scheduled strong IF windows become 95 at -3 dB, while the shifted
    // windows produce 99. Each is an independent 96-field reproduction.

    // Synthetic tail isolates the 96-key segment boundary. These 97 test
    // decisions are generated here and are never counted as archived RF.
    PageReceiver synthetic({},"0");
    constexpr double first31=1798714094.;
    for(unsigned i=0;i<97;++i) {
        const auto slot=slot_at(first31+i*4.);
        Decision d;
        d.slot=slot.pilot;d.value=(i*73u+19u)&255u;d.vote=66.;d.ratio=1.06;
        (void)synthetic.observe(slot.utc,d);
        if(i==95)require(synthetic.pass_strong()==96,
                         "synthetic segment did not retain 96 distinct strong coordinates");
        if(i==96)require(synthetic.strong()==1&&synthetic.pass_strong()==97,
                         "a new pilot segment hid earlier positions from the same pass");
    }
    (void)synthetic.finish_pass();
    require(synthetic.last_pass_strong()==97&&synthetic.pass_strong()==0,
            "synthetic pass-end did not preserve the whole pass");

    for(auto [profile,period,active_per_cycle,cycle]:
        {std::tuple{Profile::balanced,225,2u,3u},std::tuple{Profile::extended,450,4u,6u},
         std::tuple{Profile::alternating,150,1u,2u}}) {
        std::array<unsigned,coordinates/2> pair_visits{};
        unsigned active=0,quiet=0;
        for(int offset=0;offset<period;++offset) {
            const auto p=field_plan(slot_at(first31+offset*4.),profile);
            if(!p.active) {require(p.count==0,"quiet field contains protected bytes");++quiet;continue;}
            require(p.count==2&&p.positions[0]!=p.positions[1]&&
                    p.positions[0]<coordinates&&p.positions[1]<coordinates&&
                    p.positions[0]/2==p.positions[1]/2,
                    "active paired field has invalid public positions");
            ++pair_visits[p.positions[0]/2];++active;
        }
        require(active==period/cycle*active_per_cycle&&quiet==period-active,
                "quiet profile active-key census changed");
        const unsigned expected_pair_visits=active_per_cycle==1?1:active_per_cycle;
        require(std::ranges::all_of(pair_visits,[&](unsigned n){return n==expected_pair_visits;}),
                "quiet profile does not cover public coordinates evenly");
        // No 96-key pass repeats a coordinate, including across its cycle
        // boundary. Coordinates may recur in later passes by design.
        for(int phase=0;phase<period;++phase) {
            std::bitset<coordinates> seen;
            for(int k=0;k<96;++k) {
                const auto p=field_plan(slot_at(first31+(phase+k)*4.),profile);
                if(!p.active)continue;
                require(!seen.test(p.positions[0])&&!seen.test(p.positions[1]),
                        "quiet profile repeats a coordinate within a 96-key pass");
                seen.set(p.positions[0]);seen.set(p.positions[1]);
            }
        }
        require(quiet>0,"quiet profile has no deliberate omissions");
    }
    std::cout<<"31-Dec retained strong="<<retained_strong
             <<" finish_strong="<<receiver.last_pass_strong()
             <<" synthetic_rollover=96+1 quiet_profiles=3"
             <<" IF_3dB_scheduled=95 shifted=99\n";
}
// The evening recording contains 25 strong Balanced pairs for a K=56
// page. Feed the GUI only the radio samples and their capture map. Other
// profile trials may see candidates, but cannot complete this page.
void evening_recording(const fs::path& directory) {
    namespace ui=datapump::gui::tunnel_ui;
    ui::Settings settings;
    settings.sonate_auto=true;
    ui::Events events;
    unsigned delivered=0;
    events.received=[&](auto){++delivered;};
    const auto result=ui::replay_pass(directory/"capture.tsv",settings,events,{});
    std::cout<<"31-Dec evening "<<result<<'\n';
    require(!delivered&&result.find("Balanced 50 strong / 0 verified")!=result.npos&&
            result.find("Sensitive ")!=result.npos&&result.find("Rapid ")!=result.npos,
            "Evening replay lost the 25 Balanced pairs or delivered a spurious message");
}
} // namespace

int main(int argc,char** argv)try {
    require(argc==1||argc==2||argc==4,"usage: test_tunnel_sonate_recording [DIRECTORY [RISE_DB SEED]]");
    const double rise=argc==4?std::stod(argv[2]):0.;
    require(std::isfinite(rise)&&rise>=0&&rise<=60,"invalid noise rise");
    replay(argc>1?argv[1]:SONATE_RECORDING,rise,argc==4?std::stoul(argv[3]):0);
    if(argc==1) {
        december31(SONATE_DECEMBER31);
        evening_recording(SONATE_EVENING);
    }
    return 0;
}catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
