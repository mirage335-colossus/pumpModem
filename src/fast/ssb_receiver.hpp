#pragma once

#include "datapump/fast/modem.hpp"

namespace datapump::fast::detail {
// Check the declared spread before applying receiver search margins.
void validate_channel_spread(Channel,const ChannelAssumptions&);

inline bool supports_wide_wire_tracking(const Profile& p) {
    return p.channel==Channel::wire&&p.modulation==ModulationFamily::qam&&
        p.constellation<=256&&p.symbol_rate>=4000.;
}
// A missing result rejects the declaration without clipping its envelope.
std::optional<ChannelBounds> coherent_receiver_bounds(const Profile&,const ChannelAssumptions&);
struct ReceiverDiagnostics {
    static ::datapump::fast::fsk::Receiver* fsk(Receiver& receiver) noexcept { return receiver.fsk_.get(); }
    static const ::datapump::fast::fsk::Receiver* fsk(const Receiver& receiver) noexcept { return receiver.fsk_.get(); }
};

} // namespace datapump::fast::detail
