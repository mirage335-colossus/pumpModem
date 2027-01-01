#include "datapump/matrix/recorded_capture.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs=std::filesystem;
using namespace datapump;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Scratch {
    fs::path path;
    Scratch(){
        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        for(unsigned i=0;i<100;++i){path=fs::temp_directory_path()/("matrix-replay-test-"+std::to_string(stamp)+"-"+std::to_string(i));if(fs::create_directory(path))return;}
        throw std::runtime_error("Cannot reserve replay test directory");
    }
    ~Scratch(){std::error_code ec;fs::remove_all(path,ec);}
};
void write_text(const fs::path& p,std::string_view s){std::ofstream out(p,std::ios::binary);out<<s;if(!out)throw std::runtime_error("fixture write failed");}
constexpr std::string_view head="seq\tfirst_frame\tutc\tseconds_per_frame\tutc_source\tuncertainty_seconds"
    "\tdiscontinuity\tended\tsample_offset\tsamples\ttuning_generation\toffset_hz\trate_hz_s"
    "\tuntil_utc\tcapture_correction_ms\tsatellite_if\tif_lsb\tif_low_hz\tif_high_hz"
    "\tif_prior_hz\tif_half_span_hz\tif_intermittent\tpass_end_utc"
    "\ttiming_revision\tclock_discontinuity\tingress_adjustment_seconds\tapplied_audio_center_hz\n";
void fixture(const fs::path& dir){
    fs::create_directory(dir);
    write_text(dir/"session.txt","DATAPUMP-MATRIX-CAPTURE 1\nrate=48000\nchannels=1\nformat=f32le\nmaximum_samples=43200000\n");
    std::string map(head);
    map+="2\t0\t1800000000\t0.000020833333333333333\t1\t0.002\t0\t0\t0\t2\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t0\t0\t0\t-\n";
    map+="4\t2\t-\t0.000020833333333333333\t0\t-\t1\t0\t2\t0\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t0\t1\t0\t-\n";
    map+="5\t10\t1800000001\t0.000020833333333333333\t2\t0.004\t1\t0\t2\t1\t7\t120\t-0.5\t1800000002\t25\t1\t0\t-600\t600\t0\t400\t0\t1800000010\t1\t0\t-0.001\t12000\n";
    map+="6\t11\t-\t0.000020833333333333333\t0\t-\t0\t1\t3\t0\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t0\t0\t0\t-\n";
    write_text(dir/"capture.tsv",map);
    std::ofstream pcm(dir/"capture.f32le",std::ios::binary);
    for(float v:std::array{-0.5f,0.25f,0.75f}){
        const auto bits=std::bit_cast<std::uint32_t>(v);
        for(unsigned i=0;i<4;++i)pcm.put(static_cast<char>(bits>>(8*i)));
    }
}
void sparse_duration_fixture(const fs::path& dir,std::uint64_t extra_samples){
    fs::create_directory(dir);
    write_text(dir/"session.txt","DATAPUMP-MATRIX-CAPTURE 1\nrate=48000\nchannels=1\nformat=f32le\nmaximum_samples=86400000\n");
    std::ofstream map(dir/"capture.tsv",std::ios::binary);map<<head;
    constexpr std::uint64_t block=48'000;
    const std::uint64_t total=matrix::recorded_capture_sample_limit+extra_samples;
    std::uint64_t offset=0,seq=0,frame=0;
    while(offset<total){
        const auto count=std::min(block,total-offset);
        map<<seq++<<'\t'<<frame<<"\t-\t0.000020833333333333333\t0\t-\t0\t0\t"
            <<offset<<'\t'<<count<<"\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t0\t0\t0\t-\n";
        offset+=count;frame+=count;
    }
    map.close();if(!map)throw std::runtime_error("duration map write failed");
    std::uint64_t remaining=total*4;
    unsigned part=0;
    while(remaining){
        const auto size=std::min<std::uint64_t>(remaining,48ULL*1024*1024);
        std::ostringstream name;name<<"capture.f32le.part"<<std::setw(2)<<std::setfill('0')<<part++;
        const auto path=dir/name.str();std::ofstream(path,std::ios::binary).close();fs::resize_file(path,size);
        remaining-=size;
    }
}
void replay_contract(){
    Scratch scratch;const auto dir=scratch.path/"pass";fixture(dir);
    std::string manifest;
    auto source=matrix::recorded_capture_source(dir,&manifest);
    require(source.format.logical_rate==48000&&source.format.logical_channels==1,"wrong replay format");
    require(source.tuned,"tuning metadata was not declared to receiver");
    require(manifest.starts_with("DATAPUMP-MATRIX-CAPTURE 1\nrate=48000\nchannels=1\nformat=f32le\n"),"validated manifest snapshot was not returned");
    std::vector<matrix::RecordedCapture> rows;
    std::vector<std::vector<float>> data;
    source.read([&](const matrix::RecordedCapture& record){
        matrix::RecordedCapture copy=record;copy.pcm={};rows.push_back(copy);
        data.emplace_back(record.pcm.begin(),record.pcm.end());
    },{});
    require(rows.size()==4,"empty gap/end rows were not preserved");
    require(data[0]==std::vector<float>{-.5f,.25f}&&data[1].empty()&&data[2]==std::vector<float>{.75f}&&data[3].empty(),"PCM order changed");
    require(rows[1].discontinuity&&rows[2].discontinuity&&rows[3].ended,"gap and end markers changed");
    require(rows[0].utc_source==matrix::CaptureUtcSource::provider_timestamp&&rows[0].uncertainty_seconds==.002,"UTC provenance changed");
    require(rows[2].timing_revision&&rows[2].tuning&&rows[2].tuning->generation==7&&rows[2].tuning->satellite_if&&
        rows[2].tuning->satellite_pass_end_utc==1800000010.&&rows[2].applied_audio_center_hz==12000.,"tuning or pass metadata changed");
    std::stop_source stop;stop.request_stop();std::size_t called=0;
    source.read([&](const matrix::RecordedCapture&){++called;},stop.get_token());
    require(called==0,"cancelled replay supplied audio");
}
void reject_bad_inputs(){
    Scratch scratch;const auto dir=scratch.path/"pass";fixture(dir);
    auto bad=fs::path(scratch.path/"bad");fs::copy(dir,bad,fs::copy_options::recursive);
    write_text(bad/"capture.tsv","bad\n");
    bool rejected=false;try{(void)matrix::recorded_capture_source(bad);}catch(const std::exception&){rejected=true;}
    require(rejected,"malformed map was accepted");
    const auto truncated=scratch.path/"truncated";fs::copy(dir,truncated,fs::copy_options::recursive);
    auto map=std::string(head);
    map+="2\t0\t1800000000\t0.000020833333333333333\t1\t0.002\t0\t0\t0\t2\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t0\t0\t0\t-\n";
    map+="4\t2\t-\t0.000020833333333333333\t0\t-\t1\t0\t2\t0\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t0\t1\t0\t-\n";
    map+="5\t10\t1800000001\t0.000020833333333333333\t2\t0.004\t1\t0\t2\t1\t7\t120\t-0.5\t1800000002\t25\t1\t0\t-600\t600\t0\t400\t0\t1800000010\t1\t0\t-0.001\t12000\n";
    write_text(truncated/"capture.tsv",map);
    auto incomplete=matrix::recorded_capture_source(truncated);bool ended=false;std::size_t rows=0;
    incomplete.read([&](const matrix::RecordedCapture& row){ended|=row.ended;++rows;},{});
    require(rows==3&&!ended,"finite incomplete capture was turned into successful end");
#if defined(__linux__)
    const auto links=scratch.path/"links";fs::create_directory(links);
    fs::copy_file(dir/"session.txt",links/"session.txt");fs::copy_file(dir/"capture.tsv",links/"capture.tsv");
    fs::create_symlink(dir/"capture.f32le",links/"capture.f32le");
    rejected=false;try{(void)matrix::recorded_capture_source(links);}catch(const std::exception&){rejected=true;}
    require(rejected,"symlinked audio was accepted");
#endif
}
void duration_and_parts_contract(){
    Scratch scratch;
    const auto exact=scratch.path/"exact";
    sparse_duration_fixture(exact,0);
    auto accepted=matrix::recorded_capture_source(exact);
    require(accepted.format.logical_rate==48000,"exact 1800 second split was rejected");
    fs::remove(exact/"capture.f32le.part02");
    bool rejected=false;try{(void)matrix::recorded_capture_source(exact);}catch(const std::exception&){rejected=true;}
    require(rejected,"split PCM with a missing middle part was accepted");
    const auto part02=exact/"capture.f32le.part02";
    std::ofstream(part02,std::ios::binary).close();fs::resize_file(part02,48ULL*1024*1024);
    const auto extra=exact/"capture.f32le.part07";
    std::ofstream(extra,std::ios::binary).close();
    rejected=false;try{(void)matrix::recorded_capture_source(exact);}catch(const std::exception&){rejected=true;}
    require(rejected,"split PCM with an extra part was accepted");
    fs::remove(extra);
    const auto mixed=exact/"capture.f32le";
    std::ofstream(mixed,std::ios::binary).close();
    rejected=false;try{(void)matrix::recorded_capture_source(exact);}catch(const std::exception&){rejected=true;}
    require(rejected,"mixed flat and split PCM was accepted");
    const auto over=scratch.path/"over";
    sparse_duration_fixture(over,1);
    rejected=false;try{(void)matrix::recorded_capture_source(over);}catch(const std::exception&){rejected=true;}
    require(rejected,"one sample beyond 1800 seconds was accepted");
}
}
int main(){try{replay_contract();reject_bad_inputs();duration_and_parts_contract();std::cout<<"Matrix recorded capture checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
