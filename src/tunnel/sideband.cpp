#include "sideband.hpp"
#include "../search_fft.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace datapump::tunnel::detail {
namespace {
namespace fft=modem::detail::search_fft;
constexpr double rate=sample_rate/decimation;
constexpr double tau=2*std::numbers::pi;
constexpr unsigned per_bit=samples_per_bit/decimation;
constexpr std::size_t limit=6;
// The continuous Tunnel history is bounded at four seconds. Its sideband
// transform is padded to at most 32,768 complex samples. One immutable plan
// serves every receiver block size within that public bound.
constexpr std::size_t maximum_transform=32768;
using Signal=std::vector<IQ>;
const fft::FloatPlan& sideband_plan() {
    static const fft::FloatPlan plan(maximum_transform);
    return plan;
}

// The dial places the residual carrier near 550 Hz and the first positive
// FM sidebands near 1750 and 2750 Hz. Heterodyne at 1800 Hz (exactly 12
// cycles per character) and reject the conjugate image before decimation.
Signal channelize(std::span<const float> x) {
    constexpr int half=64;
    static const auto taps=[] {
        std::array<IQ,2*half+1> h{};
        for(int i=-half;i<=half;++i) {
            const double window=.54+.46*std::cos(.5*tau*i/half);
            const double v=i?std::sin(tau*1710*i/sample_rate)/(.5*tau*i):3420./sample_rate;
            h[i+half]=float(window*v)*std::polar(1.f,float(-tau*1800*i/sample_rate));
        }
        return h;
    }();
    Signal out(x.size()/decimation);
    for(std::size_t n=0;n<out.size();++n) {
        const int first=int(n*decimation);
        IQ sum{};
        for(int j=std::max(-first,-half);j<=std::min(half,int(x.size())-1-first);++j)
            sum+=x[first+j]*taps[j+half];
        out[n]=sum*std::polar(1.f,float(-tau*.3*(n%10)));
    }
    return out;
}

struct Carrier {int bin;};
void retain(std::vector<SidebandHit>& hits,SidebandHit next) {
    for(auto& p:hits)if(p.mark==next.mark&&std::abs(double(p.first)-next.first)<2*per_bit&&
                            std::abs(p.carrier-next.carrier)<4) {
        if(p.score<next.score)p=next;
        return;
    }
    if(hits.size()<limit)hits.push_back(next);
    else {
        auto it=std::ranges::min_element(hits,{},&SidebandHit::score);
        if(next.score>it->score)*it=next;
    }
}
}

// The FM carrier estimate is independent of the station message. Look back
// over the complete capture, then ask for a separately modulated pilot. The
// additional differential pilot route can find a suppressed or obscured line.
std::vector<SidebandHit> acquire_sideband(std::span<const float> pcm,unsigned divider,const Search& search,
                          const std::array<Signal,2>& pilots,SidebandHistory& history,std::stop_token stop,
                          bool include_incomplete) {
    std::vector<SidebandHit> hits;
    const auto n=std::bit_ceil(pcm.size()/decimation);
    const auto& plan=sideband_plan();
    if(stop.stop_requested())return {};
    // Reuse channelization and transforms only on exact continuous history.
    // Successful stripes can advance one decoder earlier than the others.
    if(!std::ranges::equal(history.pcm,pcm)) {
        history.signal=channelize(pcm);
        history.spectrum=history.signal;
        history.spectrum.resize(n);
        fft::fft(history.spectrum,false,plan,stop);
        if(stop.stop_requested())return {};
        history.differential.clear();
        history.power.resize(history.signal.size()+1);
        history.power[0]=0;
        for(std::size_t i=0;i<history.signal.size();++i)
            history.power[i+1]=history.power[i]+std::norm(history.signal[i]);
        history.pcm.assign(pcm.begin(),pcm.end());
    }
    const auto& x=history.signal;
    const auto& spectrum=history.spectrum;
    const auto& power=history.power;
    if(power.back()<1e-14)return {};
    const auto extent=payload_bytes(divider,search.page)*samples_per_character/decimation;
    const auto m=pilots[0].size()/decimation;
    // Coded pages can corroborate a weaker pilot with an independent
    // identity and a whole-body score. Keep the same bounded shortlist.
    const auto pilot_floor=std::max(double(search.minimum_sync),
        (coded_page(divider,search.page)?10.:17.)/m);
    // A later, stronger pilot may be fully in history before the last
    // ciphertext row arrives. Retain its timing to veto early sidelobes.
    const auto last=x.size()-m;
    const auto complete=x.size()-extent;
    std::vector<SidebandHit> incomplete;
    auto offer=[&](SidebandHit hit) {
        retain(hit.first<=complete?hits:incomplete,hit);
    };
    const double step=rate/n;
    Signal kernel(n),work(n);
    const auto bin=[&](int i){return std::size_t(i)&(n-1);};
    const int nominal=int(std::round((ssb_carrier_hz-1800)/step));
    const int lo=std::min(nominal,int(std::ceil((ssb_carrier_hz-1800-search.ssb_radius_hz)/step)));
    const int hi=std::max(nominal,int(std::floor((ssb_carrier_hz-1800+search.ssb_radius_hz)/step)));
    std::vector<Carrier> peaks;
    const auto keep=[&](int k) {
        for(const auto& c:peaks)if(std::abs(k-c.bin)*step<1.5)return;
        peaks.push_back({k});
    };
    // A line may be an unrelated tone. Require a matched modulation
    // signature below independently of the size of this spectral peak.
    for(unsigned j=0;j<(search.intensive?4u:1u);++j) {
        int chosen=lo;
        double best=0.;
        for(int i=lo;i<=hi;++i) {
            const auto e=std::norm(spectrum[bin(i)]);
            if(e>best&&std::ranges::none_of(peaks,[&](Carrier c){return std::abs(i-c.bin)*step<1.5;}))
                {best=e;chosen=i;}
        }
        if(best<carrier_threshold*power.back())break;
        keep(chosen);
    }
    keep(nominal);
    for(unsigned mark=0;mark<2;++mark) {
        if(stop.stop_requested())return {};
        const auto& pilot=pilots[mark];
        std::fill(kernel.begin(),kernel.end(),IQ{});
        for(std::size_t j=0;j<m;++j)kernel[j]=pilot[j*decimation];
        fft::fft(kernel,false,plan,stop);
        // First-order FM sideband acquisition. Keep the carrier out of
        // the modulation statistic. The first harmonic has the phase of
        // the modulating tone up to a common complex gain.
        const auto score_at=[&](int k) {
            std::fill(work.begin(),work.end(),IQ{});
            const auto first=std::size_t(500/step),end=std::size_t(2800/step);
            for(auto f=first;f<end;++f)work[f]=spectrum[bin(k+int(f))]*std::conj(kernel[f]);
            fft::fft_prefix(work,true,plan,last+1,stop);
            for(std::size_t i=0;i<=last;++i) {
                const double energy=power[i+m]-power[i];
                if(energy<1e-14||energy<1e-7*power.back())continue;
                const float score=float(std::norm(work[i])/(energy*m));
                if(score>pilot_floor)
                    offer({i,bool(mark),score,1800.+k*step});
            }
        };
        for(const auto& peak:peaks) {
            if(stop.stop_requested())return {};
            score_at(peak.bin);
            // The full-frame line and the shorter leading pilot can peak
            // in different bins during a Doppler slope. Pool their timing
            // peaks within the existing bounded sideband candidate bank.
            if(coded_page(divider,search.page)&&search.intensive&&
               std::norm(spectrum[bin(peak.bin)])>=carrier_threshold*power.back()) {
                const int delta=std::max(1,int(std::round(pilot_shoulder_hz/step)));
                for(int k:{peak.bin-delta,peak.bin+delta})
                    if(k>=lo&&k<=hi)score_at(k);
            }
        }
        if(!search.intensive||std::ranges::any_of(hits,[](auto h){return h.score>.065;})||
           std::ranges::any_of(incomplete,[](auto h){return h.score>.065;}))continue;
        // Within a native bit the delayed product removes the common
        // frequency error. Search this timing statistic independently of
        // the carrier line, then de-spread the training at the best delays.
        constexpr unsigned lag=3;
        if(history.differential.empty()) {
            history.differential.resize(n);
            for(std::size_t i=lag;i<x.size();++i)
                history.differential[i]=x[i]*std::conj(x[i-lag]);
            fft::fft(history.differential,false,plan,stop);
        }
        std::fill(work.begin(),work.end(),IQ{});
        IQ mean{};
        for(auto j=lag;j<m;++j) {
            work[j]=pilot[j*decimation]*std::conj(pilot[(j-lag)*decimation]);mean+=work[j];
        }
        mean/=float(m-lag);
        for(auto j=lag;j<m;++j)work[j]-=mean;
        fft::fft(work,false,plan,stop);
        for(std::size_t i=0;i<n;++i)work[i]=history.differential[i]*std::conj(work[i]);
        fft::fft_prefix(work,true,plan,last+1,stop);
        std::array<std::size_t,3> starts{};
        for(unsigned p=0;p<starts.size();++p) {
            double top=0;
            for(std::size_t i=0;i<=last;++i) {
                const auto energy=power[i+m]-power[i];
                const auto v=energy<1e-14||energy<1e-7*power.back()?0:std::norm(work[i])/(energy*energy);
                if(v>top&&std::none_of(starts.begin(),starts.begin()+p,[&](auto at){
                    return std::abs(double(at)-i)<2*per_bit;})) {top=v;starts[p]=i;}
            }
            if(top<3./m||stop.stop_requested())break;
            Signal differential(n);
            for(std::size_t j=0;j<m;++j)differential[j]=x[starts[p]+j]*std::conj(pilot[j*decimation]);
            fft::fft(differential,false,plan,stop);
            int best=lo;
            for(int k=lo+1;k<=hi;++k)
                if(std::norm(differential[bin(k)])>std::norm(differential[bin(best)]))best=k;
            const auto energy=power[starts[p]+m]-power[starts[p]];
            const auto score=std::norm(differential[bin(best)])/(energy*m);
            if(score>pilot_floor)
                offer({starts[p],bool(mark),float(score),1800.+best*step});
        }
    }
    std::erase_if(hits,[&](const auto& hit) {
        return std::ranges::any_of(incomplete,[&](const auto& other) {
            return other.first-hit.first<extent&&other.score>2*hit.score;
        });
    });
    if(include_incomplete)hits.insert(hits.end(),incomplete.begin(),incomplete.end());
    std::ranges::sort(hits,std::greater{},&SidebandHit::score);
    return hits;
}
}
