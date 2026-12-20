#pragma once
#include "../bitmap.hpp"
#include "datapump/legacy/auth.hpp"
#include "datapump/legacy/modem.hpp"
#include <chrono>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>
namespace datapump::gui::legacy_ui {
// The Session and a monitor borrowing another modem's input each number
// their own capture segments. Equal counters need not refer to the same PCM.
struct AudioSegment {
    std::uint64_t number;
    bool external;
    constexpr AudioSegment(std::uint64_t number=0,bool external=false):number(number),external(external) {}
    bool operator==(const AudioSegment&) const=default;
};
struct Annotation {
    legacy::Config config;
    std::string text,key; // Empty key means unauthenticated.
    std::uint64_t serial=0;
    bool visible=true;
    std::uint64_t updates=0; // New decoded text only, independent of filtering or trust.
    bool observation=false; // Receive observation without a chat tuning target.
    // A separately verified copy can arrive long after its packet completed.
    std::optional<std::chrono::steady_clock::time_point> received_at{};
    // New prefixes decoded in this poll. A discovery replay can span
    // several spectrum rows even though it arrived at the GUI all at once.
    struct Arrival {std::size_t end;AudioSegment segment;std::uint64_t sample_end;};
    std::vector<Arrival> arrivals{};
    // Only an independently verified body can borrow the timing of
    // its own exact preview. The raw label never inherits a signer.
    struct TimingSource {
        std::uint64_t serial;
        std::size_t first,end; // Half-open byte range in the recovered body.
        std::size_t skip=0;    // Leading quote space in the on-air line.
        bool operator==(const TimingSource&) const=default;
    };
    std::vector<TimingSource> timing_sources{};
    // A possible Morse distress signal is never a signing identity.
    std::optional<int> sos_snr_db{};
};
class Waterfall {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr int history_capacity=96; // Initial page before the first window layout.
    static constexpr std::size_t row_samples=256;
    static constexpr std::size_t retained_rows=8192; // 262.144 s at 8 kHz, including a typical signed QPSK63 exchange.
    static constexpr std::size_t annotation_capacity=640;
    static constexpr std::size_t message_limit=legacy::auth::signed_text_limit;
    static constexpr std::size_t text_budget=256*1024;
    static constexpr int wheel_rows=3;
    Waterfall();
    bool update(std::span<const float>,std::uint64_t audio_revision,bool active,bool transmitting,Clock::time_point now=Clock::now(),
                AudioSegment segment={},std::uint64_t sample_end=0);
    // Display text must already have passed the received-content policy.
    // Return the serial of a newly published, visible, verified reception.
    std::uint64_t overlay(double carrier_hz,std::vector<Annotation> messages,legacy::Mode mode=legacy::Mode::bpsk31);
    bool viewport(unsigned height);
    int page_size() const;
    // Coordinates are relative to the same bitmap extent used for painting.
    struct Hit : Annotation {bool confirmation;};
    std::optional<Hit> hit(unsigned x,unsigned y,unsigned width,unsigned height) const;
    BitmapSource source() const;
    std::vector<Annotation> retained_labels() const;
    bool reached(const Annotation::Arrival&) const;
    // Positive pages move toward older audio. Scrolled views stay anchored
    // while new audio arrives. Return true if the view changed.
    bool scroll(int pages);
    bool scroll_rows(int rows);
    // Live is at the top (zero). Increasing positions follow older rows down.
    bool seek(int position,bool dragging=false);
    int maximum() const;
    int position() const;
    bool live();
    bool has_verified() const;
    bool find_verified();
    bool replay_verified(std::uint64_t serial,Clock::time_point now=Clock::now());
    bool replay_sos(std::uint64_t serial,Clock::time_point now=Clock::now());
    bool on_verification(std::uint64_t serial,Clock::time_point now=Clock::now());
    bool advance_replay(Clock::time_point now=Clock::now());
    bool replaying() const {return replay_.has_value();}
    bool dragging() const {return drag_.has_value();}
    void end_drag();
    void clear();
    std::size_t pages_back() const;
    bool can_scroll_back() const;
    std::uint64_t revision() const {return revision_;}
    std::size_t history_size() const;
    std::string caption() const;
    std::string title() const;
private:
    struct Frame;
    std::shared_ptr<const Frame> frame_;
    Clock::time_point last_update_{};
    std::uint64_t revision_=1,audio_revision_=0;
    unsigned viewport_height_=0;
    bool have_audio_revision_=false;
    struct Drag {std::uint64_t row;int maximum,position;};
    std::optional<Drag> drag_;
    enum class ReplayKind {verified,packet_end,sos};
    struct Replay {
        std::uint64_t serial,first_row;
        int slow_rows;
        Clock::time_point started;
        ReplayKind kind;
        bool fast=false,holding=false;
        std::uint64_t pending=0;
    };
    std::optional<Replay> replay_;
    bool begin_replay(std::uint64_t serial,Clock::time_point now,int start,int finish,ReplayKind kind);
    bool set_offset(int offset,bool admit);
};
}
