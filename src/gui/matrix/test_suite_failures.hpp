#pragma once

#include "test_suite_batch.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace datapump::gui::matrix_ui {

class SuiteFailureLog {
public:
    void begin_round(std::size_t case_count) {
        recorded_.assign(case_count, false);
    }

    // Snapshots can include the same terminal row more than once.
    template<class Formatter>
    bool observe(std::span<const SuiteRow> rows, Formatter format) {
        bool saw_failure = false;
        for (std::size_t i = 0; i < std::min(rows.size(), recorded_.size()); ++i) {
            if (rows[i].phase != SuitePhase::failed || recorded_[i]) continue;
            append(format(i));
            recorded_[i] = true;
            ++failures_;
            saw_failure = true;
        }
        return saw_failure;
    }

    std::string text() const {
        std::string result;
        result.reserve(bytes_);
        for (const auto& record : records_) {
            if (!result.empty()) result += separator;
            result += record;
        }
        return result;
    }

    std::uint64_t failures() const { return failures_; }
    std::uint64_t omitted() const { return omitted_; }

private:
    static constexpr std::size_t max_bytes = 256 * 1024;
    static constexpr std::string_view separator = "\n\n";

    void append(std::string record) {
        if (record.empty() || record.size() > max_bytes) {
            ++omitted_;
            return;
        }
        while (!records_.empty() && bytes_ + separator.size() + record.size() > max_bytes) {
            bytes_ -= records_.front().size();
            records_.pop_front();
            if (!records_.empty()) bytes_ -= separator.size();
            ++omitted_;
        }
        const auto added = record.size() + (records_.empty() ? 0 : separator.size());
        records_.push_back(std::move(record));
        bytes_ += added;
    }

    std::vector<bool> recorded_;
    std::deque<std::string> records_;
    std::size_t bytes_ = 0;
    std::uint64_t failures_ = 0, omitted_ = 0;
};

} // namespace datapump::gui::matrix_ui
