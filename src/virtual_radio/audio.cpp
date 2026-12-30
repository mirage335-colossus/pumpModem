#include "datapump/virtual_radio/audio.hpp"
#include "datapump/virtual_radio/device.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace datapump::virtual_radio {
namespace {
constexpr double uncertainty = 0.001;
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
    audio::Resampler converter(sample_rate,rate,false,options.resampling_band);
    if(on_format) on_format(format(rate,converter,true));
    std::vector<float> pending;
    pending.reserve(block_size*2);
    std::vector<float> output(std::max<std::size_t>(4096,static_cast<std::size_t>(block_size*static_cast<double>(rate)/sample_rate)+64));
    std::vector<double> map;
    std::uint64_t output_frames=0, source_origin=0, epoch=0;
    double epoch_utc=0;
    bool have_epoch=false;
    bool stream_end=false;
    while(true) {
        cancelled(stop);
        Samples input{};
        double utc=0;
        std::uint64_t block_epoch=0;
        if(!device->read(input,utc,block_epoch,stop)) {stream_end=true;break;}
        if(!std::isfinite(utc)||utc<0) throw Error("virtual capture returned an invalid timestamp");
        if(have_epoch&&block_epoch!=epoch) {
            if(options.capture_discontinuity) options.capture_discontinuity();
            converter=audio::Resampler(sample_rate,rate,false,options.resampling_band);
            pending.clear(); output_frames=0; source_origin=0;
        }
        if(!have_epoch||block_epoch!=epoch) {
            epoch=block_epoch;epoch_utc=utc;have_epoch=true;
        }
        if(options.capture_monitor) options.capture_monitor(input,sample_rate);
        cancelled(stop);
        pending.insert(pending.end(),input.begin(),input.end());
        std::size_t consumed=0;
        while(consumed<pending.size()) {
            cancelled(stop);
            const auto progress=converter.process(std::span<const float>(pending).subspan(consumed),output);
            consumed+=progress.consumed;
            if(progress.produced) {
                const auto block=std::span<const float>(output.data(),progress.produced);
                if(options.capture_sample_map) {
                    map.resize(progress.produced);
                    const auto first=output_frames;
                    const auto source_start=static_cast<double>(first)*sample_rate/rate;
                    for(std::size_t i=0;i<map.size();++i) map[i]=source_start+static_cast<double>(i)*sample_rate/rate;
                    options.capture_sample_map({first,source_origin,sample_rate,map});
                }
                if(options.capture_timing) {
                    audio::TimePrediction timing;
                    timing.utc_seconds=static_cast<long double>(epoch_utc)+static_cast<long double>(output_frames)/rate;
                    timing.seconds_per_frame=1.0/rate;
                    timing.quality=audio::TimingQuality::estimated;
                    timing.uncertainty_seconds=uncertainty;
                    timing.rate_uncertainty_fraction=0;
                    timing.provider_uncertainty_floor_seconds=uncertainty;
                    options.capture_timing(timing);
                }
                output_frames+=progress.produced;
                cancelled(stop);
                const bool keep=callback(block);
                cancelled(stop);
                if(!keep) return;
            }
            if(progress.consumed==0&&progress.produced==0) break;
        }
        if(consumed) pending.erase(pending.begin(),pending.begin()+static_cast<std::ptrdiff_t>(consumed));
        if(pending.size()>block_size*2) throw Error("virtual capture resampler stalled");
    }
    if(stream_end) {
        std::size_t consumed=0;
        while(!converter.finished()) {
            cancelled(stop);
            const auto progress=converter.process(std::span<const float>(pending).subspan(consumed),output,true);
            consumed+=progress.consumed;
            if(progress.produced) {
                if(options.capture_sample_map) {
                    map.resize(progress.produced);
                    const auto first=output_frames;
                    const auto source_start=static_cast<double>(first)*sample_rate/rate;
                    for(std::size_t i=0;i<map.size();++i) map[i]=source_start+static_cast<double>(i)*sample_rate/rate;
                    options.capture_sample_map({first,source_origin,sample_rate,map});
                }
                if(options.capture_timing) {
                    audio::TimePrediction timing;
                    timing.utc_seconds=static_cast<long double>(epoch_utc)+static_cast<long double>(output_frames)/rate;
                    timing.seconds_per_frame=1.0/rate;
                    timing.quality=audio::TimingQuality::estimated;
                    timing.uncertainty_seconds=uncertainty;
                    timing.rate_uncertainty_fraction=0;
                    timing.provider_uncertainty_floor_seconds=uncertainty;
                    options.capture_timing(timing);
                }
                output_frames+=progress.produced;
                cancelled(stop);
                if(!callback(std::span<const float>(output.data(),progress.produced))) return;
            }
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
        audio::Resampler converter(rate,sample_rate,false,options.resampling_band);
        on_format(format(rate,converter,false));
    }
    // A keyed station owns the transmission source. Receiver-only activity
    // must not call a modem source callback or leak samples to the RF scene.
    if(!device->begin_playback())throw Error("virtual transceiver is not keyed or playback is busy");
    struct ReleasePlayback {
        Endpoint& station;
        ~ReleasePlayback(){station.end_playback();}
    } release{*device};
    audio::Resampler converter(rate,sample_rate,false,options.resampling_band);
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
        const auto count=next(input);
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
            const auto progress=converter.process(std::span<const float>(pending).subspan(consumed),converted,true);
            consumed+=progress.consumed;
            output_pending.insert(output_pending.end(),converted.begin(),converted.begin()+static_cast<std::ptrdiff_t>(progress.produced));
            write_full_blocks();
            if(converter.finished()) break;
            if(progress.consumed==0&&progress.produced==0) break;
        }
    }
    if(!output_pending.empty()) {
        if(!device->keyed())throw Error("virtual transmission stopped when PTT was released");
        Samples tail{};
        std::copy(output_pending.begin(),output_pending.end(),tail.begin());
        if(!device->write(tail,stop))throw Error("virtual transmission endpoint closed");
    }
    (void)channels;
}
}
