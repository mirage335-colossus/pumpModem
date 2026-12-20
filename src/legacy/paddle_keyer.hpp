#pragma once
#include "datapump/legacy/practice.hpp"

namespace datapump::legacy::detail {
// Owned exclusively by the PCM renderer. Time here is rendered samples, so
// delayed callbacks can never cut short an automatic mark or its one-dot gap.
// One element of memory lets the operator tap ahead without a repeat queue.
struct PaddleKeyer {
    static constexpr unsigned dit=1,dah=2,both=dit|dah;
    MorseKeyer mode=MorseKeyer::classic;
    unsigned held=0,priority=0,memory=0,last=0;
    std::int64_t dot=0,elapsed=0,remaining=0,lease=0;
    std::int64_t dash_lead=0;
    bool sounding=false,manual=false;

    void start(unsigned side) {
        last=side;
        memory=0;
        manual=mode==MorseKeyer::bug&&side==dah;
        remaining=manual?dash_lead:(side==dah?3*dot:dot);
        dash_lead=0;
        elapsed=0;
        sounding=true;
        // B senses an opposite contact already held at the start of the
        // element. A remembers only a new contact during that element.
        if(mode==MorseKeyer::iambic_b&&held==both)memory=both^last;
    }
    void contacts(unsigned mask,MorseKeyer keyer,std::int64_t unit,std::int64_t timeout) {
        mode=keyer;
        dot=unit;
        lease=timeout;
        const auto pressed=mask&~held;
        held=mask;
        if(held!=both)priority=held;
        else if(mode==MorseKeyer::ultimatic&&pressed)priority=pressed;
        if(!pressed)return;
        // A bug's dash contact and the gaps between manual dashes are
        // hand-timed. A dash begun during an automatic dot is buffered
        // through that dot and its space with the full contact length.
        if(!sounding&&(!remaining||(mode==MorseKeyer::bug&&pressed==dah&&!dash_lead))) {
            start(pressed);
            return;
        }
        if(mode==MorseKeyer::single&&held==both)return;
        if(mode==MorseKeyer::bug&&memory==dah)return;
        if(mode==MorseKeyer::iambic_a||mode==MorseKeyer::iambic_b) {
            if(held==both&&(pressed==last||(mode==MorseKeyer::iambic_a&&sounding&&!elapsed)))return;
        }
        memory=pressed;
    }
    template<class Publish>
    bool sample(Publish publish) {
        if(!dot)return false;
        if(held&&--lease<=0) {*this={};return false;}
        if(sounding&&!remaining&&(!manual||!(held&dah))) {
            if(!manual||elapsed>=dot/5)publish(elapsed<2*dot?'.':'-');
            sounding=false;
            remaining=dot;
            elapsed=0;
        }
        if(!sounding&&!remaining) {
            auto next=memory?memory:held;
            if(next==both) {
                if(mode==MorseKeyer::iambic_a||mode==MorseKeyer::iambic_b)next=both^last;
                else if(mode==MorseKeyer::bug)next=dah;
                else next=priority;
            }
            if(next)start(next);
        }
        if(mode==MorseKeyer::bug&&memory==dah&&(held&dah))++dash_lead;
        if(remaining&&!(sounding&&manual&&(held&dah)))--remaining;
        ++elapsed;
        if(!sounding) {
            if(elapsed==5*dot/2)publish('|');
            if(elapsed>=6*dot) {publish(' ');*this={};}
        }
        return sounding;
    }
};
}
