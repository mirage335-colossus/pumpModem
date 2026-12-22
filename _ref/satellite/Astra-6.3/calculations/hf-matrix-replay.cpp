// Native receive-only Matrix replay. See ../hf-matrix-replay.md for trial design.
#include "datapump/crypto.hpp"
#include "datapump/matrix/receiver.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::matrix;
namespace fft = datapump::modem::detail::search_fft;
using Signal = std::vector<Sample>;
constexpr Profile profile{.copies=2, .waveform=Waveform::mid_15_62, .coded_mfsk=true, .mfsk_looks=4};
constexpr int rate=8000, count=15*rate, starts=rate/2;
static_assert(profile.iq_rate()==rate && profile.tone_samples()==512);
constexpr double tau=2*std::numbers::pi;

double energy(std::span<const Sample> x) {
    double e=0;
    for (auto z:x) e+=std::norm(z);
    return e;
}

// Convert real audio or synthetic control into 2.5 kHz analytic baseband.
// Unused edge samples keep the scored interval away from the FFT seams.
Signal background(const std::string& path, unsigned epoch) {
    constexpr int margin=rate/2, n=131072;
    static_assert(n >= count+2*margin);
    static_assert(sizeof(float)==4 && std::endian::native==std::endian::little);
    std::vector<float> pcm(count+2*margin);
    if (path=="white") {
        std::mt19937 rng(71107+epoch);
        std::normal_distribution<float> normal;
        for (auto& x:pcm) x=normal(rng);
    } else {
        std::ifstream input(path,std::ios::binary);
        input.seekg(std::streamoff(epoch)*sizeof(float)*pcm.size());
        if (!input.read(reinterpret_cast<char*>(pcm.data()),sizeof(float)*pcm.size()))
            throw std::runtime_error("Need 16 s of float32 mono per epoch in "+path);
    }
    static const fft::FloatPlan plan(n);
    Signal z(n);
    std::copy(pcm.begin(),pcm.end(),z.begin());
    fft::fft(z,false,plan);
    const double center=profile.receive_audio_center_hz();
    for (int k=0;k<n;++k) {
        const double hz=double(k)*rate/n;
        if (hz<center-1250 || hz>=center+1250) z[k]={};
        else z[k]*=2.f;
    }
    fft::fft(z,true,plan);
    Signal iq(count);
    for (int i=0;i<count;++i)
        iq[i]=z[margin+i]*Sample(std::polar(1.,-tau*center*i/rate));
    if (!(energy(iq)>0 && std::isfinite(energy(iq)))) throw std::runtime_error("Invalid or silent capture");
    return iq;
}

// Research variant only. A prior, non-overlapping spectrum updates a slow
// per-frequency power estimate. Attenuate persistent peaks without boosting
// dips. Neither the payload nor the channel law enters this operation.
Signal attenuate(std::span<const Sample> x) {
    constexpr int n=512, hop=n/2, half=80; // +/- 1250 Hz
    static const fft::FloatPlan plan(n);
    std::array<Sample,n> bins;
    std::array<float,n> window, mean{}, previous{};
    std::array<float,2*half> powers;
    Signal output(x.size());
    for (int k=0;k<n;++k) window[k]=std::sin(std::numbers::pi*(k+.5)/n);
    for (int start=-hop;start<int(x.size());start+=hop) {
        for (int k=0;k<n;++k) {
            const int j=start+k;
            bins[k]=j>=0 && j<int(x.size()) ? window[k]*x[j] : Sample{};
        }
        fft::fft(bins,false,plan);
        for(int k=-half;k<half;++k) powers[k+half]=mean[(k+n)%n];
        std::nth_element(powers.begin(),powers.begin()+half,powers.end());
        const float floor=powers[half];
        for (int k=0;k<n;++k) {
            const float raw=std::norm(bins[k]);
            if (start>=rate/2 && floor>0 && mean[k]>2*floor)
                bins[k]*=std::max(.1f,std::sqrt(2*floor/mean[k]));
            mean[k]+=(previous[k]-mean[k])/24.f;
            previous[k]=raw;
        }
        fft::fft(bins,true,plan);
        for (int k=0;k<n;++k) {
            const int j=start+k;
            if (j>=0 && j<int(x.size())) output[j]+=window[k]*bins[k];
        }
    }
    return output;
}

Signal channel(const Signal& x,bool echo) {
    const int delay=echo ? 8 : 0;
    Signal y(x.size()+delay);
    for (std::size_t i=0;i<x.size();++i) {
        const double t=double(i)/rate;
        const double cycles=echo ? -6*t+6*t*t*rate/x.size() : 1.25*t;
        y[i]+=x[i]*Sample(std::polar(1.,tau*cycles));
        if (echo) y[i+delay]+=x[i]*Sample(std::polar(.8,.7-tau*cycles));
    }
    return y;
}

void trial(const std::string& path,unsigned epoch,bool cold) {
    const auto key=datapump::Crypto::amateur();
    const auto raw=background(path,epoch);
    const std::string name=std::filesystem::path(path).stem();
    const auto seed=path=="white" ? 71107ul : std::stoul(name);
    const unsigned ordinal=17+(seed/1000)%211+epoch;
    const std::uint16_t word=(37*ordinal+113)%words;
    const int onset=rate+537+(seed/1000+1491*epoch)%3091;
    const auto tx=modulate(profile,make_schedule(profile,key,ordinal),word);
    if (onset+int(3*tx.size())+2048>count) throw std::runtime_error("Missing quiet support");
    for (int path_id=-1;path_id<=1;++path_id) {
        const auto y=channel(tx,path_id==1);
        const auto e=energy(std::span(raw).subspan(onset,y.size()));
        if (!(e>0)) throw std::runtime_error("Silent interval");
        for (int db:{-12,-15,-18,-21}) {
            if (path_id<0 && db!=-12) continue;
            const float gain=path_id<0 ? 0 : std::sqrt(e/energy(y)*std::pow(10.,db/10.));
            Signal mixed=raw;
            for (std::size_t i=0;i<y.size();++i) mixed[onset+i]+=gain*y[i];
            const auto raw_input=std::span(mixed).subspan(rate);
            const auto reduced=attenuate(std::span(mixed).subspan(cold?rate:0));
            for (std::string mode:{"power","coherent","history"}) {
                Search search;
                search.first_ordinal=ordinal;
                search.ordinal_count=1;
                search.carrier_radius_hz=7.5f;
                search.workers=1;
                search.compute=Compute::cpu;
                search.keep_detector=search.spread=false;
                if (path_id>=0) search.acquisition_window_samples=starts;
                search.mfsk_coherent_symbol=mode!="power";
                Receiver rx(profile,key,search);
                const std::span<const Sample> input=mode=="history"
                    ? std::span(reduced).subspan(cold?0:rate) : raw_input;
                const auto results=rx.push(input);
                unsigned good=0,wrong=0,complete=0,matching=0;
                double offset=0;
                float score=0;
                for (const auto& r:results) {
                    if (r.decision==Decision::data) {
                        offset=double(r.first_sample)-(onset-rate);
                        const bool match=path_id>=0 && r.payload==word && r.ordinal==ordinal;
                        if (match) ++matching;
                        if (match && std::abs(offset)<=profile.tone_samples()/2) ++good;
                        else ++wrong;
                        score=r.score;
                    }
                    if (r.decision==Decision::complete) {
                        if (!good || r.ordinal!=ordinal+1) ++wrong;
                        ++complete;
                    }
                }
                if (rx.processing().input_gaps) throw std::runtime_error("Dropped IQ during replay");
                const bool recovered=good==1 && !wrong && complete==1;
                std::cout<<name<<','<<epoch<<','<<(path_id<0?"empty":path_id?"echo":"flat")<<','
                         <<(path_id<0?0:db)<<','<<mode<<','<<recovered<<','<<good<<','<<wrong<<','
                         <<complete<<','<<score<<','<<matching<<','<<offset<<','
                         <<(mode=="history"&&!cold?1000:0)<<'\n';
            }
        }
    }
}
}

int main(int argc,char** argv) try {
    bool cold=false,third=false;
    int first=1;
    while (first<argc) {
        const std::string_view option=argv[first];
        if (option=="--cold") cold=true;
        else if (option=="--third") third=true;
        else break;
        ++first;
    }
    if (argc<=first)
        throw std::runtime_error("Usage: hf-matrix-replay [--cold] [--third] white | CAPTURE.f32 [...]");
    std::cout<<"dial,epoch,path,db,mode,recovered,data,wrong,complete,score,matching,offset_samples,prefix_ms\n";
    for (int i=first;i<argc;++i)
        for (unsigned epoch=third?2:0;epoch<(third?3u:2u);++epoch) trial(argv[i],epoch,cold);
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
