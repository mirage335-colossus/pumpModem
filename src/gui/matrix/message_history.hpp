#pragma once

#include "datapump/matrix/message.hpp"
#include "datapump/matrix/carrier.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/received_text.hpp"
#include "../ui_contract.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace datapump::gui::matrix_ui {

// Bounded projection of Matrix physical messages for the Console. Rows appear
// on first scored DATA. Only Decision::complete marks a row as completed.
class MessageHistory {
public:
    static constexpr std::size_t maximum_records = 64;

    struct Anchor {
        // Index of the final received DATA sample used by the scope.
        std::uint64_t generation, ordinal, sample;
    };

    void accept(const datapump::matrix::Receipt& receipt,
                ui::FieldState& signals, ui::FieldState& detail,
                std::uint64_t generation = 0,
                double iq_rate = datapump::matrix::sample_rate) {
        if (generation_ != generation) {
            abandon_pending();
            last_ordinal_.reset();
            generation_ = generation;
        }
        // A UTC gap receipt carries the old prediction, not a scored address.
        // Leave the last observed address available to classify reacquired DATA.
        const bool utc_addressed = receipt.address_mode == datapump::matrix::AddressMode::utc;
        if (utc_addressed && receipt.decision == datapump::matrix::Decision::uncertain &&
            receipt.detector.empty()) {
            gap(signals, detail);
            return;
        }
        const bool ordinal_gap = last_ordinal_ &&
            (receipt.ordinal <= *last_ordinal_ || receipt.ordinal - *last_ordinal_ != receipt.address_step);
        if (ordinal_gap && active_) {
            invalidate("incomplete · missing ordinal");
            if (receipt.acquired && receipt.decision == datapump::matrix::Decision::data) {
                if (auto row = find(active_id_); row != records_.end()) publish_incomplete(*row);
                reset_episode();
            }
        }
        last_ordinal_ = receipt.ordinal;

        switch (receipt.decision) {
        case datapump::matrix::Decision::data:
            if (quiet_seen_ && active_) invalidate("incomplete · DATA resumed after quiet");
            quiet_seen_ = false;
            if (!active_) begin(receipt.ordinal, receipt.first_sample, utc_addressed, iq_rate);
            if (suppressed_) break;
            observe(receipt);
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
                observe(receipt);
                quiet_seen_ = true;
                if (!suppressed_ && !invalid_) show_quiet_candidate();
            }
            break;
        case datapump::matrix::Decision::uncertain:
            if (active_) {
                if (!receipt.detector.empty()) observe(receipt);
                invalidate("incomplete · uncertain observation");
            }
            quiet_seen_ = false;
            break;
        case datapump::matrix::Decision::complete:
            if (active_) {
                observe(receipt);
                finish(receipt.ordinal);
            }
            quiet_seen_ = false;
            break;
        }
        project(signals, detail);
    }

    // Auxiliary diagnostics cannot open, close, replace, or authenticate a
    // DATA episode. Coalesce a continuous beacon so it cannot evict DATA.
    void accept_auxiliary(const datapump::matrix::AuxiliaryObservation& observation,
                          ui::FieldState& signals, ui::FieldState& detail,
                          std::uint64_t generation, double iq_rate) {
        auto call=received_text(std::string_view(observation.callsign).substr(0,16));
        std::ranges::replace(call,'\n','_');
        auto reverse=std::find_if(records_.rbegin(),records_.rend(),[&](const Published& row) {
            return row.auxiliary && row.generation==generation;
        });
        auto it=reverse==records_.rend()?records_.end():std::prev(reverse.base());
        // A newly decoded name may belong to a different beacon. Keep its
        // observation separate from the previous name and from all DATA.
        if(it!=records_.end()&&!call.empty()&&!it->last_callsign.empty()&&it->last_callsign!=call)
            it=records_.end();
        if(it==records_.end()) {
            const bool follow=selected_id_.empty()||(!records_.empty()&&selected_id_==records_.back().id);
            Published row;
            row.auxiliary=true;
            row.id="matrix-auxiliary-"+std::to_string(next_id_++);
            row.generation=generation;
            if(follow&&!timeline_selection_&&!active_)selected_id_=row.id;
            records_.push_back(std::move(row));
            trim_records();
            it=std::prev(records_.end());
        }
        auto& row=*it;
        row.first_sample=observation.first_sample;
        row.iq_rate=iq_rate;
        std::ostringstream measurement;
        measurement<<std::fixed<<std::setprecision(2)<<observation.frequency_hz<<" Hz · "
                   <<std::setprecision(1)<<observation.power_db<<" dB";
        if(observation.integration_samples&&iq_rate>0)
            measurement<<" over "<<static_cast<double>(observation.integration_samples)/iq_rate<<" s";
        if(!call.empty())row.last_callsign=call;
        const bool previous=call.empty()&&!row.last_callsign.empty();
        const std::string status=observation.callsign_decoded?"Blank callsign":"Callsign unresolved";
        row.label="Auxiliary · "+(previous?"Last "+row.last_callsign+" · ":
            call.empty()?status+" · ":call+" · ")+measurement.str();
        row.detail="Received Auxiliary · unauthenticated\n"+measurement.str()+" relative to unit IQ\n"+
            (call.empty()?status:"Callsign "+call);
        if(previous)row.detail+="\nLast decoded callsign "+row.last_callsign;
        project(signals,detail);
    }

    // Keep the observed bits and mark the episode incomplete across an input gap.
    void gap(ui::FieldState& signals, ui::FieldState& detail) {
        if (active_) invalidate("incomplete · input gap");
        quiet_seen_ = false;
        project(signals, detail);
    }

    // Preserve known incomplete UTC rows and completed history across capture restarts.
    void reset_pending(ui::FieldState& signals, ui::FieldState& detail) {
        last_ordinal_.reset();
        if (!active_) return;
        abandon_pending();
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
        timeline_selection_ = true;
        selected_id_ = found->id;
        project_selection(signals, detail);
    }

    bool is_auxiliary(std::string_view id) const {
        const auto row = find(id);
        return row != records_.end() && row->auxiliary;
    }

    std::optional<Anchor> latest_data(std::string_view id) const {
        const auto found = find(id);
        return found == records_.end() ? std::nullopt : found->latest_data;
    }

    void select_event(std::uint64_t generation, std::optional<std::uint64_t> ordinal,
                      std::optional<std::uint64_t> sample, ui::FieldState& signals,
                      ui::FieldState& detail) {
        timeline_selection_ = true;
        selected_id_.clear();
        const auto matches = [ordinal, sample](const Event& event) {
            if (ordinal && event.ordinal != *ordinal) return false;
            if (sample && (*sample < event.first || *sample >= event.end)) return false;
            return ordinal || sample;
        };
        for (auto row = records_.rbegin(); row != records_.rend(); ++row) {
            if (row->generation != generation) continue;
            if (std::any_of(row->events.begin(), row->events.end(), matches)) {
                selected_id_ = row->id;
                break;
            }
        }
        project_selection(signals, detail);
    }

    void follow_latest(ui::FieldState& signals, ui::FieldState& detail) {
        timeline_selection_ = false;
        selected_id_ = records_.empty() ? std::string{} : records_.back().id;
        project_selection(signals, detail);
    }

    void erase_selected(ui::FieldState& signals, ui::FieldState& detail) {
        if (selected_id_.empty()) return;
        if (active_ && selected_id_ == active_id_) suppress_active();
        erase_id(selected_id_);
        selected_id_.clear();
        project(signals, detail);
    }

private:
    struct Event {
        std::uint64_t ordinal, first, end;
    };

    struct Published {
        std::string id;
        std::uint64_t generation = 0;
        std::uint64_t first_ordinal = 0, last_ordinal = 0;
        std::uint64_t first_sample = 0, data_end_sample = 0;
        double iq_rate = datapump::matrix::sample_rate;
        bool utc_addressed = false, auxiliary = false;
        std::optional<Anchor> latest_data;
        std::deque<Event> events;
        std::string label, detail, last_callsign;
    };

    std::deque<Published> records_;
    std::vector<std::uint16_t> words_;
    std::optional<std::uint64_t> last_ordinal_;
    std::string selected_id_, active_id_, invalid_reason_;
    std::uint64_t next_id_ = 1, generation_ = 0;
    std::uint64_t first_ordinal_ = 0;
    bool active_ = false, suppressed_ = false, invalid_ = false, quiet_seen_ = false;
    bool timeline_selection_ = false;

    std::deque<Published>::iterator find(std::string_view id) {
        return std::find_if(records_.begin(), records_.end(),
                            [&](const auto& record) { return record.id == id; });
    }

    std::deque<Published>::const_iterator find(std::string_view id) const {
        return std::find_if(records_.cbegin(), records_.cend(),
                            [&](const auto& record) { return record.id == id; });
    }

    // Keep the latest decoded beacon available through ordinary DATA history
    // rollover. A new decoded beacon replaces that protection, and explicit
    // deletion or clearing still removes the selected record.
    void trim_records() {
        while(records_.size()>maximum_records) {
            std::string beacon;
            for(auto it=records_.rbegin();it!=records_.rend();++it) {
                if(it->auxiliary&&!it->last_callsign.empty()) {
                    beacon=it->id;
                    break;
                }
            }
            auto oldest=std::find_if(records_.begin(),records_.end(),[&](const Published& row) {
                return row.id!=beacon&&(!active_||row.id!=active_id_);
            });
            if(oldest==records_.end())break;
            records_.erase(oldest);
        }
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

    void begin(std::uint64_t ordinal, std::uint64_t sample, bool utc_addressed, double iq_rate) {
        words_.clear();
        first_ordinal_ = ordinal;
        active_ = true;
        suppressed_ = invalid_ = quiet_seen_ = false;
        invalid_reason_.clear();
        active_id_ = "matrix-message-" + std::to_string(next_id_++);
        Published row;
        row.id = active_id_;
        row.generation = generation_;
        row.first_ordinal = row.last_ordinal = ordinal;
        row.first_sample = sample;
        row.iq_rate = iq_rate;
        row.utc_addressed = utc_addressed;
        row.label = "Incoming · 0 bits";
        row.detail = "Incoming Matrix message · awaiting DATA bits.";
        const bool follow_newest = selected_id_.empty() ||
            (!records_.empty() && selected_id_ == records_.back().id);
        records_.push_back(std::move(row));
        trim_records();
        if (!timeline_selection_ && follow_newest) selected_id_ = active_id_;
    }

    void observe(const datapump::matrix::Receipt& receipt) {
        if (suppressed_) return;
        auto row = find(active_id_);
        if (row == records_.end()) return;
        const auto first = receipt.detector.empty() ? receipt.first_sample :
            std::min(receipt.first_sample, receipt.score_first_sample);
        const auto capture_end = receipt.scope_sample_count ?
            receipt.scope_first_sample + receipt.scope_sample_count : 0;
        const auto tone_end = receipt.scope_tones.empty() ? 0 : receipt.scope_tones.back().end_sample;
        const auto end = std::max({receipt.word_end_sample ? receipt.word_end_sample : receipt.scored_through,
                                   capture_end, tone_end, first});
        row->events.push_back({receipt.ordinal, first, end});
        // Retain recent event coordinates even if an invalid episode continues
        // transmitting beyond the bounded word buffer.
        if (row->events.size() > datapump::matrix::message_word_limit() + 2)
            row->events.pop_front();
        if (receipt.decision == datapump::matrix::Decision::data) {
            // The scope excerpt, search support and quiet slots can all end elsewhere.
            row->data_end_sample = receipt.word_end_sample;
            const auto last_data_sample = tone_end ? tone_end - 1 :
                capture_end ? capture_end - 1 : end > first ? end - 1 : receipt.first_sample;
            row->latest_data = Anchor{generation_, receipt.ordinal, last_data_sample};
        }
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

    std::optional<std::string> possible_text() const {
        // Raw words have no type marker. A valid prefix decode only establishes
        // that these exact bits could represent the displayed text.
        try {
            const auto message = datapump::matrix::decode_message(datapump::matrix::MessageKind::text, words_);
            return datapump::received_text(message.text);
        } catch (const datapump::Error&) {
            return std::nullopt;
        }
    }

    void show_quiet_candidate() {
        if (const auto safe = possible_text()) {
            if (auto row = find(active_id_); row != records_.end()) {
                row->label = "Awaiting second quiet · possible text · " + *safe;
                row->detail = "Possible text · " + *safe + "\nAwaiting second quiet\nReceived bits: " +
                    accumulated_bits();
            }
        } else {
            update_incoming("Awaiting second quiet");
        }
    }

    void publish_incomplete(Published& row) const {
        row.label = invalid_reason_.empty() ? "incomplete message" : invalid_reason_;
        row.detail = "Matrix message not decoded: " + row.label + "\nReceived bits: " + accumulated_bits();
    }

    void abandon_pending() {
        if (auto row = find(active_id_); row != records_.end()) {
            if (row->utc_addressed && invalid_) publish_incomplete(*row);
            else records_.erase(row);
        }
        reset_episode();
    }

    void finish(std::uint64_t closing_ordinal) {
        if (!suppressed_) {
            if (auto row = find(active_id_); row != records_.end()) {
                row->last_ordinal = closing_ordinal;
                if (invalid_) {
                    publish_incomplete(*row);
                } else {
                    if (const auto safe = possible_text()) {
                        row->label = "Possible text · " + *safe;
                        row->detail = row->label;
                    } else {
                        row->label = "Raw bits · " + std::to_string(words_.size() * 10);
                        row->detail = row->label;
                    }
                    row->detail += "\nBits: " + accumulated_bits() +
                        (row->utc_addressed ? "\nUTC addresses " : "\nOrdinals ") +
                        std::to_string(first_ordinal_) + "–" +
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

    static std::string time_cell(const Published& row) {
        if (!row.auxiliary && row.data_end_sample <= row.first_sample) return "—";
        const auto samples = row.auxiliary ? row.first_sample : row.data_end_sample - row.first_sample;
        const auto seconds = static_cast<double>(samples) / row.iq_rate;
        std::ostringstream value;
        if (row.auxiliary) value << '@';
        value << std::fixed << std::setprecision(2);
        if (seconds >= 86400) value << seconds / 86400 << " d";
        else if (seconds >= 3600) value << seconds / 3600 << " h";
        else if (seconds >= 60) value << seconds / 60 << " min";
        else value << seconds << " s";
        return value.str();
    }

    static std::string describe(const Published& row) {
        if (!row.auxiliary && row.data_end_sample <= row.first_sample) return row.detail;
        std::ostringstream text;
        text << row.detail << std::fixed << std::setprecision(3);
        if (row.auxiliary) text << "\nObservation at ";
        else text << "\nDATA duration ~"
                  << static_cast<double>(row.data_end_sample - row.first_sample) / row.iq_rate
                  << " s · start ";
        text << static_cast<double>(row.first_sample) / row.iq_rate << " s into capture";
        return text.str();
    }

    void project(ui::FieldState& signals, ui::FieldState& detail) {
        signals.records.clear();
        signals.records.reserve(records_.size());
        for (const auto& record : records_) {
            std::ostringstream ordinal;
            if(record.auxiliary)ordinal<<"Aux";
            else ordinal << record.first_ordinal;
            if (!record.utc_addressed && record.last_ordinal != record.first_ordinal)
                ordinal << "–" << record.last_ordinal;
            signals.records.push_back({record.id,
                {{ordinal.str(), 5, 1, 90, 26, 12},
                 {time_cell(record), 102, 1, 82, 26, 12},
                 {record.label, 190, 1, -8, 26, 12}}, true, false});
        }
        project_selection(signals, detail);
    }

    void project_selection(ui::FieldState& signals, ui::FieldState& detail) {
        if (const auto found = find(selected_id_); found != records_.end()) {
            signals.selected = selected_id_;
            detail.text = describe(*found);
        } else if (!timeline_selection_ && !records_.empty()) {
            selected_id_ = records_.back().id;
            signals.selected = selected_id_;
            detail.text = describe(records_.back());
        } else {
            selected_id_.clear();
            signals.selected.clear();
            detail.text.clear();
        }
    }
};

} // namespace datapump::gui::matrix_ui
