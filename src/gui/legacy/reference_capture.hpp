#pragma once
#include "datapump/legacy/reference_tone.hpp"
#include "reference_sweep.hpp"
#include <mutex>
#include <memory>

namespace datapump::gui::legacy_ui {

// Each RX session owns a fresh observer. Its one bounded numeric report is
// the only information handed to the scan. No date or time decoder runs.
class ReferenceCapture {
public:
    struct Report {
        std::optional<ReferenceSweep::Point> point;
        unsigned seconds=0,samples=0;
        bool quiet=false;
    };
    explicit ReferenceCapture(unsigned hz):hz_(hz) {}
    void push(std::span<const float> pcm,unsigned rate) {
        if(pcm.empty()||rate!=8000) {
            tone_.reset();samples_=0;
            std::lock_guard lock(mutex_);report_={};return;
        }
        if(!tone_)tone_=std::make_unique<legacy::detail::ReferenceTone>(hz_);
        tone_->push(pcm);
        samples_=std::min<std::size_t>(samples_+pcm.size(),30*8000);
        Report next;
        next.samples=samples_;
        next.quiet=tone_->quiet();
        if(const auto read=tone_->reading()) {
            next.seconds=read->seconds;
            // Use monotonic elapsed time, never the clock being calibrated.
            using namespace std::chrono;
            const double t=duration<double>(steady_clock::now().time_since_epoch()).count();
            next.point=ReferenceSweep::Point{read->offset_microhz*1e-6,tone_->uncertainty_hz(),
                t-tone_->samples_since_fit()/double(rate)-.5*next.seconds};
        }
        std::lock_guard lock(mutex_);report_=next;
    }
    Report poll() const {std::lock_guard lock(mutex_);return report_;}
private:
    const unsigned hz_;
    std::unique_ptr<legacy::detail::ReferenceTone> tone_;
    unsigned samples_=0;
    mutable std::mutex mutex_;
    Report report_;
};
}
