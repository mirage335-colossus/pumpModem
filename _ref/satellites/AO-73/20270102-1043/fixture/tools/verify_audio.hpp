#pragma once
#include "matrix_field_capture.hpp"
#include <bit>
#include <iostream>
#include <limits>

// Inspect every callback from the production reader. For unprocessed inputs
// compare every normalized float to its source index before accepting a file.
inline void verify_audio(const datapump::matrix::CaptureReplay& input,
                         const std::filesystem::path& original={}) {
    using namespace datapump::matrix;
    const bool compare=!original.empty();
    std::vector<std::int16_t> source;
    if(compare) {
        if(original.extension()==".adpcm")source=matrix_field::read_adpcm(original);
        else if(original.extension()==".s16") {
            const auto bytes=std::filesystem::file_size(original);
            if(bytes%2)throw std::runtime_error("unaligned input");
            source.resize(bytes/2);
            std::ifstream file(original,std::ios::binary);
            if(!file.read(reinterpret_cast<char*>(source.data()),bytes))throw std::runtime_error("short input");
            if constexpr(std::endian::native==std::endian::big)
                for(auto& v:source) {
                    auto x=std::bit_cast<std::uint16_t>(v);
                    v=std::bit_cast<std::int16_t>(std::uint16_t((x<<8)|(x>>8)));
                }
        } else throw std::runtime_error("unknown source format");
    }
    std::uint64_t rows=0,samples=0,first=0;
    bool ended=false;
    double origin=0.,boundary=0.,worst=0.,low=6000.,high=0.;
    input.read([&](const RecordedCapture& block){
        if(block.ended) {
            if(!block.pcm.empty()||ended)throw std::runtime_error("invalid end");
            ended=true;
            return;
        }
        if(!input.tuned||!block.tuning||!block.utc_seconds||!block.applied_audio_center_hz||
            block.discontinuity||block.clock_discontinuity||block.timing_revision||
            block.ingress_adjustment_seconds!=0.||block.pcm.empty()||ended||
            block.seconds_per_frame!=1./48000.)throw std::runtime_error("incomplete clock or tuning");
        const auto& t=*block.tuning;
        const auto& b=t.if_band;
        if(!t.satellite_if||t.if_lsb||!t.satellite_pass_end_utc||t.capture_correction_ms!=0||
            b.half_span!=1000.||b.low!=-b.high||b.high<5800.||b.high>6000.||
            (b.prior!=-5300.&&b.prior!=-4300.)||b.intermittent||
            std::abs(*block.applied_audio_center_hz-12000.-t.offset_hz)>1.e-6)
            throw std::runtime_error("not an untrimmed AO-73 USB IF timeline");
        if(!rows) {
            origin=*block.utc_seconds;
            first=block.first_frame;
            boundary=*t.satellite_pass_end_utc;
        }
        const double timing=std::abs(*block.utc_seconds-(origin+samples/48000.));
        worst=std::max(worst,timing);
        low=std::min(low,b.high);high=std::max(high,b.high);
        if(block.first_frame!=first+samples||timing>1.e-6||*t.satellite_pass_end_utc!=boundary)
            throw std::runtime_error("inconsistent time or pass boundary");
        if(compare) {
            if(block.first_frame+block.pcm.size()>source.size())throw std::runtime_error("short source");
            for(std::size_t i=0;i<block.pcm.size();i++)
                if(block.pcm[i]!=source[block.first_frame+i]/32768.f)
                    throw std::runtime_error("raw PCM source mismatch");
        }
        rows++;
        samples+=block.pcm.size();
    },{});
    if(!rows||!ended)throw std::runtime_error("incomplete stream");
    std::cout<<std::setprecision(12)<<"callback_rows="<<rows<<" samples="<<samples
             <<" exact_source_samples="<<(compare?samples:0)<<" max_time_grid_error_s="<<worst
             <<" min_search_radius_hz="<<low<<" max_search_radius_hz="<<high
             <<" audio_end_minus_qualified_end_s="<<origin+samples/48000.-boundary<<'\n';
}
