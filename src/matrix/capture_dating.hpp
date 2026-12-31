#pragma once

#include "datapump/audio.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/station_clock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>

namespace datapump::matrix::detail {
inline constexpr std::uint32_t capture_sample_rate = 48000;
inline constexpr long double maximum_ingress_adjustment_seconds = .25L;

enum class CaptureDateChange { observation, ingress_revision, discontinuity };

struct CaptureDate {
    long double utc_seconds;
    double seconds_per_frame;
    CaptureUtcSource source;
    std::optional<double> uncertainty_seconds{};
    CaptureDateChange change = CaptureDateChange::observation;
    long double ingress_adjustment_seconds = 0;
};

inline std::optional<UtcTime> capture_utc_time(long double seconds) {
    using Nanoseconds = std::chrono::nanoseconds;
    const auto nanoseconds = seconds * 1'000'000'000.L;
    if (!std::isfinite(nanoseconds) || nanoseconds < 0 ||
        nanoseconds >= static_cast<long double>(std::numeric_limits<Nanoseconds::rep>::max()))
        return {};
    return UtcTime(Nanoseconds(static_cast<Nanoseconds::rep>(nanoseconds)));
}

inline constexpr auto capture_refresh_period = std::chrono::seconds(30);
inline constexpr auto capture_refresh_frames = capture_refresh_period.count() * capture_sample_rate;

struct IngressReview {
    long double phase;
    long double minimum_phase;
    std::uint64_t first_frame;
    std::chrono::steady_clock::time_point began;

    std::optional<long double> observe(long double observed_phase, std::uint64_t frame,
                                       std::chrono::steady_clock::time_point now) {
        // Delivery stalls make a packet appear late. Follow the least-delayed
        // observation over a full window of real time and captured audio.
        minimum_phase = std::min(minimum_phase, observed_phase);
        if (frame - first_frame < capture_refresh_frames || now - began < capture_refresh_period) return {};
        constexpr long double deadband_seconds = .05L;
        const auto correction = minimum_phase - phase;
        first_frame = frame;
        began = now;
        minimum_phase = observed_phase;
        if (std::abs(correction) < deadband_seconds) return {};
        // A sustained change in delivery latency can bias even this estimate.
        // Limit its effect per window while following ordinary sample drift.
        phase += std::clamp(correction, -maximum_ingress_adjustment_seconds, maximum_ingress_adjustment_seconds);
        return phase;
    }
};

struct CaptureClockRead {
    std::chrono::system_clock::time_point wall;
    std::chrono::steady_clock::time_point steady;
    std::shared_ptr<station_clock::Source> source;
    std::uint64_t epoch = 0;

    static CaptureClockRead now() {
        const auto source = station_clock::endpoint();
        const auto wall = source ? std::chrono::system_clock::time_point(
            std::chrono::duration_cast<std::chrono::system_clock::duration>(
                std::chrono::duration<double>(source->utc()))) : std::chrono::system_clock::now();
        return {wall, std::chrono::steady_clock::now(), source, source ? source->epoch() : 0};
    }
};

// Tuning depends on the physical sample timeline. A reviewed latency estimate
// can revise its UTC anchor, while a source replacement or measured step ends
// that timeline even if the newly reported UTC happens to agree.
inline bool continuous_capture_date(const CaptureDate& previous, const CaptureDate& next,
                                    std::uint64_t elapsed_frames) {
    if (next.change == CaptureDateChange::discontinuity || previous.source != next.source)
        return false;
    const auto expected = previous.utc_seconds +
        static_cast<long double>(elapsed_frames) * previous.seconds_per_frame;
    const auto uncertainty = previous.uncertainty_seconds.value_or(0) +
        next.uncertainty_seconds.value_or(0);
    const auto residual = next.utc_seconds - expected;
    if (!std::isfinite(residual) || !std::isfinite(uncertainty) || uncertainty < 0)
        return false;
    if (std::abs(residual) <= .05L + uncertainty) return true;
    // Only the ingress reviewer may declare this correction. Verify its
    // signed amount against the observed residual rather than masking any
    // timestamp difference below the reviewer's maximum allowance.
    return next.change == CaptureDateChange::ingress_revision &&
        next.source == CaptureUtcSource::ingress_estimate &&
        std::isfinite(next.ingress_adjustment_seconds) &&
        std::abs(next.ingress_adjustment_seconds) <= maximum_ingress_adjustment_seconds &&
        std::abs(residual - next.ingress_adjustment_seconds) <= .05L + uncertainty;
}

class CaptureDating {
public:
    std::optional<CaptureDate> observe(std::size_t frames, const std::optional<audio::TimePrediction>& timing,
                                       bool refresh_tuning, double source_step) {
        return observe_at(frames, timing, refresh_tuning, source_step, CaptureClockRead::now());
    }

    std::optional<CaptureDate> observe_at(std::size_t frames, const std::optional<audio::TimePrediction>& timing,
                                        bool refresh_tuning, double source_step, const CaptureClockRead& clock) {
        // Device timestamps already describe the physical input clock. Only
        // the ingress fallback needs an estimate of raw seconds per frame.
        const double input_rate = capture_sample_rate * source_step;
        const double nominal_step = 1. / input_rate;
        constexpr auto wall_step = std::chrono::milliseconds(250);
        constexpr auto provider_hold_frames = 2 * capture_sample_rate;
        // A sparse refresh keeps the affine UTC estimate nearby over long
        // sessions without splitting batches of interpreted IQ at each callback.
        bool dated = timing && (timing->quality == audio::TimingQuality::estimated ||
            timing->quality == audio::TimingQuality::bounded) &&
            capture_utc_time(timing->utc_seconds) && std::isfinite(timing->seconds_per_frame) &&
            timing->seconds_per_frame > 0 && std::isfinite(timing->uncertainty_seconds) &&
            timing->uncertainty_seconds >= 0;
        std::optional<CaptureDate> date;
        const bool simulated = bool(clock.source);
        bool clock_step = observed_clock_ && (clock.source.get() != source_.get() ||
            (simulated && clock.epoch != source_epoch_));
        if (clock_step) reset_model();
        observed_clock_ = true;
        source_epoch_ = clock.epoch;
        source_ = clock.source;
        if (dated && provider_) {
            const auto elapsed = double(frame_ - provider_->frame) * provider_->timing.seconds_per_frame;
            const auto observed = timing->utc_seconds - provider_->timing.utc_seconds;
            const auto bound = std::chrono::duration<double>(wall_step).count() +
                timing->uncertainty_seconds + provider_->timing.uncertainty_seconds + .002 * elapsed;
            clock_step = clock_step || observed < -bound || (observed > 0 && std::abs(observed - elapsed) > bound);
            // Duplicate dates and small backwards corrections cannot advance
            // the capture model, even after a long run of repeated stamps.
            dated = clock_step || observed > 0;
        }
        if (dated) {
            if (clock_step || !provider_active_ || frame_ - anchor_frame_ >= capture_refresh_frames) {
                date = CaptureDate{timing->utc_seconds, timing->seconds_per_frame, CaptureUtcSource::provider_timestamp,
                                   timing->uncertainty_seconds};
                anchor_frame_ = frame_;
            }
            provider_ = ProviderObservation{*timing, frame_};
            provider_active_ = true;
            ingress_clock_.reset();
            ingress_review_.reset();
        } else {
            if (ingress_clock_&&!simulated) {
                const auto wall_elapsed = clock.wall - ingress_clock_->wall;
                const auto steady_elapsed = clock.steady - ingress_clock_->steady;
                clock_step = clock_step || std::chrono::abs(wall_elapsed - steady_elapsed) > wall_step;
            }
            // Hold through short metadata fades. Keep the last observation
            // for freshness checks after expiry so a repeated stamp cannot
            // restore a stale UTC anchor.
            if (clock_step || (provider_ && frame_ - provider_->frame >= provider_hold_frames))
                provider_active_ = false;
            if (!provider_active_) {
                // Date the first frame at producer ingress, allowing for this
                // chunk's duration. Unknown device buffering remains in the estimate.
                const auto seconds = std::chrono::duration<long double>(clock.wall.time_since_epoch()).count() -
                    static_cast<long double>(frames) / input_rate;
                const auto nominal_seconds = static_cast<long double>(frame_) / input_rate;
                const auto phase = seconds - nominal_seconds;
                if (!ingress_review_ || clock_step) {
                    ingress_review_.emplace(IngressReview{phase, phase, frame_, clock.steady});
                    date = CaptureDate{seconds, nominal_step, CaptureUtcSource::ingress_estimate};
                } else {
                    const auto previous_phase = ingress_review_->phase;
                    const auto adjusted = ingress_review_->observe(phase, frame_, clock.steady);
                    if (adjusted) {
                        date = CaptureDate{*adjusted + nominal_seconds, nominal_step,
                            CaptureUtcSource::ingress_estimate, {}, CaptureDateChange::ingress_revision,
                            *adjusted - previous_phase};
                    } else if (refresh_tuning && ingress_review_->first_frame == frame_) {
                        // A completed review with negligible drift also extends
                        // the tuning clock. No change in latency is required.
                        date = CaptureDate{ingress_review_->phase + nominal_seconds, nominal_step,
                                           CaptureUtcSource::ingress_estimate};
                    }
                }
            }
            ingress_clock_ = ClockRead{clock.wall, clock.steady};
        }
        if (date && clock_step) date->change = CaptureDateChange::discontinuity;
        frame_ += frames;
        return date;
    }

    void reset() {
        reset_model();
        observed_clock_ = false;
        source_.reset();
        source_epoch_ = 0;
    }

private:
    void reset_model() {
        provider_.reset();
        provider_active_ = false;
        ingress_clock_.reset();
        ingress_review_.reset();
        frame_ = 0;
        anchor_frame_ = 0;
    }

    struct ProviderObservation {
        audio::TimePrediction timing;
        std::uint64_t frame;
    };
    struct ClockRead {
        std::chrono::system_clock::time_point wall;
        std::chrono::steady_clock::time_point steady;
    };
    std::optional<ProviderObservation> provider_;
    bool provider_active_ = false;
    std::optional<ClockRead> ingress_clock_;
    std::optional<IngressReview> ingress_review_;
    std::uint64_t frame_ = 0;
    std::uint64_t anchor_frame_ = 0;
    bool observed_clock_=false;
    std::uint64_t source_epoch_=0;
    std::shared_ptr<station_clock::Source> source_;
};

}
