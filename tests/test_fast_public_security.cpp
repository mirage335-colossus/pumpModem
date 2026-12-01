#include "datapump/fast/amateur_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/file_transfer.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace datapump;
using namespace datapump::fast;

namespace {
void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
Profile small_profile() {
    auto profile=capacity_profile(Channel::acoustic_short);
    profile.acoustic_ofdm=false;
    profile.ofdm_training_blocks=16;
    profile.constellation=4;
    profile.code_rate=CodeRate::half;
    profile.interleave_depth=1;
    profile.ldpc_frame_bits=1944;
    profile.symbol_rate=128;
    profile.carrier_hz=4000;
    return profile;
}
Bytes encode(const Profile& profile,const Bytes& source,const std::optional<AmateurKey>& signer={},
             SourceEncoding encoding=SourceEncoding::raw) {
    StreamEncoder encoder(profile,std::nullopt,byte_source(source),encoding,signer);
    Bytes wire;
    std::array<std::uint8_t,physical_interval_bits> interval{};
    while(encoder.next_interval(interval))wire.insert(wire.end(),interval.begin(),interval.end());
    return wire;
}
void receive(StreamDecoder& decoder,const Bytes& wire) {
    std::array<float,physical_interval_bits> interval{};
    for(std::size_t at=0;at<wire.size();at+=physical_interval_bits) {
        for(std::size_t i=0;i<interval.size();++i)interval[i]=wire[at+i]?12.F:-12.F;
        decoder.push_interval(interval);
    }
}
std::filesystem::path temporary_path(std::string_view suffix) {
    return std::filesystem::temp_directory_path()/
        ("datapump-fast-security-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+
         std::string(suffix));
}
void authentication_gate() {
    const auto profile=small_profile();
    const Bytes source{'h','e','l','l','o'};
    const auto signer=AmateurKey::generate();
    const auto wire=encode(profile,source,signer);
    StreamDecoder receiver(profile,std::nullopt,256ULL*1024*1024,SourceEncoding::raw,signer);
    receive(receiver,wire);
    receiver.finish(false);
    check(!receiver.result(),"signature alone cannot complete before physical end");
    receiver.finish(true);
    check(receiver.snapshot().complete&&receiver.snapshot().authenticated,"valid signed source authenticates after physical end");
    check(receiver.result()->bytes().size()==source.size()&&
          std::equal(source.begin(),source.end(),receiver.result()->bytes().begin()),"signature trailer is removed before presentation");
}
void invalid_authentication() {
    const auto profile=small_profile();const Bytes source{'t','r','u','s','t'};
    const auto signer=AmateurKey::generate(),wrong=AmateurKey::generate();
    const auto wire=encode(profile,source,signer);
    StreamDecoder wrong_receiver(profile,std::nullopt,256ULL*1024*1024,SourceEncoding::raw,wrong);
    receive(wrong_receiver,wire);wrong_receiver.finish(true);
    check(!wrong_receiver.result()&&wrong_receiver.snapshot().failed,"wrong trusted key rejects signed source");
    StreamDecoder unsigned_receiver(profile,std::nullopt);
    const auto unsigned_wire=encode(profile,source);
    receive(unsigned_receiver,unsigned_wire);unsigned_receiver.finish(true);
    check(unsigned_receiver.result()&&!unsigned_receiver.snapshot().authenticated,"unsigned small text remains explicitly unauthenticated");
    StreamDecoder require_signed(profile,std::nullopt,256ULL*1024*1024,SourceEncoding::raw,signer);
    receive(require_signed,unsigned_wire);require_signed.finish(true);
    check(!require_signed.result(),"unsigned stream cannot downgrade a configured signature requirement");
    StreamDecoder require_unsigned(profile,std::nullopt);
    receive(require_unsigned,wire);require_unsigned.finish(true);
    check(!require_unsigned.result(),"signed stream cannot appear in a different local mode");
}
void output_policy() {
    const auto profile=small_profile();
    const auto small_wire=encode(profile,Bytes(128,'x'));
    StreamDecoder small_receiver(profile,std::nullopt);receive(small_receiver,small_wire);small_receiver.finish(true);
    check(small_receiver.result()&&small_receiver.result()->clipboard_allowed(),"unauthenticated 128-byte text may be copied");
    const auto long_wire=encode(profile,Bytes(129,'x'));
    StreamDecoder long_receiver(profile,std::nullopt);receive(long_receiver,long_wire);long_receiver.finish(true);
    check(long_receiver.result()&&!long_receiver.result()->clipboard_allowed(),"unauthenticated text over 128 bytes cannot be copied");
    const auto path=temporary_path(".bin");
    try {
        if(small_receiver.result()) {
            try {small_receiver.result()->save(path);throw std::runtime_error("unauthenticated save unexpectedly succeeded");}
            catch(const Error&) {}
        }
    } catch(...) {std::error_code ignored;std::filesystem::remove(path,ignored);throw;}
}
void shellcode_audio_exception() {
    constexpr std::uint64_t quota=256ULL*1024*1024;
    const Bytes text(129,'x');
    Bytes source(40*1024);
    std::mt19937 random(714);
    for(auto& byte:source)byte=static_cast<std::uint8_t>(random());
    const auto attachment=prepare_xz_attachment(byte_source(source),"public.bin");
    check(attachment.encoded.size()>text_byte_limit,"Fixture must exercise the public text spool bound");
    const auto signer=AmateurKey::generate();
    const auto wrong_signer=AmateurKey::generate();
    for(const auto [channel,eligible]:std::array{
        std::pair{Channel::wire,true},std::pair{Channel::acoustic,true},
        std::pair{Channel::acoustic_short,false},std::pair{Channel::ssb,false},std::pair{Channel::fm,false}}) {
        auto profile=capacity_profile(channel);
        profile.interleave_depth=1;
        StreamDecoder text_receiver(profile,std::nullopt);
        receive(text_receiver,encode(profile,text));text_receiver.finish(true);
        check(text_receiver.result()&&!text_receiver.result()->clipboard_allowed()&&
            text_receiver.result()->clipboard_allowed(true)==eligible,
            "Clipboard exemption must use the captured channel and current Shellcode state");

        const auto wire=encode(profile,attachment.encoded,{},SourceEncoding::xz);
        StreamDecoder allowed(profile,std::nullopt,quota,SourceEncoding::xz,{},true);
        receive(allowed,wire);allowed.finish(false);
        check(!allowed.result(),"Shellcode mode cannot publish bytes before scored physical completion");
        allowed.finish(true);
        check(bool(allowed.result())==eligible,"A radio or short-acoustic profile admitted a public attachment");
        if(!eligible)continue;
        const auto file=allowed.result();
        check(file->is_attachment()&&!file->authenticated()&&file->filename()=="public.bin"&&
              std::ranges::equal(file->bytes(),source)&&!file->clipboard_allowed(true),
            "Local public attachment provenance or decoded file bytes changed");
        const auto path=temporary_path(".bin");
        struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ignored;std::filesystem::remove(path,ignored);}} cleanup{path};
        try {file->save(path);throw std::runtime_error("Revoked Shellcode mode unexpectedly allowed saving");}
        catch(const Error&) {}
        check(!std::filesystem::exists(path),"Revoked Shellcode save created a destination");
        file->save(path,true);
        std::ifstream saved(path,std::ios::binary);
        check(Bytes(std::istreambuf_iterator<char>(saved),{})==source,"Explicit local public save changed bytes");
        StreamDecoder default_policy(profile,std::nullopt,quota,SourceEncoding::xz);
        receive(default_policy,wire);default_policy.finish(true);
        check(!default_policy.result(),"Audio profile alone enabled a public attachment");
        StreamDecoder require_signed(profile,std::nullopt,quota,SourceEncoding::xz,signer,true);
        receive(require_signed,wire);require_signed.finish(true);
        check(!require_signed.result(),"Shellcode mode bypassed a configured verifier for a public attachment");
        StreamDecoder require_trusted(profile,std::nullopt,quota,SourceEncoding::xz,signer,true);
        receive(require_trusted,encode(profile,attachment.encoded,wrong_signer,SourceEncoding::xz));
        require_trusted.finish(true);
        check(!require_trusted.result(),"Shellcode mode bypassed a mismatched attachment signature");
    }
}
void amateur_zero_ciphertext() {
    const auto profile=small_profile();const Bytes source{'p','u','b','l','i','c'};
    StreamEncoder encoder(profile,std::nullopt,byte_source(source));Bytes wire;
    std::array<std::uint8_t,physical_interval_bits> interval{};
    while(encoder.next_interval(interval))wire.insert(wire.end(),interval.begin(),interval.end());
    StreamDecoder receiver(profile,std::nullopt);receive(receiver,wire);receiver.finish(true);
    check(receiver.result()&&receiver.result()->bytes().size()==source.size()&&
          std::equal(source.begin(),source.end(),receiver.result()->bytes().begin()),"AMATEUR zero stream roundtrips without claiming authentication");
    check(!receiver.snapshot().encrypted&&!receiver.snapshot().authenticated,"public zero encryption grants no confidentiality or authentication");
}
void signed_attachment() {
    const auto profile=small_profile();
    const auto signer=AmateurKey::generate();
    const auto keypath=temporary_path(".pub");
    const auto destination=temporary_path(".bin");
    struct Cleanup {
        std::filesystem::path key,destination;
        ~Cleanup() {std::error_code ec;std::filesystem::remove(key,ec);std::filesystem::remove(destination,ec);}
    } cleanup{keypath,destination};
    signer.save_verification(keypath);
    const auto verifier=AmateurKey::load(keypath);
    check(!verifier.can_sign(),"verification credential has no signing material");
    const Bytes source(173,0xa5);
    const auto input=prepare_xz_attachment(byte_source(source),"test.bin");
    const auto wire=encode(profile,input.encoded,signer,SourceEncoding::xz);
    StreamDecoder decoder(profile,std::nullopt,256ULL*1024*1024,SourceEncoding::xz,verifier);
    receive(decoder,wire);decoder.finish(true);
    check(decoder.result()&&decoder.result()->is_attachment()&&decoder.result()->authenticated()&&
        decoder.result()->filename()=="test.bin"&&std::ranges::equal(decoder.result()->bytes(),source),
        "trusted verify-only file authenticates a complete attachment");
    decoder.result()->save(destination);
    check(std::filesystem::file_size(destination)==source.size(),"authenticated attachment can be saved");

    StreamDecoder public_decoder(profile,std::nullopt,256ULL*1024*1024,SourceEncoding::xz);
    receive(public_decoder,encode(profile,input.encoded,{},SourceEncoding::xz));public_decoder.finish(true);
    check(!public_decoder.result()&&public_decoder.snapshot().failed,"public source cannot expose an attachment envelope");
    bool cannot_send=false;
    try {StreamEncoder public_key_cannot_send(profile,std::nullopt,byte_source(source),SourceEncoding::raw,verifier);}
    catch(const Error&) {cannot_send=true;}
    check(cannot_send,"peer verification key could sign a transmission");
}
void signed_wave() {
    const auto source=temporary_path("-source.txt"),wave=temporary_path(".wav");
    const auto key=temporary_path(".pub");
    struct Cleanup {
        std::array<std::filesystem::path,3> paths;
        ~Cleanup() {for(const auto& path:paths){std::error_code ec;std::filesystem::remove(path,ec);}}
    } cleanup{{source,wave,key}};
    const std::string text(180,'x');
    {std::ofstream file(source,std::ios::binary);file<<text;check(bool(file),"write Fast WAV attachment fixture");}
    Settings tx;
    tx.profile=capacity_profile(Channel::acoustic_short);
    tx.amateur_key=AmateurKey::generate();
    tx.amateur_key->save_verification(key);
    const auto emitted=transmit_wave(tx,source,wave);
    check(!emitted.encrypted&&emitted.intervals,"production TX used the requested AMATEUR signing mode");
    auto rx=tx;rx.amateur_key=AmateurKey::load(key);
    const auto received=receive_wave(rx,wave);
    check(received.physical_complete&&received.complete&&received.authenticated&&!received.encrypted&&
          received.file&&received.file->is_attachment()&&std::ranges::equal(received.file->bytes(),text),
          "production signed WAV did not expose the exact verified attachment after physical completion");
}
}

int main() {
    try {
        authentication_gate();
        invalid_authentication();
        output_policy();
        shellcode_audio_exception();
        amateur_zero_ciphertext();
        signed_attachment();
        signed_wave();
        std::cout<<"Fast public and AMATEUR security checks passed\n";
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
