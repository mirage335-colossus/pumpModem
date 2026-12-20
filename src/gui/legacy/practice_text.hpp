#pragma once

#include "datapump/legacy/practice.hpp"
#include <array>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace datapump::gui::legacy_ui {
// Original practice sentences. The native Morse planner measures each
// sentence at the selected speed, including its internal word spacing.
inline std::string fill_practice_text(std::string_view existing,unsigned wpm) {
    if(wpm<20||wpm>60)throw std::invalid_argument("Choose a speed from 20 to 60 WPM");
    const auto original=legacy::MorsePractice::passage_at(existing,wpm);
    constexpr std::uint64_t target=315*8000; // Five minutes, fifteen seconds
    if(original.samples>=target)return std::string(existing);
    static constexpr std::string_view sentences[]={
        "The small receiver sits beside the window.",
        "A quiet band made the distant signal easy to read.",
        "The new antenna is mounted above the garden.",
        "Rain on the roof softened the afternoon noise.",
        "The meter showed 3 bars near the band edge.",
        "A short wire ran from the desk to the attic.",
        "The dial moved smoothly across the clear section.",
        "A copper strap held the feed line in place.",
        "The speaker sounded brighter after the adjustment.",
        "At 7 in the evening, the band became busy.",
        "The notebook has a page for each contact.",
        "A soft click marked the end of each word.",
        "The portable set fit inside a blue canvas bag.",
        "A nearby station sent a very steady tone.",
        "The signal rose above the noise for a minute.",
        "Two small filters gave different results.",
        "The bench lamp lit the keyboard and the log.",
        "Clouds passed over the hill as the sun set.",
        "The window faced west across the open field.",
        "A long cable crossed the floor under the desk.",
        "The meter was marked 10, 20 and 30.",
        "Which band had the clearest signals today?",
        "The log showed 14 entries on the first page.",
        "A spare knob rested in the wooden tray.",
        "The indoor loop had a narrow tuning range.",
        "The quiet tone stayed clear at low volume.",
        "Was the signal stronger on the upper band?",
        "A thin cable linked the filter and receiver.",
        "The map showed a path over the eastern hills.",
        "The desk clock gained 2 seconds overnight.",
        "A label read 50/75 on the small box.",
        "The weather note mentioned wind and light rain."
    };
    static_assert(std::size(sentences)==32);
    // Choose a stable starting point from the existing text. An odd step
    // visits every sentence before repeating the set.
    std::uint32_t hash=2166136261u;
    for(const unsigned char c:existing)hash=(hash^c)*16777619u;
    std::size_t next=hash%std::size(sentences);
    std::array<std::uint64_t,std::size(sentences)> lengths{};
    for(std::size_t i=0;i<lengths.size();++i)
        lengths[i]=legacy::MorsePractice::passage_at(sentences[i],wpm).samples;
    const auto dot=legacy::MorsePractice::passage_at("E",wpm).dot_samples;
    std::uint64_t duration=original.samples;
    std::string result(existing);
    // Give a new drill every letter, all ten numerals and common radio
    // punctuation even when the selected speed only needs a short passage.
    if(duration<240*8000) {
        constexpr std::string_view opening=
            "Jack quickly fixed the buzzing receiver at camp. Was the log saved? 0156/723489, all clear.";
        const bool separator=!original.text.empty()&&result.back()!=' ';
        if(result.size()+opening.size()+separator<=legacy::MorsePractice::example_limit) {
            if(separator)result+=' ';
            result+=opening;
            duration+=(duration?7*dot:0)+legacy::MorsePractice::passage_at(opening,wpm).samples;
        }
    }
    while(duration<target) {
        bool appended=false;
        for(std::size_t n=0;n<lengths.size();++n) {
            const auto i=next;
            next=(next+11)%lengths.size();
            const bool separator=!result.empty()&&result.back()!=' '&&result.back()!='\n'&&
                result.back()!='\r'&&result.back()!='\t';
            const auto extra=sentences[i].size()+(separator?1:0);
            if(extra>legacy::MorsePractice::example_limit-result.size())continue;
            if(separator)result+=' ';
            result+=sentences[i];
            duration+=(duration?7*dot:0)+lengths[i];
            appended=true;
            break;
        }
        if(!appended)break;
    }
    return result;
}
}
