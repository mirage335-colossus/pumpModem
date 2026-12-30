#pragma once

// Compatibility names for the historical measurement commands below. The
// waveform, detector, calendar and page integrity checks are production code.
#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/sonate_signal.hpp"
#include <algorithm>
#include <stdexcept>

namespace scheduled96 {
namespace sonate = datapump::tunnel::sonate;
using namespace datapump::tunnel::sonate;
using datapump::Bytes;
using datapump::tunnel::Message;
using datapump::tunnel::Record;

inline unsigned coordinate(unsigned slot) {
    if(slot>=slots)throw std::out_of_range("calendar");
    return source_count+slot;
}

// Test reporting retains the previous command-line columns while all actual
// page verification and ranked erasure trials use the native receiver code.
struct Session {
    Observations independent,combined;
    std::optional<Message> alone,both,softAlone,softBoth;
    std::vector<Decision> ranked;
    sonate::Evidence fresh,with_prior;

    explicit Session(Observations previous={})
        :combined(previous) {
        for(unsigned j=source_count;j<previous.at.size();++j)
            if(previous.at[j])throw std::invalid_argument("prior overlaps scheduled repair");
        for(unsigned j=0;j<source_count;++j)if(previous.at[j])
            with_prior.add(j,Decision{0,*previous.at[j],1.e6,2.});
    }

    void accept(const Decision& decision) {
        if(decision.value>=choices||!std::isfinite(decision.vote)||!std::isfinite(decision.ratio))
            throw std::invalid_argument("invalid decision");
        const unsigned pos=coordinate(decision.slot);
        if(decision.strong()) {
            if(independent.at[pos])throw std::runtime_error("duplicate slot");
            independent.at[pos]=decision.value;
            combined.at[pos]=decision.value;
        }
        if(decision.weak()) {
            fresh.add(pos,decision);
            with_prior.add(pos,decision);
            if(std::none_of(ranked.begin(),ranked.end(),[&](const auto& old){return old.slot==decision.slot;})) {
                ranked.push_back(decision);
                std::stable_sort(ranked.begin(),ranked.end(),[](auto a,auto b){return a.merit()>b.merit();});
            }
        }
        if(!alone)if(auto page=fresh.decode({},"0",false))alone=page->message;
        if(!both)if(auto page=with_prior.decode({},"0",false))both=page->message;
        if(!softAlone)if(auto page=fresh.decode({},"0",true))softAlone=page->message;
        if(!softBoth)if(auto page=with_prior.decode({},"0",true))softBoth=page->message;
    }
};
} // namespace scheduled96
