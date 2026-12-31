#pragma once
#include "datapump/tunnel/sonate_page.hpp"
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

namespace datapump::tunnel::sonate {
// Repeated visits cannot add equations. Try hard decisions and ranked
// erasure trials independently before accepting a verified message.
struct Evidence {
    std::array<Decision,coordinates> decisions{};
    void add(unsigned position,const Decision&);
    unsigned strong() const;
    Observations accepted() const;
    std::optional<Recovery> decode(const Keys&,std::string_view channel,
                                   bool ranked,unsigned required=0) const;
};
namespace common {
struct Window {
    std::span<const float> audio;
    double origin{};
};
using Windows=std::array<Window,slots>;
using Train=std::array<Decision,slots>;
struct Fit {double delay{},hz{}; unsigned support{};};
Fit estimate(const Train&);
Train rescore(const Windows&,const Train&);
}
enum class Input { fm, usb };
struct Reception {
    Slot slot{};
    Decision decision{};
    unsigned strong=0;
    bool continuation=false,ranked=false,refined=false;
    std::optional<Message> message;
    // Virtual diagnostics only. Decisions are compared after page integrity
    // and duplicate suppression, never fed back to the detector.
    struct Review {
        unsigned required=0;
        std::bitset<coordinates> correct,wrong;
    } review;
    Decision second{};
    bool paired=false,quiet=false;
};

// Totals cover one pass, independently of the 96-pilot history buffer.
// Repeated coordinates, alternate projections and rescoring count once.
struct PassSummary {
    std::bitset<coordinates> positions;
    unsigned fields=0, quiet=0, controls=0, control_hits=0, rejected=0;
    unsigned strong() const {return unsigned(positions.count());}
};

// Serial owner of 48 kHz capture blocks. UTC denotes the first sample.
// Acquisition receives no transmitter state, packet fields or text class.
class PageReceiver {
public:
    enum class CaptureLoss { discontinuity, short_capture, format_change };
    // Optional virtual-only observation of a collected interval that could
    // not reach the detector. Includes the public slot and count, never PCM.
    using CaptureNotice=std::function<void(Slot,CaptureLoss,unsigned)>;
    using AlternateProjection=std::function<std::vector<float>(double first_utc,
                                                               std::size_t input_samples)>;
    PageReceiver(Keys,std::string channel,Observations history={},bool review_positions=false,
                 CaptureNotice capture_notice={},Profile profile=Profile::sensitive);
    ~PageReceiver();
    PageReceiver(const PageReceiver&)=delete;
    PageReceiver& operator=(const PageReceiver&)=delete;
    std::optional<Reception> consume(double utc,std::span<const float>,bool gap,Input,
                                     const AlternateProjection& alternate={});
    void discontinuity(); // drop incomplete PCM only
    void rebase(double utc); // also discard future evidence after a clock rewind
    std::optional<Reception> finish_pass();
    unsigned strong() const;
    Profile profile() const;
    const PassSummary& pass() const;
    const PassSummary& last_pass() const;
    unsigned pass_strong() const {return pass().strong();}
    unsigned last_pass_strong() const {return last_pass().strong();}
    // Synchronous observation only. The receiver never reads recorder state.
    using Trace=std::function<void(Slot,std::string_view stage,unsigned lane,const Decision&)>;
    void trace(Trace);
    Reception observe(double key_utc,const Decision&);
    Reception observe_pair(double key_utc,const std::array<Decision,2>&);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
