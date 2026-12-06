#include "datapump/fast/file_transfer.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/attachment.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "simulation_details.hpp"
#include "sync_keystream.hpp"
#include "tape_mark.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>

namespace datapump::fast {
namespace {
constexpr std::size_t epoch_chunk_offset=36;
constexpr std::size_t epoch_chunk_bytes=8;
constexpr std::size_t data_chunk_offset=epoch_chunk_offset+8+epoch_chunk_bytes;
constexpr std::size_t wave_header_bytes=data_chunk_offset+8;
constexpr std::string_view waveform_epoch_chunk="dpfe";
void put16(std::span<std::uint8_t> b,std::uint16_t n) {b[0]=static_cast<std::uint8_t>(n);b[1]=static_cast<std::uint8_t>(n>>8);}
void put32(std::span<std::uint8_t> b,std::uint32_t n) {for(unsigned i=0;i<4;++i)b[i]=static_cast<std::uint8_t>(n>>(8*i));}
void put64(std::span<std::uint8_t> b,std::uint64_t n) {for(unsigned i=0;i<8;++i)b[i]=static_cast<std::uint8_t>(n>>(8*i));}
std::uint16_t get16(std::span<const std::uint8_t> b) {return static_cast<std::uint16_t>(b[0]|b[1]<<8);}
std::uint32_t get32(std::span<const std::uint8_t> b) {std::uint32_t n=0;for(unsigned i=0;i<4;++i)n|=static_cast<std::uint32_t>(b[i])<<(8*i);return n;}
std::uint64_t get64(std::span<const std::uint8_t> b) {std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(b[i])<<(8*i);return n;}
struct Writer {
    std::filesystem::path path;std::FILE* file=nullptr;std::uint32_t rate;std::uint64_t epoch,bytes=0;bool committed=false;
    Writer(const std::filesystem::path& p,std::uint32_t r,std::uint64_t waveform_epoch):path(p),rate(r),epoch(waveform_epoch) {
#ifdef _WIN32
        file=_wfopen(path.c_str(),L"wbx");
#else
        file=std::fopen(path.c_str(),"wbx");
#endif
        if(!file)throw Error("Cannot create fast WAV (destination may exist)");
        std::array<std::uint8_t,wave_header_bytes> header{};
        if(std::fwrite(header.data(),1,header.size(),file)!=header.size()) {std::fclose(file);file=nullptr;std::error_code ec;std::filesystem::remove(path,ec);throw Error("Cannot write fast WAV header");}
    }
    ~Writer(){if(file)std::fclose(file);if(!committed){std::error_code ec;std::filesystem::remove(path,ec);}}
    void write(std::span<const float> samples) {
        if(samples.size()>4096)throw Error("Fast WAV writer chunk exceeds local bound");
        if(samples.size()*2>std::numeric_limits<std::uint32_t>::max()-(wave_header_bytes-8)-bytes)
            throw Error("Fast WAV exceeds the RIFF 4 GiB limit");
        std::array<std::uint8_t,8192> data{};
        for(std::size_t i=0;i<samples.size();++i) {
            if(!std::isfinite(samples[i]))throw Error("Non-finite fast audio sample");
            const auto n=static_cast<std::int16_t>(std::lround(std::clamp(samples[i],-1.f,1.f)*32767));
            put16(std::span(data).subspan(i*2,2),static_cast<std::uint16_t>(n));
        }
        const auto count=samples.size()*2;
        if(std::fwrite(data.data(),1,count,file)!=count)throw Error("Fast WAV output write failed");
        bytes+=count;
    }
    void finish() {
        std::array<std::uint8_t,wave_header_bytes> h{};
        std::copy_n("RIFF",4,h.begin());put32(std::span(h).subspan(4),static_cast<std::uint32_t>(bytes+wave_header_bytes-8));
        std::copy_n("WAVEfmt ",8,h.begin()+8);put32(std::span(h).subspan(16),16);
        put16(std::span(h).subspan(20),1);put16(std::span(h).subspan(22),1);
        put32(std::span(h).subspan(24),rate);put32(std::span(h).subspan(28),rate*2);
        put16(std::span(h).subspan(32),2);put16(std::span(h).subspan(34),16);
        std::ranges::copy(waveform_epoch_chunk,h.begin()+epoch_chunk_offset);
        put32(std::span(h).subspan(epoch_chunk_offset+4),epoch_chunk_bytes);
        put64(std::span(h).subspan(epoch_chunk_offset+8),epoch);
        std::copy_n("data",4,h.begin()+data_chunk_offset);
        put32(std::span(h).subspan(data_chunk_offset+4),static_cast<std::uint32_t>(bytes));
        if(std::fseek(file,0,SEEK_SET)||std::fwrite(h.data(),1,h.size(),file)!=h.size()||std::fflush(file))throw Error("Cannot finalize fast WAV");
        auto* output=file;file=nullptr;
        if(std::fclose(output))throw Error("Cannot close fast WAV output");
        committed=true;
    }
};
struct Reader {
    std::ifstream file;std::uint32_t rate=0;unsigned channels=0;std::uint64_t remaining=0;
    std::optional<std::uint64_t> epoch;
    void exact(std::span<std::uint8_t> out) {file.read(reinterpret_cast<char*>(out.data()),static_cast<std::streamsize>(out.size()));if(static_cast<std::size_t>(file.gcount())!=out.size())throw Error("Truncated fast WAV container");}
    explicit Reader(const std::filesystem::path& path) {
        if(!std::filesystem::is_regular_file(path))throw Error("Fast WAV must be a readable regular file");
        file.open(path,std::ios::binary);
        if(!file)throw Error("Cannot open fast WAV");
        std::array<std::uint8_t,12> h{};exact(h);
        if(!std::equal(h.begin(),h.begin()+4,"RIFF")||!std::equal(h.begin()+8,h.end(),"WAVE"))throw Error("Expected a RIFF/WAVE file");
        const auto file_size=std::filesystem::file_size(path);const std::uint64_t extent=static_cast<std::uint64_t>(get32(std::span(h).subspan(4)))+8;
        if(extent>file_size||extent<12)throw Error("Invalid WAV container extent");
        std::uint64_t position=12,data_position=0;bool format=false;
        // RIFF is a local file format. Bounds are checked before every seek;
        // no container field determines a modem interval or source allocation.
        for(unsigned chunks=0;chunks<1024&&position+8<=extent;++chunks) {
            std::array<std::uint8_t,8> chunk{};exact(chunk);position+=8;
            const auto size=get32(std::span(chunk).subspan(4));const std::uint64_t padded=static_cast<std::uint64_t>(size)+(size&1);
            if(padded>extent-position)throw Error("WAV chunk exceeds local container");
            if(std::equal(chunk.begin(),chunk.begin()+4,"fmt ")) {
                if(format||size<16||size>64)throw Error("Unsupported WAV format chunk");
                std::array<std::uint8_t,64> f{};exact(std::span(f).first(size));
                channels=get16(std::span(f).subspan(2));rate=get32(std::span(f).subspan(4));
                if(get16(f)!=1||get16(std::span(f).subspan(14))!=16||channels<1||channels>2||
                   get16(std::span(f).subspan(12))!=channels*2||rate<44100||rate>192000||
                   get32(std::span(f).subspan(8))!=rate*channels*2)throw Error("Fast WAV requires 16-bit PCM, mono/stereo, 44100..192000 Hz");
                if(size&1)file.seekg(1,std::ios::cur);
                format=true;
            } else if(std::equal(chunk.begin(),chunk.begin()+4,waveform_epoch_chunk.begin())) {
                if(epoch||size!=epoch_chunk_bytes)throw Error("Invalid Fast WAV waveform epoch chunk");
                std::array<std::uint8_t,epoch_chunk_bytes> value{};exact(value);
                epoch=get64(value);
            } else {
                if(std::equal(chunk.begin(),chunk.begin()+4,"data")) {
                    if(data_position||!format||size%(channels*2))throw Error("Invalid WAV sample data");
                    data_position=position;
                    remaining=size;
                }
                file.seekg(static_cast<std::streamoff>(padded),std::ios::cur);
            }
            if(!file)throw Error("Cannot seek WAV chunk");
            position+=padded;
        }
        if(position!=extent||!data_position)throw Error("WAV has no bounded PCM data region");
        file.seekg(static_cast<std::streamoff>(data_position));
        if(!file)throw Error("Cannot seek WAV sample data");
    }
    std::size_t read(std::span<float> output,audio::ChannelMode mode) {
        const auto frames=static_cast<std::size_t>(std::min<std::uint64_t>({remaining/(channels*2),output.size(),4096}));
        std::array<std::uint8_t,16384> bytes{};exact(std::span(bytes).first(frames*channels*2));remaining-=frames*channels*2;
        for(std::size_t i=0;i<frames;++i) {
            const auto left=static_cast<std::int16_t>(get16(std::span(bytes).subspan(i*channels*2)));
            const auto right=channels==2?static_cast<std::int16_t>(get16(std::span(bytes).subspan(i*4+2))):left;
            output[i]=mode==audio::ChannelMode::left_mono?left/32768.f:
                mode==audio::ChannelMode::right_mono?right/32768.f:(left/65536.f+right/65536.f);
        }
        return frames;
    }
};
void check_settings(const Settings& s) {
    if(s.key&&s.amateur_key)throw Error("Fast confidentiality keys and AMATEUR authentication keys are separate modes");
    if(s.key&&!s.key->has_private_confidentiality())
        throw Error("Fast file confidentiality requires a private non-AMATEUR keyfile");
    if(s.private_signing_key&&(!s.key||!s.private_signing_key->can_sign()))
        throw Error("Fast private source authentication requires a confidential keyring with its signing secret");
    if(s.expected_snr_db) {
        const auto assumptions=s.receiver_assumptions.value_or(s.simulation?channel_assumptions(*s.simulation):ChannelAssumptions{});
        validate_fast_expected_snr(s.profile,*s.expected_snr_db,assumptions);
    }
    if(s.simulation)(void)receiver_assumptions_for_effects(s.profile,*s.simulation,s.receiver_assumptions);
    else validate_receiver_assumptions(s.profile,s.receiver_assumptions.value_or(ChannelAssumptions{}));
    if(s.quota_bytes<65536||s.quota_bytes>256ULL*1024*1024)
        throw Error("Fast storage quota must be 64 KiB..256 MiB");
}
Profile wave_profile(const Settings& s) {
    auto profile=s.profile;
    if((s.receiver_assumptions&&requires_extended_training(*s.receiver_assumptions))||
       (s.simulation&&(detail::selective_am_active(*s.simulation)||
           requires_extended_training(channel_assumptions(*s.simulation)))))
        profile.extended_training=true;
    return profile;
}
Snapshot transmit_source_wave(const Settings& s,PreparedXzSource input,const std::filesystem::path& wave,ProgressCallback progress,std::stop_token stop) {
    const auto profile=wave_profile(s);
    const auto source=input.source_description();
    const auto estimate=estimate_transmission(profile,s.key.has_value(),input.encoded.size(),
        s.amateur_key.has_value(),s.mark_tape,source);
    std::uint64_t generated=0;
    StreamEncoder codec(profile,s.key,std::move(input.encoded),source,SourceEncoding::xz,s.source_signing_key(),s.mark_tape);
    if(stop.stop_requested())throw Error("Fast WAV transmission cancelled");
    const auto epoch=s.mark_tape?detail::tape_mark::current_epoch():detail::random_waveform_epoch();
    Transmitter modem(profile,[&](auto bits){return codec.next_interval(bits);},{},{s.key,epoch,{},{},s.mark_tape});
    Writer writer(wave,profile.sample_rate,epoch);std::array<float,4096> block{};Snapshot result;result.transmitting=true;result.encrypted=s.key.has_value();result.estimated_seconds=estimate.seconds;
    result.waveform_epoch=epoch;
    const auto start=std::chrono::steady_clock::now();
    while(!stop.stop_requested()) {
        const auto n=modem.read(block);if(!n)break;writer.write(std::span(block).first(n));
        generated+=n;result.transmit_fraction=std::min(.999,static_cast<double>(generated)/static_cast<double>(estimate.samples));
        result.source_bytes=source.bytes;result.intervals=codec.intervals_emitted();++result.revision;
        if(progress)progress(result);
    }
    if(stop.stop_requested())throw Error("Fast WAV transmission cancelled");
    const auto silence_samples=end_silence_samples(profile);
    block.fill(0);auto silence=silence_samples;
    while(silence){if(stop.stop_requested())throw Error("Fast WAV transmission cancelled");auto n=static_cast<std::size_t>(std::min<std::uint64_t>(silence,block.size()));writer.write(std::span(block).first(n));silence-=n;}
    writer.finish();result.transmit_fraction=1;result.transmitting=false;
    result.status="Fast waveform saved with a termination marker";
    result.elapsed_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();return result;
}
}
Snapshot transmit_wave(const Settings& s,const std::filesystem::path& source,const std::filesystem::path& wave,ProgressCallback progress,std::stop_token stop) {
    check_settings(s);
    if(!s.key&&!s.amateur_key&&!s.permits_public_attachments())
        throw Error("Fast file transfer requires authentication or Shellcode mode on a local audio profile");
    if(s.amateur_key&&!s.amateur_key->can_sign())throw Error("Fast file transmission requires the signing half of the selected AMATEUR keyfile");
    if(!std::filesystem::is_regular_file(source))throw Error("Fast source must be a readable regular file");
    if(std::filesystem::file_size(source)>s.quota_bytes)throw Error("Fast source exceeds local quota");
    return transmit_source_wave(s,prepare_xz_attachment(file_source(source),attachment::filename_from_path(source),s.quota_bytes,stop),wave,std::move(progress),stop);
}
Snapshot transmit_text_wave(const Settings& s,const std::string& text,const std::filesystem::path& wave,ProgressCallback progress,std::stop_token stop) {
    check_settings(s);
    if(s.amateur_key&&!s.amateur_key->can_sign())throw Error("Fast transmission requires the signing half of the selected AMATEUR keyfile");
    if(text.size()>text_byte_limit||text.size()>s.quota_bytes)throw Error("Fast text exceeds the local 32768-byte limit");
    if(!s.key&&!s.amateur_key&&!s.permits_public_attachments()&&
       attachment::inspect({reinterpret_cast<const std::uint8_t*>(text.data()),text.size()}).prefix_bytes)
        throw Error("Fast attachment text requires authentication or Shellcode mode on a local audio profile");
    return transmit_source_wave(s,prepare_xz_text(text,s.quota_bytes,stop),wave,std::move(progress),stop);
}
Snapshot receive_wave(const Settings& settings,const std::filesystem::path& wave,ProgressCallback progress,std::stop_token stop) {
    check_settings(settings);
    Reader input(wave);
    const auto epoch_override=settings.receive_epoch;
    if(epoch_override&&!*epoch_override)throw Error("Fast replay epoch must be nonzero");
    if(epoch_override&&input.epoch&&*epoch_override!=*input.epoch)
        throw Error("Fast replay epoch conflicts with the WAV acquisition epoch");
    const auto replay_epoch=epoch_override?epoch_override:input.epoch;
    // Fast FSK binds the nominal processing rate into the peer identity. Input
    // WAVs must already use that configured rate; a recorded hardware rate
    // cannot silently select a different identity or receiver geometry.
    if(settings.profile.modulation==ModulationFamily::fsk&&input.rate!=settings.profile.sample_rate)
        throw Error("Fast FSK WAV sample rate must match the configured nominal peer rate (expected "+
            std::to_string(settings.profile.sample_rate)+" Hz, got "+std::to_string(input.rate)+" Hz)");
    auto s=settings;
    s.profile=wave_profile(settings);
    if(s.profile.modulation!=ModulationFamily::fsk)s.profile.sample_rate=input.rate;
    check_settings(s);
    if(s.simulation&&!s.receiver_assumptions)s.receiver_assumptions=channel_assumptions(*s.simulation);
    StreamDecoder codec(s.profile,s.key,s.quota_bytes,SourceEncoding::xz,s.source_signing_key(),s.shellcode_mode);
    Receiver modem(s.profile,[&](std::span<const float> bits,bool feedback){
        return codec.push_interval(bits,feedback);},{},{},stop,s.receiver_assumptions,{},
        ReceiverInputModel::unknown,{s.key,replay_epoch,{},{},s.mark_tape});
    Snapshot result;result.listening=true;result.encrypted=s.key.has_value();std::array<float,4096> block{};std::uint64_t samples=0;
    result.waveform_epoch=replay_epoch;
    result.receiver_backend=modem.backend_name();
    while(!stop.stop_requested()) {
        const auto n=input.read(block,audio::output_channels(s.mono,s.channel_mode));if(!n)break;
        samples+=modem.consume(std::span(block).first(n));
        auto c=codec.snapshot();const auto& d=modem.progress();result.intervals=c.intervals;result.authenticated_groups=c.authenticated_groups;
        result.checksum_groups=c.checksum_groups;
        result.ldpc_frames=c.ldpc_frames;result.ldpc_failed_frames=c.ldpc_failed_frames;
        result.ldpc_iterations=c.ldpc_iterations;result.ldpc_changed_bits=c.ldpc_changed_bits;
        result.decoding_stopped=c.decoding_stopped;result.coding_cycles=c.coding_cycles;
        result.failed_cycles=c.failed_cycles;result.verified_bytes=c.verified_bytes;
        result.corrected_bytes=c.corrected_bytes;result.erased_bytes=c.erased_bytes;result.evm=d.evm;result.status=c.status;++result.revision;
        if(progress)progress(result);
        if(d.physical_complete)break;
    }
    modem.finish();result.physical_complete=!stop.stop_requested()&&modem.progress().physical_complete;
    if(result.physical_complete)result.physical_completion_input_tick=modem.physical_completion_input_tick();
    codec.finish(result.physical_complete);const auto c=codec.snapshot();result.complete=c.complete;result.file=codec.result();result.source_bytes=c.source_bytes;
    if(result.physical_complete&&result.complete)result.marked_tape_epoch=modem.progress().marked_tape_epoch;
    result.encrypted=c.encrypted;result.authenticated=c.authenticated;result.authenticated_groups=c.authenticated_groups;result.checksum_groups=c.checksum_groups;
    result.decoding_stopped=c.decoding_stopped;result.coding_cycles=c.coding_cycles;
    result.failed_cycles=c.failed_cycles;result.verified_bytes=c.verified_bytes;
    result.cancelled=stop.stop_requested();result.status=c.status;result.listening=false;
    if(result.cancelled) {
        result.complete=false;result.authenticated=false;result.file.reset();
        result.status="Cancelled; transfer incomplete";
    }
    result.elapsed_seconds=static_cast<double>(samples)/input.rate;
    result.goodput_bps=result.elapsed_seconds>0?8.*static_cast<double>(result.source_bytes)/result.elapsed_seconds:0;
    if(!result.complete)result.error=result.status;
    return result;
}
}
