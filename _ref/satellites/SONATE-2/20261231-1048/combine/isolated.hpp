#pragma once
#include "local.hpp"
// Offline diagnostic only. Reset the receiver to exactly the saved local
// strong observations at each new public UTC slot. No remote guesses survive
// between trials. The raw IF filter, when used, still runs continuously.
struct Isolated {
    sn::Observations prior=local_strong().accepted();
    std::unique_ptr<sn::PageReceiver> rx;
    std::int64_t prev=-1;
    unsigned count=0;
    std::optional<sn::Reception> consume(double t,std::span<const float> x,bool gap,sn::Input mode){
        const auto slot=sn::slot_at(t);
        if(slot.utc<start_key||slot.utc>=start_key+4*sn::slots||prior.at[slot.position])return {};
        if(slot.index!=prev){
            if(prev>slot.index)throw std::runtime_error("out of order");
            if(rx&&rx->finish_pass())throw std::runtime_error("unexpected end result");
            prev=slot.index;
            rx=std::make_unique<sn::PageReceiver>(datapump::tunnel::Keys{},"0",prior);
            gap=true;
        }
        auto r=rx->consume(t,x,gap,mode);
        if(r)++count;
        return r;
    }
    std::optional<sn::Reception> finish_pass(){
        if(count!=sn::slots-prior.count())throw std::runtime_error("incomplete set of missing positions");
        return rx->finish_pass();
    }
};
