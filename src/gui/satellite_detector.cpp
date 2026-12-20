#include "datapump/satellite/detector.hpp"
#include "datapump/legacy/ftx.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <deque>
#include <limits>
#include <numbers>
#include <utility>

namespace datapump::satellite {
namespace {
constexpr int rate = 8000;
constexpr double tau = 2 * std::numbers::pi;
constexpr int fft_size = 1024;
constexpr int hilbert_delay = 31;
constexpr int bank_length = 30 * rate;
constexpr int bank_step = 15 * rate;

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
        for(int i=1,j=0;i<fft_size;++i) {
            int bit=fft_size>>1;
            for(;j&bit;bit>>=1)j^=bit;
            j^=bit;
            if(i<j)std::swap(data_[i],data_[j]);
        }
        for(int len=2;len<=fft_size;len*=2)
            for(int base=0;base<fft_size;base+=len)
                for(int j=0;j<len/2;++j) {
                    auto a=data_[base+j],b=data_[base+j+len/2]*twiddle_[j*(fft_size/len)];
                    data_[base+j]=a+b;data_[base+j+len/2]=a-b;
                }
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

class Analytic {
    std::array<float,63> ring_{};
    std::array<float,32> h_{};
    int count_=0;
    std::int64_t total_=0;
public:
    Analytic() {
        for(int k=1;k<=hilbert_delay;k+=2)
            h_[k]=static_cast<float>(2./(std::numbers::pi*k)*(.54+.46*std::cos(std::numbers::pi*k/32)));
    }
    void reset(){ring_.fill(0);count_=0;total_=0;}
    bool push(float x,std::complex<float>& result) {
        ring_[static_cast<std::size_t>(total_%63)]=x;++total_;
        if(count_<63)++count_;
        if(count_<63)return false;
        auto age=[&](int n){return ring_[static_cast<std::size_t>((total_-1-n)%63)];};
        float q=0;
        for(int k=1;k<=hilbert_delay;k+=2)q+=h_[k]*(age(hilbert_delay+k)-age(hilbert_delay-k));
        result={age(hilbert_delay),q};
        return true;
    }
};
}

struct Detector::Impl {
    struct Bank {
        double origin,offset,phase=0;
        int count=0, length;
        std::vector<float> offsets;
        legacy::FtxBrowser browser;
        Bank(Impl& owner,double start,double slope,double center,int duration)
            : origin(start),offset(-center*slope),length(duration),
              browser(false,[this,&owner](legacy::Config config,std::string_view text,std::int64_t start_sample,bool standard_grid) {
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
                  owner.emit({kind,origin+double(mid)/rate,config.carrier_hz+offsets[static_cast<std::size_t>(mid)],
                              std::numeric_limits<double>::quiet_NaN(),qth});
              },true) {offsets.reserve(bank_length);}
        void push(std::complex<float> z,double slope) {
            offsets.push_back(static_cast<float>(offset));
            auto v=z*std::polar(1.f,static_cast<float>(-phase));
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
    bool banks_started=false;
    std::deque<Detection> recent;
    std::vector<Detection>* output=nullptr;
    int input_rate=0;
    double epoch=0, mix_phase=0;
    std::int64_t input_count=0;
    void reset() {
        input_rate=0;input_count=0;mix_phase=0;banks_started=false;analytic.reset();spectrum.reset();recent.clear();
        for(auto& bank:banks)bank.reset();
    }
    void emit(Detection d) {
        while(!recent.empty()&&d.utc-recent.front().utc>40)recent.pop_front();
        if(std::any_of(recent.begin(),recent.end(),[&](auto old) {
            return old.kind==d.kind&&std::abs(old.utc-d.utc)<1.0&&std::abs(old.audio_hz-d.audio_hz)<20.;
        }))return;
        recent.push_back(d);
        if(recent.size()>256)recent.pop_front();
        if(output&&output->size()<256)output->push_back(d);
    }
    void sample(float x,std::int64_t index,double slope,double offset,double offset_rate,double offset_epoch) {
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
        for(auto d:power)emit(d);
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
        for(auto& bank:banks)if(bank)bank->push(z,slope);
    }
};
Detector::Detector():impl_(std::make_unique<Impl>()){}
Detector::~Detector()=default;
void Detector::reset(){impl_->reset();}
std::vector<SpectrumRow> Detector::take_spectrum(){return impl_->spectrum.take_rows();}
std::vector<Detection> Detector::push(std::span<const float> samples,int sample_rate,double first_utc,double slope_hz_s,double offset_hz,double offset_rate_hz_s) {
    std::vector<Detection> out;
    if(sample_rate<rate||sample_rate>192000||!std::isfinite(first_utc)||!std::isfinite(slope_hz_s)||std::abs(slope_hz_s)>1000||
       !std::isfinite(offset_hz)||std::abs(offset_hz)>=4000||
       !std::isfinite(offset_rate_hz_s)||std::abs(offset_rate_hz_s)>2000) {
        impl_->reset();return out;
    }
    if(samples.empty())return out;
    const double expected=impl_->epoch+double(impl_->input_count)/sample_rate;
    if(impl_->input_rate!=sample_rate||std::abs(first_utc-expected)>std::max(.001,2./sample_rate)) {
        impl_->reset();impl_->input_rate=sample_rate;impl_->epoch=first_utc;impl_->resampler.reset(sample_rate);
    }
    impl_->output=&out;
    for(float x:samples) {
        impl_->resampler.push(x,[&](float value,std::int64_t index){impl_->sample(value,index,slope_hz_s,offset_hz,offset_rate_hz_s,first_utc);});
        ++impl_->input_count;
    }
    impl_->output=nullptr;
    return out;
}
}
