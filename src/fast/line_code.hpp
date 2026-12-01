#pragma once

#include "datapump/fast/profile.hpp"
#include <span>

namespace datapump::fast::detail {

LineCode resolved_line_code(const Profile&) noexcept;
bool use_differential_encoding(const Profile&) noexcept;
std::size_t line_label_block_length(const Profile&) noexcept;
std::size_t line_input_bits(const Profile&);
void encode_line_interval(const Profile&,std::span<const std::uint8_t> data,std::span<std::uint8_t> wire);
void decode_line_interval(const Profile&,std::span<const float> wire,std::span<float> data);

}
