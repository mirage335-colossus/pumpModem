#include "tape_mark.hpp"
#include "datapump/resampler.hpp"
#include "search_fft.hpp"
#include "short_tile_transform.hpp"
#include "single_carrier_waveform.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::fast::detail::tape_mark {
namespace {
using Complex=std::complex<double>;
using acoustic_ofdm::ShortTileTransform;
namespace fft=datapump::modem::detail::search_fft;
constexpr std::size_t word_bytes=80;
constexpr std::size_t word_bits=8*word_bytes;
constexpr std::size_t timing_candidates=17;
constexpr std::size_t decode_candidates=4;
constexpr double tau=2.*std::numbers::pi;

struct Prefix {
    std::size_t samples_per_tile,first_bin,tones,observations,pairs;
    double rate;
    explicit Prefix(const Profile& p)
        :samples_per_tile(p.ofdm_fft_size),
         first_bin(static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*samples_per_tile/p.sample_rate))),
         tones(static_cast<std::size_t>(std::floor(p.ofdm_high_hz*samples_per_tile/p.sample_rate))-first_bin+1),
         // A deep fade can spoil an entire pair when the word spans a
         // narrow band. Every coded bit needs a second independent view.
         observations(samples_per_tile==ShortTileTransform::size?8:
             std::clamp(tones/word_bits,std::size_t{2},std::size_t{4})),
         pairs((word_bits*observations+tones-1)/tones),rate(p.sample_rate) {}
    std::size_t samples() const {return 2*samples_per_tile*pairs;}
    std::size_t lanes(std::size_t pair) const {return std::min(tones,word_bits*observations-pair*tones);}
    std::size_t carrier(std::size_t lane,std::size_t count) const {return first_bin+(lane*tones)/count;}
    std::size_t bit(std::size_t pair,std::size_t lane) const {
        const auto serial=pair*tones+lane;
        // Coprime interleaver and a new rotation for each observation.
        // Deep frequency notches and short time fades then affect different code bits.
        return (181*(serial%word_bits)+397*(serial/word_bits))%word_bits;
    }
};

struct Transform {
    fft::DoublePlan plan;
    std::optional<ShortTileTransform> short_plan;
    explicit Transform(std::size_t n):plan(n==ShortTileTransform::size?1:n) {
        if(n==ShortTileTransform::size)short_plan.emplace();
    }
    void apply(std::vector<Complex>& data,bool inverse,std::stop_token stop={}) const {
        if(short_plan)short_plan->apply(std::span<Complex,ShortTileTransform::size>(data.data(),data.size()),inverse);
        else fft::fft(data,inverse,plan,stop);
    }
};

struct PairSpectra {
    std::vector<Complex> first,second;
    explicit PairSpectra(std::size_t n):first(n),second(n) {}
    void read(std::span<const float> pcm,std::size_t origin,double hz,double rate,
              const Transform& transform,std::stop_token stop) {
        if(hz==0.) {
            std::copy_n(pcm.begin()+origin,first.size(),first.begin());
            std::copy_n(pcm.begin()+origin+first.size(),second.size(),second.begin());
        } else {
            const auto phase_step=-tau*hz/rate;
            const auto step=std::polar(1.,phase_step);
            auto phasor=std::polar(1.,phase_step*origin);
            for(std::size_t i=0;i<first.size();++i,phasor*=step)first[i]=static_cast<double>(pcm[origin+i])*phasor;
            for(std::size_t i=0;i<second.size();++i,phasor*=step)
                second[i]=static_cast<double>(pcm[origin+first.size()+i])*phasor;
        }
        transform.apply(first,false,stop);
        transform.apply(second,false,stop);
    }
};

struct AxisEvidence {
    Complex direction{};
    Complex mean{};
    double weight=0.;
    double score() const {return weight>0.?std::abs(direction)/weight:0.;}
    double angle() const {return .5*std::arg(-direction);}
};

AxisEvidence axis(const Prefix& prefix,const PairSpectra& spectra,std::size_t pair,int shift=0) {
    AxisEvidence result;
    const auto count=prefix.lanes(pair);
    for(std::size_t lane=0;lane<count;++lane) {
        const auto k=static_cast<std::size_t>(static_cast<std::ptrdiff_t>(prefix.carrier(lane,count))+shift);
        const auto product=spectra.second[k]*std::conj(spectra.first[k]);
        const auto magnitude=std::abs(product);
        const auto sum=std::norm(spectra.first[k])+std::norm(spectra.second[k]);
        if(magnitude==0.||sum<=std::numeric_limits<double>::min())continue;
        // Normalize away per-tone response. Balance limits the influence of
        // a tone detected in only one of the two windows.
        const auto weight=2.*magnitude/sum;
        const auto unit=product/magnitude;
        result.direction+=weight*unit*unit;
        result.mean+=weight*unit;
        result.weight+=weight;
    }
    return result;
}

void include(AxisEvidence& combined,const AxisEvidence& measured) {
    combined.direction+=measured.direction;
    combined.mean+=measured.mean;
    combined.weight+=measured.weight;
}

bool plausible_timestamp(const AxisEvidence& evidence) {
    // Independently phased noise falls as 1/sqrt(number of tones). A
    // sustained tone can have an axis but lacks balanced bit polarities.
    return evidence.score()>=std::max(.16,3.5/std::sqrt(std::max(1.,evidence.weight)))&&
        std::abs(evidence.mean)<=.65*evidence.weight;
}

void accumulate_timestamp(const Prefix& prefix,const PairSpectra& spectra,std::size_t pair,
                           int shift,double phase,std::span<float,word_bits> soft) {
    const auto measured=axis(prefix,spectra,pair,shift).angle();
    // Independent fades still leave a half-turn ambiguity for each pair.
    const auto angle=phase+std::remainder(measured-phase,std::numbers::pi);
    const auto derotate=std::polar(1.,-angle);
    const auto count=prefix.lanes(pair);
    for(std::size_t lane=0;lane<count;++lane) {
        const auto k=static_cast<std::size_t>(static_cast<std::ptrdiff_t>(prefix.carrier(lane,count))+shift);
        const auto x=spectra.first[k],y=spectra.second[k];
        const auto energy=std::norm(x)+std::norm(y);
        if(energy<=std::numeric_limits<double>::min())continue;
        const auto evidence=(derotate*y*std::conj(x)).imag()/std::sqrt(energy);
        soft[prefix.bit(pair,lane)]+=static_cast<float>(evidence);
    }
}

std::optional<std::uint64_t> timestamp_either_polarity(std::span<float,word_bits> soft,std::stop_token stop) {
    if(const auto epoch=timestamp_from_soft(soft,stop))return epoch;
    for(auto& value:soft)value=-value;
    return timestamp_from_soft(soft,stop);
}

struct Candidate {
    std::size_t origin=0;
    AxisEvidence axis;
};

std::optional<std::uint64_t> decode_candidate(const Prefix& prefix,const Search& search,
        const Candidate& candidate,double frequency,const Transform& transform,PairSpectra& spectra) {
    std::array<float,word_bits> soft{};
    const auto expected=candidate.axis.angle()-tau*frequency*prefix.samples_per_tile/prefix.rate;
    for(std::size_t pair=0;pair<prefix.pairs;++pair) {
        if(search.stop.stop_requested())return {};
        const auto origin=candidate.origin+2*pair*prefix.samples_per_tile;
        spectra.read(search.pcm,origin,frequency,prefix.rate,transform,search.stop);
        accumulate_timestamp(prefix,spectra,pair,0,expected,soft);
    }
    return timestamp_either_polarity(soft,search.stop);
}

struct WideCandidate {
    std::size_t origin;
    double fractional_bin,score;
};

std::vector<float> narrow_pcm(std::span<const float> pcm,std::uint32_t rate,unsigned factor,std::stop_token stop) {
    std::vector<float> result((pcm.size()+factor-1)/factor);
    audio::Resampler resampler(rate,rate/factor);
    std::size_t consumed=0,produced=0;
    while(!resampler.finished()) {
        if(stop.stop_requested())return {};
        const auto progress=resampler.process(pcm.subspan(consumed),std::span(result).subspan(produced),true);
        consumed+=progress.consumed;
        produced+=progress.produced;
        if(!progress.consumed&&!progress.produced&&!resampler.finished())return {};
    }
    result.resize(produced);
    return result;
}

std::optional<Detection> decode_wide_ssb(const Prefix& prefix,const Search& search,std::size_t last) {
    // Widen SSB carrier acquisition on the receive side. Downsample the
    // narrow audio band once. The tile duration and every bin coordinate
    // are unchanged. Integer shifts then reindex a fractional FFT, so their
    // number does not multiply transform work.
    const auto spacing=prefix.rate/prefix.samples_per_tile;
    const auto limit=std::min(search.frequency_bound_hz,ssb_capture_offset_limit_hz+.5);
    const auto highest=prefix.first_bin+prefix.tones-1;
    const unsigned factor=highest*spacing+limit<.35*prefix.rate/4.?4U:1U;
    const auto length=prefix.samples_per_tile/factor;
    const auto projected_rate=prefix.rate/factor;
    if(highest>=length/2)return {};
    const auto max_shift=static_cast<int>(std::min({std::ceil(limit/spacing+.5),
        double(prefix.first_bin-1),double(length/2-1-highest)}));
    const auto lookback=2*prefix.pairs*length;
    auto input=search.pcm;
    std::vector<float> projected;
    if(factor>1) {
        projected=narrow_pcm(search.pcm,static_cast<std::uint32_t>(prefix.rate),factor,search.stop);
        if(projected.empty())return {};
        input=projected;
    }
    if(input.size()<lookback)return {};
    const auto earliest=(search.first_origin+factor/2)/factor;
    const auto latest=std::min((last+factor/2)/factor,input.size()-lookback);
    if(earliest>latest)return {};
    const auto count=std::min(timing_candidates,latest-earliest+1);
    const auto probe_pairs=std::min(prefix.pairs,std::size_t{2});
    const Transform transform(length);
    std::vector<PairSpectra> spectra;
    spectra.reserve(prefix.pairs);
    for(std::size_t i=0;i<prefix.pairs;++i)spectra.emplace_back(length);
    constexpr std::array fractions{0.,-1./3.,1./3.};
    std::vector<WideCandidate> candidates;
    candidates.reserve(count*fractions.size());
    const auto read=[&](std::size_t origin,double fraction,std::size_t pairs) {
        for(std::size_t pair=0;pair<pairs;++pair) {
            if(search.stop.stop_requested())return;
            spectra[pair].read(input,origin+2*pair*length,fraction*spacing,projected_rate,transform,search.stop);
        }
    };
    const auto within=[&](int shift,double fraction) {
        return std::abs((shift+fraction)*spacing)<=limit+.55*spacing;
    };
    for(std::size_t i=0;i<count;++i) {
        const auto origin=earliest+(count==1?0:i*(latest-earliest)/(count-1));
        for(const auto fraction:fractions) {
            read(origin,fraction,probe_pairs);
            if(search.stop.stop_requested())return {};
            double score=0.;
            for(int shift=-max_shift;shift<=max_shift;++shift) {
                if(!within(shift,fraction))continue;
                AxisEvidence combined;
                for(std::size_t pair=0;pair<probe_pairs;++pair)
                    include(combined,axis(prefix,spectra[pair],pair,shift));
                if(plausible_timestamp(combined))score=std::max(score,combined.score());
            }
            if(score>0.)candidates.push_back({origin,fraction,score});
        }
    }
    std::ranges::sort(candidates,[](const auto& a,const auto& b){return a.score>b.score;});
    struct ShiftFit {int bins;AxisEvidence evidence;};
    std::vector<ShiftFit> shifts;
    shifts.reserve(2*max_shift+1);
    for(const auto& candidate:std::span(candidates).first(std::min(candidates.size(),decode_candidates))) {
        read(candidate.origin,candidate.fractional_bin,prefix.pairs);
        if(search.stop.stop_requested())return {};
        shifts.clear();
        for(int shift=-max_shift;shift<=max_shift;++shift) {
            if(!within(shift,candidate.fractional_bin))continue;
            AxisEvidence combined;
            for(std::size_t pair=0;pair<prefix.pairs;++pair)
                include(combined,axis(prefix,spectra[pair],pair,shift));
            if(plausible_timestamp(combined))shifts.push_back({shift,combined});
        }
        std::ranges::sort(shifts,[](const auto& a,const auto& b){return a.evidence.score()>b.evidence.score();});
        for(const auto& fit:shifts) {
            if(search.stop.stop_requested())return {};
            std::array<float,word_bits> soft{};
            for(std::size_t pair=0;pair<prefix.pairs;++pair)
                accumulate_timestamp(prefix,spectra[pair],pair,fit.bins,fit.evidence.angle(),soft);
            if(const auto epoch=timestamp_either_polarity(soft,search.stop))
                return Detection{*epoch,std::clamp(candidate.origin*factor,search.first_origin,last),fit.evidence.score()};
        }
    }
    return {};
}

void shape(const Prefix& prefix,std::vector<std::complex<float>>& result) {
    // Use the same band edges and symmetric pulse as the addressed OFDM
    // stream. There are no extra emitted samples before or after the mark.
    constexpr std::size_t radius=96;
    constexpr std::size_t max_samples=6*32768;
    if(result.size()>max_samples)throw Error("Fast tape mark exceeds its OFDM geometry");
    constexpr double guard=100.;
    const auto low=static_cast<double>(prefix.first_bin)/prefix.samples_per_tile-guard/prefix.rate;
    const auto high=static_cast<double>(prefix.first_bin+prefix.tones-1)/prefix.samples_per_tile+guard/prefix.rate;
    std::array<float,radius+1> pulse{};
    pulse.front()=static_cast<float>(2.*(high-low));
    for(std::size_t i=1;i<=radius;++i) {
        const auto x=static_cast<double>(i), taper=tau*x/(2.*radius);
        const auto window=.42+.5*std::cos(taper)+.08*std::cos(2.*taper);
        pulse[i]=static_cast<float>(window*(std::sin(tau*high*x)-std::sin(tau*low*x))/(std::numbers::pi*x));
    }
    std::vector<std::complex<float>> padded(result.size()+2*radius);
    std::ranges::copy(result,padded.begin()+radius);
    for(std::size_t i=0;i<result.size();++i) {
        const auto center=i+radius;
        auto value=padded[center]*pulse.front();
        for(std::size_t j=1;j<=radius;++j)value+=(padded[center-j]+padded[center+j])*pulse[j];
        result[i]=value;
    }
}
}

std::size_t ofdm_samples(const Profile& p) {
    return Prefix(p).samples();
}

std::vector<std::complex<float>> encode_ofdm(const Profile& p,std::uint64_t epoch) {
    const Prefix prefix(p);
    const auto coded=timestamp_bits(epoch,word_bytes);
    const Transform transform(prefix.samples_per_tile);
    std::vector<std::complex<float>> result(prefix.samples());
    std::vector<Complex> first(prefix.samples_per_tile),second(prefix.samples_per_tile);
    const auto scale=2.*p.amplitude*prefix.samples_per_tile/(4.5*std::sqrt(2.*prefix.tones));
    for(std::size_t pair=0;pair<prefix.pairs;++pair) {
        std::ranges::fill(first,Complex{});
        std::ranges::fill(second,Complex{});
        const auto labels=random_labels(2*prefix.tones,p.constellation);
        for(std::size_t lane=0;lane<prefix.tones;++lane) {
            const auto k=prefix.first_bin+lane;
            first[k]=square_qam_point(p.constellation,labels[lane]);
            second[k]=square_qam_point(p.constellation,labels[prefix.tones+lane]);
        }
        const auto count=prefix.lanes(pair);
        for(std::size_t lane=0;lane<count;++lane) {
            const auto k=prefix.carrier(lane,count);
            const auto rotation=coded[prefix.bit(pair,lane)]?1.:-1.;
            // A quarter turn preserves every legal square-QAM constellation
            // and never copies a point. Only the public timestamp/FEC
            // determines the signed change from the freshly drawn point.
            second[k]=first[k]*Complex{0.,rotation};
        }
        transform.apply(first,true);
        transform.apply(second,true);
        const auto origin=result.begin()+2*pair*prefix.samples_per_tile;
        std::transform(first.begin(),first.end(),origin,[&](auto x){return static_cast<std::complex<float>>(x*scale);});
        std::transform(second.begin(),second.end(),origin+prefix.samples_per_tile,
                       [&](auto x){return static_cast<std::complex<float>>(x*scale);});
    }
    shape(prefix,result);
    return result;
}

std::optional<Detection> decode_ofdm(const Profile& p,const Search& search) {
    const Prefix prefix(p);
    if(search.pcm.size()<prefix.samples()||search.first_origin>search.last_origin||
       search.first_origin>search.pcm.size()-prefix.samples())return {};
    const auto last=std::min(search.last_origin,search.pcm.size()-prefix.samples());
    const auto spacing=prefix.rate/prefix.samples_per_tile;
    if(p.channel==Channel::ssb&&search.frequency_bound_hz>=spacing)
        return decode_wide_ssb(prefix,search,last);
    const auto range=last-search.first_origin;
    const auto count=std::min(timing_candidates,range+1);
    const Transform transform(prefix.samples_per_tile);
    PairSpectra spectra(prefix.samples_per_tile);
    std::vector<Candidate> candidates;
    candidates.reserve(count);
    for(std::size_t i=0;i<count;++i) {
        if(search.stop.stop_requested())return {};
        const auto origin=search.first_origin+(count==1?0:i*range/(count-1));
        AxisEvidence combined;
        for(std::size_t pair=0;pair<std::min(prefix.pairs,std::size_t{2});++pair) {
            spectra.read(search.pcm,origin+2*pair*prefix.samples_per_tile,0.,prefix.rate,transform,search.stop);
            include(combined,axis(prefix,spectra,pair));
        }
        if(plausible_timestamp(combined))candidates.push_back({origin,combined});
    }
    std::ranges::sort(candidates,[](const Candidate& a,const Candidate& b){return a.axis.score()>b.axis.score();});
    const auto limit=std::max(0.,search.frequency_bound_hz);
    for(const auto& candidate:std::span(candidates).first(std::min(candidates.size(),decode_candidates))) {
        if(search.stop.stop_requested())return {};
        if(const auto epoch=decode_candidate(prefix,search,candidate,0.,transform,spectra))
            return Detection{*epoch,candidate.origin,candidate.axis.score()};
        if(limit==0.)continue;
        // The blind axis estimates frequency modulo half a subcarrier. Try
        // the nearest phase aliases in the admitted audio-frequency range.
        const auto measured=candidate.axis.angle()*spacing/tau;
        std::array<double,3> frequencies{measured,measured-.5*spacing,measured+.5*spacing};
        if(std::abs(frequencies[2])<std::abs(frequencies[1]))std::swap(frequencies[1],frequencies[2]);
        for(const auto hz:frequencies) {
            if(std::abs(hz)>limit||std::abs(hz)<.01*spacing)continue;
            if(const auto epoch=decode_candidate(prefix,search,candidate,hz,transform,spectra))
                return Detection{*epoch,candidate.origin,candidate.axis.score()};
        }
    }
    return {};
}
}
