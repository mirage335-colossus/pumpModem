#include "datapump/matrix/message.hpp"
#include "datapump/compression.hpp"
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

std::string bits(const std::vector<std::uint16_t>& words) {
    std::string result;
    for (auto word: words) for (int bit=9;bit>=0;--bit)
        result.push_back(word&(1U<<bit)?'1':'0');
    return result;
}
int main(int argc,char** argv) try {
    if (argc!=2) throw std::runtime_error("usage: compare <saved-native-receipt-log>");
    std::ifstream input(argv[1]);
    if (!input) throw std::runtime_error("cannot read saved native receipt log");
    std::vector<std::uint16_t> received;
    std::string line;
    while (std::getline(input,line)) {
        if (!line.starts_with("RECEIPT decision=0 ")) continue;
        std::istringstream row(line);
        std::string token;
        bool found=false;
        while (row>>token) if (token.starts_with("payload=")) {
            std::size_t used=0;
            const auto value=std::stoul(token.substr(8),&used);
            if (used!=token.size()-8 || value>1023) throw std::runtime_error("invalid decoded DATA word");
            received.push_back(static_cast<std::uint16_t>(value));
            found=true;
        }
        if (!found) throw std::runtime_error("saved DATA receipt has no payload");
    }
    if (received.empty()) throw std::runtime_error("saved log contains no native DATA receipts");
    const std::string expected_text="ab3pi";
    const datapump::Bytes text(expected_text.begin(),expected_text.end());
    const auto expected=datapump::matrix::encode_message(datapump::matrix::MessageKind::text,text);
    const auto codebook=datapump::compression::encode_short_bits(text,
        datapump::compression::short_max_bits_per_byte*datapump::matrix::message_text_limit);
    std::cout<<"expected_text="<<expected_text<<" source_bytes="<<text.size()<<'\n';
    std::cout<<"encoder=datapump::matrix::encode_message kind=text max_text_bytes="
             <<datapump::matrix::message_text_limit<<'\n';
    std::cout<<"production_codebook_bits=";
    for (const auto bit:codebook) std::cout<<unsigned(bit);
    std::cout<<" codebook_bit_count="<<codebook.size()<<'\n';
    std::cout<<"expected_word_count="<<expected.size()<<" expected_payload_bits="<<expected.size()*10<<" expected_words=";
    for (const auto word:expected) std::cout<<word<<' ';
    std::cout<<"expected_bits="<<bits(expected)<<'\n';
    std::cout<<"saved_native_log="<<argv[1]<<'\n';
    std::cout<<"received_word_count="<<received.size()<<" received_payload_bits="<<received.size()*10<<" received_words=";
    for (const auto word:received) std::cout<<word<<' ';
    std::cout<<"received_bits="<<bits(received)<<'\n';
    const bool matches=expected==received;
    std::cout<<"word_count_match="<<(expected.size()==received.size())<<" bits_match="<<(bits(expected)==bits(received))<<'\n';
    std::cout<<"comparison="<<(matches?"MATCH":"MISMATCH")<<'\n';
    std::cout<<"scope=post-decode source payload comparison only; no receiver or decoder invoked\n";
    return matches?0:1;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 2;
}
