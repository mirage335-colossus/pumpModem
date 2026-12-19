#pragma once
#include "../bitmap.hpp"
#include "datapump/legacy/auth.hpp"
#include "datapump/legacy/modem.hpp"
#include <chrono>
#include <memory>
#include <optional>
#include <span>
#include <string>
namespace datapump::gui::legacy_ui {
struct Annotation {
    legacy::Config config;
    std::string text,key; // Empty key means unauthenticated.
    std::uint64_t serial=0;
    bool visible=true;
    std::uint64_t updates=0; // New decoded text only, independent of filtering or trust.
    bool observation=false; // Receive observation without a chat tuning target.
    // A separately verified copy can arrive long after its packet completed.
    std::optional<std::chrono::steady_clock::time_point> received_at{};
};
class Waterfall {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr std::size_t history_capacity=96;
    static constexpr std::size_t scrollback_pages=10;
    static constexpr std::size_t retained_rows=history_capacity*(scrollback_pages+1);
    static constexpr std::size_t annotation_capacity=640;
    static constexpr std::size_t message_limit=legacy::auth::signed_text_limit;
    static constexpr std::size_t text_budget=256*1024;
    Waterfall();
    bool update(std::span<const float>,std::uint64_t audio_revision,bool active,bool transmitting,Clock::time_point now=Clock::now());
    // Display text must already have passed the received-content policy.
    void overlay(double carrier_hz,std::vector<Annotation> messages);
    // Coordinates are relative to the same bitmap extent used for painting.
    std::optional<Annotation> hit(unsigned x,unsigned y,unsigned width,unsigned height) const;
    BitmapSource source() const;
    // Positive pages move toward older audio. Scrolled views stay anchored
    // while new audio arrives. Return true if the view changed.
    bool scroll(int pages);
    // Absolute scrollbar values increase from the oldest retained row to Live.
    bool seek(int position);
    int maximum() const;
    int position() const;
    bool live();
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
    bool have_audio_revision_=false;
};
}
