#include "audio_loopback.hpp"

#include "datapump/audio_output.hpp"
#include "datapump/execution.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/resampler.hpp"
#include "../search_fft.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace datapump::gui::audio_loopback {
namespace {
constexpr unsigned audio_rate=48000,practice_rate=8000;
// At the lowest selectable pitch (300 Hz) a 129-tap Blackman design has
// only 0.606 quadrature gain. 769 taps give 0.9998 at that same pitch.
constexpr std::size_t transform_size=4096,hilbert_length=769,overlap=hilbert_length-1;
constexpr std::size_t block_size=transform_size-overlap;
namespace fft=modem::detail::search_fft;
using Complex=std::complex<float>;

void quantize_capture(std::span<float> audio) {
    for(auto& sample:audio)
        sample=std::clamp(std::round(sample*32768.f),-32768.f,32767.f)/32768.f;
}
fast::SimulationSettings cable_settings() {
    const auto calibration=fast::audio_cable_calibration();
    fast::SimulationSettings settings;
    settings.front_end=fast::SimulationFrontEnd::measured_audio_cable;
    settings.noise_spectrum=fast::NoiseSpectrum::audio_cable;
    settings.transmit_watts=calibration.transmit_watts;
    settings.path_loss_db=calibration.path_loss_db;
    settings.noise_dbm_hz=calibration.noise_dbm_hz;
    return settings;
}

// A causal, windowed Hilbert transform. Retain the preceding input samples
// across blocks and delay the real component equally. Source compensates
// this processing delay before the channel sees either component.
class Analytic {
public:
    explicit Analytic(std::stop_token stop):plan_(transform_size,stop) {
        for(std::size_t n=0;n<hilbert_length;++n) {
            const auto k=static_cast<int>(n)-static_cast<int>(overlap/2);
            if(k&&k%2) {
                const double phase=2*std::numbers::pi*n/(hilbert_length-1);
                const double window=.42-.5*std::cos(phase)+.08*std::cos(2*phase);
                kernel_[n]=static_cast<float>(window*2/(std::numbers::pi*k));
            }
        }
        fft::fft(kernel_,false,plan_,stop);
    }
    void process(std::span<const float> input,std::span<Complex> output,std::stop_token stop) {
        // input is a complete block, including any final zero extension.
        std::copy(history_.begin(),history_.end(),work_.begin());
        std::copy(input.begin(),input.end(),work_.begin()+overlap);
        for(std::size_t i=0;i<block_size;++i)output[i]=work_[i+overlap/2];
        std::copy(input.end()-overlap,input.end(),history_.begin());
        fft::fft(work_,false,plan_,stop);
        for(std::size_t i=0;i<transform_size;++i)work_[i]*=kernel_[i];
        fft::fft(work_,true,plan_,stop);
        for(std::size_t i=0;i<block_size;++i)output[i].imag(work_[overlap+i].real());
    }
private:
    fft::FloatPlan plan_;
    std::array<Complex,transform_size> kernel_{},work_{};
    std::array<Complex,overlap> history_{};
};

// Produce bounded blocks of actual signed-16 DAC samples from the continuous
// 8 kHz stream. Keep both the converter and the analytic projection alive.
class Source {
public:
    Source(std::span<const float> pcm,bool spread,std::stop_token stop)
        :pcm_(pcm),up_(practice_rate,audio_rate),stop_(stop),
         remaining_(pcm.size()*(audio_rate/practice_rate)),skip_(spread?overlap/2:0) {
        if(spread)analytic_.emplace(stop);
    }
    std::size_t read(std::span<Complex> out) {
        if(stop_.stop_requested())return 0;
        std::size_t written=0;
        while(written<out.size()) {
            if(stop_.stop_requested())break;
            if(position_==count_) {
                fill();
                if(!count_)break;
            }
            const auto n=std::min(out.size()-written,count_-position_);
            std::copy_n(block_.begin()+position_,n,out.begin()+written);
            position_+=n;written+=n;
        }
        return written;
    }
private:
    void fill() {
        execution::checkpoint();
        position_=count_=0;
        if(!remaining_)return;
        std::array<float,block_size> real{};
        std::array<std::int16_t,block_size> s16{};
        std::size_t n=0;
        while(n<real.size()&&!up_.finished()&&!stop_.stop_requested()) {
            // Bound the amount of source held by the resampler as well.
            const auto take=std::min<std::size_t>(256,pcm_.size()-input_);
            const auto in=pcm_.subspan(input_,take);
            auto progress=up_.process(in,std::span(real).subspan(n),input_+take==pcm_.size());
            input_+=progress.consumed;n+=progress.produced;
            if(!progress.consumed&&!progress.produced&&!up_.finished())
                throw std::runtime_error("Morse playback conversion stalled");
        }
        if(stop_.stop_requested())return;
        if(n)dac_.pack_s16(std::span(real).first(n),std::span(s16).first(n),1,audio::ChannelMode::left_mono);
        for(std::size_t i=0;i<n;++i)real[i]=s16[i]/32768.f;
        if(analytic_) {
            analytic_->process(real,block_,stop_);
            // Zero-extend the converter on the final block, preserving the
            // exact DAC length. Physical delay and room tails come later.
            position_=std::exchange(skip_,0);
            count_=position_+std::min(remaining_,block_size-position_);
        } else {
            for(std::size_t i=0;i<n;++i)block_[i]={real[i],0};
            count_=n;
        }
        remaining_-=count_-position_;
    }
    std::span<const float> pcm_;
    audio::Resampler up_;
    audio::PlaybackOutput dac_{audio_rate};
    std::optional<Analytic> analytic_;
    std::stop_token stop_;
    std::array<Complex,block_size> block_{};
    std::size_t input_=0,position_=0,count_=0,remaining_,skip_;
};
}

// The fixed-clock, zero-spread cable has no propagation lookahead. The
// channel asks for source samples in blocks and can produce exactly the
// supplied count without treating the source as ended. Keeping all three
// converters alive preserves filter state and the noise process across pushes.
struct Cable::Impl {
    audio::Resampler up{practice_rate,audio_rate},down{audio_rate,practice_rate};
    audio::PlaybackOutput dac{audio_rate};
    std::array<float,1024> converted{},captured{},output{};
    std::array<std::int16_t,1024> s16{};
    std::array<Complex,1024> source_block{};
    std::span<const Complex> available;
    fast::SimulationChannel channel{fast::profile(fast::Channel::wire),cable_settings(),
        [this](std::span<Complex> out) {
            const auto n=std::min(out.size(),available.size());
            std::copy_n(available.begin(),n,out.begin());
            available=available.subspan(n);
            return n;
        }};

    void push(std::span<const float> pcm,const std::function<void(std::span<const float>)>& receive) {
        if(!receive)throw std::invalid_argument("A loopback receiver is required");
        while(!pcm.empty()) {
            // Bound both resampler work and the channel source block. The
            // latter must fit in a single channel pull.
            const auto part=pcm.first(std::min<std::size_t>(128,pcm.size()));
            const auto progress=up.process(part,converted);
            pcm=pcm.subspan(progress.consumed);
            if(!progress.consumed&&!progress.produced)
                throw std::runtime_error("Morse playback conversion stalled");
            const auto n=progress.produced;
            if(!n)continue;
            dac.pack_s16(std::span(converted).first(n),std::span(s16).first(n),1,audio::ChannelMode::left_mono);
            for(std::size_t i=0;i<n;++i)source_block[i]={s16[i]/32768.f,0};
            available=std::span(source_block).first(n);
            const auto count=channel.read(std::span(captured).first(n));
            if(count!=n||!available.empty())
                throw std::runtime_error("Continuous cable channel stopped");
            quantize_capture(std::span(captured).first(n));
            auto input=std::span<const float>(captured).first(n);
            while(!input.empty()) {
                const auto result=down.process(input,output);
                input=input.subspan(result.consumed);
                if(result.produced)receive(std::span(output).first(result.produced));
                if(!result.consumed&&!result.produced)
                    throw std::runtime_error("Morse capture conversion stalled");
            }
        }
    }
};
Cable::Cable():impl_(std::make_unique<Impl>()) {}
Cable::~Cable()=default;
void Cable::push(std::span<const float> pcm,const std::function<void(std::span<const float>)>& receive) {
    impl_->push(pcm,receive);
}

fast::SimulationReport simulate(std::span<const float> pcm,const fast::SimulationSettings& settings,
    const std::function<void(std::span<const float>,const fast::SimulationReport&)>& receive,std::stop_token stop) {
    if(!receive)throw std::invalid_argument("A loopback receiver is required");
    if(stop.stop_requested())return {};
    if(settings.baseband_ppm!=0.)
        throw std::invalid_argument("Practice loopback requires a fixed sample clock");
    const bool spread=settings.delay_ms>0||settings.doppler_hz>0;
    // The measured paths are defined at 48 kHz. The Fast profile supplies the
    // channel's sample rate and bounds, independently of the Morse waveform.
    const auto profile=!spread&&settings.front_end==fast::SimulationFrontEnd::measured_audio_cable?
        fast::profile(fast::Channel::wire):
        fast::resolve_snr_preset(fast::Channel::acoustic_short,22.,fast::channel_assumptions(settings)).profile;
    if(profile.sample_rate!=audio_rate)throw std::runtime_error("Audio loopback requires a 48 kHz channel");
    try {
        Source source(pcm,spread,stop);
        fast::SimulationChannel channel(profile,settings,[&](std::span<Complex> out){return source.read(out);});
        // The source already includes the Morse receiver's listening interval.
        // Process the entire physical tail, without adding a Fast modem's
        // separate end-of-message timeout to every simulated alphabet.
        const auto end=pcm.size()*(audio_rate/practice_rate)+channel.report().propagation_tail_samples;
        audio::Resampler down(audio_rate,practice_rate);
        std::array<float,1024> audio{};
        std::array<float,256> output{};
        while(!stop.stop_requested()) {
            execution::checkpoint();
            const auto left=end-channel.report().output_samples;
            const auto count=left?channel.read(std::span(audio).first(std::min<std::uint64_t>(audio.size(),left))):0;
            if(left&&count==0&&!stop.stop_requested())throw std::runtime_error("Truncated simulation channel");
            quantize_capture(std::span(audio).first(count));
            std::size_t consumed=0;
            do {
                if(stop.stop_requested())return channel.report();
                const auto progress=down.process(std::span(audio).first(count).subspan(consumed),output,count==0);
                consumed+=progress.consumed;
                if(progress.produced)receive(std::span(output).first(progress.produced),channel.report());
                if(!progress.consumed&&!progress.produced) {
                    if(!down.finished())throw std::runtime_error("Morse capture conversion stalled");
                    break;
                }
            } while(consumed<count||(count==0&&!down.finished()));
            if(!count)break;
        }
        return channel.report();
    } catch(...) {
        if(stop.stop_requested())return {};
        throw;
    }
}
}
