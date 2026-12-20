#pragma once
#include "ui_contract.hpp"
#include "ui_surface.hpp"
#include <algorithm>

namespace datapump::gui::surface {
// Split an already wrapped line at byte boundaries supplied by the application.
// Spans are presentation metadata and never introduce additional text.
template<class Emit>
void styled_segments(const ui::FieldState& state,std::size_t begin,std::size_t end,Emit emit) {
    begin=std::min(begin,state.text.size());
    end=std::clamp(end,begin,state.text.size());
    auto position=begin;
    for(const auto& span:state.spans) {
        if(span.end<=position||span.begin>=end||span.end<=span.begin)continue;
        const auto first=std::max(position,span.begin),last=std::min(end,span.end);
        if(first>position)emit(position,first,Tone::normal);
        if(last>first)emit(first,last,span.sos?Tone::sos:span.transmitted?
            (span.key.empty()?Tone::transmitted:Tone::transmitted_authenticated):
            span.key.empty()?Tone::unsigned_message:Tone::authenticated);
        position=last;
        if(position==end)break;
    }
    if(position<end)emit(position,end,Tone::normal);
}
}
