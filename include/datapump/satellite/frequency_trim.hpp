#pragma once

#include "datapump/satellite/catalog.hpp"
#include <compare>
#include <map>
#include <optional>
#include <utility>

namespace datapump::satellite {

// Physical tuning only. The public modem channel, the receive search
// position inside a transponder and an orbital fit are separate inputs.
struct FrequencyTrim {
    std::optional<double> rx_hz;
    double tx_hz=0;
    auto operator<=>(const FrequencyTrim&) const = default;
};

// The two AO-7 modes share a spacecraft but have different translators.
// These are local operator settings. No received message supplies them.
class FrequencyTrims {
    using Key=std::pair<int,double>;
    std::map<Key,FrequencyTrim> entries_;
public:
    FrequencyTrim get(const Mode& mode) const {
        const auto it=entries_.find({mode.norad,mode.downlink_hz});
        return it==entries_.end()?FrequencyTrim{}:it->second;
    }
    void set(const Mode& mode,FrequencyTrim trim) {
        const Key key{mode.norad,mode.downlink_hz};
        if(trim==FrequencyTrim{})entries_.erase(key);
        else entries_.insert_or_assign(key,trim);
    }
    auto operator<=>(const FrequencyTrims&) const = default;
};
}
