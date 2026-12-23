#include "datapump/legacy/bpl.hpp"
#include "legacy_time_check.hpp"
#include <array>
#include <cmath>
#include <numbers>
#include <type_traits>
#include <vector>
using time_test::require;
using datapump::legacy::BplDecoder;
using datapump::legacy::BplObservation;
using datapump::legacy::bpl_description;
static_assert(std::is_trivially_copyable_v<BplObservation> && sizeof(BplObservation)<=24);
// Check the ITU-R M.589-3 Table 4 mapping and frame rejection separately
// from the audio detector. These are algebra checks, not an RF capture.
namespace datapump::legacy::bpl_detail {
int symbol(const std::array<int,6>&);
bool valid_frame(const std::array<int,30>&);
bool valid_crc(const std::array<int,30>&);
}

namespace { void positive_pcm(int,int,int fault=0); }
int main() {
    positive_pcm(0,1); positive_pcm(137,1); positive_pcm(479,1); positive_pcm(137,2);
    // These are valid RS/CRC frames with invalid calendar/time fields.
    positive_pcm(137,1,1); positive_pcm(137,1,2); positive_pcm(137,2,3);
    positive_pcm(137,3,4);
    using namespace datapump::legacy::bpl_detail;
    require(symbol({-1,-1,0,0,1,1})==0);
    require(symbol({1,0,0,0,0,-1})==127);
    require(symbol({0,0,0,0,0,0})==-1);
    std::array<int,30> zero{}; zero.fill(127);
    require(valid_frame(zero));
    zero[0]=0; require(!valid_frame(zero));
    zero.fill(0); require(valid_crc(zero));
    zero[20]=1; require(!valid_crc(zero));
    auto run=[](int mode) {
        int hits=0;
        BplDecoder d([&](double hz,BplObservation report){
            require(hz==1000.); require(report.kind==BplObservation::Kind::group);
            require(!report.has_time());
            require(bpl_description(report,true)=="60 ms pulse groups · station unverified");
            require(bpl_description(report)=="100 kHz Loran/Eurofix 60 ms group candidate; UTC and station unverified");
            ++hits;
        });
        std::vector<float> data(8000*2);
        unsigned seed=42;
        for(std::size_t i=0;i<data.size();++i) {
            seed=1664525*seed+1013904223;
            const int p=int((i+137)%480);
            bool pulse=p<64||(p>=72&&p<80);
            double tone=std::sin(2*std::numbers::pi*1000*double(i)/8000.);
            if(mode==0) data[i]=float(pulse?tone:0);
            if(mode==1) data[i]=float(tone);
            if(mode==2) data[i]=float(double(seed)/4294967296.-0.5);
            if(mode==3) data[i]=float((i%8000<80)?tone:0);
        }
        for(std::size_t i=0;i<data.size();i+=73)
            d.push(std::span(data).subspan(i,std::min<std::size_t>(73,data.size()-i)));
        return hits;
    };
    require(run(0)>0);
    require(run(1)==0);
    require(run(2)==0);
    require(run(3)==0);
}


namespace {
// Independent polynomial encoder for a synthetic ITU timing frame.
unsigned gf_mul(unsigned a,unsigned b) {
    unsigned r=0;
    for(int i=0;i<7;++i) {
        if(b&1) r^=a;
        b>>=1; a<<=1;
        if(a&128) a^=0x89;
    }
    return r;
}
unsigned alpha(unsigned n) {
    unsigned v=1;
    while(n--) v=gf_mul(v,2);
    return v;
}
int as_symbol(unsigned v) {
    if(!v) return 127;
    for(int i=0;i<127;++i) if(alpha(i)==v) return i;
    require(false); return -1;
}
constexpr std::array<std::string_view,128> patterns{
    "--00++","--0+0+","--0++0","--+00+","--+0+0","--++00","-0-0++","-0-+0+",
    "-0-++0","-00-++","-00+-+","-00++-","-0+-0+","-0+-+0","-0+0-+","-0+0+-",
    "-0++-0","-0++0-","-+-00+","-+-0+0","-+-+00","-+0-0+","-+0-+0","-+00-+",
    "-+00+-","-+0+-0","-+0+0-","-++-00","-++0-0","-++00-","0--0++","0--+0+",
    "0--++0","0-0-++","0-0+-+","0-0++-","0-+-0+","0-+-+0","0-+0-+","0-+0+-",
    "0-++-0","0-++0-","00--++","00-+-+","00-++-","00+--+","00+-+-","00++--",
    "0+--0+","0+--+0","0+-0-+","0+-0+-","0+-+-0","0+-+0-","0+0--+","0+0-+-",
    "0+0+--","0++--0","0++-0-","0++0--","+--00+","+--0+0","+--+00","+-0-0+",
    "+-0-+0","+-00-+","+-00+-","+-0+-0","+-0+0-","+-+-00","+-+0-0","+-+00-",
    "+0--0+","+0--+0","+0-0-+","+0-0+-","+0-+-0","+0-+0-","+00--+","+00-+-",
    "+00+--","+0+--0","+0+-0-","+0+0--","++--00","++-0-0","++-00-","++0--0",
    "++0-0-","++00--","-0000+","-000+0","-00+00","-0+000","-+0000","0-000+",
    "0-00+0","0-0+00","0-+000","00-00+","00-0+0","00-+00","000-0+","000-+0",
    "0000-+","0000+-","000+-0","000+0-","00+-00","00+0-0","00+00-","0+-000",
    "0+0-00","0+00-0","0+000-","+-0000","+0-000","+00-00","+000-0","+-+-+-",
    "-+-+-+","+-+--+","-+-++-","+--+-+","-++-+-","+--++-","-++--+","+0000-"
};
std::array<int,30> encode(int subtype,int fault) {
    std::array<int,70> bits{};
    auto put=[&](int first,int count,unsigned value) {
        for(int i=0;i<count;++i) bits[first-1+i]=(value>>i)&1;
    };
    put(1,4,4); put(5,2,subtype); put(7,2,1); put(9,5,13);
    if(fault==1)put(9,5,31);
    put(14,6,24); put(20,6,35);
    if(subtype==1) {
        put(26,6,26); put(32,4,fault==2?13:12); put(36,5,23); put(41,7,37);
    } else {
        put(26,10,fault==3?1000:321); put(36,10,654); put(46,7,42); put(53,4,3);
    }
    unsigned rem=0;
    for(int i=55;i>=-14;--i) {
        rem=(rem<<1)|(i>=0?bits[i]:0);
        if(rem&0x4000) rem^=0x60b1;
    }
    for(int i=0;i<14;++i) bits[56+i]=(rem>>i)&1;
    std::array<unsigned,21> gen{}; gen[0]=1;
    for(int k=1;k<=20;++k) {
        auto old=gen; gen.fill(0);
        for(int j=0;j<k;++j) {
            gen[j]^=gf_mul(old[j],alpha(k));
            gen[j+1]^=old[j];
        }
    }
    std::array<unsigned,30> polynomial{};
    std::array<int,30> result{};
    for(int i=0;i<10;++i) {
        unsigned v=0;
        for(int j=0;j<7;++j) v|=bits[i*7+j]<<j;
        result[20+i]=int(v);
        polynomial[20+i]=v==127?0:alpha(v);
    }
    for(int i=29;i>=20;--i) {
        auto lead=polynomial[i];
        for(int j=0;j<=20;++j) polynomial[i-20+j]^=gf_mul(lead,gen[j]);
    }
    for(int i=0;i<20;++i) result[i]=as_symbol(polynomial[i]);
    return result;
}
void positive_pcm(int offset,int subtype,int fault) {
    const auto frame=encode(subtype,fault);
    require(datapump::legacy::bpl_detail::valid_frame(frame));
    require(datapump::legacy::bpl_detail::valid_crc(frame));
    int hits=0;
    BplDecoder decoder([&](double hz,BplObservation msg) {
        require(hz==1000.);
        if(!msg.has_time())return;
        require(!fault);
        require(msg.hour==13 && msg.minute==24 && msg.second==35 && msg.status==1);
        if(subtype==1) {
            require(msg.kind==BplObservation::Kind::type_i);
            require(msg.year==2026 && msg.month==12 && msg.day==23 && msg.tai_utc==37);
            require(bpl_description(msg,true)=="BPL type I candidate 2026-12-23 13:24:35");
            require(bpl_description(msg).find("status 1 TAI-UTC 37 s deviation 0")!=std::string::npos);
            ++hits;
        }
        if(subtype==2) {
            require(msg.kind==BplObservation::Kind::type_ii);
            require(msg.millisecond==321 && msg.microsecond==654 && msg.ten_nanoseconds==42 && msg.logo==3);
            require(bpl_description(msg,true)=="BPL type II candidate 13:24:35.32165442");
            require(bpl_description(msg).find("status 1 station logo 3")!=std::string::npos);
            ++hits;
        }
    });
    std::vector<float> pcm(480*30*4+offset);
    for(std::size_t i=offset;i<pcm.size();++i) {
        auto n=i-offset;
        int group=int(n/480)%30, sample=int(n%480);
        int pulse=sample/8;
        if(pulse>9 || pulse==8) continue;
        double shift=0;
        if(pulse>=2 && pulse<=7) {
            char c=patterns[frame[group]][pulse-2];
            shift=c=='+'?1:c=='-'?-1:0;
        }
        double angle=2*std::numbers::pi*double(i)/8.-shift*std::numbers::pi/5;
        pcm[i]=float(std::sin(angle));
    }
    decoder.push(pcm);
    require(fault?hits==0:hits>0);
}
}
