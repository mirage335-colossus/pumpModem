#include "tape_mark.hpp"

#include "single_carrier_waveform.hpp"
#include "../search_fft.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/resampler.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <queue>

namespace datapump::fast::detail::tape_mark {
namespace {
using Complex=std::complex<float>;
namespace fft=modem::detail::search_fft;
// Fixed public timestamp word with 16 data bytes and 32 RS parity bytes.
constexpr std::size_t word_bytes=48;
constexpr std::size_t word_bits=8*word_bytes;
constexpr std::size_t mark_symbols=2*word_bits;
constexpr unsigned timing_phases=16;
constexpr std::size_t candidate_limit=96;
constexpr double pi=std::numbers::pi_v<double>;

struct Geometry {
    double sps;
    double radius;
    std::size_t span;
    std::size_t grid_step;
};

Geometry geometry(const Profile& p) {
    validate(p);
    if(p.modulation!=ModulationFamily::qam||p.acoustic_ofdm)
        throw Error("Fast tape mark requires single-carrier QAM");
    const auto sps=static_cast<double>(p.sample_rate)/p.symbol_rate;
    const auto radius=single_carrier_pulse_radius(p);
    const auto span=std::floor((mark_symbols-1+2*radius)*sps)+1;
    if(!std::isfinite(span)||span>std::numeric_limits<std::size_t>::max()/8.)
        throw Error("Invalid Fast single-carrier tape mark duration");
    return {sps,radius,static_cast<std::size_t>(span),single_carrier_low_rate_decimation(p)};
}

// Four-point interpolation on the native narrow-band grid. This uses the same
// Lagrange polynomial as the single-carrier waveform's PCM interpolation.
Complex interpolate(std::span<const Complex> points,double at) {
    if(at<0.)return {};
    const auto i=static_cast<std::size_t>(at);
    if(i>=points.size())return {};
    const auto fraction=static_cast<float>(at-static_cast<double>(i));
    if(i+2>=points.size())
        return i+1<points.size()?points[i]+fraction*(points[i+1]-points[i]):points[i];
    const auto previous=i?points[i-1]:Complex{};
    return previous*(-fraction*(fraction-1)*(fraction-2)/6)+
        points[i]*((fraction+1)*(fraction-1)*(fraction-2)/2)+
        points[i+1]*(-(fraction+1)*fraction*(fraction-2)/2)+
        points[i+2]*((fraction+1)*fraction*(fraction-1)/6);
}

std::vector<Complex> baseband(std::span<const float> pcm,const Profile& p,std::uint32_t rate,
                              std::stop_token stop) {
    std::vector<Complex> result;
    result.reserve(static_cast<std::size_t>(std::ceil(pcm.size()*static_cast<double>(rate)/p.sample_rate)));
    const auto step=std::polar(1.,-2*pi*p.carrier_hz/p.sample_rate);
    std::complex<double> oscillator{1.,0.};
    const auto mix=[&](std::size_t sample) {
        if(sample%4096==0)oscillator=std::polar(1.,-2*pi*p.carrier_hz*sample/p.sample_rate);
        const auto value=2.f*pcm[sample]*static_cast<Complex>(oscillator);
        oscillator*=step;
        return value;
    };
    if(rate==p.sample_rate) {
        for(std::size_t i=0;i<pcm.size();++i) {
            if(!(i%1024)&&stop.stop_requested())return {};
            result.push_back(mix(i));
        }
        return result;
    }

    audio::Resampler real(p.sample_rate,rate),imag(p.sample_rate,rate);
    std::array<float,1024> input_real{},input_imag{},output_real{},output_imag{};
    const auto push=[&](std::span<const float> x,std::span<const float> y,bool end) {
        const auto a=real.process(x,output_real,end);
        const auto b=imag.process(y,output_imag,end);
        if(a.consumed!=b.consumed||a.produced!=b.produced)
            throw Error("Fast tape mark quadrature resamplers diverged");
        for(std::size_t i=0;i<a.produced;++i)result.emplace_back(output_real[i],output_imag[i]);
        return a;
    };
    for(std::size_t at=0;at<pcm.size();) {
        if(stop.stop_requested())return {};
        const auto count=std::min(input_real.size(),pcm.size()-at);
        for(std::size_t i=0;i<count;++i) {
            const auto value=mix(at+i);
            input_real[i]=value.real();
            input_imag[i]=value.imag();
        }
        for(std::size_t consumed=0;consumed<count;) {
            const auto progress=push(std::span(input_real).first(count).subspan(consumed),
                                     std::span(input_imag).first(count).subspan(consumed),false);
            if(!progress.consumed&&!progress.produced)throw Error("Fast tape mark resampler stalled");
            consumed+=progress.consumed;
        }
        at+=count;
    }
    while(!real.finished()) {
        if(stop.stop_requested())return {};
        if(!push({},{},true).produced&&!real.finished())throw Error("Fast tape mark resampler drain stalled");
    }
    return result;
}

struct PairEvidence {
    Complex rotation{};
    float weight=0;
};

PairEvidence phase_evidence(Complex product) {
    const auto magnitude=std::abs(product);
    // A half-turn changes the bit's sign. Squaring removes just that sign,
    // leaving twice the per-symbol carrier rotation on either bit value.
    if(!std::isfinite(magnitude)||magnitude<=1.e-20f)return {};
    return {-product*(product/magnitude),magnitude};
}

struct Proposal {
    double center;
    float evidence;
    float coherence;
};

std::optional<Detection> find_timestamp(std::span<const Complex> signal,double sps,double radius,
                                        double ratio,std::size_t crop,const Search& search) {
    const auto first=(search.first_origin-crop)*ratio+radius*sps;
    const auto last=(search.last_origin-crop)*ratio+radius*sps;
    const auto weaker=[](const Proposal& a,const Proposal& b){return a.evidence>b.evidence;};
    std::priority_queue<Proposal,std::vector<Proposal>,decltype(weaker)> proposals(weaker);
    for(unsigned phase=0;phase<timing_phases;++phase)for(unsigned parity=0;parity<2;++parity) {
        if(search.stop.stop_requested())return {};
        const auto beginning=first+(parity+double(phase)/timing_phases)*sps;
        std::array<PairEvidence,word_bits> recent{};
        PairEvidence sum;
        for(std::size_t i=0;;++i) {
            const auto center=beginning+2*i*sps;
            const auto start=center-2*(word_bits-1)*sps;
            if(start>last+1.e-7||center+sps>=signal.size())break;
            if(!(i%256)&&search.stop.stop_requested())return {};
            const auto product=interpolate(signal,center+sps)*std::conj(interpolate(signal,center));
            auto& oldest=recent[i%word_bits];
            const auto next=phase_evidence(product);
            sum.rotation+=next.rotation-oldest.rotation;
            sum.weight+=next.weight-oldest.weight;
            oldest=next;
            if(i<word_bits-1||sum.weight<1.e-20f)continue;
            const auto evidence=std::abs(sum.rotation);
            const auto coherence=evidence/sum.weight;
            // A product on the wrong pair calendar has randomized phase.
            // Reserve the RS checks for windows with coherent pair evidence.
            // Rank by total evidence so partial windows surrounded by silence
            // do not outrank a complete timestamp with the same coherence.
            if(!std::isfinite(coherence)||coherence<.30f)continue;
            if(proposals.size()==candidate_limit) {
                if(evidence<=proposals.top().evidence)continue;
                proposals.pop();
            }
            proposals.push({start,evidence,coherence});
        }
    }
    std::vector<Proposal> ranked;
    ranked.reserve(proposals.size());
    while(!proposals.empty()) {
        ranked.push_back(proposals.top());
        proposals.pop();
    }
    for(auto it=ranked.rbegin();it!=ranked.rend();++it) {
        if(search.stop.stop_requested())return {};
        std::array<Complex,word_bits> products{};
        Complex rotation_sum{};
        for(std::size_t i=0;i<word_bits;++i) {
            const auto from=it->center+2*i*sps;
            products[i]=interpolate(signal,from+sps)*std::conj(interpolate(signal,from));
            rotation_sum+=phase_evidence(products[i]).rotation;
        }
        const auto carrier=std::polar(1.f,-.5f*std::arg(rotation_sum));
        std::array<float,word_bits> soft{};
        std::ranges::transform(products,soft.begin(),[&](Complex value){return std::imag(value*carrier);});
        auto epoch=timestamp_from_soft(soft,search.stop);
        if(!epoch) {
            // The doubled estimate determines the carrier step modulo pi.
            // Check the other polarity with the same fixed timestamp digest.
            for(auto& value:soft)value=-value;
            epoch=timestamp_from_soft(soft,search.stop);
        }
        if(epoch) {
            const auto origin=double(crop)+(it->center-radius*sps)/ratio;
            return Detection{*epoch,static_cast<std::size_t>(std::llround(origin)),it->coherence};
        }
    }
    return {};
}
}

std::size_t single_carrier_samples(const Profile& p) {
    return geometry(p).span;
}

std::vector<Complex> encode_single_carrier(const Profile& p,std::uint64_t epoch) {
    const auto g=geometry(p);
    const auto bits=timestamp_bits(epoch,word_bytes);
    const auto random=random_labels(word_bits,p.constellation);
    RrcPulseTable pulse(p.rolloff,g.radius);
    const auto grid_sps=g.sps/g.grid_step;
    std::vector<Complex> grid((g.span-1)/g.grid_step+3);
    const auto add=[&](std::size_t symbol,Complex point) {
        const auto center=(g.radius+symbol)*grid_sps;
        const auto first=static_cast<std::size_t>(std::floor(symbol*grid_sps));
        const auto past=std::min(grid.size(),static_cast<std::size_t>(std::ceil((symbol+2*g.radius)*grid_sps))+1);
        for(auto i=first;i<past;++i)grid[i]+=point*static_cast<float>(pulse((i-center)/grid_sps));
    };
    for(std::size_t i=0;i<word_bits;++i) {
        const auto point=static_cast<Complex>(square_qam_point(p.constellation,random[i]));
        add(2*i,point);
        // A quarter-turn preserves every square QAM alphabet and always
        // changes the point. Every pair starts at a fresh random label.
        add(2*i+1,point*Complex{0.f,bits[i]?1.f:-1.f});
    }

    const auto omega=2*pi*p.carrier_hz/p.sample_rate;
    const auto step=std::polar(1.,omega);
    std::complex<double> oscillator{1.,0.};
    std::vector<Complex> result(g.span);
    for(std::size_t i=0;i<result.size();++i) {
        const auto value=g.grid_step==1?grid[i]:interpolate(grid,double(i)/g.grid_step);
        if(i%4096==0)oscillator=std::polar(1.,omega*i);
        result[i]=static_cast<float>(p.amplitude)*value*static_cast<Complex>(oscillator);
        oscillator*=step;
    }
    return result;
}

std::optional<Detection> decode_single_carrier(const Profile& p,const Search& search) {
    const auto g=geometry(p);
    if(search.stop.stop_requested()||search.pcm.size()<g.span)return {};
    auto bounded=search;
    bounded.last_origin=std::min(search.last_origin,search.pcm.size()-g.span);
    if(bounded.first_origin>bounded.last_origin)return {};
    const auto padding=static_cast<std::size_t>(std::ceil(g.radius*g.sps));
    const auto crop=bounded.first_origin>padding?bounded.first_origin-padding:0;
    const auto end=bounded.last_origin+g.span;
    const auto past=end+std::min(padding,search.pcm.size()-end);
    const auto rate=static_cast<std::uint32_t>(std::ceil(double(p.sample_rate)/g.grid_step));
    const auto ratio=double(rate)/p.sample_rate;
    const auto sps=g.sps*ratio;
    const auto half=static_cast<std::size_t>(std::ceil(g.radius*sps));
    auto input=baseband(search.pcm.subspan(crop,past-crop),p,rate,search.stop);
    if(input.empty()||search.stop.stop_requested())return {};
    const auto unpadded=input.size();
    const auto size=std::bit_ceil(unpadded+2*half);
    input.resize(size);
    const fft::FloatPlan fft_plan(size,search.stop);
    fft::fft(input,false,fft_plan,search.stop);
    std::vector<Complex> match(size);
    const auto apply_match=[&](double frequency) {
        std::ranges::fill(match,Complex{});
        const auto angular=2*pi*frequency/rate;
        for(std::size_t i=0;i<2*half+1;++i) {
            const auto tick=double(i)-half;
            const auto pulse=static_cast<float>(root_raised_cosine(tick/sps,p.rolloff)/sps);
            match[i]=frequency==0.?Complex{pulse,0}:std::polar(1.f,static_cast<float>(angular*tick))*pulse;
        }
        fft::fft(match,false,fft_plan,search.stop);
        fft::multiply_spectra(match,match,input,search.stop);
        fft::fft(match,true,fft_plan,search.stop);
        return find_timestamp(std::span(match).subspan(half,unpadded),sps,g.radius,ratio,crop,bounded);
    };
    if(auto found=apply_match(0.))return found;
    // A sizable admitted offset can skew the sampled matched-filter eye.
    // Try two bounded recenterings only after the nominal receiver misses.
    const auto shift=std::min(search.frequency_bound_hz,.30*p.symbol_rate)/2;
    if(shift>.02*p.symbol_rate&&!search.stop.stop_requested()) {
        if(auto found=apply_match(shift))return found;
        if(!search.stop.stop_requested())return apply_match(-shift);
    }
    return {};
}
}
