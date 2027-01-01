#pragma once

#include "../bitmap.hpp"
#include "../waterfall_break.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/matrix/preview.hpp"
#include "datapump/matrix/observation.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/satellite/detector.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::gui::matrix_ui {

enum class WaterfallView { detector, fft_power, evidence, receive_spectrum };
enum class WaterfallTrack { automatic, per_tone_maximum, coherent_maximum };
enum class WaterfallPhase { corrected, raw };

struct IQSummaryBucket {
    std::uint64_t first_sample = 0, sample_count = 0;
    datapump::matrix::Receipt::ScopeBin envelope;
    bool gap_before = false;
};

// Presentation-only, bounded Matrix observations. A row belongs to the
// immutable public receive receipt and never contains transmitter expectations.
class Waterfall {
public:
    static BitmapSource survey_source(std::vector<satellite::SpectrumRow> rows);
    using Clock = std::chrono::steady_clock;
    static constexpr std::size_t history_capacity = 512;
    static constexpr std::size_t live_viewport_rows = 128;
    struct Cursor {
        std::uint64_t first = 0, end = 0;
        std::shared_ptr<const datapump::matrix::Receipt> receipt;
    };

    void push(std::shared_ptr<const datapump::matrix::Receipt>);
    // Raw input observations advance the waterfall before scoring is done.
    void push_live(datapump::matrix::CaptureRow, Clock::time_point now=Clock::now());
    void push_live(std::shared_ptr<const datapump::matrix::CaptureRow>, Clock::time_point now=Clock::now());
    void begin_replay(std::span<const std::shared_ptr<const datapump::matrix::CaptureRow>>);
    // Follow a paced capture using its sample clock. Manual inspection still
    // follows the selected capture row and its original detector aperture.
    void set_replay_position(std::uint64_t through) { replay_through_ = through; }
    void configure_profile(const datapump::matrix::Profile&, double carrier_guard_hz = 0,
                           bool averaged_replay = false, double carrier_slew_hz_per_second = 0.);
    bool set_carrier_band_visible(bool visible) {
        const bool changed = carrier_band_visible_ != visible;
        carrier_band_visible_ = visible;
        return changed;
    }
    // Mark a stopped capture. A subsequent capture starts with a visible
    // boundary even if the controller clears its old sample timeline first.
    void interrupt(Clock::time_point now=Clock::now());
    void clear(bool preserve_interruption = false);
    void set_view(WaterfallView);
    void set_track(WaterfallTrack);
    void set_phase(WaterfallPhase);
    void set_position_range(std::size_t begin,std::size_t count);
    void set_search_observation(std::shared_ptr<const datapump::matrix::Receipt>);
    void set_transmit_preview(std::shared_ptr<const datapump::matrix::TransmitPreview>);
    void set_follow(bool);
    void set_zoom(unsigned level);
    unsigned zoom() const { return zoom_; }
    unsigned maximum_zoom() const;
    bool follow() const { return follow_; }
    std::size_t history_size() const { return live_rows_.empty() ? rows_.size() : live_rows_.size(); }
    std::size_t history_viewport_rows() const;
    std::size_t selected_row() const { return selected_row_; }
    Cursor cursor() const;
    bool seek_data(std::uint64_t sample, std::uint64_t ordinal);
    std::uint64_t selected_capture_end() const;
    double iq_rate() const { return profile_ ? profile_->iq_rate_hz() : datapump::matrix::sample_rate; }
    datapump::matrix::ScopeTimebase scope_timebase() const;
    std::size_t scope_window_samples() const;
    void select_row(std::size_t newest_index);
    std::string inspector_text() const;
    std::string decision_text(bool recorded=false) const;
    std::string band_caption() const;
    std::string_view view_title() const;
    std::string live_caption(bool recorded=false) const;
    std::string scope_caption() const;
    BitmapSource scope_source(unsigned width = 640, unsigned height = 112) const;
    std::string tone_caption(bool fallback_to_iq = false) const;
    BitmapSource tone_source(unsigned width = 640, unsigned height = 112, bool fallback_to_iq = false) const;
    std::string phase_caption() const;
    BitmapSource phase_source(unsigned width = 640, unsigned height = 112) const;
    std::string search_observation_caption() const;
    BitmapSource search_observation_source(unsigned width = 640, unsigned height = 112) const;
    BitmapSource source(unsigned frequency_width = 640) const;
    std::string transmit_preview_caption() const;
    BitmapSource transmit_preview_source(unsigned width = 640) const;

private:
    struct RowRef {
        std::shared_ptr<const datapump::matrix::Receipt> receipt;
        std::size_t index = 0;
    };
    struct LiveSpectrumAverage {
        std::vector<double> power_sum;
        std::vector<float> relative_power_db;
        std::size_t looks = 0;
    };
    struct LiveRow {
        std::shared_ptr<const datapump::matrix::CaptureRow> capture;
        std::shared_ptr<const datapump::matrix::Receipt> receipt;
        std::size_t detector_index = 0;
        // Smoothed noise estimate, on the full 512-sample reference.
        std::optional<float> live_bin_noise_db;
        std::optional<double> live_spectrum_ceiling_db;
        std::shared_ptr<const LiveSpectrumAverage> spectrum_average;
        unsigned break_height=0;
    };
    struct SpectrumRef {
        std::span<const float> power_db;
        std::optional<float> noise_db;
        std::size_t fft_samples, aperture_samples, looks;
        std::uint64_t first, end;
        bool modeled_noise;
        std::optional<double> ceiling_db;
        std::shared_ptr<const LiveSpectrumAverage> live_average;
    };
    struct LiveSeek {
        std::uint64_t sample;
        RowRef data;
        bool sampled_excerpt = false;
    };
    struct ToneTimeline {
        std::uint64_t end = 0, duration = 0;
        std::vector<std::shared_ptr<const datapump::matrix::Receipt>> receipts;
        const datapump::matrix::Receipt* latest_receipt = nullptr;
        const datapump::matrix::ScopeTone* latest_tone = nullptr;
    };
    void reset_iq_summary();
    void append_iq_summary(const datapump::matrix::CaptureRow&);
    void calibrate_live_spectrum(LiveRow&, std::span<const LiveRow> preceding) const;
    void average_live_spectrum(LiveRow&, std::span<const LiveRow> preceding, bool contiguous) const;
    std::optional<SpectrumRef> receive_spectrum(const LiveRow&) const;
    std::optional<SpectrumRef> selected_receive_spectrum() const;
    std::size_t observation_capacity() const;
    std::size_t normal_scope_window_samples() const;
    std::uint64_t waterfall_window_samples() const;
    std::uint64_t waterfall_row_samples() const;
    double position_hz(std::size_t position) const;
    std::pair<std::uint64_t, std::uint64_t> row_interval(const RowRef&) const;
    std::pair<std::uint64_t, std::uint64_t> detector_interval(const RowRef&) const;
    template<class Visit> bool visit_detector_rows(std::uint64_t first, std::uint64_t end, Visit&&) const;
    std::string latest_score_caption(const RowRef&) const;
    bool has_visible_detector() const;
    ToneTimeline tone_timeline() const;

    const datapump::matrix::DetectorRow* selected() const;
    const RowRef* selected_ref() const;

    std::vector<RowRef> rows_;
    // A coded word can outgrow the entire snapshot ring. Share the
    // controller's bounded immutable receipts, without copying the IQ.
    std::deque<std::shared_ptr<const datapump::matrix::Receipt>> replay_receipts_;
    std::vector<LiveRow> live_rows_;
    std::deque<IQSummaryBucket> live_iq_summary_;
    std::deque<IQSummaryBucket> live_iq_cell_summary_;
    std::uint64_t live_iq_summary_origin_ = 0;
    std::uint64_t live_iq_summary_bucket_samples_ = 0;
    std::size_t live_iq_summary_capacity_ = 0;
    std::uint64_t live_iq_summary_last_end_ = 0;
    bool live_iq_summary_enabled_ = false;
    bool live_iq_summary_has_origin_ = false;
    std::optional<datapump::matrix::Profile> profile_;
    std::optional<LiveSeek> live_seek_;
    mutable RowRef selected_cache_;
    std::shared_ptr<const datapump::matrix::Receipt> search_observation_;
    std::shared_ptr<const datapump::matrix::TransmitPreview> transmit_preview_;
    std::size_t selected_row_ = 0;
    std::uint64_t selected_sample_ = 0;
    std::optional<std::uint64_t> replay_through_;
    std::optional<double> replay_spectrum_ceiling_db_;
    WaterfallView view_ = WaterfallView::detector;
    WaterfallTrack track_ = WaterfallTrack::automatic;
    WaterfallPhase phase_ = WaterfallPhase::corrected;
    bool follow_ = true;
    unsigned zoom_ = 0;
    std::size_t position_begin_ = 0, position_count_ = datapump::matrix::grid_positions;
    bool explicit_position_range_ = false;
    bool carrier_band_visible_ = false;
    double carrier_guard_hz_ = 0;
    std::size_t live_spectrum_look_limit_ = 0;
    bool averaged_replay_ = false;
    WaterfallBreak interruption_;
};

} // namespace datapump::gui::matrix_ui
