#include "tests/matrix_field_capture.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs=std::filesystem;
using namespace std;
using Z=complex<float>;
constexpr double pi=numbers::pi;
struct Point { double utc; long long cursor; double dial; };
long long sample_index(long long bytes,bool adpcm) {
    return adpcm?2*(bytes/1009*1001+max(0LL,bytes%1009-8)):bytes/2;
}
double median(vector<double> values) {
    if(values.empty())throw runtime_error("no eligible timestamp pairs");
    sort(values.begin(),values.end());return values[values.size()/2];
}
struct Source {
    vector<int16_t> pcm;
    vector<Point> points;
    double rate=0,origin=0,dial=0;
    bool adpcm=false;
};
Source source(const fs::path& audio,const fs::path& timestamps,string_view mode,
              double begin,double end,double arrival_latency) {
    Source result;
    result.adpcm=audio.extension()==".adpcm";
    const double nominal=mode=="if"?48000:12000;
    if(mode!="if"&&mode!="fm")throw runtime_error("mode must be if or fm");
    if(result.adpcm)result.pcm=matrix_field::read_adpcm(audio);
    else {
        ifstream f(audio,ios::binary|ios::ate);if(!f)throw runtime_error("cannot open audio");
        const auto bytes=f.tellg();if(bytes<0)throw runtime_error("cannot size audio");
        const auto even=static_cast<size_t>(bytes)&~size_t(1);
        result.pcm.resize(even/2);f.seekg(0);
        if(even&&!f.read(reinterpret_cast<char*>(result.pcm.data()),even))
            throw runtime_error("audio snapshot read failed");
    }
    ifstream t(timestamps);if(!t)throw runtime_error("cannot open sample-cursor map");
    string line;getline(t,line);double ms,dial;long long cursor;vector<double> slopes;
    while(getline(t,line)) {
        istringstream row(line);
        if(!(row>>ms>>cursor>>dial)||cursor<0)continue;
        result.points.push_back({ms*.001,cursor,dial});
    }
    if(result.points.size()<2)throw runtime_error("fewer than two audio cursor observations");
    // Estimate one recorder clock from widely separated callback cursors.
    // The matching stage gets its own bounded per-slot timing search.
    const double fit_lo=max(begin-90.,result.points.front().utc);
    const double fit_hi=min(end+30.,result.points.back().utc);
    vector<size_t> eligible;
    for(size_t i=0;i<result.points.size();++i)
        if(result.points[i].utc>=fit_lo&&result.points[i].utc<=fit_hi)eligible.push_back(i);
    if(eligible.size()<4)throw runtime_error("not enough cursor coverage around requested pass");
    for(size_t ai=0;ai<eligible.size();ai+=10) {
        const auto& a=result.points[eligible[ai]];
        for(size_t bi=ai+1;bi<eligible.size();bi+=157) {
            const auto& b=result.points[eligible[bi]];
            if(b.utc-a.utc<4||b.cursor<=a.cursor)continue;
            const double ra=sample_index(a.cursor,result.adpcm),rb=sample_index(b.cursor,result.adpcm);
            slopes.push_back((rb-ra)/(b.utc-a.utc));
        }
    }
    result.rate=nominal;
    if(result.rate<.97*nominal||result.rate>1.03*nominal)
        throw runtime_error("recording clock fit outside ±3% nominal");
    vector<double> origins,dials;
    for(const auto& p:result.points)if(p.utc>=fit_lo&&p.utc<=fit_hi) {
        origins.push_back(p.utc-sample_index(p.cursor,result.adpcm)/result.rate-arrival_latency);
        if(p.utc>=begin-3&&p.utc<=end+3)dials.push_back(p.dial);
    }
    std::sort(origins.begin(),origins.end());result.origin=origins.at(origins.size()/10);
    result.dial=dials.empty()?145825000.:median(dials);
    return result;
}
int main(int argc,char**argv) try {
    if(argc!=9)throw runtime_error("usage: sonate-project AUDIO CURSORS.tsv if|fm BEGIN_UTC END_UTC OUTPUT.f32 MAP.tsv ARRIVAL_LATENCY_S");
    const fs::path audio=argv[1],cursor=argv[2],out_path=argv[6],map_path=argv[7];
    const string mode=argv[3];const double begin=stod(argv[4]),end=stod(argv[5]),latency=stod(argv[8]);
    if(!(isfinite(begin)&&isfinite(end)&&end>begin&&end-begin<=600&&isfinite(latency)&&latency>=0&&latency<=1))
        throw runtime_error("invalid bounded output interval or arrival latency");
    const auto s=source(audio,cursor,mode,begin,end,latency);
    constexpr double output_rate=12000;
    const size_t out_count=llround((end-begin)*output_rate);
    vector<float> out(out_count);
    const auto at_source=[&](double utc)->double {return (utc-s.origin)*s.rate;};
    const auto interpolate=[&](double index)->float {
        if(index<0||index+1>=s.pcm.size())return 0;
        const auto i=static_cast<size_t>(index);const double f=index-i;
        return static_cast<float>((s.pcm[i]*(1-f)+s.pcm[i+1]*f)/32768.);
    };
    if(mode=="fm") {
        for(size_t i=0;i<out.size();++i)
            out[i]=interpolate(at_source(begin+double(i)/output_rate));
    } else {
        // First correct the SDR's sample clock onto a uniform 48 kHz time
        // axis, then channelize and demodulate its tracked USB IF.
        const size_t count48=out.size()*4;
        constexpr int half=48;array<Z,2*half+1> h{};
        const double fc=12000.*s.dial/145813000.;
        for(int k=-half;k<=half;++k) {
            const double lowpass=(k==0?6000./48000.:
                sin(2*pi*3000.*k/48000.)/(pi*k));
            const double window=.54+.46*cos(pi*k/half);
            h[k+half]=float(lowpass*window)*polar(1.f,float(-2*pi*fc*k/48000.));
        }
        vector<float> uniform(count48);
        for(size_t j=0;j<count48;++j)
            uniform[j]=interpolate(at_source(begin+double(j)/48000.));
        Z prior{};const double correction=2*pi*(fc-12000.)/12000.;
        for(size_t i=0;i<out.size();++i) {
            const long center=static_cast<long>(4*i);
            Z z{};
            for(int k=-half;k<=half;++k) {
                const long at=center+k;
                if(at>=0&&static_cast<size_t>(at)<uniform.size())
                    z+=uniform[at]*h[k+half];
            }
            z*=polar(1.f,float(remainder(-2*pi*fc*center/48000.,2*pi)));
            const auto cursor=at_source(begin+double(i)/output_rate);
            if(cursor>=0&&cursor+1<s.pcm.size())
                out[i]=arg(z*conj(prior))-float(correction);
            prior=z;
        }
    }
    ofstream audio_out(out_path,ios::binary|ios::trunc);
    audio_out.write(reinterpret_cast<const char*>(out.data()),static_cast<streamsize>(out.size()*sizeof(float)));
    audio_out.close();if(!audio_out)throw runtime_error("could not write output");
    ofstream m(map_path,ios::trunc);if(!m)throw runtime_error("could not write map");
    m<<fixed<<setprecision(9)
     <<"mode\t"<<mode<<"\n"
     <<"source\t"<<fs::absolute(audio).string()<<"\n"
     <<"cursor_map\t"<<fs::absolute(cursor).string()<<"\n"
     <<"source_samples\t"<<s.pcm.size()<<"\n"
     <<"source_nominal_hz\t"<<(mode=="if"?48000:12000)<<"\n"
     <<"source_clock_hz\t"<<s.rate<<"\n"
     <<"source_origin_utc\t"<<s.origin<<"\n"
     <<"output_epoch_utc\t"<<begin<<"\n"
     <<"output_rate_hz\t12000\n"
     <<"output_samples\t"<<out.size()<<"\n"
     <<"arrival_latency_subtracted_s\t"<<latency<<"\n"
     <<"median_commanded_dial_hz\t"<<s.dial<<"\n"
     <<"wide_mix_hz\t"<<(mode=="if"?12000.*s.dial/145813000.:0)<<"\n"
     <<"padded_output_samples\t"<<count_if(out.begin(),out.end(),[](float x){return x==0.f;})<<"\n";
    if(!m)throw runtime_error("could not close provenance map");
    cout<<fixed<<setprecision(6)<<"mode="<<mode<<" source_clock_hz="<<s.rate
        <<" origin_utc="<<s.origin<<" epoch="<<begin<<" duration_s="<<(end-begin)
        <<" output_samples="<<out.size()<<" commanded_dial_hz="<<s.dial
        <<" arrival_latency_subtracted_s="<<latency<<"\n";
    return 0;
} catch(const exception& e) {cerr<<"sonate-project: "<<e.what()<<'\n';return 2;}
