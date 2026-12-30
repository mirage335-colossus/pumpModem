// Offline replay of the 2026-12-29 continuation. The station clock assigns
// positions. No TX events, received lengths or reference bytes feed acquisition.
#include "tunnel_scheduled96.hpp"
#include <bit>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>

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
} // namespace

int main(int argc,char** argv)try {
    require(argc==1||argc==2||argc==4,"usage: test_tunnel_sonate_recording [DIRECTORY [RISE_DB SEED]]");
    const double rise=argc==4?std::stod(argv[2]):0.;
    require(std::isfinite(rise)&&rise>=0&&rise<=60,"invalid noise rise");
    replay(argc>1?argv[1]:SONATE_RECORDING,rise,argc==4?std::stoul(argv[3]):0);
    return 0;
}catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
