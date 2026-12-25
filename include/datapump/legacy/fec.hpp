#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace datapump::legacy::auth {
inline constexpr std::size_t protected_wire_limit=32768;
// Compact the canonical DPL1 hex fields and protect them with independently
// synchronized, checksummed groups and shortened Reed-Solomon words. Output
// is one printable ASCII line beginning DPF1. and contains no newline.
std::string protect(std::string_view canonical);
// Readable prefix plus a periodically labelled protected attachment. Only
// the canonical record recovered from the attachment can authenticate text.
std::string on_air(std::string_view canonical);
std::string readable_text(std::string_view text);
// Estimate airtime without signing, generating a nonce, or reading a key.
// Key content is the public short filename. Returns framed character count
// with representative armor for variable-width PSK varicode.
std::string estimated_attachment(std::string_view content,bool key=false);
// Returns the exact canonical DPL1 line or throws. The caller must then verify
// its SQIsign signature. Error correction alone never authenticates a sender.
// With key reception disabled a corrected K record returns an empty string,
// without rebuilding its signed hexadecimal envelope.
std::string recover(std::string_view wire,bool receive_keys=true);
}
