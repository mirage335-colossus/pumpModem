#include "fast_test_key.hpp"
#include "datapump/fast/attachment.hpp"
#include "datapump/fast/compression.hpp"
#include "../src/fast/session_state.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace datapump;
using namespace datapump::fast;
namespace {
void check(bool value,const char* why){if(!value)throw Error(why);}
template<class F>void rejects(F action,const char* why){try{action();}catch(const Error&){return;}throw Error(why);}
Bytes bytes(std::string_view text){return Bytes(text.begin(),text.end());}
Bytes collect(SourceReader reader) {
    Bytes result;std::array<std::uint8_t,7> chunk{};
    while(const auto n=reader(chunk))result.insert(result.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(n));
    return result;
}
Bytes envelope(std::string_view name,const Bytes& payload) {
    // Construct wire input independently of the stricter local transmit API.
    auto result=bytes(std::string(attachment::opening)+std::string(name)+std::string(attachment::closing));
    result.insert(result.end(),payload.begin(),payload.end());return result;
}
enum class Security { amateur_zeros,shellcode,private_key,signed_amateur };
std::shared_ptr<const ReceivedFile> receive(const Bytes& source,Security security,
        std::uint64_t quota=1024*1024,bool raw=false,bool expect_success=true,
        std::optional<SourceDescription> signed_description={}) {
    auto profile=capacity_profile(Channel::wire);profile.interleave_depth=1;
    const auto key=security==Security::private_key?
        std::optional<Crypto>(fast_test::key(Bytes(32,93))):std::nullopt;
    auto encoded=raw?source:prepare_xz_source(byte_source(source),attachment::source_limit(quota)).encoded;
    const auto encoding=raw?SourceEncoding::raw:SourceEncoding::xz;
    const auto signer=security==Security::signed_amateur?std::optional{AmateurKey::generate()}:std::nullopt;
    check(!signer || signed_description.has_value(),"Signed fixture needs an explicit source description");
    auto tx=signer?StreamEncoder(profile,key,std::move(encoded),*signed_description,encoding,signer):
        StreamEncoder(profile,key,byte_source(std::move(encoded)),encoding);
    StreamDecoder rx(profile,key,quota,encoding,signer,security==Security::shellcode);
    std::array<std::uint8_t,physical_interval_bits> bits{};std::array<float,physical_interval_bits> soft{};
    while(tx.next_interval(bits)) {
        for(std::size_t i=0;i<bits.size();++i)soft[i]=bits[i]?12.f:-12.f;
        rx.push_interval(soft);
        check(!rx.result()&&!rx.snapshot().source_bytes&&!rx.snapshot().complete,"Attachment was interpreted before physical absence");
    }
    rx.finish(false);
    check(!rx.result()&&!rx.snapshot().source_bytes&&!rx.snapshot().physical_end,"EOF created attachment metadata/content");
    rx.finish(true);
    if(!expect_success) {
        check(rx.snapshot().failed&&!rx.snapshot().complete&&!rx.snapshot().source_bytes&&!rx.result(),
            "Invalid or unauthorized source published attachment metadata");return {};
    }
    check(rx.snapshot().complete&&rx.result(),"Valid completed source was rejected");
    check(rx.snapshot().source_bytes==rx.result()->size(),"Completed source count includes attachment prefix");
    return rx.result();
}
void syntax() {
    const std::string expected="#ATTACHMENT### filename.ext #ATTACHMENT### ";
    check(attachment::prefix("filename.ext")==expected,"Independent exact symmetric attachment vector changed");
    check(attachment::filename_from_path(std::filesystem::path("folder")/"filename.ext")=="filename.ext","Local path leaked into attachment basename");
    const Bytes payload{0,255,0,128,42,0};
    check(collect(attachment::source(byte_source(payload),"filename.ext",payload.size()))==envelope("filename.ext",payload),
        "Fragmented attachment source changed leading/trailing binary bytes");
    const auto exact=envelope("filename.ext",payload);
    const auto description=attachment::inspect(exact);
    check(description.filename=="filename.ext"&&description.prefix_bytes==expected.size(),"Exact leading prefix was not recognized");
    for(const auto leading:{std::string("x"),std::string("\n"),std::string("\xef\xbb\xbf"),std::string(1,'\0')}) {
        auto ordinary=bytes(leading);ordinary.insert(ordinary.end(),exact.begin(),exact.end());
        check(attachment::inspect(ordinary).prefix_bytes==0,"Nonleading attachment marker became an attachment");
    }
    for(std::size_t n=0;n<expected.size();++n)
        check(!attachment::inspect(std::span(exact).first(n)).prefix_bytes,"Truncated prefix became an attachment");
    check(!attachment::inspect(bytes("#ATTACHMENT### file.bin ###ATTACHMENT# data")).prefix_bytes,
        "Regular modem's asymmetric suffix leaked into Fast format");
    std::string utf8;for(unsigned i=0;i<127;++i)utf8+="\xc3\xa9";utf8+='x';
    const auto utf8_header=envelope(utf8,{});
    const auto utf8_description=attachment::inspect(utf8_header);
    check(utf8_description.filename=="received.bin"&&utf8_description.prefix_bytes==utf8_header.size(),
          "255-byte UTF-8 name was not safely recognized");
    rejects([&]{attachment::prefix(utf8);},"Unsafe UTF-8 filename accepted");
    rejects([&]{attachment::prefix(utf8+"x");},"256-byte filename accepted");
    for(const auto name:{std::string(""),std::string("."),std::string(".."),std::string("a/../b"),std::string("a\\b"),
                        std::string("C:x"),std::string("a\n"),std::string("a\0b",3),std::string("bad\xc0\x80"),
                        std::string("bad\xed\xa0\x80"),std::string("bad\xf4\x90\x80\x80"),std::string("a."),std::string("a "),
                        std::string("a b"),std::string("NUL.txt"),std::string("CoM1.tar.gz"),std::string("_hidden"),
                        std::string("a #ATTACHMENT###"),std::string("a #ATTACHMENT### z")}) {
        rejects([&]{attachment::prefix(name);},"Invalid or ambiguous attachment basename accepted");
    }
    for(const auto name:{std::string(""),std::string("../x"),std::string("NUL.txt"),std::string("CoM1.tar.gz"),
                         std::string("bad\xc0\x80"),std::string("caf\xc3\xa9.bin"),std::string("a\nb"),
                         std::string("a\0b",3),std::string(".hidden"),std::string("a b"),
                         std::string("a."),std::string("a "),std::string("_hidden"),std::string("-hidden")}) {
        const auto header=std::string(attachment::opening)+name+std::string(attachment::closing);
        const auto invalid=bytes(header+"body");
        const auto parsed=attachment::inspect(invalid);
        check(parsed.prefix_bytes==header.size()&&parsed.filename=="received.bin",
              "Complete invalid name was not recognized with a safe suggestion");
    }
    const auto overlong=bytes(std::string(attachment::opening)+std::string(256,'x')+
                              std::string(attachment::closing)+"body");
    check(!attachment::inspect(overlong).prefix_bytes,"Overlong name exceeded the fixed marker bound");
    const auto safe=envelope("Signal3_abc-test..tar.gz",{});
    check(attachment::inspect(safe).filename=="Signal3_abc-test..tar.gz","Safe ASCII name changed");
    check(attachment::filename_from_path(std::filesystem::path("folder")/"bad name.bin")=="received.bin",
          "Unsafe local basename did not use the fallback");
    rejects([&]{collect(attachment::source(byte_source(Bytes(4)),"a",3));},"Prefix reader bypassed content quota");
    rejects([&]{prepare_xz_attachment(byte_source(Bytes(4)),"a",3);},"Attachment compression bypassed content quota");
}
void completion_and_quotas() {
    const auto nested=envelope("inside.bin",Bytes{0,255,0});
    const auto public_attachment=envelope("caf\xc3\xa9.bin",Bytes{0,255,0,128,0});
    receive(public_attachment,Security::amateur_zeros,1024*1024,false,false);
    for(const auto security:{Security::shellcode,Security::private_key})
    for(const auto payload:{Bytes{},Bytes{0,255,0,128,0},nested}) {
        const auto original=envelope("caf\xc3\xa9.bin",payload);
        const auto result=receive(original,security);
        check(result->is_attachment()&&result->filename()=="received.bin"&&result->size()==payload.size()&&
            Bytes(result->bytes().begin(),result->bytes().end())==payload,"Completed attachment metadata/payload is not exact");
        check(result->authenticated()==(security==Security::private_key)&&
              result->save_allowed()==result->authenticated()&&result->save_allowed(true),
            "Completed local attachment must preserve authentication and current save authorization");
        const auto valid=envelope("file.bin",payload);
        const auto prepared=prepare_xz_attachment(byte_source(payload),"file.bin",payload.size());
        check(prepared.source_bytes==payload.size()&&decode_xz(prepared.encoded,valid.size())==valid,
            "TX original-byte count or encoded envelope changed");
    }
    const Bytes signed_payload{0,255,0,128,0};
    const std::string bad_header="#ATTACHMENT### NUL.txt #ATTACHMENT### ";
    auto signed_source=bytes(bad_header);
    signed_source.insert(signed_source.end(),signed_payload.begin(),signed_payload.end());
    const auto signed_result=receive(signed_source,Security::signed_amateur,1024*1024,false,true,
                                     SourceDescription{signed_payload.size(),true});
    check(signed_result->authenticated()&&signed_result->is_attachment()&&signed_result->filename()=="received.bin"&&
          !signed_result->clipboard_allowed(true)&&std::ranges::equal(signed_result->bytes(),signed_payload),
          "Signed attachment with invalid name lost its authenticated payload");
    const std::string original(signed_source.begin(),signed_source.end());
    auto different=original;
    different.replace(attachment::opening.size(),3,"CON");
    check(signed_result->matches_attachment_prefix(bad_header)&&
          !signed_result->matches_attachment_prefix(attachment::prefix("received.bin"))&&
          fast::detail::received_text_matches(*signed_result,original)&&
          !fast::detail::received_text_matches(*signed_result,different),
          "Loopback compared a replacement name instead of the exact received source");
    receive(signed_source,Security::signed_amateur,1024*1024,false,false,
            SourceDescription{signed_payload.size(),false});
    receive(signed_source,Security::amateur_zeros,1024*1024,false,false);
    for(const auto ordinary:{bytes("hello"),bytes("before #ATTACHMENT### name.bin #ATTACHMENT### body"),
                            bytes("#ATTACHMENT### broken"),
                            bytes("#ATTACHMENT### old.bin ###ATTACHMENT# body")}) {
        const auto result=receive(ordinary,Security::amateur_zeros);
        check(!result->is_attachment()&&result->filename().empty()&&Bytes(result->bytes().begin(),result->bytes().end())==ordinary,
            "Ordinary or invalid-prefix data was changed/classified as an attachment");
    }
    const auto raw=envelope("raw.bin",Bytes{0,1,0});
    const auto literal=receive(raw,Security::amateur_zeros,1024*1024,true);
    check(!literal->is_attachment()&&Bytes(literal->bytes().begin(),literal->bytes().end())==raw,"Raw wire-vector source interpretation changed");
    constexpr std::uint64_t quota=32768;
    auto payload=nested;
    payload.resize(quota,0);
    const auto maximum=envelope(std::string(255,'!'),payload);
    const auto result=receive(maximum,Security::private_key,quota);
    check(result->is_attachment()&&result->filename()=="received.bin"&&result->size()==quota,
          "Name replacement changed the maximum prefix or accepted content quota");
    receive(envelope("file.bin",Bytes(quota+1,'x')),Security::shellcode,quota,false,false);
    receive(Bytes(quota+1,'x'),Security::amateur_zeros,quota,false,false);
    auto invalid=bytes("#ATTACHMENT### ../bad #ATTACHMENT### ");invalid.resize(invalid.size()+quota+1,'x');
    receive(invalid,Security::private_key,quota,false,false);
    const auto path=std::filesystem::temp_directory_path()/("datapump-fast-envelope-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code error;std::filesystem::remove(path,error);}} cleanup{path};
    result->save(path);std::ifstream input(path,std::ios::binary);Bytes saved(quota);input.read(reinterpret_cast<char*>(saved.data()),saved.size());
    check(saved==payload&&input.peek()==std::char_traits<char>::eof(),"Saved attachment includes envelope bytes");
    rejects([&]{result->save(path);},"Attachment save overwrote a destination");
}
}
int main(){try{syntax();completion_and_quotas();std::cout<<"Fast attachment prefix, metadata, quota and completion tests passed\n";}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
