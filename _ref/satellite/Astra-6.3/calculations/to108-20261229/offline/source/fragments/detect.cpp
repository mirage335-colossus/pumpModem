#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>
#include "../audio.hpp"

extern "C" {
void* fftwf_plan_dft_r2c_1d(int,float*,float (*)[2],unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}
constexpr unsigned FFTW_ESTIMATE=64;

namespace fs = std::filesystem;
constexpr int RATE = 48000, N = 1536, HOP = 384, NB = N / 2 + 1;
constexpr double PI = 3.14159265358979323846;
struct Tone { double t, dur, rf; };
struct Packet { double utc; size_t bytes; double dial; };
struct Hit { double score=-1e9, shift=0, lag=0, phase=0, active=0, on_mean=0, off_mean=0; int first=0, last=0; };

std::vector<int16_t> read_s16(const fs::path& p) {
    std::ifstream f(p, std::ios::binary|std::ios::ate); if(!f) throw std::runtime_error("cannot open PCM");
    auto n=f.tellg(); if(n<2 || n%2 || n>std::streamoff(2ull*RATE*1800)) throw std::runtime_error("PCM outside bounded size");
    std::vector<int16_t> v(size_t(n)/2); f.seekg(0); f.read(reinterpret_cast<char*>(v.data()), n); if(!f) throw std::runtime_error("short PCM read"); return v;
}
std::vector<Tone> read_ref(const char* path) {
    std::ifstream f(path);if(!f)throw std::runtime_error("cannot open reference TSV");std::vector<Tone> v;Tone x;while(f>>x.t>>x.dur>>x.rf){if(!(std::isfinite(x.t)&&x.t>=0&&std::isfinite(x.dur)&&x.dur>0&&std::isfinite(x.rf)&&x.rf>1e6))throw std::runtime_error("invalid reference row");v.push_back(x);}if(v.size()<16)throw std::runtime_error("reference needs at least 16 tones");return v;
}
std::vector<Packet> read_packets(const fs::path&p) {
    std::ifstream f(p);if(!f)throw std::runtime_error("cannot open packet TSV");std::string line;std::getline(f,line);std::vector<Packet>v;Packet x;while(f>>x.utc>>x.bytes>>x.dial){x.utc*=.001;v.push_back(x);}if(v.size()<2)throw std::runtime_error("packet timestamps missing");for(size_t i=1;i<v.size();++i)if(v[i].bytes<=v[i-1].bytes||v[i].utc<v[i-1].utc)throw std::runtime_error("unordered packet records");return v;
}
size_t audio_samples_for_bytes(size_t bytes,bool adpcm) {
    if(!adpcm)return bytes/2;
    size_t full=bytes/1009,tail=bytes%1009;
    return 2*(1001*full+(tail>8?tail-8:0));
}
int main(int argc,char**argv) try {
    if(argc!=5)throw std::runtime_error("usage: detect CAPTURE_PREFIX NOMINAL_USB_DIAL_HZ DATA_START_UNIX_S REFERENCE.tsv");
    const std::string prefix=argv[1];const double nominal=std::stod(argv[2]),data_utc=std::stod(argv[3]);
    if(nominal<145880000||nominal>145980000)throw std::runtime_error("nominal dial outside 2 m range");
    auto packets=read_packets(prefix+".packets.tsv");auto wav=fs::exists(prefix+".s16")?read_s16(prefix+".s16"):read_audio(prefix+".adpcm");auto tones=read_ref(argv[4]);
    const double audio_s=double(wav.size())/RATE;
    // A low percentile of packet-derived sample-origin estimates limits network-jitter bias.
    // OpenWebRX latency is removed at the low observed delay; lag search absorbs residual.
    const bool adpcm=!fs::exists(prefix+".s16");std::vector<double> packet_origins;packet_origins.reserve(packets.size());
    for(const auto&x:packets)packet_origins.push_back(x.utc-double(audio_samples_for_bytes(x.bytes,adpcm))/RATE);
    std::sort(packet_origins.begin(),packet_origins.end());
    const double sample_utc0=packet_origins[std::min(packet_origins.size()-1,packet_origins.size()/100)]-.12;
    const double anchor=(data_utc-sample_utc0)*RATE;
    std::cerr<<std::fixed<<std::setprecision(3)<<"samples="<<wav.size()<<" audio_s="<<audio_s<<" tones="<<tones.size()<<" packet_origin_p01="<<sample_utc0<<" anchor_sample="<<anchor<<"\n";
    const size_t region_start=size_t(std::max(0.,anchor-3.*RATE));
    const size_t requested_end=size_t(std::max(double(region_start+N),anchor+(tones.back().t+tones.back().dur+3.)*RATE));
    const size_t region_end=std::min(wav.size(),requested_end);
    int frames=(int(region_end-region_start)-N)/HOP+1;if(frames<100)throw std::runtime_error("capture too short near reference interval");
    std::vector<float> in(N);std::vector<std::array<float,2>> out(NB);auto plan=fftwf_plan_dft_r2c_1d(N,in.data(),reinterpret_cast<float (*)[2]>(out.data()),FFTW_ESTIMATE);if(!plan)throw std::runtime_error("FFTW plan failed");
    // Store log power per frame. Candidate scoring compares each predicted tone
    // against a local median, reducing sensitivity to broad receiver response.
    std::vector<float> spec(size_t(frames)*NB);std::vector<float> win(N);
    for(int i=0;i<N;++i)win[i]=float(.5-.5*cos(2*PI*i/(N-1)));
    for(int r=0;r<frames;++r){size_t pos=region_start+size_t(r)*HOP;for(int i=0;i<N;++i)in[i]=float(wav[pos+i])*win[i];fftwf_execute(plan);float*row=spec.data()+size_t(r)*NB;for(int k=0;k<NB;++k){double re=out[k][0],im=out[k][1];row[k]=float(log1p((re*re+im*im)*1e-10));}}
    fftwf_destroy_plan(plan);
    std::vector<float> contrast(spec.size());
    for(int r=0;r<frames;++r){const float*sp=spec.data()+size_t(r)*NB;float*dst=contrast.data()+size_t(r)*NB;
        for(int bin=12;bin<NB-12;++bin){double signal=std::max({double(sp[bin-1]),double(sp[bin]),double(sp[bin+1])});std::array<float,20> bg{};int n=0;for(int d=-12;d<=12;++d)if(std::abs(d)>2)bg[n++]=sp[bin+d];std::nth_element(bg.begin(),bg.begin()+n/2,bg.begin()+n);dst[bin]=float(std::clamp((signal-bg[n/2])*4.3429448,-15.,30.));}}
    // Candidate offset is an RF translation error mapped to the receiver's USB
    // audio. This covers the full published passband plus limited edge margin.
    constexpr int SHIFT_MIN=-12000,SHIFT_MAX=12000,SHIFT_STEP=25;
    constexpr double LAG_MIN=-1.0,LAG_MAX=1.0,LAG_STEP=.015625;
    std::vector<Hit> hits;
    for(double lag=LAG_MIN;lag<=LAG_MAX+1e-8;lag+=LAG_STEP){
      std::vector<uint64_t> phase_masks(tones.size());std::vector<int> rows(tones.size(),-1);
      for(size_t i=0;i<tones.size();++i){double mid=tones[i].t+tones[i].dur*.5;double sample=anchor+(mid+lag)*RATE;if(sample<N/2||sample+N/2>=wav.size())continue;int row=int(std::lround((sample-region_start-N*.5)/HOP));if(row<0||row>=frames)continue;rows[i]=row;uint64_t mask=0;for(int p=0;p<56;++p)if(std::fmod(mid+lag-p*.125+700.,7.)<2.)mask|=(uint64_t(1)<<p);phase_masks[i]=mask;}
      for(int shift=SHIFT_MIN;shift<=SHIFT_MAX;shift+=SHIFT_STEP){
        Hit best;best.shift=shift;best.lag=lag;std::array<double,56>sums{},weights{};std::array<int,56>firsts{},lasts{};firsts.fill(frames);int total=0;double allsum=0;
        for(size_t i=0;i<tones.size();++i){int row=rows[i];if(row<0)continue;double hz=tones[i].rf-nominal+shift;if(hz<100||hz>RATE*.5-200)continue;int bin=int(std::lround(hz*N/RATE));if(bin<12||bin>=NB-12)continue;double value=contrast[size_t(row)*NB+bin];++total;allsum+=value;
            uint64_t mask=phase_masks[i];
            while(mask){int p=std::countr_zero(mask);mask&=mask-1;sums[p]+=value;weights[p]+=1.;firsts[p]=std::min(firsts[p],row);lasts[p]=std::max(lasts[p],row);}
        }
        for(int p=0;p<56;++p){double weight=weights[p];if(weight<8||total<16)continue;double score=sums[p]/std::sqrt(weight);if(score>best.score){best.score=score;best.phase=p*.125;best.active=weight/total;best.first=firsts[p];best.last=lasts[p];best.on_mean=sums[p]/weight;best.off_mean=total>weight?(allsum-sums[p])/(total-weight):0.;}}
        if(best.score>-1e8)hits.push_back(best);
      }
    }
    std::sort(hits.begin(),hits.end(),[](const Hit&a,const Hit&b){return a.score>b.score;});
    std::cout<<"rank\tcontrast_sum_sqrt_tones\ttranslation_hz\tlag_s\tgate_phase_s\tactive_fraction\ton_contrast_db\toff_contrast_db\tspan_utc_approx\n"<<std::fixed<<std::setprecision(3);
    std::vector<Hit> unique;for(const auto&h:hits){bool alias=false;for(const auto&u:unique)if(std::abs(u.shift-h.shift)<=100&&std::abs(u.lag-h.lag)<=.251){alias=true;break;}if(!alias)unique.push_back(h);if(unique.size()==12)break;}
    int emitted=0;for(const auto&h:unique){
        ++emitted;double a=sample_utc0+double(region_start+size_t(h.first)*HOP)/RATE,b=sample_utc0+double(region_start+size_t(h.last)*HOP)/RATE;
        std::cout<<emitted<<'\t'<<h.score<<'\t'<<h.shift<<'\t'<<h.lag<<'\t'<<h.phase<<'\t'<<h.active<<'\t'<<h.on_mean<<'\t'<<h.off_mean<<'\t'<<a<<':'<<b<<'\n';
    }
    if(!unique.empty()){
        const auto&h=unique.front();size_t bins=size_t(std::ceil((tones.back().t+tones.back().dur)/5.));
        std::vector<double>onsum(bins),offsum(bins);std::vector<int>oncount(bins),offcount(bins);
        for(const auto&t:tones){double mid=t.t+t.dur*.5,sample=anchor+(mid+h.lag)*RATE;if(sample<N/2||sample+N/2>=wav.size())continue;double hz=t.rf-nominal+h.shift;if(hz<100||hz>RATE*.5-200)continue;int bin=int(std::lround(hz*N/RATE)),row=int(std::lround((sample-region_start-N*.5)/HOP));if(bin<12||bin>=NB-12||row<0||row>=frames)continue;double v=contrast[size_t(row)*NB+bin];size_t b=std::min(bins-1,size_t(t.t/5.));double cyc=std::fmod(mid+h.lag-h.phase+700.,7.);if(cyc<2.){onsum[b]+=v;++oncount[b];}else{offsum[b]+=v;++offcount[b];}}
        std::cout<<"fragment\tstart_s\tend_s\tactive_tones\tactive_contrast_db\toff_tones\toff_contrast_db\n";
        for(size_t b=0;b<bins;++b)if(oncount[b]||offcount[b])std::cout<<"fragment\t"<<std::fixed<<std::setprecision(3)<<b*5.<<'\t'<<std::min((b+1)*5.,tones.back().t+tones.back().dur)<<'\t'<<oncount[b]<<'\t'<<(oncount[b]?onsum[b]/oncount[b]:0.)<<'\t'<<offcount[b]<<'\t'<<(offcount[b]?offsum[b]/offcount[b]:0.)<<'\n';
    }
    if(hits.empty())throw std::runtime_error("no candidate windows fully overlap capture");
    return 0;
} catch(const std::exception&e){std::cerr<<"fragment detector: "<<e.what()<<'\n';return 1;}
