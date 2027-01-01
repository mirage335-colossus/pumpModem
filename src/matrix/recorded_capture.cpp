#include "datapump/matrix/recorded_capture.hpp"

#include <array>
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#if defined(__linux__)
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace datapump::matrix {
namespace {
constexpr std::uint64_t part_bytes=48ULL*1024*1024;
constexpr unsigned part_limit=static_cast<unsigned>((recorded_capture_sample_limit*4+part_bytes-1)/part_bytes);
constexpr std::size_t row_sample_limit=48'000;
constexpr std::size_t line_limit=8192;
constexpr std::string_view header=
    "seq\tfirst_frame\tutc\tseconds_per_frame\tutc_source\tuncertainty_seconds"
    "\tdiscontinuity\tended\tsample_offset\tsamples\ttuning_generation\toffset_hz\trate_hz_s"
    "\tuntil_utc\tcapture_correction_ms\tsatellite_if\tif_lsb\tif_low_hz\tif_high_hz"
    "\tif_prior_hz\tif_half_span_hz\tif_intermittent\tpass_end_utc"
    "\ttiming_revision\tclock_discontinuity\tingress_adjustment_seconds\tapplied_audio_center_hz";
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);

[[noreturn]] void invalid(std::string_view reason) {
    throw std::runtime_error("Invalid Matrix capture: "+std::string(reason));
}

struct Metadata {
    std::uint64_t sequence{},first_frame{},sample_offset{};
    std::size_t samples{};
    std::optional<double> utc,uncertainty,applied_center;
    double seconds_per_frame=1./48'000,ingress_adjustment=0.;
    CaptureUtcSource utc_source=CaptureUtcSource::unavailable;
    std::optional<audio::TuningSegment> tuning;
    bool discontinuity=false,ended=false,timing_revision=false,clock_discontinuity=false;
};

std::vector<std::string_view> fields(std::string_view line) {
    std::vector<std::string_view> result;
    std::size_t start=0;
    for(;;) {
        const auto tab=line.find('\t',start);
        result.push_back(line.substr(start,tab==line.npos?line.size()-start:tab-start));
        if(tab==line.npos)break;
        start=tab+1;
    }
    return result;
}
std::uint64_t u64(std::string_view s) {
    std::uint64_t value{};
    const auto [end,error]=std::from_chars(s.data(),s.data()+s.size(),value);
    if(s.empty()||error!=std::errc{}||end!=s.data()+s.size())invalid("bad unsigned integer");
    return value;
}
double number(std::string_view s) {
    double value{};
    const auto [end,error]=std::from_chars(s.data(),s.data()+s.size(),value,std::chars_format::general);
    if(s.empty()||error!=std::errc{}||end!=s.data()+s.size()||!std::isfinite(value))invalid("bad finite number");
    return value;
}
std::optional<double> optional_number(std::string_view s) {
    return s=="-"?std::nullopt:std::optional<double>(number(s));
}
bool boolean(std::string_view s) {
    if(s=="0")return false;
    if(s=="1")return true;
    invalid("bad boolean");
}

Metadata parse_row(std::string_view line,std::optional<std::uint64_t> previous_sequence,std::uint64_t expected_offset) {
    const auto f=fields(line);
    if(f.size()!=27)invalid("capture row has the wrong field count");
    Metadata m;
    m.sequence=u64(f[0]);
    if(previous_sequence&&m.sequence<=*previous_sequence)
        invalid("capture row sequence is invalid");
    m.first_frame=u64(f[1]);m.utc=optional_number(f[2]);m.seconds_per_frame=number(f[3]);
    const auto source=u64(f[4]);
    if(source>2)invalid("unknown capture UTC source");
    m.utc_source=static_cast<CaptureUtcSource>(source);
    m.uncertainty=optional_number(f[5]);m.discontinuity=boolean(f[6]);m.ended=boolean(f[7]);
    m.sample_offset=u64(f[8]);const auto count=u64(f[9]);
    if(m.sample_offset!=expected_offset||count>row_sample_limit)invalid("capture sample offsets or block size are invalid");
    m.samples=static_cast<std::size_t>(count);
    if((m.utc_source==CaptureUtcSource::unavailable)!=(!m.utc))invalid("UTC source and timestamp disagree");
    if(m.uncertainty&&(*m.uncertainty<0||*m.uncertainty>3600.))invalid("timestamp uncertainty exceeds bound");
    if(m.seconds_per_frame<1.e-6||m.seconds_per_frame>.01)invalid("sample interval exceeds bound");
    if(m.utc&&(*m.utc<946684800.||*m.utc>4102444800.))invalid("timestamp is outside supported epoch range");
    if(m.samples==0&&!m.discontinuity&&!m.ended)invalid("empty row has no gap or end marker");
    if(m.ended&&m.samples!=0)invalid("end marker contains audio");

    const auto generation=optional_number(f[10]);
    const auto off=optional_number(f[11]),rate=optional_number(f[12]),until=optional_number(f[13]);
    const auto correction=optional_number(f[14]),sat_if=optional_number(f[15]),lsb=optional_number(f[16]);
    const auto low=optional_number(f[17]),high=optional_number(f[18]),prior=optional_number(f[19]);
    const auto half=optional_number(f[20]),intermittent=optional_number(f[21]),pass_end=optional_number(f[22]);
    const bool any_tuning=generation||off||rate||until||correction||sat_if||lsb||low||high||prior||half||intermittent||pass_end;
    if(any_tuning) {
        if(!generation||!off||!rate||!until||!correction||!sat_if||!lsb||!low||!high||!prior||!half||!intermittent)
            invalid("incomplete tuning metadata");
        if(*generation<0||std::floor(*generation)!=*generation||*generation>9.e15||
           std::abs(*off)>1.e6||std::abs(*rate)>1.e4||std::abs(*until)>4.1e9||
           std::floor(*correction)!=*correction||std::abs(*correction)>audio::max_capture_correction_ms||
           (*sat_if!=0&&*sat_if!=1)||(*lsb!=0&&*lsb!=1)||
           std::abs(*low)>1.e6||std::abs(*high)>1.e6||std::abs(*prior)>1.e6||
           *half<0||*half>1.e6||(*intermittent!=0&&*intermittent!=1)||*low>*high||*prior<*low||*prior>*high)
            invalid("tuning metadata exceeds bounds");
        if(pass_end&&(*pass_end<946684800.||*pass_end>4102444800.))invalid("pass-end timestamp exceeds bounds");
        m.tuning=audio::TuningSegment{.offset_hz=*off,.rate_hz_s=*rate,.until_utc=*until,
            .generation=static_cast<std::uint64_t>(*generation),.capture_correction_ms=static_cast<int>(*correction),
            .satellite_if=*sat_if!=0,.if_band={*low,*high,*prior,*half,*intermittent!=0},
            .if_lsb=*lsb!=0,.satellite_pass_end_utc=pass_end};
    }
    m.timing_revision=boolean(f[23]);m.clock_discontinuity=boolean(f[24]);
    m.ingress_adjustment=number(f[25]);
    if(std::abs(m.ingress_adjustment)>60.)invalid("ingress adjustment exceeds bound");
    m.applied_center=optional_number(f[26]);
    if(m.applied_center&&std::abs(*m.applied_center)>24'000.)invalid("audio center exceeds Nyquist");
    if(m.sample_offset>recorded_capture_sample_limit||
       m.samples>recorded_capture_sample_limit-m.sample_offset)invalid("capture exceeds duration bound");
    return m;
}

struct InputFile {
    std::filesystem::path path;
    std::uint64_t size{};
#if defined(__linux__)
    int fd=-1;
    dev_t dev{};ino_t ino{};timespec mtime{};
    ~InputFile(){if(fd>=0)::close(fd);}
#endif
};

std::shared_ptr<InputFile> open_regular(const std::filesystem::path& path) {
    auto file=std::make_shared<InputFile>();file->path=path;
#if defined(__linux__)
    file->fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(file->fd<0)invalid("cannot open required regular file");
    struct stat st{};
    if(::fstat(file->fd,&st)<0||!S_ISREG(st.st_mode)||st.st_size<0)invalid("capture member is not a regular file");
    file->size=static_cast<std::uint64_t>(st.st_size);file->dev=st.st_dev;file->ino=st.st_ino;file->mtime=st.st_mtim;
#else
    const auto st=std::filesystem::symlink_status(path);
    if(!std::filesystem::is_regular_file(st))invalid("capture member is not a regular file");
    file->size=std::filesystem::file_size(path);
#endif
    return file;
}

void check_identity(const InputFile& file) {
#if defined(__linux__)
    struct stat st{};
    if(::fstat(file.fd,&st)<0||!S_ISREG(st.st_mode)||st.st_dev!=file.dev||st.st_ino!=file.ino||
       st.st_size<0||static_cast<std::uint64_t>(st.st_size)!=file.size||
       st.st_mtim.tv_sec!=file.mtime.tv_sec||st.st_mtim.tv_nsec!=file.mtime.tv_nsec)
        invalid("capture member changed after validation");
#endif
}

void read_at(const InputFile& file,std::uint64_t offset,char* output,std::size_t size) {
    check_identity(file);
    if(offset>file.size||size>file.size-offset)invalid("PCM range exceeds file");
#if defined(__linux__)
    std::size_t done=0;
    while(done<size) {
        const auto n=::pread(file.fd,output+done,size-done,static_cast<off_t>(offset+done));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)invalid("truncated PCM file");
        done+=static_cast<std::size_t>(n);
    }
#else
    std::ifstream in(file.path,std::ios::binary);in.seekg(static_cast<std::streamoff>(offset));
    in.read(output,static_cast<std::streamsize>(size));if(!in)invalid("truncated PCM file");
#endif
}

struct ReplayData {
    std::vector<Metadata> rows;
    std::vector<std::shared_ptr<InputFile>> audio;
    std::string manifest;
    std::uint64_t samples{};
    bool tuned=false;
};

std::string read_manifest(const std::filesystem::path& path) {
    auto file=open_regular(path);
    if(file->size>64*1024)invalid("session identity file is too large");
    std::string contents(static_cast<std::size_t>(file->size),'\0');
    read_at(*file,0,contents.data(),contents.size());
    constexpr std::string_view identity="DATAPUMP-MATRIX-CAPTURE 1\nrate=48000\nchannels=1\nformat=f32le\n";
    if(!contents.starts_with(identity))invalid("session identity does not match public Matrix capture format");
    return contents;
}

std::shared_ptr<ReplayData> load(std::filesystem::path directory) {
    if(directory.empty())invalid("empty directory");
    for(const auto& component:directory)
        if(component=="..")invalid("parent traversal in capture path");
    std::filesystem::path prefix;
    for(const auto& component:directory) {
        prefix/=component;
        if(prefix.empty())continue;
        const auto status=std::filesystem::symlink_status(prefix);
        if(std::filesystem::is_symlink(status))invalid("symlink in capture path");
    }
    const auto dst=std::filesystem::symlink_status(directory);
    if(!std::filesystem::is_directory(dst))invalid("capture directory is not a real directory");
    const auto manifest=read_manifest(directory/"session.txt");
    auto map=open_regular(directory/"capture.tsv");
    if(map->size>64ULL*1024*1024)invalid("capture index exceeds bound");
    std::string text(static_cast<std::size_t>(map->size),'\0');read_at(*map,0,text.data(),text.size());
    const auto full_header=std::string(header)+"\n";
    if(!text.starts_with(full_header))invalid("capture index header does not match");
    auto data=std::make_shared<ReplayData>();
    data->manifest=manifest;
    std::uint64_t expected_offset=0,previous_first=0;
    std::optional<std::uint64_t> previous_sequence;
    bool have_frame=false,seen_end=false,gap_since_data=false;
    std::size_t line_start=full_header.size();
    while(line_start<text.size()) {
        const auto newline=text.find('\n',line_start);
        const auto line_end=newline==std::string::npos?text.size():newline;
        const auto line=std::string_view(text).substr(line_start,line_end-line_start);
        if(line.size()>line_limit)invalid("capture index line exceeds bound");
        if(!line.empty()&&line.back()=='\r')invalid("capture index is not canonical TSV");
        if(seen_end)invalid("rows follow capture end marker");
        auto row=parse_row(line,previous_sequence,expected_offset);
        previous_sequence=row.sequence;
        if(row.samples) {
            if(have_frame&&!row.discontinuity&&!gap_since_data&&row.first_frame!=previous_first)
                invalid("unmarked frame gap");
            if(row.first_frame>std::numeric_limits<std::uint64_t>::max()-row.samples)
                invalid("frame range overflows");
            previous_first=row.first_frame+row.samples;have_frame=true;
            gap_since_data=false;
        } else if(row.discontinuity) {
            gap_since_data=true;
        }
        if(row.tuning)data->tuned=true;
        expected_offset+=row.samples;
        if(row.ended)seen_end=true;
        data->rows.push_back(std::move(row));
        if(data->rows.size()>200'000)invalid("capture row count exceeds bound");
        if(newline==std::string::npos)break;
        line_start=newline+1;
    }
    if(data->rows.empty())invalid("capture index is incomplete");
    data->samples=expected_offset;
    if(data->samples==0)invalid("capture contains no audio");
    const auto single=directory/"capture.f32le";
    const auto status=std::filesystem::symlink_status(single);
    std::vector<std::pair<unsigned,std::filesystem::path>> parts;
    std::size_t entries=0;
    for(const auto& entry:std::filesystem::directory_iterator(directory)) {
        if(++entries>4096)invalid("capture directory has too many entries");
        const auto name=entry.path().filename().string();
        constexpr std::string_view prefix="capture.f32le.part";
        if(!name.starts_with(prefix))continue;
        const auto index=std::string_view(name).substr(prefix.size());
        if(index.size()!=2||index[0]<'0'||index[0]>'9'||index[1]<'0'||index[1]>'9')
            invalid("invalid PCM part name");
        const unsigned number=unsigned(index[0]-'0')*10+unsigned(index[1]-'0');
        if(number>=part_limit)invalid("too many PCM parts");
        parts.emplace_back(number,entry.path());
    }
    if(std::filesystem::exists(status)) {
        if(!parts.empty())invalid("both flat and split PCM files are present");
        data->audio.push_back(open_regular(single));
    } else {
        std::sort(parts.begin(),parts.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        if(parts.empty())invalid("PCM file is missing");
        for(std::size_t i=0;i<parts.size();++i) {
            if(parts[i].first!=i)invalid("ordered PCM part set is incomplete");
            data->audio.push_back(open_regular(parts[i].second));
        }
        for(std::size_t i=0;i+1<data->audio.size();++i)
            if(data->audio[i]->size!=part_bytes)invalid("PCM part boundary is invalid");
        if(data->audio.back()->size==0||data->audio.back()->size>part_bytes)
            invalid("final PCM part size is invalid");
    }
    std::uint64_t total=0;
    for(const auto& file:data->audio) {
        if(file->size%4)invalid("PCM file is not float aligned");
        if(file->size>recorded_capture_sample_limit*4-total)invalid("PCM storage exceeds duration bound");
        total+=file->size;
    }
    if(total!=data->samples*4)invalid("PCM size does not match capture index");
    return data;
}
} // namespace

CaptureReplay recorded_capture_source(std::filesystem::path directory,std::string* validated_public_manifest) {
    auto data=load(std::move(directory));
    if(validated_public_manifest)*validated_public_manifest=data->manifest;
    data->manifest.clear();
    CaptureReplay source;
    source.format.logical_rate=48'000;source.format.hardware_rate=48'000;
    source.format.logical_channels=1;source.format.hardware_channels=1;
    source.format.usable_passband_hz=24'000.;source.format.capture_callback_may_block=true;
    source.tuned=data->tuned;
    source.read=[data=std::move(data)](const RecordCapture& sink,std::stop_token stop) {
        if(!sink)throw std::invalid_argument("Matrix replay callback is empty");
        std::vector<float> samples;
        std::uint64_t file_base=0;
        std::size_t current_file=0;
        for(const auto& row:data->rows) {
            if(stop.stop_requested())return;
            samples.resize(row.samples);
            std::uint64_t first_byte=row.sample_offset*4;
            std::size_t written=0;
            while(written<samples.size()*4) {
                while(current_file+1<data->audio.size()&&first_byte>=file_base+data->audio[current_file]->size) {
                    file_base+=data->audio[current_file]->size;++current_file;
                }
                const auto within=first_byte-file_base;
                const auto available=static_cast<std::size_t>(data->audio[current_file]->size-within);
                const auto n=std::min(available,samples.size()*4-written);
                read_at(*data->audio[current_file],within,reinterpret_cast<char*>(samples.data())+written,n);
                first_byte+=n;written+=n;
            }
            if constexpr(std::endian::native==std::endian::big) {
                auto* bytes=reinterpret_cast<const unsigned char*>(samples.data());
                for(std::size_t i=0;i<samples.size();++i) {
                    const std::uint32_t bits=std::uint32_t(bytes[4*i])|
                        (std::uint32_t(bytes[4*i+1])<<8)|(std::uint32_t(bytes[4*i+2])<<16)|
                        (std::uint32_t(bytes[4*i+3])<<24);
                    samples[i]=std::bit_cast<float>(bits);
                }
            }
            for(float v:samples)if(!std::isfinite(v)||std::abs(v)>1.e6f)invalid("PCM sample is nonfinite or out of range");
            const RecordedCapture record{.pcm=samples,.first_frame=row.first_frame,.utc_seconds=row.utc,
                .seconds_per_frame=row.seconds_per_frame,.utc_source=row.utc_source,.uncertainty_seconds=row.uncertainty,
                .tuning=row.tuning,.applied_audio_center_hz=row.applied_center,
                .timing_revision=row.timing_revision,.clock_discontinuity=row.clock_discontinuity,
                .ingress_adjustment_seconds=row.ingress_adjustment,.discontinuity=row.discontinuity,.ended=row.ended};
            sink(record);
        }
    };
    return source;
}

} // namespace datapump::matrix
