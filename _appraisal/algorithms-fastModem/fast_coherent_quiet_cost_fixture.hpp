#pragma once

#include "../../tests/fast_coherent_quiet_fixture.hpp"

#include <openssl/evp.h>

#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <numbers>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::fast::appraisal {

// Keep the existing research API names while sourcing deterministic fixture
// generation from the standalone test-owned header.
using FastCoherentQuietCostFixture = datapump::fast::test::FastCoherentQuietCostFixture;
using datapump::fast::test::make_fast_coherent_quiet_cost_fixture;

struct FastCoherentQuietCostHashes {
    std::string ring_sha256, geometry_sha256, input_sha256;
};

namespace cost_fixture_detail {
using Bytes = std::vector<unsigned char>;

inline void append_u64(Bytes& bytes, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8)
        bytes.push_back(static_cast<unsigned char>(value >> shift));
}
inline void append_double(Bytes& bytes, double value) {
    static_assert(sizeof(double) == sizeof(std::uint64_t) && std::numeric_limits<double>::is_iec559);
    append_u64(bytes, std::bit_cast<std::uint64_t>(value));
}
inline void append_complex(Bytes& bytes, std::complex<double> value) {
    append_double(bytes, value.real());
    append_double(bytes, value.imag());
}
inline void append_tag(Bytes& bytes, std::string_view value) {
    append_u64(bytes, value.size());
    bytes.insert(bytes.end(), value.begin(), value.end());
}
inline std::string sha256(std::span<const unsigned char> bytes) {
    std::array<unsigned char, 32> digest{};
    unsigned count = 0;
    if (EVP_Digest(bytes.data(), bytes.size(), digest.data(), &count, EVP_sha256(), nullptr) != 1 ||
        count != digest.size()) throw std::runtime_error("Coherent quiet fixture SHA-256 failed");
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(2 * digest.size());
    for (const auto byte : digest) {
        result.push_back(hex[byte >> 4]);
        result.push_back(hex[byte & 15]);
    }
    return result;
}
}

// Canonical v1 format: tagged, length-framed little-endian uint64 integers
// and IEEE754 binary64 bits; complex values are real then imaginary. Arrays
// retain their public order. No native struct padding or size_t bytes enter.
// Geometry includes references, all stored known/weight/offset values, cell,
// resource bounds and fixture metadata. Combined input frames both streams.
inline FastCoherentQuietCostHashes fast_coherent_quiet_cost_hashes(const FastCoherentQuietCostFixture& f) {
    using namespace cost_fixture_detail;
    using F = FastCoherentQuietCostFixture;
    Bytes ring, geometry, input;
    append_tag(ring, "fast-coherent-quiet-cost/ring/v1");
    append_u64(ring, f.ring.size());
    for (const auto value : f.ring) append_complex(ring, value);

    append_tag(geometry, "fast-coherent-quiet-cost/geometry/v1");
    append_u64(geometry, F::seed);
    for (const auto value : {F::processing_hz, F::baud, F::period, F::clock_fraction,
        F::tube_seconds, F::anchor_halfwidth_symbols}) append_double(geometry, value);
    append_u64(geometry, f.reference);
    append_u64(geometry, f.past_last);
    append_u64(geometry, f.words.size());
    for (const auto& word : f.words) {
        append_double(geometry, word.first_symbol_offset);
        append_u64(geometry, word.count);
        append_u64(geometry, word.filter_taps);
        for (const auto offset : word.symbol_offsets) append_u64(geometry, offset);
        for (const auto value : word.known) append_complex(geometry, value);
        for (const auto value : word.weights) append_complex(geometry, value);
    }
    for (const auto value : {f.cell.center_low, f.cell.center_high, f.cell.period_low,
        f.cell.period_high, f.cell.frequency_low, f.cell.frequency_high}) append_double(geometry, value);
    append_u64(geometry, f.limits.maximum_cells);
    append_u64(geometry, f.limits.maximum_depth);

    append_tag(input, "fast-coherent-quiet-cost/input/v1");
    append_u64(input, ring.size());
    input.insert(input.end(), ring.begin(), ring.end());
    append_u64(input, geometry.size());
    input.insert(input.end(), geometry.begin(), geometry.end());
    return {sha256(ring), sha256(geometry), sha256(input)};
}

inline void print_fast_coherent_quiet_cost_input(std::ostream& out,
    const FastCoherentQuietCostFixture& f, std::string_view label = "Fast coherent quiet cost probe") {
    using F = FastCoherentQuietCostFixture;
    const auto hashes = fast_coherent_quiet_cost_hashes(f);
    out << std::setprecision(17) << label << ": diagnostic_only=1 seed=" << F::seed
        << " noise=synthetic_iid_complex_gaussian template=fixed_public_math"
        << " processing_hz=" << F::processing_hz << " baud=" << F::baud
        << " nominal_period=" << F::period << " tube_seconds=" << F::tube_seconds
        << " anchor_halfwidth_symbols=" << F::anchor_halfwidth_symbols
        << " center_low=" << f.cell.center_low << " center_high=" << f.cell.center_high
        << " period_low=" << f.cell.period_low << " period_high=" << f.cell.period_high
        << " frequency_low=" << f.cell.frequency_low << " frequency_high=" << f.cell.frequency_high
        << " filter_taps=21 maximum_cells=" << f.limits.maximum_cells
        << " maximum_depth=" << f.limits.maximum_depth
        << " input_encoding=canonical_le_u64_binary64_v1"
        << " ring_sha256=" << hashes.ring_sha256
        << " geometry_sha256=" << hashes.geometry_sha256
        << " input_sha256=" << hashes.input_sha256 << std::endl;
}

} // namespace datapump::fast::appraisal
