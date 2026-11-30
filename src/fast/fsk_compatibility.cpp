#include "fsk_compatibility.hpp"
#include "ssb_quiet.hpp"
#include "ssb_acquisition_workers.hpp"
#include "datapump/resampler.hpp"
#include "datapump/audio.hpp"
#include "../audio_rates.hpp"
#include "fsk_schedule.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cfenv>
#include <cstdint>
#include <limits>
#include <mutex>
#include <numbers>
#include <numeric>
#include <utility>

namespace datapump::fast::detail {
namespace {
constexpr long double pi=3.141592653589793238462643383279502884L;
// All trigonometric finite sums use a bounded Taylor polynomial after
// reduction in units of pi. The explicit allowance also charges floating
// reduction/division and inverse residuals; no sampled minimum alone admits.
constexpr double kernel_error=std::max(2.e-10,
    static_cast<double>(std::numeric_limits<long double>::epsilon())*1.e9);
bool bounded_rotation_environment() noexcept {
#if defined(__FAST_MATH__)
    return false;
#endif
    if(std::fegetround()!=FE_TONEAREST||std::numeric_limits<long double>::radix!=2||
       std::numeric_limits<long double>::has_denorm!=std::denorm_present||
       !std::numeric_limits<double>::is_iec559||std::numeric_limits<double>::digits!=53)return false;
    // Reuse the actual-type probes from the finite timing/energy helpers.
    // Numeric traits do not detect reduced x87 precision or flush-to-zero.
    volatile long double tiny=std::numeric_limits<long double>::denorm_min();
    volatile long double twice=tiny+tiny;
    if(!(tiny>0&&twice>tiny))return false;
    volatile long double one=1;
    volatile long double epsilon=std::numeric_limits<long double>::epsilon();
    volatile long double incremented=one+epsilon;
    volatile long double difference=incremented-one;
    if(!(incremented>one&&difference==epsilon))return false;
    volatile double normal=std::numeric_limits<double>::min();
    volatile double half=.5;
    volatile double subnormal=normal*half;
    return subnormal>0&&subnormal==std::numeric_limits<double>::min()*.5;
}
long double sin_pi(long double x) {
    const auto whole=std::floor(x+.5L);
    const auto z=(x-whole)*pi;
    long double term=z,sum=z;
    for(unsigned k=1;k<=10;++k) {term*=-z*z/((2*k)*(2*k+1));sum+=term;}
    return std::fmod(std::abs(whole),2.L)>=1.L?-sum:sum;
}
// (1/N) sum_n cos(2*pi*f*(n-(N-1)/2)/Fs).
double dirichlet(std::size_t n,double fs,double frequency) {
    if(!n)return 0;
    long double x=static_cast<long double>(frequency)/fs;
    const auto alias=std::floor(x+.5L);
    x-=alias;
    const bool negative=(n%2==0)&&std::fmod(std::abs(alias),2.L)>=1.L;
    long double result;
    if(std::abs(x)*n<1.e-3L) {
        const auto x2=x*x*pi*pi;
        const auto n2=static_cast<long double>(n)*n;
        result=1-(n2-1)*x2/6+(3*n2*n2-10*n2+7)*x2*x2/360;
    } else result=sin_pi(n*x)/(n*sin_pi(x));
    return static_cast<double>(negative?-result:result);
}
class BasisOscillator {
public:
    BasisOscillator(std::size_t count,double fs,double frequency):count_(count),
        omega_(2*std::numbers::pi*frequency/fs),step_(std::polar(1.,omega_)) {}
    void seek(std::size_t i) {
        rotation_=std::polar(1.,omega_*(static_cast<double>(i)-(count_-1)*.5));
    }
    std::complex<double> next(std::size_t i) {
        if(i%256==0)seek(i);
        const auto value=rotation_;rotation_*=step_;return value;
    }
private:
    std::size_t count_;
    double omega_;
    std::complex<double> rotation_,step_;
};
using Matrix=std::vector<double>;
double infinity_norm(const Matrix& a,std::size_t n) {
    double bound=0;
    for(std::size_t i=0;i<n;++i) {
        double row=0;for(std::size_t j=0;j<n;++j)row+=std::abs(a[i*n+j]);
        bound=std::max(bound,row);
    }
    return bound;
}
struct Inverse {Matrix values;double norm_upper=0,error_upper=0;bool valid=false;};
Inverse inverse(const Matrix& matrix,std::size_t n,double entry_error) {
    std::vector<long double> lower(n*n),answer(n*n);
    for(std::size_t i=0;i<n;++i)for(std::size_t j=0;j<=i;++j) {
        long double value=matrix[i*n+j];
        for(std::size_t k=0;k<j;++k)value-=lower[i*n+k]*lower[j*n+k];
        if(i==j) {
            if(!(value>1.e-10L)||!std::isfinite(value))return {};
            lower[i*n+j]=std::sqrt(value);
        } else lower[i*n+j]=value/lower[j*n+j];
    }
    for(std::size_t column=0;column<n;++column) {
        std::vector<long double> work(n);
        for(std::size_t i=0;i<n;++i) {
            long double value=i==column?1:0;
            for(std::size_t k=0;k<i;++k)value-=lower[i*n+k]*work[k];
            work[i]=value/lower[i*n+i];
        }
        for(std::size_t ii=n;ii-->0;) {
            long double value=work[ii];
            for(std::size_t k=ii+1;k<n;++k)value-=lower[k*n+ii]*answer[k*n+column];
            answer[ii*n+column]=value/lower[ii*n+ii];
        }
    }
    Inverse result;result.values.resize(n*n);
    for(std::size_t i=0;i<n*n;++i)result.values[i]=static_cast<double>(answer[i]);
    const auto norm=infinity_norm(result.values,n);
    double residual=0;
    for(std::size_t i=0;i<n;++i) {
        long double row=0;
        for(std::size_t j=0;j<n;++j) {
            long double value=i==j?1:0;
            for(std::size_t k=0;k<n;++k)value-=static_cast<long double>(matrix[i*n+k])*result.values[k*n+j];
            row+=std::abs(value);
        }
        residual=std::max(residual,static_cast<double>(row));
    }
    residual+=n*entry_error*norm+64*n*n*std::numeric_limits<double>::epsilon()*norm;
    if(!(residual<1.e-3)||!std::isfinite(norm))return {};
    result.norm_upper=norm/(1-residual);
    result.error_upper=norm*residual/(1-residual);
    result.valid=true;return result;
}
double quadratic(const Matrix& inverse,std::span<const double> values) {
    long double sum=0;
    for(std::size_t i=0;i<values.size();++i)for(std::size_t j=0;j<values.size();++j)
        sum+=static_cast<long double>(values[i])*inverse[i*values.size()+j]*values[j];
    return static_cast<double>(sum);
}
struct TranslationResponse {
    std::size_t count,bins;
    double fs;
    Inverse gram;
    double error;
    TranslationResponse(std::size_t n,double sample_rate,std::size_t k):count(n),bins(k),fs(sample_rate) {
        Matrix h(k*k);
        for(std::size_t i=0;i<k;++i)for(std::size_t j=0;j<k;++j)
            h[i*k+j]=dirichlet(n,fs,(static_cast<double>(i)-j)*fsk_bucket_bin_hz);
        gram=inverse(h,k,kernel_error);
        error=k*(gram.error_upper+gram.norm_upper*(2*kernel_error+kernel_error*kernel_error))+
            128*k*k*std::numeric_limits<double>::epsilon()*gram.norm_upper;
    }
    double operator()(double offset) const {
        std::array<double,9> values{};
        for(std::size_t i=0;i<bins;++i)
            values[i]=dirichlet(count,fs,(static_cast<double>(i)-(bins-1)*.5)*fsk_bucket_bin_hz-offset);
        return std::clamp(quadratic(gram.values,std::span(values).first(bins)),0.,1.);
    }
};
// All positive-frequency columns are on the FSK bucket grid. Restricting
// a longer frame to the actual core cannot increase its absolute frame bound.
double full_complex_frame_bound(const Profile& p,std::size_t full_count,std::size_t bins) {
    // Both catalog tone spacings are integer multiples of the symbol rate.
    // Side bins are closer together and require the finite Gram bound.
    if(bins==1&&full_count==fsk::symbol_samples_floor(p.sample_rate)&&
       full_count==fsk::symbol_samples_ceil(p.sample_rate))return 1.;
    const int stride=static_cast<int>(std::llround(p.fsk_spacing_hz/fsk_bucket_bin_hz));
    const int extent=(p.fsk_tones-1)*stride+static_cast<int>(bins)-1;
    std::vector<double> differences(extent+1);
    for(int i=0;i<=extent;++i)differences[i]=std::abs(dirichlet(full_count,p.sample_rate,i*fsk_bucket_bin_hz))+kernel_error;
    double largest=0;
    for(unsigned tone=0;tone<p.fsk_tones;++tone)for(std::size_t side=0;side<bins;++side) {
        double row=0;
        const int center=tone*stride+static_cast<int>(side);
        for(unsigned other=0;other<p.fsk_tones;++other)for(std::size_t s=0;s<bins;++s)
            row+=differences[std::abs(center-static_cast<int>(other)*stride-static_cast<int>(s))];
        largest=std::max(largest,row);
    }
    return largest;
}
// Uniform bound on an image sum when every sum frequency stays inside (0,Fs).
double image_kernel_bound(double low,double high,std::size_t n,double fs) {
    if(!(low>0&&high<fs&&low<=high))return std::numeric_limits<double>::infinity();
    const auto denominator=std::min(std::abs(sin_pi(static_cast<long double>(low)/fs)),
        std::abs(sin_pi(static_cast<long double>(high)/fs)))-kernel_error;
    if(!(denominator>0))return std::numeric_limits<double>::infinity();
    return 1./(n*denominator)+kernel_error;
}
enum class ProjectionUse { standard, clock_tracked_data, quiet, acoustic_echo_data, acoustic_echo_resolved_data };
struct CacheEntry {Profile profile;ChannelAssumptions assumptions;FskReceiveGeometry geometry;
    double timing_base;ProjectionUse use;FskCompatibility receipt;};
std::pair<double,double> channel_band(Channel channel) {
    switch(channel) {
    case Channel::wire:return {300,18300};
    case Channel::acoustic:case Channel::acoustic_short:return {500,18000};
    case Channel::ssb:case Channel::fm:return {300,2700};
    }
    throw Error("Unknown Fast input-filter channel");
}
struct FilterRoute {
    bool bounded=false;
    double tx_error=0,rx_error=0,tx_gain=1,rx_gain=1,tx_lipschitz=0,rx_lipschitz=0;
    double tx_support=0,rx_support=0;
    double tx_lag_moment=0,rx_lag_moment=0;
    std::size_t tx_stages=0,rx_stages=0;
};
struct FilterCache {
    std::uint32_t logical,hardware;
    double low,high;
    FilterRoute route;
};
FilterRoute filter_route(std::uint32_t logical,std::uint32_t hardware,double low,double high) {
    // Cache the canonical stored-coefficient calculation, never a second DSP
    // implementation or a response measured from a convenient waveform.
    static std::mutex mutex;
    static std::vector<FilterCache> cache;
    std::lock_guard lock(mutex);
    for(const auto& item:cache)if(item.logical==logical&&item.hardware==hardware&&
        item.low==low&&item.high==high)return item.route;
    audio::Resampler transmit(logical,hardware,true),capture(hardware,logical,true);
    // The response proof charges curvature for every unsampled interval.
    // This wider step reduces first-use work and raises that error term.
    constexpr double grid_step_hz=64.;
    const auto tx=transmit.response_bound(low,high,grid_step_hz),rx=capture.response_bound(low,high,grid_step_hz);
    FilterRoute route;
    route.bounded=tx.bounded&&rx.bounded;
    if(route.bounded) {
        route.tx_error=tx.ideal_error_bound;route.rx_error=rx.ideal_error_bound;
        route.tx_gain=std::max(1.,tx.l1_gain_bound);route.rx_gain=std::max(1.,rx.l1_gain_bound);
        route.tx_lipschitz=tx.frequency_lipschitz_per_hz;route.rx_lipschitz=rx.frequency_lipschitz_per_hz;
        route.tx_support=tx.support_seconds;route.rx_support=rx.support_seconds;
        route.tx_lag_moment=tx.absolute_lag_moment_seconds;route.rx_lag_moment=rx.absolute_lag_moment_seconds;
        route.tx_stages=tx.stages;route.rx_stages=rx.stages;
    }
    if(cache.size()==256)cache.erase(cache.begin());
    cache.push_back({logical,hardware,low,high,route});return route;
}
struct InputEnvelope {
    bool bounded=false;
    double source_error=0,source_gain=1;
    double post_error=0,post_gain=1,post_lipschitz=0,post_support=0;
    double post_lag_moment=0;
    double rounding_rms=0;
};
InputEnvelope input_envelope(const Profile& p,std::uint32_t minimum_rate,bool unconverted_input,bool source_clock_conversion) {
    const auto [low,high]=channel_band(p.channel);
    // The remote transmitter promises only the public FSK baseline. A local
    // receiver hint may narrow capture routes, never remote playback routes.
    const auto transmit_routes=audio::detail::rate_candidates(p.sample_rate,fsk_public_minimum_hardware_rate);
    const auto capture_routes=unconverted_input?std::vector<std::uint32_t>{}:
        audio::detail::rate_candidates(p.sample_rate,minimum_rate);
    // The synthetic affine clock converter precedes propagation. Its error
    // is a uniform held-tone response error; it does not filter diffuse noise.
    InputEnvelope envelope;
    std::size_t source_stages=0;
    if(source_clock_conversion) {
        const auto source=filter_route(p.sample_rate,p.sample_rate,low,std::min(high,.42*p.sample_rate));
        if(!source.bounded)return envelope;
        envelope.source_error=source.tx_error;envelope.source_gain=source.tx_gain;
        source_stages=source.tx_stages;
    }
    double tx_error=0,rx_error=0,tx_gain=1,rx_gain=1,tx_lipschitz=0,rx_lipschitz=0;
    double tx_support=0,rx_support=0;
    double tx_lag_moment=0,rx_lag_moment=0;
    std::size_t tx_stages=0,rx_stages=0;
    for(const auto hardware:transmit_routes) {
        // Each route's own passband certificate is reused at every raised
        // floor; all required tones fit every admitted route in this set.
        const auto high_bound=std::min({high,.42*p.sample_rate,.42*hardware});
        if(high_bound<=low)return envelope;
        const auto route=filter_route(p.sample_rate,hardware,low,high_bound);
        if(!route.bounded)return envelope;
        tx_error=std::max(tx_error,route.tx_error);tx_gain=std::max(tx_gain,route.tx_gain);
        tx_lipschitz=std::max(tx_lipschitz,route.tx_lipschitz);tx_support=std::max(tx_support,route.tx_support);
        tx_lag_moment=std::max(tx_lag_moment,route.tx_lag_moment);tx_stages=std::max(tx_stages,route.tx_stages);
    }
    for(const auto hardware:capture_routes) {
        const auto high_bound=std::min({high,.42*p.sample_rate,.42*hardware});
        if(high_bound<=low)return envelope;
        const auto route=filter_route(p.sample_rate,hardware,low,high_bound);
        if(!route.bounded)return envelope;
        rx_error=std::max(rx_error,route.rx_error);rx_gain=std::max(rx_gain,route.rx_gain);
        rx_lipschitz=std::max(rx_lipschitz,route.rx_lipschitz);rx_support=std::max(rx_support,route.rx_support);
        rx_lag_moment=std::max(rx_lag_moment,route.rx_lag_moment);rx_stages=std::max(rx_stages,route.rx_stages);
    }
    // Explicit synthetic live tests put diffuse fading before the DAC. Cover
    // BOTH native converters after propagation, which also bounds the simpler
    // ordinary path with its playback converter before the physical channel.
    envelope.post_gain=rx_gain*tx_gain;
    envelope.post_error=rx_gain*tx_error+rx_error;
    envelope.post_lipschitz=rx_gain*tx_lipschitz+tx_gain*rx_lipschitz;
    envelope.post_support=tx_support+rx_support;
    envelope.post_lag_moment=rx_gain*tx_lag_moment+tx_gain*rx_lag_moment;
    // Normal-range PCM: each float output contributes at most a few float
    // epsilons in RMS. All coefficient-blend arithmetic is already charged in
    // response_bound(). Include source/channel projections and stage outputs.
    envelope.rounding_rms=4*std::numeric_limits<float>::epsilon()*
        envelope.post_gain*envelope.source_gain*(tx_stages+rx_stages+source_stages+4);
    envelope.bounded=true;return envelope;
}
bool same_geometry(const Profile& a,const Profile& b) {
    return a.channel==b.channel&&a.modulation==b.modulation&&a.sample_rate==b.sample_rate&&
        a.carrier_hz==b.carrier_hz&&a.fsk_tones==b.fsk_tones&&a.fsk_spacing_hz==b.fsk_spacing_hz&&
        a.fsk_minimum_hardware_rate==b.fsk_minimum_hardware_rate;
}
unsigned maximum_bucket_half_width(const Profile& p) {
    // Additional side bins are eligible only for the wider tone spacing.
    return p.fsk_spacing_hz>=62.5?4U:0U;
}
void validate_projection_request(const Profile& p,const FskCompatibility& receipt,double offset) {
    validate(p);
    if(p.modulation!=ModulationFamily::fsk||!receipt.admitted||!receipt.core_count||
       p.channel!=receipt.channel||p.sample_rate!=receipt.sample_rate||p.fsk_tones!=receipt.fsk_tones||
       p.fsk_spacing_hz!=receipt.fsk_spacing_hz||p.carrier_hz!=receipt.carrier_hz||
       p.fsk_minimum_hardware_rate!=receipt.requested_hardware_rate||
       receipt.wire_sample_rate<44100||receipt.wire_sample_rate>192000||
       (!receipt.unconverted_input&&receipt.wire_sample_rate!=receipt.sample_rate)||
       receipt.transmit_hardware_rate_floor!=fsk_public_minimum_hardware_rate||
       receipt.minimum_hardware_rate<fsk_public_minimum_hardware_rate||
       receipt.geometry_hardware_rate_floor!=receipt.minimum_hardware_rate||
       !std::isfinite(receipt.timing_base_seconds)||receipt.timing_base_seconds<0||
       receipt.timing_base_seconds>=fsk::symbol_period*.5||
       receipt.bucket_half_width>maximum_bucket_half_width(p)||
       receipt.bins_per_tone!=2*receipt.bucket_half_width+1||receipt.projection_rank!=2*receipt.bins_per_tone||
       receipt.core_first>receipt.full_count||receipt.core_count>receipt.full_count-receipt.core_first||
       !std::isfinite(offset)||std::abs(offset)>receipt.common_frequency_hz+1.e-8)
        throw Error("Fast FSK projection bank requires an admitted common-frequency hypothesis");
}
struct IdealCertificate {
    bool admitted=false;
    double correct=0,competing=0,bank_operator_upper=0;
    std::string reason;
};
struct IdealGeometry {
    Channel channel;
    std::uint32_t sample_rate;
    unsigned tones,bins;
    std::size_t full_count,core_count;
    double spacing,low,high,sigma;
    bool operator==(const IdealGeometry&) const = default;
};
constexpr double minimum_wanted_energy=.75;
bool energy_separated(const Profile& p,double correct,double competing) noexcept {
    if(correct<minimum_wanted_energy)return false;
    // At one-baud spacing preserve a positive pairwise margin of 3/8 of
    // input energy while budgeting enough aperture for timing holdover.
    // The wider two-tone mode keeps its stricter leakage ratio.
    return p.fsk_tones==4?correct-competing>=.375:correct>=3*competing;
}
IdealCertificate calculate_ideal(const Profile& p,const FskCompatibility& r,double low,double high) {
    IdealCertificate result;
    const auto reject=[&](const char* why) {result.reason=why;return result;};
    const auto bins=r.bins_per_tone;
    TranslationResponse response(r.core_count,p.sample_rate,bins);
    if(!response.gram.valid)return reject("Fast FSK finite projection Gram geometry is insufficiently conditioned");
    const auto image_full=image_kernel_bound(2*low,2*high,r.full_count,p.sample_rate);
    const auto full_complex=full_complex_frame_bound(p,r.full_count,bins);
    const auto full_real=full_complex+p.fsk_tones*bins*image_full;
    const auto image_core=image_kernel_bound(2*low,2*high,r.core_count,p.sample_rate);
    const auto image_ratio=response.gram.norm_upper*bins*image_core;
    if(!(image_ratio<.5))return reject("Fast FSK real-input image/Gram geometry is insufficiently conditioned");
    const auto inverse_real=response.gram.norm_upper/(1-image_ratio);
    const auto full_ratio=static_cast<double>(r.full_count)/r.core_count;
    result.bank_operator_upper=full_ratio*full_real*inverse_real;
    const auto complex_operator=full_ratio*full_complex*response.gram.norm_upper;
    // Both public tone spacings are exact shifts of this dyadic grid. The
    // shifted tone windows can share a single set of response samples.
    constexpr double grid_step=fsk_bucket_bin_hz/128;
    const auto available_extent=std::min(128.,low*.75);
    if(!(available_extent>=4))return reject("Fast FSK has insufficient image-free frequency coverage for the diffuse certificate");
    const auto steps=static_cast<std::size_t>(std::floor(available_extent/grid_step));
    const auto extent=steps*grid_step;
    if(!(extent>=4))return reject("Fast FSK has insufficient image-free frequency coverage for the diffuse certificate");
    const auto image_inner=image_kernel_bound(2*low-extent,2*high+extent,r.core_count,p.sample_rate);
    const auto e=response.gram.norm_upper*bins*image_inner;
    if(!(e<.5))return reject("Fast FSK diffuse image envelope is insufficiently conditioned");
    const auto wrong_image=response.gram.norm_upper*bins*image_inner*image_inner;
    std::vector<double> correct(steps+1),competing(steps+1),coordinates(steps+1);
    const auto spacing_bins=static_cast<std::size_t>(p.fsk_spacing_hz/grid_step);
    const auto tone_offset_bins=(p.fsk_tones-1)*spacing_bins;
    std::vector<double> sampled_response(steps+1+2*tone_offset_bins);
    for(std::size_t index=0;index<sampled_response.size();++index)
        sampled_response[index]=response((static_cast<double>(index)-tone_offset_bins)*grid_step);
    for(std::size_t index=0;index<=steps;++index) {
        const auto frequency=index*grid_step;
        coordinates[index]=frequency*frequency;
        const auto own=sampled_response[index+tone_offset_bins];
        // Every pair of tone hypotheses is compared individually by the
        // receiver. Bound the strongest wrong projection, including either
        // sign of the spacing, across every allowed spectral line.
        double wrong=0;
        for(unsigned separation=1;separation<p.fsk_tones;++separation) {
            const auto shift=separation*spacing_bins;
            wrong=std::max({wrong,sampled_response[index+tone_offset_bins-shift],
                sampled_response[index+tone_offset_bins+shift]});
        }
        correct[index]=std::max(0.,own-response.error)/(1+e);
        competing[index]=(wrong+response.error+wrong_image)/(1-e);
    }
    const auto tmax=(r.core_count-1)*.5/p.sample_rate;
    const auto curvature=16*std::numbers::pi*std::numbers::pi*tmax*tmax;
    const auto sigma=r.doppler_hz*.5+r.residual_frequency_hz;
    const auto second_moment=sigma*sigma;
    double correct_bound=0,competing_bound=result.bank_operator_upper;
    // Every searched dual remains an outward bound on every allowed PSD.
    for(unsigned exponent=0;exponent<=104;++exponent) {
        const auto lambda=std::exp2(-22.+exponent*.25);
        auto lower=lambda*extent*extent;
        auto upper=result.bank_operator_upper-lambda*extent*extent;
        for(std::size_t index=0;index<=steps;++index) {
            lower=std::min(lower,correct[index]+lambda*coordinates[index]);
            upper=std::max(upper,competing[index]-lambda*coordinates[index]);
        }
        const auto lower_error=(curvature/(1+e)+2*lambda)*grid_step*grid_step/8;
        const auto upper_error=(curvature*complex_operator/(1-e)+2*lambda)*grid_step*grid_step/8;
        correct_bound=std::max(correct_bound,lower-lambda*second_moment-lower_error-1.e-8);
        competing_bound=std::min(competing_bound,upper+lambda*second_moment+upper_error+1.e-8);
    }
    result.correct=std::clamp(correct_bound,0.,1.);
    result.competing=std::max(0.,competing_bound);
    if(!energy_separated(p,result.correct,result.competing))
        return reject("Fast FSK diffuse spread exceeds the certified finite-window energy margin");
    result.admitted=true;return result;
}
IdealCertificate ideal_certificate(const Profile& p,const FskCompatibility& r,double low,double high) {
    // Device floors with the SAME exact core reuse the expensive finite-grid
    // moment proof. Phase/filter coupling remains specific to the selected
    // independent TX/RX route sets and is deliberately outside this cache.
    const IdealGeometry key{p.channel,p.sample_rate,p.fsk_tones,r.bins_per_tone,r.full_count,r.core_count,
        p.fsk_spacing_hz,low,high,r.doppler_hz*.5+r.residual_frequency_hz};
    struct Entry {IdealGeometry geometry;IdealCertificate certificate;};
    static std::mutex mutex;
    static std::vector<Entry> cache;
    {
        std::lock_guard lock(mutex);
        for(const auto& entry:cache)if(entry.geometry==key)return entry.certificate;
    }
    auto result=calculate_ideal(p,r,low,high);
    std::lock_guard lock(mutex);
    if(cache.size()==128)cache.erase(cache.begin());
    cache.push_back({key,result});return result;
}
double input_covariance_eigenvalue_bound(const Profile& p,const FskCompatibility& r,double low,double high) {
    // A proper spectral line has real covariance eigenvalues
    // (1 +/- |mean exp(i*4*pi*f*t)|)/2 after normalization by N/2.
    // Markov covers EVERY PSD outside the inner interval; no PSD is sampled.
    const auto extent=std::min({128.,low*.25,(p.sample_rate*.5-high)*.25});
    if(!(extent>0)||!r.core_count)return 1;
    const auto image_kernel=image_kernel_bound(2*(low-extent),2*(high+extent),r.core_count,p.sample_rate);
    if(!std::isfinite(image_kernel))return 1;
    const long double sigma=static_cast<long double>(r.doppler_hz)*.5L+r.residual_frequency_hz;
    const auto tail=std::min(1.L,sigma*sigma/(static_cast<long double>(extent)*extent)+1.e-12L);
    // The telescoping image identity also permits bounded increment error:
    // |mean z| <= (2/N + 2*sin(min(Delta,pi)/2))/(2*min|sin(gamma0/2)|).
    // sin(x)<=x avoids a new numerical sine bound here. This image extension
    // does NOT establish a new variable-clock trace/retention certificate.
    const long double clock=static_cast<long double>(r.clock_ppm)*1.e-6L;
    const auto increment=2*pi*(high+extent)*clock/p.sample_rate;
    const auto inverse_sine=static_cast<long double>(r.core_count)*image_kernel;
    const auto image=std::min(1.L,inverse_sine*(1.L/r.core_count+std::min(1.L,increment))+1.e-12L);
    const auto bound=std::min(1.L,.5L*(1+image+tail)+1.e-12L);
    return std::min(1.,std::nextafter(static_cast<double>(bound),std::numeric_limits<double>::infinity()));
}
double common_frequency_bound(const Profile& p,const ChannelAssumptions& a) {
    const auto shift_ppm=a.shared_reference?a.baseband_ppm:a.shift_ppm;
    return (p.carrier_hz*a.baseband_ppm+a.shift_hz*shift_ppm)*a.margin*1.e-6/(1-a.baseband_ppm*.5e-6);
}
FskCompatibility calculate_width(const Profile& wire,const ChannelAssumptions& a,unsigned half_width,
    double timing_base,FskReceiveGeometry geometry,ProjectionUse use) {
    auto p=wire;p.sample_rate=geometry.sample_rate;
    FskCompatibility r;
    r.channel=p.channel;r.sample_rate=p.sample_rate;r.fsk_tones=p.fsk_tones;
    r.wire_sample_rate=wire.sample_rate;r.unconverted_input=geometry.unconverted_input;
    r.fsk_spacing_hz=p.fsk_spacing_hz;r.carrier_hz=p.carrier_hz;
    r.requested_hardware_rate=p.fsk_minimum_hardware_rate;
    r.transmit_hardware_rate_floor=fsk_public_minimum_hardware_rate;
    r.timing_base_seconds=timing_base;
    r.bucket_half_width=half_width;r.bins_per_tone=2*half_width+1;r.projection_rank=2*r.bins_per_tone;
    const auto reject=[&](const char* why) {r.reason=why;return r;};
    if(p.modulation!=ModulationFamily::fsk)return reject("Fast FSK compatibility requires an FSK profile");
    if(a.selective_fast_depth>0||a.selective_slow_depth>0)
        return reject("Fast FSK selective amplitude modulation has no qualified temporal and frequency model");
    const auto clock_scale=1-a.baseband_ppm*.5e-6;
    r.clock_ppm=r.requested_clock_ppm=a.baseband_ppm*a.margin/clock_scale;
    const auto clock_fraction=r.clock_ppm*1.e-6;
    r.common_frequency_hz=common_frequency_bound(p,a);
    // Declared propagation quantities use physical seconds. The detector's
    // coordinates use nominal receiver PCM time, so bound both clock scales.
    r.delay_ms=a.delay_ms*a.margin*(1+a.baseband_ppm*.5e-6);
    r.doppler_hz=a.doppler_hz*a.margin/clock_scale;
    if(r.delay_ms>=1000.*fsk::symbol_period)
        return reject("Fast FSK symbol duration must exceed expected differential delay");
    if(p.fsk_spacing_hz<=r.doppler_hz)
        return reject("Fast FSK tone spacing must exceed expected Doppler spread");
    const auto rf_phase=a.shift_hz>0&&!a.shared_reference?a.shift_phase_rad_sqrt_s:0.;
    r.phase_variance_rate=a.margin*a.margin*(a.baseband_phase_rad_sqrt_s*a.baseband_phase_rad_sqrt_s+rf_phase*rf_phase)/clock_scale;
    if(r.clock_ppm>1000||r.common_frequency_hz>500)
        return reject("Fast FSK oscillator declaration exceeds the bounded 1000 ppm / 500 Hz search");
    r.full_count=static_cast<std::size_t>(fsk::symbol_samples_rounded(p.sample_rate));
    // Resolved short DATA tiles charge actual drift within each group. The
    // tracked-clock route keeps a nominal DATA allowance and separately
    // certifies a wider aperture for independent physical quiet scoring.
    const auto aperture_holdover=use==ProjectionUse::standard?32.:
        use==ProjectionUse::acoustic_echo_resolved_data?0.:physical_quiet_seconds;
    r.timing_error_seconds=timing_base+clock_fraction*aperture_holdover+1./p.sample_rate;
    r.clock_tracked_data=use==ProjectionUse::clock_tracked_data;
    // The simulator bypasses the adjustable source converter at zero clock
    // error and uses fractional-delay interpolation only for nonzero delay.
    const auto source_clock_conversion=clock_fraction>0;
    const auto clock_support=source_clock_conversion?
        audio::Resampler::source_support_seconds(wire.sample_rate,wire.sample_rate,true):0.;
    const auto delay_interpolation_support=r.delay_ms>0?3./wire.sample_rate:0.;
    const auto source_support=(clock_support+delay_interpolation_support)/(1-clock_fraction);
    const std::size_t bins=r.bins_per_tone;
    const auto side_extent=(bins-1)*fsk_bucket_bin_hz*.5;
    const auto half_span=(p.fsk_tones-1)*p.fsk_spacing_hz*.5;
    r.residual_frequency_hz=.125+(half_span+side_extent)*clock_fraction;
    const auto low=p.carrier_hz-half_span-side_extent-r.common_frequency_hz-r.residual_frequency_hz;
    const auto high=p.carrier_hz+half_span+side_extent+r.common_frequency_hz+r.residual_frequency_hz;
    const auto propagation_band=3*r.doppler_hz;
    const auto [band_low,band_high]=channel_band(p.channel);
    // This is an explicit engineering capture allowance, not bounded support
    // of the diffuse spectrum. Statistical leakage remains in the moment test.
    if(low-propagation_band<band_low||high+propagation_band>std::min(band_high,p.sample_rate*.45))
        return reject("Fast FSK tone buckets and oscillator/spread capture allowance exceed the channel passband");
    const auto passband_floor=std::max(fsk_public_minimum_hardware_rate,
        static_cast<std::uint32_t>(std::ceil((high+propagation_band)/.42)));
    auto floors=geometry.unconverted_input?std::vector<std::uint32_t>{geometry.sample_rate}:
        audio::detail::rate_candidates(p.sample_rate,passband_floor);
    std::erase_if(floors,[&](const auto rate) {return rate<p.fsk_minimum_hardware_rate;});
    if(floors.empty())return reject("Fast FSK has no canonical hardware format meeting the requested local rate floor");
    std::sort(floors.begin(),floors.end());
    const auto base=r;
    for(const auto floor:floors) {
        r=base;r.geometry_hardware_rate_floor=floor;
        // FSK v2 binds nominal Fs and the public TX hardware floor into peer
        // identity. Only LOCAL capture routes may be narrowed by this floor.
        if(geometry.unconverted_input) {
            double transmit_support=0;
            for(const auto hardware:audio::detail::rate_candidates(wire.sample_rate,fsk_public_minimum_hardware_rate))
                transmit_support=std::max(transmit_support,
                    audio::Resampler::source_support_seconds(wire.sample_rate,hardware,true));
            constexpr auto correction=audio::Resampler::maximum_rate_correction;
            r.native_filter_halo_samples=static_cast<std::uint64_t>(std::ceil(
                p.sample_rate*transmit_support/((1-correction)*(1-correction))));
        } else r.native_filter_halo_samples=audio::native_roundtrip_filter_halo_samples(wire.sample_rate,
            fsk_public_minimum_hardware_rate,floor);
        r.input_support_seconds=static_cast<double>(r.native_filter_halo_samples)/p.sample_rate+source_support;
        // Both the public TX ramp and a one-wire-sample boundary
        // interval are mapped through the physical clock. Charge that stretch
        // explicitly, including at integral working/wire rate ratios.
        r.transmit_ramp_support_seconds=fsk::ramp_seconds/(1-clock_fraction);
        r.transmit_boundary_samples=static_cast<std::size_t>(std::ceil(
            static_cast<long double>(p.sample_rate)/(wire.sample_rate*(1.L-clock_fraction))));
        const auto edge_guard=r.timing_error_seconds+r.transmit_ramp_support_seconds+r.input_support_seconds;
        const auto leading=static_cast<std::size_t>(std::ceil(p.sample_rate*(edge_guard+r.delay_ms*.001)))+
            r.transmit_boundary_samples;
        const auto trailing=static_cast<std::size_t>(std::ceil(p.sample_rate*edge_guard))+r.transmit_boundary_samples;
        // Relative to the earliest arrival, delayed paths extend the old
        // symbol at the start. The next symbol cannot arrive early through
        // a causal path. Clock, both converter halos and TX ramps still
        // contribute at both edges.
        r.guard_samples=leading;
        r.core_first=leading;
        if(leading+trailing>=r.full_count) {
            r.reason="Fast FSK diffuse delay and timing guards leave no observation core";continue;
        }
        r.core_count=r.full_count-leading-trailing;
        r.core_seconds=static_cast<double>(r.core_count)/p.sample_rate;
        const auto ideal=ideal_certificate(p,r,low,high);
        const auto correct_bound=ideal.correct,competing_bound=ideal.competing;
        r.bank_operator_upper=ideal.bank_operator_upper;
        r.correct_energy_before_phase=r.correct_energy_lower_before_phase=correct_bound;
        r.competing_energy_upper_before_phase=competing_bound;
        r.ideal_correct_energy_lower=correct_bound;r.ideal_competing_energy_upper=competing_bound;
        r.correct_energy_lower=r.retained_energy_lower=correct_bound;r.competing_energy_upper=competing_bound;
        const bool quiet_only=use==ProjectionUse::quiet;
        const bool resolved_data=use==ProjectionUse::acoustic_echo_resolved_data;
        // A quiet bank rejects presence in any applicable projection. Its
        // retention proof needs the wanted-energy bound independently of
        // how much of that energy also appears in competing buckets.
        // For resolved DATA this is an initial mean-energy geometry screen.
        // The receiver also requires local noise-resolved signs on every tile.
        const auto admits_energy=[&](double correct,double competing) {
            if(quiet_only)return correct>=minimum_wanted_energy;
            if(resolved_data)return correct>=minimum_wanted_energy&&correct-competing>=.18;
            return energy_separated(p,correct,competing);
        };
        if(!ideal.admitted&&!admits_energy(correct_bound,competing_bound)) {
            r.reason=ideal.reason;continue;
        }
        const auto input=input_envelope(wire,floor,geometry.unconverted_input,source_clock_conversion);
        if(!input.bounded) {r.reason="Fast FSK canonical input-filter response certificate is unavailable";continue;}
        r.minimum_hardware_rate=floor;
        // A single orthogonal projection is a contraction in the norm used
        // by the normalized energy bounds. The whole bank need not be.
        constexpr double competing_operator=1.;
        const auto scale_support=1./((1-audio::Resampler::maximum_rate_correction)*
            (1-audio::Resampler::maximum_rate_correction));
        r.input_filter_post_support_seconds=input.post_support*scale_support;
        r.input_filter_gain_upper=input.post_gain;
        r.input_filter_lipschitz_per_hz=input.post_lipschitz;
        r.input_filter_error_upper=input.post_error;
        r.input_filter_absolute_lag_moment_seconds=input.post_lag_moment*scale_support;
        r.stationary_filter_perturbation_rms=input.post_gain*input.source_error+input.post_error+
            input.post_lipschitz*r.doppler_hz*.5;
        r.stationary_correct_energy_lower_before_phase=std::max(0.,std::pow(std::max(0.,
            std::sqrt(correct_bound)-r.stationary_filter_perturbation_rms),2)-1.e-12);
        r.stationary_competing_energy_upper_before_phase=std::pow(std::sqrt(competing_bound)+
            std::sqrt(competing_operator)*r.stationary_filter_perturbation_rms,2)+1.e-12;
        // A bounded source-clock path is not necessarily affine. Anchor its
        // irrelevant common phase at the core midpoint. The complement bound
        // uses warped-input trace exactly one, avoiding a needless Kpost gain
        // on the whole-core comparison. Only an RX filter after the physical
        // map needs the separate lag commutator; raw capture has no such FIR.
        if(clock_fraction>0) {
            const long double hz=(static_cast<long double>(high)+r.doppler_hz*.5L+
                r.residual_frequency_hz)*clock_fraction;
            r.clock_warp_hz=std::nextafter(static_cast<double>(hz*(1+1.e-12L)),
                std::numeric_limits<double>::infinity());
            const long double count=r.core_count,fs=p.sample_rate;
            const auto mean_square=(count*count-1)/(12*fs*fs);
            r.clock_core_perturbation_rms=std::nextafter(static_cast<double>(
                2*pi*r.clock_warp_hz*std::sqrt(mean_square)*(1+1.e-12L)),
                std::numeric_limits<double>::infinity());
            if(!geometry.unconverted_input)
                r.clock_lag_perturbation_rms=std::nextafter(static_cast<double>(
                    2*pi*r.clock_warp_hz*r.input_filter_absolute_lag_moment_seconds*(1+1.e-12L)),
                    std::numeric_limits<double>::infinity());
        }
        r.gaussian_filter_perturbation_rms=r.stationary_filter_perturbation_rms+r.clock_lag_perturbation_rms;
        if(r.clock_lag_perturbation_rms>0)r.gaussian_filter_perturbation_rms=std::nextafter(
            r.gaussian_filter_perturbation_rms*(1+1.e-12),std::numeric_limits<double>::infinity());
        r.warped_correct_energy_lower=correct_bound;
        r.warped_competing_energy_upper=competing_bound;
        if(r.clock_core_perturbation_rms>0) {
            r.warped_correct_energy_lower=std::max(0.,1-std::pow(std::sqrt(std::max(0.,1-correct_bound))+
                r.clock_core_perturbation_rms,2)-1.e-12);
            r.warped_competing_energy_upper=std::pow(std::sqrt(competing_bound)+
                std::sqrt(competing_operator)*r.clock_core_perturbation_rms,2)+1.e-12;
        }
        r.gaussian_input_covariance_eigenvalue_upper=input_covariance_eigenvalue_bound(p,r,low,high);
        const auto covariance_root=std::sqrt(static_cast<long double>(r.gaussian_input_covariance_eigenvalue_upper))+
            r.gaussian_filter_perturbation_rms;
        const auto covariance_bound=covariance_root*covariance_root;
        r.gaussian_reference_covariance_eigenvalue_upper=std::nextafter(static_cast<double>(
            covariance_bound+std::max(1.L,covariance_bound)*1.e-12L),std::numeric_limits<double>::infinity());
        r.rounding_perturbation_rms=input.rounding_rms;
        r.input_perturbation_rms=r.clock_core_perturbation_rms+r.gaussian_filter_perturbation_rms+r.rounding_perturbation_rms;
        // Keep deterministic linear filtering in the proper Gaussian
        // reference. Signal-dependent float rounding remains a perturbation.
        r.correct_energy_before_phase=r.correct_energy_lower_before_phase=std::max(0.,
            std::pow(std::max(0.,std::sqrt(r.warped_correct_energy_lower)-r.gaussian_filter_perturbation_rms),2)-1.e-12);
        r.competing_energy_upper_before_phase=std::pow(std::sqrt(r.warped_competing_energy_upper)+
            std::sqrt(competing_operator)*r.gaussian_filter_perturbation_rms,2)+1.e-12;
        // Commute the output phase through the post-converter kernel. The
        // common phase across the core is not amplified by the full L1 gain;
        // only phase increments over individual tap lags pay that gain.
        const auto actual_gaussian_rms=1+r.gaussian_filter_perturbation_rms;
        const auto phase_rms=actual_gaussian_rms*std::sqrt(r.phase_variance_rate*r.core_seconds*scale_support/4)+
            (1+input.source_error)*std::sqrt(r.phase_variance_rate*input.post_gain*
                r.input_filter_absolute_lag_moment_seconds);
        const auto phase_error=phase_rms*phase_rms;
        r.phase_error_energy=r.phase_perturbation_energy_upper=phase_error;
        const auto perturbation=r.rounding_perturbation_rms+phase_rms;
        r.total_perturbation_energy_upper=perturbation*perturbation;
        r.correct_energy_lower=r.retained_energy_lower=std::max(0.,
            std::pow(std::max(0.,std::sqrt(r.correct_energy_lower_before_phase)-perturbation),2)-1.e-12);
        r.competing_energy_upper=std::pow(std::sqrt(r.competing_energy_upper_before_phase)+
            std::sqrt(competing_operator)*perturbation,2)+1.e-12;
        if(admits_energy(r.correct_energy_lower,r.competing_energy_upper)) {
            r.admitted=true;
            r.reason=quiet_only?"Fast FSK quiet projection retains the wanted energy with native input margins":
                resolved_data?"Fast FSK acoustic projection supports locally resolved DATA decisions":
                "Fast FSK finite-window diffuse energy and native input margins admitted";
            return r;
        }
        r.reason="Fast FSK native input-filter coupling exceeds the certified energy margin";
    }
    return r;
}
FskCompatibility calculate(const Profile& p,const ChannelAssumptions& a,double timing_base,
        FskReceiveGeometry geometry,ProjectionUse use) {
    const auto maximum=maximum_bucket_half_width(p);
    FskCompatibility receipt;
    for(unsigned width=0;width<=maximum;++width) {
        receipt=calculate_width(p,a,width,timing_base,geometry,use);
        if(receipt.admitted)return receipt;
    }
    return receipt;
}
} // namespace
FskCompatibility fsk_compatibility(const Profile& p,const ChannelAssumptions& a) {
    return fsk_compatibility(p,a,FskReceiveGeometry{});
}
FskCompatibility fsk_compatibility(const Profile& p,const ChannelAssumptions& a,double timing_base) {
    return fsk_compatibility(p,a,FskReceiveGeometry{},timing_base);
}
namespace {
FskCompatibility cached_compatibility(const Profile& p,const ChannelAssumptions& a,
        FskReceiveGeometry geometry,double timing_base,ProjectionUse use) {
    validate(p);validate(a);
    if(!std::isfinite(timing_base)||timing_base<0||timing_base>=fsk::symbol_period*.5)
        throw Error("Fast FSK timing reserve must be finite, nonnegative and shorter than half a symbol");
    if(geometry.unconverted_input) {
        if(geometry.sample_rate<44100||geometry.sample_rate>192000)
            throw Error("Fast FSK raw input requires an actual sample rate between44100 and192000 Hz");
        if(geometry.sample_rate<p.fsk_minimum_hardware_rate)
            throw Error("Fast FSK raw input rate is below the requested local hardware minimum");
    } else {
        if(geometry.sample_rate&&geometry.sample_rate!=p.sample_rate)
            throw Error("Fast FSK converted input must use the configured logical sample rate");
        geometry.sample_rate=p.sample_rate;
    }
    // The relative float-output budget is conditioned on normal-range signal
    // RMS. Reject a locally configured source that cannot meet even that
    // extremely small lower bound before consulting the scale-free cache.
    if(p.modulation==ModulationFamily::fsk&&p.amplitude<64*std::numeric_limits<float>::min()) {
        FskCompatibility receipt;receipt.channel=p.channel;receipt.sample_rate=geometry.sample_rate;
        receipt.wire_sample_rate=p.sample_rate;receipt.unconverted_input=geometry.unconverted_input;
        receipt.fsk_tones=p.fsk_tones;receipt.fsk_spacing_hz=p.fsk_spacing_hz;receipt.carrier_hz=p.carrier_hz;
        receipt.requested_hardware_rate=p.fsk_minimum_hardware_rate;
        receipt.timing_base_seconds=timing_base;
        receipt.reason="Fast FSK output amplitude is below the qualified normal PCM range";
        return receipt;
    }
    static std::mutex mutex;
    static std::vector<CacheEntry> cache;
    {
        std::lock_guard lock(mutex);
        for(const auto& item:cache)if(same_geometry(item.profile,p)&&item.assumptions==a&&
            item.geometry==geometry&&item.timing_base==timing_base&&item.use==use)return item.receipt;
    }
    auto receipt=calculate(p,a,timing_base,geometry,use);
    std::lock_guard lock(mutex);
    if(cache.size()==32)cache.erase(cache.begin());
    cache.push_back({p,a,geometry,timing_base,use,receipt});return receipt;
}
} // namespace
FskCompatibility fsk_compatibility(const Profile& p,const ChannelAssumptions& a,FskReceiveGeometry geometry) {
    if(p.modulation!=ModulationFamily::fsk)return fsk_compatibility(p,a,geometry,fsk::symbol_period/256);
    const std::span<const double> candidates=p.fsk_tones==4?
        std::span<const double>(fsk_four_tone_timing_base_candidates):
        std::span<const double>(fsk_timing_base_candidates);
    FskCompatibility receipt;
    for(const auto reserve:candidates) {
        receipt=cached_compatibility(p,a,geometry,reserve,ProjectionUse::standard);
        if(receipt.admitted)return receipt;
    }
    // Before a symbol is sized, a smaller aperture cannot help. A zero
    // clock bound also leaves both sets of DATA apertures identical.
    if(receipt.clock_ppm>0.&&receipt.full_count) {
        for(const auto reserve:candidates) {
            auto tracked=cached_compatibility(p,a,geometry,reserve,ProjectionUse::clock_tracked_data);
            if(tracked.admitted&&fsk_operational_work(p,tracked).admitted&&
               fsk_clock_holdover_quiet(p,a,tracked))return tracked;
        }
    }
    return receipt;
}
FskCompatibility fsk_compatibility(const Profile& p,const ChannelAssumptions& a,
        FskReceiveGeometry geometry,double timing_base) {
    return cached_compatibility(p,a,geometry,timing_base,ProjectionUse::standard);
}
std::optional<FskCompatibility> fsk_clock_holdover_quiet(const Profile& p,
        const ChannelAssumptions& a,const FskCompatibility& data) {
    if(!data.admitted||!data.clock_tracked_data)return {};
    // Cover the last OFF fit to the end of DATA, one group for the forward
    // support guard and its alignment, and rounding to two-group stationary
    // noise decisions. cached_compatibility adds six scored seconds of drift.
    constexpr double group_seconds=fsk::maximum_group_symbols*fsk::symbol_period;
    const auto reserve=data.timing_error_seconds+4*group_seconds*data.clock_ppm*1.e-6;
    if(reserve>=fsk::symbol_period*.5)return {};
    auto quiet=cached_compatibility(p,a,{data.sample_rate,data.unconverted_input},reserve,ProjectionUse::quiet);
    const auto off_power_count=quiet.full_count/4;
    if(!quiet.admitted||quiet.bins_per_tone!=data.bins_per_tone||
       quiet.core_first<off_power_count||quiet.core_first+off_power_count>quiet.full_count||
       !fsk_operational_work(p,quiet).admitted)return {};
    return quiet;
}
std::uint32_t fsk_minimum_hardware_rate(const Profile& p,const ChannelAssumptions& a) {
    const auto receipt=fsk_compatibility(p,a);
    if(!receipt.admitted)throw Error(receipt.reason);
    return receipt.minimum_hardware_rate;
}
FskCompatibility fsk_waveform_reference(const Profile& wire,const ChannelAssumptions& assumptions) {
    validate(wire);
    auto reference=wire;
    reference.fsk_minimum_hardware_rate=0;
    return fsk_compatibility(reference,assumptions,FskReceiveGeometry{wire.sample_rate,true});
}
std::uint64_t fsk_initial_reference_work_units(std::uint64_t raw,std::uint32_t fs,unsigned tones) {
    if(fs<44100||fs>192000)
        throw Error("Fast FSK synchronous work requires a supported actual sample rate");
    constexpr auto shared_queries=fsk::Schedule::preamble_symbols()+fsk::sync_on_symbols;
    constexpr auto reference_queries=shared_queries+fsk::leading_off_symbols;
    const auto query_weight=fs*(shared_queries+fsk::initial_sync_off_reference_count(tones));
    if(raw>std::numeric_limits<std::uint64_t>::max()/query_weight)
        throw Error("Fast FSK synchronous work exceeds its bounded integer range");
    const auto weighted=raw*query_weight;
    constexpr auto reference_weight=reference_queries*fsk_initial_work_reference_rate;
    return weighted/reference_weight+(weighted%reference_weight!=0);
}
void validate_fsk_initial_work(std::uint64_t raw,std::uint32_t fs,unsigned tones) {
    if(fsk_initial_reference_work_units(raw,fs,tones)>fsk_initial_work_limit)
        throw Error("Fast FSK acquisition exceeds the supported synchronous work limit; choose fewer tones or a different modem");
}
namespace {
FskOperationalWork work_bound(std::uint32_t fs,unsigned tones,unsigned bins,double extent) {
    FskOperationalWork result;
    const auto count=static_cast<std::size_t>(fsk::symbol_samples_rounded(fs));
    result.transform_size=std::bit_ceil(2*count);
    result.fft_bin_hz=static_cast<double>(fs)/result.transform_size;
    // A one-symbol neighborhood contains at most 17 coarse starts.
    // Each has 17 fine points and up to two observability-clipped endpoints.
    // With an integer fine step, the union lies on one 145-point lattice
    // plus two clipped endpoints. Rounding can split noninteger steps.
    result.timing_hypotheses_upper=fs%fsk::fine_timing_steps_per_second==0?147:323;
    if(extent==0)result.frequency_hypotheses_upper=1;
    else {
        const auto quarter_grid=2*static_cast<std::uint64_t>(std::floor(4*extent))+1;
        const auto coarse=static_cast<std::uint64_t>(std::ceil(2*extent/result.fft_bin_hz))+1;
        result.frequency_hypotheses_upper=quarter_grid+2*coarse;
    }
    const auto multiply=[](std::uint64_t a,std::uint64_t b) {
        if(b&&a>std::numeric_limits<std::uint64_t>::max()/b)
            throw Error("Fast FSK synchronous work estimate exceeds its bounded integer range");
        return a*b;
    };
    result.fine_pairs_upper=multiply(result.timing_hypotheses_upper,result.frequency_hypotheses_upper);
    result.tone_bin_pair_evaluations_upper=multiply(multiply(tones,bins),result.fine_pairs_upper);
    result.reference_work_units_upper=fsk_initial_reference_work_units(result.tone_bin_pair_evaluations_upper,fs,tones);
    result.admitted=result.reference_work_units_upper<=fsk_initial_work_limit;
    result.reason=result.admitted?"Fast FSK acquisition is within the supported synchronous work limit":
        "Fast FSK acquisition exceeds the supported synchronous work limit; choose fewer tones or a different modem";
    return result;
}
FskOperationalWork operational_work(const Profile& wire,const FskCompatibility& receipt,bool require_quiet_holdover) {
    validate(wire);
    const auto fs=receipt.sample_rate;
    const auto count=static_cast<std::size_t>(fsk::symbol_samples_rounded(fs));
    if(wire.modulation!=ModulationFamily::fsk||!receipt.admitted||fs<44100||fs>192000||
       receipt.wire_sample_rate!=wire.sample_rate||receipt.channel!=wire.channel||
       receipt.fsk_tones!=wire.fsk_tones||receipt.fsk_spacing_hz!=wire.fsk_spacing_hz||
       receipt.carrier_hz!=wire.carrier_hz||receipt.full_count!=count||
       receipt.bucket_half_width>maximum_bucket_half_width(wire)||
       receipt.bins_per_tone!=2*receipt.bucket_half_width+1||
       !std::isfinite(receipt.common_frequency_hz)||receipt.common_frequency_hz<0||
       receipt.common_frequency_hz>500) {
        FskOperationalWork result;
        result.reason="Fast FSK synchronous admission requires a matching physical compatibility receipt";
        return result;
    }
    auto result=work_bound(fs,wire.fsk_tones,receipt.bins_per_tone,receipt.common_frequency_hz);
    // The OFF measurement cannot see a suppressed earliest path or resolve
    // the boundary inside its converter support. Reserve half the ambiguity
    // span of the paths, both converter edges, and the quiet clock holdover.
    const auto timing_holdover=receipt.delay_ms*.0005+receipt.input_support_seconds+
        physical_quiet_seconds*receipt.clock_ppm*1.e-6;
    if(result.admitted&&require_quiet_holdover&&receipt.timing_error_seconds<=timing_holdover) {
        result.admitted=false;
        result.reason="Fast FSK timing reserve cannot cover path delay, converter support and clock holdover through physical quiet";
    }
    return result;
}
constexpr double acoustic_resolved_echo_delay_ms=16.;
std::optional<FskCompatibility> acoustic_echo_geometry(const Profile& wire,
        const ChannelAssumptions& assumptions,const FskCompatibility& nominal,
        double delay_ms,std::span<const double> reserves,ProjectionUse use) {
    if(wire.modulation!=ModulationFamily::fsk||
       (wire.channel!=Channel::acoustic&&wire.channel!=Channel::acoustic_short)||
       requires_extended_training(assumptions)||!nominal.admitted)return {};
    validate(assumptions);
    const FskReceiveGeometry geometry{nominal.sample_rate,nominal.unconverted_input};
    if(geometry.unconverted_input&&geometry.sample_rate<wire.fsk_minimum_hardware_rate)return {};

    auto recovery=assumptions;
    recovery.delay_ms=delay_ms/assumptions.margin;
    for(const auto reserve:reserves) {
        auto receipt=cached_compatibility(wire,recovery,geometry,reserve,use);
        if(!receipt.admitted||receipt.bins_per_tone!=nominal.bins_per_tone)continue;
        // Recovery has to establish timing from the actual receive samples
        // before DATA or quiet can use this narrower window. Only the normal
        // one-shot admission promises prospective full-quiet holdover.
        if(operational_work(wire,receipt,false).admitted)return receipt;
    }
    return {};
}
} // namespace
std::optional<FskCompatibility> fsk_acoustic_echo_recovery(const Profile& wire,
        const ChannelAssumptions& assumptions,const FskCompatibility& nominal) {
    // Retain the original pairwise margin with the nominal frequency bank.
    constexpr std::array reserves{.004,.0035,.003,.0025,.002,.00175,.0015,.00125,.001,.00075,.0005,.000125};
    return acoustic_echo_geometry(wire,assumptions,nominal,5.,reserves,ProjectionUse::standard);
}
std::optional<FskCompatibility> fsk_acoustic_echo_tiled_data(const Profile& wire,
        const ChannelAssumptions& assumptions,const FskCompatibility& nominal) {
    constexpr std::array reserves{.0025,.002,.00175,.0015,.0014,.00125,.001,.00075,.0005,.000125};
    return acoustic_echo_geometry(wire,assumptions,nominal,10.,reserves,ProjectionUse::acoustic_echo_data);
}
std::optional<FskCompatibility> fsk_acoustic_echo_wide_quiet(const Profile& wire,
        const ChannelAssumptions& assumptions,const FskCompatibility& nominal) {
    constexpr std::array reserves{.0044};
    return acoustic_echo_geometry(wire,assumptions,nominal,10.,reserves,ProjectionUse::quiet);
}
std::optional<FskCompatibility> fsk_acoustic_echo_resolved_data(const Profile& wire,
        const ChannelAssumptions& assumptions,const FskCompatibility& nominal) {
    if(wire.fsk_tones!=4)return {};
    constexpr std::array radii{.0009,.00085,.0008,.0007,.00065};
    return acoustic_echo_geometry(wire,assumptions,nominal,acoustic_resolved_echo_delay_ms,
        radii,ProjectionUse::acoustic_echo_resolved_data);
}
std::optional<FskCompatibility> fsk_acoustic_echo_resolved_quiet(const Profile& wire,
        const ChannelAssumptions& assumptions,const FskCompatibility& nominal) {
    if(wire.fsk_tones!=4)return {};
    constexpr std::array reserves{.0034};
    return acoustic_echo_geometry(wire,assumptions,nominal,acoustic_resolved_echo_delay_ms,
        reserves,ProjectionUse::quiet);
}
void validate_fsk_minimum_reference_work(const Profile& wire,const ChannelAssumptions& assumptions) {
    // A one-bin bucket is the cheapest possible width. A failure here
    // cannot be rescued by any physical certificate for the wire geometry.
    const auto extent=common_frequency_bound(wire,assumptions);
    if(wire.sample_rate<44100||wire.sample_rate>192000||!std::isfinite(extent)||extent<0.||extent>500.)return;
    const auto result=work_bound(wire.sample_rate,wire.fsk_tones,1,extent);
    if(!result.admitted)throw Error(result.reason);
}
FskOperationalWork fsk_operational_work(const Profile& wire,const FskCompatibility& receipt) {
    return operational_work(wire,receipt,true);
}
void validate_fsk_operational_work(const Profile& wire,const FskCompatibility& receipt) {
    const auto result=fsk_operational_work(wire,receipt);
    if(!result.admitted)throw Error(result.reason);
}
double fsk_supported_cn0_floor_db_hz() noexcept {
    // The complete reference needs timing lock as well as tone decisions.
    // Keep a margin over the lower-SNR timing checks with both catalog modes.
    return 40.5;
}
void validate_fsk_supported_cn0(double cn0) {
    if(!std::isfinite(cn0))throw Error("Fast FSK supported-service admission requires a finite configured C/N0");
    const auto floor=fsk_supported_cn0_floor_db_hz();
    // The same point can be reconstructed by several dB additions and
    // subtractions. Close their FP64 rounding discrepancy(about2e-13dB here),
    // not a physical signal-margin concession or another supported SNR class.
    const auto reconstruction=16*std::numeric_limits<double>::epsilon()*std::max({1.,std::abs(cn0),std::abs(floor)});
    if(cn0<floor&&floor-cn0>reconstruction)
        throw Error("Fast FSK signal level is below the supported service C/N0 floor (40.5 dB-Hz for timing)");
}
void validate_fsk_supported_expected_snr(double expected,double bandwidth) {
    if(!std::isfinite(expected)||!std::isfinite(bandwidth)||!(bandwidth>0))
        throw Error("Fast FSK supported-service admission requires finite Expected SNR and positive reference bandwidth");
    validate_fsk_supported_cn0(expected+10.*std::log10(bandwidth));
}
std::complex<double> fsk_bounded_rotation(std::uint32_t fs,double frequency,double ticks) {
    if(fs<44100||fs>192000||!std::isfinite(frequency)||std::abs(frequency)>.45*fs||
       !std::isfinite(ticks)||std::abs(ticks)>33.*fs)
        throw Error("Fast FSK bounded timing rotation exceeds its relative-coordinate envelope");
    if(!bounded_rotation_environment())
        throw Error("Fast FSK bounded rotation requires nearest rounding, gradual underflow and full declared precision");
    // At most 5.71e6*pi over the full supported Fs/time hull. Long-double
    // reduction, the eleven-term sine polynomial and final double conversion
    // fit the shared outward 4*kernel_error component allowance.
    const auto phase=2*static_cast<long double>(frequency)/fs*static_cast<long double>(ticks);
    return {static_cast<double>(sin_pi(phase+.5L)),static_cast<double>(sin_pi(phase))};
}
double fsk_bounded_rotation_coefficient_error_upper() noexcept {return 4*kernel_error;}
double fsk_bounded_step_coefficient_error_upper() {
    if(!bounded_rotation_environment())
        throw Error("Fast FSK bounded step requires nearest rounding, gradual underflow and full declared precision");
    // ONLY the one-tick rotation: phase/pi is at most.9, and the cosine
    // argument at most1.4. Reduction leaves |z|<=pi/2. The absolute Taylor
    // term sum is below2.31; the23rd-order remainder is below2e-18.
    //320epsL covers term recurrence, additions, phase/reduction and pi;
    //4epsD covers final component conversion with outward room.
    constexpr long double bound=320.L*std::numeric_limits<long double>::epsilon()+
        4.L*std::numeric_limits<double>::epsilon()+2.e-18L;
    return std::nextafter(static_cast<double>(bound),std::numeric_limits<double>::infinity());
}
double fsk_bounded_recurrence_coefficient_error_upper(std::uint32_t fs,std::size_t steps) {
    if(fs<44100||fs>192000||steps>33ULL*fs||!bounded_rotation_environment())
        throw Error("Fast FSK recurrence exceeds its finite step/arithmetic envelope");
    if(!steps)return 0;
    const auto upward=[](long double x) {return std::nextafter(x,std::numeric_limits<long double>::infinity());};
    const auto downward=[](long double x) {return std::nextafter(x,-std::numeric_limits<long double>::infinity());};
    const auto e=upward(static_cast<long double>(fsk_bounded_step_coefficient_error_upper()));
    const long double u=std::numeric_limits<double>::epsilon();
    // Four real products/two additions in ordinary complex multiplication
    // have norm error below gamma8*|z|*|step|. A component step error e
    // gives complex error<=2e. Thus growth/error per multiply is<=1+kappa.
    const auto arithmetic=upward(8*u/downward(1-8*u));
    const auto kappa=upward(upward(2*e+arithmetic)+upward(2*e*arithmetic));
    const auto accumulated=upward(static_cast<long double>(steps)*kappa);
    if(!(accumulated<.5L))throw Error("Fast FSK recurrence error bound is unbounded");
    // (1+kappa)^n<=1/(1-n*kappa). An absolute normal-minimum allowance
    // also covers underflow, independently of cancellation or exact zero.
    const auto underflow=upward(16.L*steps*std::numeric_limits<double>::min());
    const auto bound=upward(upward(accumulated+underflow)/downward(1-accumulated));
    return std::nextafter(static_cast<double>(bound),std::numeric_limits<double>::infinity());
}
double fsk_reference_signal_fraction(const FskCompatibility& receipt,double probability) {
    if(!std::isfinite(probability)||!(probability>0&&probability<1))
        throw Error("Fast FSK signal-tail probability must be finite and between zero and one");
    const auto trace=receipt.correct_energy_lower_before_phase;
    if(!receipt.admitted||!std::isfinite(trace)||!(trace>0))return 0;
    // Preserve the exact existing sufficient fraction; this is not a new
    // probability allocation or an actual stored-score distribution claim.
    const auto original=trace*probability*probability/(4*std::numbers::e);
    const auto lower_trace=std::nextafter(trace,0.);
    const auto cap=std::nextafter(receipt.gaussian_reference_covariance_eigenvalue_upper,
        std::numeric_limits<double>::infinity());
    if(!std::isfinite(cap)||cap<0||!(cap<lower_trace))return original;
    const auto first=std::max(cap,lower_trace*.5);
    const auto second=std::nextafter(lower_trace-first,0.);
    if(!(second>0))return original;
    const auto product_root=std::nextafter(std::nextafter(std::sqrt(first),0.)*
        std::nextafter(std::sqrt(second),0.),0.);
    const auto numerator=std::nextafter(std::nextafter(probability,0.)*product_root,0.);
    const auto denominator=std::nextafter(2*std::numbers::e,std::numeric_limits<double>::infinity());
    const auto candidate=std::nextafter(numerator/denominator,0.);
    return std::max(original,candidate);
}

FskProjectionBank::FskProjectionBank(const Profile& p,const FskCompatibility& receipt,double offset) {
    validate_projection_request(p,receipt,offset);
    bins_=receipt.bins_per_tone;count_=receipt.core_count;
    full_count_=receipt.full_count;core_first_=receipt.core_first;sample_rate_=p.sample_rate;
    buckets_.resize(p.fsk_tones);
    for(std::size_t tone=0;tone<buckets_.size();++tone) {
        auto& bucket=buckets_[tone];bucket.frequencies.resize(bins_);
        for(std::size_t side=0;side<bins_;++side)
            bucket.frequencies[side]=p.carrier_hz+offset+
                (static_cast<double>(tone)-(p.fsk_tones-1)*.5)*p.fsk_spacing_hz+
                (static_cast<double>(side)-(bins_-1)*.5)*fsk_bucket_bin_hz;
        Matrix cosine(bins_*bins_),sine(bins_*bins_);
        for(std::size_t i=0;i<bins_;++i)for(std::size_t j=0;j<bins_;++j) {
            const auto difference=dirichlet(count_,p.sample_rate,bucket.frequencies[i]-bucket.frequencies[j]);
            const auto image=dirichlet(count_,p.sample_rate,bucket.frequencies[i]+bucket.frequencies[j]);
            cosine[i*bins_+j]=difference+image;sine[i*bins_+j]=difference-image;
        }
        auto ci=inverse(cosine,bins_,2*kernel_error),si=inverse(sine,bins_,2*kernel_error);
        if(!ci.valid||!si.valid)throw Error("Fast FSK projection bank Gram solve is insufficiently conditioned");
        bucket.cosine_inverse=std::move(ci.values);bucket.sine_inverse=std::move(si.values);
    }
}
std::span<const double> FskProjectionBank::frequencies_hz(std::size_t tone) const {
    if(tone>=buckets_.size())throw Error("Fast FSK projection tone is outside the bank");
    return buckets_[tone].frequencies;
}
double FskProjectionBank::score(std::size_t tone,std::span<const double> cosine,std::span<const double> sine) const {
    if(tone>=buckets_.size()||cosine.size()!=bins_||sine.size()!=bins_)
        throw Error("Fast FSK projection correlations do not match the fixed bank");
    for(const auto value:cosine)if(!std::isfinite(value))throw Error("Non-finite Fast FSK cosine correlation");
    for(const auto value:sine)if(!std::isfinite(value))throw Error("Non-finite Fast FSK sine correlation");
    const auto& bucket=buckets_[tone];
    return std::max(0.,2./count_*(quadratic(bucket.cosine_inverse,cosine)+quadratic(bucket.sine_inverse,sine)));
}
double FskProjectionBank::score(std::size_t tone,std::span<const std::complex<double>> values) const {
    if(values.size()!=bins_)throw Error("Fast FSK complex correlations do not match the fixed bank");
    std::array<double,9> cosine{},sine{};
    for(std::size_t i=0;i<bins_;++i) {cosine[i]=values[i].real();sine[i]=values[i].imag();}
    return score(tone,std::span(cosine).first(bins_),std::span(sine).first(bins_));
}
std::optional<double> FskProjectionBank::score_tone(std::span<const float> window,std::size_t tone,
                                                   std::stop_token stop) const {
    if(window.size()!=full_count_||tone>=buckets_.size())
        throw Error("Fast FSK projection window does not match the fixed public geometry");
    for(const auto value:window)if(!std::isfinite(value))throw Error("Non-finite Fast FSK input sample");
    std::array<double,9> cosine{},sine{};
    const auto core=window.subspan(core_first_,count_);
    for(std::size_t side=0;side<bins_;++side) {
        BasisOscillator oscillator(count_,sample_rate_,buckets_[tone].frequencies[side]);
        long double real=0,imaginary=0;
        for(std::size_t i=0;i<count_;++i) {
            if(i%256==0&&stop.stop_requested())return {};
            const auto rotation=oscillator.next(i);
            const auto value=core[i];
            if(!std::isfinite(value))throw Error("Non-finite Fast FSK input sample");
            real+=value*rotation.real();imaginary+=value*rotation.imag();
        }
        cosine[side]=static_cast<double>(real);sine[side]=static_cast<double>(imaginary);
    }
    return score(tone,std::span(cosine).first(bins_),std::span(sine).first(bins_));
}
std::optional<std::vector<double>> FskProjectionBank::score(std::span<const float> window,
    std::stop_token stop,SsbWorkPool* workers) const {
    if(window.size()!=full_count_)
        throw Error("Fast FSK projection window does not match the fixed public geometry");
    if(stop.stop_requested())return {};
    std::vector<double> result(buckets_.size());
    const auto action=[&](std::size_t tone) {
        const auto value=score_tone(window,tone,stop);
        if(value)result[tone]=*value;
    };
    if(workers) {if(!workers->for_each(buckets_.size(),action,stop))return {};}
    else for(std::size_t tone=0;tone<buckets_.size();++tone) {action(tone);if(stop.stop_requested())return {};}
    return result;
}
FskQuietGram FskProjectionBank::projector_sum_gram(std::span<const unsigned> tones) const {
    if(tones.size()!=8)throw Error("Fast FSK quiet reference requires its eight public sync tone positions");
    std::vector<unsigned> counts(buckets_.size());
    for(const auto tone:tones) {
        if(tone>=buckets_.size())throw Error("Fast FSK quiet sync tone is outside its fixed bank");
        ++counts[tone];
    }
    std::vector<unsigned> unique;
    for(unsigned tone=0;tone<counts.size();++tone)if(counts[tone])unique.push_back(tone);
    const auto dimension=unique.size()*bins_;
    if(dimension>72)throw Error("Fast FSK quiet Gram exceeds its fixed public rank bound");
    // Enumerate EVERY coefficient of the actual operating recurrence, not a
    // sample of a convenient signal. This also detects a platform libm issue;
    // the Taylor reference has the same explicit bound as the finite kernels.
    double basis_error=0;
    for(const auto tone:unique)for(const auto frequency:buckets_[tone].frequencies) {
        BasisOscillator oscillator(count_,sample_rate_,frequency);
        for(std::size_t i=0;i<count_;++i) {
            const auto actual=oscillator.next(i);
            const auto phase=2*static_cast<long double>(frequency)*
                (static_cast<long double>(i)-(count_-1)*.5L)/sample_rate_;
            basis_error=std::max({basis_error,
                std::abs(actual.real()-static_cast<double>(sin_pi(phase+.5L))),
                std::abs(actual.imag()-static_cast<double>(sin_pi(phase)))});
        }
    }
    basis_error+=kernel_error;
    const auto basis_gram_error=4*basis_error+2*basis_error*basis_error;
    const auto entry_error=2*kernel_error+basis_gram_error;
    FskQuietGram result;
    std::array<double,2> column_norm_squared{};
    for(unsigned quadrature=0;quadrature<2;++quadrature) {
        auto& block=result.blocks[quadrature];block.dimension=dimension;
        block.values.resize(dimension*dimension);
        std::vector<Matrix> factors(unique.size());
        double factor_error=0;
        for(std::size_t position=0;position<unique.size();++position) {
            const auto tone=unique[position];const auto& bucket=buckets_[tone];
            const auto& stored=quadrature?bucket.sine_inverse:bucket.cosine_inverse;
            Matrix symmetric(bins_*bins_),h(bins_*bins_);
            for(std::size_t i=0;i<bins_;++i)for(std::size_t j=0;j<bins_;++j) {
                symmetric[i*bins_+j]=.5*(stored[i*bins_+j]+stored[j*bins_+i]);
                const auto difference=dirichlet(count_,sample_rate_,bucket.frequencies[i]-bucket.frequencies[j]);
                const auto image=dirichlet(count_,sample_rate_,bucket.frequencies[i]+bucket.frequencies[j]);
                h[i*bins_+j]=difference+(quadrature?-image:image);
            }
            auto& factor=factors[position];factor.resize(bins_*bins_);
            for(std::size_t i=0;i<bins_;++i)for(std::size_t j=0;j<=i;++j) {
                long double value=symmetric[i*bins_+j];
                for(std::size_t k=0;k<j;++k)value-=static_cast<long double>(factor[i*bins_+k])*factor[j*bins_+k];
                if(i==j) {
                    if(!(value>0)||!std::isfinite(value))throw Error("Fast FSK actual score inverse has no positive factor");
                    factor[i*bins_+j]=static_cast<double>(std::sqrt(value));
                } else factor[i*bins_+j]=static_cast<double>(value/factor[j*bins_+j]);
            }
            const auto inverse_norm=infinity_norm(symmetric,bins_);
            const auto h_norm=infinity_norm(h,bins_)+bins_*entry_error;
            double residual=0,factor_residual=0;
            for(std::size_t i=0;i<bins_;++i) {
                long double row=0,factor_row=0;
                for(std::size_t j=0;j<bins_;++j) {
                    long double value=i==j?1:0,factor_value=symmetric[i*bins_+j];
                    for(std::size_t k=0;k<bins_;++k) {
                        value-=static_cast<long double>(h[i*bins_+k])*symmetric[k*bins_+j];
                        factor_value-=static_cast<long double>(factor[i*bins_+k])*factor[j*bins_+k];
                    }
                    row+=std::abs(value);factor_row+=std::abs(factor_value);
                }
                residual=std::max(residual,static_cast<double>(row));
                factor_residual=std::max(factor_residual,static_cast<double>(factor_row));
            }
            const auto rounding=128*bins_*bins_*std::numeric_limits<double>::epsilon()*
                std::max(1.,inverse_norm*h_norm);
            residual+=bins_*entry_error*inverse_norm+rounding;
            result.numerator_norm_upper=std::max(result.numerator_norm_upper,1+residual);
            factor_error+=counts[tone]*h_norm*(factor_residual+rounding);
            for(std::size_t column=0;column<bins_;++column) {
                double norm=0;for(std::size_t row=0;row<bins_;++row)norm+=std::abs(factor[row*bins_+column]);
                column_norm_squared[quadrature]+=counts[tone]*norm*norm;
            }
        }
        for(std::size_t row=0;row<dimension;++row)for(std::size_t column=0;column<=row;++column) {
            const auto left=row/bins_,right=column/bins_;
            const auto lc=row%bins_,rc=column%bins_;
            const auto& left_bucket=buckets_[unique[left]];const auto& right_bucket=buckets_[unique[right]];
            long double value=0;
            for(std::size_t i=lc;i<bins_;++i)for(std::size_t j=rc;j<bins_;++j) {
                const auto difference=dirichlet(count_,sample_rate_,left_bucket.frequencies[i]-right_bucket.frequencies[j]);
                const auto image=dirichlet(count_,sample_rate_,left_bucket.frequencies[i]+right_bucket.frequencies[j]);
                value+=static_cast<long double>(factors[left][i*bins_+lc])*
                    (difference+(quadrature?-image:image))*factors[right][j*bins_+rc];
            }
            const auto weight=std::sqrt(static_cast<double>(counts[unique[left]])*counts[unique[right]]);
            block.values[row*dimension+column]=block.values[column*dimension+row]=static_cast<double>(value*weight);
        }
        const auto arithmetic=256*bins_*bins_*std::numeric_limits<double>::epsilon();
        block.operator_error_bound=(entry_error+arithmetic)*column_norm_squared[quadrature]+factor_error+1.e-12;
    }
    // Ideal centered cosine/sine cross blocks vanish exactly. The actual
    // recurrence's finite coefficient errors can couple them; charge that
    // whole off-diagonal operator to BOTH diagonal-block lower bounds.
    const auto cross_error=(basis_gram_error+256*bins_*bins_*std::numeric_limits<double>::epsilon())*
        std::sqrt(column_norm_squared[0]*column_norm_squared[1]);
    for(auto& block:result.blocks)block.operator_error_bound+=cross_error;
    // The operating ON score contains both numerical quadratures too. Their
    // small cross block can increase its norm above either diagonal maximum.
    result.numerator_norm_upper+=cross_error;
    if(!std::isfinite(result.numerator_norm_upper))throw Error("Non-finite Fast FSK quiet projector norm bound");
    return result;
}
std::size_t FskProjectionBank::workspace_bytes() const noexcept {
    std::size_t bytes=sizeof(*this)+buckets_.capacity()*sizeof(Bucket);
    for(const auto& bucket:buckets_)bytes+=(bucket.frequencies.capacity()+bucket.cosine_inverse.capacity()+
        bucket.sine_inverse.capacity())*sizeof(double);
    return bytes;
}

struct FskTimingBank::Weights {
    std::uint32_t sample_rate;
    std::size_t count;
    bool ramp_up=false,ramp_down=false;
    std::vector<double> values;
    std::vector<std::pair<std::size_t,double>> corrections;
    std::array<std::complex<double>,9> difference_moments;
    std::complex<double> moment(double frequency) const {
        std::complex<long double> result(dirichlet(count,sample_rate,frequency),0);
        for(const auto& [index,coefficient]:corrections) {
            // Setup only: certify the finite Gram independently of the raw
            // scorer's legacy std::polar recurrence. Sum frequencies may be
            // twice an audio tone; their reduced polynomial remains bounded.
            const auto phase=2*static_cast<long double>(frequency)/sample_rate*
                (static_cast<long double>(index)-(count-1)*.5L);
            const std::complex<long double> rotation{sin_pi(phase+.5L),sin_pi(phase)};
            result+=static_cast<long double>(coefficient)/count*
                rotation;
        }
        return {static_cast<double>(result.real()),static_cast<double>(result.imag())};
    }
};
std::shared_ptr<const FskTimingBank::Weights> FskTimingBank::make_weights(
    std::uint32_t fs,std::size_t count,bool up,bool down) {
    struct Entry {std::uint32_t fs;std::size_t count;bool up,down;std::weak_ptr<const Weights> weights;};
    static std::mutex mutex;
    static std::vector<Entry> cache;
    std::lock_guard lock(mutex);
    for(const auto& entry:cache)if(entry.fs==fs&&entry.count==count&&entry.up==up&&entry.down==down)
        if(auto existing=entry.weights.lock())return existing;
    auto shape=std::make_shared<Weights>();shape->sample_rate=fs;shape->count=count;
    shape->ramp_up=up;shape->ramp_down=down;
    shape->values.resize(count);
    shape->corrections.reserve(std::min<std::size_t>(count,2*static_cast<std::size_t>(std::ceil(fs*fsk::ramp_seconds))));
    const fsk::Schedule::Position position{fsk::Schedule::Kind::sync,0,0,up,down};
    for(std::size_t i=0;i<count;++i) {
        const auto weight=fsk::amplitude_envelope(position,i,count,fs);
        shape->values[i]=weight;
        if(weight!=1)shape->corrections.emplace_back(i,weight*weight-1);
    }
    for(std::size_t i=0;i<shape->difference_moments.size();++i)
        shape->difference_moments[i]=shape->moment(i*fsk_bucket_bin_hz);
    if(cache.size()==32)cache.erase(cache.begin());
    cache.push_back({fs,count,up,down,shape});return shape;
}
FskTimingBank::FskTimingBank(const Profile& p,const FskCompatibility& receipt,
    std::size_t actual_count,bool up,bool down,double offset) {
    validate_projection_request(p,receipt,offset);
    const auto floor=static_cast<std::size_t>(fsk::symbol_samples_floor(p.sample_rate));
    const auto ceil=static_cast<std::size_t>(fsk::symbol_samples_ceil(p.sample_rate));
    if(actual_count!=floor&&actual_count!=ceil)
        throw Error("Fast FSK timing window must use its actual fixed public symbol sample count");
    count_=actual_count;sample_rate_=p.sample_rate;bins_=receipt.bins_per_tone;
    weights_=make_weights(p.sample_rate,count_,up,down);
    buckets_.resize(p.fsk_tones);
    const auto dimension=2*bins_;
    for(std::size_t tone=0;tone<buckets_.size();++tone) {
        auto& bucket=buckets_[tone];bucket.frequencies.resize(bins_);
        for(std::size_t side=0;side<bins_;++side)
            bucket.frequencies[side]=p.carrier_hz+offset+
                (static_cast<double>(tone)-(p.fsk_tones-1)*.5)*p.fsk_spacing_hz+
                (static_cast<double>(side)-(bins_-1)*.5)*fsk_bucket_bin_hz;
        // Only 2*b-1 distinct sum-frequency moments are needed for a tone.
        // Difference moments are shared across every tone and CFO hypothesis.
        std::vector<std::complex<double>> sum_moments(2*bins_-1);
        for(std::size_t i=0;i<sum_moments.size();++i)
            sum_moments[i]=weights_->moment(2*bucket.frequencies.front()+i*fsk_bucket_bin_hz);
        Matrix gram(dimension*dimension);
        for(std::size_t i=0;i<bins_;++i)for(std::size_t j=0;j<bins_;++j) {
            const auto difference=i>=j?weights_->difference_moments[i-j]:
                std::conj(weights_->difference_moments[j-i]);
            const auto sum=sum_moments[i+j];
            gram[i*dimension+j]=(difference+sum).real();
            gram[(bins_+i)*dimension+bins_+j]=(difference-sum).real();
            // A single-sided ramp destroys centered even/odd symmetry.
            const auto cross=(sum-difference).imag();
            gram[i*dimension+bins_+j]=gram[(bins_+j)*dimension+i]=cross;
        }
        constexpr auto entry_error=32*kernel_error;
        auto factor=inverse(gram,dimension,entry_error);
        if(!factor.valid)throw Error("Fast FSK ramp-aware timing Gram is insufficiently conditioned");
        const auto original_norm=infinity_norm(factor.values,dimension);
        const auto symmetric_error=std::sqrt(static_cast<double>(dimension))*factor.error_upper+
            2*dimension*std::numeric_limits<double>::epsilon()*original_norm;
        for(std::size_t i=0;i<dimension;++i)for(std::size_t j=0;j<i;++j)
            factor.values[i*dimension+j]=factor.values[j*dimension+i]=
                factor.values[i*dimension+j]*.5+factor.values[j*dimension+i]*.5;
        const auto stored_norm=infinity_norm(factor.values,dimension);
        const auto gram_norm=infinity_norm(gram,dimension)+dimension*entry_error+1.e-12;
        bucket.inverse_operator_norm_upper=std::nextafter(2./count_*
            std::max(stored_norm,factor.norm_upper)*(1+64*dimension*std::numeric_limits<double>::epsilon()),
            std::numeric_limits<double>::infinity());
        bucket.gram_projector_error_upper=std::nextafter(gram_norm*symmetric_error+1.e-12,
            std::numeric_limits<double>::infinity());
        if(!std::isfinite(bucket.inverse_operator_norm_upper)||!std::isfinite(bucket.gram_projector_error_upper))
            throw Error("Unbounded Fast FSK timing Gram adapter");
        bucket.inverse=std::move(factor.values);
    }
}
std::span<const double> FskTimingBank::frequencies_hz(std::size_t tone) const {
    if(tone>=buckets_.size())throw Error("Invalid Fast FSK timing tone");
    return buckets_[tone].frequencies;
}
std::span<const double> FskTimingBank::amplitude_weights() const noexcept {
    return weights_?std::span<const double>(weights_->values):std::span<const double>{};
}
double FskTimingBank::inverse_operator_norm_upper(std::size_t tone) const {
    if(tone>=buckets_.size())throw Error("Invalid Fast FSK timing tone");
    return buckets_[tone].inverse_operator_norm_upper;
}
double FskTimingBank::gram_projector_error_upper(std::size_t tone) const {
    if(tone>=buckets_.size())throw Error("Invalid Fast FSK timing tone");
    return buckets_[tone].gram_projector_error_upper;
}
double FskTimingBank::score_correlations(std::size_t tone,std::span<const double> cosine,
    std::span<const double> sine) const {
    if(tone>=buckets_.size()||cosine.size()!=bins_||sine.size()!=bins_||std::fegetround()!=FE_TONEAREST)
        throw Error("Fast FSK timing correlations do not match their finite real Gram");
    std::array<double,18> correlations{};
    for(std::size_t i=0;i<bins_;++i) {
        if(!std::isfinite(cosine[i])||!std::isfinite(sine[i]))
            throw Error("Non-finite Fast FSK timing correlation");
        correlations[i]=cosine[i];correlations[bins_+i]=sine[i];
    }
    const auto value=2./count_*quadratic(buckets_[tone].inverse,std::span(correlations).first(2*bins_));
    if(!std::isfinite(value))throw Error("Unbounded Fast FSK timing correlation score");
    return std::max(0.,value);
}
std::optional<double> FskTimingBank::score_tone_unchecked(std::span<const float> window,
    std::size_t tone,std::stop_token stop) const {
    const auto& bucket=buckets_[tone];
    std::array<double,18> correlations{};
    for(std::size_t side=0;side<bins_;++side) {
        BasisOscillator oscillator(count_,sample_rate_,bucket.frequencies[side]);
        long double cosine=0,sine=0;
        for(std::size_t i=0;i<count_;++i) {
            if(i%256==0&&stop.stop_requested())return {};
            const auto rotation=oscillator.next(i);
            const auto value=static_cast<double>(window[i])*weights_->values[i];
            cosine+=value*rotation.real();sine+=value*rotation.imag();
        }
        correlations[side]=static_cast<double>(cosine);correlations[bins_+side]=static_cast<double>(sine);
    }
    return std::max(0.,2./count_*quadratic(bucket.inverse,std::span(correlations).first(2*bins_)));
}
std::optional<double> FskTimingBank::score_tone(std::span<const float> window,std::size_t tone,
    std::stop_token stop) const {
    if(window.size()!=count_||tone>=buckets_.size())throw Error("Fast FSK timing input does not match its public geometry");
    for(const auto value:window)if(!std::isfinite(value))throw Error("Non-finite Fast FSK timing sample");
    return score_tone_unchecked(window,tone,stop);
}
std::optional<std::vector<double>> FskTimingBank::score(std::span<const float> window,
    std::stop_token stop,SsbWorkPool* workers) const {
    if(window.size()!=count_)throw Error("Fast FSK timing input does not match its public geometry");
    for(const auto value:window)if(!std::isfinite(value))throw Error("Non-finite Fast FSK timing sample");
    if(stop.stop_requested())return {};
    std::vector<double> result(buckets_.size());
    const auto action=[&](std::size_t tone) {
        const auto value=score_tone_unchecked(window,tone,stop);if(value)result[tone]=*value;
    };
    if(workers) {if(!workers->for_each(buckets_.size(),action,stop))return {};}
    else for(std::size_t tone=0;tone<buckets_.size();++tone) {action(tone);if(stop.stop_requested())return {};}
    return result;
}
std::size_t FskTimingBank::workspace_bytes() const noexcept {
    return owned_workspace_bytes()+shared_weights_workspace_bytes()+4096;
}
std::size_t FskTimingBank::owned_workspace_bytes() const noexcept {
    auto bytes=sizeof(*this)+buckets_.capacity()*sizeof(Bucket);
    for(const auto& bucket:buckets_)bytes+=(bucket.frequencies.capacity()+bucket.inverse.capacity())*sizeof(double);
    return bytes;
}
std::size_t FskTimingBank::shared_weights_workspace_bytes() const noexcept {
    return weights_?sizeof(Weights)+weights_->values.capacity()*sizeof(double)+
        weights_->corrections.capacity()*sizeof(std::pair<std::size_t,double>)+64:0;
}
std::size_t FskTimingBank::owned_workspace_upper_bound(const Profile& p,const FskCompatibility& receipt) {
    validate_projection_request(p,receipt,0);
    const auto b=static_cast<std::size_t>(receipt.bins_per_tone),m=static_cast<std::size_t>(p.fsk_tones);
    // Constructor vectors start empty and resize once. Retain a factor-two
    // container allowance plus allocator/control records in the admission
    // bound; measured capacities remain separately reportable above.
    return sizeof(FskTimingBank)+2*m*sizeof(Bucket)+2*m*(b+4*b*b)*sizeof(double)+128*m+4096;
}
std::size_t FskTimingBank::shared_weights_upper_bound(std::uint32_t fs,std::size_t count) {
    const auto floor=static_cast<std::size_t>(fsk::symbol_samples_floor(fs)),ceil=static_cast<std::size_t>(fsk::symbol_samples_ceil(fs));
    if(fs<44100||fs>192000||(count!=floor&&count!=ceil))
        throw Error("Invalid Fast FSK public timing-weight geometry");
    const auto edges=std::min<std::size_t>(count,2*static_cast<std::size_t>(std::ceil(fs*fsk::ramp_seconds)));
    return sizeof(Weights)+2*count*sizeof(double)+2*edges*sizeof(std::pair<std::size_t,double>)+128;
}
std::size_t FskTimingBank::construction_workspace_upper_bound(const FskCompatibility& receipt) noexcept {
    const auto dimension=static_cast<std::size_t>(2*receipt.bins_per_tone);
    return dimension*dimension*(2*sizeof(double)+2*sizeof(long double))+
        dimension*sizeof(long double)+(dimension?dimension-1:0)*sizeof(std::complex<double>)+16384;
}

FskTimingProjector::FskTimingProjector(const Profile& p,const FskCompatibility& receipt,
    std::size_t actual_count,bool up,bool down,std::size_t tone,std::size_t first,
    std::size_t past,double offset,const FskTimingProjector* weights_owner) {
    validate_projection_request(p,receipt,offset);
    const auto floor=static_cast<std::size_t>(fsk::symbol_samples_floor(p.sample_rate));
    const auto ceil=static_cast<std::size_t>(fsk::symbol_samples_ceil(p.sample_rate));
    if((actual_count!=floor&&actual_count!=ceil)||first>=past||past>actual_count||tone>=p.fsk_tones)
        throw Error("Invalid Fast FSK retained public timing geometry");
    if(std::fegetround()!=FE_TONEAREST)
        throw Error("Fast FSK bounded timing projection requires round-to-nearest arithmetic");
    count_=actual_count;first_=first;past_=past;bins_=receipt.bins_per_tone;sample_rate_=p.sample_rate;
    if(weights_owner) {
        const auto& shape=weights_owner->weights_;
        if(!shape||shape->sample_rate!=p.sample_rate||shape->count!=count_||
           shape->ramp_up!=up||shape->ramp_down!=down)
            throw Error("Fast FSK timing weight owner does not match its immutable ramp geometry");
        weights_=shape;
    } else weights_=FskTimingBank::make_weights(p.sample_rate,count_,up,down);
    const auto n=past_-first_,dimension=2*bins_;
    frequencies_.resize(bins_);
    for(std::size_t side=0;side<bins_;++side)
        frequencies_[side]=p.carrier_hz+offset+
            (static_cast<double>(tone)-(p.fsk_tones-1)*.5)*p.fsk_spacing_hz+
            (static_cast<double>(side)-(bins_-1)*.5)*fsk_bucket_bin_hz;
    const auto rotation=[&](double frequency,std::size_t index) {
        const auto phase=2*static_cast<long double>(frequency)/sample_rate_*
            (static_cast<long double>(index)-(count_-1)*.5L);
        return std::complex<long double>(sin_pi(phase+.5L),sin_pi(phase));
    };
    const auto moment=[&](double frequency) {
        // The retained rectangle remains centered at the FULL symbol's
        // midpoint. A clipped or one-sided ramp has no even/odd symmetry.
        const auto phase=static_cast<long double>(frequency)/sample_rate_*
            (static_cast<long double>(first_)+past_-count_);
        std::complex<long double> value=static_cast<long double>(dirichlet(n,sample_rate_,frequency))*
            std::complex<long double>(sin_pi(phase+.5L),sin_pi(phase));
        for(const auto& [index,correction]:weights_->corrections)
            if(index>=first_&&index<past_)value+=static_cast<long double>(correction)/n*rotation(frequency,index);
        return std::complex<double>(static_cast<double>(value.real()),static_cast<double>(value.imag()));
    };
    std::array<std::complex<double>,9> differences{};
    std::array<std::complex<double>,17> sums{};
    for(std::size_t i=0;i<bins_;++i)differences[i]=moment(i*fsk_bucket_bin_hz);
    for(std::size_t i=0;i<2*bins_-1;++i)sums[i]=moment(2*frequencies_.front()+i*fsk_bucket_bin_hz);
    Matrix gram(dimension*dimension);
    for(std::size_t i=0;i<bins_;++i)for(std::size_t j=0;j<bins_;++j) {
        const auto difference=i>=j?differences[i-j]:std::conj(differences[j-i]);
        const auto sum=sums[i+j];
        gram[i*dimension+j]=(difference+sum).real();
        gram[(bins_+i)*dimension+bins_+j]=(difference-sum).real();
        gram[i*dimension+bins_+j]=gram[(bins_+j)*dimension+i]=(sum-difference).imag();
    }
    constexpr auto entry_error=32*kernel_error;
    auto factor=inverse(gram,dimension,entry_error);
    if(!factor.valid)throw Error("Fast FSK clipped public timing Gram is insufficiently conditioned");
    // Only the symmetric part contributes to the quadratic score. The
    // inverse helper's error is an infinity norm; sqrt(rank) converts its
    // possibly nonsymmetric error to a spectral bound before symmetrizing.
    const auto symmetric_inverse_error=std::sqrt(static_cast<double>(dimension))*factor.error_upper+
        2*std::numeric_limits<double>::epsilon()*infinity_norm(factor.values,dimension);
    for(std::size_t i=0;i<dimension;++i)for(std::size_t j=0;j<i;++j)
        factor.values[i*dimension+j]=factor.values[j*dimension+i]=
            factor.values[i*dimension+j]*.5+factor.values[j*dimension+i]*.5;
    const auto gram_norm=infinity_norm(gram,dimension)+dimension*entry_error;
    condition_upper_=gram_norm*factor.norm_upper;

    // Raw and productive-prefix users share the already bounded coefficient
    // recipe. There is no per-constructor N-by-bins recurrence witness scan.
    const auto coefficient_error=fsk_bounded_rotation_coefficient_error_upper();
    const auto coefficient_upper=1+coefficient_error;
    const auto basis_norm=std::sqrt(gram_norm);
    const auto basis_error=std::sqrt(2.*dimension)*coefficient_error;
    const auto stored_inverse_norm=infinity_norm(factor.values,dimension);
    inverse_operator_norm_upper_=std::nextafter(2./n*std::max(stored_inverse_norm,factor.norm_upper)*
        (1+32*std::numeric_limits<double>::epsilon()),std::numeric_limits<double>::infinity());
    projector_error_upper_=gram_norm*symmetric_inverse_error+
        stored_inverse_norm*(2*basis_norm*basis_error+basis_error*basis_error);
    const auto u=std::numeric_limits<double>::epsilon();
    const auto ul=std::numeric_limits<long double>::epsilon();
    const auto gamma=[](long double k,long double unit) {return static_cast<double>(k*unit/(1-k*unit));};
    // Products are double, sums long double, then correlations are rounded
    // once to double. Cauchy bounds each normalized absolute dot product by
    // sqrt(2)*coefficient_upper*||input||, including signed samples.
    const auto dot_error=std::sqrt(2.*dimension)*coefficient_upper*
        ((1+u)*(1+u)*(1+gamma(n,ul))*(1+u)-1);
    const auto operating_basis_norm=basis_norm+basis_error;
    projector_error_upper_+=stored_inverse_norm*(2*operating_basis_norm*dot_error+dot_error*dot_error);
    projector_error_upper_+=stored_inverse_norm*std::pow(operating_basis_norm+dot_error,2)*
        ((1+gamma(dimension*dimension+2,ul))*(1+u)*(1+u)*(1+u)-1);
    projector_error_upper_=std::nextafter(projector_error_upper_+1.e-12,
        std::numeric_limits<double>::infinity());
    if(!std::isfinite(condition_upper_)||!std::isfinite(projector_error_upper_))
        throw Error("Unbounded Fast FSK clipped timing projection error");
    inverse_=std::move(factor.values);
}
std::optional<double> FskTimingProjector::score(std::span<const float> window,std::stop_token stop) const {
    if(window.size()!=past_-first_)throw Error("Fast FSK retained timing input does not match its public geometry");
    if(std::fegetround()!=FE_TONEAREST)throw Error("Fast FSK bounded timing projection requires round-to-nearest arithmetic");
    for(const auto value:window)if(!std::isfinite(value))throw Error("Non-finite Fast FSK retained timing sample");
    if(stop.stop_requested())return {};
    std::array<double,18> correlations{};
    for(std::size_t side=0;side<bins_;++side) {
        long double cosine=0,sine=0;
        for(std::size_t i=first_;i<past_;++i) {
            if((i-first_)%256==0&&stop.stop_requested())return {};
            const auto rotation=fsk_bounded_rotation(static_cast<std::uint32_t>(sample_rate_),frequencies_[side],
                static_cast<double>(i)-(count_-1)*.5);
            const auto value=static_cast<double>(window[i-first_])*weights_->values[i];
            cosine+=value*rotation.real();sine+=value*rotation.imag();
        }
        correlations[side]=static_cast<double>(cosine);correlations[bins_+side]=static_cast<double>(sine);
    }
    return score_correlations(std::span(correlations).first(bins_),std::span(correlations).subspan(bins_,bins_));
}
double FskTimingProjector::score_correlations(std::span<const double> cosine,std::span<const double> sine) const {
    if(cosine.size()!=bins_||sine.size()!=bins_)
        throw Error("Fast FSK retained timing correlations do not match the fixed projection rank");
    if(std::fegetround()!=FE_TONEAREST)
        throw Error("Fast FSK bounded timing projection requires round-to-nearest arithmetic");
    std::array<double,18> correlations{};
    for(std::size_t i=0;i<bins_;++i) {
        if(!std::isfinite(cosine[i])||!std::isfinite(sine[i]))
            throw Error("Non-finite Fast FSK retained timing correlation");
        correlations[i]=cosine[i];correlations[bins_+i]=sine[i];
    }
    const auto value=2./(past_-first_)*quadratic(inverse_,std::span(correlations).first(2*bins_));
    if(!std::isfinite(value))throw Error("Unbounded Fast FSK retained timing correlation score");
    return std::max(0.,value);
}
std::size_t FskTimingProjector::workspace_bytes() const noexcept {
    return owned_workspace_bytes()+shared_weights_workspace_bytes()+4096;
}
std::size_t FskTimingProjector::owned_workspace_bytes() const noexcept {
    return sizeof(*this)+(frequencies_.capacity()+inverse_.capacity())*sizeof(double);
}
std::size_t FskTimingProjector::shared_weights_workspace_bytes() const noexcept {
    return weights_?sizeof(FskTimingBank::Weights)+weights_->values.capacity()*sizeof(double)+
        weights_->corrections.capacity()*sizeof(std::pair<std::size_t,double>)+64:0;
}
std::size_t FskTimingProjector::owned_workspace_upper_bound(const Profile& p,const FskCompatibility& receipt) {
    validate_projection_request(p,receipt,0);
    const auto b=static_cast<std::size_t>(receipt.bins_per_tone);
    return sizeof(FskTimingProjector)+2*(b+4*b*b)*sizeof(double)+4096;
}
std::size_t FskTimingProjector::shared_weights_upper_bound(std::uint32_t fs,std::size_t count) {
    return FskTimingBank::shared_weights_upper_bound(fs,count);
}
std::size_t FskTimingProjector::construction_workspace_upper_bound(const FskCompatibility& receipt) noexcept {
    return FskTimingBank::construction_workspace_upper_bound(receipt)+4096;
}
} // namespace datapump::fast::detail
