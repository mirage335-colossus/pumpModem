#pragma once
#include "datapump/audio.hpp"
namespace datapump::virtual_radio {
void capture_audio(std::uint32_t rate, const audio::CaptureCallback&, std::stop_token,
                   audio::StreamFormatCallback, audio::Options);
void playback_audio(std::uint32_t rate, const audio::PlaybackCallback&, std::stop_token,
                    audio::StreamFormatCallback, audio::ChannelMode, double gain, audio::Options);
}
