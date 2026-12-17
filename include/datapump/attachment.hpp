#pragma once
#include "datapump/attachment_name.hpp"
#include "datapump/stream_codec.hpp"
#include <string_view>

namespace datapump::attachment {
inline constexpr std::string_view prefix="#ATTACHMENT### ";
inline constexpr std::string_view suffix=" ###ATTACHMENT# ";
inline constexpr std::size_t filename_limit=attachment_name_limit;
inline constexpr std::size_t marker_limit=prefix.size()+filename_limit+suffix.size();
// Application source convention, never modem framing. A bounded basename is
// a suggested Save name only; it never selects a path or causes a file write.
std::string marker(std::string_view filename);
std::size_t source_limit(std::size_t content_limit);
Bytes encode(const Message&,std::size_t content_limit);
// Call only on a completed, decoded source. The bounded delimiters identify
// a file even when its received basename must be replaced with received.bin.
void interpret(Message&,std::size_t content_limit);
}
