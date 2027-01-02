#pragma once

#include "datapump/matrix/message.hpp"
#include "datapump/matrix/carrier.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/compression.hpp"
#include "datapump/crypto.hpp"
#include "datapump/received_text.hpp"
#include "datapump/attachment_name.hpp"
#include "../ui_contract.hpp"
#include "waterfall.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <iterator>
#include <memory>
#include <new>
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
    // received means the native episode closed without a receiver-side
    // integrity failure; it does not authenticate arbitrary raw/text payloads.
    enum class Completion { none, received, incomplete, pass_end, pass_end_complete };

    Completion take_completion() {
        return std::exchange(last_completion_, Completion::none);
    }

    bool awaiting_completion() const { return active_ && !invalid_ && !suppressed_; }
    unsigned quiet_target() const { return quiet_target_; }

    // Fixed at capture start, including for later replay. Key changes clear
    // both history and pending observations in the controller.
    void set_capture_key(const Crypto& key, unsigned quiet_target = 2) {
        quiet_target_ = quiet_target;
        private_key_.reset();
        if (key.has_private_confidentiality()) private_key_.emplace(key);
    }

    void set_shellcode(bool enabled, ui::FieldState& signals, ui::FieldState& detail) {
        shellcode_ = enabled && private_key_.has_value();
        for (auto& row : records_) if (row.decoded) present_decoded(row);
        trim_records();
        project(signals, detail);
    }

    const datapump::matrix::PrivateMessage* selected_file() const {
        const auto row = find(selected_id_);
        if (row == records_.end() || !row->decoded || !row->original_size) return nullptr;
        return &*row->decoded;
    }

    std::string suggested_filename() const {
        const auto* file = selected_file();
        return file ? suggested_save_filename(file->filename) : std::string{};
    }

    // The oldest completed file owns the only active decoder. Advance one
    // bounded slice per UI poll, even if a different row is selected. Erasing
    // or evicting that row releases both the input and its decoder.
    bool advance_file_check(ui::FieldState& signals, ui::FieldState& detail) {
        using compression::XzStatus;
        for (auto& row : records_) {
            if (!row.decoded || row.decoded->filename.empty() || row.original_size) continue;
            XzStatus result;
            try {
                if (!row.check) row.check = std::make_unique<compression::XzCheck>(datapump::matrix::private_file_limit);
                result = row.check->advance(row.decoded->xz_file);
            } catch (const std::bad_alloc&) {
                result = XzStatus::limited;
            }
            if (result == XzStatus::checking) return false;
            if (result == XzStatus::passed) {
                row.original_size = row.check->decoded_size();
                present_decoded(row);
            } else {
                const auto name = received_row_text(row.decoded->filename);
                row.decoded.reset();
                const std::string reason = result == XzStatus::limited ? "XZ limit exceeded" :
                    result == XzStatus::unsupported ? "Unsupported XZ options" : "Corrupted";
                row.label = reason + " · " + name.substr(0, 64);
                row.detail = reason + " · " + name + "\nAttachment discarded.";
            }
            row.check.reset();
            project(signals, detail);
            return true;
        }
        return false;
    }

    bool has_text() const { return has_text_; }
    bool showing_text() const { return show_text_; }

    // Export the whole filtered body, independent of the selected Info/Text
    // view, the preview length, and the current page of a long message.
    std::string clipboard_text(std::string_view id) const {
        const auto row = find(id);
        if (row == records_.end() || !row->copyable()) return {};
        if (!row->compact_text.empty()) return row->compact_text;
        return received_text(row->decoded->text, shellcode_);
    }

    void toggle_text(ui::FieldState& signals, ui::FieldState& detail) {
        if (!has_text_) return;
        show_text_ = !show_text_;
        project_selection(signals, detail);
    }

    bool can_page(bool next) const {
        return show_text_ && (next ? page_ + 1 < pages_ : page_ > 0);
    }

    void text_page(bool next, ui::FieldState& signals, ui::FieldState& detail) {
        if (!can_page(next)) return;
        if (next) ++page_;
        else --page_;
        project_selection(signals, detail);
    }

    struct Anchor {
        // Index of the final received DATA sample used by the scope.
        std::uint64_t generation, ordinal, sample;
    };

    // The plots can roll off the replay timeline well before the end of
    // a file. Keep message decisions independent of those heavy buffers.
    struct Observation {
        datapump::matrix::Decision decision;
        std::optional<std::uint16_t> payload;
        bool acquired, measured, satellite_pass_end, satellite_pass_no_room;
        datapump::matrix::AddressMode address_mode;
        std::uint64_t ordinal, address_step, first_sample, word_end_sample, scored_through, missing_suffix_samples;
        std::uint64_t first, end, last_data_sample;

        explicit Observation(const datapump::matrix::Receipt& receipt)
            : decision(receipt.decision), payload(receipt.payload), acquired(receipt.acquired),
              measured(!receipt.detector.empty()), satellite_pass_end(receipt.satellite_pass_end),
              satellite_pass_no_room(receipt.satellite_pass_no_room),
              address_mode(receipt.address_mode),
              ordinal(receipt.ordinal), address_step(receipt.address_step), first_sample(receipt.first_sample),
              word_end_sample(receipt.word_end_sample), scored_through(receipt.scored_through),
              missing_suffix_samples(receipt.missing_suffix_samples) {
            first = measured ? std::min(first_sample, receipt.score_first_sample) : first_sample;
            const auto capture_end = receipt.scope_sample_count ?
                receipt.scope_first_sample + receipt.scope_sample_count : 0;
            std::uint64_t tone_end = 0;
            for (const auto& tone : receipt.scope_tones) tone_end = std::max(tone_end, tone.end_sample);
            end = std::max({word_end_sample ? word_end_sample : scored_through, capture_end, tone_end, first});
            last_data_sample = tone_end ? tone_end - 1 :
                capture_end ? capture_end - 1 : end > first ? end - 1 : first_sample;
        }
    };

    void accept(const datapump::matrix::Receipt& receipt,
                ui::FieldState& signals, ui::FieldState& detail,
                std::uint64_t generation = 0, double iq_rate = datapump::matrix::sample_rate) {
        accept(Observation(receipt), signals, detail, generation, iq_rate);
    }

    void accept(const Observation& receipt,
                ui::FieldState& signals, ui::FieldState& detail,
                std::uint64_t generation = 0,
                double iq_rate = datapump::matrix::sample_rate) {
        last_completion_ = Completion::none;
        if (generation_ != generation) {
            abandon_pending();
            last_ordinal_.reset();
            after_interruption_ = false;
            generation_ = generation;
        }
        // A UTC gap receipt carries the old prediction, not a scored address.
        // Leave the last observed address available to classify reacquired DATA.
        const bool utc_addressed = receipt.address_mode == datapump::matrix::AddressMode::utc;
        if (utc_addressed && receipt.decision == datapump::matrix::Decision::uncertain &&
            !receipt.measured) {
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
        // One quiet observation does not establish closure. Keep the guard
        // across it, even if the operator deletes the interrupted row.
        if (ordinal_gap || receipt.decision == datapump::matrix::Decision::complete)
            after_interruption_ = false;
        last_ordinal_ = receipt.ordinal;

        switch (receipt.decision) {
        case datapump::matrix::Decision::data:
            if (quiet_seen_ && active_) invalidate("incomplete · DATA resumed after quiet");
            quiet_seen_ = false;
            if (!active_) begin(receipt.ordinal, receipt.first_sample, utc_addressed, iq_rate);
            if (suppressed_) {
                if (receipt.missing_suffix_samples) reset_episode();
                break;
            }
            if (std::exchange(after_interruption_, false)) invalidate("incomplete · input gap");
            observe(receipt);
            if (!receipt.payload) {
                invalidate("invalid · missing DATA word");
            } else if (*receipt.payload > 0x3ff) {
                invalidate("invalid · DATA word out of range");
            } else if (words_.size() < word_limit()) {
                words_.push_back(*receipt.payload);
                update_incoming();
            } else if (!invalid_) {
                invalidate("invalid · message exceeds configured bound");
            }
            if (receipt.missing_suffix_samples && !interrupt_satellite(receipt.missing_suffix_samples)) {
                // A cut cannot complete even a malformed or private message.
                invalidate("incomplete · missing DATA tail");
                abandon_pending();
                after_interruption_ = true;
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
                if (receipt.measured) observe(receipt);
                invalidate("incomplete · uncertain observation");
            }
            quiet_seen_ = false;
            break;
        case datapump::matrix::Decision::complete:
            if (active_) {
                observe(receipt);
                const bool pass_end_complete=receipt.satellite_pass_end&&receipt.satellite_pass_no_room&&
                    utc_addressed&&!invalid_&&!suppressed_&&!quiet_seen_;
                finish(receipt.ordinal,receipt.satellite_pass_end,pass_end_complete);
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
        const auto call=received_row_text(std::string_view(observation.callsign).substr(0,16));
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
        row.label="Auxiliary · "+measurement.str()+" · "+
            (previous?"Last callsign · "+row.last_callsign:call.empty()?status:"Callsign · "+call);
        row.detail="Received Auxiliary · unauthenticated\n"+measurement.str()+" relative to unit IQ\n"+
            (call.empty()?status:"Callsign "+call);
        if(previous)row.detail+="\nLast decoded callsign "+row.last_callsign;
        project(signals,detail);
    }

    // Keep the observed bits and mark the episode incomplete across an input gap.
    void gap(ui::FieldState& signals, ui::FieldState& detail) {
        if (active_ && !interrupt_satellite(0,"Input gap before message completion."))
            invalidate("incomplete · input gap");
        quiet_seen_ = false;
        project(signals, detail);
    }

    // Preserve known incomplete UTC rows and completed history across capture restarts.
    void reset_pending(ui::FieldState& signals, ui::FieldState& detail) {
        last_ordinal_.reset();
        if (active_) {
            abandon_pending();
            project(signals, detail);
        }
        after_interruption_ = false;
    }

    // A saved source can run out after a complete DATA word but before
    // quiet or setting. Retire the pending row, just as when live input
    // stops, without manufacturing a receipt or enabling export.
    bool end_replay(ui::FieldState& signals,ui::FieldState& detail,std::uint64_t generation) {
        if (interrupt_satellite(0,"Recording stopped before message completion."))
            project(signals,detail);
        reset_pending(signals,detail);
        for (auto it=records_.rbegin();it!=records_.rend();++it) {
            if (it->generation!=generation || it->auxiliary) continue;
            return it->interrupted || it->incomplete || (it->pass_end && !it->pass_end_complete);
        }
        return false;
    }

    void reset_history(ui::FieldState& signals, ui::FieldState& detail) {
        reset_episode();
        last_ordinal_.reset();
        after_interruption_ = false;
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
        bool utc_addressed = false, auxiliary = false, pass_end = false, pass_end_complete = false;
        bool interrupted = false, incomplete = false;
        std::optional<Anchor> latest_data;
        std::deque<Event> events;
        std::string label, detail, last_callsign, compact_text;
        std::optional<datapump::matrix::PrivateMessage> decoded;
        std::unique_ptr<compression::XzCheck> check;
        std::optional<std::size_t> original_size;

        bool copyable() const {
            // Only a boundary that left no room for another complete word
            // releases the text for ordinary copy operations.
            return (!pass_end || pass_end_complete) && !interrupted && (!compact_text.empty() ||
                (decoded && decoded->filename.empty() && !decoded->text.empty()));
        }
    };

    std::deque<Published> records_;
    std::vector<std::uint16_t> words_;
    std::optional<std::uint64_t> last_ordinal_;
    std::string selected_id_, active_id_, invalid_reason_;
    std::uint64_t next_id_ = 1, generation_ = 0;
    std::uint64_t first_ordinal_ = 0;
    unsigned quiet_target_ = 2;
    bool active_ = false, suppressed_ = false, invalid_ = false, quiet_seen_ = false;
    bool after_interruption_ = false;
    bool timeline_selection_ = false;
    bool shellcode_ = false;
    Completion last_completion_ = Completion::none;
    bool has_text_ = false, show_text_ = false;
    std::optional<Crypto> private_key_;
    // Only the visible portion goes into a widget or a browser snapshot.
    // Even six-byte JSON escapes leave room for the outgoing editor.
    static constexpr std::size_t page_bytes = 128 * 1024;
    std::size_t page_ = 0, pages_ = 1;

    std::size_t word_limit() const {
        return private_key_ ?
            datapump::matrix::private_word_limit : datapump::matrix::message_word_limit();
    }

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
        // Leave headroom for in-flight words, drafts, decoding buffers
        // and the selected text view.
        const auto retained = [](const Published& row) {
            return row.detail.capacity() + row.label.capacity() + row.compact_text.capacity() + (row.decoded ?
                row.decoded->text.capacity() + row.decoded->xz_file.capacity() : 0);
        };
        std::size_t bytes = 0;
        for (const auto& row : records_) bytes += retained(row);
        while (records_.size() > maximum_records || bytes > default_memory_limit / 2) {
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
            bytes -= retained(*oldest);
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
        // A long transfer is projected after every word. Never rebuild the
        // whole bit string or expose an attachment in the text document.
        if (words_.size() > datapump::matrix::message_word_limit())
            return std::to_string(words_.size() * 10) + " bits";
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

    void observe(const Observation& receipt) {
        if (suppressed_) return;
        auto row = find(active_id_);
        if (row == records_.end()) return;
        row->events.push_back({receipt.ordinal, receipt.first, receipt.end});
        // Every retained plot row should still select its message, even
        // when the frame is longer than the entire plot history.
        if (row->events.size() > Waterfall::history_capacity)
            row->events.pop_front();
        if (receipt.decision == datapump::matrix::Decision::data) {
            // The scope excerpt, search support and quiet slots can all end elsewhere.
            row->data_end_sample = receipt.word_end_sample;
            row->latest_data = Anchor{generation_, receipt.ordinal, receipt.last_data_sample};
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
        if (private_key_ && words_.size() > datapump::matrix::message_word_limit())
            row->detail = row->label;
        else row->detail = row->label + "\nReceived bits: " + accumulated_bits();
        if (!suffix.empty()) row->detail += "\n" + std::string(suffix);
        else if (!invalid_ && row->utc_addressed && quiet_target_==datapump::matrix::satellite_quiet_slots)
            row->detail += "\nKeep listening for quiet slots or the end of the tracked pass.";
    }

    std::optional<std::string> possible_text() const {
        // Even an interrupted private attachment can also decode as short
        // dictionary text. Keep its pending row out of the text preview.
        if (private_key_ && datapump::matrix::private_message_prefix(words_)) return std::nullopt;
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
        const std::string waiting = quiet_target_ == datapump::matrix::satellite_quiet_slots ?
            "Awaiting five quiet slots" : "Awaiting second quiet";
        if (const auto safe = possible_text()) {
            if (auto row = find(active_id_); row != records_.end()) {
                row->label = waiting + " · possible text · " + received_row_text(*safe);
                row->detail = waiting + "\nReceived bits: " + accumulated_bits();
            }
        } else {
            update_incoming(waiting);
        }
    }

    void publish_incomplete(Published& row) const {
        row.incomplete = true;
        row.label = invalid_reason_.empty() ? "incomplete message" : invalid_reason_;
        row.detail = "Matrix message not decoded: " + row.label + "\nReceived bits: " + accumulated_bits();
    }

    void present_decoded(Published& row) const {
        const auto& message = *row.decoded;
        if (message.filename.empty()) {
            row.label = "Possible text · ";
            row.label += received_row_text(std::span(message.text).first(std::min<std::size_t>(64, message.text.size())), shellcode_);
        } else {
            const auto name = received_row_text(message.filename);
            const std::string status = row.original_size ? "Attachment · " : "Checking XZ · ";
            row.label = status + name.substr(0, 64);
            row.detail = status + name;
            if (row.original_size) row.detail += " · " + std::to_string(*row.original_size) + " bytes";
        }
    }

    // Retain only a contiguous, bounded public prefix. The terminal DATA
    // score and a later loss of capture both leave message closure unknown.
    // Never invoke the private message or attachment decoder here.
    bool interrupt_satellite(std::uint64_t missing = 0,
                             std::string_view reason = "Capture stopped before message completion.") {
        if (!active_ || suppressed_ || invalid_ || private_key_ || words_.empty() ||
            quiet_target_ != datapump::matrix::satellite_quiet_slots) return false;
        auto row = find(active_id_);
        if (row == records_.end() || !row->utc_addressed) return false;
        row->interrupted = true;
        row->label = "Interrupted";
        row->detail = "Interrupted · incomplete reception\nReceived bits: " + accumulated_bits();
        if (missing) row->detail += "\nMissing DATA tail · " + std::to_string(missing) + " IQ samples";
        else row->detail += "\n" + std::string(reason);
        if (auto safe = possible_text(); safe && !safe->empty()) {
            row->compact_text = std::move(*safe);
            row->label += " · possible text · " + received_row_text(row->compact_text);
        }
        after_interruption_ = true;
        trim_records();
        reset_episode();
        return true;
    }

    void abandon_pending() {
        if (interrupt_satellite()) return;
        if (auto row = find(active_id_); row != records_.end()) {
            if (row->utc_addressed && invalid_) publish_incomplete(*row);
            else records_.erase(row);
        }
        reset_episode();
    }

    void finish(std::uint64_t closing_ordinal,bool pass_end=false,bool pass_end_complete=false) {
        last_completion_ = pass_end ? (pass_end_complete ? Completion::pass_end_complete : Completion::pass_end) :
            invalid_ ? Completion::incomplete : Completion::received;
        if (!suppressed_) {
            if (auto row = find(active_id_); row != records_.end()) {
                row->last_ordinal = closing_ordinal;
                if (invalid_) {
                    publish_incomplete(*row);
                } else {
                    // The same prefix code covers both short and long text.
                    // Keep the existing exact-bit view for compact messages.
                    auto compact = private_key_ ? std::nullopt : possible_text();
                    if (private_key_) {
                        try {
                            row->decoded = datapump::matrix::decode_private_message(words_, *private_key_);
                            // Classify by the restored length, including the
                            // rare escaped spelling of the attachment prefix.
                            if (row->decoded->filename.empty() &&
                                row->decoded->text.size() <= datapump::matrix::message_text_limit) {
                                compact = received_text(row->decoded->text);
                                row->decoded.reset();
                            }
                        } catch (const Error&) {
                            // Arbitrary raw bits can also start with an escape.
                            // Invalid structure never grants attachment access.
                        }
                    }
                    if (row->decoded) {
                        // Even more than 64 text bytes may fit in the raw
                        // editor. Preserve that alternative interpretation.
                        if (row->decoded->filename.empty()) {
                            row->detail = "Possible text · " + std::to_string(row->decoded->text.size()) + " bytes";
                            if (words_.size() <= datapump::matrix::message_word_limit())
                                row->detail += "\nBits: " + accumulated_bits();
                        }
                        present_decoded(*row);
                    } else if (!compact && private_key_ && datapump::matrix::private_message_prefix(words_)) {
                        if(!pass_end||pass_end_complete) {
                            last_completion_=Completion::incomplete;
                            row->pass_end_complete=false;
                        }
                        row->label = "Corrupted · attachment";
                        row->detail = "Corrupted · invalid attachment marker or padding. Attachment discarded.";
                    } else {
                        if (compact) {
                            row->compact_text = std::move(*compact);
                            row->label = "Possible text · " + received_row_text(row->compact_text);
                            row->detail = "Possible text";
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
                // Keep the qualification across deferred file checks and
                // changes of text presentation, both of which rebuild labels.
                row->pass_end=pass_end;
                row->pass_end_complete=pass_end_complete&&last_completion_==Completion::pass_end_complete;
            }
        }
        trim_records();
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

    std::string describe(const Published& row) const {
        std::ostringstream text;
        text << row.detail;
        if(row.pass_end_complete)
            text<<"\nMessage complete at pass end. No full 10-bit interval remained. Completion follows from the predicted boundary.";
        else if(row.pass_end)text<<"\nSatellite pass ended. Reception may be partial. The remote operator must confirm the message.";
        if (!row.auxiliary && row.data_end_sample <= row.first_sample) return text.str();
        text << std::fixed << std::setprecision(3);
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
                 {record.pass_end?(record.pass_end_complete?"Pass ended · complete · ":"Pass ended · ")+record.label:record.label, 190, 1, -8, 26, 12}}, true, record.copyable()});
        }
        project_selection(signals, detail);
    }

    void project_selection(ui::FieldState& signals, ui::FieldState& detail) {
        auto found = find(selected_id_);
        if (found == records_.end() && !timeline_selection_ && !records_.empty())
            found = std::prev(records_.end());
        selected_id_ = found == records_.end() ? std::string{} : found->id;
        // Only terminal rows offer a text view. Its title lives outside the
        // scrollable body so no received line can pose as a receiver status.
        const bool compact = found != records_.end() && !found->compact_text.empty();
        const auto size = found == records_.end() || !found->decoded ? 0 : found->decoded->text.size();
        pages_ = size ? (size - 1) / page_bytes + 1 : 1;
        if (signals.selected != selected_id_ || !has_text_ || page_ >= pages_) {
            page_ = 0;
            show_text_ = size != 0 || (compact && (found->interrupted || found->pass_end));
        }
        has_text_ = compact || size != 0;
        if (!has_text_) show_text_ = false;
        signals.selected = selected_id_;
        detail.display_text.clear();
        if (!show_text_) {
            detail.text = found == records_.end() ? std::string{} : describe(*found);
        } else {
            detail.display_text = found->interrupted ? "Interrupted · possibly partial text" :
                found->pass_end_complete ? "Pass ended · message complete" :
                found->pass_end ? "Pass ended · possibly partial text" : "Possible text";
            if (pages_ > 1) detail.display_text += " " + std::to_string(page_ + 1) + "/" + std::to_string(pages_);
            if (compact) {
                detail.text = found->compact_text; // Always the restricted view, even in Shellcode mode.
            } else {
                const auto bytes = std::span(found->decoded->text).subspan(page_ * page_bytes);
                detail.text = received_text(bytes.first(std::min(page_bytes, bytes.size())), shellcode_);
            }
        }
    }
};

} // namespace datapump::gui::matrix_ui
