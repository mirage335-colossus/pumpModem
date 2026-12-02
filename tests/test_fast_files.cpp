#include "fast_test_key.hpp"
#include "datapump/fast/file_transfer.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/attachment.hpp"
#include "datapump/fast/modem.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stop_token>

using namespace datapump;
using namespace datapump::fast;
namespace {
constexpr std::uint32_t fast_wave_header_bytes=60;
constexpr std::uint32_t fast_wave_data_size_offset=56;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
template<class F>void rejects(F action,const char* why) {
    try{action();}catch(const Error&){return;}
    throw std::runtime_error(why);
}
struct Directory {
    std::filesystem::path path=std::filesystem::temp_directory_path()/(
        "datapump-fast-files-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Directory(){std::filesystem::create_directory(path);}
    ~Directory(){std::error_code ignored;std::filesystem::remove_all(path,ignored);}
};
void write(const std::filesystem::path& path,const Bytes& content) {
    std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(content.data()),static_cast<std::streamsize>(content.size()));
    if(!file)throw std::runtime_error("Fixture write failed");
}
void put32(std::fstream& file,std::streamoff offset,std::uint32_t value) {
    std::array<char,4> bytes{};for(unsigned i=0;i<4;++i)bytes[i]=static_cast<char>(value>>(i*8));
    file.seekp(offset);file.write(bytes.data(),bytes.size());
}
void retain_pcm_bytes(const std::filesystem::path& wave,std::uint32_t bytes) {
    std::filesystem::resize_file(wave,fast_wave_header_bytes+bytes);
    std::fstream file(wave,std::ios::in|std::ios::out|std::ios::binary);
    put32(file,4,fast_wave_header_bytes-8+bytes);
    put32(file,fast_wave_data_size_offset,bytes);
}
void test_files() {
    Directory directory;Settings settings;settings.profile=capacity_profile(Channel::wire);settings.profile.constellation=4;
    settings.profile.interleave_depth=1;settings.key=fast_test::key(Bytes(32,4));settings.quota_bytes=1024*1024;
    const auto source=directory.path/"source.bin",wave=directory.path/"transfer.wav",destination=directory.path/"received.bin";
    const Bytes content{0,255,0x80,0,1,3,5,7,0,0};write(source,content);
    bool tx_progress=false,rx_progress=false;
    const auto tx=transmit_wave(settings,source,wave,[&](const Snapshot& s) {
        tx_progress=true;check(!s.complete && !s.file,"TX never claims receiver success");
    });
    check(tx.source_bytes==content.size() && tx_progress,"streamed WAV TX source counters");
    const auto rx=receive_wave(settings,wave,[&](const Snapshot& s) {
        rx_progress=true;check(!s.complete && !s.file,"WAV receive progress remains pending until physical completion");
    });
    if(!rx.complete)throw std::runtime_error("S16 WAV loopback incomplete: "+rx.status);
    check(rx.physical_complete && rx.file && Bytes(rx.file->bytes().begin(),rx.file->bytes().end())==content && rx_progress,"streamed S16 WAV exact roundtrip");
    check(rx.file->is_attachment()&&rx.file->authenticated()&&rx.file->filename()=="source.bin"&&
          rx.source_bytes==content.size(),"Authenticated file envelope metadata or original byte count changed");
    rx.file->save(destination);check(std::filesystem::file_size(destination)==content.size(),"explicit save source size");
    rejects([&]{rx.file->save(destination);},"save must exclusively create destination");
    rejects([&]{transmit_wave(settings,source,wave);},"WAV generation must exclusively create destination");
    auto wrong=settings;wrong.key=fast_test::key(Bytes(32,5));const auto bad=receive_wave(wrong,wave);
    check(!bad.complete && !bad.file,"wrong key cannot release received WAV source");

    // Retain the full marker and a short drain for causal matched filtering.
    // Then cut a second copy before the marker and confirm EOF cannot release data.
    const auto short_drain=directory.path/"short-drain.wav";std::filesystem::copy_file(wave,short_drain);
    const auto old_size=std::filesystem::file_size(short_drain);
    const auto removed=end_silence_samples(settings.profile)*2;
    check(old_size>removed+fast_wave_header_bytes,"tail fixture size");
    const auto short_bytes=old_size-removed-fast_wave_header_bytes+2ULL*settings.profile.sample_rate;
    retain_pcm_bytes(short_drain,static_cast<std::uint32_t>(short_bytes));
    const auto marked=receive_wave(settings,short_drain);
    check(marked.physical_complete&&marked.complete&&marked.file&&marked.physical_completion_input_tick&&
        *marked.physical_completion_input_tick<=short_bytes/2&&
        Bytes(marked.file->bytes().begin(),marked.file->bytes().end())==content,
        "Verified WAV terminal did not release the exact file within the short filter drain");
    const auto no_terminal=directory.path/"without-terminal.wav";std::filesystem::copy_file(wave,no_terminal);
    const auto data_end=simulation_source_data_end_sample(settings.profile,tx.intervals);
    retain_pcm_bytes(no_terminal,static_cast<std::uint32_t>(2*data_end));
    const auto pending=receive_wave(settings,no_terminal);
    check(!pending.physical_complete&&!pending.complete&&!pending.file,"WAV EOF manufactured physical completion without an observed terminal");

    const auto malformed=directory.path/"malformed.wav";write(malformed,Bytes{1,2,3});
    rejects([&]{receive_wave(settings,malformed);},"short local WAV rejected");
    std::filesystem::copy_file(wave,malformed,std::filesystem::copy_options::overwrite_existing);
    {std::fstream file(malformed,std::ios::in|std::ios::out|std::ios::binary);put32(file,fast_wave_data_size_offset,0xfffffff0U);}
    rejects([&]{receive_wave(settings,malformed);},"oversized local WAV chunk rejected before allocation");
    std::filesystem::copy_file(wave,malformed,std::filesystem::copy_options::overwrite_existing);
    {std::fstream file(malformed,std::ios::in|std::ios::out|std::ios::binary);put32(file,40,9);}
    rejects([&]{receive_wave(settings,malformed);},"WAV epoch chunk must contain exactly eight bytes");

    const auto duplicate_epoch=directory.path/"duplicate-epoch.wav";
    std::filesystem::copy_file(wave,duplicate_epoch);
    {
        constexpr std::array<char,16> epoch_chunk{'d','p','f','e',8};
        std::fstream file(duplicate_epoch,std::ios::in|std::ios::out|std::ios::binary);
        file.seekp(0,std::ios::end);file.write(epoch_chunk.data(),epoch_chunk.size());
        put32(file,4,static_cast<std::uint32_t>(old_size+epoch_chunk.size()-8));
    }
    rejects([&]{receive_wave(settings,duplicate_epoch);},"duplicate WAV epoch after PCM must be rejected");

    const auto wrong_epoch=directory.path/"wrong-epoch.wav";
    std::filesystem::copy_file(wave,wrong_epoch);
    {
        std::fstream file(wrong_epoch,std::ios::in|std::ios::out|std::ios::binary);
        file.seekg(44);
        const auto changed=static_cast<char>(file.get()^1);
        file.seekp(44);file.put(changed);
    }
    const auto wrong_epoch_rx=receive_wave(settings,wrong_epoch);
    check(!wrong_epoch_rx.physical_complete&&!wrong_epoch_rx.complete&&!wrong_epoch_rx.file,
          "a different epoch hint cannot make the captured waveform complete");

    const auto large=directory.path/"large.bin",quota_wave=directory.path/"quota.wav";write(large,Bytes(65537,9));
    auto limited=settings;limited.quota_bytes=65536;
    rejects([&]{transmit_wave(limited,large,quota_wave);},"source quota enforced during bounded file reads");
    check(!std::filesystem::exists(quota_wave),"failed TX removes its incomplete output");
    std::stop_source cancellation;cancellation.request_stop();
    const auto cancelled_wave=directory.path/"cancelled.wav";
    rejects([&]{transmit_wave(settings,source,cancelled_wave,{},cancellation.get_token());},"cancelled TX incomplete");
    check(!std::filesystem::exists(cancelled_wave),"cancelled TX removes incomplete output");
    const auto cancelled_rx=receive_wave(settings,wave,{},cancellation.get_token());
    check(cancelled_rx.cancelled && !cancelled_rx.complete && !cancelled_rx.file,"cancelled RX cannot manufacture completion");
}
void text_wave_roundtrips() {
    Directory directory;Settings settings;settings.profile=capacity_profile(Channel::wire);
    settings.profile.interleave_depth=1;settings.quota_bytes=1024*1024;
    const std::string text=std::string("Fast text: caf\xc3\xa9\nline two")+'\0'+std::string(" tail\0",6);
    const Bytes expected(text.begin(),text.end());
    for(bool encrypted:{false,true}) {
        settings.key=encrypted?std::optional<Crypto>(fast_test::key(Bytes(32,4))):std::nullopt;
        const auto prefix=encrypted?"encrypted":"public";
        const auto wave=directory.path/(std::string(prefix)+"-text.wav");
        const auto tx=transmit_text_wave(settings,text,wave);
        check(tx.source_bytes==expected.size() && tx.encrypted==encrypted && !tx.authenticated && !tx.complete,
              "text TX counts bytes without claiming RX authentication/completion");
        const auto rx=receive_wave(settings,wave,[&](const Snapshot& progress) {
            check(progress.encrypted==encrypted && !progress.authenticated && !progress.complete && !progress.file,
                  "text progress retains chosen protection and withholds source");
        });
        check(rx.complete && rx.physical_complete && rx.file && Bytes(rx.file->bytes().begin(),rx.file->bytes().end())==expected,
              "text S16 WAV preserves UTF-8, newline and embedded zero bytes");
        check(!rx.file->is_attachment()&&rx.file->filename().empty()&&rx.file->authenticated()==encrypted,
              "Text authentication or attachment envelope changed");
        check(rx.encrypted==encrypted && rx.authenticated==encrypted,
              "public text never claims authentication");
        if(!encrypted) {
            check(rx.file->clipboard_allowed(),"short public text should remain eligible for bounded clipboard use");
            rejects([&]{rx.file->save(directory.path/(prefix+std::string("-public-save.txt")));},
                    "public text must never be exported through file save");
        }
        check(encrypted?(rx.authenticated_groups>0 && rx.checksum_groups==0):
                        (rx.authenticated_groups==0 && rx.checksum_groups>0),
              "public checksum counts remain distinct from authenticated groups");
        auto opposite=settings;
        opposite.key=encrypted?std::nullopt:std::optional<Crypto>(fast_test::key(Bytes(32,4)));
        const auto mismatch=receive_wave(opposite,wave);
        check(!mismatch.complete && !mismatch.file && !mismatch.authenticated,
              "opposite locally selected encryption mode must fail without fallback");
        const auto source=directory.path/(std::string(prefix)+"-source.bin");write(source,expected);
        const auto file_wave=directory.path/(std::string(prefix)+"-file.wav");
        if(encrypted) {
            transmit_wave(settings,source,file_wave);
            const auto file_rx=receive_wave(settings,file_wave);
            check(file_rx.complete && file_rx.file && Bytes(file_rx.file->bytes().begin(),file_rx.file->bytes().end())==expected,
                  "file payload differs from equivalent text bytes");
            check(file_rx.file->is_attachment()&&file_rx.file->filename()==std::string(prefix)+"-source.bin"&&file_rx.source_bytes==expected.size(),
                  "File transfer did not retain its exact filename metadata");
        } else {
            rejects([&]{transmit_wave(settings,source,file_wave);},"public zero-key mode must reject file TX");
            check(!std::filesystem::exists(file_wave),"public file TX rejected before creating waveform");
        }
        const auto empty_wave=directory.path/(std::string(prefix)+"-empty.wav");
        transmit_text_wave(settings,"",empty_wave);
        const auto empty=receive_wave(settings,empty_wave);
        check(empty.complete && empty.file && empty.source_bytes==0 && Bytes(empty.file->bytes().begin(),empty.file->bytes().end()).empty(),
              "empty text preserves exact endpoint in both protection modes");
        check(!empty.file->is_attachment(),"Empty text became an attachment");
        const auto empty_source=directory.path/(std::string(prefix)+"-empty.bin");write(empty_source,{});
        const auto empty_file_wave=directory.path/(std::string(prefix)+"-empty-file.wav");
        if(encrypted) {
            transmit_wave(settings,empty_source,empty_file_wave);
            const auto empty_file=receive_wave(settings,empty_file_wave);
            check(empty_file.complete&&empty_file.file&&empty_file.file->is_attachment()&&empty_file.file->size()==0&&
                  empty_file.source_bytes==0&&empty_file.file->filename()==std::string(prefix)+"-empty.bin",
                  "Empty attachment lost type, name or exact empty content");
        } else rejects([&]{transmit_wave(settings,empty_source,empty_file_wave);},"public zero-key mode must reject empty files");
        const auto oversize_wave=directory.path/(std::string(prefix)+"-oversize.wav");
        rejects([&]{transmit_text_wave(settings,std::string(text_byte_limit+1,'x'),oversize_wave);},
                "text local size limit rejected");
        check(!std::filesystem::exists(oversize_wave),"oversize text rejected before creating WAV");
    }
}
}
void dense_s16_file() {
    Directory directory;
    Settings settings;settings.profile=capacity_profile(Channel::wire);
    settings.profile.constellation=256;settings.profile.code_rate=CodeRate::three_quarters;
    settings.key=fast_test::key(Bytes(32,7));settings.quota_bytes=1024*1024;
    const auto source=directory.path/"dense.bin",wave=directory.path/"dense.wav";
    Bytes content(32768);
    for(std::size_t i=0;i<content.size();++i)content[i]=static_cast<std::uint8_t>(i);
    write(source,content);
    transmit_wave(settings,source,wave);
    const auto received=receive_wave(settings,wave);
    check(received.complete&&received.physical_complete&&received.file,
          "256-QAM must survive the production 16-bit PCM path");
    const auto destination=directory.path/"dense-received.bin";
    received.file->save(destination);
    std::ifstream input(destination,std::ios::binary);
    Bytes actual(content.size());input.read(reinterpret_cast<char*>(actual.data()),static_cast<std::streamsize>(actual.size()));
    check(input.gcount()==static_cast<std::streamsize>(content.size())&&actual==content&&input.peek()==std::char_traits<char>::eof(),
          "dense S16 transfer must preserve every byte and its exact endpoint");
}
void acoustic_wave_tail() {
    Directory directory;
    const Bytes content{0,255,0x80,42,0,0};
    const auto source=directory.path/"acoustic-source.bin";write(source,content);
    for(const auto [fft,memory]:{std::pair{16384U,4096U},std::pair{32768U,32768U}}) {
        Settings settings;settings.profile=capacity_profile(Channel::acoustic);
        settings.key=fast_test::key(Bytes(32,4));
        settings.profile.ofdm_fft_size=fft;settings.profile.ofdm_receiver_memory_samples=memory;
        settings.profile.constellation=64;settings.profile.interleave_depth=1;
        const auto wave=directory.path/(std::to_string(fft)+".wav");
        const auto prepared=prepare_xz_attachment(byte_source(content),attachment::filename_from_path(source));
        const auto estimate=estimate_transmission(settings.profile,true,prepared.encoded.size());
        transmit_wave(settings,source,wave);
        check(std::filesystem::file_size(wave)==fast_wave_header_bytes+2*estimate.samples,"OFDM WAV duration differs from exact estimate");
        const auto received=receive_wave(settings,wave);
        check(received.complete&&received.physical_complete&&received.file&&
            Bytes(received.file->bytes().begin(),received.file->bytes().end())==content,
            "Verified OFDM WAV terminal did not release the exact file");
        if(fft==16384) {
            const auto shortened=directory.path/"one-second-tail.wav";
            std::filesystem::copy_file(wave,shortened);
            const auto active=estimate.samples-end_silence_samples(settings.profile);
            const auto bytes=2*(active+settings.profile.sample_rate);
            retain_pcm_bytes(shortened,static_cast<std::uint32_t>(bytes));
            const auto accepted=receive_wave(settings,shortened);
            check(accepted.complete&&accepted.file&&accepted.physical_completion_input_tick&&
                  *accepted.physical_completion_input_tick<=bytes/2&&
                  Bytes(accepted.file->bytes().begin(),accepted.file->bytes().end())==content,
                  "Verified OFDM WAV terminal did not release the exact file within the short filter drain");
            const auto data_end=simulation_source_data_end_sample(settings.profile,estimate.intervals);
            retain_pcm_bytes(shortened,static_cast<std::uint32_t>(2*data_end));
            const auto pending=receive_wave(settings,shortened);
            check(!pending.physical_complete&&!pending.complete&&!pending.file,
                "OFDM EOF without a terminal fabricated physical completion");
        }
    }
}
void short_ssb_wave_eof() {
    Directory directory;
    Settings settings;settings.profile=capacity_profile(Channel::ssb);
    const auto wave=directory.path/"short-ssb.wav";
    transmit_text_wave(settings,"WAV prefix",wave);
    constexpr std::uint32_t pcm_bytes=2048;
    retain_pcm_bytes(wave,pcm_bytes);
    const auto pending=receive_wave(settings,wave);
    check(pending.receiver_backend=="standard-ssb" && !pending.physical_complete &&
          !pending.physical_completion_input_tick && !pending.complete && !pending.file,
          "Canonical SSB WAV EOF bypassed the standard receiver or exposed an incomplete result");
}
int main() {
    try{test_files();text_wave_roundtrips();dense_s16_file();acoustic_wave_tail();short_ssb_wave_eof();std::cout<<"fast bounded local WAV/file tests passed\n";}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
