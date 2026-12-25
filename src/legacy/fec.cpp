#include "datapump/legacy/fec.hpp"
#include "datapump/legacy/auth.hpp"
#include "datapump/stream_codec.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace datapump::legacy::auth {
namespace {
// Six-bit armoring avoids a second hexadecimal expansion. Dots occur only
// between independently synchronized groups, never inside an armored group.
constexpr std::string_view alphabet="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+/";
constexpr std::size_t parity=48,group_bytes=24,groups_per_word=11;
constexpr std::size_t header_bytes=9,payload_per_word=255-parity-header_bytes;
constexpr std::size_t packed_limit=8500,max_words=(packed_limit+payload_per_word-1)/payload_per_word;
using datapump::Bytes;
[[noreturn]] void invalid() {throw std::invalid_argument("Legacy signed transmission could not be corrected");}
unsigned hex_digit(char c) {
    if(c>='0'&&c<='9')return static_cast<unsigned>(c-'0');
    if(c>='a'&&c<='f')return static_cast<unsigned>(c-'a'+10);
    invalid();
}
Bytes unhex(std::string_view value) {
    if(value.size()%2)invalid();
    Bytes out;out.reserve(value.size()/2);
    for(std::size_t i=0;i<value.size();i+=2)out.push_back(static_cast<std::uint8_t>((hex_digit(value[i])<<4)|hex_digit(value[i+1])));
    return out;
}
std::string hex(std::span<const std::uint8_t> value) {
    constexpr char digits[]="0123456789abcdef";
    std::string out;out.reserve(value.size()*2);
    for(auto byte:value) {out+=digits[byte>>4];out+=digits[byte&15];}
    return out;
}
std::uint16_t crc16(std::span<const std::uint8_t> bytes) {
    std::uint16_t crc=0xffff;
    for(auto byte:bytes) {
        crc^=static_cast<std::uint16_t>(byte)<<8;
        for(unsigned i=0;i<8;++i)crc=static_cast<std::uint16_t>((crc<<1)^((crc&0x8000)?0x1021:0));
    }
    return crc;
}
std::uint32_t crc32(std::span<const std::uint8_t> bytes) {
    std::uint32_t crc=0xffffffffu;
    for(auto byte:bytes) {
        crc^=byte;
        for(unsigned i=0;i<8;++i)crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return crc^0xffffffffu;
}
std::string armor(std::span<const std::uint8_t> bytes) {
    std::string out;out.reserve((bytes.size()*8+5)/6);
    unsigned accumulator=0,bits=0;
    for(auto byte:bytes) {
        accumulator=(accumulator<<8)|byte;bits+=8;
        while(bits>=6) {bits-=6;out+=alphabet[(accumulator>>bits)&63];}
    }
    if(bits)out+=alphabet[(accumulator<<(6-bits))&63];
    return out;
}
std::optional<Bytes> unarmor(std::string_view text) {
    if(text.size()<8||text.size()>40)return {};
    Bytes out;out.reserve(text.size()*6/8);
    unsigned accumulator=0,bits=0;
    for(char c:text) {
        const auto index=alphabet.find(c);if(index==std::string_view::npos)return {};
        accumulator=(accumulator<<6)|static_cast<unsigned>(index);bits+=6;
        if(bits>=8) {bits-=8;out.push_back(static_cast<std::uint8_t>(accumulator>>bits));}
    }
    if(bits>=6||(bits&&(accumulator&((1u<<bits)-1))))return {};
    return out;
}
std::vector<std::string_view> fields(std::string_view line) {
    std::vector<std::string_view> out;
    while(true) {
        const auto dot=line.find('.');out.push_back(line.substr(0,dot));
        if(dot==std::string_view::npos)break;
        line.remove_prefix(dot+1);if(out.size()>7)invalid();
    }
    return out;
}
Bytes pack(std::string_view line) {
    if(line.size()>18000||!line.starts_with("DPL1."))invalid();
    const auto parts=fields(line);
    const bool text=parts.size()==6&&parts[1]=="T";
    const bool key=parts.size()==7&&parts[1]=="K";
    if(!text&&!key)invalid();
    if(parts[2].size()!=64||parts[3].size()!=32||parts.back().size()!=400||
       (text&&(parts[4].empty()||parts[4].size()>16384))||(key&&(parts[4].empty()||parts[4].size()>360||parts[5].size()!=166)))invalid();
    Bytes result{static_cast<std::uint8_t>(text?'T':'K')};
    // Variable field length is authenticated inside DPL1 and bounded here. It
    // never determines DSP geometry, allocation ceilings, or physical finish.
    const auto variable=parts[4].size()/2;
    result.push_back(static_cast<std::uint8_t>(variable>>8));result.push_back(static_cast<std::uint8_t>(variable));
    for(std::size_t i=2;i<parts.size();++i) {
        const auto value=unhex(parts[i]);result.insert(result.end(),value.begin(),value.end());
    }
    if(result.size()>packed_limit)invalid();
    return result;
}
std::string unpack(const Bytes& bytes,bool receive_keys) {
    if(bytes.size()<251||(bytes[0]!='T'&&bytes[0]!='K'))invalid();
    const auto variable=static_cast<std::size_t>(bytes[1])*256+bytes[2];
    const auto key=bytes[0]=='K';
    if(!variable||variable>(key?180u:8192u)||bytes.size()!=251+variable+(key?83:0))invalid();
    // Only the corrected record type counts. Readable labels can disagree.
    if(key&&!receive_keys)return {};
    std::string result=key?"DPL1.K.":"DPL1.T.";
    std::size_t offset=3;
    const auto append=[&](std::size_t length) {
        if(offset!=3)result+='.';
        result+=hex(std::span(bytes).subspan(offset,length));offset+=length;
    };
    append(32);append(16);append(variable);
    if(key)append(83);
    append(200);
    return result;
}
}

std::string protect(std::string_view canonical) {
    const auto packed=pack(canonical);const auto checksum=crc32(packed);
    const auto count=(packed.size()+payload_per_word-1)/payload_per_word;
    std::string result="DPF1";
    for(std::size_t block=0;block<count;++block) {
        Bytes data{0xd1,static_cast<std::uint8_t>(count),static_cast<std::uint8_t>(block),
            static_cast<std::uint8_t>(packed.size()>>8),static_cast<std::uint8_t>(packed.size()),
            static_cast<std::uint8_t>(checksum>>24),static_cast<std::uint8_t>(checksum>>16),
            static_cast<std::uint8_t>(checksum>>8),static_cast<std::uint8_t>(checksum)};
        const auto begin=block*payload_per_word,amount=std::min(payload_per_word,packed.size()-begin);
        data.insert(data.end(),packed.begin()+static_cast<std::ptrdiff_t>(begin),packed.begin()+static_cast<std::ptrdiff_t>(begin+amount));
        const auto word=datapump::fec::rs_encode(data,parity);
        for(std::size_t group=0;group*group_bytes<word.size();++group) {
            const auto position=block*groups_per_word+group;
            Bytes packet{static_cast<std::uint8_t>(position>>8),static_cast<std::uint8_t>(position),static_cast<std::uint8_t>(word.size())};
            const auto at=group*group_bytes,n=std::min(group_bytes,word.size()-at);
            packet.insert(packet.end(),word.begin()+static_cast<std::ptrdiff_t>(at),word.begin()+static_cast<std::ptrdiff_t>(at+n));
            const auto crc=crc16(packet);packet.push_back(static_cast<std::uint8_t>(crc>>8));packet.push_back(static_cast<std::uint8_t>(crc));
            result+='.';result+=armor(packet);
        }
    }
    if(result.size()>protected_wire_limit)invalid();
    return result;
}

std::string readable_text(std::string_view text) {
    if(text.empty()||text.size()>signed_text_limit||text.find('\0')!=text.npos)invalid();
    std::string result="-signed- SQIsign\n";
    // Do not let a quoted protocol record become an independent attachment.
    // Keep all ordinary text, line endings and trailing spaces on the air.
    for(bool start=true;!text.empty();text.remove_prefix(1)) {
        if(start&&(text.starts_with("DPF1.")||text.starts_with("DPL1.")||
                   text.starts_with("-signed-")||text.starts_with("-signature-")||text.starts_with("-pubkey-")))
            result+=' ';
        const auto ch=text.front();result+=ch;start=ch=='\r'||ch=='\n';
    }
    result+='\n';return result;
}
std::string estimated_attachment(std::string_view content,bool key) {
    if(key&&(content.empty()||content.size()>180))invalid();
    std::string result=key?"-pubkey- "+std::string(content)+"\n":readable_text(content);
    // Three header bytes, 32-byte identity, 16-byte UTC and salt, data and 200-byte
    // signature. A key announcement also includes the 83-byte public key.
    std::size_t remaining=251+content.size()+(key?83:0),group=0,position=0;
    result+="DPF1";
    while(remaining) {
        const auto n=std::min(payload_per_word,remaining);
        remaining-=n;
        for(std::size_t word=n+header_bytes+parity;word;) {
            const auto data=std::min(word,group_bytes);
            if(group++%4==0)result+=key?".-pubkey-":".-signature-";
            result+='.';
            // 3-byte coordinates, coded group and CRC16, without padding.
            for(std::size_t i=0;i<((data+5)*8+5)/6;++i)result+=alphabet[position++%alphabet.size()];
            word-=data;
        }
    }
    return result;
}
std::string on_air(std::string_view canonical) {
    const auto coded=protect(canonical);
    const auto parts=fields(canonical);
    const auto value=unhex(parts[4]);
    const std::string_view content(reinterpret_cast<const char*>(value.data()),value.size());
    const bool key=parts[1]=="K";
    if(key&&content.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-%_.")!=content.npos)
        invalid();
    std::string result=key?"-pubkey- "+std::string(content)+"\n":readable_text(content);
    result+="DPF1";
    // Dot-delimited labels are outside the armor alphabet. Receivers skip
    // these tokens without charging them to the Reed-Solomon erasure budget.
    unsigned group=0;
    for(std::size_t at=4;at<coded.size();) {
        if(group++%4==0)result+=key?".-pubkey-":".-signature-";
        const auto end=coded.find('.',at+1);
        result.append(coded,at,end==coded.npos?coded.npos:end-at);
        at=end;
    }
    if(result.size()+6>protected_wire_limit)invalid();
    return result;
}

std::string recover(std::string_view wire,bool receive_keys) {
    if(wire.size()>protected_wire_limit||!wire.starts_with("DPF1."))invalid();
    struct Word {std::size_t length=0;std::array<std::uint8_t,255> bytes{};std::array<unsigned char,groups_per_word> seen{};};
    std::array<Word,max_words> words{};
    wire.remove_prefix(5);std::size_t tokens=0;
    while(true) {
        if(++tokens>1024)invalid();
        const auto dot=wire.find('.');const auto packet=unarmor(wire.substr(0,dot));
        if(packet&&packet->size()>=6) {
            const auto raw=std::span(*packet);const auto n=raw.size();
            if(crc16(raw.first(n-2))==(static_cast<unsigned>(raw[n-2])<<8|raw[n-1])) {
                const auto position=static_cast<std::size_t>(raw[0])*256+raw[1];
                const auto block=position/groups_per_word,group=position%groups_per_word,length=static_cast<std::size_t>(raw[2]);
                const auto at=group*group_bytes;
                if(block<words.size()&&length>parity+header_bytes&&length<=255&&at<length&&n==5+std::min(group_bytes,length-at)) {
                    auto& word=words[block];if(word.length&&word.length!=length)invalid();word.length=length;
                    const auto data=raw.subspan(3,n-5);
                    if(word.seen[group]==0) {
                        std::copy(data.begin(),data.end(),word.bytes.begin()+static_cast<std::ptrdiff_t>(at));word.seen[group]=1;
                    } else if(word.seen[group]==1&&!std::equal(data.begin(),data.end(),word.bytes.begin()+static_cast<std::ptrdiff_t>(at)))word.seen[group]=2;
                }
            }
        }
        if(dot==std::string_view::npos)break;
        wire.remove_prefix(dot+1);
    }
    Bytes packed;std::size_t expected_count=0,expected_length=0;std::uint32_t expected_checksum=0;
    for(std::size_t block=0;block<words.size();++block) {
        auto& stored=words[block];
        if(!stored.length) {if(block<expected_count||!expected_count)invalid();continue;}
        if(expected_count&&block>=expected_count)invalid();
        Bytes word(stored.bytes.begin(),stored.bytes.begin()+static_cast<std::ptrdiff_t>(stored.length));std::vector<std::size_t> erasures;
        for(std::size_t at=0;at<word.size();++at)if(stored.seen[at/group_bytes]!=1)erasures.push_back(at);
        // Their values may happen to be zero, but unknown locations still
        // consume parity capacity.
        datapump::fec::rs_correct(word,parity,erasures);
        const auto count=word[1];
        const auto length=static_cast<std::size_t>(word[3])*256+word[4];
        const auto checksum=(static_cast<std::uint32_t>(word[5])<<24)|(static_cast<std::uint32_t>(word[6])<<16)|
            (static_cast<std::uint32_t>(word[7])<<8)|word[8];
        if(word[0]!=0xd1||word[2]!=block||!count||count>max_words||length>packed_limit||
           count!=(length+payload_per_word-1)/payload_per_word||block>=count||word.size()!=header_bytes+std::min(payload_per_word,length-block*payload_per_word)+parity)invalid();
        if(!expected_count) {expected_count=count;expected_length=length;expected_checksum=checksum;}
        if(count!=expected_count||length!=expected_length||checksum!=expected_checksum)invalid();
        packed.insert(packed.end(),word.begin()+header_bytes,word.end()-parity);
    }
    if(packed.size()!=expected_length||crc32(packed)!=expected_checksum)invalid();
    return unpack(packed,receive_keys);
}
}
