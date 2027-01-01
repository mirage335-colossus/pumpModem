#include "datapump/matrix/message.hpp"
#include <bitset>
#include <iostream>

int main(int argc,char **argv){
    using namespace datapump::matrix;
    if(argc!=3 || std::string(argv[1]).size()!=10) return 2;
    const auto n=std::bitset<10>(argv[1]);
    const std::vector<std::uint16_t> words{static_cast<std::uint16_t>(n.to_ulong())};
    const auto decoded=decode_message(MessageKind::text,words);
    const std::string seen(decoded.text.begin(),decoded.text.end()), intended(argv[2]);
    const datapump::Bytes bytes(intended.begin(),intended.end());
    const auto sent=encode_message(MessageKind::text,bytes);
    const auto bits=datapump::compression::encode_short_bits(bytes,4096);
    std::cout<<"Independent check after reception, no audio or receiver input.\n"
             <<"GUI bits transcribed from calibrated/shots/020302.png "<<n
             <<" decimal "<<words[0]<<"\nProduction text decoder returned "<<seen
             <<"\nStation text from station/013148.png "<<intended<<"\nProduction encoder, "
             <<sent.size()<<" word(s), "<<bits.size()<<" dictionary bits, ";
    for(auto w:sent)std::cout<<std::bitset<10>(w);
    const bool ok=sent==words && seen==intended && bits.size()==10;
    std::cout<<"\nExact payload match "<<std::boolalpha<<ok<<"\n";
    return ok?0:1;
}
