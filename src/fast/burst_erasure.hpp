#pragma once

#include "datapump/fast/outer_rs.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <openssl/crypto.h>
#include <span>
#include <utility>
#include <vector>

namespace datapump::fast::detail {

inline constexpr unsigned max_burst_data_cycles = 32;
inline constexpr unsigned max_burst_parity_cycles = 4;

namespace burst_erasure_detail {

inline void validate_geometry(std::size_t data_count, std::size_t parity_count,
                              std::size_t row_bytes) {
    if (!data_count || data_count > max_burst_data_cycles ||
        !parity_count || parity_count > max_burst_parity_cycles ||
        !row_bytes || row_bytes % 2)
        throw Error("Invalid Fast burst repair geometry");
}

// Distinct data and parity points make every square Cauchy submatrix
// invertible. XOR is subtraction in this field.
inline std::uint16_t coefficient(unsigned parity, unsigned data) {
    return outer_rs::detail::field().div(
        1, static_cast<std::uint16_t>((max_burst_data_cycles + parity) ^ data));
}

inline void add_scaled(Bytes& target, const Bytes& source, std::uint16_t factor) {
    if (!factor) return;
    const auto& field = outer_rs::detail::field();
    for (std::size_t offset = 0; offset < target.size(); offset += 2) {
        const auto word = static_cast<std::uint16_t>((unsigned(source[offset]) << 8) | source[offset + 1]);
        const auto product = field.mul(factor, word);
        target[offset] ^= static_cast<std::uint8_t>(product >> 8);
        target[offset + 1] ^= static_cast<std::uint8_t>(product);
    }
}

using Matrix = std::array<std::array<std::uint16_t, 2 * max_burst_parity_cycles>,
                          max_burst_parity_cycles>;

struct RepairScratch {
    std::array<Bytes,max_burst_parity_cycles> residuals,recovered;
    ~RepairScratch() {
        for(auto& row:residuals)OPENSSL_cleanse(row.data(),row.size());
        for(auto& row:recovered)OPENSSL_cleanse(row.data(),row.size());
    }
};

inline void invert(Matrix& matrix, unsigned width) {
    const auto& field = outer_rs::detail::field();
    for (unsigned column = 0; column < width; ++column) {
        // The leading minors are Cauchy submatrices, so each pivot is
        // nonzero and no row search is required.
        const auto scale = matrix[column][column];
        for (unsigned entry = column; entry < 2 * width; ++entry)
            matrix[column][entry] = field.div(matrix[column][entry], scale);
        for (unsigned row = 0; row < width; ++row) {
            if (row == column) continue;
            const auto factor = matrix[row][column];
            for (unsigned entry = column; entry < 2 * width; ++entry)
                matrix[row][entry] ^= field.mul(factor, matrix[column][entry]);
        }
    }
}

} // namespace burst_erasure_detail

inline std::vector<Bytes> burst_parity(std::span<const Bytes> data, unsigned parity_count) {
    const auto row_bytes = data.empty() ? 0 : data.front().size();
    burst_erasure_detail::validate_geometry(data.size(), parity_count, row_bytes);
    for (const auto& row : data)
        if (row.size() != row_bytes) throw Error("Mismatched Fast burst repair row size");

    std::vector<Bytes> parity(parity_count, Bytes(row_bytes));
    for (unsigned row = 0; row < parity_count; ++row)
        for (unsigned column = 0; column < data.size(); ++column)
            burst_erasure_detail::add_scaled(parity[row], data[column],
                burst_erasure_detail::coefficient(row, column));
    return parity;
}

// The caller supplies integrity-checked rows at their original timed positions.
// Only missing data rows are filled, and only after a complete solution exists.
inline bool repair_burst(std::span<std::optional<Bytes>> rows, unsigned data_count,
                         std::size_t row_bytes) {
    if (rows.size() <= data_count) throw Error("Invalid Fast burst repair geometry");
    const auto parity_count = rows.size() - data_count;
    burst_erasure_detail::validate_geometry(data_count, parity_count, row_bytes);
    for (const auto& row : rows)
        if (row && row->size() != row_bytes) throw Error("Mismatched Fast burst repair row size");

    std::array<unsigned, max_burst_parity_cycles> missing{};
    unsigned missing_count = 0;
    for (unsigned column = 0; column < data_count; ++column) {
        if (rows[column]) continue;
        if (missing_count == parity_count) return false;
        missing[missing_count++] = column;
    }
    if (!missing_count) return true;

    std::array<unsigned, max_burst_parity_cycles> checks{};
    unsigned check_count = 0;
    for (unsigned row = 0; row < parity_count && check_count < missing_count; ++row)
        if (rows[data_count + row]) checks[check_count++] = row;
    if (check_count != missing_count) return false;

    burst_erasure_detail::Matrix matrix{};
    burst_erasure_detail::RepairScratch scratch;
    auto& residuals=scratch.residuals;
    for (unsigned row = 0; row < missing_count; ++row) {
        const auto check = checks[row];
        residuals[row] = *rows[data_count + check];
        for (unsigned column = 0; column < data_count; ++column)
            if (rows[column])
                burst_erasure_detail::add_scaled(residuals[row], *rows[column],
                    burst_erasure_detail::coefficient(check, column));
        for (unsigned column = 0; column < missing_count; ++column)
            matrix[row][column] = burst_erasure_detail::coefficient(check, missing[column]);
        matrix[row][missing_count + row] = 1;
    }
    burst_erasure_detail::invert(matrix, missing_count);

    auto& recovered=scratch.recovered;
    for (unsigned row = 0; row < missing_count; ++row) {
        recovered[row].resize(row_bytes);
        for (unsigned column = 0; column < missing_count; ++column)
            burst_erasure_detail::add_scaled(recovered[row], residuals[column],
                matrix[row][missing_count + column]);
    }
    for (unsigned row = 0; row < missing_count; ++row)
        rows[missing[row]] = std::move(recovered[row]);
    return true;
}

} // namespace datapump::fast::detail
