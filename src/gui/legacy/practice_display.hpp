#pragma once
#include "plots.hpp"
#include "../audio_loopback.hpp"
#include "datapump/legacy/monitor.hpp"
#include "datapump/received_text.hpp"
#include <cmath>
#include <deque>

namespace datapump::gui::legacy_ui {
// A separate receiver for locally generated PCM. Never route these detections
// through chat, key handling, map reports, clock review or radio tuning.
class PracticeDisplay {
public:
    legacy::Monitor monitor{[]()->legacy::Monitor::Filter {
        return [cable=std::make_shared<audio_loopback::Cable>()](auto pcm,const auto& receive) {
            cable->push(pcm,receive);
        };
    }};
    Waterfall plot;
    std::string decoded;
    void start(double pitch,unsigned squelch) {
        monitor.configure(true,squelch,false);
        tune(pitch);
    }
    void stop() {
        plot.update({},0,false,false);
        monitor.configure(false,1,false);
        monitor.discard_detections();
        line_open_=false;
    }
    void tune(double pitch) {
        pitch_=pitch;
        line_open_=false;
        publish();
    }
    void clear() {
        // Revoke queued and in-flight samples as well as published detections.
        monitor.retune();
        monitor.discard_detections();
        plot.clear();labels_.clear();decoded.clear();
        line_open_=false;
    }
    bool poll() {
        auto data=monitor.poll();
        const auto before=plot.revision();
        plot.update(data.recent_samples,data.audio_revision,data.active,false,Waterfall::Clock::now(),data.segment,data.sample_end);
        if(segment_!=data.segment) {line_open_=false;segment_=data.segment;}
        if(!data.detections.empty()) {
            for(auto& label:labels_)label.arrivals.clear();
            for(const auto& detection:data.detections) {
                // Use the same wideband acquisition and admission as live
                // reception. Only CW belongs in this exercise's readout.
                if(detection.observation||detection.config.mode!=legacy::Mode::morse)continue;
                const auto text=received_text(detection.text);
                if(!line_open_&&!decoded.empty()&&decoded.back()!='\n'&&!text.empty()&&text.front()!='\n')
                    decoded+='\n';
                decoded+=text;
                if(decoded.size()>4096)decoded.erase(0,decoded.size()-4096);
                for(char ch:text) {
                    if(ch=='\n') {line_open_=false;continue;}
                    if(!line_open_||labels_.front().text.size()>=256||
                            std::abs(labels_.front().config.carrier_hz-detection.config.carrier_hz)>12) {
                        labels_.push_front({detection.config,{}, {},++serial_});
                        if(labels_.size()>64)labels_.pop_back();
                        line_open_=true;
                    }
                    labels_.front().text+=ch;
                    if(detection.sample_end)
                        labels_.front().arrivals.push_back({labels_.front().text.size(),data.segment,detection.sample_end});
                    ++labels_.front().updates;
                }
            }
            publish();
        }
        const bool changed=loss_!=data.loss;
        loss_=data.loss;
        return changed||plot.revision()!=before;
    }
    std::string caption() const {
        if(loss_)return "Practice audio interrupted · decoder restarted";
        return plot.history_size()?plot.caption():"Waiting for practice audio";
    }
private:
    void publish() {plot.overlay(pitch_,{labels_.begin(),labels_.end()});}
    std::deque<Annotation> labels_;
    double pitch_=700;
    std::uint64_t serial_=0,segment_=0;
    bool line_open_=false,loss_=false;
};
}
