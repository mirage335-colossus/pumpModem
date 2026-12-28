#include "datapump/tunnel/security.hpp"
#include "datapump/compression.hpp"
#include "datapump/fast/signing_keyfile.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

using namespace datapump;
using namespace datapump::tunnel;
namespace {
constexpr std::int64_t utc=1800000000;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
template<class F> void refuses(F f) {
    bool rejected=false;try{f();}catch(const Error&){rejected=true;}
    check(rejected,"invalid local configuration was accepted");
}
Bytes source(std::size_t count) {
    std::mt19937 rng(389921);Bytes out(count);
    for(auto& b:out)b=static_cast<std::uint8_t>(rng());
    return out;
}
std::optional<Message> recover(Assembler& receiver,const std::vector<Record>& records,bool reverse=false) {
    std::optional<Message> out;
    for(std::size_t k=0;k<records.size();++k) {
        const auto i=reverse?records.size()-1-k:k;
        const auto result=receiver.push(records[i]);
        if(result){check(!out,"one transfer produced multiple messages");out=result;}
    }
    return out;
}
struct Temp {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("datapump-tunnel-security-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp(){check(std::filesystem::create_directory(path),"temporary key directory");}
    ~Temp(){std::error_code ignored;std::filesystem::remove_all(path,ignored);}
};
void channels() {
    for(auto name:{"0","1","10","99999","a","group"})check(valid_channel(name),"valid channel rejected");
    for(auto name:{"","100000","A","a1","1a","123 5",";","é","abc-def"})
        check(!valid_channel(name),"invalid channel accepted");
    for(int i=0;i<30;++i) {
        const auto random=suggest_channel();
        check(valid_channel(random)&&random.size()==5&&random[0]!='0',"invalid suggested channel");
    }
}
void bounded_public() {
    const Keys keys;
    Assembler receiver(keys,"0");
    for(auto size:{std::size_t{0},std::size_t{1},source_cell_bytes,source_cell_bytes+1,max_message_bytes}) {
        const auto data=source(size);
        const auto records=seal_message(keys,"0",data,false,utc);
        check(records.size()<=max_message_records,"local source exceeded fixed record geometry");
        check(!receiver.push(records.back())||records.size()==1,"partial message published");
        receiver.reset();
        const auto result=recover(receiver,records,true);
        check(result&&result->bytes==data&&!result->authenticated&&!result->file&&!result->save_allowed()&&result->utc==utc,
              "public unsigned round trip changed source or authentication");
        check(!receiver.push(records.front()),"an already delivered frame repeated the message");
        check(receiver.blocks_received()==0,"delivered message kept source cells");
        receiver.reset();
    }
    const auto data=source(1200);
    const auto records=seal_message(keys,"alpha",data,true,utc);
    Assembler wrong(keys,"beta");
    check(!recover(wrong,records)&&wrong.blocks_received()==0,"wrong channel admitted a source cell");
    Assembler right(keys,"alpha");
    const auto unsigned_file=recover(right,records);
    check(unsigned_file&&unsigned_file->file&&!unsigned_file->save_allowed(),"unsigned file acquired save permission");
    const auto other=seal_message(keys,"alpha",data,true,utc);
    check(records!=other,"fresh transfer reused its ciphertext initialization");
    refuses([&]{seal_message(keys,"mix1",data,false,utc);});
    refuses([&]{seal_message(keys,"0",data,false,0);});
    refuses([&]{seal_message(keys,"0",source(max_message_bytes+1),false,utc);});
    const Keys waveform_only{Crypto(std::array<std::uint8_t,32>{}),{}};
    refuses([&]{Assembler invalid(waveform_only,"0");});
    refuses([&]{seal_message(waveform_only,"0",data,false,utc);});
}
void repair() {
    const Keys keys;
    const auto data=source(source_cell_bytes);
    const auto records=seal_message(keys,"1",data,false,utc);
    auto damaged=records.front();
    // Keep the original eight-symbol opening damage case as a regression.
    // It affects one of four nonce copies and is repaired by majority.
    // Thirty-two independent inner symbols are the encrypted RS error limit.
    for(std::size_t i=0;i<8;++i)damaged[2*i]^=0xa7;
    for(std::size_t i=0;i<record_parity_symbols/2;++i)damaged[64+2*i]^=0x19;
    Assembler receiver(keys,"1");
    auto result=receiver.push(damaged);
    check(result&&result->bytes==data&&!result->authenticated,"RS did not repair encrypted unknown errors");
    receiver.reset();damaged=records.front();
    std::vector<std::size_t> erased;
    for(std::size_t i=0;i<16;++i){damaged[2*i]^=0x49;erased.push_back(2*i);}
    for(std::size_t i=0;i<record_parity_symbols;++i){damaged[64+2*i]^=0x73;erased.push_back(64+2*i);}
    result=receiver.push(damaged,erased);
    check(result&&result->bytes==data,"nonce merge or encrypted RS did not repair identified erasures");
    receiver.reset();damaged=records.front();
    erased.push_back(64+2*record_parity_symbols);
    check(!receiver.push(damaged,erased),"accepted more than 64 erasures");
    receiver.reset();damaged=records.front();erased.clear();
    // Reproduce the mixed loss count from the weak, interrupted 100x trial.
    for(std::size_t i=0;i<39;++i) {
        damaged[64+2*i]^=0x6d;
        if(i<28)erased.push_back(64+2*i);
    }
    result=receiver.push(damaged,erased);
    check(result&&result->bytes==data,"mixed 28 erasures and 11 unknown errors did not recover");
    receiver.reset();damaged=records.front();
    // Different unknown damage in every copy must not force a whole-copy
    // choice. The remaining three votes recover each individual byte.
    for(std::size_t copy=0;copy<4;++copy)damaged[copy*16+copy]^=0xc9;
    result=receiver.push(damaged);
    check(result&&result->bytes==data,"independent nonce-copy damage lost the record");
    receiver.reset();damaged=records.front();
    damaged[0]^=0x42;damaged[16]^=0x42;
    check(!receiver.push(damaged),"two conflicting initialization populations were accepted");
    damaged[16]^=0x01;
    result=receiver.push(damaged);
    check(result&&result->bytes==data,"two distinct singleton errors blocked an agreeing pair");
    receiver.reset();damaged[32]^=0x02;
    check(!receiver.push(damaged),"all different initialization bytes were accepted");
    damaged[48]=damaged[0];
    check(!receiver.push(damaged),"wrong leading initialization bypassed integrity");
    receiver.reset();erased={0,16,32,48};
    check(!receiver.push(records.front(),erased),"an initialization byte erased in every copy was accepted");
    for(const auto lost:std::array{std::array<std::size_t,3>{0,1,2},std::array<std::size_t,3>{0,8,16}}) {
        receiver.reset();damaged=records.front();erased.clear();
        for(std::size_t word=0;word<300;++word)if(std::ranges::find(lost,word%25)!=lost.end()) {
            for(std::size_t byte:{word*2,word*2+1}) {damaged[byte]^=0x7b;erased.push_back(byte);}
        }
        result=receiver.push(damaged,erased);
        check(result&&result->bytes==data,"three scattered default-rate stripes lost the initialization or inner RS");
    }
    receiver.reset();damaged=records.front();
    for(std::size_t i=0;i<40;++i)damaged[64+2*i]^=static_cast<std::uint8_t>(i+1);
    check(!receiver.push(damaged)&&receiver.blocks_received()==0,"uncorrectable body became data");
    check(!receiver.push(records.front(),std::array<std::size_t,1>{600}),"out-of-bounds erasure accepted");
}
void losses_and_mixing() {
    const Keys keys;
    const auto a=source(1300),b=source(1800);
    const auto first=seal_message(keys,"0",a,false,utc);
    const auto second=seal_message(keys,"0",b,false,utc+1);
    Assembler receiver(keys,"0");
    check(!receiver.push(first.front())&&!receiver.push(first.front())&&receiver.blocks_received()==1,
          "duplicate record increased independent support");
    for(std::size_t i=1;i<second.size();++i)check(!receiver.push(second[i]),"mixed records completed a message");
    const auto completed=receiver.push(second.front());
    check(completed&&completed->bytes==b&&completed->utc==utc+1,"independent transfer did not complete");
    for(std::size_t i=1;i+1<first.size();++i)check(!receiver.push(first[i]),"missing record completed a message");
    check(receiver.blocks_received()==first.size()-1,"incomplete message lost a bounded source cell");
    receiver.reset();
    check(receiver.blocks_received()==0&&!receiver.push(first.back()),"reset retained incomplete message data");
}
void pages() {
    const Keys keys;
    const Bytes payload(page_source_bytes,'a');
    const auto record=seal_page(keys,"0",payload,utc);
    check(std::ranges::all_of(std::span(record).subspan(page_coded_bytes),[](auto b){return b==0;}),
          "page did not clear fixed-record tail");
    const auto opened=open_page(keys,"0",record);
    check(opened&&opened->bytes==payload&&opened->utc==utc&&!opened->file&&
          !opened->authenticated&&!opened->save_allowed(),"unsigned page round trip failed");
    check(!open_page(keys,"1",record),"page crossed channels");
    const Keys group{Crypto::temporary(),{}};
    check(!open_page(group,"0",record),"page crossed cipher keys");
    const auto private_record=seal_page(group,"0",payload,utc);
    const auto private_page=open_page(group,"0",private_record);
    check(private_page&&private_page->bytes==payload&&!private_page->authenticated&&
          !private_page->save_allowed()&&!open_page(keys,"0",private_record),
          "private page lost confidentiality or acquired signing privileges");
    refuses([&]{(void)seal_page(keys,"0",{},utc);});
    refuses([&]{(void)seal_page(keys,"0",Bytes(22,'e'),utc);});
    refuses([&]{(void)seal_page(keys,"0",payload,0);});
    const auto signing=fast::AmateurKey::generate();
    refuses([&]{(void)seal_page(Keys{Crypto::amateur(),signing},"0",payload,utc);});
    Temp temp;const auto public_path=temp.path/"public.pub";signing.save_verification(public_path);
    const auto public_key=load_keys(public_path);
    refuses([&]{(void)seal_page(public_key,"0",payload,utc);});
    auto damaged=record;
    // Body parity is encrypted as part of the page, across both halves.
    for(std::size_t i=0;i<10;++i)damaged[page_initialization_bytes+2*i]^=static_cast<std::uint8_t>(i+1);
    const auto repaired=open_page(keys,"0",damaged);
    check(repaired&&repaired->bytes==payload,"page encrypted RS did not repair ten unknown symbols");
    // The first half carries 20 initialization equations and 60 encrypted
    // GF16 symbols. A complete first-half reception remains independently
    // decodable, with every second-half byte explicitly erased.
    std::vector<std::size_t> second_half;
    for(std::size_t i=page_record_bytes;i<page_coded_bytes;++i)second_half.push_back(i);
    const auto first_half=open_page(keys,"0",record,second_half);
    check(first_half&&first_half->bytes==payload&&!first_half->save_allowed(),
          "page failed after receiving the first half and losing the second");
    // Any eight per lane, even when the lanes saw different halves.
    for(unsigned start=0;start<40;++start) {
        std::vector<std::size_t> holes;
        for(unsigned lane=0;lane<2;++lane)for(unsigned j=0;j<32;++j) {
            const auto row=(start+lane*20+j*7)%40;
            holes.push_back((row/20)*page_record_bytes+2*(row%20)+lane);
        }
        const auto recovered=open_page(keys,"0",record,holes);
        check(recovered&&recovered->bytes==payload,"eight independent observations failed to initialize a lane");
        const auto row=(start+32*7)%40;
        holes.push_back((row/20)*page_record_bytes+2*(row%20));
        check(!open_page(keys,"0",record,holes),"seven observations invented a lane");
    }
    std::array<std::size_t,page_body_symbols+tiny_page_parity_symbols+1> too_many{};
    for(std::size_t i=0;i<too_many.size();++i) {
        const auto body_symbol=i;
        too_many[i]=body_symbol<page_body_symbols
            ? page_initialization_bytes+2*body_symbol
            : page_record_bytes+page_initialization_bytes+2*(body_symbol-page_body_symbols);
    }
    check(!open_page(keys,"0",seal_page(keys,"0",Bytes(7,'a'),utc),too_many),"page accepted excess erasures");
    // Contradictory public equations can never authorize content. Even if
    // they decode to a candidate nonce, the encrypted page MAC must reject it.
    auto contradiction=record;
    for(std::size_t i=0;i<10;++i) {
        const auto at=2*i;
        contradiction[at]^=0x01;
        contradiction[at+1]^=0x01;
    }
    check(open_page(keys,"0",contradiction).has_value()&&!open_page(keys,"0",contradiction,second_half),
          "ten corrupt initialization rows must require second-sweep repair");
    for(unsigned i=10;i<17;++i)contradiction[2*i]^=1;
    check(!open_page(keys,"0",contradiction),"page accepted excess initialization errors");
    auto tail=record;tail[page_coded_bytes]=1;
    check(!open_page(keys,"0",tail),"page accepted nonzero bytes outside fixed wire format");
    check(!open_page(keys,"0",record,std::array<std::size_t,1>{page_coded_bytes}),
          "page accepted erasure outside compact wire format");

    // All five shapes use the shared dictionary. Exercise byte crossings,
    // compact endpoints, their spills and the 128-bit page limit.
    for(std::size_t n=1;n<=21;++n) {
        const Bytes text(n,'e');
        const auto packed=text_layout(text);
        check(packed.bytes==(6*n+7)/8&&packed.compact()==(6*n<=short_page_bits),
              "dictionary page shape");
        const auto page=seal_page(keys,"0",text,253402300799LL);
        const auto msg=open_page(keys,"0",page,second_half);
        check(msg&&msg->utc==253402300799LL&&msg->bytes==text,"dictionary endpoint or UTC changed");
    }
    refuses([&]{seal_page(keys,"0",Bytes(22,'e'),utc);});
    Bytes exact(20,'e');
    exact.insert(exact.end(),2,'a');
    check(text_layout(exact).dictionary_bits==128,"maximum packed page fixture changed");
    const auto maximum=open_page(keys,"0",seal_page(keys,"0",exact,utc),second_half);
    check(maximum&&maximum->bytes==exact,"maximum packed page did not round trip");
    // Exercise maximum expansion from neighboring tokens and reject a
    // thirteenth token that would spill into a second page.
    const Bytes heartbeat{'a','b','3','p','i'};
    Bytes repeated;
    for(unsigned i=0;i<12;++i)repeated.insert(repeated.end(),heartbeat.begin(),heartbeat.end());
    repeated.insert(repeated.end(),2,' ');
    check(text_layout(repeated).dictionary_bits==128,"repeated token page fixture changed");
    const auto expanded=open_page(keys,"0",seal_page(keys,"0",repeated,utc),second_half);
    check(expanded&&expanded->bytes==repeated&&!expanded->save_allowed(),"neighboring tokens lost in a full page");
    repeated.resize(60);
    repeated.insert(repeated.end(),heartbeat.begin(),heartbeat.end());
    refuses([&]{seal_page(keys,"0",repeated,utc);});
    for(std::string_view value:{"ab3pj 1 go","ab3pj/p 10","AB3PI X","meeting at ten","AB3PI A?"}) {
        const Bytes text(value.begin(),value.end());
        const auto page=seal_page(keys,"0",text,utc);
        const auto msg=open_page(keys,"0",page,second_half);
        check(msg&&msg->bytes==text,"short text changed in transit");
        if(value=="ab3pj 1 go")check(text_layout(text).dictionary_bits==50,"50-bit dictionary fixture changed");
        if(value=="ab3pj/p 10")check(text_layout(text).dictionary_bits==51,"51-bit dictionary spill changed");
    }
    const auto bit_count=[](std::string_view value) {
        return compression::short_bit_count(Bytes(value.begin(),value.end()));
    };
    check(bit_count("ab3pi")==10&&bit_count("ab3pi 0")==18&&bit_count("ab3pi 1")==18&&
          bit_count("AB3PI")==68&&bit_count("AB3PI 0")==76,
          "shared character coding did not favor lowercase callsign heartbeat text");
    const auto check_budget=[&](const Bytes& text,std::size_t bits,std::size_t parity) {
        const auto layout=text_layout(text);
        check(layout.dictionary_bits==bits&&layout.nano()==(parity==nano_page_parity_symbols)&&
              layout.micro()==(parity>=micro_page_parity_symbols)&&
              layout.tiny()==(parity>=tiny_page_parity_symbols)&&
              layout.compact()==(parity>=short_page_parity_symbols),"page shape at a packing boundary");
        const auto encoded=seal_page(keys,"0",text,utc);
        const auto decoded=open_page(keys,"0",encoded);
        check(decoded&&decoded->bytes==text&&!decoded->authenticated&&!decoded->save_allowed(),
              "short/long protected page length class failed round trip");
        auto truncated=encoded;
        std::fill_n(truncated.begin()+page_record_bytes,page_coded_bytes-page_record_bytes,0);
        const auto partial=open_page(keys,"0",truncated,second_half);
        check(partial&&partial->bytes==text,"short/long page failed first-half-only recovery");
        // Erase the actual ciphertext, including the whole systematic
        // prefix. Check the exact GF16 repair limit and one symbol beyond.
        auto missing=second_half;
        const auto erase_symbol=[&](std::size_t i) {
            const auto at=page_initialization_bytes+2*i;
            truncated[at]=truncated[at+1]=0;
            missing.push_back(at);missing.push_back(at+1);
        };
        for(std::size_t i=0;i<parity;++i)erase_symbol(i);
        const auto repaired_page=open_page(keys,"0",truncated,missing);
        check(repaired_page&&repaired_page->bytes==text&&repaired_page->utc==utc&&
              !repaired_page->save_allowed(),"page did not use its entire erasure budget");
        erase_symbol(parity);
        check(!open_page(keys,"0",truncated,missing),"page exceeded its erasure budget");
    };
    struct Fixture {std::string_view value;std::size_t bits,parity;};
    constexpr Fixture fixtures[]{
        {"  ",8,41},{"ab3pi",10,41},{"aaa",12,40},{"ab3pi 1",18,40},
        {"   e/",25,40},{"ab3pj",26,40},{"aaaaa/",27,39},
        {"ab3pi 1 go",34,39},{"aaaaaaa/",35,38},{"ab3pj 1 go",50,38},{"ab3pj/p 10",51,32}};
    for(const auto& [value,bits,parity]:fixtures)
        check_budget(Bytes(value.begin(),value.end()),bits,parity);
    for(const auto length:{4U,5U,6U,7U,8U,16U}) {
        check_budget(Bytes(length,'Z'),0,length<=5?39:length<=7?38:32);
    }
    check(seal_page(keys,"0",heartbeat,utc)!=seal_page(keys,"0",heartbeat,utc),
          "shortest page reused initialization for identical text and time");
    refuses([&]{(void)seal_page(Keys{Crypto::amateur(),signing},"0",heartbeat,utc);});
    constexpr std::int64_t limit=std::int64_t{1}<<37;
    for(const auto& text:{heartbeat,Bytes{'a','b','3','p','j'}}) {
        for(const std::int64_t stamp:std::array<std::int64_t,4>{1,limit-1,limit,253402300799LL}) {
            const auto page=seal_page(group,"0",text,stamp);
            check(!open_page(keys,"0",page)&&!open_page(group,"1",page),"short page crossed keys or channels");
            const auto parity=stamp>=limit?tiny_page_parity_symbols:
                text==heartbeat?nano_page_parity_symbols:micro_page_parity_symbols;
            auto holes=second_half;
            for(std::size_t i=0;i<parity;++i)holes.push_back(page_initialization_bytes+2*i);
            const auto msg=open_page(group,"0",page,holes);
            check(msg&&msg->bytes==text&&msg->utc==stamp&&!msg->save_allowed(),
                  "short page lost exact UTC or text at timestamp boundary");
            holes.push_back(page_initialization_bytes+2*parity);
            check(!open_page(group,"0",page,holes),"short page UTC fallback used the wrong parity budget");
        }
    }
}
void fast_profile() {
    const Keys keys;
    const auto data=source(16000);
    const auto records=seal_message(keys,"fast",data,true,utc,1);
    check(records.size()==(data.size()+fast_source_cell_bytes-1)/fast_source_cell_bytes,
          "fast profile did not use its 384-byte source cells");
    Assembler receiver(keys,"fast",1);
    const auto result=recover(receiver,records,true);
    check(result&&result->bytes==data&&result->file&&!result->authenticated,
          "fast unsigned large transfer failed");
    Assembler wrong(keys,"fast",5);
    check(!recover(wrong,records),"fast record was accepted under default profile");
    const auto signing=fast::AmateurKey::generate();
    const auto large=source(max_message_bytes);
    const auto signed_records=seal_message(Keys{Crypto::amateur(),signing},"sign",large,true,utc,1);
    Temp temp;const auto public_path=temp.path/"public.pub";signing.save_verification(public_path);
    Assembler signed_receiver(load_keys(public_path),"sign",1);
    const auto signed_result=recover(signed_receiver,signed_records,true);
    check(signed_result&&signed_result->bytes==large&&signed_result->authenticated&&signed_result->save_allowed(),
          "fast signed large transfer failed");
}
void signatures() {
    Temp temp;
    const auto signing=fast::AmateurKey::generate();
    const auto path=temp.path/"group.pub";
    signing.save_verification(path);
    const auto verification=load_keys(path);
    check(verification.signing&&!verification.signing->can_sign(),"verification key import gained signing permission");
    const Keys sender{Crypto::amateur(),signing};
    const auto data=source(max_message_bytes);
    const Bytes text(1601,'a');
    const auto compressed=seal_message(sender,"group",text,false,utc);
    check(compressed.size()==4&&
          compressed.size()<(text.size()+200+source_cell_bytes-1)/source_cell_bytes,
          "shared dictionary record estimate did not match signed text");
    Assembler text_receiver(verification,"group");
    const auto text_result=recover(text_receiver,compressed,true);
    check(text_result&&text_result->bytes==text&&!text_result->file&&text_result->authenticated&&
          text_result->save_allowed(),"signed dictionary text failed original-byte verification");
    check(seal_message(sender,"group",text,true,utc).size()==7,"file contents were treated as text");
    Bytes calls;
    for(unsigned i=0;i<480;++i)calls.insert(calls.end(),{'a','b','3','p','i'});
    const auto packed_calls=seal_message(sender,"group",calls,false,utc);
    check(packed_calls.size()==3&&text_layout(calls).dictionary_bits==4800,
          "bulk text did not use shared multi-byte dictionary entries");
    const auto unpacked_calls=recover(text_receiver,packed_calls,true);
    check(unpacked_calls&&unpacked_calls->bytes==calls&&unpacked_calls->authenticated&&unpacked_calls->save_allowed(),
          "signed multi-record tokens changed original text or verification");
    const auto records=seal_message(sender,"group",data,true,utc);
    Assembler receiver(verification,"group");
    auto result=recover(receiver,records,true);
    check(result&&result->bytes==data&&result->file&&result->authenticated&&result->save_allowed(),
          "SQIsign-I file failed trusted verification");
    Assembler missing(Keys{},"group");
    check(!recover(missing,records),"signed file was accepted without its trusted verification key");
    refuses([&]{seal_message(verification,"group",data,false,utc);});
    const Keys private_sender{Crypto::temporary(),signing};
    const Keys private_receiver{private_sender.encryption,verification.signing};
    const auto private_records=seal_message(private_sender,"3",source(1400),false,utc+10);
    Assembler confidential(private_receiver,"3");
    result=recover(confidential,private_records);
    check(result&&result->authenticated&&result->bytes==source(1400),"private independent-root cascade failed");
    Assembler other_key(Keys{Crypto::temporary(),verification.signing},"3");
    check(!recover(other_key,private_records)&&other_key.blocks_received()==0,"different encryption key admitted a record");

    // Use the full production Fast keyfile format and its public companion.
    // This test explicitly authorizes temporary files and OS-only generation.
    const auto private_path=temp.path/"fast.key";
    KeyfileGenerationOptions generation;generation.allow_audio_fallback=true;
    const auto generated=create_keys(private_path,{"default","other"},{},generation);
    check(!generated.audio_used&&!generated.warning.empty(),"keyfile entropy provenance disappeared");
    const auto tunnel_keys=load_keys(private_path,"other");
    const auto fast_keys=fast::load_signing_keyring(private_path);
    check(fast_keys.entries.size()==2&&tunnel_keys.signing&&tunnel_keys.signing->can_sign()&&
          tunnel_keys.encryption.confidentiality_stream(17,0,96)==fast_keys.entries[1].key.confidentiality_stream(17,0,96)&&
          std::equal(tunnel_keys.signing->identity().begin(),tunnel_keys.signing->identity().end(),
                     fast_keys.signing_key->identity().begin(),fast_keys.signing_key->identity().end()),
          "Satellite Tunnel changed Fast keyfile cipher roots or signature identity");
    const auto wrong_public=load_keys(std::filesystem::path(private_path.string()+".pub"));
    Assembler wrong_signer(wrong_public,"group");
    check(!recover(wrong_signer,records),"another trusted public key authenticated the source");
    refuses([&]{load_keys(private_path,"missing");});
    const auto generated_records=seal_message(tunnel_keys,"2",source(100),false,utc);
    Assembler matched(tunnel_keys,"2");
    const auto accepted=recover(matched,generated_records);
    check(accepted&&accepted->authenticated&&accepted->bytes==source(100),"generated Fast keyfile did not carry a Tunnel message");
}
}
int main() try {
    channels();bounded_public();repair();losses_and_mixing();pages();fast_profile();signatures();
    std::cout<<"Satellite Tunnel channel, fixed record, erasure and SQIsign-I checks passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
