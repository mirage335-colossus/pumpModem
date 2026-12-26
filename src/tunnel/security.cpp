#include "datapump/tunnel/security.hpp"
#include "datapump/fast/outer_rs.hpp"
#include "datapump/fast/signing_keyfile.hpp"
#include "datapump/speculation.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <fstream>
#include <limits>
#include <utility>

namespace datapump::tunnel {
namespace {
using View=std::span<const std::uint8_t>;
constexpr std::size_t nonce_bytes=16,nonce_wire_bytes=64;
constexpr std::size_t inner_bytes=536,metadata_bytes=88,tag_bytes=32;
constexpr std::size_t signature_bytes=200;
constexpr std::size_t fast_records=(max_message_bytes+signature_bytes+fast_source_cell_bytes-1)/fast_source_cell_bytes;
constexpr std::size_t stored_bytes=std::max(max_message_records*source_cell_bytes,fast_records*fast_source_cell_bytes);
static_assert(fast_records<=max_message_records);
constexpr std::string_view wire_domain="DataPump/Satellite-Tunnel/record/v1/";
constexpr std::string_view fast_wire_domain="DataPump/Satellite-Tunnel/record/fast-v1/";
constexpr std::string_view page_wire_domain="DataPump/Satellite-Tunnel/page/v1/";
constexpr std::string_view sign_domain="DataPump/Satellite-Tunnel/SQIsign-I-v3.0-2026/v1/";
static_assert(nonce_wire_bytes+inner_bytes==std::tuple_size_v<Record>);
static_assert(metadata_bytes+source_cell_bytes+tag_bytes+2*record_parity_symbols==inner_bytes);
static_assert(metadata_bytes+fast_source_cell_bytes+tag_bytes+2*fast_record_parity_symbols==inner_bytes);
static_assert(signature_bytes==fast::signature_max_bytes(fast::SignatureAlgorithm::sqisign_i));

void require(bool good,const char* message) {if(!good)throw Error(message);}
void random_fill(std::span<std::uint8_t> bytes) {
    require(bytes.size()<=static_cast<std::size_t>(std::numeric_limits<int>::max())&&
            RAND_bytes(bytes.data(),static_cast<int>(bytes.size()))==1,
            "Satellite Tunnel random generation failed");
}
struct Secret {
    Bytes bytes;
    explicit Secret(std::size_t count):bytes(count) {}
    explicit Secret(Bytes value):bytes(std::move(value)) {}
    Secret(const Secret&)=delete;
    Secret& operator=(const Secret&)=delete;
    ~Secret(){OPENSSL_cleanse(bytes.data(),bytes.size());}
};
View view(std::string_view s) {return {reinterpret_cast<const std::uint8_t*>(s.data()),s.size()};}
void append(Bytes& a,View b){a.insert(a.end(),b.begin(),b.end());}
void number(std::span<std::uint8_t> to,std::uint64_t value) {
    for(auto i=to.size();i;--i){to[i-1]=static_cast<std::uint8_t>(value);value>>=8;}
}
std::uint64_t number(View from) {
    std::uint64_t value=0;for(auto b:from)value=(value<<8)|b;return value;
}
std::array<std::uint8_t,32> digest(View bytes) {
    std::array<std::uint8_t,32> out{};unsigned n=0;
    require(EVP_Digest(bytes.data(),bytes.size(),out.data(),&n,EVP_sha256(),nullptr)==1&&n==out.size(),
            "Satellite Tunnel source digest failed");
    return out;
}
Bytes domain(std::string_view name,std::string_view channel) {
    Bytes out(name.begin(),name.end());out.push_back(static_cast<std::uint8_t>(channel.size()));
    append(out,view(channel));return out;
}
Crypto record_key(const Keys& keys,std::string_view channel,View nonce,unsigned divider=5) {
    auto context=domain(divider==1?fast_wire_domain:wire_domain,channel);append(context,nonce);
    return keys.encryption.confidentiality_child(context);
}
Crypto page_key(const Keys& keys,std::string_view channel,View nonce) {
    auto context=domain(page_wire_domain,channel);append(context,nonce);
    return keys.encryption.confidentiality_child(context);
}
Bytes transcript(std::string_view channel,View transfer,bool file,std::int64_t utc,
                 std::size_t size,View hash,const fast::AmateurKey& signer) {
    auto out=domain(sign_domain,channel);append(out,transfer);out.push_back(file?1:0);
    std::array<std::uint8_t,12> values{};number(std::span(values).first(8),static_cast<std::uint64_t>(utc));
    number(std::span(values).last(4),size);append(out,values);append(out,hash);append(out,signer.identity());
    return out;
}
// Map uncertain bytes to the 16-bit symbols used by the existing native RS.
std::vector<std::size_t> erasures(std::span<const std::size_t> input,std::size_t first,std::size_t count) {
    std::vector<std::size_t> out;
    for(auto p:input)if(p>=first&&p-first<count) {
        const auto symbol=(p-first)/2;
        if(std::ranges::find(out,symbol)==out.end())out.push_back(symbol);
    }
    return out;
}
}

bool valid_channel(std::string_view channel) noexcept {
    if(channel.empty()||channel.size()>5)return false;
    const bool letters=channel.front()>='a'&&channel.front()<='z';
    return std::ranges::all_of(channel,[letters](unsigned char c) {
        return letters?(c>='a'&&c<='z'):(c>='0'&&c<='9');
    });
}
std::vector<KeyChoice> load_groups(const std::filesystem::path& path,
               const std::optional<std::filesystem::path>& pad) {
    std::error_code error;
    require(std::filesystem::is_regular_file(path,error),"Satellite Tunnel keyfile must be a regular file");
    std::ifstream file(path,std::ios::binary);
    std::array<char,8> header{};
    require(bool(file.read(header.data(),header.size())),"Unreadable Satellite Tunnel keyfile");
    constexpr std::array<char,8> magic{'D','P','M','K','E','Y','0','4'};
    if(header!=magic)return {{"",{Crypto::amateur(),fast::load_amateur_key(path,pad)}}};
    auto ring=fast::load_signing_keyring(path,pad);
    require(!ring.entries.empty(),"Satellite Tunnel keyring is empty");
    std::vector<KeyChoice> result;
    for(auto& entry:ring.entries) {
        require(entry.key.has_private_confidentiality(),"Satellite Tunnel requires independent private cipher roots");
        result.push_back({entry.name,{entry.key,ring.signing_key}});
    }
    return result;
}
Keys load_keys(const std::filesystem::path& path,std::string_view name,
               const std::optional<std::filesystem::path>& pad) {
    auto choices=load_groups(path,pad);
    auto selected=name.empty()?choices.begin():std::ranges::find(choices,name,&KeyChoice::name);
    require(selected!=choices.end(),"Unknown Satellite Tunnel keyring group");
    return std::move(selected->keys);
}
KeyfileGenerationResult create_keys(const std::filesystem::path& path,const std::vector<std::string>& names,
    const std::optional<std::filesystem::path>& pad,const KeyfileGenerationOptions& generation) {
    return fast::create_signing_keyring(path,names,pad,generation);
}
std::string suggest_channel() {
    // Rejection sampling keeps all 90,000 permitted suggestions equally likely.
    std::uint32_t value=0;
    constexpr std::uint32_t count=90000,limit=std::numeric_limits<std::uint32_t>::max()-
        std::numeric_limits<std::uint32_t>::max()%count;
    do {random_fill({reinterpret_cast<std::uint8_t*>(&value),sizeof(value)});}while(value>=limit);
    return std::to_string(10000+value%count);
}
std::vector<Record> seal_message(const Keys& keys,std::string_view channel,View source,bool file,std::int64_t utc,unsigned divider) {
    require(valid_channel(channel),"Satellite Tunnel channel must contain 1–5 lowercase letters or digits");
    require(source.size()<=max_message_bytes&&utc>0&&utc<253402300800LL,
            "Satellite Tunnel source or UTC exceeds the fixed local bounds");
    require(!keys.signing||keys.signing->can_sign(),"Satellite Tunnel requires a private signing key for transmission");
    std::array<std::uint8_t,16> transfer{};random_fill(transfer);
    const auto hash=digest(source);
    Secret body(Bytes(source.begin(),source.end()));
    if(keys.signing) {
        const auto signed_bytes=transcript(channel,transfer,file,utc,source.size(),hash,*keys.signing);
        const Secret signature(keys.signing->sign(fast::SignatureAlgorithm::sqisign_i,signed_bytes));
        require(signature.bytes.size()==signature_bytes,"Satellite Tunnel SQIsign-I version 3 signature geometry mismatch");
        append(body.bytes,signature.bytes);
    }
    const auto cell_bytes=source_cell_size(divider),parity=parity_symbols(divider);
    const auto source_bytes=metadata_bytes+cell_bytes;
    const auto max_records=(max_message_bytes+signature_bytes+cell_bytes-1)/cell_bytes;
    const auto total=std::max<std::size_t>(1,(body.bytes.size()+cell_bytes-1)/cell_bytes);
    require(total<=max_records,"Satellite Tunnel source exceeds selected fixed profile");
    std::vector<Record> records(total);
    for(std::size_t i=0;i<total;++i) {
        std::array<std::uint8_t,nonce_bytes> nonce{};random_fill(nonce);
        auto key=record_key(keys,channel,nonce,divider);
        Secret plain(source_bytes+tag_bytes);random_fill(plain.bytes);
        number(std::span(plain.bytes).subspan(16,8),static_cast<std::uint64_t>(utc));
        std::copy(transfer.begin(),transfer.end(),plain.bytes.begin()+24);
        number(std::span(plain.bytes).subspan(40,2),i);number(std::span(plain.bytes).subspan(42,2),total);
        number(std::span(plain.bytes).subspan(44,4),source.size());
        plain.bytes[48]=static_cast<std::uint8_t>((file?1:0)|(keys.signing?2:0));
        std::fill(plain.bytes.begin()+49,plain.bytes.begin()+56,0);
        std::copy(hash.begin(),hash.end(),plain.bytes.begin()+56);
        const auto first=i*cell_bytes;
        if(first<body.bytes.size()) {
            const auto count=std::min(cell_bytes,body.bytes.size()-first);
            std::copy_n(body.bytes.begin()+static_cast<std::ptrdiff_t>(first),count,plain.bytes.begin()+metadata_bytes);
        }
        const auto tag=key.confidentiality_mac(std::span(plain.bytes).first(source_bytes));
        require(tag.size()==tag_bytes,"Satellite Tunnel integrity geometry mismatch");
        std::copy(tag.begin(),tag.end(),plain.bytes.begin()+source_bytes);
        Secret coded(fast::outer_rs::encode(plain.bytes,parity));
        require(coded.bytes.size()==inner_bytes,"Satellite Tunnel inner record geometry mismatch");
        const Secret stream(key.confidentiality_stream(0,0,inner_bytes));
        // The public initialization has no RS parity. Repeated random
        // bytes allow a bounded vote after erasure removal before deriving the
        // per-record key. All RS, source and integrity bytes stay encrypted.
        for(std::size_t copy=0;copy<4;++copy)
            std::copy(nonce.begin(),nonce.end(),records[i].begin()+static_cast<std::ptrdiff_t>(copy*nonce_bytes));
        for(std::size_t j=0;j<inner_bytes;++j)records[i][nonce_wire_bytes+j]=coded.bytes[j]^stream.bytes[j];
    }
    return records;
}

Record seal_page(const Keys& keys,std::string_view channel,View source,std::int64_t utc) {
    require(valid_channel(channel),"Satellite Tunnel channel must contain 1–5 lowercase letters or digits");
    require(!source.empty()&&source.size()<=page_source_bytes&&utc>0&&
            utc<253402300800LL,
            "Satellite Tunnel page source or UTC exceeds the fixed local bounds");
    require(!keys.signing,"Satellite Tunnel pages require an explicitly unsigned key choice");
    constexpr std::size_t nonce_wire=64,inner=page_record_bytes-nonce_wire;
    constexpr std::size_t plain_bytes=inner-2*page_parity_symbols;
    static_assert(plain_bytes==8+page_source_bytes+32);
    std::array<std::uint8_t,nonce_bytes> nonce{};random_fill(nonce);
    Secret plain(plain_bytes);
    number(std::span(plain.bytes).first(6),static_cast<std::uint64_t>(utc));
    plain.bytes[6]=1;plain.bytes[7]=static_cast<std::uint8_t>(source.size());
    std::copy(source.begin(),source.end(),plain.bytes.begin()+8);
    auto key=page_key(keys,channel,nonce);
    const auto tag=key.confidentiality_mac(std::span(plain.bytes).first(8+page_source_bytes));
    require(tag.size()==32,"Satellite Tunnel page integrity geometry mismatch");
    std::copy(tag.begin(),tag.end(),plain.bytes.begin()+8+page_source_bytes);
    Secret coded(fast::outer_rs::encode(plain.bytes,page_parity_symbols));
    require(coded.bytes.size()==inner,"Satellite Tunnel page geometry mismatch");
    const Secret stream(key.confidentiality_stream(0,0,inner));
    Record record{};
    for(std::size_t copy=0;copy<4;++copy)
        std::copy(nonce.begin(),nonce.end(),record.begin()+static_cast<std::ptrdiff_t>(copy*nonce_bytes));
    for(std::size_t i=0;i<inner;++i)record[nonce_wire+i]=coded.bytes[i]^stream.bytes[i];
    return record;
}

static std::optional<Message> decode_page(const Keys& keys,std::string_view channel,const Record& record,
                                  std::span<const std::size_t> erased,std::array<std::uint8_t,nonce_bytes>& nonce) {
    if(!valid_channel(channel)||erased.size()>page_record_bytes||
       std::ranges::any_of(erased,[](auto p){return p>=page_record_bytes;})||
       std::ranges::any_of(std::span(record).subspan(page_record_bytes),[](auto b){return b!=0;}))return {};
    constexpr std::size_t nonce_wire=64,inner=page_record_bytes-nonce_wire;
    constexpr std::size_t plain_bytes=inner-2*page_parity_symbols;
    std::bitset<nonce_wire> missing;
    for(auto p:erased)if(p<nonce_wire)missing[p]=true;
    for(std::size_t i=0;i<nonce_bytes;++i) {
        unsigned best=0;bool tied=false;
        for(std::size_t copy=0;copy<4;++copy) {
            const auto pos=copy*nonce_bytes+i;if(missing[pos])continue;
            unsigned count=0;
            for(std::size_t other=0;other<4;++other)
                if(!missing[other*nonce_bytes+i]&&record[pos]==record[other*nonce_bytes+i])++count;
            if(count>best){best=count;nonce[i]=record[pos];tied=false;}
            else if(count==best&&nonce[i]!=record[pos])tied=true;
        }
        if(!best||tied)return {};
    }
    try {
        Secret coded(Bytes(record.begin()+nonce_wire,record.begin()+page_record_bytes));
        auto key=page_key(keys,channel,nonce);
        const Secret stream(key.confidentiality_stream(0,0,inner));
        for(std::size_t i=0;i<inner;++i)coded.bytes[i]^=stream.bytes[i];
        fast::outer_rs::correct(coded.bytes,page_parity_symbols,erasures(erased,nonce_wire,inner));
        const auto expected=key.confidentiality_mac(std::span(coded.bytes).first(8+page_source_bytes));
        if(CRYPTO_memcmp(expected.data(),coded.bytes.data()+8+page_source_bytes,32)!=0)return {};
        const auto plain=View(coded.bytes).first(plain_bytes);
        const auto size=plain[7];const auto timestamp=number(plain.first(6));
        if(plain[6]!=1||size==0||size>page_source_bytes||timestamp==0||
           timestamp>=253402300800ULL)return {};
        datapump_speculation_barrier();
        if(std::ranges::any_of(plain.subspan(8+size,page_source_bytes-size),[](auto b){return b!=0;}))return {};
        Message result;result.bytes.assign(plain.begin()+8,plain.begin()+8+size);
        result.utc=static_cast<std::int64_t>(timestamp);result.file=false;result.authenticated=false;
        return result;
    } catch(const Error&) {return {};}
}

std::optional<Message> open_page(const Keys& keys,std::string_view channel,const Record& record,
                                 std::span<const std::size_t> erased) {
    std::array<std::uint8_t,nonce_bytes> nonce{};
    return decode_page(keys,channel,record,erased,nonce);
}

struct Assembler::Impl {
    // Suppress repeated completions within the active receive session.
    // Retain only the public initialization of an integrity-checked page.
    std::array<std::optional<std::array<std::uint8_t,nonce_bytes>>,4> pages{};
    unsigned page_cursor=0;
    struct Slot {
        std::array<std::uint8_t,stored_bytes> source{};
        std::bitset<max_message_records> received{};
        std::array<std::uint8_t,16> transfer{};
        std::array<std::uint8_t,32> hash{};
        std::int64_t utc=0;
        std::uint64_t touched=0;
        std::uint32_t size=0;
        std::uint16_t blocks=0;
        std::uint8_t flags=0;
        bool occupied=false,disputed=false,delivered=false;
        void clear() noexcept {OPENSSL_cleanse(source.data(),source.size());*this={};}
    };
    Keys keys;
    std::string channel;
    unsigned divider;
    std::size_t cell_bytes,parity,max_records;
    std::array<Slot,4> slots{};
    std::uint64_t counter=0;
    Impl(Keys k,std::string c,unsigned d):keys(std::move(k)),channel(std::move(c)),divider(d),
        cell_bytes(source_cell_size(d)),parity(parity_symbols(d)),
        max_records((max_message_bytes+signature_bytes+cell_bytes-1)/cell_bytes) {
        require(valid_channel(channel),"Invalid Satellite Tunnel receive channel");
        // Detect a waveform-only credential at configuration time.
        (void)keys.encryption.confidentiality_child(domain(wire_domain,channel));
    }
    ~Impl(){for(auto& slot:slots)slot.clear();}

    std::optional<Message> accept(const Record& record,std::span<const std::size_t> erased) {
        if(erased.size()>record.size()||std::ranges::any_of(erased,[](auto p){return p>=std::tuple_size_v<Record>;}))return {};
        std::array<std::uint8_t,nonce_bytes> nonce{};
        std::bitset<nonce_wire_bytes> missing;
        for(auto p:erased)if(p<nonce_wire_bytes)missing[p]=true;
        for(std::size_t i=0;i<nonce_bytes;++i) {
            unsigned best=0;
            bool tied=false;
            for(std::size_t copy=0;copy<4;++copy) {
                const auto pos=copy*nonce_bytes+i;
                if(missing[pos])continue;
                unsigned count=0;
                for(std::size_t other=0;other<4;++other)
                    if(!missing[other*nonce_bytes+i]&&record[pos]==record[other*nonce_bytes+i])++count;
                if(count>best){best=count;nonce[i]=record[pos];tied=false;}
                else if(count==best&&nonce[i]!=record[pos])tied=true;
            }
            // Two equal copies beat two distinct singleton errors. Never
            // search ambiguous initializations or skip the record MAC.
            if(!best||tied)return {};
        }
        const auto source_bytes=metadata_bytes+cell_bytes;
        Secret coded(Bytes(record.begin()+nonce_wire_bytes,record.end()));
        try {
            auto key=record_key(keys,channel,nonce,divider);
            const Secret stream(key.confidentiality_stream(0,0,inner_bytes));
            for(std::size_t i=0;i<inner_bytes;++i)coded.bytes[i]^=stream.bytes[i];
            fast::outer_rs::correct(coded.bytes,parity,erasures(erased,nonce_wire_bytes,inner_bytes));
            const auto expected=key.confidentiality_mac(std::span(coded.bytes).first(source_bytes));
            if(CRYPTO_memcmp(expected.data(),coded.bytes.data()+source_bytes,tag_bytes)!=0)return {};
        } catch(const Error&) {return {};}
        const auto plain=View(coded.bytes).first(source_bytes);
        const auto timestamp=number(plain.subspan(16,8));
        const auto ordinal=number(plain.subspan(40,2)),blocks=number(plain.subspan(42,2));
        const auto size=number(plain.subspan(44,4));const auto flags=plain[48];
        if(timestamp==0||timestamp>=253402300800ULL||size>max_message_bytes||flags>3||
           std::ranges::any_of(plain.subspan(49,7),[](auto b){return b!=0;}))return {};
        const auto body_size=size+((flags&2)?signature_bytes:0);
        const auto expected_blocks=std::max<std::uint64_t>(1,(body_size+cell_bytes-1)/cell_bytes);
        if(blocks!=expected_blocks||blocks>max_records||ordinal>=blocks)return {};
        datapump_speculation_barrier();
        const auto transfer=plain.subspan(24,16),hash=plain.subspan(56,32);
        auto slot=std::ranges::find_if(slots,[&](const Slot& s) {
            return s.occupied&&std::equal(transfer.begin(),transfer.end(),s.transfer.begin());
        });
        if(slot==slots.end()) {
            slot=std::ranges::find_if(slots,[](const Slot& s){return !s.occupied;});
            if(slot==slots.end())slot=std::ranges::min_element(slots,{},&Slot::touched);
            slot->clear();slot->occupied=true;slot->size=static_cast<std::uint32_t>(size);
            slot->blocks=static_cast<std::uint16_t>(blocks);slot->flags=flags;slot->utc=static_cast<std::int64_t>(timestamp);
            std::copy(transfer.begin(),transfer.end(),slot->transfer.begin());
            std::copy(hash.begin(),hash.end(),slot->hash.begin());
        }
        slot->touched=++counter;
        if(slot->disputed||slot->delivered)return {};
        if(slot->size!=size||slot->blocks!=blocks||slot->flags!=flags||slot->utc!=static_cast<std::int64_t>(timestamp)||
           !std::equal(hash.begin(),hash.end(),slot->hash.begin())) {slot->disputed=true;return {};}
        const auto index=datapump_index_nospec(static_cast<std::size_t>(ordinal),max_records);
        const auto offset=index*cell_bytes;
        const auto cell=plain.subspan(metadata_bytes,cell_bytes);
        if(slot->received[index]) {
            if(!std::equal(cell.begin(),cell.end(),slot->source.begin()+static_cast<std::ptrdiff_t>(offset)))slot->disputed=true;
            return {};
        }
        std::copy(cell.begin(),cell.end(),slot->source.begin()+static_cast<std::ptrdiff_t>(offset));
        slot->received[index]=true;
        if(slot->received.count()!=blocks)return {};
        const auto source=View(slot->source).first(static_cast<std::size_t>(size));
        if(digest(source)!=slot->hash){slot->disputed=true;return {};}
        bool authenticated=false;
        if(flags&2) {
            if(!keys.signing){slot->disputed=true;return {};}
            const auto signed_bytes=transcript(channel,slot->transfer,(flags&1)!=0,slot->utc,size,hash,*keys.signing);
            authenticated=keys.signing->verify(fast::SignatureAlgorithm::sqisign_i,signed_bytes,
                View(slot->source).subspan(static_cast<std::size_t>(size),signature_bytes));
            if(!authenticated){slot->disputed=true;return {};}
        }
        Message message{Bytes(source.begin(),source.end()),(flags&1)!=0,authenticated,slot->utc};
        slot->delivered=true;
        OPENSSL_cleanse(slot->source.data(),slot->source.size());slot->received.reset();
        return message;
    }
};
Assembler::Assembler(Keys keys,std::string channel,unsigned divider):impl_(std::make_unique<Impl>(std::move(keys),std::move(channel),divider)) {}
Assembler::~Assembler()=default;
Assembler::Assembler(Assembler&&) noexcept=default;
Assembler& Assembler::operator=(Assembler&&) noexcept=default;
std::optional<Message> Assembler::push(const Record& record,std::span<const std::size_t> erased) {
    return impl_->accept(record,erased);
}
std::optional<Message> Assembler::push_page(const Record& record,std::span<const std::size_t> erased) {
    std::array<std::uint8_t,nonce_bytes> nonce{};
    auto page=decode_page(impl_->keys,impl_->channel,record,erased,nonce);
    if(!page||std::ranges::any_of(impl_->pages,[&](const auto& id){return id&&*id==nonce;}))return {};
    impl_->pages[impl_->page_cursor++%impl_->pages.size()]=nonce;
    return page;
}
void Assembler::reset(){
    for(auto& slot:impl_->slots)slot.clear();
    impl_->counter=0;impl_->pages={};impl_->page_cursor=0;
}
std::size_t Assembler::blocks_received() const noexcept {
    std::size_t count=0;for(const auto& s:impl_->slots)count+=s.received.count();return count;
}

} // namespace datapump::tunnel
