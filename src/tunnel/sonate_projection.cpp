#include "datapump/tunnel/sonate_projection.hpp"
#include "sonate_history.hpp"
#include "search_tasks.hpp"
#include "../fsk_history.hpp"
#include "../search_fft.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <numbers>
#include <stdexcept>

namespace datapump::tunnel::sonate {
namespace {
using Complex = std::complex<float>;
namespace fft = datapump::modem::detail::search_fft;
constexpr std::size_t input_rate = 48000;
constexpr std::size_t minimum_input = 30720; // 640 ms
constexpr std::size_t maximum_input = 84000; // 1.75 s
constexpr double lower_carrier_hz = 350;
constexpr double upper_carrier_hz = 750;
// Scan the full captured IF for each reply with the same short FFTs.
// A carrier near a filter edge can retain only its inward sideband.
// Folding a symmetric pair still needs both sides (see folded_center).
constexpr double if_hz=12000., capture_range=if_half_band_hz;
constexpr std::size_t scan_size=16384, scan_samples=12288;
const fft::FloatPlan& projection_plan() {
    static const fft::FloatPlan plan(std::bit_ceil(maximum_input));
    return plan;
}

void validate(std::span<const float> input,double origin,std::optional<double> center_hz) {
    if(input.size()<minimum_input||input.size()>maximum_input||
       !std::isfinite(origin)||std::abs(origin)>5.||
       (center_hz&&!(std::abs(*center_hz-if_hz)<=capture_range))||
       std::ranges::any_of(input,[](float v){return !std::isfinite(v)||std::abs(v)>1.e6f;}))
        throw std::invalid_argument("Invalid SONATE-2 IF window or center");
}

// Compare short spectra over the entire public reply gate. An unmodulated
// line already present before the earliest permitted reply is poor evidence
// of a new carrier. No clock fit, previous decisions or future key is needed.
struct Center { double hz; bool nominal; };
Center locate(std::span<const float> input,double origin) {
    constexpr double step=double(input_rate)/scan_size;
    constexpr unsigned first=unsigned((if_hz-capture_range)/step);
    constexpr unsigned last=unsigned((if_hz+capture_range)/step);
    constexpr unsigned mid=scan_size/4;
    std::vector<Complex> bins(scan_size);
    std::vector<float> signal(last+1),guard(last+1);
    static const auto taper=[] {
        std::array<float,scan_samples> h{};
        for(unsigned i=0;i<h.size();++i)
            h[i]=float(.5-.5*std::cos(2.*std::numbers::pi*i/h.size()));
        return h;
    }();
    const auto scan=[&](std::size_t start,auto& power) {
        for(unsigned i=0;i<scan_samples;++i)bins[i]=input[start+i]*taper[i];
        std::fill(bins.begin()+scan_samples,bins.end(),Complex{});
        fft::fft(bins,false,projection_plan());
        for(unsigned k=first;k<=last;++k)power[k]+=std::norm(bins[k]);
    };
    if(origin+double(scan_samples)/input_rate<=1.33)scan(0,guard);
    // Include the whole start range and the common portion of the burst.
    unsigned count=0;
    for(double t=1.33;t<=2.20;t+=.128) {
        const auto at=std::llround((t-origin)*input_rate);
        if(at<0||std::size_t(at)+scan_samples>input.size())continue;
        scan(std::size_t(at),signal);
        ++count;
    }
    if(!count)scan(0,signal);
    double total=0.;
    for(unsigned k=first;k<=last;++k)total+=signal[k];
    const auto mean=float(total/(last-first+1));
    if(!(mean>0.))return {if_hz,false};
    unsigned peak=mid;
    float best=0,nominal=0;
    for(unsigned k=first;k<=last;++k) {
        // Suppress the persistent line and its window skirts without
        // rejecting a burst on an already occupied frequency.
        const auto value=signal[k]/(1.f+guard[k]/mean);
        if(value>best){best=value;peak=k;}
        if(std::abs(k*step-if_hz)<=110.)nominal=std::max(nominal,value);
    }
    if(best<4*mean)return {if_hz,false};
    const auto hz=peak*step;
    return {hz,std::abs(hz-if_hz)>150.&&nominal>6*mean};
}

// Tapered spectral translation and decimation. A common transform grid
// keeps z and the local carrier in phase with no group delay. Zero guard
// space keeps opposite ends of the field out of each other's filter skirt.
std::vector<Complex> translate(std::span<const Complex> bins,std::size_t line,
                               std::size_t count,bool usb,std::span<Complex> carrier) {
    const auto size=bins.size()/4;
    std::vector<Complex> side(size);
    const double step=double(input_rate)/bins.size();
    auto gain=[](double hz,double edge,double skirt) {
        if(hz<=edge-skirt)return 1.f;
        if(hz>=edge+skirt)return 0.f;
        return float(.5-.5*std::sin((hz-edge)*std::numbers::pi/(2.*skirt)));
    };
    const auto radius=std::ptrdiff_t(std::ceil(3450./step));
    for(auto d=-radius;d<=radius;++d) {
        const auto bin=std::ptrdiff_t(line)+d;
        if(bin<=0||bin>=std::ptrdiff_t(bins.size()/2))continue;
        // Real USB has no second RF side hidden below audio DC.
        if(usb&&(bin*step<200.||bin*step>3450.))continue;
        const auto at=d<0?std::size_t(std::ptrdiff_t(size)+d):std::size_t(d);
        const double hz=std::abs(d*step);
        side[at]=bins[bin]*gain(hz,3000.,450.);
        if(!carrier.empty()&&hz<265.)carrier[at]=bins[bin]*gain(hz,175.,90.);
    }
    fft::fft_prefix(side,true,projection_plan(),count);
    side.resize(count);
    return side;
}

std::vector<float> quadrature(std::span<const Complex> side,bool inverted,
                              std::span<const Complex> carrier,std::size_t radius) {
    const auto count=side.size();
    const bool usb=!carrier.empty();
    std::complex<double> sum{};
    if(!usb)for(std::size_t i=0;i<std::min(count,radius);++i)sum+=side[i];
    std::vector<float> pcm(count);
    for(std::size_t i=0;i<count;++i) {
        // Zero outside this capture. Keep the running sum in double to
        // avoid cancellation drift in a fade, then restore unit DC gain
        // before the low-amplitude floor used by both projections.
        if(!usb) {
            if(i+radius<count)sum+=side[i+radius];
            if(i>radius)sum-=side[i-radius-1];
        }
        const auto c=usb?carrier[i]:Complex(sum/double(2*radius+1));
        // The same phase rotation applies to the two sides. Inverting a
        // real IF conjugates both complex signals and reverses quadrature.
        pcm[i]=(inverted?-.5f:.5f)*std::imag(side[i]*std::conj(c))/
               std::max(1.e-7f,std::abs(c));
    }
    return pcm;
}
std::vector<float> referenced(std::span<const Complex> bins,std::size_t line,
                              std::size_t count,bool inverted,bool usb) {
    // USB audio has only one RF side. Keep its narrow spectral reference.
    // With both IF sides use a centered 43-sample carrier sum directly on
    // the translated waveform. The same phase applies to the whole pair.
    std::vector<Complex> carrier(usb?bins.size()/4:0);
    const auto side=translate(bins,line,count,usb,carrier);
    if(usb)fft::fft_prefix(carrier,true,projection_plan(),count);
    return quadrature(side,inverted,carrier,21);
}
} // namespace

std::vector<Complex> complex_if(std::span<const float> input,bool inverted,double center_hz) {
    validate(input,0.,center_hz);
    std::vector<Complex> bins(std::bit_ceil(input.size()+1024));
    std::copy(input.begin(),input.end(),bins.begin());
    fft::fft(bins,false,projection_plan());
    const auto line=std::size_t(std::llround(center_hz*bins.size()/input_rate));
    auto baseband=translate(bins,line,input.size()/4,false,{});
    if(inverted)for(auto& z:baseband)z=std::conj(z);
    return baseband;
}

std::vector<float> long_reference(std::span<const Complex> side) {
    // A 481-sample centered reference integrates about 40 ms of carrier.
    // Use it for pilot acquisition only. Complex IF includes inversion.
    return quadrature(side,false,{},240);
}

// Pilot acquisition only. Two centered 181-sample averages make a
// triangular carrier reference. This follows faster phase motion than
// the 481-sample rectangular reference and tapers distant contributions.
std::vector<float> pilot_reference(std::span<const Complex> side) {
    using Sum=std::complex<double>;
    std::vector<Sum> first(side.size());
    std::vector<float> audio(side.size());
    const auto smooth=[](const auto& samples,auto emit) {
        constexpr int radius=90;
        const int size=int(samples.size());
        Sum sum{};
        for(int i=-radius;i<size;++i) {
            if(i+radius<size)sum+=samples[i+radius];
            if(i>radius)sum-=samples[i-radius-1];
            if(i>=0)emit(i,sum/double(2*radius+1));
        }
    };
    smooth(side,[&](int i,Sum z){first[i]=z;});
    smooth(first,[&](int i,Sum carrier) {
        audio[i]=.5f*std::imag(side[i]*std::conj(Complex(carrier)))/
                 float(std::max(std::abs(carrier),1.e-7));
    });

    // Hann-windowed 700–2650 Hz band pass. Compute the centered, valid
    // part only. Never delay the marker or borrow from the other end of
    // this capture. The same filter is required for every control.
    constexpr int radius=40;
    static const auto kernel=[] {
        std::array<float,2*radius+1> taps{};
        for(int k=-radius;k<=radius;++k) {
            const double a=std::numbers::pi*k;
            const double ideal=k?(std::sin(2*a*2650/sample_rate)-std::sin(2*a*700/sample_rate))/a:
                                 2.*(2650-700)/sample_rate;
            taps[k+radius]=float(ideal*(.5+.5*std::cos(a/radius)));
        }
        return taps;
    }();
    std::vector<float> out(side.size());
    for(std::size_t i=radius;i+radius<audio.size();++i)
        for(unsigned k=0;k<kernel.size();++k)out[i]+=audio[i-radius+k]*kernel[k];
    return out;
}

Projection project_if(std::span<const float> input,bool inverted,double origin,
                      std::optional<double> center_hz) {
    validate(input,origin,center_hz);
    const auto center=center_hz?Center{*center_hz,false}:locate(input,origin);
    std::vector<Complex> bins(std::bit_ceil(input.size()+1024));
    std::copy(input.begin(),input.end(),bins.begin());
    fft::fft(bins,false,projection_plan());
    const auto line=std::size_t(std::llround(center.hz*bins.size()/input_rate));
    Projection out;
    out.carrier_hz=center.hz;
    out.pcm=referenced(bins,line,input.size()/4,inverted,false);
    if(center.nominal)out.nominal=referenced(bins,bins.size()/4,input.size()/4,inverted,false);
    return out;
}

Projection project_usb(std::span<const float> input,bool include_nominal,
                       UsbProjection method,std::optional<double> center_hz) {
    if (input.size() < minimum_input || input.size() > maximum_input ||
        (center_hz&&!(*center_hz>=lower_carrier_hz&&*center_hz<=upper_carrier_hz))||
        std::ranges::any_of(input, [](float x) { return !std::isfinite(x)||std::abs(x)>1.e6f; }))
        throw std::invalid_argument("SONATE-2 USB projection needs 0.64..1.75 seconds of finite 48 kHz audio");

    const bool track=method==UsbProjection::carrier_referenced;
    const auto fft_size = std::bit_ceil(input.size()+(track?1024:0));
    const auto half = fft_size / 2;
    const auto side_size = fft_size / 4;
    const double step = double(input_rate) / fft_size;
    const auto lo_carrier = std::size_t(std::ceil(lower_carrier_hz / step));
    const auto hi_carrier = std::size_t(std::floor(upper_carrier_hz / step));
    const auto lo_sideband = std::size_t(std::ceil(lower_sideband_hz / step));
    const auto hi_sideband = std::size_t(std::floor(upper_sideband_hz / step));
    if (!fft_size || hi_carrier >= half || hi_carrier + hi_sideband >= half || hi_sideband >= side_size)
        throw std::invalid_argument("SONATE-2 USB projection frequencies exceed the FFT Nyquist bound");

    std::vector<Complex> bins(fft_size);
    std::transform(input.begin(), input.end(), bins.begin(), [](float x) { return Complex{x, 0}; });
    const auto& plan=projection_plan();
    fft::fft(bins, false, plan);

    auto carrier = lo_carrier;
    if(center_hz)carrier=std::size_t(std::llround(*center_hz/step));
    else {
        for(auto i=lo_carrier+1;i<=hi_carrier;++i)
            if(std::norm(bins[i])>std::norm(bins[carrier]))carrier=i;
    }

    const auto project=[&](std::size_t line,std::vector<float>& pcm) {
        std::vector<Complex> side(side_size);
        for(auto i=lo_sideband;i<=hi_sideband;++i)side[i]=bins[i+line];
        fft::fft_prefix(side,true,plan,input.size()/4);
        pcm.resize(input.size()/4);
        for(std::size_t i=0;i<pcm.size();++i)pcm[i]=side[i].real();
    };
    Projection result;
    result.carrier_hz=center_hz.value_or(carrier*step);
    // A displaced line can leak a small spur into the 350–750 Hz gate.
    // Compare only nearby carrier frequencies, below the Bell 202 tones.
    // An unavailable reference contributes no votes. Keep the independent
    // nominal view, and reuse the selected geometry as-is on controls.
    if(track) {
        bool displaced=false;
        if(!center_hz) {
            const auto limit=100.f*std::norm(bins[carrier]);
            for(auto k=std::size_t(std::ceil(200./step));k*step<=1200.;++k)
                if(std::norm(bins[k])>limit){displaced=true;break;}
        }
        if(displaced)result.pcm.resize(input.size()/4);
        else result.pcm=referenced(bins,carrier,input.size()/4,false,true);
    } else project(carrier,result.pcm);
    // Even a precisely centered line can have unusable phase. Retain a
    // genuinely independent upper-sideband view for carrier fades.
    if(include_nominal&&(track||std::abs(result.carrier_hz-ssb_carrier_hz)>2.))
        project(std::size_t(std::llround(ssb_carrier_hz/step)),result.nominal);
    return result;
}

namespace {
// X(f+d) X(f-d) has a common phase for paired modulation sidebands.
// Fold at half-bin centers. Exclude the center line itself and clip each
// contribution so a single spur cannot dominate a broad sideband pair.
// Keep the energy sum independent of phase changes between looks.
Fold folded_center(std::span<const float> input,double origin) {
    constexpr unsigned n=8192;
    constexpr double step=double(input_rate)/n;
    constexpr unsigned lo=unsigned(5000./step)+1,hi=unsigned(19000./step);
    constexpr unsigned first=unsigned(16000./step)+1,last=unsigned(32000./step);
    std::vector<Complex> x(n);
    std::vector<double> scores(last+1);
    static const auto hann=[] {
        std::array<float,n> h{};
        for(unsigned i=0;i<n;++i)h[i]=float(.5-.5*std::cos(2.*std::numbers::pi*i/n));
        return h;
    }();
    for(double t=1.33;t<2.22;t+=.128) {
        const auto at=std::llround((t-origin)*input_rate);
        if(at<0||std::size_t(at)+n>input.size())continue;
        for(unsigned i=0;i<n;++i)x[i]=input[at+i]*hann[i];
        fft::fft(x,false,projection_plan());
        double power=0.;
        for(unsigned i=lo;i<=hi;++i)power+=std::norm(x[i]);
        if(!(power>0.))continue;
        const auto cap=float(12.*power/(hi-lo+1));
        for(unsigned i=lo;i<=hi;++i) {
            const auto p=std::norm(x[i]);
            if(p>cap)x[i]*=std::sqrt(cap/p);
        }
        for(unsigned i=first;i<=last;++i) {
            const auto left=i/2,right=i-left;
            const double half=(i%2)*.5;
            const auto a=unsigned(std::ceil(lower_sideband_hz/step-half));
            const auto b=unsigned(std::floor(upper_sideband_hz/step-half));
            float re=0,im=0;
            for(unsigned j=a;j<=b;++j) {
                const auto u=x[right+j],l=x[left-j];
                re+=u.real()*l.real()-u.imag()*l.imag();
                im+=u.imag()*l.real()+u.real()*l.imag();
            }
            scores[i]+=double(re)*re+double(im)*im;
        }
    }
    double total=0.;
    unsigned peak=first;
    for(unsigned i=first;i<=last;++i) {
        total+=scores[i];
        if(scores[i]>scores[peak])peak=i;
    }
    if(!(total>0.))return {if_hz,0};
    return {peak*step/2.,float(scores[peak]*(last-first+1)/total)};
}

struct Sides {
    std::vector<Complex> upper,lower;
    std::vector<float> waveform;
};
Sides split(std::span<const float> input,double hz,bool inverted,bool coherent) {
    const auto size=std::bit_ceil(input.size()+1024);
    const auto count=input.size()/4;
    std::vector<Complex> bins(size);
    std::copy(input.begin(),input.end(),bins.begin());
    fft::fft(bins,false,projection_plan());
    const double step=double(input_rate)/size;
    const auto line=std::size_t(std::llround(hz/step));
    Sides s;
    s.upper.resize(size/4);
    s.lower.resize(size/4);
    for(auto d=std::size_t(std::ceil(lower_sideband_hz/step));d*step<=upper_sideband_hz;++d) {
        s.upper[d]=bins[line+d];
        s.lower[d]=std::conj(bins[line-d]);
    }
    for(auto* x:{&s.upper,&s.lower}) {
        fft::fft_prefix(*x,true,projection_plan(),count);
        x->resize(count);
    }
    if(inverted)s.upper.swap(s.lower);
    std::vector<Complex> carrier;
    if(coherent) {
        carrier.resize(size/4);
        const auto radius=std::size_t(std::floor(175./step));
        for(std::size_t i=0;i<=radius;++i) {
            carrier[i]=bins[line+i];
            if(i)carrier[carrier.size()-i]=bins[line-i];
        }
        fft::fft_prefix(carrier,true,projection_plan(),count);
        carrier.resize(count);
        if(inverted)for(auto& z:carrier)z=std::conj(z);
        s.waveform.resize(count);
    }
    // The two sidebands have opposite residual carrier rotation. Their
    // cross product cancels the common audio phase. A rolling phasor gives
    // twice the RF angle, modulo 2π. Follow the nearest half angle and
    // freeze it during a fade. The power trial keeps the streams separate.
    using datapump::modem::detail::FskLookSum;
    constexpr std::size_t half=120; // ±10 ms at 12 kHz
    double energy=0,central_power=0;
    std::complex<double> phasor{},central{};
    FskLookSum history{energy,phasor};
    FskLookSum reference{central_power,central};
    const auto look=[&](std::size_t i) {return s.upper[i]*std::conj(s.lower[i]);};
    std::vector<Complex> phase(count);
    Complex axis=1;
    for(std::size_t j=0;j<count+half;++j) {
        const auto a=j<count?look(j):Complex{};
        const auto b=j>2*half?look(j-2*half-1):Complex{};
        history.accumulate(std::abs(a),a,true,std::abs(b),b);
        auto combined=phasor;
        double scale=energy;
        if(coherent) {
            // The first-order sidebands have opposite signs: their
            // product points along -C². Accumulate that same doubled
            // angle from the narrow carrier. Its local coherent power
            // controls its influence and goes to zero in a carrier fade.
            const auto square=[&](std::size_t i){return -carrier[i]*carrier[i];};
            const auto c=j<count?square(j):Complex{};
            const auto old=j>2*half?square(j-2*half-1):Complex{};
            reference.accumulate(std::abs(c),c,true,std::abs(old),old);
            combined+=central;
            scale+=central_power;
        }
        if(j<half)continue;
        const auto amplitude=std::abs(combined);
        if(amplitude>1.e-16&&amplitude>.08*scale) {
            auto next=Complex(std::sqrt(combined/amplitude));
            if(std::real(next*std::conj(axis))<0)next=-next;
            axis=next;
        }
        phase[j-half]=axis;
    }
    for(std::size_t i=0;i<count;++i) {
        s.upper[i]*=std::conj(phase[i]);
        s.lower[i]*=phase[i];
        if(coherent)s.waveform[i]=.5f*(s.upper[i].real()+s.lower[i].real());
    }
    return s;
}
} // namespace

HistoryField search_history(std::span<const float> input,bool inverted,double origin,unsigned pilot,
                            HistoryMode mode,std::optional<HistoryFit> fit,std::optional<Fold> scan) {
    validate(input,origin,fit?std::optional{fit->center_hz}:std::nullopt);
    if(pilot>=slots)throw std::invalid_argument("Invalid SONATE history pilot");
    HistoryField field;
    for(auto& d:field.lanes)d.slot=pilot;
    if(fit&&(!(std::abs(fit->tone)<=98.)||!(fit->delay>=1.33&&fit->delay<=1.85)))return field;
    const auto start=fit?std::max(1.33,fit->delay-.005):1.33;
    const auto end=fit?std::min(1.85,fit->delay+.005):1.85;
    const auto lo=std::max(0LL,std::llround((start-origin)*sample_rate));
    const auto hi=std::min(static_cast<long long>(input.size()/4)-extent,
                           std::llround((end-origin)*sample_rate));
    if(hi<lo||(fit&&(origin>start||hi!=std::llround((end-origin)*sample_rate))))return field;
    const bool coherent=mode==HistoryMode::coherent;
    field.fold=fit?Fold{fit->center_hz,1}:scan?*scan:folded_center(input,origin);
    if(!field.fold.score)return field;
    field.center_hz=field.fold.hz;
    if(coherent&&!fit) {
        // A strong symmetric pair can locate a suppressed carrier. In
        // noise, a line can remain detectable long after the fold fails.
        const auto line=locate(input,origin);
        if(field.fold.score<6||std::abs(line.hz-field.fold.hz)<100)
            field.center_hz=line.hz;
    }
    if(!(std::abs(field.center_hz-if_hz)<=capture_range))
        throw std::invalid_argument("Invalid SONATE history center");
    const auto sides=split(input,field.center_hz,inverted,coherent);
    const auto upper=std::span{sides.upper}.subspan(lo,hi-lo+extent);
    const auto lower=std::span{sides.lower}.subspan(lo,hi-lo+extent);
    // A real combination covers 2 × 2,300 Hz of the 12 kHz spectrum.
    // Score the waveform once. Its component scores are never added back.
    constexpr float bandwidth=4600.f/6000.f;
    const auto search=[&](Bank& bank,std::array<Ranked,4>& ranks,unsigned at,std::size_t n,
                          float tone,unsigned stride,Hit* peak,float* competitor) {
        if(coherent) {
            bank.search_rapid(std::span(sides.waveform).subspan(lo+at,n),ranks,tone,stride,
                              peak,competitor,peak!=nullptr);
            if(peak)peak->vote*=bandwidth;
            if(competitor)*competitor*=bandwidth;
        } else bank.search_sidebands(upper.subspan(at,n),lower.subspan(at,n),ranks,
                                     tone,stride,peak,competitor,peak!=nullptr);
    };
    // Reacquire timing and AFSK tone on these two streams alone.
    const auto waveform=coherent?Bank::Waveform::coherent_if:Bank::Waveform::bell;
    constexpr std::array<float,4> coarse{-18,-14,-10,0};
    std::array<Hit,coarse.size()> peaks{};
    if(!fit)detail::search_tasks<4>(coarse.size(),[&](unsigned start,unsigned step) {
        Bank bank(pilot,waveform);
        std::array<Ranked,4> scratch{};
        for(unsigned j=start;j<coarse.size();j+=step)
            search(bank,scratch,0,upper.size(),coarse[j],4,&peaks[j],nullptr);
    });
    const auto best=*std::ranges::max_element(peaks,{},&Hit::vote);
    if(!fit&&!best.vote)return field;
    const auto a=best.start>6?best.start-6:0;
    const auto size=fit?upper.size():std::min(upper.size()-a,std::size_t(best.start-a+6+extent));
    Bank bank(pilot,waveform);
    std::array<Ranked,4> ranks{};
    Hit peak;
    float competitor=0;
    const int radius=fit?4:6;
    const float tone=fit?float(fit->tone):best.hz;
    for(int k=-radius;k<=radius;++k) {
        Hit hit;
        float other=0;
        search(bank,ranks,a,size,tone+.5f*k,1,&hit,&other);
        if(hit.vote>peak.vote)peak=hit;
        competitor=std::max(competitor,other);
    }
    const auto at=a+peak.start;
    for(auto& d:field.lanes) {
        d.paired=true;
        d.delay=origin+double(lo+at)/sample_rate;
        d.hz=peak.hz;
        d.pilot_score=peak.vote;
        d.pilot_ratio=peak.vote/std::max(1.e-12f,competitor);
    }
    if(!fit&&(peak.vote<50||!field.lanes.front().marker_ok()))return field;
    search(bank,ranks,at,extent,peak.hz,1,nullptr,nullptr);
    for(unsigned j=0;j<4;++j) {
        auto& d=field.lanes[j];
        d.value=ranks[j].best();
        const auto& hit=ranks[j].hits[d.value];
        d.vote=hit.vote*(coherent?bandwidth:1.f);
        d.polarity=int(hit.polarity);
        d.ratio=ranks[j].ratio();
        d.separation=ranks[j].separation();
    }
    return field;
}
} // namespace datapump::tunnel::sonate
