#include "datapump/satellite/detector.hpp"
#include "datapump/legacy/ftx.hpp"
#include "satellite_cw.hpp"
#include "../satellite/analytic.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <deque>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace datapump::satellite {
namespace {
constexpr int rate = 8000;
constexpr double tau = 2 * std::numbers::pi;
constexpr int fft_size = 1024;
using detail::Analytic;
using detail::hilbert_delay;
constexpr int bank_length = 30 * rate;
constexpr int bank_step = 15 * rate;

template<class Real,std::size_t size>
void transform(std::array<std::complex<Real>,size>& data,
               const std::array<std::complex<Real>,size/2>& twiddle) {
    static_assert(size>1&&(size&(size-1))==0);
    for(std::size_t i=1,j=0;i<size;++i) {
        auto bit=size>>1;
        for(;j&bit;bit>>=1)j^=bit;
        j^=bit;
        if(i<j)std::swap(data[i],data[j]);
    }
    for(std::size_t length=2;length<=size;length*=2)
        for(std::size_t base=0;base<size;base+=length)
            for(std::size_t j=0;j<length/2;++j) {
                const auto a=data[base+j],b=data[base+j+length/2]*twiddle[j*(size/length)];
                data[base+j]=a+b;data[base+j+length/2]=a-b;
            }
}

std::uint32_t explicit_sender(std::string_view text,bool standard_grid) {
    if(!standard_grid||text.size()>34)return 0;
    std::array<std::string_view,6> words{};
    std::size_t count=0;
    for(std::size_t at=0;at<text.size();) {
        const auto end=text.find(' ',at);
        if(count==words.size())return 0;
        words[count++]=text.substr(at,end==text.npos?text.size()-at:end-at);
        if(end==text.npos)break;
        at=end+1;
    }
    if(count<3)return 0;
    const auto call=words[0]=="CQ"?words[count-2]:words[1];
    return legacy::ftx_caller_hash(call);
}

// Remove decoded Gaussian FSK modulation, then estimate frequency separately
// in nonoverlapping 320 ms intervals. Local coherent sums tolerate independent
// interval phases. A bounded timing search uses the complete decoded waveform.
// No transmitter, orbital model or simulated channel state enters this fit.
struct TrackFit {
    std::optional<FrequencyTrack> track;
    double frequency=0,midpoint_samples=0;
    std::optional<SignalLevel> level;
};
std::optional<SignalLevel> fit_level(std::span<const std::complex<float>> pcm,
    std::span<const std::complex<float>> source,std::span<const float> offsets,
    std::span<const float> input_offsets,std::int64_t at,double carrier,double intercept,double slope,int period) {
    constexpr int size=1024,half=size/2;
    // Exclude shaping at each end and never pad unavailable samples.
    if(at<0||at>=static_cast<std::int64_t>(pcm.size()))return {};
    const int first=period,last=static_cast<int>(std::min<std::int64_t>(source.size()-period,pcm.size()-at));
    const int blocks=(last-first)/size;
    if(blocks<20||blocks*size<.9*(source.size()-2*period))return {};
    std::array<std::complex<double>,half> twiddle;
    std::array<double,size> window{},spectrum{};
    double window_power=0;
    for(int j=0;j<size;++j) {
        window[j]=.5-.5*std::cos(tau*j/size);window_power+=window[j]*window[j];
        if(j<half)twiddle[j]=std::polar(1.,-tau*j/size);
    }
    double phase=0,matched=0,center_sum=0,center_square=0;
    int chunks=0;
    for(int b=0;b<blocks;++b) {
        std::array<std::complex<double>,size> data;
        std::complex<double> sum{};
        for(int j=0;j<size;++j) {
            const auto n=first+b*size+j,index=static_cast<int>(at+n);
            const double t=(n-.5*source.size())/rate;
            const double f=carrier+intercept+slope*t-offsets[index];
            // Leave space for the signal's modulation and both noise bands.
            const double input_f=f+offsets[index]-(input_offsets.empty()?0.:input_offsets[index]);
            if(input_f<850.||input_f>2200.)return {};
            const auto z=std::complex<double>(pcm[index])*
                std::conj(std::complex<double>(source[static_cast<std::size_t>(n)]))*std::polar(1.,-phase);
            const double offset_step=index+1<static_cast<int>(offsets.size())?offsets[index+1]-offsets[index]:0;
            phase=std::remainder(phase+tau*(f+.5*(slope/rate-offset_step))/rate,tau);
            data[j]=z*window[j];sum+=z;
            if(j==half-1||j==size-1) {
                const double p=std::norm(sum/double(half));
                matched+=p;++chunks;sum={};
            }
        }
        transform(data,twiddle);
        double center=0;
        for(int j=0;j<size;++j) {
            const auto psd=std::norm(data[j])/(rate*window_power);
            if(!std::isfinite(psd))return {};
            spectrum[j]+=psd/blocks;
            if(j<=6||j>=size-6)center+=psd*rate/size;
        }
        center_sum+=center;center_square+=center*center;
    }
    // Analytic signal and one-sided noise powers have the same conversion
    // factor. Their ratio needs no additional factor of two.
    constexpr std::array<std::pair<double,double>,4> bands{{{-550,-325},{-325,-100},{100,325},{325,550}}};
    std::array<double,4> noise{};
    double bandwidth=0;
    for(std::size_t band=0;band<bands.size();++band) {
        std::vector<double> bins;
        for(int bin=-half;bin<half;++bin) {
            const double hz=bin*double(rate)/size;
            if(hz>=bands[band].first&&hz<bands[band].second)
                bins.push_back(spectrum[static_cast<std::size_t>((bin+size)%size)]);
        }
        if(bins.size()<20)return {};
        double mean=0;for(double p:bins)mean+=p;mean/=bins.size();
        std::ranges::sort(bins);
        const auto trim=bins.size()/5;
        double robust=0;for(std::size_t j=trim;j<bins.size()-trim;++j)robust+=bins[j];
        robust/=bins.size()-2*trim;
        if(!(robust>1e-20)||!std::isfinite(robust)||mean>robust*1.8)return {};
        noise[band]=robust;bandwidth+=(bins.size()-2*trim)*double(rate)/size;
    }
    auto ordered=noise;std::ranges::sort(ordered);
    const double spread=10*std::log10(ordered.back()/ordered.front());
    if(!std::isfinite(spread)||spread>6.)return {};
    const double density=.5*(ordered[1]+ordered[2]);
    constexpr double signal_bandwidth=13.*rate/size;
    const double signal=center_sum/blocks-density*signal_bandwidth;
    const double lower_signal=center_sum/blocks-ordered.back()*signal_bandwidth;
    const double upper_signal=center_sum/blocks-ordered.front()*signal_bandwidth;
    if(!(lower_signal>0))return {};
    const double coherent=matched/chunks-density*rate/half;
    if(coherent<.45*signal||coherent>1.4*signal)return {};
    if(!(signal>0)||!std::isfinite(signal))return {};
    const double variance=std::max(0.,center_square/blocks-std::pow(center_sum/blocks,2));
    // This allowance is conditional on the analysis windows. It does not
    // cover receiver calibration, fading correlation or selection bias.
    const double allowance=std::max(.75,20/std::log(10.)*std::sqrt(variance/blocks)/signal);
    const double snr=10*std::log10(signal/(2500*density));
    if(!std::isfinite(snr)||snr< -30||snr>40)return {};
    return SignalLevel{snr,10*std::log10(lower_signal/(2500*ordered.back()))-allowance,
        10*std::log10(upper_signal/(2500*ordered.front()))+allowance,spread,bandwidth,
        blocks*double(size)/rate};
}

std::optional<TrackFit> fit_track(std::span<const std::complex<float>> pcm,
    std::span<const float> offsets,std::span<const float> input_offsets,
    std::int64_t start,legacy::Config config,
    std::string_view text,bool standard_grid) {
    const auto caller=explicit_sender(text,standard_grid);
    if(text.empty()||text.size()>37||text=="[unsupported format]")return {};
    std::vector<std::complex<float>> source;
    try {source=legacy::ftx_baseband(config.mode,text);}catch(const std::invalid_argument&) {return {};}
    const bool ft4=config.mode==legacy::Mode::ft4;
    const int period=ft4?384:1280, decimation=32,cells=80;
    const int duration=static_cast<int>(source.size()), intervals=(duration-2*period)/(decimation*cells);
    if(intervals<12)return {};
    std::array<std::complex<double>,128> twiddle;
    for(int j=0;j<128;++j)twiddle[j]=std::polar(1.,-tau*j/256);
    struct Point {double t,f,weight,coherence;};
    struct Candidate {double score=-1;std::vector<Point> points;};
    auto evaluate=[&](std::int64_t at) {
        Candidate result;
        // Some CRC-valid decodes arrive before the final sync/ramp. Only the
        // complete central intervals actually used below need be retained.
        if(at<0||at+period+intervals*decimation*cells>static_cast<std::int64_t>(pcm.size()))return result;
        result.score=0;
        const auto step=std::polar(1.,-tau*config.carrier_hz/rate);
        std::complex<double> carrier=std::polar(1.,-tau*config.carrier_hz*period/rate);
        for(int block=0;block<intervals;++block) {
            std::array<std::complex<double>,256> data{};
            double energy=0;
            for(int j=0;j<cells;++j) {
                std::complex<double> sum{};
                for(int k=0;k<decimation;++k) {
                    const auto n=period+(block*cells+j)*decimation+k;
                    sum+=std::complex<double>(pcm[static_cast<std::size_t>(at+n)])*
                         std::conj(std::complex<double>(source[static_cast<std::size_t>(n)]))*carrier;
                    carrier*=step;
                }
                data[j]=sum/double(decimation);energy+=std::norm(data[j]);
            }
            if(!(energy>1e-20))continue;
            transform(data,twiddle);
            std::array<double,65> power{};
            int peak=0;
            for(int bin=0;bin<65;++bin) {
                power[bin]=std::norm(data[static_cast<std::size_t>((bin-32+256)%256)]);
                if(power[bin]>power[peak])peak=bin;
            }
            const double coherence=power[peak]/(cells*energy);
            result.score+=coherence;
            if(peak==0||peak==64||coherence<.12)continue;
            const double a=std::log(std::max(power[peak-1],1e-30));
            const double b=std::log(std::max(power[peak],1e-30));
            const double c=std::log(std::max(power[peak+1],1e-30));
            const double denominator=a-2*b+c;
            const double delta=denominator<0?std::clamp(.5*(a-c)/denominator,-.5,.5):0;
            const auto center=period+(block*cells+cells/2)*decimation;
            result.points.push_back({(center-.5*duration)/rate,
                (peak-32+delta)*rate/(256.*decimation)+offsets[static_cast<std::size_t>(at+center)],
                std::clamp(coherence/(1-coherence+1e-6),.1,30.),coherence});
        }
        return result;
    };
    Candidate best;std::int64_t best_start=start;
    // Decoder alignments are approximate. Gaussian shaping makes a data-aided
    // timing refinement necessary before interpreting tone slopes.
    const int coarse=period/8;
    for(int shift=-period/2;shift<=period/2;shift+=coarse) {
        auto candidate=evaluate(start+shift);
        if(candidate.score>best.score){best=std::move(candidate);best_start=start+shift;}
    }
    const auto origin=best_start;
    for(int shift=-coarse;shift<=coarse;shift+=std::max(1,coarse/8)) {
        auto candidate=evaluate(origin+shift);
        if(candidate.score>best.score){best=std::move(candidate);best_start=origin+shift;}
    }
    auto& points=best.points;
    if(points.size()<static_cast<std::size_t>(std::max(12,(intervals*4+4)/5))||
       points.back().t-points.front().t<.8*(intervals-1)*cells*decimation/rate)return {};
    struct Line {double intercept=0,slope=0,error=0,variance=0;};
    auto regress=[](std::span<const Point> values) {
        Line fit;double w=0,t=0,f=0;
        for(auto p:values){w+=p.weight;t+=p.weight*p.t;f+=p.weight*p.f;}
        t/=w;f/=w;double tf=0,tt=0;
        for(auto p:values){tf+=p.weight*(p.t-t)*(p.f-f);tt+=p.weight*(p.t-t)*(p.t-t);}
        fit.slope=tf/tt;fit.intercept=f-fit.slope*t;
        for(auto p:values)fit.error+=p.weight*std::pow(p.f-fit.intercept-fit.slope*p.t,2);
        fit.variance=fit.error/(std::max<std::size_t>(3,values.size())-2)/tt;
        fit.error=std::sqrt(fit.error/w);return fit;
    };
    auto fit=regress(points);
    // Isolated interfering intervals must not supply a measurement. Require
    // the whole burst and its two disjoint halves to support the same slope.
    const auto half=points.size()/2;
    const auto first=regress(std::span<const Point>(points).first(half));
    const auto second=regress(std::span<const Point>(points).subspan(half));
    const double floor=ft4?.05:.01;
    const double uncertainty=std::max(floor,std::sqrt(fit.variance));
    const bool tracking=caller&&std::isfinite(fit.slope)&&std::isfinite(uncertainty)&&uncertainty<=(ft4?.4:.15)&&
       fit.error<=(ft4?1.2:.7)&&std::abs(first.slope-second.slope)<=
       std::max(ft4?.4:.15,3*std::sqrt(first.variance+second.variance));
    TrackFit result;
    if(tracking) {
        double coherence=0;
        for(auto point:points)coherence+=point.coherence;
        coherence/=points.size();
        result.track=FrequencyTrack{fit.slope,uncertainty,
            10*std::log10(std::max(.01,(cells*coherence-1)/(1-coherence+1e-6))),
            points.back().t-points.front().t,caller};
        result.frequency=config.carrier_hz+fit.intercept;
        result.midpoint_samples=best_start+.5*duration;
    }
    // Integrating a 102 Hz band tolerates more scatter than learning a
    // drift. Neither decision may grant or veto the other.
    if(std::isfinite(fit.slope)&&std::isfinite(fit.intercept)&&uncertainty<=3&&
       fit.error<=10&&std::abs(first.slope-second.slope)<=20)
        result.level=fit_level(pcm,source,offsets,input_offsets,best_start,
                               config.carrier_hz,fit.intercept,fit.slope,period);
    return result;
}

class Spectrum {
    using Complex = std::complex<float>;
    std::array<Complex,fft_size> data_{};
    std::array<Complex,fft_size/2> twiddle_{};
    std::array<float,fft_size> window_{};
    std::array<Complex,fft_size> frame_{};
    int filled_=0;
    struct Track {double hz,utc; int hits; double emitted;};
    std::vector<Track> tracks_;
    std::deque<SpectrumRow> rows_;
public:
    Spectrum() {
        for(int i=0;i<fft_size;++i)window_[i]=static_cast<float>(.5-.5*std::cos(tau*i/(fft_size-1)));
        for(int i=0;i<fft_size/2;++i)twiddle_[i]=std::polar(1.f,static_cast<float>(-tau*i/fft_size));
    }
    void reset(){filled_=0;tracks_.clear();rows_.clear();}
    std::vector<SpectrumRow> take_rows() {
        std::vector<SpectrumRow> rows(rows_.begin(),rows_.end());
        rows_.clear();
        return rows;
    }
    void push(Complex sample,double utc,double slope,std::vector<Detection>& out) {
        frame_[filled_++]=sample;
        if(filled_!=fft_size)return;
        filled_=0;
        for(int i=0;i<fft_size;++i)data_[i]=frame_[i]*window_[i];
        transform(data_,twiddle_);
        constexpr int lo=39,hi=352; // 305–2750 Hz, typical voice passband
        std::array<float,hi-lo+1> floor{};
        for(int i=lo;i<=hi;++i)floor[i-lo]=std::norm(data_[i]);
        auto middle=floor.begin()+floor.size()/2;
        std::nth_element(floor.begin(),middle,floor.end());
        double noise=*middle;
        SpectrumRow row{};
        if(noise>1e-16&&std::isfinite(noise)) {
            for(int i=lo;i<=hi;++i) {
                const double ratio=std::norm(data_[i])/noise;
                if(ratio>0&&std::isfinite(ratio)) {
                    const double level=(10*std::log10(ratio)+5)*255/40;
                    row[static_cast<std::size_t>(i-lo)]=static_cast<std::uint8_t>(std::clamp(level,0.,255.));
                }
            }
        }
        if(rows_.size()==spectrum_history_rows)rows_.pop_front();
        rows_.push_back(row);
        if(!(noise>1e-16)||!std::isfinite(noise)){tracks_.clear();return;}
        struct Peak {double hz,db;};
        std::vector<Peak> peaks;
        for(int i=lo+1;i<hi;++i) {
            double p=std::norm(data_[i]);
            if(!(p>noise*10.)||p<std::norm(data_[i-1])||p<std::norm(data_[i+1]))continue;
            // Interpolate the local log-power peak.
            double a=std::log(std::max(1e-20f,std::norm(data_[i-1])));
            double b=std::log(std::max(1e-20,p));
            double c=std::log(std::max(1e-20f,std::norm(data_[i+1])));
            double d=a-2*b+c;
            double delta=d!=0 ? std::clamp(.5*(a-c)/d,-.5,.5) : 0;
            peaks.push_back({(i+delta)*rate/fft_size,10*std::log10(p/noise)});
        }
        std::sort(peaks.begin(),peaks.end(),[](auto a,auto b){return a.db>b.db;});
        if(peaks.size()>12)peaks.resize(12);
        const double center=utc-(fft_size-1)/(2.*rate);
        tracks_.erase(std::remove_if(tracks_.begin(),tracks_.end(),[&](auto t){return center-t.utc>.4;}),tracks_.end());
        std::vector<bool> used(tracks_.size());
        for(auto peak:peaks) {
            std::size_t best=tracks_.size();double distance=25.;
            for(std::size_t j=0;j<tracks_.size();++j) {
                if(used[j])continue;
                const auto& t=tracks_[j];
                double diff=std::abs(peak.hz-(t.hz+slope*(center-t.utc)));
                if(diff<distance){distance=diff;best=j;}
            }
            if(best==tracks_.size()) {
                if(tracks_.size()<48){tracks_.push_back({peak.hz,center,1,-1e30});used.push_back(true);}
                continue;
            }
            auto& t=tracks_[best];used[best]=true;
            t.hz=peak.hz;t.utc=center;++t.hits;
            if(t.hits>=4&&center-t.emitted>=1.) {
                out.push_back({Detection::power,center,peak.hz,peak.db});t.emitted=center;
            }
        }
    }
};

// A finite, anti-aliasing polyphase resampler. Its centered filter delays
// delivery, while the output clock retains the input sample's original time.
class Resampler {
    static constexpr int taps=128, phases=256, ring_size=256;
    int input_rate_=0;
    std::int64_t input_count_=0, output_count_=0;
    std::array<float,ring_size> ring_{};
    std::vector<std::array<float,taps>> weights_;
public:
    void reset(int input_rate) {
        input_rate_=input_rate;input_count_=output_count_=0;ring_.fill(0);
        weights_.clear();
        if(input_rate==rate)return;
        weights_.resize(phases);
        const double cutoff=.92*rate/input_rate;
        for(int p=0;p<phases;++p) {
            double sum=0,frac=double(p)/phases;
            for(int j=0;j<taps;++j) {
                double x=(j-63)-frac;
                double sinc=std::abs(x)<1e-10?cutoff:std::sin(std::numbers::pi*cutoff*x)/(std::numbers::pi*x);
                double win=std::abs(x)>=64?0:.5+.5*std::cos(std::numbers::pi*x/64);
                weights_[p][j]=static_cast<float>(sinc*win);sum+=sinc*win;
            }
            for(auto& w:weights_[p])w=static_cast<float>(w/sum);
        }
    }
    template<class Callback> void push(float x,Callback&& callback) {
        if(!std::isfinite(x))x=0;
        if(input_rate_==rate){callback(x,output_count_++);return;}
        const auto index=input_count_++;
        ring_[static_cast<std::size_t>(index%ring_size)]=x;
        while(true) {
            const double pos=double(output_count_)*input_rate_/rate;
            auto base=static_cast<std::int64_t>(pos);
            if(base+64>index)break;
            int phase=std::clamp(static_cast<int>((pos-base)*phases),0,phases-1);
            double y=0;
            for(int j=0;j<taps;++j) {
                auto k=base+j-63;
                if(k>=0)y+=ring_[static_cast<std::size_t>(k%ring_size)]*weights_[phase][j];
            }
            callback(static_cast<float>(y),output_count_++);
        }
    }
};

}

namespace {
class CenterEstimator {
    struct Half {
        std::complex<double> phase{};
        double weight=0,frequency=0,frequency2=0,amplitude=0;
        std::array<double,rate/2> phase_steps{};
        unsigned count=0,phase_count=0;
        unsigned first_count=0;
        double first_sum=0.;
        void clear() {
            phase={};weight=frequency=frequency2=amplitude=0;count=phase_count=0;
            first_count=0;first_sum=0.;
        }
        // Center displacement between consecutive quarters of a second.
        double motion() const {
            if(first_count<150||count-first_count<150)return NAN;
            return first_sum/first_count-(frequency-first_sum)/(count-first_count);
        }
    };
    CenterProbe mode_=CenterProbe::off;
    std::complex<float> previous_{};
    bool have_previous_=false;
    double start_=0;
    unsigned samples_=0;
    std::array<Half,2> halves_{};
    std::array<std::complex<float>,rate> audio_{};

    void suppress_line() {
        // A narrow stationary interferer can dominate an otherwise valid
        // modulated source. Find a coherent line independently of the
        // requested center and remove only a dominant, full-visit sinusoid.
        constexpr std::size_t size=8192;
        std::array<std::complex<double>,size> bins{};
        static const auto twiddle=[] {
            std::array<std::complex<double>,size/2> result{};
            for(std::size_t i=0;i<result.size();++i)result[i]=std::polar(1.,-tau*i/size);
            return result;
        }();
        double energy=0;
        for(unsigned i=0;i<audio_.size();++i) {
            energy+=std::norm(audio_[i]);
            bins[i]=std::complex<double>(audio_[i])*(.5-.5*std::cos(tau*i/(rate-1)));
        }
        if(energy<=0)return;
        transform(bins,twiddle);
        const unsigned low=650*size/rate,high=2350*size/rate;
        unsigned peak=low;
        for(unsigned i=low+1;i<=high;++i)if(std::norm(bins[i])>std::norm(bins[peak]))peak=i;
        const auto power=[&](unsigned i){return std::log(std::max(1e-30,std::norm(bins[i])));};
        const double a=power(peak-1),b=power(peak),c=power(peak+1);
        const double curvature=a-2*b+c;
        if(curvature>=-1e-12)return;
        const double delta=std::clamp(.5*(a-c)/curvature,-.5,.5);
        const double frequency=(peak+delta)*rate/size;
        std::complex<double> line{};
        const auto step=std::polar(1.,-tau*frequency/rate);
        std::complex<double> phase{1.,0.};
        for(const auto z:audio_){line+=std::complex<double>(z)*phase;phase*=step;}
        line/=rate;
        if(std::norm(line)*rate<.40*energy)return;
        phase={1.,0.};
        for(auto& z:audio_){z-=std::complex<float>(line*std::conj(phase));phase*=step;}
    }

    static std::optional<double> bpsk_frequency(const Half& h) {
        if(h.count<300||h.weight<=0||std::abs(h.phase)/h.weight<.75)return {};
        double f=std::arg(h.phase)*rate/(4*std::numbers::pi);
        if(f<0)f+=4000.;
        if(f<700||f>2300)return {};
        // A carrier-independent phase discriminator is needed. The wrapped
        // phase of a clean BPSK reversal varies with carrier frequency and
        // may be less than 2.2 rad above 1.1 kHz. Remove the carrier phase
        // estimated from the squared signal, then count π reversals.
        const double carrier_phase=2*std::numbers::pi*f/rate;
        unsigned flips=0;
        for(unsigned i=0;i<h.phase_count;++i)
            if(std::abs(std::remainder(h.phase_steps[i]-carrier_phase,2*std::numbers::pi))>1.8)
                ++flips;
        if(flips<20)return {};
        return f;
    }
    static std::optional<double> fm_frequency(const Half& h) {
        if(h.count<300||h.amplitude<.015||h.weight<=0||std::abs(h.phase)/h.weight<.85)return {};
        const double mean=h.frequency/h.count;
        const auto shift=h.motion();
        if(!std::isfinite(shift))return {};
        // Removing the between-quarter variation avoids mistaking a fast
        // unmodulated Doppler sweep for FM deviation.
        const double ratio=double(h.first_count)/h.count;
        const double variance=std::max(0.,h.frequency2/h.count-mean*mean-ratio*(1.-ratio)*shift*shift);
        const double deviation=std::sqrt(variance);
        if(mean<700||mean>2300||deviation<20||deviation>900)return {};
        return mean;
    }
public:
    void reset(CenterProbe mode=CenterProbe::off) {
        mode_=mode;previous_={};have_previous_=false;start_=0;samples_=0;
        for(auto& half:halves_)half.clear();
    }
    std::optional<Detection> push(std::complex<float> z,double utc,CenterProbe mode) {
        if(mode!=mode_)reset(mode);
        if(mode==CenterProbe::off)return {};
        if(!std::isfinite(utc)||!std::isfinite(z.real())||!std::isfinite(z.imag())) {
            reset(mode);return {};
        }
        if(!samples_)start_=utc;
        audio_[samples_++]=z;
        if(samples_<audio_.size())return {};
        suppress_line();
        have_previous_=false;
        for(unsigned i=0;i<audio_.size();++i) {
            z=audio_[i];
            auto& h=halves_[std::min(1u,i/static_cast<unsigned>(rate/2))];
            if(have_previous_) {
                const std::complex<double> a{z.real(),z.imag()},b{previous_.real(),previous_.imag()};
                const double amp=std::abs(a)*std::abs(b);
                if(amp>1e-5) {
                    const auto delta=a*std::conj(b);
                    const double phase=std::arg(delta);
                    if(mode==CenterProbe::bpsk) {
                        const auto squared=delta*delta;
                        const double norm=std::abs(squared);
                        // Ignore ill-defined phase at shaped symbol zeros.
                        if(norm>0) {h.phase+=amp*squared/norm;h.weight+=amp;}
                        if(h.phase_count<h.phase_steps.size())h.phase_steps[h.phase_count++]=phase;
                        ++h.count;
                    } else {
                        h.phase+=delta;h.weight+=amp;
                        const double f=phase*rate/(2*std::numbers::pi);
                        if(f>=300&&f<=3200) {
                            h.frequency+=f;h.frequency2+=f*f;h.amplitude+=amp;++h.count;
                            if(i%(rate/2)<rate/4){h.first_sum+=f;++h.first_count;}
                        }
                    }
                }
            }
            previous_=z;have_previous_=true;
        }
        const auto f0=mode==CenterProbe::bpsk?bpsk_frequency(halves_[0]):fm_frequency(halves_[0]);
        const auto f1=mode==CenterProbe::bpsk?bpsk_frequency(halves_[1]):fm_frequency(halves_[1]);
        std::optional<Detection> event;
        // A blind UHF visit can see well over 70 Hz/s at culmination.
        // Admit fast downward motion only if both halves independently
        // show the expected slope. A sudden tone change is not an arc.
        const auto consistent=[&](double drop) {
            if(mode==CenterProbe::bpsk)return std::abs(drop)<8.;
            if(std::abs(drop)<35.)return true;
            return drop>=35.&&drop<=110.&&std::abs(halves_[0].motion()-drop*.5)<10.&&
                   std::abs(halves_[1].motion()-drop*.5)<10.;
        };
        if(f0&&f1&&consistent(*f0-*f1)) {
            Detection d{Detection::power,start_+.5,(*f0+*f1)*.5,0.};
            d.center_probe=mode;event=d;
        }
        // Non-overlapping one-second blocks keep storage and estimator
        // delay bounded regardless of the capture callback block sizes.
        samples_=0;start_=utc;
        for(auto& half:halves_)half.clear();
        return event;
    }
};
}

struct Detector::Impl {
    struct Bank {
        double origin,offset,phase=0;
        int count=0, length;
        std::vector<float> offsets,input_offsets;
        std::vector<std::complex<float>> received;
        legacy::FtxBrowser browser;
        std::unique_ptr<legacy::FtxBrowser> replay;
        int cursor=0;
        Bank(Impl& owner,double start,double slope,double center,int duration)
            : origin(start),offset(-center*slope),length(duration),
              browser(false,callback(owner,false),true,false) {
            offsets.reserve(bank_length);received.reserve(bank_length);
        }
        legacy::FtxBrowser::GridCallback callback(Impl& owner,bool historical) {
            return [this,&owner,historical](legacy::Config config,std::string_view text,std::int64_t start_sample,bool standard_grid) {
                  if(historical) {
                      // Back to the real bank's time axis for UTC, offset
                      // lookup and fitting. Never accept a padded start.
                      start_sample-=hilbert_delay;
                      if(start_sample<0)return;
                  }
                  const int duration=config.mode==legacy::Mode::ft4?40320:101120;
                  auto mid=start_sample+duration/2;
                  if(mid<0||mid>=static_cast<std::int64_t>(offsets.size()))return;
                  auto kind=config.mode==legacy::Mode::ft4?Detection::ft4:Detection::ft8;
                  std::optional<Site> qth;
                  if(standard_grid && text.size()>=5 && text[text.size()-5]==' ') {
                      const auto grid=text.substr(text.size()-4);
                      if(grid!="RR73" && grid[0]>='A' && grid[0]<='R' && grid[1]>='A' && grid[1]<='R' &&
                         grid[2]>='0' && grid[2]<='9' && grid[3]>='0' && grid[3]<='9') {
                          qth=Site{-90.+10*(grid[1]-'A')+(grid[3]-'0')+.5,
                                   -180.+20*(grid[0]-'A')+2*(grid[2]-'0')+1.,0};
                      }
                  }
                  Detection event{kind,origin+double(mid)/rate,config.carrier_hz+offsets[static_cast<std::size_t>(mid)],
                              std::numeric_limits<double>::quiet_NaN(),qth};
                  event.ft_intensive=historical;
                  // Preserve decoded text for display only. The decoder may
                  // also return a descriptive placeholder for an unsupported
                  // frame type, which is not an over-the-air message.
                  if(!text.empty()&&text.size()<=37&&text!="[unsupported format]"&&
                     std::all_of(text.begin(),text.end(),[](unsigned char c){return c>=32&&c<=126;}))
                      event.text=std::string(text);
                  if(owner.already_seen(event))return;
                  if(const auto fit=fit_track(received,offsets,input_offsets,start_sample,config,text,standard_grid)) {
                      event.level=fit->level;
                      if(fit->track) {
                          event.track=fit->track;event.audio_hz=fit->frequency;
                          event.utc=origin+fit->midpoint_samples/rate;
                      }
                  }
                  owner.emit(event);
            };
        }
        void replay_step(Impl& owner) {
            if(cursor>=count)return;
            // Reuse the exact real component supplied to live search. Never
            // reconstruct phase from the current slope or current radio dial.
            if(!replay) {
                replay=std::make_unique<legacy::FtxBrowser>(true,callback(owner,true),false,false);
                // The first analytic sample is centered 31 samples into
                // the capture. Align the replay grid to the input clock
                // so it need not repeat the live bank's timing blind spots.
                // Every subsequent bank starts an integer 15 s later.
                constexpr std::array<float,hilbert_delay> prefill{};
                replay->push(prefill);
            }
            std::array<float,384> part;
            const int n=std::min(count-cursor,static_cast<int>(part.size()));
            for(int i=0;i<n;++i)part[i]=received[static_cast<std::size_t>(cursor+i)].real();
            replay->push(std::span<const float>(part).first(n));
            cursor+=n;
        }
        void push(std::complex<float> z,double slope,double input_shift) {
            offsets.push_back(static_cast<float>(offset));
            // Most simulation banks never translate input audio. Materialize
            // this history only if a physical-to-virtual shift is introduced.
            if(input_shift!=0||!input_offsets.empty()) {
                if(input_offsets.empty()) {input_offsets.reserve(bank_length);input_offsets.resize(count,0);}
                input_offsets.push_back(static_cast<float>(input_shift));
            }
            auto v=z*std::polar(1.f,static_cast<float>(-phase));
            received.push_back(v);
            phase=std::remainder(phase+tau*(offset+.5*slope/rate)/rate,tau);
            offset+=slope/rate;
            ++count;
            float real=v.real();browser.push(std::span<const float>(&real,1));
        }
    };
    Resampler resampler;
    Analytic analytic;
    Spectrum spectrum;
    std::array<std::unique_ptr<Bank>,2> banks;
    bool banks_started=false,intensive=false;
    std::unique_ptr<detail::BeaconCw> cw;
    CenterEstimator center;
    CenterProbe center_probe=CenterProbe::off;
    // Keep frequent power-track updates from evicting a live FT decode
    // before the history cursor reaches that same burst.
    std::deque<Detection> recent,ft_recent;
    std::vector<Detection>* output=nullptr;
    int input_rate=0;
    double epoch=0, mix_phase=0;
    std::int64_t input_count=0;
    void reset() {
        input_rate=0;input_count=0;mix_phase=0;banks_started=false;analytic.reset();spectrum.reset();recent.clear();
        ft_recent.clear();
        center.reset();center_probe=CenterProbe::off;
        for(auto& bank:banks)bank.reset();
        cw.reset();
    }
    bool already_seen(const Detection& d) const {
        const bool ft=d.kind==Detection::ft4||d.kind==Detection::ft8;
        const auto& stream=ft?ft_recent:recent;
        return std::any_of(stream.begin(),stream.end(),[&](const auto& old) {
            return old.kind==d.kind&&std::abs(old.utc-d.utc)<1.0&&std::abs(old.audio_hz-d.audio_hz)<20.&&
                (!ft||old.text==d.text);
        });
    }
    void emit(Detection d) {
        auto& stream=d.kind==Detection::ft4||d.kind==Detection::ft8?ft_recent:recent;
        while(!stream.empty()&&d.utc-stream.front().utc>40)stream.pop_front();
        if(already_seen(d))return;
        stream.push_back(d);
        if(stream.size()>256)stream.pop_front();
        if(output&&output->size()<256)output->push_back(std::move(d));
    }
    void sample(float x,std::int64_t index,double slope,double offset,double offset_rate,double offset_epoch,
                double beacon_audio_hz,CenterProbe probe) {
        const double t=epoch+double(index)/rate;
        std::complex<float> z;
        if(!analytic.push(x,z))return;
        const double at=t-double(hilbert_delay)/rate;
        // The analytic representation permits either sign of frequency shift
        // without introducing the image of a real-valued mixer.
        const double shift=offset+offset_rate*(at-offset_epoch);
        z*=std::polar(1.f,static_cast<float>(mix_phase));
        mix_phase=std::remainder(mix_phase+tau*(shift+.5*offset_rate/rate)/rate,tau);
        std::vector<Detection> power;
        spectrum.push(z,at,slope,power);
        if(probe==CenterProbe::off) {
            if(cw)cw->push(z,at,beacon_audio_hz+slope*(at-offset_epoch),power);
            for(auto& d:power)emit(std::move(d));
        } else if(auto d=center.push(z,at,probe))emit(std::move(*d));
        if(probe!=CenterProbe::off)return;
        if(cw)return;
        // Alternate overlapping 30-second decoders. Each corrects a separate
        // interval around its midpoint so that baseband stays near its origin.
        if(!banks_started) {
            // At zero initial slope both banks would ingest identical audio
            // on the same clock until the first staggered restart.
            if(slope!=0)banks[0]=std::make_unique<Bank>(*this,at,slope,7.5,bank_step);
            banks[1]=std::make_unique<Bank>(*this,at,slope,15,bank_length);
            banks_started=true;
        }
        if(!banks[0]&&banks[1]->count==bank_step)
            banks[0]=std::make_unique<Bank>(*this,at,slope,15,bank_length);
        for(auto& bank:banks)if(bank&&bank->count>=bank->length)
            bank=std::make_unique<Bank>(*this,at,slope,15,bank_length);
        for(auto& bank:banks)if(bank)bank->push(z,slope,shift);
    }
};
Detector::Detector():impl_(std::make_unique<Impl>()){}
Detector::~Detector()=default;
void Detector::reset(){impl_->reset();}
void Detector::set_ft_intensive(bool enabled) {
    if(enabled==impl_->intensive)return;
    impl_->intensive=enabled;
    if(!enabled)for(auto& bank:impl_->banks)if(bank) {
        bank->replay.reset();
        bank->cursor=0;
    }
}
bool Detector::ft_pending() const {
    return impl_->intensive&&std::ranges::any_of(impl_->banks,[](const auto& bank) {
        return bank&&bank->cursor<bank->count;
    });
}
std::vector<Detection> Detector::replay_ft() {
    std::vector<Detection> out;
    if(!impl_->intensive)return out;
    impl_->output=&out;
    for(auto& bank:impl_->banks)if(bank)bank->replay_step(*impl_);
    impl_->output=nullptr;
    return out;
}
std::vector<SpectrumRow> Detector::take_spectrum(){return impl_->spectrum.take_rows();}
std::vector<Detection> Detector::push(std::span<const float> samples,int sample_rate,double first_utc,double slope_hz_s,double offset_hz,double offset_rate_hz_s,double beacon_audio_hz,CenterProbe probe) {
    std::vector<Detection> out;
    if(!std::isfinite(beacon_audio_hz)||std::abs(beacon_audio_hz)>4000||sample_rate<rate||sample_rate>192000||!std::isfinite(first_utc)||!std::isfinite(slope_hz_s)||std::abs(slope_hz_s)>1000||
       !std::isfinite(offset_hz)||std::abs(offset_hz)>=4000||
       !std::isfinite(offset_rate_hz_s)||std::abs(offset_rate_hz_s)>2000||
       (probe!=CenterProbe::off&&probe!=CenterProbe::bpsk&&probe!=CenterProbe::fm)) {
        impl_->reset();return out;
    }
    if(samples.empty())return out;
    const double expected=impl_->epoch+double(impl_->input_count)/sample_rate;
    if(impl_->center_probe!=probe||bool(impl_->cw)!=(beacon_audio_hz!=0)||
       impl_->input_rate!=sample_rate||std::abs(first_utc-expected)>std::max(.001,2./sample_rate)) {
        impl_->reset();impl_->center_probe=probe;impl_->center.reset(probe);
        impl_->input_rate=sample_rate;impl_->epoch=first_utc;impl_->resampler.reset(sample_rate);
    }
    if(beacon_audio_hz!=0&&!impl_->cw)impl_->cw=std::make_unique<detail::BeaconCw>();
    impl_->output=&out;
    for(float x:samples) {
        impl_->resampler.push(x,[&](float value,std::int64_t index){impl_->sample(value,index,slope_hz_s,offset_hz,offset_rate_hz_s,first_utc,beacon_audio_hz,probe);});
        ++impl_->input_count;
    }
    impl_->output=nullptr;
    return out;
}
}
