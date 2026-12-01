#include "sync_keystream.hpp"
#include "datapump/types.hpp"
#include <algorithm>
#include <memory>
#include <span>
#include <openssl/evp.h>

namespace datapump::fast::detail {
namespace {
void generate(std::array<std::uint8_t,16> counter,std::span<std::uint8_t> result) {
    constexpr std::array<std::uint8_t,32> public_key{};
    std::ranges::fill(result,std::uint8_t{});
    const std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)>
        context(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
    int written=0;
    if(!context||EVP_EncryptInit_ex(context.get(),EVP_aes_256_ctr(),nullptr,public_key.data(),counter.data())!=1||
       EVP_EncryptUpdate(context.get(),result.data(),&written,result.data(),static_cast<int>(result.size()))!=1||
       written!=static_cast<int>(result.size()))throw Error("Fast public sync keystream failed");
}
}

const std::array<std::uint8_t,16384>& sync_keystream() {
    static const auto stream=[] {
        std::array<std::uint8_t,16384> result{};
        generate({'D','P','F','A','S','T','S','Y','N','C',0,0,0,0,0,1},result);
        return result;
    }();
    return stream;
}

const std::array<std::uint8_t,4096>& sync_block(std::uint64_t ordinal,bool terminal) {
    struct CachedWord {
        std::array<std::uint8_t,4096> bytes{};
        std::uint64_t ordinal=0;
        bool terminal=false,ready=false;
    };
    thread_local std::array<CachedWord,32> words;
    auto& word=words[ordinal%words.size()];
    if(!word.ready||word.ordinal!=ordinal||word.terminal!=terminal) {
        std::array<std::uint8_t,16> counter{'D','P','O',static_cast<std::uint8_t>(terminal?'T':'S')};
        for(unsigned i=0;i<8;++i)counter[4+i]=static_cast<std::uint8_t>(ordinal>>(56-8*i));
        // Four low counter bytes address the AES blocks within this word.
        word.ready=false;
        generate(counter,word.bytes);
        word.ordinal=ordinal;word.terminal=terminal;word.ready=true;
    }
    return word.bytes;
}

const std::array<std::uint8_t,512>& fsk_reference(FskReference domain) {
    const auto word=[](std::uint8_t marker,std::uint8_t tones=0,std::uint16_t first_block=0) {
        std::array<std::uint8_t,16> counter{'D','P','F','S','K',marker,tones};
        counter[14]=static_cast<std::uint8_t>(first_block>>8);
        counter[15]=static_cast<std::uint8_t>(first_block);
        std::array<std::uint8_t,512> result{};
        generate(counter,result);
        return result;
    };
    switch(domain) {
    case FskReference::practice: {
        static const auto result=word('P');
        return result;
    }
    case FskReference::startup: {
        static const auto result=word('A');
        return result;
    }
    case FskReference::terminal: {
        static const auto result=word('T');
        return result;
    }
    case FskReference::opening_binary: {
        // Seek to the AES block containing byte 11778 of DPFSKO with
        // the binary alphabet. The opening begins two bytes into it.
        static const auto result=word('O',2,736);
        return result;
    }
    case FskReference::opening_four: {
        static const auto result=word('O',4);
        return result;
    }
    }
    throw Error("Unknown Fast FSK reference domain");
}

}
