// Offline, coarse OpenWebRX FFT waterfall analyzer for TO-108 experiments.
// Format notes: https://github.com/fotografm/nomadnet-waterfall (2026-12-29)
// OpenWebRX type 1 + ADPCM: 2053 bytes/frame, 2 IMA nibbles/byte, reset
// predictor/index at each frame, drop ten codec pad samples, divide by 100.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr std::size_t kFrameBytes = 2053;
constexpr std::size_t kBins = 4096;
constexpr std::array<int, 8> kIndexDelta{-1,-1,-1,-1,2,4,6,8};
constexpr std::array<int, 89> kSteps{7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
struct Row { double arrival; std::uint64_t cursor; long long center, rate; int fft; std::string codec; };
struct Frame { double t; std::vector<double> db; };
std::vector<int> decode(const std::uint8_t* p) {
    int pred=0, idx=0;
    std::vector<int> y; y.reserve(4116);
    for(std::size_t i=0;i<kFrameBytes;++i) for(int shift:{0,4}) {
        int c=(p[i]>>shift)&15, step=kSteps[idx];
        int d=(step>>3)+((c&1)?step>>2:0)+((c&2)?step>>1:0)+((c&4)?step:0);
        pred=std::clamp(pred+((c&8)?-d:d),-32768,32767);
        idx=std::clamp(idx+kIndexDelta[c&7],0,88); y.push_back(pred);
    }
    if(y.size()!=4106) throw std::runtime_error("ADPCM output length mismatch");
    y.erase(y.begin(),y.begin()+10);
    if(y.size()!=kBins) throw std::runtime_error("FFT bin count mismatch");
    return y;
}
std::vector<Row> read_rows(const std::string& path) {
    std::ifstream in(path); if(!in) throw std::runtime_error("cannot open frames TSV: "+path);
    std::string line; std::getline(in,line); std::vector<Row> rows;
    while(std::getline(in,line)) { std::istringstream s(line); Row r{};
        if(s>>r.arrival>>r.cursor>>r.center>>r.rate>>r.fft>>r.codec) rows.push_back(r);
    }
    return rows;
}
void analyze(const std::string& data_path,const std::string& meta_path,const std::string& label,std::ostream& out) {
    std::ifstream in(data_path,std::ios::binary|std::ios::ate); if(!in) throw std::runtime_error("cannot open FFT data: "+data_path);
    auto n=static_cast<std::uint64_t>(in.tellg()); in.seekg(0); std::vector<std::uint8_t> b(n);
    if(!in.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(b.size()))) throw std::runtime_error("short FFT read");
    auto rows=read_rows(meta_path); if(rows.empty()) throw std::runtime_error("empty frame metadata");
    if(b.size()%kFrameBytes) throw std::runtime_error("FFT data has trailing partial frame");
    std::uint64_t prev=0; double prev_t=rows.front().arrival/1000.0; std::size_t count=0;
    // Average decoded log-power in 1-second cells and 5-kHz RF cells. Within
    // a packet containing multiple frames, distribute frame times linearly
    // between this and the previous packet arrival; that is an estimate.
    using Key=std::pair<long long,int>;
    struct Acc { double power=0; double peak=-INFINITY; double peak_hz=0; std::uint64_t bins=0; };
    std::map<Key,Acc> acc;
    for(const auto&r:rows) {
        if(r.fft!=4096 || r.codec!="adpcm" || r.rate<=0) throw std::runtime_error("unexpected FFT metadata");
        if(r.cursor<prev || r.cursor>b.size() || (r.cursor-prev)%kFrameBytes) throw std::runtime_error("metadata cursor is not on frame boundary");
        const auto nf=(r.cursor-prev)/kFrameBytes; const double now=r.arrival/1000.0;
        for(std::uint64_t j=0;j<nf;++j) {
            auto vals=decode(b.data()+prev+j*kFrameBytes); double t=now;
            if(nf>1 || now>prev_t) t=prev_t+(now-prev_t)*(double(j+1)/double(nf));
            const long long sec=static_cast<long long>(std::floor(t));
            const double bw=double(r.rate)/kBins;
            for(std::size_t i=0;i<kBins;++i) {
                // OpenWebRX waterfall bins are FFT-shifted: bin 2048 is center.
                const double hz=r.center+(double(i)-kBins/2)*bw;
                const int band=static_cast<int>(std::floor((hz-145625000.0)/5000.0));
                if(band<0||band>=120) continue;
                const double db=vals[i]/100.0;
                auto&a=acc[{sec,band}]; a.power+=std::pow(10.0,db/10.0); if(db>a.peak) { a.peak=db; a.peak_hz=hz; } ++a.bins;
            }
            ++count;
        }
        prev=r.cursor; prev_t=now;
    }
    if(prev!=b.size()) throw std::runtime_error("metadata does not cover all FFT bytes");
    out<<"# site="<<label<<" frames="<<count<<" bytes="<<b.size()<<" frame_bytes="<<kFrameBytes<<" bins="<<kBins<<" bin_hz=site-specific\n";
    out<<"# FFT axis assumes shifted bins, 0Hz at bin 2048; 5-kHz cells cover 145.625-146.225 MHz. Times are packet-arrival interpolations, not SDR timestamps.\n";
    out<<"unix_second\tband_lo_hz\tband_hi_hz\tmean_bin_db\tpeak_bin_db\tpeak_bin_hz\n"<<std::fixed<<std::setprecision(2);
    for(const auto&[k,a]:acc) { if(!a.bins) continue; const int band=k.second; out<<k.first<<'\t'<<145625000LL+band*5000LL<<'\t'<<145630000LL+band*5000LL<<'\t'<<10*std::log10(a.power/a.bins)<<'\t'<<a.peak<<'\t'<<a.peak_hz<<'\n'; }
}
void self_test() {
    std::array<std::uint8_t,kFrameBytes> b; b.fill(0x77); std::fill_n(b.begin(),5,0); auto y=decode(b.data());
    if(y.size()!=4096 || y[0]<=0 || y[1]<=y[0]) { std::cerr<<"decoder values "<<y.size()<<" "<<y[0]<<" "<<y[1]<<"\n"; throw std::runtime_error("self-test decoder ramp failed"); }
    std::array<std::uint8_t,kFrameBytes> z{}; auto q=decode(z.data());
    if(q.size()!=4096 || std::any_of(q.begin(),q.end(),[](int v){return v!=0;})) throw std::runtime_error("self-test zero frame failed");
    std::cout<<"self-test PASS: 2053-byte frames -> 4106 samples -> 4096 bins; low-nibble-first IMA ramp and zero frame\n";
}
}
int main(int argc,char**argv) try {
    if(argc==2 && std::string(argv[1])=="--self-test") { self_test(); return 0; }
    if(argc!=5) { std::cerr<<"usage: waterfall-analyze SITE DATA.fft DATA.frames.tsv OUTPUT.tsv\n       waterfall-analyze --self-test\n"; return 2; }
    std::ofstream out(argv[4]); if(!out) throw std::runtime_error("cannot create output");
    analyze(argv[2],argv[3],argv[1],out); std::cerr<<"wrote "<<argv[4]<<"\n"; return 0;
} catch(const std::exception&e) { std::cerr<<"error: "<<e.what()<<"\n"; return 1; }
