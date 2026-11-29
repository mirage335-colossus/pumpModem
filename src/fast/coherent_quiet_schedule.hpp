#pragma once

#include "coherent_quiet.hpp"
#include "datapump/types.hpp"
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace datapump::fast::detail {

struct CoherentQuietUnit {
    std::array<CoherentQuietWord,coherent_quiet_words> words{};
    std::uint64_t source_reference=0;
    std::uint64_t covered_first_source_symbol=0,covered_past_last_source_symbol=0;
};

// Collect only actual known symbols from the local, fixed public timetable.
// DATA gaps are retained as offsets, never filled with invented known samples.
// One partial fragment and eight complete fragments are the entire storage.
class CoherentQuietSchedule {
public:
    std::optional<CoherentQuietUnit> push(std::uint64_t source_symbol,std::complex<double> known,
        std::uint64_t covered_first_source_symbol,std::uint64_t covered_past_last_source_symbol,
        const CoherentQuietWord& frozen_filter) {
        if(source_symbol==std::numeric_limits<std::uint64_t>::max())
            throw Error("Coherent quiet source-symbol endpoint overflows");
        if(last_symbol_&&source_symbol<=*last_symbol_)
            throw Error("Coherent quiet public symbols must be distinct and ordered");
        if(!finite(known))throw Error("Non-finite coherent quiet public symbol");
        if(covered_first_source_symbol>source_symbol||source_symbol>=covered_past_last_source_symbol||
           (last_symbol_&&(covered_first_source_symbol<last_covered_first_||
                          covered_past_last_source_symbol<last_covered_past_last_)))
            throw Error("Coherent quiet public coverage is invalid or unordered");
        if(!frozen_filter.filter_taps||!(frozen_filter.filter_taps&1)||
           frozen_filter.filter_taps>coherent_quiet_filter_taps)
            throw Error("Coherent quiet frozen filter has unsupported geometry");
        for(const auto weight:frozen_filter.weights)
            if(!finite(weight))throw Error("Non-finite coherent quiet frozen filter");

        // Prepare one bounded candidate before mutating the collector. Failed
        // validation, including a completed-unit range failure, changes nothing.
        auto fragment=partial_;
        if(!partial_count_) {
            fragment={};
            fragment.first=source_symbol;
            fragment.covered_first=covered_first_source_symbol;
            fragment.word.count=coherent_quiet_word_symbols;
            fragment.word.symbol_offsets.fill(0);
            fragment.word.weights=frozen_filter.weights;
            fragment.word.filter_taps=frozen_filter.filter_taps;
        }
        const auto offset=source_symbol-fragment.first;
        if(offset>coherent_quiet_maximum_symbol_offset)
            throw Error("Coherent quiet public fragment exceeds its bounded extent");
        fragment.word.symbol_offsets[partial_count_]=static_cast<unsigned>(offset);
        fragment.word.known[partial_count_]=known;
        fragment.last=source_symbol;
        fragment.covered_past_last=covered_past_last_source_symbol;

        const bool complete=partial_count_+1==coherent_quiet_word_symbols;
        const auto destination=(oldest_+complete_count_)%coherent_quiet_words;
        const auto next_oldest=complete_count_==coherent_quiet_words?(oldest_+1)%coherent_quiet_words:oldest_;
        std::optional<CoherentQuietUnit> unit;
        if(complete&&complete_count_+1>=coherent_quiet_words) {
            unit.emplace();
            const auto& first=destination==next_oldest?fragment:complete_[next_oldest];
            unit->source_reference=first.first+(fragment.last-first.first)/2;
            unit->covered_first_source_symbol=first.covered_first;
            unit->covered_past_last_source_symbol=fragment.covered_past_last;
            // Exact integer subtraction precedes conversion. Restrict the
            // complete coverage, including half-open endpoints, to this range.
            constexpr std::uint64_t maximum_relative_extent=std::uint64_t{1}<<51;
            if(unit->source_reference-unit->covered_first_source_symbol>=maximum_relative_extent||
               unit->covered_past_last_source_symbol-unit->source_reference>=maximum_relative_extent)
                throw Error("Coherent quiet unit exceeds exact relative source coordinates");
            for(std::size_t i=0;i<coherent_quiet_words;++i) {
                const auto index=(next_oldest+i)%coherent_quiet_words;
                const auto& source=index==destination?fragment:complete_[index];
                auto& word=unit->words[i];word=source.word;
                word.first_symbol_offset=source.first>=unit->source_reference?
                    static_cast<double>(source.first-unit->source_reference):
                    -static_cast<double>(unit->source_reference-source.first);
            }
        }

        last_symbol_=source_symbol;
        last_covered_first_=covered_first_source_symbol;
        last_covered_past_last_=covered_past_last_source_symbol;
        if(complete) {
            complete_[destination]=fragment;oldest_=next_oldest;
            if(complete_count_<coherent_quiet_words)++complete_count_;
            partial_={};partial_count_=0;
        } else {partial_=fragment;++partial_count_;}
        return unit;
    }

    void reset() noexcept {*this=CoherentQuietSchedule{};}
    std::size_t partial_symbols() const noexcept {return partial_count_;}

private:
    struct Fragment {
        CoherentQuietWord word{};
        std::uint64_t first=0,last=0,covered_first=0,covered_past_last=0;
    };
    static bool finite(std::complex<double> value) noexcept {
        return std::isfinite(value.real())&&std::isfinite(value.imag());
    }
    Fragment partial_{};
    std::array<Fragment,coherent_quiet_words> complete_{};
    std::size_t partial_count_=0,complete_count_=0,oldest_=0;
    std::optional<std::uint64_t> last_symbol_;
    std::uint64_t last_covered_first_=0,last_covered_past_last_=0;
};

} // namespace datapump::fast::detail
