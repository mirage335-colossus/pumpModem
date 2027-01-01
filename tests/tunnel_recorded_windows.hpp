#pragma once

// Build a raw IF replay pair using the timing intervals from the local
// Round Rock IC-7100 recording. The archived station PCM is used only as a
// timing/geometry reference; output audio always comes from the supplied IF.
#include "tunnel_sonate_recording_input.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace sonate_capture {

#ifdef SONATE_IF_ARCHIVE
inline void save_station_windows(const fs::path& directory,
                                 std::span<const float> pcm, double dial,
                                 std::span<const double> dials = {}) {
    if (!dials.empty() && dials.size() != pass_samples / (4 * rate))
        throw std::invalid_argument("station replay requires a dial per key");
    constexpr auto station = "station/pass-1798801510807815-0/capture.tsv";
    constexpr std::size_t expected_rows = 10'874;
    constexpr std::uint64_t expected_samples = 10'220'640;
    constexpr std::size_t expected_gaps = 64;
    if (pcm.size() != pass_samples)
        throw std::invalid_argument("station-window input must cover the 384-second IF pass");
    if (!std::isfinite(dial) || dial <= 0.)
        throw std::invalid_argument("station-window dial must be a positive finite frequency");

    const auto index_path = fs::path(SONATE_IF_ARCHIVE) / station;
    std::ifstream index(index_path);
    if (!index) throw std::runtime_error("cannot open archived Round Rock station timing map");
    std::ofstream raw(directory / "capture.f32le", std::ios::binary);
    std::ofstream map(directory / "capture.tsv");
    if (!raw || !map) throw std::runtime_error("cannot create station-window IF capture pair");
    map << "seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples\n"
        << std::setprecision(17);

    std::string line;
    if (!std::getline(index, line) ||
        line != "seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples\tstart_hz\tend_hz\tview_utc\tview_samples\tview_offset_hz\tview_start_hz\tview_end_hz")
        throw std::runtime_error("unexpected Round Rock station timing-map header");
    std::size_t rows = 0, gaps = 0;
    std::uint64_t source_expected = 0, source_run = 0, run_samples = 0;
    std::uint64_t packed = 0;
    std::uint64_t previous_sequence = 0;
    double previous_end = 0., max_run_drift_samples = 0.;
    double min_gap = std::numeric_limits<double>::infinity(), max_gap = 0., total_gap = 0.;
    bool have_row = false, have_run = false;
    while (std::getline(index, line)) {
        if (line.empty()) continue;
        std::array<std::string_view, 14> fields{};
        std::string_view remaining(line);
        for (std::size_t i = 0; i < fields.size(); ++i) {
            const auto tab = remaining.find('\t');
            if ((tab == remaining.npos) != (i + 1 == fields.size()))
                throw std::runtime_error("malformed Round Rock timing-map row");
            fields[i] = remaining.substr(0, tab);
            if (tab != remaining.npos) remaining.remove_prefix(tab + 1);
        }
        const auto parse_u64 = [](std::string_view value) {
            std::uint64_t out{};
            const auto result = std::from_chars(value.data(), value.data() + value.size(), out);
            if (result.ec != std::errc{} || result.ptr != value.data() + value.size())
                throw std::runtime_error("invalid integer in Round Rock timing map");
            return out;
        };
        const auto parse_double = [](std::string_view value) {
            std::string copy(value);
            std::size_t used = 0;
            const auto out = std::stod(copy, &used);
            if (used != copy.size() || !std::isfinite(out))
                throw std::runtime_error("invalid timestamp in Round Rock timing map");
            return out;
        };
        const auto sequence = parse_u64(fields[0]);
        const double utc = parse_double(fields[1]);
        const auto original_offset = parse_u64(fields[5]);
        const auto count = parse_u64(fields[6]);
        const bool discontinuity = fields[4] == "1";
        if ((fields[4] != "0" && fields[4] != "1") || fields[3] != "FM-D" ||
            !count || count > 48'000 || (have_row && sequence <= previous_sequence) ||
            original_offset != source_expected)
            throw std::runtime_error("invalid Round Rock station capture geometry");
        if (discontinuity) {
            ++gaps;
            source_run = static_cast<std::uint64_t>(std::llround((utc - opening) * rate));
            run_samples = 0;
            have_run = true;
        } else if (!have_run) {
            throw std::runtime_error("Round Rock capture begins without a discontinuity");
        }
        const double run_utc = opening + double(source_run + run_samples) / rate;
        max_run_drift_samples = std::max(max_run_drift_samples,
                                         std::abs(utc - run_utc) * rate);
        const std::uint64_t source_at = source_run + run_samples;
        if (source_at > pcm.size() || count > pcm.size() - source_at)
            throw std::runtime_error("Round Rock interval maps outside the 384-second IF input");

        if (discontinuity && have_row) {
            const double gap_seconds = utc - previous_end;
            if (!(gap_seconds > 0.))
                throw std::runtime_error("Round Rock discontinuity does not advance UTC");
            min_gap = std::min(min_gap, gap_seconds);
            max_gap = std::max(max_gap, gap_seconds);
            total_gap += gap_seconds;
        }
        if (!dials.empty()) {
            const double next = dials[source_at / (4 * rate)];
            if ((!discontinuity && dial != next) || next != dials[(source_at + count - 1) / (4 * rate)])
                throw std::runtime_error("tracked dial changed inside an uninterrupted RX window");
            dial = next;
        }
        map << rows << '\t' << utc << '\t' << dial << "\tIF\t" << discontinuity
            << '\t' << packed << '\t' << count << '\n';
        const auto* samples = pcm.data() + static_cast<std::size_t>(source_at);
        if constexpr (std::endian::native == std::endian::little) {
            raw.write(reinterpret_cast<const char*>(samples),
                      std::streamsize(count * sizeof(float)));
        } else {
            for (std::uint64_t i = 0; i < count; ++i) {
                const auto bytes = std::bit_cast<std::array<unsigned char, 4>>(samples[i]);
                std::array<unsigned char, 4> little{bytes[3], bytes[2], bytes[1], bytes[0]};
                raw.write(reinterpret_cast<const char*>(little.data()), 4);
            }
        }
        if (!raw) throw std::runtime_error("short station-window IF audio write");
        packed += count;
        source_expected += count;
        run_samples += count;
        previous_end = utc + double(count) / rate;
        previous_sequence = sequence;
        have_row = true;
        ++rows;
    }
    raw.close();
    map.close();
    if (!index.eof() || !raw || !map)
        throw std::runtime_error("failed while writing station-window IF capture pair");
    if (rows != expected_rows || packed != expected_samples || gaps != expected_gaps)
        throw std::runtime_error("Round Rock station capture no longer matches validated geometry");
    std::cout << "Round Rock timing rows " << rows << " captured-samples " << packed
              << " discontinuities " << gaps << " max-within-run-timestamp-drift-samples "
              << std::setprecision(4) << max_run_drift_samples
              << " gap-seconds min/mean/max " << min_gap << '/' << total_gap / (gaps - 1)
              << '/' << max_gap << " (each interval anchored to nearest IF sample)\n";
}
#endif

} // namespace sonate_capture
