#pragma once
#include "datapump/types.hpp"
#include <memory>
#include <optional>
#include <span>

namespace datapump::compression {
// The attachment codec adds exactly one CRC64-protected XZ stream. Verification
// accepts the same immutable input on every advance and retains no decoded data.
enum class XzStatus { checking, passed, corrupted, limited, unsupported };
class XzCheck {
public:
    explicit XzCheck(std::size_t output_limit);
    ~XzCheck();
    XzCheck(const XzCheck&)=delete;
    XzCheck& operator=(const XzCheck&)=delete;
    XzStatus advance(std::span<const std::uint8_t> input);
    std::size_t decoded_size() const;
private:
    friend Bytes decode_xz(std::span<const std::uint8_t>,std::size_t);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
class XzEncoder {
public:
    explicit XzEncoder(std::size_t input_size,std::size_t output_limit);
    ~XzEncoder();
    XzEncoder(const XzEncoder&)=delete;
    XzEncoder& operator=(const XzEncoder&)=delete;
    // Supply the same immutable whole input each time. The result is returned once.
    std::optional<Bytes> advance(std::span<const std::uint8_t> input);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
Bytes encode_xz(std::span<const std::uint8_t> input,std::size_t output_limit);
Bytes decode_xz(std::span<const std::uint8_t> input,std::size_t output_limit);
// Shared text dictionary, MSB first. Space, a/k/n/w/3/0/1 take 4 bits,
// other lowercase letters and digits 6, slash and hyphen 7, common
// punctuation 8. Other bytes use 0xff and the unchanged literal byte.
// The 0xfb branch always needs two more bits. 00 encodes exact lowercase
// "ab3pi" anywhere in text. Matrix alone uses 01 for a private attachment
// prefix collision. Reserve 10 and 11 for future callsigns or crucial
// messages by explicit request, never for ordinary compression.
// A suffix of up to nine ones cannot form a complete token. No framing
// or padding is added here.
// Limits count single-bit elements on encode and decoded bytes on decode.
inline constexpr std::size_t short_max_bits_per_byte=16;
inline constexpr std::uint16_t short_attachment_escape=0b1111101101;
std::size_t short_bit_count(std::span<const std::uint8_t> input,
                            std::size_t output_limit=default_memory_limit);
Bytes encode_short_bits(std::span<const std::uint8_t> input,
                        std::size_t output_limit=default_memory_limit);
// Decode complete prefix-code tokens through the exact supplied endpoint.
// Non-bit elements, noncanonical escapes and a truncated final token throw
// Error. No missing bits or endpoint padding are inferred or supplied.
Bytes decode_short_bits(std::span<const std::uint8_t> bits,
                        std::size_t output_limit=default_memory_limit);

struct ShortBitsDecoded { Bytes data; std::size_t consumed_bits=0; };
// Decode complete tokens, accepting up to max_padding_bits trailing ones
// only where another token cannot be completed. Return the unpadded extent.
ShortBitsDecoded decode_short_bits_with_ones_padding(std::span<const std::uint8_t> bits,
                                                     std::size_t output_limit,
                                                     std::size_t max_padding_bits);

// Application codec: one raw LZMA2 stream with an agreed fixed dictionary.
// No original-size field is needed. The decoder is a post-physical-end API;
// there is deliberately no speculative/preview entry point.
inline constexpr std::size_t lzma2_dictionary_bytes=4U*1024U*1024U;
inline constexpr std::size_t long_encoder_limit=64U*1024U*1024U;
inline constexpr std::size_t long_decoder_limit=8U*1024U*1024U;
std::size_t lzma2_encoder_workspace();
std::size_t lzma2_decoder_workspace();
// Always emits a stream, including for empty or incompressible input.
Bytes encode_lzma2(std::span<const std::uint8_t> input,
                  std::size_t output_limit=default_memory_limit,
                  std::size_t workspace_limit=long_encoder_limit);
struct Lzma2Decoded { Bytes data; std::size_t consumed_bytes=0; };
// Incremental bounded output. Stops only at the codec end; returns its exact
// consumed extent so the source layer can check fixed final zero padding.
// Truncation, malformed input, output/scratch exhaustion throw Error.
Lzma2Decoded decode_lzma2(std::span<const std::uint8_t> encoded,
                  std::size_t output_limit=default_memory_limit,
                  std::size_t workspace_limit=long_decoder_limit);
}
