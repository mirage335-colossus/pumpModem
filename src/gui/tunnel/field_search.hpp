#pragma once

#include "packet_carrier.hpp"
#include "datapump/tunnel/tracking.hpp"
#include "datapump/tunnel/symbols.hpp"
#include <algorithm>
#include <cmath>
#include <deque>

namespace datapump::gui::tunnel_ui {

// Keep only the RF interval needed to revisit the current public field.
// This never owns a decoder, an orbit correction or a transmitter control.
class FieldSearch {
    struct Block { double utc; std::vector<float> pcm; };
    std::deque<Block> blocks;
    double dial=0, next=0;
    std::size_t buffered=0;
    std::optional<PacketCarrierMeasurement> hit;
    static constexpr double rate=tunnel::sample_rate;
public:
    // The exact live projection, independent of later orbit updates or
    // detector outcomes. No payload, pilot, score or byte decisions.
    struct Projection {
        double utc=0;
        std::size_t count=0;
        double offset=0,first=0,last=0;
    };

    void reset() {blocks.clear();buffered=0;next=dial=0;hit.reset();}
    void capture(double utc,double center,std::span<const float> pcm,
                 std::optional<PacketCarrierMeasurement> found) {
        if(dial!=center||std::abs(utc-next)>.001)reset();
        if(pcm.empty()||pcm.size()>rate/4||!(utc>0&&center>0))return;
        blocks.push_back({utc,{pcm.begin(),pcm.end()}});
        buffered+=pcm.size();
        next=utc+pcm.size()/rate;
        dial=center;
        while(buffered>2*rate) {
            buffered-=blocks.front().pcm.size();
            blocks.pop_front();
        }
        if(found&&found->utc>=blocks.front().utc&&found->utc<next)hit=found;
    }

    template<class Prediction>
    std::vector<float> project(double utc,std::size_t count,bool inverted,Prediction predicted,
                               Projection* applied=nullptr) const {
        if(!hit||blocks.empty()||!count||count>1.75*rate||
           !(hit->utc>=utc&&hit->utc<utc+count/rate))return {};
        const double offset=hit->absolute_rf_hz-dial;
        const double reference=predicted(hit->utc);
        const double residual=hit->absolute_rf_hz-reference;
        if(!(std::abs(residual)>150.&&std::abs(residual)<=4000.&&std::abs(offset)<=4000.))return {};
        const Projection view{utc,count,offset,predicted(utc)-reference,predicted(utc+count/rate)-reference};
        auto audio=reproject(utc,count,inverted,view);
        if(applied&&!audio.empty())*applied=view;
        return audio;
    }

    std::vector<float> reproject(double utc,std::size_t count,bool inverted,const Projection& view) const {
        if(blocks.empty()||!count||count>1.75*rate||view.utc!=utc||view.count!=count||
           !(std::abs(view.offset)<=4000.&&std::abs(view.first)<=500.&&std::abs(view.last)<=500.))
            return {};
        // Match the actual first UTC and sample count. Do not pad across a
        // retune or stitch disjoint windows into an apparently complete field.
        const double index=(utc-blocks.front().utc)*rate;
        if(!(index>-.5&&index<buffered+.5))return {};
        auto at=std::size_t(std::llround(index));
        if(at+count>buffered)return {};
        std::vector<float> raw;
        raw.reserve(count);
        for(const auto& block:blocks) {
            const auto start=std::min<std::size_t>(at,block.pcm.size());
            at-=start;
            const auto n=std::min(count-raw.size(),block.pcm.size()-start);
            raw.insert(raw.end(),block.pcm.begin()+start,block.pcm.begin()+start+n);
            if(raw.size()==count)break;
        }
        IfAudioProjector projector;
        auto audio=projector.process(raw,true,inverted,view.offset);
        if(!audio.empty())tunnel::SidebandTracker{}.correct(audio,view.first,view.last);
        return audio;
    }
};

// The nominal receiver and full IF carrier measurement have priority.
// Reserve at least half the physical queue before trying one extra view.
// Measure the complete capture service, including competing decoders.
class SearchBudget {
    double audio=0,work=0;
    bool capacity=false;
public:
    bool available(double queued) const {return capacity&&queued<1.;}
    void account(double seconds,double elapsed,double queued) {
        if(!(seconds>0&&elapsed>=0&&queued>=0))return;
        audio+=seconds;
        work+=elapsed;
        if(queued>=1.||elapsed>=1.) {capacity=false;audio=work=0;return;}
        if(audio>=2.) {
            capacity=queued<.5&&work<audio*.75;
            audio=work=0;
        }
    }
};
}
