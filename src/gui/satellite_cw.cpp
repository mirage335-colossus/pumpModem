#include "satellite_cw.hpp"
#include "datapump/legacy/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

namespace datapump::satellite::detail {
namespace {
using Complex=std::complex<double>;
constexpr double tau=2*std::numbers::pi, rate=8000.;
constexpr int fft_size=1024, hop=512, history_size=16384;
constexpr int block=80, averages=4;
Complex turn(double cycles) {return std::polar(1.,tau*cycles);}

// Fixed-size radix-two transform. The search runs once per 64 ms.
struct Spectrum {
    std::array<Complex,fft_size> data{};
    std::array<Complex,fft_size/2> roots{};
    std::array<double,fft_size> window{},power{};
    Spectrum() {
        for(int i=0;i<fft_size;++i)window[i]=.5-.5*std::cos(tau*i/fft_size);
        for(int i=0;i<fft_size/2;++i)roots[i]=turn(-double(i)/fft_size);
    }
    void transform() {
        for(int i=1,j=0;i<fft_size;++i) {
            int bit=fft_size/2;
            for(;j&bit;bit>>=1)j^=bit;
            j^=bit;
            if(i<j)std::swap(data[i],data[j]);
        }
        for(int len=2;len<=fft_size;len*=2)
            for(int i=0;i<fft_size;i+=len)
                for(int j=0;j<len/2;++j) {
                    const auto a=data[i+j],b=data[i+j+len/2]*roots[j*fft_size/len];
                    data[i+j]=a+b;data[i+j+len/2]=a-b;
                }
    }
};
}

struct BeaconCw::Impl {
    Spectrum spectrum;
    std::array<Complex,history_size> history{};
    std::array<double,history_size> expected_history{};
    std::array<Complex,averages> sums{};
    std::array<float,block> audio{};
    std::unique_ptr<legacy::Receiver> receiver;
    std::string words;
    struct Mark {double utc,hz,quality;};
    Mark last_mark{};
    std::int64_t count=0, receiver_first=0;
    int since_fft=0, sum_index=0, audio_index=0, votes=0;
    int coherent_count=0;
    double last_utc=0, last_expected=0, residual=0, candidate=0;
    double noise=0, peak=0, quality=0, last_evidence=0, block_utc=0, block_expected=0;
    Complex predicted_phase{1,0}, predicted_step{1,0}, residual_phase{1,0}, residual_step{1,0};
    Complex sum{};
    bool locked=false, noisy_acquisition=false;
    unsigned frames=0;
    std::vector<Detection>* output=nullptr;

    void reset() {
        count=since_fft=sum_index=audio_index=votes=coherent_count=0;
        last_utc=last_expected=residual=candidate=noise=peak=quality=last_evidence=0;
        predicted_phase=predicted_step=residual_phase=residual_step={1,0};
        sum={};sums.fill({});history.fill({});spectrum.power.fill(0);
        locked=false;frames=0;words.clear();receiver.reset();output=nullptr;
    }
    void word_boundary() {
        // Legacy normally waits for the next decoded character before
        // delivering a separator. A beacon may remain quiet after its ID.
        // Commit at most once, even if a separator arrives later.
        if(words.empty()||words.back()==' ')return;
        const auto start=words.find_last_of(' ')+1;
        const auto token=std::string_view(words).substr(start);
        if(output&&token.size()>=4&&
           token.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==token.npos&&
           token.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=token.npos) {
            Detection event{Detection::cw,last_mark.utc,last_mark.hz,last_mark.quality};
            event.text=words;
            output->push_back(std::move(event));
            // Never tag a later unrelated word with a previous identifier.
            words.clear();
            return;
        }
        words.push_back(' ');
        if(words.size()>=24)words.clear();
    }
    void start_receiver() {
        words.clear();
        receiver=std::make_unique<legacy::Receiver>(legacy::Config{legacy::Mode::morse,700,1},
            [this](std::string_view text) {
                if(!receiver||!receiver->morse_observation().supported)return;
                for(char c:text) {
                    if(c==' '||c=='\n') {
                        word_boundary();
                        if(c=='\n')words.clear();
                    } else {
                        // The separator callback can already refer to the
                        // next word. Save the current character's own end.
                        const auto mark=receiver->morse_observation().sample_end;
                        const auto index=receiver_first+static_cast<std::int64_t>(mark)-block*averages/2;
                        double utc=block_utc,expected=block_expected;
                        if(index>=0&&index<count&&count-index<=history_size) {
                            utc=last_utc+double(index-(count-1))/rate;
                            expected=expected_history[index&(history_size-1)];
                        }
                        last_mark={utc,expected+residual,quality};
                        if(words.size()>=24)words.clear();
                        // Retain a break for punctuation rather than joining
                        // two fragments into a spurious identifier.
                        words.push_back((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='/'?c:'?');
                    }
                }
                if(words.size()>=24)words.clear();
            });
    }
    void demod(Complex z,double t,double expected) {
        // A 40 ms coherent average preserves ordinary Morse element timing.
        sum+=z*residual_phase;
        residual_phase*=residual_step;
        if(++coherent_count<block)return;
        coherent_count=0;
        sums[sum_index]=sum;sum={};
        sum_index=(sum_index+1)%averages;
        Complex average{};
        for(auto v:sums)average+=v;
        const double amplitude=std::abs(average)/(block*averages);
        // Strong carriers allow a responsive envelope and a measured noise
        // floor. On weak acquisition, retain the retrospectively calibrated
        // peak much longer so individual marks do not move their own threshold.
        peak=std::max(amplitude,peak*(noisy_acquisition ? .9999 : .998));
        const double gate=noisy_acquisition ? .35*peak : std::max(.23*peak,1.8*noise);
        const float level=static_cast<float>(std::clamp(10*(amplitude-gate),0.,.92));
        block_utc=t-(averages*block/2)/rate;
        block_expected=expected;
        for(int i=0;i<block;++i)audio[i]=level*static_cast<float>(std::sin(tau*700*i/rate));
        receiver->push(audio);
        const auto observation=receiver->morse_observation();
        if(observation.supported&&observation.word_gap)word_boundary();
    }
    void search(double t,double expected) {
        // The FFT is over the predicted-frequency-demodulated signal. A
        // constant residual appears as a line in the bounded ±500 Hz range.
        for(int i=0;i<fft_size;++i) {
            const int pos=(count-fft_size+i)&(history_size-1);
            spectrum.data[i]=history[pos]*spectrum.window[i];
        }
        spectrum.transform();
        constexpr int bound=64;
        std::array<double,2*bound+1> floor{};
        for(int k=-bound;k<=bound;++k) {
            const int bin=(k+fft_size)%fft_size;
            const double p=std::norm(spectrum.data[bin]);
            spectrum.power[bin]=frames?.80*spectrum.power[bin]+.20*p:p;
            floor[k+bound]=spectrum.power[bin];
        }
        frames=std::min(frames+1,4u);
        auto middle=floor.begin()+floor.size()/2;
        std::nth_element(floor.begin(),middle,floor.end());
        const double median=std::max(*middle,1e-20);
        int best=0;
        for(int k=-bound+1;k<bound;++k) {
            int b=(k+fft_size)%fft_size;
            if(spectrum.power[b]>spectrum.power[(best+fft_size)%fft_size])best=k;
        }
        int b=(best+fft_size)%fft_size;
        const double p=spectrum.power[b];
        const double a=std::log(std::max(spectrum.power[(b+fft_size-1)%fft_size],1e-20));
        const double m=std::log(std::max(p,1e-20));
        const double c=std::log(std::max(spectrum.power[(b+1)%fft_size],1e-20));
        const double denominator=a-2*m+c;
        const double delta=denominator!=0?std::clamp(.5*(a-c)/denominator,-.5,.5):0;
        const double hz=(best+delta)*rate/fft_size;
        quality=10*std::log10(std::max(p/median,1e-20));
        noise=std::sqrt(median/(.69314718056*(3.*fft_size/8)*block*averages));
        const bool strong=frames>=4 && quality>=9 && p>1e-12 && std::abs(hz)<500;
        if(!strong) {votes=0;return;}
        if(votes && std::abs(hz-candidate)<16)++votes;
        else votes=1;
        candidate=hz;
        if(!locked&&votes>=3) {
            locked=true;
            // Freeze the acquisition regime during this lock. A peak-to-
            // median spectral ratio below 18 dB gives a noisy instantaneous
            // floor estimate, so use a long-held envelope instead.
            noisy_acquisition=quality<18;
            residual=candidate;residual_step=turn(-residual/rate);
            residual_phase={1,0};peak=0;sums.fill({});sum={};
            coherent_count=sum_index=0;
            start_receiver();
            const int n=static_cast<int>(std::min(count,std::int64_t(history_size)));
            receiver_first=count-n;
            // Calibrate the envelope using the retrospective carrier, before
            // feeding the first mark to the timing estimator.
            Complex ph{1,0},acc{};
            for(int i=0;i<n;++i) {
                acc+=history[(count-n+i)&(history_size-1)]*ph;
                ph*=residual_step;
                if((i+1)%(block*averages)==0) {
                    peak=std::max(peak,std::abs(acc)/(block*averages));acc={};
                }
            }
            for(int i=0;i<n;++i)
                demod(history[(count-n+i)&(history_size-1)],t-(n-i)/rate,expected);
        } else if(locked && std::abs(hz-residual)<16) {
            residual=.85*residual+.15*hz;
            residual_step=turn(-residual/rate);
        }
        // Votes for a different line cannot renew this carrier's lock.
        // Otherwise a continuous interferer can strand the receiver after
        // it disappears, even while a new keyed carrier is clearly present.
        if(locked&&votes>=3&&std::abs(hz-residual)<16)last_evidence=t;
    }
    void push(std::complex<float> sample,double utc,double expected,std::vector<Detection>& out) {
        if(!std::isfinite(utc)||!std::isfinite(expected)||expected<200||expected>3800||
           !std::isfinite(sample.real())||!std::isfinite(sample.imag())) {reset();return;}
        if(count && (std::abs(utc-last_utc-1/rate)>.002 || std::abs(expected-last_expected)>100))reset();
        output=&out;
        if(count%block==0)predicted_step=turn(-expected/rate);
        const Complex z=Complex(sample)*predicted_phase;
        predicted_phase*=predicted_step;
        history[count&(history_size-1)]=z;
        expected_history[count&(history_size-1)]=expected;
        ++count;
        last_utc=utc;last_expected=expected;
        if(locked)demod(z,utc,expected);
        if(count>=fft_size&&++since_fft>=hop) {
            since_fft=0;
            search(utc,expected);
            if(locked&&last_evidence&&utc-last_evidence>4.) {
                locked=false;receiver.reset();words.clear();votes=0;last_evidence=0;
            }
        }
        output=nullptr;
    }
};

BeaconCw::BeaconCw():impl_(std::make_unique<Impl>()) {}
BeaconCw::~BeaconCw()=default;
void BeaconCw::reset(){impl_->reset();}
void BeaconCw::push(std::complex<float> sample,double utc,double expected_hz,std::vector<Detection>& out) {
    impl_->push(sample,utc,expected_hz,out);
}
}
