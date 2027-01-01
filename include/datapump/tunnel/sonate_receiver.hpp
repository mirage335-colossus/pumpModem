#pragma once
#include "datapump/tunnel/sonate_page.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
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
enum class Input { fm, usb, if12, if12_inverted };
// Physical block UTCs are clock estimates. Explicit discontinuities always
// interrupt reception, even when consecutive timestamps agree.
inline constexpr double capture_gap_seconds=.05;
// Seconds after each public key. The passive IF tuner also uses these
// boundaries so routine corrections do not split a captured field.
inline constexpr double begin_audio=1.,end_audio=2.56,end_background=3.96;
struct Reception {
    Slot slot{};
    Decision decision{};
    unsigned strong=0;
    bool continuation=false,ranked=false,refined=false;
    std::optional<Message> message;
    // Virtual diagnostics only. Decisions are compared after page integrity
    // and duplicate suppression, never fed back to the detector.
    struct Review {
        unsigned required=0,candidates=0;
        std::bitset<coordinates> correct,wrong;
    } review;
    Decision second{};
    Decision third{},fourth{};
    bool paired=false,quiet=false;
    // Signed RF offset from the actual dial. Only a strong, active field
    // on the measured raw IF view can supply receive tuning evidence.
    std::optional<double> if_offset_hz;
};

// Totals cover one pass, independently of the 96-pilot history buffer.
// Repeated coordinates, alternate projections and rescoring count once.
struct PassSummary {
    std::bitset<coordinates> positions;
    unsigned fields=0, quiet=0, controls=0, control_hits=0, rejected=0;
    bool refinement_limited=false;
    // Never form a union of two competing trials for a coverage claim.
    std::array<std::bitset<coordinates>,2> history_positions;
    unsigned strong() const {
        return unsigned(std::max({positions.count(),history_positions[0].count(),
                                  history_positions[1].count()}));
    }
};

// Serial owner of 48 kHz capture blocks. UTC denotes the first sample.
// Acquisition receives no transmitter state, packet fields or text class.
class PageReceiver {
public:
    enum class CaptureLoss { discontinuity, short_capture, format_change, timeline };
    // Optional virtual-only observation of a collected interval that could
    // not reach the detector. Includes the public slot and count, never PCM.
    using CaptureNotice=std::function<void(Slot,CaptureLoss,unsigned)>;
    // Optional live queue pressure. May be polled concurrently by field
    // scorers during this call only. Replay has no live capture deadline.
    using Pressure=std::function<bool()>;
    using AlternateProjection=std::function<std::vector<float>(double first_utc,
                                                               std::size_t input_samples)>;
    PageReceiver(Keys,std::string channel,Observations history={},bool review_positions=false,
                 CaptureNotice capture_notice={},Profile profile=Profile::sensitive);
    ~PageReceiver();
    PageReceiver(const PageReceiver&)=delete;
    PageReceiver& operator=(const PageReceiver&)=delete;
    // Near a scheduled TX, score this field normally but leave optional
    // Rapid pilot work on its retained slot until there is time before PTT.
    enum class PilotWork { immediate, defer };
    std::optional<Reception> consume(double utc,std::span<const float>,bool gap,Input,
                                     const AlternateProjection& alternate={},const Pressure& pressure={},
                                     PilotWork=PilotWork::immediate);
    void discontinuity(CaptureLoss reason=CaptureLoss::discontinuity); // drop incomplete PCM only
    void rebase(double utc); // also discard future evidence after a clock rewind
    std::optional<Reception> finish_pass(const Pressure& pressure={});
    unsigned strong() const;
    Profile profile() const;
    const PassSummary& pass() const;
    const PassSummary& last_pass() const;
    unsigned pass_strong() const {return pass().strong();}
    unsigned last_pass_strong() const {return last_pass().strong();}
    // Synchronous observation only. The receiver never reads recorder state.
    using Trace=std::function<void(Slot,std::string_view stage,unsigned lane,const Decision&)>;
    void trace(Trace);
    void on_capture_loss(CaptureNotice);
    Reception observe(double key_utc,const Decision&);
    Reception observe_pair(double key_utc,const std::array<Decision,2>&);
    Reception observe_rapid(double key_utc,const std::array<Decision,4>&);
private:
    friend class ProfileReceiver;
    friend struct IfComparison;
    struct ProjectionCache;
    std::optional<Reception> consume_block(double,std::span<const float>,bool,Input,
                                            const AlternateProjection&,ProjectionCache&);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Auto listens on all public calendars without guessing a format from
// detector votes. Each branch owns its tracking, pass history and verifier.
// In Auto, indices 0, 1 and 2 are Sensitive, Balanced and Rapid. A pinned profile occupies
// index 0 alone. A successful message always belongs to its own branch.
class ProfileReceiver {
public:
    using Results=std::array<std::optional<Reception>,3>;
    ProfileReceiver(Keys,std::string channel,bool review_positions,Profile profile,bool automatic);
    // One event per physical interruption. Echoes may use just the second branch.
    void report_losses_on(unsigned,PageReceiver::CaptureNotice);
    unsigned size() const {return receivers_[2]?3u:receivers_[1]?2u:1u;}
    PageReceiver& at(unsigned);
    const PageReceiver& at(unsigned) const;
    bool matches(Profile profile,bool automatic) const;
    Results consume(double utc,std::span<const float>,bool gap,Input,
                    const PageReceiver::AlternateProjection& alternate={},
                    const PageReceiver::Pressure& pressure={});
    Results finish_pass(const PageReceiver::Pressure& pressure={});
    void discontinuity(PageReceiver::CaptureLoss reason=PageReceiver::CaptureLoss::discontinuity);
    void rebase(double utc);
    unsigned strong() const; // greatest single-branch count, never a sum
private:
    std::array<std::optional<PageReceiver>,3> receivers_;
};
}
