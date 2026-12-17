#pragma once

#include "message_history.hpp"
#include "datapump/matrix/session.hpp"

#include <algorithm>
#include <deque>
#include <utility>

namespace datapump::gui::matrix_ui {

constexpr std::size_t plot_receipt_limit=Waterfall::history_capacity;
constexpr std::size_t decision_limit=default_memory_limit/4/sizeof(MessageHistory::Observation);

// An update may contain only progress, or many words. Retire the oldest
// plots and progress first, without silently throwing away received DATA.
struct PendingUpdates {
    std::deque<datapump::matrix::SessionUpdate> updates;
    // A discontinuity can be published as a progress-only update. Preserve
    // its position relative to DATA even when the progress report is evicted.
    struct Retired {
        MessageHistory::Observation decision;
        std::uint64_t input_gaps;
    };
    std::deque<Retired> older;
    std::size_t receipts=0;

    void clear() {
        updates.clear();
        older.clear();
        receipts=0;
    }
    void push(datapump::matrix::SessionUpdate update) {
        receipts+=update.receipts.size();
        updates.push_back(std::move(update));
        while(updates.size()>64||receipts>plot_receipt_limit) {
            auto& front=updates.front();
            const auto count=updates.size()>64?front.receipts.size():
                std::min(front.receipts.size(),receipts-plot_receipt_limit);
            if(count>default_memory_limit/4/sizeof(Retired)-older.size())
                throw Error("Matrix receiver decision backlog full");
            for(std::size_t i=0;i<count;++i)
                older.push_back({MessageHistory::Observation(front.receipts[i]),front.processing.input_gaps});
            receipts-=count;
            if(count==front.receipts.size())updates.pop_front();
            else front.receipts.erase(front.receipts.begin(),front.receipts.begin()+count);
        }
    }
};

} // namespace datapump::gui::matrix_ui
