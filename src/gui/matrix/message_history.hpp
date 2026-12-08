#pragma once

#include "datapump/matrix/message.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/received_text.hpp"
#include "../ui_contract.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace datapump::gui::matrix_ui {

// Bounded projection of Matrix physical messages for the Console. Rows appear
// on first scored DATA, while only Decision::complete closes an episode.
class MessageHistory {
public:
    static constexpr std::size_t maximum_records = 64;

    void accept(const datapump::matrix::Receipt& receipt,
                ui::FieldState& signals, ui::FieldState& detail) {
        const bool ordinal_gap = last_ordinal_ &&
            (*last_ordinal_ == std::numeric_limits<std::uint64_t>::max() ||
             receipt.ordinal != *last_ordinal_ + 1);
        if (ordinal_gap && active_) invalidate("incomplete · missing ordinal");
        last_ordinal_ = receipt.ordinal;

        switch (receipt.decision) {
        case datapump::matrix::Decision::data:
            if (quiet_seen_ && active_) invalidate("incomplete · DATA resumed after quiet");
            quiet_seen_ = false;
            if (!active_) begin(receipt.ordinal, receipt.first_sample);
            if (suppressed_) break;
            if (!receipt.payload) {
                invalidate("invalid · missing DATA word");
            } else if (*receipt.payload > 0x3ff) {
                invalidate("invalid · DATA word out of range");
            } else if (words_.size() < datapump::matrix::message_word_limit()) {
                words_.push_back(*receipt.payload);
                update_incoming();
            } else if (!invalid_) {
                invalidate("invalid · message exceeds configured bound");
            }
            break;
        case datapump::matrix::Decision::quiet:
            if (active_) {
                quiet_seen_ = true;
                if (!suppressed_ && !invalid_) show_quiet_candidate();
            }
            break;
        case datapump::matrix::Decision::uncertain:
            if (active_) invalidate("incomplete · uncertain observation");
            quiet_seen_ = false;
            break;
        case datapump::matrix::Decision::complete:
            if (active_) finish(receipt.ordinal);
            quiet_seen_ = false;
            break;
        }
        project(signals, detail);
    }

    // Preserve an open episode as invalid until a scored physical closure.
    void gap(ui::FieldState& signals, ui::FieldState& detail) {
        if (active_) invalidate("incomplete · input gap");
        quiet_seen_ = false;
        project(signals, detail);
    }

    // A live restart drops pending work and its provisional row; it does not
    // manufacture completion. Published history remains available.
    void reset_pending(ui::FieldState& signals, ui::FieldState& detail) {
        if (!active_) return;
        erase_id(active_id_);
        reset_episode();
        last_ordinal_.reset();
        project(signals, detail);
    }

    void reset_history(ui::FieldState& signals, ui::FieldState& detail) {
        reset_episode();
        last_ordinal_.reset();
        clear(signals, detail);
    }

    // A user clear hides an open episode through its scored closure.
    void clear(ui::FieldState& signals, ui::FieldState& detail) {
        if (active_) suppress_active();
        records_.clear();
        selected_id_.clear();
        project(signals, detail);
    }

    void select(std::string_view id, ui::FieldState& signals,
                ui::FieldState& detail) {
        const auto found = find(id);
        if (found == records_.end()) return;
        selected_id_ = found->id;
        project(signals, detail);
    }

    void erase_selected(ui::FieldState& signals, ui::FieldState& detail) {
        if (selected_id_.empty()) return;
        if (active_ && selected_id_ == active_id_) suppress_active();
        erase_id(selected_id_);
        selected_id_.clear();
        project(signals, detail);
    }

private:
    struct Published {
        std::string id;
        std::uint64_t first_ordinal = 0, last_ordinal = 0;
        std::uint64_t first_sample = 0;
        std::string label, detail;
    };

    std::deque<Published> records_;
    std::vector<std::uint16_t> words_;
    std::optional<std::uint64_t> last_ordinal_;
    std::string selected_id_, active_id_, invalid_reason_;
    std::uint64_t next_id_ = 1;
    std::uint64_t first_ordinal_ = 0;
    bool active_ = false, suppressed_ = false, invalid_ = false, quiet_seen_ = false;

    std::deque<Published>::iterator find(std::string_view id) {
        return std::find_if(records_.begin(), records_.end(),
                            [&](const auto& record) { return record.id == id; });
    }

    void erase_id(std::string_view id) {
        const auto found = find(id);
        if (found != records_.end()) records_.erase(found);
    }

    static std::string bits_of_word(std::uint16_t word) {
        std::string bits(10, '0');
        for (unsigned bit = 0; bit < 10; ++bit)
            if ((word >> (9 - bit)) & 1u) bits[bit] = '1';
        return bits;
    }

    std::string accumulated_bits() const {
        std::string bits;
        bits.reserve(words_.size() * 10);
        for (const auto word : words_) bits += bits_of_word(word);
        return bits;
    }

    void begin(std::uint64_t ordinal, std::uint64_t sample) {
        words_.clear();
        first_ordinal_ = ordinal;
        active_ = true;
        suppressed_ = invalid_ = quiet_seen_ = false;
        invalid_reason_.clear();
        active_id_ = "matrix-message-" + std::to_string(next_id_++);
        Published row;
        row.id = active_id_;
        row.first_ordinal = row.last_ordinal = ordinal;
        row.first_sample = sample;
        row.label = "Incoming · 0 bits";
        row.detail = "Incoming Matrix message · awaiting DATA bits.";
        const bool follow_newest = selected_id_.empty() ||
            (!records_.empty() && selected_id_ == records_.back().id);
        records_.push_back(std::move(row));
        while (records_.size() > maximum_records) records_.pop_front();
        if (follow_newest) selected_id_ = active_id_;
    }

    void invalidate(std::string reason) {
        if (suppressed_) return;
        if (!invalid_) invalid_reason_ = std::move(reason);
        invalid_ = true;
        update_incoming();
    }

    void update_incoming(std::string_view suffix = {}) {
        if (suppressed_) return;
        auto row = find(active_id_);
        if (row == records_.end()) return;
        row->last_ordinal = last_ordinal_.value_or(first_ordinal_);
        row->label = invalid_ ? invalid_reason_ : "Incoming · " + std::to_string(words_.size() * 10) + " bits";
        row->detail = row->label + "\nReceived bits: " + accumulated_bits();
        if (!suffix.empty()) row->detail += "\n" + std::string(suffix);
    }

    std::optional<std::string> decoded_text() const {
        try {
            const auto message = datapump::matrix::decode_message(datapump::matrix::MessageKind::text, words_);
            return datapump::received_text(message.text);
        } catch (const datapump::Error&) {
            return std::nullopt;
        }
    }

    void show_quiet_candidate() {
        if (const auto safe = decoded_text()) {
            if (auto row = find(active_id_); row != records_.end()) {
                row->label = *safe + " · awaiting second quiet";
                row->detail = "Text · " + *safe + "\nAwaiting second quiet\nReceived bits: " +
                    accumulated_bits();
            }
        } else {
            update_incoming("Awaiting second quiet");
        }
    }

    void finish(std::uint64_t closing_ordinal) {
        if (!suppressed_) {
            if (auto row = find(active_id_); row != records_.end()) {
                row->last_ordinal = closing_ordinal;
                if (invalid_) {
                    row->label = invalid_reason_.empty() ? "incomplete message" : invalid_reason_;
                    row->detail = "Matrix message not decoded: " + row->label +
                        "\nReceived bits: " + accumulated_bits();
                } else {
                    if (const auto safe = decoded_text()) {
                        row->label = *safe;
                        row->detail = "Text · " + *safe;
                    } else {
                        row->label = "Raw bits · " + std::to_string(words_.size() * 10);
                        row->detail = row->label;
                    }
                    row->detail += "\nBits: " + accumulated_bits() +
                        "\nOrdinals " + std::to_string(first_ordinal_) + "–" +
                        std::to_string(closing_ordinal) + ".";
                }
            }
        }
        reset_episode();
    }

    void suppress_active() {
        suppressed_ = true;
        words_.clear();
    }

    void reset_episode() {
        active_ = suppressed_ = invalid_ = quiet_seen_ = false;
        words_.clear();
        invalid_reason_.clear();
        active_id_.clear();
    }

    void project(ui::FieldState& signals, ui::FieldState& detail) {
        signals.records.clear();
        signals.records.reserve(records_.size());
        for (const auto& record : records_) {
            std::ostringstream ordinal;
            ordinal << record.first_ordinal;
            if (record.last_ordinal != record.first_ordinal) ordinal << "–" << record.last_ordinal;
            std::ostringstream time;
            time << std::fixed << std::setprecision(2)
                 << static_cast<double>(record.first_sample) / datapump::matrix::sample_rate << " s";
            signals.records.push_back({record.id,
                {{ordinal.str(), 5, 1, 90, 26, 12},
                 {time.str(), 102, 1, 70, 26, 12},
                 {record.label, 180, 1, -8, 26, 12}}, true, false});
        }
        if (find(selected_id_) != records_.end()) {
            signals.selected = selected_id_;
            detail.text = find(selected_id_)->detail;
        } else if (!records_.empty()) {
            selected_id_ = records_.back().id;
            signals.selected = selected_id_;
            detail.text = records_.back().detail;
        } else {
            signals.selected.clear();
            detail.text.clear();
        }
    }
};

} // namespace datapump::gui::matrix_ui
