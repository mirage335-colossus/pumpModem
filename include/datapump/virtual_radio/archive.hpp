#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stop_token>
#include <string_view>
#include <vector>

namespace datapump::virtual_radio {

struct Entry {
    std::int64_t frequency_hz{};
    std::int64_t low_hz{};
    std::int64_t high_hz{};
};

// The first three fields are also the human-readable CSV row.  The remaining
// values describe how the exact, integer PCM stream is placed and replayed.
struct Clip {
    Entry entry;
    double utc{};
    int if_hz{};
    int low_offset_hz{};
    int high_offset_hz{};
    float noise_rms{};
    std::uint64_t samples{};
};

std::vector<Entry> parse_csv(std::string_view csv);

class Archive {
public:
    Archive();
    ~Archive();
    Archive(Archive&&) noexcept;
    Archive& operator=(Archive&&) noexcept;
    Archive(const Archive&) = delete;
    Archive& operator=(const Archive&) = delete;

    const std::vector<Clip>& clips() const;
    std::vector<std::int16_t> read(std::size_t index, std::uint64_t offset,
                                   std::size_t count) const;
    void append(Clip clip, std::span<const std::int16_t> samples, std::stop_token stop = {});

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::virtual_radio
