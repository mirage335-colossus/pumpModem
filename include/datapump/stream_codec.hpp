#pragma once
#include "datapump/types.hpp"
#include <array>
#include <optional>
#include <span>
#include <string>

namespace datapump {
// Application-local metadata. None of these fields is a modem wire header.
enum class MessageKind : std::uint8_t { text=0, file=1, screenshot=2 };
struct Message {
    MessageKind kind=MessageKind::text;
    Bytes data;
    std::string filename,callsign,grid;
    bool repeatable=false;
    std::array<std::uint8_t,16> local_id{};
};
namespace fec {
// Shortened systematic GF(256) RS, polynomial 0x11d, first root alpha^0.
// Erasures are unique byte positions; mixed capacity is 2*errors+erasures<=p.
// Failure leaves codeword unchanged. Return the number of changed byte values.
Bytes rs_encode(const Bytes& data,std::size_t parity_symbols);
std::size_t rs_correct(Bytes& codeword,std::size_t parity_symbols,
    std::span<const std::size_t> erasure_positions = {});
}
}
