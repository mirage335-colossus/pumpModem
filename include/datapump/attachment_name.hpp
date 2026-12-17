#pragma once

#include "datapump/speculation.h"
#include <string>
#include <string_view>

namespace datapump {

inline constexpr std::size_t attachment_name_limit = 255;

// Validate bytes before any Unicode, locale or path processing on receipt.
// Shellcode mode never widens this policy.
inline bool valid_attachment_name(std::string_view bytes) {
    if (bytes.empty() || bytes.size() > attachment_name_limit) return false;
    datapump_speculation_barrier();
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const auto c = bytes[datapump_index_nospec(i, bytes.size())];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) continue;
        if (i == 0 || (c != '.' && c != '-' && c != '_')) return false;
    }
    if (bytes.back() == '.') return false;

    // Windows recognizes devices even with extensions. Non-ASCII aliases
    // and names containing spaces or '$' already failed above.
    const auto stem = bytes.substr(0, bytes.find('.'));
    if (stem.size() == 3 || stem.size() == 4) {
        char upper[4]{};
        for (std::size_t i = 0; i < stem.size(); ++i) {
            const auto c = stem[datapump_index_nospec(i, stem.size())];
            upper[i] = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        }
        const std::string_view device(upper, stem.size());
        if (device == "CON" || device == "PRN" || device == "AUX" || device == "NUL" ||
            ((device.starts_with("COM") || device.starts_with("LPT")) &&
             device.back() >= '0' && device.back() <= '9')) return false;
    }
    datapump_speculation_barrier();
    return true;
}

// Only the metadata changes. The original delimiters determine the payload
// offset, and the original local path still selects the file to read.
inline std::string safe_attachment_name(std::string_view bytes) {
    return valid_attachment_name(bytes) ? std::string(bytes) : "received.bin";
}

// The host file bridge accepts up to 240 bytes. Keep the full accepted name
// in history and shorten only the dialog suggestion, preserving its suffix.
inline std::string suggested_save_filename(std::string_view name) {
    constexpr std::size_t limit = 240;
    auto suggestion = safe_attachment_name(name);
    if (suggestion.size() > limit) suggestion.erase(limit / 2, suggestion.size() - limit);
    return suggestion;
}

}
