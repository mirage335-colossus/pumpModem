#include "datapump/virtual_radio/audio.hpp"
#include "datapump/virtual_radio/device.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

namespace datapump::virtual_radio {
namespace {
constexpr double uncertainty = 0.001;
constexpr double oscillator_slew_per_second = 0.001;
double clock_correction(const Endpoint& device, bool playback) {
    const double ppm=device.sample_clock_ppm();
    if(!std::isfinite(ppm)||std::abs(ppm)>audio::Resampler::maximum_rate_correction*1e6)
        throw Error("virtual station sample clock is outside the resampler correction range");
    const double fractional=ppm*1e-6;
    return playback?fractional:1./(1.+fractional)-1.;
}

void cancelled(std::stop_token stop) {
    if(stop.stop_requested()) throw Error("audio operation cancelled");
}
audio::StreamFormat format(std::uint32_t logical, const audio::Resampler& resampler, bool capture) {
    audio::StreamFormat result;
    result.logical_rate=logical;
    result.hardware_rate=sample_rate;
    result.usable_passband_hz=resampler.passband_hz();
    result.workspace_bytes=resampler.workspace_bytes()+block_size*sizeof(float);
    result.timing_quality=audio::TimingQuality::estimated;
    result.timing_uncertainty_seconds=uncertainty;
    result.capture_callback_may_block=capture;
    result.hardware_channels=1;
    return result;
}
}

void capture_audio(std::uint32_t rate, const audio::CaptureCallback& callback,
                   std::stop_token stop, audio::StreamFormatCallback on_format,
                   audio::Options options) {
    if(!callback) throw Error("capture callback is required");
    if(rate<64||rate>120000000) throw Error("invalid virtual capture rate");
    auto device=endpoint();
    if(!device) throw Error("virtual radio endpoint is no longer available");
    if(!device->begin_capture()) throw Error("virtual capture endpoint is unavailable");
    struct Close {std::shared_ptr<Endpoint> endpoint;~Close(){endpoint->end_capture();}} close{device};
    const double initial=clock_correction(*device,false);
    audio::Resampler converter(sample_rate,rate,true,options.resampling_band);
    converter.initialize_timing(0,initial);
    if(on_format) on_format(format(rate,converter,true));
    std::vector<float> pending;
    pending.reserve(block_size*2);
    std::vector<float> output(std::max<std::size_t>(4096,static_cast<std::size_t>(block_size*static_cast<double>(rate)/sample_rate)+64));
    std::vector<double> map;
    std::uint64_t sample_map_origin=0;
    std::optional<long double> previous_mapped_frame;
    const auto install_capture_map=[&] {
      if(options.capture_sample_map) {
        converter.set_output_transform([&](float sample,long double seconds,std::uint32_t) {
            const auto frame=seconds*sample_rate;
            if(!std::isfinite(frame)||frame<0||
               frame>=static_cast<long double>(std::numeric_limits<std::uint64_t>::max())||
               (previous_mapped_frame&&frame<=*previous_mapped_frame)||
               map.size()>=output.size())
                throw Error("invalid virtual capture source coordinate");
            if(map.empty())sample_map_origin=static_cast<std::uint64_t>(std::floor(frame));
            const auto offset=static_cast<double>(frame-sample_map_origin);
            if(!std::isfinite(offset)||offset<0)throw Error("invalid relative virtual capture coordinate");
            map.push_back(offset);
            previous_mapped_frame=frame;
            return sample;
        });
      }
    };
    install_capture_map();
    std::uint64_t output_frames=0, epoch=0;
    double epoch_utc=0;
    bool have_epoch=false;
    bool stream_end=false;
    const auto emit_capture=[&](std::size_t count,long double first_source_seconds,
                                double first_rate_correction)->bool {
        if(!count)return true;
        if(options.capture_sample_map) {
            if(map.size()!=count)throw Error("virtual capture sample map is incomplete");
            options.capture_sample_map({output_frames,sample_map_origin,sample_rate,map});
        }
        if(options.capture_timing) {
            audio::TimePrediction timing;
            timing.utc_seconds=static_cast<long double>(epoch_utc)+first_source_seconds;
            timing.seconds_per_frame=(1.+first_rate_correction)/rate;
            timing.quality=audio::TimingQuality::estimated;
            timing.uncertainty_seconds=uncertainty;
            timing.rate_uncertainty_fraction=0;
            timing.provider_uncertainty_floor_seconds=uncertainty;
            options.capture_timing(timing);
        }
        output_frames+=count;
        cancelled(stop);
        const bool keep=callback(std::span<const float>(output.data(),count));
        cancelled(stop);
        return keep;
    };
    while(true) {
        cancelled(stop);
        Samples input{};
        double utc=0;
        std::uint64_t block_epoch=0;
        if(!device->read(input,utc,block_epoch,stop)) {stream_end=true;break;}
        if(!std::isfinite(utc)||utc<0) throw Error("virtual capture returned an invalid timestamp");
        if(have_epoch&&block_epoch!=epoch) {
            if(options.capture_discontinuity) options.capture_discontinuity();
            const double correction=clock_correction(*device,false);
            converter=audio::Resampler(sample_rate,rate,true,options.resampling_band);
            converter.initialize_timing(0,correction);
            if(options.capture_sample_map) {
                map.clear();previous_mapped_frame.reset();sample_map_origin=0;
                install_capture_map();
            }
            pending.clear(); output_frames=0;
        }
        if(!have_epoch||block_epoch!=epoch) {
            epoch=block_epoch;epoch_utc=utc;have_epoch=true;
        }
        if(options.capture_monitor) options.capture_monitor(input,sample_rate);
        cancelled(stop);
        const double correction=clock_correction(*device,false);
        converter.set_rate_correction(correction,oscillator_slew_per_second);
        pending.insert(pending.end(),input.begin(),input.end());
        std::size_t consumed=0;
        while(consumed<pending.size()) {
            cancelled(stop);
            map.clear();
            const auto first_source_seconds=converter.source_seconds();
            const auto first_rate_correction=converter.rate_correction();
            const auto progress=converter.process(std::span<const float>(pending).subspan(consumed),output);
            consumed+=progress.consumed;
            if(!emit_capture(progress.produced,first_source_seconds,first_rate_correction))return;
            if(progress.consumed==0&&progress.produced==0) break;
        }
        if(consumed) pending.erase(pending.begin(),pending.begin()+static_cast<std::ptrdiff_t>(consumed));
        if(pending.size()>block_size*2) throw Error("virtual capture resampler stalled");
    }
    if(stream_end) {
        std::size_t consumed=0;
        while(!converter.finished()) {
            cancelled(stop);
            const double correction=clock_correction(*device,false);
            converter.set_rate_correction(correction,oscillator_slew_per_second);
            map.clear();
            const auto first_source_seconds=converter.source_seconds();
            const auto first_rate_correction=converter.rate_correction();
            const auto progress=converter.process(std::span<const float>(pending).subspan(consumed),output,true);
            consumed+=progress.consumed;
            if(!emit_capture(progress.produced,first_source_seconds,first_rate_correction))return;
            if(progress.consumed==0&&progress.produced==0) break;
        }
    }
}

void playback_audio(std::uint32_t rate, const audio::PlaybackCallback& next,
                    std::stop_token stop, audio::StreamFormatCallback on_format,
                    audio::ChannelMode channels, double gain, audio::Options options) {
    if(!next) throw Error("playback callback is required");
    if(rate<64||rate>120000000||!std::isfinite(gain)||gain<0||gain>16)
        throw Error("invalid virtual playback parameters");
    auto device=endpoint();
    if(!device) throw Error("virtual radio endpoint is no longer available");
    if(on_format) {
        audio::Resampler converter(rate,sample_rate,true,options.resampling_band);
        on_format(format(rate,converter,false));
    }
    // A keyed station owns the transmission source. Receiver-only activity
    // must not call a modem source callback or leak samples to the RF scene.
    if(!device->begin_playback())throw Error("virtual transceiver is not keyed or playback is busy");
    struct ReleasePlayback {
        Endpoint& station;
        ~ReleasePlayback(){station.end_playback();}
    } release{*device};
    double correction=clock_correction(*device,true);
    const auto playback_epoch=device->epoch();
    audio::Resampler converter(rate,sample_rate,true,options.resampling_band);
    converter.initialize_timing(0,correction);
    converter.set_output_gain(options.playback_output_gain);
    converter.set_output_transform(options.playback_output_transform);
    std::vector<float> input(block_size*2), converted(block_size*2);
    std::vector<float> pending;
    pending.reserve(block_size*3);
    std::vector<float> output_pending;
    output_pending.reserve(block_size*2);
    const auto write_full_blocks=[&] {
        std::size_t offset=0;
        while(output_pending.size()-offset>=block_size) {
            cancelled(stop);
            if(device->epoch()!=playback_epoch)
                throw Error("virtual transmission clock epoch changed during playback");
            if(!device->keyed())throw Error("virtual transmission stopped when PTT was released");
            Samples block{};
            std::copy_n(output_pending.begin()+static_cast<std::ptrdiff_t>(offset),block_size,block.begin());
            if(!device->write(block,stop))throw Error("virtual transmission endpoint closed");
            offset+=block_size;
        }
        if(offset)output_pending.erase(output_pending.begin(),output_pending.begin()+static_cast<std::ptrdiff_t>(offset));
    };
    bool done=false;
    while(!done) {
        cancelled(stop);
        if(device->epoch()!=playback_epoch)
            throw Error("virtual transmission clock epoch changed during playback");
        correction=clock_correction(*device,true);
        converter.set_rate_correction(correction,oscillator_slew_per_second);
        const auto count=next(input);
        if(device->epoch()!=playback_epoch)
            throw Error("virtual transmission clock epoch changed during playback");
        if(count>input.size()) throw Error("playback callback returned an invalid sample count");
        if(count==0) {done=true;break;}
        for(std::size_t i=0;i<count;++i) {
            float value=input[i];
            input[i]=static_cast<float>(value*gain*options.transmit_gain);
            if(!std::isfinite(input[i])) throw Error("nonfinite virtual transmit sample");
        }
        pending.insert(pending.end(),input.begin(),input.begin()+static_cast<std::ptrdiff_t>(count));
        std::size_t consumed=0;
        while(consumed<pending.size()) {
            cancelled(stop);
            const auto progress=converter.process(std::span<const float>(pending).subspan(consumed),converted);
            consumed+=progress.consumed;
            output_pending.insert(output_pending.end(),converted.begin(),converted.begin()+static_cast<std::ptrdiff_t>(progress.produced));
            write_full_blocks();
            if(progress.consumed==0&&progress.produced==0) break;
        }
        if(consumed) pending.erase(pending.begin(),pending.begin()+static_cast<std::ptrdiff_t>(consumed));
        if(pending.size()>input.size()*2) throw Error("virtual playback resampler stalled");
    }
    if(done) {
        std::size_t consumed=0;
        while(true) {
            cancelled(stop);
            if(device->epoch()!=playback_epoch)
                throw Error("virtual transmission clock epoch changed during playback");
            correction=clock_correction(*device,true);
            converter.set_rate_correction(correction,oscillator_slew_per_second);
            const auto progress=converter.process(std::span<const float>(pending).subspan(consumed),converted,true);
            consumed+=progress.consumed;
            output_pending.insert(output_pending.end(),converted.begin(),converted.begin()+static_cast<std::ptrdiff_t>(progress.produced));
            write_full_blocks();
            if(converter.finished()) break;
            if(progress.consumed==0&&progress.produced==0) break;
        }
    }
    if(!output_pending.empty()) {
        if(device->epoch()!=playback_epoch)
            throw Error("virtual transmission clock epoch changed during playback");
        if(!device->keyed())throw Error("virtual transmission stopped when PTT was released");
        Samples tail{};
        std::copy(output_pending.begin(),output_pending.end(),tail.begin());
        if(!device->write(tail,stop))throw Error("virtual transmission endpoint closed");
    }
    (void)channels;
}
}
