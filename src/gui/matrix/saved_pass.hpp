#pragma once

#include "satellite_link.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/recorded_capture.hpp"

#include <charconv>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace datapump::gui::matrix_ui {

struct SavedPass {
    matrix::CaptureReplay source;
    std::vector<matrix::ReceiveAlternative> calendars;
    matrix::ReceiveCalibration calibration;
};

// The recording declares a bounded, fixed-channel public UTC MFSK geometry.
// Receiver admission, address discovery and resource policy are reconstructed
// by this build. The opened manifest snapshot never supplies outcomes.
inline SavedPass saved_public_pass(const std::filesystem::path& directory) {
    std::string manifest;
    SavedPass pass{matrix::recorded_capture_source(directory,&manifest),{}, {}};
    std::istringstream input(manifest);
    std::string line,channel;
    if(!std::getline(input,line)||line!="DATAPUMP-MATRIX-CAPTURE 1")
        throw std::invalid_argument("Unsupported Matrix pass recording");
    bool public_manifest=false,payload_excluded=false;
    bool sample_correction=false,frequency_correction=false;
    std::optional<unsigned> calendar_count;
    std::vector<std::map<std::string,std::string>> records;
    for(unsigned lines=1;std::getline(input,line);++lines) {
        if(lines>=512||line.size()>8192)
            throw std::invalid_argument("Matrix pass settings exceed the supported limit");
        if(line.starts_with("sample_correction_ppm=")||line.starts_with("frequency_correction_hz=")) {
            const bool sample=line.starts_with("sample_correction_ppm=");
            bool& seen=sample?sample_correction:frequency_correction;
            const auto text=std::string_view(line).substr(line.find('=')+1);
            double value{};
            const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
            if(seen||parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(value)||
               std::abs(value)>(sample?200.:2000.))
                throw std::invalid_argument("Recorded Matrix calibration is unsupported");
            seen=true;
            (sample?pass.calibration.sample_ppm:pass.calibration.shift_hz)=value;
        } else if(line.starts_with("key_material=")) {
            if(public_manifest||line!="key_material=excluded")
                throw std::invalid_argument("Matrix replay requires a public pass recording");
            public_manifest=true;
        } else if(line.starts_with("receiver_payloads=")) {
            if(payload_excluded||line!="receiver_payloads=excluded")
                throw std::invalid_argument("Matrix pass settings contain unsupported content");
            payload_excluded=true;
        } else if(line.starts_with("satellite_channel=")) {
            if(!channel.empty())throw std::invalid_argument("Duplicate Matrix pass channel");
            channel=line.substr(18);
        } else if(line.starts_with("calendar_count=")) {
            const auto text=std::string_view(line).substr(15);
            unsigned value{};
            const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
            if(calendar_count||parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||
               !value||value>matrix::satellite_calendar_limit)
                throw std::invalid_argument("Unsupported Matrix pass calendar count");
            calendar_count=value;
        } else if(line.starts_with("calendar=")) {
            if(records.size()>=matrix::satellite_calendar_limit)
                throw std::invalid_argument("Matrix pass has too many receive calendars");
            std::map<std::string,std::string> values;
            std::istringstream words(line);
            for(std::string word;words>>word;) {
                const auto equal=word.find('=');
                if(equal==std::string::npos||!values.emplace(word.substr(0,equal),word.substr(equal+1)).second)
                    throw std::invalid_argument("Malformed Matrix pass calendar");
            }
            records.push_back(std::move(values));
        }
    }
    if(!input.eof()||!public_manifest||!payload_excluded||!sample_correction||!frequency_correction||
       !calendar_count||records.size()!=*calendar_count)
        throw std::invalid_argument("Matrix pass settings are incomplete");
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find_if(modes,[&](const auto& value) {
        if(value.matrix_receive_only()||value.geostationary())return false;
        try {return matrix::SatelliteChannel::scheduled(value.norad).text()==channel;}
        catch(const std::invalid_argument&) {return false;}
    });
    if(mode==modes.end())throw std::invalid_argument("Matrix pass satellite channel is unsupported");
    for(std::size_t i=0;i<records.size();++i) {
        const auto& values=records[i];
        const auto number=[&](std::string_view name) {
            const auto found=values.find(std::string(name));
            if(found==values.end())throw std::invalid_argument("Matrix pass waveform settings are incomplete");
            std::uint64_t result{};
            const auto& text=found->second;
            const auto parsed=std::from_chars(text.data(),text.data()+text.size(),result);
            if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size())
                throw std::invalid_argument("Invalid Matrix pass waveform setting");
            return result;
        };
        const auto real=[&](std::string_view name) {
            const auto found=values.find(std::string(name));
            if(found==values.end())throw std::invalid_argument("Matrix pass waveform settings are incomplete");
            double result{};
            const auto& text=found->second;
            const auto parsed=std::from_chars(text.data(),text.data()+text.size(),result);
            if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(result))
                throw std::invalid_argument("Invalid Matrix pass waveform setting");
            return result;
        };
        if(number("calendar")!=i||number("coded_mfsk")!=1||number("cells_per_tone")!=1||
           number("iq_rate")!=8000||number("address_mode")!=unsigned(matrix::AddressMode::utc)||
           number("position_pool")!=unsigned(matrix::PositionPool::hf_wide_352)||
           number("nominal_shift_hz")||number("hopping")||number("wide_if")||number("wide_eme")||
           number("mfsk_message_words")||number("epoch"))
            throw std::invalid_argument("Replay supports fixed public UTC satellite MFSK calendars");
        const auto waveform=number("waveform"),copies=number("copies"),looks=number("looks");
        const auto blind=number("mfsk_blind_limit"),page=number("mfsk_page_search"),sparse=number("mfsk_sparse_utc");
        const auto compact=number("fm_compact"),narrow=number("so131_narrow");
        if(copies<1||copies>256||looks<1||looks>matrix::Profile::mfsk_lengths.back()||
           (waveform!=unsigned(matrix::Waveform::wide_125)&&waveform!=unsigned(matrix::Waveform::mid_15_31)&&
            waveform!=unsigned(matrix::Waveform::mid_15_62))||blind<1||blind>matrix::Profile::mfsk_max_depth||
           page>1||sparse>1||compact>1||narrow>1)
            throw std::invalid_argument("Matrix pass waveform geometry is unsupported");
        matrix::Profile profile;
        profile.address_mode=matrix::AddressMode::utc;
        profile.satellite_channel=matrix::SatelliteChannel::scheduled(mode->norad);
        profile.waveform=static_cast<matrix::Waveform>(waveform);
        profile.coded_mfsk=true;profile.copies=unsigned(copies);profile.mfsk_looks=unsigned(looks);
        profile.mfsk_blind_limit=unsigned(blind);profile.mfsk_page_search=page;profile.mfsk_sparse_utc=sparse;
        profile.fm_compact=compact;profile.so131_narrow=narrow;
        profile.audio_carrier_hz=real("audio_center_hz");profile.rf_shift_hz=real("rf_shift_hz");
        profile.fec_channel=matrix::FecChannel::parse(values.at("fec_channel"));
        profile.validate();
        const double carrier=profile.rf_shift_hz+profile.receive_audio_center_hz();
        const auto physical_mode=std::ranges::find_if(modes,[&](const auto& value) {
            return value.norad==mode->norad&&!value.matrix_receive_only()&&
                satellite_channel_in_passband(value,carrier-value.uplink_hz,SatelliteSettings{});
        });
        if(physical_mode==modes.end()||profile.fm_compact!=physical_mode->matrix_fm_audio()||
           profile.so131_narrow!=(physical_mode->norad==101101)||
           profile.receive_audio_center_hz()<300||profile.receive_audio_center_hz()>3100||
           profile.mean_word_seconds()>900||
           std::abs(profile.mean_word_seconds()-real("word_seconds"))>1e-7)
            throw std::invalid_argument("Matrix pass waveform does not match its satellite channel");
        matrix::LinkInputs link{.shift_hz=profile.rf_shift_hz,.shift_oscillator="ic-7100",.spread="hf-best",
            .carrier_hz=carrier,.nominal_rf_shift_hz=profile.rf_shift_hz,
            .rf_reference_hz={}};
        apply_satellite_rf_reference(link);
        auto search=matrix::plan_search_for_profile(link,profile);
        search.reserve_satellite_calendars();
        search.satellite_carrier_tracking=true;
        search.so131_jump_recovery=profile.so131_narrow;
        search.quiet_slots=matrix::satellite_quiet_slots;
        search.validate(profile.iq_rate());
        pass.calendars.push_back({std::move(profile),std::move(search)});
    }
    return pass;
}

} // namespace datapump::gui::matrix_ui
