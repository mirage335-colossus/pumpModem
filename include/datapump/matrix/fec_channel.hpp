#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace datapump::matrix {

inline constexpr unsigned max_fec_channel = 10; // Last numbered preset.

// A channel is a public name or number. Only canonical preset spellings
// use the original one-byte address. In particular, "01" is distinct from "1".
class FecChannel {
public:
    static constexpr unsigned max_length = 5;

    constexpr FecChannel(unsigned preset = 0) {
        if (preset > max_fec_channel) throw std::invalid_argument("Invalid Matrix FEC channel preset");
        if (preset == 10) {
            label_[0] = '1';
            label_[1] = '0';
            size_ = 2;
        } else {
            label_[0] = static_cast<char>('0' + preset);
        }
    }

    static constexpr bool valid(std::string_view text) {
        if (text.empty() || text.size() > max_length) return false;
        const bool numbered = text.front() >= '0' && text.front() <= '9';
        const char first = numbered ? '0' : 'a';
        const char last = numbered ? '9' : 'z';
        for (const char c : text)
            if (c < first || c > last) return false;
        return true;
    }

    static constexpr FecChannel parse(std::string_view text) {
        if (!valid(text)) throw std::invalid_argument("FEC channel must be 1 to 5 lowercase letters (a-z) or 1 to 5 digits (0-9)");
        FecChannel result;
        result.size_ = static_cast<std::uint8_t>(text.size());
        text.copy(result.label_.data(), text.size());
        return result;
    }

    constexpr std::string_view text() const { return {label_.data(), size_}; }
    constexpr std::optional<std::uint8_t> preset() const {
        if (size_ == 1 && label_[0] >= '0' && label_[0] <= '9') return label_[0] - '0';
        if (text() == "10") return 10;
        return {};
    }
    constexpr bool operator==(const FecChannel&) const = default;

private:
    std::array<char, max_length> label_{};
    std::uint8_t size_ = 1;
};

} // namespace datapump::matrix
