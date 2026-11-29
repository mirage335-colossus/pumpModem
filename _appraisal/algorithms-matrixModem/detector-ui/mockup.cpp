#include "replay.hpp"
#include "playback.hpp"
#include "channel-dialog.hpp"
#include "noise-cover.hpp"
#include "radio-power-dialog.hpp"
#include "blind-reception.hpp"
#include "blind-source.hpp"
#include "blind-fsk-check.hpp"
#include "diffuse-cover-sweep.hpp"
#include "soft-cover-check.hpp"
#include "unassisted-link-check.hpp"
#include "long-link-check.hpp"
#include "processing-telemetry.hpp"
#include "word-search.hpp"
#include "word-search-check.hpp"
#include "../block-reception/long-capture.hpp"
#include "gui/resource_monitor.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Text_Display.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {
using namespace matrix_detector_mockup;

constexpr std::array scenarios{
    Scenario::CoherentWeak, Scenario::PhaseResetWeak, Scenario::Quiet,
    Scenario::Missing, Scenario::TxLoopback
};
constexpr std::array case_labels{
    "RX weak tones", "RX phase resets", "RX quiet input", "RX missing input",
    "TX local expectation"
};
constexpr std::array<std::string_view, scenarios.size()> case_ids{
    "weak", "phase-reset", "quiet", "missing", "tx"
};

const Fl_Color background = fl_rgb_color(13, 21, 30);
const Fl_Color panel = fl_rgb_color(22, 33, 46);
const Fl_Color border_color = fl_rgb_color(49, 66, 83);
const Fl_Color title = fl_rgb_color(235, 243, 248);
const Fl_Color muted = fl_rgb_color(164, 187, 201);
const Fl_Color blue = fl_rgb_color(137, 218, 246);
const Fl_Color green = fl_rgb_color(147, 238, 181);
const Fl_Color amber = fl_rgb_color(255, 213, 137);

struct Rect { int x, y, w, h; };
using Rgb = std::array<unsigned char, 3>;
enum class DetectorPlane { Joint, Fft, Energy };

double clock_seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

template <class... Args>
std::string format(const char* spec, Args... args) {
    char buffer[192];
    std::snprintf(buffer, sizeof buffer, spec, args...);
    return buffer;
}

void text(const std::string& value, int x, int y, Fl_Color color = muted,
          int size = 13, Fl_Font font = FL_HELVETICA) {
    fl_font(font, size);
    fl_color(color);
    fl_draw(value.c_str(), x, y);
}

void right_text(const std::string& value, int x, int y, Fl_Color color = muted,
                int size = 13, Fl_Font font = FL_HELVETICA) {
    fl_font(font, size);
    text(value, x - static_cast<int>(fl_width(value.c_str())), y, color, size, font);
}

void line(int x1, int y1, int x2, int y2, Fl_Color color) {
    fl_color(color);
    fl_line(x1, y1, x2, y2);
}

void card(Rect area) {
    fl_color(panel);
    fl_rectf(area.x, area.y, area.w, area.h);
    fl_color(border_color);
    fl_rect(area.x, area.y, area.w, area.h);
}

constexpr std::array<Rgb, 6> palette{{
    {10, 18, 38}, {26, 47, 78}, {36, 79, 109},
    {42, 132, 147}, {112, 195, 187}, {249, 222, 144}
}};

Rgb heat_color(double unit) {
    const double index = std::clamp(unit, 0., 1.) * (palette.size() - 1);
    const auto lo = static_cast<std::size_t>(index);
    const auto hi = std::min(lo + 1, palette.size() - 1);
    Rgb pixel{};
    for (std::size_t channel = 0; channel < pixel.size(); ++channel)
        pixel[channel] = static_cast<unsigned char>(
            std::lerp(palette[lo][channel], palette[hi][channel], index - lo));
    return pixel;
}

std::string decision_label(Decision decision) {
    switch (decision) {
    case Decision::TransmitExpectation: return "Local TX expectation";
    case Decision::PerToneAccepted: return "Per-tone word accepted";
    case Decision::CoherentAccepted: return "Coherent word accepted";
    case Decision::SoftAccepted: return "Soft word accepted";
    case Decision::ScoredAbsent: return "Scored absence";
    case Decision::Unscored: return "Unscored";
    }
    return {};
}

bool word_accepted(Decision decision) {
    return decision == Decision::CoherentAccepted || decision == Decision::PerToneAccepted
        || decision == Decision::SoftAccepted;
}

bool blind_grid_ready(const Trace& trace, double source_seconds) {
    return !trace.blind || !trace.blind->data_onset_seconds
        || source_seconds >= trace.blind->data_acquisition_seconds;
}

const char* soft_detector_label(SoftDetector detector) {
    switch (detector) {
    case SoftDetector::Energy: return "Soft energy";
    case SoftDetector::Covariance: return "Covariance";
    case SoftDetector::Flat: return "Common phase";
    case SoftDetector::Helper: return "Helper coherence";
    case SoftDetector::ArrivalCovariance: return "Arrival covariance";
    case SoftDetector::ClockArrivalCovariance: return "Clock and arrival covariance";
    }
    return "Soft combining";
}

double phase(Complex z) {
    return std::atan2(z.q, z.i) * 180. / std::numbers::pi;
}

bool nonzero(Complex z) {
    return z.i != 0 || z.q != 0;
}

class DetectorView final : public Fl_Widget {
public:
    DetectorView(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}

    void show_snapshot(const Snapshot& snapshot) {
        trace_ = nullptr;
        snapshot_ = &snapshot;
        selected_tone_ = 23;
        selected_row_ = selected_tone_;
        first_row_ = 0;
        reached_rows_ = snapshot.has_spectrum ? tone_count : 0;
        manual_cell_ = false;
    }

    void show_frame(const Trace& trace, std::size_t first, std::size_t reached, double source_seconds,
                    bool transmit_preview) {
        if (trace_ != &trace) manual_cell_ = false;
        trace_ = &trace;
        first_row_ = first;
        reached_rows_ = reached;
        source_seconds_ = source_seconds;
        transmit_preview_ = transmit_preview;
        const std::size_t end = std::min(first_row_ + tone_count, reached_rows_);
        if (!manual_cell_ || selected_row_ < first_row_ || selected_row_ >= end) {
            manual_cell_ = false;
            selected_row_ = end > first_row_ ? end - 1 : first_row_;
            for (std::size_t row = end; row > first_row_; --row) {
                if (cell(row - 1).scored) {
                    selected_row_ = row - 1;
                    break;
                }
            }
        }
        inspect_selected();
    }

    void show_options(DetectorPlane plane, int track_choice, bool raw_phase) {
        plane_ = plane;
        track_choice_ = track_choice;
        raw_phase_ = raw_phase;
        redraw();
    }

    TrackKind track() const {
        return track_for(cell(selected_row_));
    }

    bool phase_available() const {
        return phase_reference_available() || soft_phase_track(cell(selected_row_));
    }

    bool phase_reference_available() const {
        return snapshot_ && phase_track(cell(selected_row_));
    }

    bool score_available() const {
        return snapshot_ && snapshot_->has_spectrum;
    }

    Rect history_rect() const {
        return {x() + 9, y() + scope_height + gap + 62, 15,
                h() - scope_height - gap - 129};
    }

private:
    static constexpr std::size_t tone_values = tone_count;
    static constexpr int scope_height = 112;
    static constexpr int gap = 14;
    struct Cell {
        const Snapshot* detector{};
        const TraceBlock* block{};
        std::size_t tone{};
        bool scored{};
    };

    const Snapshot* snapshot_{};
    const Trace* trace_{};
    std::vector<Rgb> pixels_;
    std::size_t selected_tone_ = 23;
    std::size_t selected_row_ = 23;
    std::size_t first_row_{};
    std::size_t reached_rows_{};
    double source_seconds_{};
    bool transmit_preview_{};
    bool manual_cell_{};
    DetectorPlane plane_{DetectorPlane::Joint};
    bool raw_phase_{};
    int track_choice_{};
    Rect heat_{};

    Cell cell(std::size_t row) const {
        if (row >= reached_rows_) return {};
        if (!trace_) return {snapshot_, nullptr, row, snapshot_ && snapshot_->has_spectrum};
        const auto& block = trace_->blocks[row / tone_count];
        return {&block.detector, &block, row % tone_count, source_seconds_ >= block.score_ready_seconds};
    }

    void inspect_selected() {
        const auto selected = cell(selected_row_);
        snapshot_ = selected.scored ? selected.detector : nullptr;
        selected_tone_ = selected.tone;
    }

    bool tx_monitor() const {
        return trace_ && trace_->source == TransmissionSource::FullOutput && plane_ == DetectorPlane::Joint;
    }

    const std::array<float, grid_size>& trace_power(const TraceBlock& block) const {
        return tx_monitor() ? block.tx_monitor_power_above_noise_db : block.receiver_power_above_noise_db;
    }

    static Decision reception(const Snapshot& data) {
        return data.has_tx ? data.loopback_decision : data.decision;
    }

    static int received_word(const Snapshot& data) {
        return data.has_tx ? data.loopback_word : data.winning_word;
    }

    static bool coherent_support(const Snapshot& data) {
        return received_word(data) >= 0 && received_word(data) == data.coherent_word
            && data.coherent_available && data.coherent_score > data.cutoff_coherent;
    }

    TrackKind track_for(Cell value) const {
        if (!value.detector) return TrackKind::None;
        const auto& data = *value.detector;
        if (track_choice_ == 0 && data.has_tx && tx_monitor()) return TrackKind::TransmitTruth;
        if (!value.scored) return TrackKind::None;
        if (track_choice_ == 1 && data.per_tone_available) return TrackKind::PerToneWinner;
        if (track_choice_ == 2 && data.coherent_available) return TrackKind::CoherentWinner;
        if (plane_ == DetectorPlane::Energy)
            return data.display_track == TrackKind::PerToneWinner ? data.display_track : TrackKind::None;
        if (data.display_track == TrackKind::SoftWinner) return TrackKind::SoftWinner;
        if (plane_ == DetectorPlane::Joint && coherent_support(data)) return TrackKind::CoherentWinner;
        if (data.has_tx) {
            if (data.loopback_decision == Decision::PerToneAccepted) return TrackKind::PerToneWinner;
            if (data.loopback_decision == Decision::CoherentAccepted) return TrackKind::CoherentWinner;
            if (data.loopback_decision == Decision::SoftAccepted) return TrackKind::SoftWinner;
            return TrackKind::None;
        }
        return data.display_track;
    }

    bool phase_track(Cell value) const {
        return value.scored && value.detector->has_coherent
            && (track_for(value) == TrackKind::CoherentWinner
                || (plane_ == DetectorPlane::Joint && track_for(value) == TrackKind::TransmitTruth));
    }

    bool soft_phase_track(Cell value) const {
        return value.scored && value.detector->has_soft_phase && track_for(value) == TrackKind::SoftWinner;
    }

    void draw() override {
        constexpr int side_w = 328;
        const Rect scope{x(), y(), w(), scope_height};
        const Rect detector{x(), y() + scope_height + gap, w() - gap - side_w, h() - scope_height - gap};
        const Rect inspector{x() + w() - side_w, detector.y, side_w, detector.h};
        draw_scope(scope);
        draw_detector(detector);
        draw_inspector(inspector);
    }

    int handle(int event) override {
        if (event == FL_FOCUS || event == FL_UNFOCUS) {
            redraw();
            return 1;
        }
        if (!reached_rows_) return Fl_Widget::handle(event);
        if (event == FL_PUSH && Fl::event_inside(heat_.x, heat_.y, heat_.w, heat_.h)) {
            take_focus();
            const auto row = first_row_ + std::min(tone_values - 1,
                std::size_t((Fl::event_y() - heat_.y) * tone_values / heat_.h));
            if (row >= reached_rows_) return 1;
            selected_row_ = row;
            manual_cell_ = true;
            if (trace_) inspect_selected();
            else selected_tone_ = row;
            redraw();
            do_callback();
            return 1;
        }
        if (event == FL_KEYDOWN) {
            switch (Fl::event_key()) {
            case FL_Up:
                if (selected_row_ > first_row_) --selected_row_;
                break;
            case FL_Down:
                selected_row_ = std::min(std::min(first_row_ + tone_count, reached_rows_) - 1, selected_row_ + 1);
                break;
            default:
                return Fl_Widget::handle(event);
            }
            manual_cell_ = true;
            if (trace_) inspect_selected();
            else selected_tone_ = selected_row_;
            redraw();
            do_callback();
            return 1;
        }
        return Fl_Widget::handle(event);
    }

    void draw_scope(Rect area) const {
        card(area);
        const auto* scope_label = snapshot_ && (snapshot_->soft_available || snapshot_->word_pending)
            ? "Coded I diagnostic scope" : "Detector input scope";
        text(scope_label, area.x + 16, area.y + 22, title, 15, FL_HELVETICA_BOLD);
        const bool has_input = snapshot_ && snapshot_->has_input;
        const auto erasures = has_input ? std::count(snapshot_->input_erased.begin(), snapshot_->input_erased.end(), 1) : 0;
        right_text(has_input
                       ? format("Baseband I codes  |  3.2 ksample/s  |  nominal cell 1  |  %td erased", erasures)
                       : "Baseband I codes  |  3.2 ksample/s  |  nominal cell 1",
                   area.x + area.w - 16, area.y + 22);
        const Rect scope{area.x + 50, area.y + 40, area.w - 70, area.h - 68};
        const int zero = scope.y + scope.h / 2;
        for (int i = 0; i <= 4; ++i) {
            const int x_tick = scope.x + i * (scope.w - 1) / 4;
            line(x_tick, scope.y, x_tick, scope.y + scope.h, border_color);
            const auto tick = format("%d ms", i * 40);
            if (i == 4) right_text(tick, x_tick, scope.y + scope.h + 17, muted, 11);
            else text(tick, x_tick, scope.y + scope.h + 17, muted, 11);
        }
        line(scope.x, zero, scope.x + scope.w - 1, zero, border_color);
        text("+7", area.x + 20, scope.y + 5, muted, 11);
        text("0", area.x + 25, zero + 4, muted, 11);
        text("-7", area.x + 21, scope.y + scope.h, muted, 11);
        if (!has_input) {
            text(trace_ ? "Waiting for detector input receipt" : "Input unavailable", scope.x + 16, zero - 8, amber);
            return;
        }
        bool in_trace = false;
        for (std::size_t i = 0; i < fft_size; ++i) {
            const double x_point = scope.x + double(i) * scope.w / fft_size;
            if (snapshot_->input_erased[i]) {
                if (in_trace) fl_end_line();
                in_trace = false;
                line(int(x_point), scope.y, int(x_point), scope.y + 6, amber);
                continue;
            }
            if (!in_trace) {
                fl_color(blue);
                fl_begin_line();
            }
            in_trace = true;
            const double y_point = zero - (scope.h / 2. - 1.) * snapshot_->input_i_code[i] / 7.;
            fl_vertex(x_point, y_point);
        }
        if (in_trace) fl_end_line();
    }

    static const std::array<float, grid_size>& spectrum(const Snapshot& data, TrackKind track) {
        if (track == TrackKind::PerToneWinner && data.has_energy_spectrum) return data.energy_spectrum_db;
        if (track == TrackKind::CoherentWinner && data.has_coherent_spectrum) return data.coherent_spectrum_db;
        return data.nominal_spectrum_db;
    }

    const std::array<std::int16_t, tone_count>* positions(Cell value) const {
        switch (track_for(value)) {
        case TrackKind::TransmitTruth: return &value.detector->tx_position;
        case TrackKind::PerToneWinner: return &value.detector->energy_position;
        case TrackKind::CoherentWinner: return &value.detector->coherent_position;
        case TrackKind::SoftWinner: return &value.detector->soft_position;
        case TrackKind::None: return nullptr;
        }
        return nullptr;
    }

    static bool admitted(TrackKind kind, const Snapshot& data) {
        const auto decision = reception(data);
        return (decision == Decision::PerToneAccepted && kind == TrackKind::PerToneWinner)
            || (decision == Decision::CoherentAccepted && kind == TrackKind::CoherentWinner)
            || (decision == Decision::SoftAccepted && kind == TrackKind::SoftWinner);
    }

    std::string track_label() const {
        const Cell selected = cell(selected_row_);
        const auto kind = track_for(selected);
        if (kind == TrackKind::TransmitTruth) return "TX planned marks";
        if (!selected.scored) return {};
        const auto& data = *selected.detector;
        if (kind == TrackKind::None) return "No selected track";
        if (admitted(kind, data)) return "Admitted track";
        if (kind == TrackKind::CoherentWinner && coherent_support(data)) return "Coherent support";
        const bool passed = kind == TrackKind::PerToneWinner
            ? data.per_tone_score > data.cutoff_per_tone : data.coherent_score > data.cutoff_coherent;
        return passed ? "Alternate passing candidate" : "Below-cutoff candidate";
    }

    void draw_detector(Rect area) {
        card(area);
        text("Detector waterfall", area.x + 16, area.y + 24, title, 16, FL_HELVETICA_BOLD);
        right_text(track_label(), area.x + area.w - 16, area.y + 24, blue);
        const bool available = reached_rows_ > 0;
        std::string caption = trace_ ? "Waiting for the first aperture" : "No aperture evaluated";
        if (available && plane_ == DetectorPlane::Energy) {
            caption = "Native per-tone evidence";
            if (snapshot_) caption += format("  |  Selected %u-bin aperture", snapshot_->energy_aperture_width_bins);
        } else if (available && trace_) {
            caption = tx_monitor() ? "Ideal full-scale TX + modeled reference noise"
                : trace_->blind ? "Capture FFT  |  Estimated noise floor"
                                : "Native detector FFT  |  Configured noise reference";
            const auto selected = cell(selected_row_);
            if (!tx_monitor() && selected.scored && selected.detector->has_soft_spectrum) {
                caption = "Soft detector FFT  |  Aperture " +
                    format("%+.0f ms", selected.detector->soft_timing_samples * 1000. / sample_rate_hz);
                if (selected.detector->soft_detector == SoftDetector::ArrivalCovariance)
                    caption += format("  |  Arrival %+.2f ms", selected.detector->soft_arrival_quarters * 250. / sample_rate_hz);
                if (selected.detector->soft_detector == SoftDetector::ClockArrivalCovariance)
                    caption += format("  |  Clock %+.0f ppm", selected.detector->soft_clock_ppm);
            }
            if (const auto* marks = positions(selected)) {
                const int position = (*marks)[selected.tone];
                if (selected.block && position >= 0 && position < int(position_count)) {
                    const auto& power = trace_power(*selected.block);
                    caption += format("  |  Bin %+.1f dB vs floor", power[selected.tone * position_count + position]);
                }
            }
        } else if (available) {
            int offset = 0;
            if (track() == TrackKind::PerToneWinner) offset = snapshot_->energy_time_samples;
            if (track() == TrackKind::CoherentWinner) offset = snapshot_->coherent_coarse_time_samples;
            caption = format("Native FFT bin power  |  aperture at %+.0f ms from nominal",
                             offset * 1000. / sample_rate_hz);
        }
        text(caption, area.x + 16, area.y + 45);

        const int margin = trace_ ? 76 : 56;
        heat_ = {area.x + margin, area.y + 62, area.w - margin - 54, area.h - 129};
        if (available) {
            draw_heat();
            draw_tracks();
        } else {
            fl_color(background);
            fl_rectf(heat_.x, heat_.y, heat_.w, heat_.h);
            text(trace_ && trace_->blind ? "Listening for FSK timing"
                 : trace_ ? "Source time starts at 0 s" : "Detector data unavailable",
                 heat_.x + 13, heat_.y + 26, amber);
        }
        fl_color(Fl::focus() == this ? blue : border_color);
        fl_rect(heat_.x, heat_.y, heat_.w, heat_.h);
        draw_axes();
        draw_legend(area, available);
    }

    static double fixed_power_color(double db) {
        return std::isfinite(db) ? (db + 12.) / 24. : 0.;
    }

    void draw_heat() {
        pixels_.resize(std::size_t(heat_.w) * heat_.h);
        for (int y = 0; y < heat_.h; ++y) {
            const auto row = std::size_t(y) * tone_values / heat_.h;
            const auto value = cell(first_row_ + row);
            const float* bins = nullptr;
            const std::uint8_t* energy = nullptr;
            if (value.detector) {
                if (plane_ == DetectorPlane::Energy) {
                    if (value.scored && value.detector->has_energy) energy = value.detector->energy_evidence.data();
                } else if (value.block && (tx_monitor() || value.scored)) {
                    bins = trace_power(*value.block).data();
                } else if (!value.block) bins = spectrum(*value.detector, track_for(value)).data();
            }
            for (int x = 0; x < heat_.w; ++x) {
                const auto pos = std::size_t(x) * position_count / heat_.w;
                const std::size_t index = value.tone * position_count + pos;
                Rgb color{13, 21, 30};
                if (energy) color = heat_color(energy[index] / 15.);
                if (bins) {
                    const double db = bins[index];
                    color = heat_color(value.block ? fixed_power_color(db)
                        : (std::isfinite(db) ? (db + 12.) / 30. : 0.));
                }
                pixels_[std::size_t(y) * heat_.w + x] = color;
            }
        }
        static_assert(sizeof(Rgb) == 3);
        fl_draw_image(pixels_.front().data(), heat_.x, heat_.y, heat_.w, heat_.h, 3);
    }

    int row_y(std::size_t row) const {
        return heat_.y + static_cast<int>((row * heat_.h + tone_values - 1) / tone_values);
    }

    void draw_tracks() const {
        fl_push_clip(heat_.x, heat_.y, heat_.w, heat_.h);
        for (std::size_t row = 0; row < tone_values; ++row) {
            const auto absolute = first_row_ + row;
            const auto value = cell(absolute);
            const auto* marks = positions(value);
            const int top = row_y(row);
            if (absolute == selected_row_ && value.detector) {
                const int center_y = (top + row_y(row + 1)) / 2;
                line(heat_.x, center_y, heat_.x + heat_.w - 1, center_y, border_color);
            }
            if (!marks) continue;
            const int position = (*marks)[value.tone];
            if (position < 0 || position >= static_cast<int>(position_count)) continue;
            const int center = heat_.x + (position * 2 + 1) * heat_.w / (2 * int(position_count));
            const int height = std::max(3, row_y(row + 1) - top);
            const auto kind = track_for(value);
            const auto& data = *value.detector;
            const bool accepted = value.scored && (admitted(kind, data)
                || (kind == TrackKind::CoherentWinner && coherent_support(data)));
            const auto color = absolute == selected_row_ ? amber : (accepted ? green : blue);
            const int aperture = kind == TrackKind::PerToneWinner ? data.energy_aperture_width_bins : 1;
            const int box_width = std::max(7, (aperture * heat_.w + int(position_count) - 1) / int(position_count));
            if (kind != TrackKind::TransmitTruth && !accepted) fl_line_style(FL_DOT);
            fl_color(color);
            fl_rect(center - box_width / 2, top, box_width, height);
            fl_line_style(0);
        }
        fl_pop_clip();
        if ((plane_ == DetectorPlane::Joint && track() != TrackKind::SoftWinner) || track_choice_ == 2)
            draw_receipts();
    }

    void draw_receipts() const {
        const int x = heat_.x + heat_.w + 8;
        const int w = 26;
        text("Sum", x, heat_.y - 8, muted, 11);
        fl_color(border_color);
        fl_rect(x, heat_.y, w, heat_.h);
        std::size_t row = 0;
        while (row < tone_values) {
            const auto value = cell(first_row_ + row);
            if (!value.scored) {
                ++row;
                continue;
            }
            const auto& data = *value.detector;
            if (phase_track(value) && data.window_width_tones) {
                const auto sum = data.coherent_window_sum[value.tone];
                const double power = double(sum.i) * sum.i + double(sum.q) * sum.q;
                const auto rgb = heat_color(power > 0 ? (10. * std::log10(power) + 10.) / 65. : 0.);
                const std::size_t extent = data.window_width_tones - value.tone % data.window_width_tones;
                const std::size_t end = std::min(tone_values, row + extent);
                fl_color(fl_rgb_color(rgb[0], rgb[1], rgb[2]));
                fl_rectf(x + 1, row_y(row) + 1, w - 2, std::max(1, row_y(end) - row_y(row) - 2));
                if (selected_row_ >= first_row_ + row && selected_row_ < first_row_ + end) {
                    fl_color(amber);
                    fl_rect(x, row_y(row), w, row_y(end) - row_y(row));
                }
                row = end;
            } else {
                if (track_for(value) == TrackKind::PerToneWinner) {
                    const int position = data.energy_position[value.tone];
                    if (position >= 0 && position < int(position_count)) {
                        const auto code = data.energy_evidence[value.tone * position_count + position];
                        const auto width = 1 + code * (w - 3) / 15;
                        fl_color(amber);
                        fl_rectf(x + 1, row_y(row) + 1, width, std::max(1, row_y(row + 1) - row_y(row) - 2));
                    }
                }
                ++row;
            }
        }
    }

    void draw_axes() const {
        constexpr std::array<double, 5> frequency_ticks{450., 1000., 1550., 2100., 2643.75};
        for (auto hz : frequency_ticks) {
            const double pos = (hz - first_frequency_hz) / frequency_step_hz;
            const int x_tick = heat_.x + int((pos + .5) * heat_.w / position_count);
            line(x_tick, heat_.y + heat_.h, x_tick, heat_.y + heat_.h + 4, muted);
            const auto label = hz == frequency_ticks.back() ? format("%.2f", hz) : format("%.0f", hz);
            if (hz == frequency_ticks.back()) right_text(label, heat_.x + heat_.w, heat_.y + heat_.h + 17, muted, 11);
            else text(label, x_tick - (hz == frequency_ticks.front() ? 0 : 13),
                      heat_.y + heat_.h + 17, muted, 11);
        }
        constexpr std::array<std::size_t, 5> time_ticks{0, 16, 32, 48, 64};
        if (!trace_ || blind_grid_ready(*trace_, source_seconds_)) {
            for (auto row : time_ticks) {
                const int y_tick = row_y(row);
                line(heat_.x - 4, y_tick, heat_.x, y_tick, muted);
                const double t = (trace_ ? trace_->row_origin_seconds : 0.)
                    + (first_row_ + row) * tone_duration_seconds;
                right_text(format("%.2f", t), heat_.x - 10, y_tick + 4, muted, 11);
            }
            text("s", heat_.x - 42, heat_.y - 9, muted, 11);
        }
        text(trace_ && trace_->blind ? "Capture time (s)" : trace_ ? "Source time (s)" : "Time from aperture start",
             heat_.x, heat_.y + heat_.h + 34, muted, 11);
        right_text("Audio-grid frequency (Hz)", heat_.x + heat_.w, heat_.y + heat_.h + 34, muted, 11);
    }

    void draw_legend(Rect area, bool available) const {
        if (!available) return;
        const int y = area.y + area.h - 15;
        const int x = area.x + 16;
        constexpr int width = 96;
        for (int dx = 0; dx < width; ++dx) {
            const auto color = heat_color(dx / double(width - 1));
            line(x + dx, y - 8, x + dx, y, fl_rgb_color(color[0], color[1], color[2]));
        }
        text(plane_ == DetectorPlane::Energy ? "0 to 15 evidence code"
             : trace_ && snapshot_ && snapshot_->has_soft_spectrum ? "-12 to +12 dB vs estimated floor"
             : trace_ ? "-12 to +12 dB vs noise floor"
                      : "-12 to +18 dB vs row median",
             x + width + 8, y, muted, 11);
        right_text(plane_ == DetectorPlane::Joint && track() != TrackKind::SoftWinner
                       ? "Sum power (codes^2) or per-tone code" : "64 cells  |  160 ms each",
                   area.x + area.w - 16, y, muted, 11);
    }

    void draw_inspector(Rect area) const {
        card(area);
        const int left = area.x + 16;
        const int right = area.x + area.w - 16;
        const int top = area.y;
        text("Receiver decision", left, top + 24, title, 16, FL_HELVETICA_BOLD);
        if (!snapshot_) {
            const auto selected = cell(selected_row_);
            text(selected.detector ? "Awaiting native score" : "Awaiting input", left, top + 49, amber, 16);
            if (selected.block && !trace_->blind)
                text(format("Block %zu  |  receipt at %.2f s", selected_row_ / tone_count + 1,
                            selected.block->score_ready_seconds), left, top + 74);
            draw_service(area);
            return;
        }
        const auto& data = *snapshot_;
        if (data.has_spectrum && (!trace_ || !trace_->blind || data.soft_available)) {
            const bool provisional = trace_ && trace_->source == TransmissionSource::ModeledReceiver
                && (trace_->blind || trace_->radio_power || trace_->settings.diffuse_doppler_width_hz > 0.
                    || data.soft_available || data.word_pending);
            right_text(provisional ? "Provisional cutoffs" : "Nominal 1% per block", right, top + 24, muted, 11);
        }
        const bool accepted = word_accepted(data.decision);
        const auto label = data.word_pending ? std::string("Collecting label copies") : decision_label(data.decision);
        text(accepted ? label + format("  %03d", data.winning_word) : label,
             left, top + 49, accepted ? green : (data.decision == Decision::Unscored ? amber : blue),
             16, FL_HELVETICA_BOLD);
        const auto selected = cell(selected_row_);
        const bool model_miss = selected.block && !trace_->blind && selected.block->transmitted
            && !data.word_pending && data.decision == Decision::ScoredAbsent;
        const int branch_top = data.has_tx || model_miss ? top + 94 : top + 74;
        if (data.has_tx)
            text(format("Local detector: %s %03d", decision_label(data.loopback_decision).c_str(), data.loopback_word),
                 left, top + 73);
        else if (model_miss)
            text("TX schedule active  |  receiver missed word", left, top + 73, amber, 12);
        if (data.soft_available && (track() == TrackKind::SoftWinner || track() == TrackKind::None)) {
            draw_score(soft_detector_label(data.soft_detector), true, data.soft_score, data.soft_cutoff,
                       left, right, branch_top);
        } else if (!data.word_pending || track() != TrackKind::None) {
            draw_score("Per-tone", data.per_tone_available, data.per_tone_score, data.cutoff_per_tone,
                       left, right, branch_top);
            draw_score("Coherent", data.coherent_available, data.coherent_score, data.cutoff_coherent,
                       left, right, branch_top + 20);
        } else {
            text("Word decision follows the final copy.", left, branch_top, muted, 12);
        }
        line(left, branch_top + 31, right, branch_top + 31, border_color);

        if (soft_phase_track(selected)) draw_soft_phase(area, branch_top + 54);
        else if (phase_reference_available() && data.window_width_tones) draw_phase(area, branch_top + 54);
        else draw_other_selection(area, branch_top + 54);
        draw_service(area);
    }

    void draw_service(Rect area) const {
        const int left = area.x + 16;
        const int right = area.x + area.w - 16;
        const int service_y = area.y + area.h - 65;
        line(left, service_y - 12, right, service_y - 12, border_color);
        std::string heading = trace_ ? "Simulation timeline" : "Search service";
        if (trace_ && transmit_preview_) {
            const auto last_tx = std::find_if(trace_->blocks.rbegin(), trace_->blocks.rend(),
                                              [](const auto& block) { return block.transmitted; });
            const bool emitting = last_tx != trace_->blocks.rend()
                && source_seconds_ < last_tx->row_start_seconds + tone_count * tone_duration_seconds;
            heading = emitting ? "Transmit preview (1x)"
                : source_seconds_ < trace_->duration_seconds ? "TX ended | receiving reference tail"
                                                             : "Transmit preview finished";
        }
        text(heading, left, service_y + 3, title, 14, FL_HELVETICA_BOLD);
        if (trace_) {
            text(format("%.2f / %.2f s %s  |  %.1f ms compute", source_seconds_,
                        trace_->duration_seconds, trace_->blind ? "capture" : "source",
                        trace_->compute_seconds * 1000.), left, service_y + 23);
            const auto completion = std::find_if(trace_->blocks.begin(), trace_->blocks.end(), [this](const auto& block) {
                return block.completed_message && source_seconds_ >= block.score_ready_seconds;
            });
            if (completion != trace_->blocks.end())
                text("Message closed after two scored absences", left, service_y + 44, green, 12);
            else if (snapshot_)
                text(format("%.2f ms native search for selected block", snapshot_->search_seconds * 1000.),
                     left, service_y + 44, muted, 12);
        } else if (snapshot_ && snapshot_->has_spectrum) {
            text(format("%.2f ms search + capture  /  10.24 s input", snapshot_->search_seconds * 1000.),
                 left, service_y + 23);
            text("Live backlog unavailable in this replay", left, service_y + 44);
        } else {
            text("Input missing  |  block unscored", left, service_y + 23, amber);
        }
    }

    static void draw_score(const char* name, bool available, double score, double cutoff,
                           int left, int right, int y) {
        text(name, left, y);
        right_text(available ? format("%.3f / %.3f cutoff", score, cutoff) : "Unavailable", right, y,
                   available && score > cutoff ? green : muted, 13, FL_COURIER);
    }

    void draw_other_selection(Rect area, int y) const {
        const int left = area.x + 16;
        text("Selected cell", left, y, title, 15, FL_HELVETICA_BOLD);
        const auto* marks = positions(cell(selected_row_));
        if (!marks) {
            const char* hint = snapshot_->decision == Decision::ScoredAbsent
                ? "Choose a branch maximum to inspect a candidate." : "No tone track for this observation.";
            text(hint, left, y + 24, muted, 12);
            return;
        }
        const int position = (*marks)[selected_tone_];
        text(format("Cell %zu  |  %.2f Hz", selected_tone_ + 1,
                    first_frequency_hz + frequency_step_hz * position), left, y + 24, amber);
        if (track() == TrackKind::TransmitTruth) {
            text(format("Keyed phase offset  %d deg", 90 * snapshot_->tx_phase_quarter_turn[selected_tone_]),
                 left, y + 45);
            text("Relative to the common local TX phase", left, y + 65);
            text("Flat local path with generated noise", left, y + 85);
        } else if (track() == TrackKind::SoftWinner) {
            text(format("Word %03d  |  %s", snapshot_->winning_word,
                        soft_detector_label(snapshot_->soft_detector)), left, y + 45);
            text(format("Scored aperture  %+.0f ms from nominal",
                        snapshot_->soft_timing_samples * 1000. / sample_rate_hz), left, y + 65);
            text("Choose the coherent maximum to inspect phase.", left, y + 85, muted, 12);
        } else {
            text(format("Word %03d  |  %u-bin energy aperture", snapshot_->per_tone_word,
                        snapshot_->energy_aperture_width_bins), left, y + 45);
            text(format("Selected per-tone evidence  %u / 15", unsigned(snapshot_->energy_evidence[
                        selected_tone_ * position_count + position])), left, y + 65);
            text("Choose the coherent maximum to inspect phase.", left, y + 85, muted, 12);
        }
    }

    void draw_phase(Rect area, int y) const {
        const auto& data = *snapshot_;
        const int left = area.x + 16;
        const int right = area.x + area.w - 16;
        const auto width = data.window_width_tones;
        const auto start = selected_tone_ / width * width;
        const auto end = std::min(tone_values, start + width);
        const auto& values = raw_phase_ ? data.coherent_raw : data.coherent_corrected;
        const auto z = values[selected_tone_];
        const auto sum = data.coherent_window_sum[selected_tone_];
        const int position = data.coherent_position[selected_tone_];
        text(raw_phase_ ? "Uncorrected projection phase" : "Corrected coherent phase",
             left, y, title, 15, FL_HELVETICA_BOLD);
        text(format("Word %03d  |  cells %zu-%zu  |  %.2f s", data.coherent_word,
                    start + 1, end, width * tone_duration_seconds), left, y + 19);
        text(format("Cell %zu  |  %.2f Hz  |  %s", selected_tone_ + 1,
                    first_frequency_hz + frequency_step_hz * position,
                    nonzero(z) ? format("%+.0f deg", phase(z)).c_str() : "phase unavailable"),
             left, y + 38, amber);
        text(format("I %+.2f / Q %+.2f  |  magnitude %.2f codes", z.i, z.q, std::hypot(z.i, z.q)),
             left, y + 55, muted, 12);

        const int phase_height = std::min(100, area.y + area.h - y - 246);
        const Rect plot{left + 32, y + 70, right - left - 36, phase_height};
        draw_phase_points(plot, values, start, end);
        const int bottom = plot.y + plot.h;
        text("Cell order  |  dot size follows magnitude", left, bottom + 16, muted, 11);
        text(format("Corrected sum   I %+.2f   Q %+.2f", sum.i, sum.q),
             left, bottom + 34, blue, 12);
        text(format("Sum magnitude %.2f codes  |  %s", std::hypot(sum.i, sum.q),
                    nonzero(sum) ? format("%+.0f deg", phase(sum)).c_str() : "undefined phase"),
             left, bottom + 51, muted, 11);
        text(format("FFT %+.0f ms  |  phase timing %+.0f ms  |  %+.4f Hz",
                    data.coherent_coarse_time_samples * 1000. / sample_rate_hz,
                    data.coherent_fine_time_samples * 1000. / sample_rate_hz,
                    data.frequency_cycles_per_block / (tone_count * tone_duration_seconds)),
             left, bottom + 67, muted, 11);
        text("Phase is conditional on the searched fit.", left, bottom + 83, muted, 11);
    }

    void draw_soft_phase(Rect area, int y) const {
        const auto& data = *snapshot_;
        const int left = area.x + 16;
        const auto value = data.soft_phase[selected_tone_];
        const auto sum = data.soft_sum;
        const int position = data.soft_position[selected_tone_];
        const bool clock = data.soft_detector == SoftDetector::ClockArrivalCovariance;
        const bool arrival = clock || data.soft_detector == SoftDetector::ArrivalCovariance;
        text(arrival ? "Timing-corrected tone phase" : "Corrected contribution phase",
             left, y, title, 15, FL_HELVETICA_BOLD);
        text(format("Cell %zu  |  %.2f Hz  |  %s", selected_tone_ + 1,
                    first_frequency_hz + frequency_step_hz * position,
                    nonzero(value) ? format("%+.0f deg", phase(value)).c_str() : "phase unavailable"),
             left, y + 19, amber);
        text(format("Projection I %+.3g  Q %+.3g", value.i, value.q), left, y + 36, muted, 12);
        const Rect plot{left + 32, y + 51, area.w - 68, std::min(82, area.y + area.h - y - 163)};
        draw_phase_points(plot, data.soft_phase, 0, tone_values);
        const int bottom = plot.y + plot.h;
        text("Displayed cells  |  dot size follows magnitude", left, bottom + 16, muted, 11);
        if (clock) {
            text(format("Clock %+.0f ppm  |  midpoint %+.3f ms", data.soft_clock_ppm,
                        data.soft_clock_arrival_quarters * 250. / sample_rate_hz), left, bottom + 34, blue, 12);
            text(format("Aperture %+.0f ms", data.soft_timing_samples * 1000. / sample_rate_hz),
                 left, bottom + 51, muted, 11);
        } else if (arrival) {
            text(format("Arrival %+.3f ms  |  aperture %+.0f ms", data.soft_arrival_quarters * 250. / sample_rate_hz,
                        data.soft_timing_samples * 1000. / sample_rate_hz), left, bottom + 34, blue, 12);
            text("Covariance uses pairs of tone projections.", left, bottom + 51, muted, 11);
        } else {
            text(format("Whole-word sum  I %+.3g  Q %+.3g", sum.i, sum.q), left, bottom + 34, blue, 12);
            text(format("Sum magnitude %.3g  |  %s", std::hypot(sum.i, sum.q),
                        nonzero(sum) ? format("%+.0f deg", phase(sum)).c_str() : "undefined phase"),
                 left, bottom + 51, muted, 11);
        }
    }

    void draw_phase_points(Rect plot, const std::array<Complex, tone_count>& values,
                           std::size_t start, std::size_t end) const {
        for (int i = 0; i <= 2; ++i) {
            const int tick = plot.y + i * plot.h / 2;
            line(plot.x, tick, plot.x + plot.w, tick, border_color);
            right_text(format("%d", 180 - 180 * i), plot.x - 4, tick + 4, muted, 10);
        }
        float max_abs = 1.f;
        for (auto row = start; row < end; ++row)
            max_abs = std::max(max_abs, std::hypot(values[row].i, values[row].q));
        for (auto row = start; row < end; ++row) {
            const auto point = values[row];
            if (!nonzero(point)) continue;
            const int px = plot.x + int((row - start + .5) * plot.w / (end - start));
            const int py = plot.y + int((180. - phase(point)) * plot.h / 360.);
            const int radius = 2 + int(3 * std::hypot(point.i, point.q) / max_abs);
            fl_color(row == selected_tone_ ? amber : blue);
            fl_pie(px - radius, py - radius, 2 * radius + 1, 2 * radius + 1, 0, 360);
        }
    }
};

enum class OperatingMode { Receive, Transmit, SimulateBlind, SimulateConfigured };

bool is_simulation(OperatingMode mode) {
    return mode == OperatingMode::SimulateBlind || mode == OperatingMode::SimulateConfigured;
}
constexpr std::array profile_labels{"Flat", "Two-ray moderate", "Two-ray stressed", "Diffuse moderate", "Diffuse disturbed"};

std::string cover_report_text(const NoiseCoverReport& report, double fraction) {
    const auto& observer = report.observers;
    std::string result = format("%.0f%% target cover share at fixed mean transmit power\n", 100. * fraction);
    result += format("Tone energy %+.2f dB vs shaped Off   |   Crest factor %.1f dB\n\n",
        10. * std::log10(report.tone_power / report.reference_power), report.peak_to_mean_db);
    result += "Emitted spectrum                  99% width     Peak outside ±1.4 kHz\n";
    const auto spectrum = [&result](const char* label, const CoverSpectrum& value) {
        result += format("%-31s %6.0f Hz                  %6.1f dB   %s\n", label,
            value.occupied_99_hz, value.peak_oob_db, value.pass_2800_26 ? "Pass" : "Fail");
    };
    spectrum("Shaped Off reference", observer.reference_spectrum);
    spectrum("With cover", observer.covered_spectrum);
    result += "Target: ≤2,800 Hz and ≤−26 dB relative to mean in-band PSD.\n\n";

    result += "Native configured receiver        Correct     Absent     Wrong\n";
    const auto recovery = [&result](const char* label, const CoverRecovery& value) {
        result += format("%-31s %7u %10u %9u\n", label, value.correct, value.absent, value.wrong);
    };
    recovery("Shaped Off at full power", report.reference);
    recovery("With cover (waterfall)", report.received);
    recovery("Exact modeled subtraction", report.exact_subtraction);
    recovery("Subtract with 10 deg error", report.phase_error);
    result += "Two active words per row, with the same channel and ambient noise.\n";
    result += "Subtraction uses supplied cover, timing and channel.\n\n";

    result += "Unkeyed direct-path observer      Energy hits     Tone hits      Trials\n";
    const auto observer_row = [&result](const char* label, unsigned energy, unsigned tone, unsigned trials) {
        result += format("%-32s %8u      %8u      %6u\n", label, energy, tone, trials);
    };
    observer_row("Quiet false alarms", observer.energy_null_hits, observer.tone_null_hits, observer.quiet_holdout_streams);
    const auto detection = [&observer_row](const CoverObserverPoint& point) {
        const auto label = format("%5.1f dB  Shaped Off", point.block_e_over_n0_db);
        observer_row(label.c_str(), point.energy_reference_hits, point.tone_reference_hits, point.trials);
        observer_row("          With cover", point.energy_cover_hits, point.tone_cover_hits, point.trials);
    };
    detection(observer.configured);
    detection(observer.strong);
    result += format("Known 10.24 s start/grid, AWGN. Thresholds from %u quiet draws.\n\n",
        observer.calibration_streams);

    result += "Interference proxies               Tone contrast (Off → Cover)  Floor Δ\n";
    for (const auto* point : {&observer.configured, &observer.strong})
        result += format("%5.1f dB link                         %5.1f → %5.1f dB     %+.1f dB\n",
            point->block_e_over_n0_db, point->tone_prominence_reference_db,
            point->tone_prominence_cover_db, point->mean_floor_rise_db);
    result += "Tone contrast compares the strongest bin with the mean of the other bins.\n";
    result += "Floor change excludes the strongest bin. Audibility and false locks are untested.\n";
    return result;
}

std::string radio_drive_text(const RadioDrivePlan& drive) {
    const auto power_text = [](double mw) {
        return mw > 0. ? format("%.6g mW (%+.2f dBm)", mw, 10. * std::log10(mw))
                       : std::string("0 mW (off)");
    };
    std::string result = "FSK tone " + power_text(drive.power.fsk_mw) + "\n";
    result += "Integrated noise cover " + power_text(drive.power.cover_mw) + "\n";
    result += format("Required radio PEP (modeled) %.6g W  |  %.6g mW  |  %+.2f dBm\n",
        drive.required_pep_mw / 1000., drive.required_pep_mw, 10. * std::log10(drive.required_pep_mw));
    result += format("Composite mean %.6g mW  |  Original sample peak %.6g mW\n", drive.mean_mw, drive.sampled_peak_mw);
    if (drive.peak_oversampling > 1)
        result += format("PEP uses %u× digital interpolation of this finite shaped burst.\n", drive.peak_oversampling);
    else
        result += "PEP uses the ideal FSK waveform's sampled peak.\n";
    result += "At the required PEP, set calibrated peak drive to 100%.\n";
    result += format("Available calibrated radio PEP %.6g W\n", drive.power.full_output_mw / 1000.);
    if (drive.required_pep_mw > drive.power.full_output_mw * (1. + 1e-6))
        result += "Requested powers exceed this radio reference.\n";
    else
        result += format("At the available PEP, set peak drive amplitude to %.4g%% of full scale.\n",
                         100. * std::min(1., drive.reference_peak_amplitude()));
    result += "Calibrate the radio and drive in its linear range for this mode and filter.\n";
    return result;
}

std::string radio_report_text(const RadioPowerReport& report, const RadioPowerSettings& settings,
                              const RadioDrivePlan* drive = nullptr) {
    const auto& plan = report.plan;
    const bool helper = plan.pilot_reference_mw > 0.;
    std::string result;
    if (drive) {
        result = radio_drive_text(*drive) + "\n";
    } else {
        result = format("Radio peak reference %.6g mW (steady tone)\n", plan.full_output_mw);
        result += format("FSK %.6g mW   |   Integrated cover %.6g mW\n", plan.fsk_mw, plan.cover_mw);
        result += format("Composite mean %.6g mW   |   Sampled peak envelope %.6g mW\n", report.mean_mw, report.peak_mw);
        if (report.peak_mw > plan.full_output_mw * (1. + 1e-6))
            result += "Exceeds sampled radio peak reference. The model remains linear.\n";
    }
    if (helper) {
        result += format("Pilot means   550 Hz %.6g mW   |   2800 Hz %.6g mW\n",
            report.low_pilot_mw, report.high_pilot_mw);
        result += format("Pilot-pair sampled peak %.6g mW\n", report.pilot_peak_mw);
        if (!report.pilot_admitted) result += "Pilot pair has no headroom at the requested peak reference.\n";
        result += format("950 Hz auxiliary mean %.4g mW   |   peak %.4g mW   |   limit %.4g mW\n",
            report.auxiliary_mean_mw, report.auxiliary_peak_mw, plan.auxiliary_straight_mw);
        result += format("Sampled DATA stray screen %+.1f dB vs FSK   |   limit %+.1f dB   |   %s\n",
            report.placement_stray_db, settings.fsk_stray_limit_db, report.helper_placement_ok ? "pass" : "failed");
        result += format("Emitted DATA stray %+.1f dB   |   old auxiliary split %+.1f dB\n",
            report.emitted_stray_db, report.legacy_aux_stray_db);
        result += format("Modeled Helper after DATA isolation %+.1f dB vs nominal FSK\n", report.received_stray_db);
    }
    result += format("FSK grid %.2f–%.2f Hz   |   %d positions, 6.25 Hz spacing\n", report.first_fsk_hz,
        report.first_fsk_hz + (report.fsk_positions - 1) * frequency_step_hz, report.fsk_positions);
    if (report.matched_cover_db) {
        if (settings.cover_mode == CoverPowerMode::ObserverGoal)
            result += format("Cover goal %+.1f dB in the nominal 160 ms tone bin.\n", settings.cover_value);
        result += format("Measured cover vs FSK in the scheduled tone bins %+.1f dB.\n", *report.matched_cover_db);
    }
    if (report.cancellation) {
        const auto& fit = *report.cancellation;
        result += format("Keyed cover fit   |   %u accepted / %u rejected windows   |   %.3f s compute\n",
            fit.fitted_windows, fit.rejected_windows, report.cancellation_seconds);
        if (fit.fitted_windows)
            result += format("Receive energy reduction %.1f dB   |   acquired lag %d samples\n",
                fit.predicted_suppression_db, fit.acquisition_delay_samples);
        if (report.measured_cancellation_db)
            result += format("Cover suppression by simulated comparison %+.1f dB\n", *report.measured_cancellation_db);
    }
    const auto& mask = report.observers.emitted_spectrum;
    result += format("%s %.0f Hz / %+.1f dB peak OOB (%s).\n\n",
        report.initial_spectrum_only ? "Digital spectrum (first 20.48 s)" : "Composite digital spectrum",
        mask.occupied_99_hz, mask.peak_oob_db, mask.pass_2800_26 ? "passes target" : "exceeds target");

    result += radio_sends_data(settings.beacon) ? "Native DATA receiver             Correct    Absent    Wrong\n"
        : "Native DATA receiver             Correct    Absent    False admit\n";
    const auto recovery = [&result](const char* label, const CoverRecovery& value) {
        if (value.correct + value.absent + value.wrong == 0) return;
        result += format("%-31s %7u %9u %8u\n", label, value.correct, value.absent, value.wrong);
    };
    if (helper || plan.cover_mw > 0.) recovery("Cover off, same tone power", report.no_cover);
    if (helper) recovery("Selected input before isolation", report.wideband_input);
    if (report.cancellation) {
        recovery("Uncancelled DATA input", report.uncancelled);
        recovery("Receiver with keyed fit", report.received);
        recovery("Exact modeled cover subtraction", report.exact_subtraction);
        recovery("Subtract with 10 deg error", report.phase_error);
    } else {
        recovery(report.soft_decision ? "Receiver (soft combining)"
                 : report.energy_decision ? "Receiver (tone energy)" : "Joint FSK receiver", report.received);
        if (!report.energy_decision) recovery("Tone energy only", report.energy_only);
        recovery("Coherent FSK only", report.coherent_only);
    }
    result += format("Scored %u active word slot%s.\n", report.active_words, report.active_words == 1 ? "" : "s");
    if (helper || report.soft_decision || report.energy_decision || report.cancellation)
        result += "Detector cutoffs for this input path are provisional.\n";
    result += "\n";

    result += "Unkeyed observer                      Energy hits     Tone hits\n";
    const auto observer = [&result](const char* label, const RadioObserverContrast& value) {
        result += format("%s\n", label);
        result += format("  Null holdout                         %3u/%-3u        %3u/%-3u\n",
            value.energy_null_hits, value.null_trials, value.tone_null_hits, value.null_trials);
        result += format("  Active                               %3u/%-3u        %3u/%-3u\n",
            value.energy_active_hits, value.active_trials, value.tone_active_hits, value.active_trials);
    };
    observer("Selected emission vs quiet", report.observers.emission);
    observer("FSK-band activity with the same background", report.observers.fsk_activity);
    result += format("Direct AWGN, known grid, FSK reference E/N0 %.1f dB.\n",
        report.observers.fsk_block_e_over_n0_db);
    return result;
}

void show_radio_report(Fl_Window& parent, const std::string& report_text, bool detailed) {
    const int height = detailed ? 680 : 305;
    Fl_Double_Window dialog(760, height, "Matrix transmit power results");
    dialog.position(parent.x() + (parent.w() - dialog.w()) / 2, parent.y() + (parent.h() - dialog.h()) / 2);
    dialog.set_modal();
    dialog.color(background);
    Fl_Text_Buffer buffer;
    buffer.text(report_text.c_str());
    Fl_Text_Display display(16, 16, 728, height - 67);
    display.buffer(buffer);
    display.textfont(FL_COURIER);
    display.textsize(14);
    display.textcolor(title);
    display.color(panel);
    Fl_Button close(644, height - 40, 100, 27, "Close");
    close.callback([](Fl_Widget*, void* context) { static_cast<Fl_Window*>(context)->hide(); }, &dialog);
    dialog.end();
    dialog.show();
    while (dialog.shown()) Fl::wait();
}
constexpr std::array speeds{PlaybackSpeed::OneFifth, PlaybackSpeed::Normal, PlaybackSpeed::Fivefold,
                            PlaybackSpeed::FitToThreeSeconds, PlaybackSpeed::FitToThirtySeconds};
constexpr std::array speed_labels{"0.20×", "1×", "5×", "3 s", "30 s"};
constexpr int default_speed = 3;
constexpr std::array compute_labels{"Default (fastest)", "CPU", "Vulkan GPU"};
static_assert(compute_labels.size() == static_cast<std::size_t>(BlindCompute::Vulkan) + 1);

struct ProcessingLabel {
    const char* stage;
    const char* route;
    const char* unit;
};

constexpr std::array processing_labels{
    ProcessingLabel{"Waveform and channel", "CPU simulation", "trace(s)"},
    ProcessingLabel{"Helper survey", "CPU FFT / fit", "fit(s)"},
    ProcessingLabel{"Input filtering", "CPU FFT filter", "samples"},
    ProcessingLabel{"Coarse projections", "CPU FFT / scale", "apertures"},
    ProcessingLabel{"Keyed word search", "CPU energy gather", "scores"},
    ProcessingLabel{"Keyed word search", "Vulkan FP32 gather", "scores"},
    ProcessingLabel{"Fine DATA search", "CPU refine / score", "fine passes"},
    ProcessingLabel{"Diagnostics", "CPU reports", "passes"},
};
static_assert(processing_labels.size() == static_cast<std::size_t>(ProcessingStage::Count));

std::string processing_text(const ProcessingSnapshot& run, bool failed,
                            const datapump::gui::ResourceSample* live) {
    std::string result = format("%s | Wall time %.3f s\n",
        run.finished ? (failed ? "Incomplete run" : "Completed run") : "Computing", run.elapsed_seconds);
    if (run.process_cpu_seconds && run.cpu_capacity && *run.cpu_capacity > 0. && run.elapsed_seconds > 0.) {
        result += format("Run process CPU %.3f s | %.1f%% of %.2f effective CPUs\n", *run.process_cpu_seconds,
            100. * *run.process_cpu_seconds / (run.elapsed_seconds * *run.cpu_capacity), *run.cpu_capacity);
    } else {
        result += "Run process CPU unavailable\n";
    }
    if (live && live->cpu_busy_percent && live->cpu_capacity) {
        result += format("Current process CPU %.1f%% of %.2f effective CPUs | OS sample\n",
            *live->cpu_busy_percent, *live->cpu_capacity);
    } else {
        result += "Current process CPU awaiting a usable OS sample\n";
    }
    result += "GPU device busy now (all applications)\n";
    if (live && !live->gpus.empty()) {
        for (const auto& gpu : live->gpus) {
            const bool amd = gpu.vendor == datapump::gui::GpuVendor::amd;
            result += format("  %s %u (%s) | ", amd ? "AMD card" : "NVIDIA device", gpu.index,
                amd ? "DRM sysfs" : "NVML");
            result += gpu.busy_percent ? format("%u%% busy\n", *gpu.busy_percent)
                                       : "busy counter unavailable\n";
        }
    } else {
        result += "  No supported GPU device counters available\n";
    }
    if (!run.word_search_device.empty()) result += "\nWord search device | " + run.word_search_device + "\n";
    if (!run.word_search_detail.empty()) result += run.word_search_detail + "\n";
    if (run.word_search_gpu_setup_seconds)
        result += format("Vulkan device and pipeline setup %.3f s\n", *run.word_search_gpu_setup_seconds);
    if (run.word_search_gpu_command_seconds && run.elapsed_seconds > 0.) {
        const auto gpu_seconds = *run.word_search_gpu_command_seconds;
        result += format("Matrix GPU command time %.3f s | %.1f%% of wall for %llu timed assignments\n",
            gpu_seconds, 100. * gpu_seconds / run.elapsed_seconds,
            static_cast<unsigned long long>(run.word_search_gpu_timed_assignments));
    } else if (!run.word_search_device.empty()) {
        result += run.finished ? "Matrix GPU command timing unavailable for this run\n"
                               : "Matrix GPU command timing awaiting a timestamp sample\n";
    }
    const auto& copies = run.word_search_gpu_io;
    if (copies.row_bytes) {
        constexpr double mib = 1048576.;
        result += format("Vulkan mapped copies | %.2f MiB rows | %.2f MiB maps | %.2f MiB results\n",
                         copies.row_bytes / mib, copies.map_bytes / mib, copies.result_bytes / mib);
    }
    result += "\n";
    result += format("%-20s %-18s %-8s %6s %-20s %9s %9s %11s %7s\n",
        "Stage", "Route", "State", "Calls", "Completed work", "Last ms", "Total ms", "Avg us/unit", "Wall %");

    const auto active = [&](std::size_t index) { return run.active_seconds[index].has_value(); };
    const auto elapsed = [&](std::size_t index) {
        return run.rows[index].total_seconds + run.active_seconds[index].value_or(0.);
    };
    std::array<std::size_t, processing_labels.size()> order{};
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        if (active(a) != active(b)) return active(a);
        return elapsed(a) > elapsed(b);
    });
    for (const auto index : order) {
        const auto& row = run.rows[index];
        const auto& label = processing_labels[index];
        if (!row.assignments && !active(index)) continue;
        const auto work = format("%llu %s", static_cast<unsigned long long>(row.work_units), label.unit);
        const auto last = row.assignments ? format("%.3f", 1000. * row.last_seconds) : std::string("--");
        const auto average = row.work_units ? format("%.3f", 1e6 * row.total_seconds / row.work_units) : std::string("--");
        const double seconds = elapsed(index);
        result += format("%-20s %-18s %-8s %6llu %-20s %9s %9.3f %11s %7.1f\n", label.stage, label.route,
            active(index) ? "RUNNING" : (run.finished ? "Done" : "Idle"),
            static_cast<unsigned long long>(row.assignments), work.c_str(),
            last.c_str(), 1000. * seconds, average.c_str(),
            run.elapsed_seconds > 0. ? 100. * seconds / run.elapsed_seconds : 0.);
    }
    result += "\nTotal includes time in the active call. Last, average and work count cover finished calls.\n"
              "CPU and GPU assignments can overlap. Wall percentages can sum to more than 100%.\n"
              "Run timings use execution time. The replay speed controls the waterfall only.\n";
    return result;
}

constexpr char processing_benchmarks[] =
    "Archived stage measurements\n"
    "RTX PRO 6000 Blackwell Server Edition, 13 CPU workers. Times are ms per batch.\n\n"
    "Transform | 1024 complex samples per aperture, 352 output bins\n"
    "Apertures / condition              CPU FFT      GPU FFT FP32      GPU DFT FP16\n"
    " 4,096, isolated                     4.525           0.02042           0.04240\n"
    "32,768, isolated                    17.962           0.42153           0.34797\n"
    "32,768, concurrent GPU search       17.998           4.522             4.414\n"
    "CPU times include evidence upload. GPU input and evidence stay on device.\n\n"
    "Word search | 16 hypotheses, 2^24 candidates per hypothesis\n"
    "CPU direct        GPU direct        GPU FP16 matrix        GPU INT8 matrix\n"
    "    40.463             2.010                  3.280                  4.903\n\n"
    "These probes use synthetic geometry and separate CPU/GPU transfer conditions.\n"
    "See the prototype guide for source data and the scope of the comparison.\n";

class ProcessingWindow final : public Fl_Double_Window {
public:
    ProcessingWindow()
        : Fl_Double_Window(1050, 545, "Matrix receiver processing"), tabs_(16, 14, 1018, 472),
          assignments_(16, 42, 1018, 444, "Assignments"), live_(24, 50, 1002, 428),
          references_(16, 42, 1018, 444, "Reference timings"), archived_(24, 50, 1002, 428),
          close_(924, 502, 110, 27, "Close") {
        color(background);
        size_range(1050, 545, 1050, 545);
        tabs_.color(panel);
        tabs_.selection_color(panel);
        tabs_.labelcolor(title);
        for (auto* group : {&assignments_, &references_}) {
            group->color(panel);
            group->selection_color(border_color);
            group->labelcolor(muted);
        }
        configure_view(live_, live_buffer_);
        configure_view(archived_, archived_buffer_);
        archived_buffer_.text(processing_benchmarks);
        tabs_.add(references_);
        add(close_);
        tabs_.value(&assignments_);
        references_.hide();
        tabs_.end();
        close_.color(panel);
        close_.labelcolor(title);
        close_.callback([](Fl_Widget*, void* context) { static_cast<ProcessingWindow*>(context)->hide(); }, this);
        end();
        set_non_modal();
    }

    void refresh(const ProcessingSnapshot& run, bool failed, const datapump::gui::ResourceSample* live) {
        const auto updated = processing_text(run, failed, live);
        if (updated == contents_) return;
        contents_ = updated;
        live_buffer_.text(contents_.c_str());
    }

private:
    static void configure_view(Fl_Text_Display& view, Fl_Text_Buffer& buffer) {
        view.buffer(buffer);
        view.textfont(FL_COURIER);
        view.textsize(13);
        view.textcolor(title);
        view.color(panel);
    }

    Fl_Tabs tabs_;
    Fl_Group assignments_;
    Fl_Text_Buffer live_buffer_;
    Fl_Text_Display live_;
    Fl_Group references_;
    Fl_Text_Buffer archived_buffer_;
    Fl_Text_Display archived_;
    Fl_Button close_;
    std::string contents_;
};

class Mockup final : public Fl_Double_Window {
public:
    Mockup(int w, int h, int scenario, bool evidence, OperatingMode mode,
           TransmissionSource tx_source, SimulationProfile profile)
        : Fl_Double_Window(w, h, "Matrix FSK detector mockup"),
          heading_(24, 11, 304, 34, "Matrix FSK detector"),
          caption_(462, 16, w - 486, 24, "Seeded HF reference  |  6.25 Hz  |  FHSS off"),
          processing_(341, 13, 109, 27, "Processing..."),
          mode_(24, 65, 215, 27, "Operating mode"),
          cases_(253, 65, 205, 27, "RX fixture"),
          power_(253, 65, 130, 27, "TX power..."),
          power_results_(391, 65, 110, 27, "Power results"),
          tx_source_(472, 65, 225, 27, "TX waterfall source"),
          compute_(515, 65, 182, 27, "Blind FSK compute"),
          channel_(711, 65, 151, 27, "Channel profile"),
          edit_(874, 65, 62, 27, "Edit..."),
          planes_(24, 113, 166, 27, "Detector plane"),
          tracks_(203, 113, 174, 27, "Track"),
          phases_(390, 113, 136, 27, "Phase reference"),
          speed_(539, 113, 140, 27, "Replay speed"),
          play_(692, 113, 100, 27, "Pause"),
          follow_(804, 113, 92, 27, "Follow"),
          status_(24, 144, w - 48, 20),
          canvas_(24, 169, w - 48, h - 189),
          history_(0, 0, 1, 1) {
        color(background);
        size_range(960, 740);
        heading_.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        heading_.labelsize(27);
        heading_.labelfont(FL_HELVETICA_BOLD);
        heading_.labelcolor(title);
        caption_.align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
        caption_.labelcolor(muted);
        status_.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        status_.labelsize(12);
        status_.labelcolor(muted);
        for (auto* choice : {&mode_, &cases_, &tx_source_, &compute_, &channel_, &planes_, &tracks_, &phases_, &speed_}) {
            choice->align(FL_ALIGN_TOP_LEFT);
            choice->labelcolor(muted);
            choice->labelsize(12);
            choice->textsize(13);
            choice->textcolor(title);
            choice->color(panel);
            choice->selection_color(border_color);
            choice->callback(handle_control, this);
        }
        for (auto* button : {&processing_, &power_, &power_results_, &edit_, &play_, &follow_}) {
            button->color(panel);
            button->labelcolor(title);
            button->labelsize(13);
            button->callback(handle_control, this);
        }
        history_.type(FL_VERTICAL);
        history_.callback(handle_control, this);
        canvas_.callback(handle_control, this);
        mode_.add("Receive fixture");
        mode_.add("Transmit preview");
        mode_.add("Simulation (fastest)");
        mode_.add("Simulation (configured calendar)");
        for (std::size_t i = 0; i + 1 < case_labels.size(); ++i) cases_.add(case_labels[i]);
        tx_source_.add("Full amplitude output");
        tx_source_.add("Modeled receiver (real time)");
        for (const auto* label : compute_labels) compute_.add(label);
        for (auto* label : profile_labels) channel_.add(label);
        channel_.add("Custom", 0, nullptr, nullptr, FL_MENU_INACTIVE);
        planes_.add("Receiver detector");
        planes_.add("FFT bin power");
        planes_.add("Per-tone evidence");
        tracks_.add("Automatic");
        tracks_.add("Per-tone maximum");
        tracks_.add("Coherent maximum");
        phases_.add("Corrected");
        phases_.add("Raw projection");
        for (auto* label : speed_labels) speed_.add(label);
        mode_.tooltip("Simulation (fastest) acquires FSK timing from the noisy capture. The configured-calendar comparison uses a supplied schedule.");
        planes_.tooltip("Receiver detector shows the active detection route and its evidence. FFT and per-tone evidence are diagnostic planes.");
        tx_source_.tooltip("Full output monitors the emitted waveform with seeded reference noise. Both transmit views advance once at 1×.");
        compute_.tooltip("Default measures CPU and Vulkan assignment costs. CPU keeps scoring on the host. Vulkan GPU requires a compatible device for the blind FSK word search.");
        power_.tooltip("Set the calibrated radio and FSK power, optional Helper beacon, and cover power.");
        power_results_.tooltip("Available after replay. Inspect transmit power and the modeled radio PEP with Helper off.");
        processing_.tooltip("Inspect measured work assignments, live CPU and GPU utilization, and reference timings.");
        speed_.tooltip("3 s and 30 s fit the complete simulation, including decision receipts. Changing speed keeps the current source time.");
        history_.tooltip("Scroll source-time rows. Manual scrolling suspends automatic following.");
        mode_.value(static_cast<int>(mode));
        cases_.value(std::min(scenario, static_cast<int>(case_labels.size()) - 2));
        tx_source_.value(static_cast<int>(tx_source));
        compute_.value(static_cast<int>(BlindCompute::Automatic));
        channel_.value(static_cast<int>(profile));
        speed_.value(default_speed);
        load();
        if (evidence && operating_mode() == OperatingMode::Receive && snapshot_.has_energy) {
            planes_.value(static_cast<int>(DetectorPlane::Energy));
            update_controls(&planes_);
        }
        resizable(canvas_);
        end();
        Fl::add_timeout(tick_interval, tick, this);
    }

    ~Mockup() override {
        Fl::remove_timeout(tick, this);
        resource_monitor_.stop();
    }

    void resize(int x, int y, int w, int h) override {
        Fl_Double_Window::resize(x, y, w, h);
        layout_history();
    }

    bool loaded() const { return error_.empty(); }

    bool check_view() {
        const auto entry_decision = snapshot_.decision;
        const auto entry_score = snapshot_.coherent_score;
        bool ok = loaded() && canvas_.track() == TrackKind::CoherentWinner && phases_.active()
            && plane() == DetectorPlane::Joint;
        const auto blind_mode = mode_.text(static_cast<int>(OperatingMode::SimulateBlind));
        const auto configured_mode = mode_.text(static_cast<int>(OperatingMode::SimulateConfigured));
        ok &= blind_mode && std::string_view(blind_mode) == "Simulation (fastest)"
            && configured_mode && std::string_view(configured_mode) == "Simulation (configured calendar)";
        ok &= !compute_.visible() && compute_.value() == static_cast<int>(BlindCompute::Automatic);
        ProcessingTelemetry overlap;
        {
            ProcessingAssignment cpu(&overlap, ProcessingStage::WordSearch, 1024);
            ProcessingAssignment gpu(&overlap, ProcessingStage::WordSearchGpu, 2048);
            const auto running = processing_text(overlap.snapshot(), false, nullptr);
            const auto cpu_route = running.find("CPU energy gather");
            const auto gpu_route = running.find("Vulkan FP32 gather");
            ok &= cpu_route != std::string::npos && gpu_route != std::string::npos
                && std::string_view(running).substr(cpu_route, 30).find("RUNNING") != std::string_view::npos
                && std::string_view(running).substr(gpu_route, 30).find("RUNNING") != std::string_view::npos;
        }
        overlap.finish();
        ok &= !overlap.snapshot().any_active();
        planes_.value(static_cast<int>(DetectorPlane::Energy));
        planes_.do_callback();
        ok &= canvas_.track() == TrackKind::None && !phases_.active();
        tracks_.value(1);
        tracks_.do_callback();
        ok &= canvas_.track() == TrackKind::PerToneWinner && plane() == DetectorPlane::Energy;
        tracks_.value(2);
        tracks_.do_callback();
        ok &= canvas_.track() == TrackKind::CoherentWinner && plane() == DetectorPlane::Fft && phases_.active();
        phases_.value(1);
        phases_.do_callback();
        ok &= snapshot_.decision == entry_decision && snapshot_.coherent_score == entry_score;
        cases_.value(1);
        cases_.do_callback();
        ok &= canvas_.track() == TrackKind::PerToneWinner && plane() == DetectorPlane::Joint;
        size(960, 740);
        Fl::check();
        ok &= canvas_.w() == w() - 48;
        cases_.value(3);
        cases_.do_callback();
        ok &= loaded() && snapshot_.decision == Decision::Unscored && canvas_.track() == TrackKind::None
            && !phases_.active() && !planes_.active() && !tracks_.active();

        mode_.value(static_cast<int>(OperatingMode::Transmit));
        mode_.do_callback();
        if (!wait_for_trace()) return false;
        auto now = clock_seconds();
        ok &= trace_.source == TransmissionSource::FullOutput && timeline_->speed() == PlaybackSpeed::Normal
            && !speed_.visible() && !play_.visible() && tx_source_.active() && !power_.visible();
        timeline_->restart(now);
        sync(now + tone_duration_seconds * 1.5);
        ok &= canvas_.track() == TrackKind::TransmitTruth && !canvas_.score_available() && !phases_.active();
        planes_.value(static_cast<int>(DetectorPlane::Fft));
        planes_.do_callback();
        ok &= canvas_.track() == TrackKind::None && !canvas_.score_available();

        sync(now + trace_.blocks.front().score_ready_seconds + .1);
        ok &= canvas_.track() == TrackKind::PerToneWinner && canvas_.score_available();
        planes_.value(static_cast<int>(DetectorPlane::Joint));
        planes_.do_callback();
        ok &= canvas_.score_available() && phases_.active();

        now = clock_seconds();
        transmit_started_at_ = now - trace_.duration_seconds - 1.;
        timeline_->restart(*transmit_started_at_);
        sync(now);
        ok &= timeline_->state(now) == PlaybackState::Finished && history_.active();
        const double finished_at = timeline_->source_seconds(now);
        speed_.value(static_cast<int>(speeds.size()) - 1);
        speed_.do_callback();
        play_.do_callback();
        ok &= timeline_->speed() == PlaybackSpeed::Normal
            && timeline_->source_seconds(clock_seconds()) == finished_at;
        speed_.value(default_speed);

        tx_source_.value(static_cast<int>(TransmissionSource::ModeledReceiver));
        tx_source_.do_callback();
        if (!wait_for_trace()) return false;
        ok &= trace_.source == TransmissionSource::ModeledReceiver
            && timeline_->speed() == PlaybackSpeed::Normal && channel_.active()
            && !speed_.visible() && !play_.visible() && timeline_->source_seconds(clock_seconds()) >= finished_at;

        mode_.value(static_cast<int>(OperatingMode::SimulateConfigured));
        mode_.do_callback();
        if (!wait_for_trace()) return false;
        ok &= trace_.source == TransmissionSource::ModeledReceiver && !trace_.blind;
        now = clock_seconds();
        timeline_->restart(now);
        sync(now);
        ok &= timeline_->speed() == PlaybackSpeed::FitToThreeSeconds && speed_.active() && play_.visible();
        constexpr std::array<std::string_view, 5> expected_speeds{"0.20×", "1×", "5×", "3 s", "30 s"};
        ok &= speed_.size() == int(expected_speeds.size()) + 1;
        for (int i = 0; i < static_cast<int>(expected_speeds.size()); ++i)
            ok &= speed_.text(i) && expected_speeds[i] == speed_.text(i);
        while (playing_last_tick_ && clock_seconds() - now < 5.) Fl::wait(.02);
        const double ended = clock_seconds();
        std::printf("Native default replay elapsed %.2f s\n", ended - now);
        ok &= ended - now >= 3. && ended - now < 5.
            && timeline_->state(ended) == PlaybackState::Finished && history_.active()
            && timeline_->first_row(ended) > 0;
        history_.value(0);
        history_.do_callback();
        ok &= history_.value() == 0 && !timeline_->following() && canvas_.score_available();
        follow_.do_callback();
        ok &= history_.value() > 0 && timeline_->following() && canvas_.score_available();

        auto custom = settings_for(SimulationProfile::Moderate);
        custom.noise_variance_per_complex_sample *= 1.5;
        save_channel(custom);
        if (!wait_for_trace()) return false;
        ok &= channel_.value() == int(profile_labels.size())
            && trace_.settings.noise_variance_per_complex_sample == custom.noise_variance_per_complex_sample
            && power_.visible() && power_.active() && !trace_.radio_power && !power_results_.active();
        radio_power_ = RadioPowerSettings{};
        radio_power_->beacon = BeaconMode::WithFsk;
        radio_power_->cover_mode = CoverPowerMode::ObserverGoal;
        radio_power_->cover_value = 10.;
        channel_.value(static_cast<int>(SimulationProfile::DiffuseModerate));
        load();
        ok &= !power_.active() && !power_results_.active();
        if (!wait_for_trace()) return false;
        ok &= trace_.radio_power && trace_.radio_power->fsk_positions == 128
            && trace_.radio_power->plan.cover_mw == 1340. && !trace_.radio_power->cancellation
            && trace_.settings.diffuse_doppler_width_hz == .5 && !power_results_.active();
        now = clock_seconds();
        timeline_->set_speed(PlaybackSpeed::FitToThreeSeconds, now);
        timeline_->restart(now);
        sync(now + 3.1);
        ok &= power_results_.active() && trace_.radio_power->observers.emission.active_trials == 32;
        radio_power_.reset();
        load();
        if (!wait_for_trace()) return false;
        ok &= !trace_.radio_power && !power_results_.active();

        auto soft = settings_for(SimulationProfile::Flat);
        soft.label_copies = 4;
        soft.receiver_strategy = ReceiverStrategy::Soft;
        channel_.value(static_cast<int>(SimulationProfile::Flat));
        save_channel(soft);
        if (!wait_for_trace() || trace_.blocks.size() < 2) return false;
        const auto& first_copy = trace_.blocks[0];
        const auto& last_copy = trace_.blocks[1];
        ok &= trace_.settings.label_copies == 4
            && first_copy.detector.word_pending && first_copy.detector.decision == Decision::Unscored
            && last_copy.detector.soft_available && last_copy.detector.decision == Decision::SoftAccepted
            && last_copy.detector.soft_detector == SoftDetector::Flat && last_copy.detector.has_soft_spectrum
            && last_copy.detector.has_soft_phase && nonzero(last_copy.detector.soft_sum)
            && std::any_of(last_copy.detector.soft_phase.begin(), last_copy.detector.soft_phase.end(), nonzero)
            && last_copy.detector.winning_word == 173;
        canvas_.show_frame(trace_, 0, tone_count, first_copy.score_ready_seconds, false);
        ok &= canvas_.track() == TrackKind::None && !canvas_.phase_available();
        canvas_.show_frame(trace_, tone_count, 2 * tone_count,
                           std::nextafter(last_copy.score_ready_seconds, 0.), false);
        ok &= canvas_.track() == TrackKind::None && !canvas_.score_available();
        canvas_.show_frame(trace_, tone_count, 2 * tone_count, last_copy.score_ready_seconds, false);
        update_controls(nullptr);
        ok &= canvas_.track() == TrackKind::SoftWinner && canvas_.phase_available() && !phases_.active();
        tracks_.value(2);
        tracks_.do_callback();
        ok &= canvas_.track() == TrackKind::CoherentWinner && canvas_.phase_available() && phases_.active();

        auto arrival = settings_for(SimulationProfile::DiffuseModerate);
        arrival.label_copies = 32;
        arrival.block_energy_over_noise_db = 14.;
        arrival.arrival_offset_samples = 12.875;
        arrival.sample_clock_error_ppm = 15.;
        radio_power_ = RadioPowerSettings{};
        radio_power_->beacon = BeaconMode::Off;
        radio_power_->fsk_mw = 10.;
        radio_power_->full_output_mw = 10.;
        channel_.value(static_cast<int>(SimulationProfile::DiffuseModerate));
        save_channel(arrival);
        if (!wait_for_trace(45.) || trace_.blocks.size() < 16) return false;
        const auto& receipt = trace_.blocks[15];
        const auto& detector = receipt.detector;
        const double fraction = arrival.sample_clock_error_ppm * 1e-6;
        const double expected_midpoint = arrival.arrival_offset_samples
            + fraction / (1. + fraction) * .25 * arrival.label_copies * sample_count;
        const bool clock_ready = detector.winning_word == 173 && detector.soft_detector == SoftDetector::ClockArrivalCovariance
            && detector.has_soft_spectrum && detector.has_soft_phase && !nonzero(detector.soft_sum)
            && std::abs(detector.soft_clock_ppm - arrival.sample_clock_error_ppm) <= 2.
            && std::abs(.25 * detector.soft_clock_arrival_quarters - expected_midpoint) < 1.;
        ok &= clock_ready;
        std::printf("Native clock receipt word %d, clock %+.0f ppm, midpoint %+.2f samples, aperture %+d samples: %s\n",
                    detector.winning_word, detector.soft_clock_ppm, .25 * detector.soft_clock_arrival_quarters,
                    detector.soft_timing_samples, clock_ready ? "PASS" : "FAIL");
        canvas_.show_frame(trace_, 15 * tone_count, 16 * tone_count, receipt.score_ready_seconds, false);
        update_controls(nullptr);
        ok &= canvas_.track() == TrackKind::SoftWinner && canvas_.phase_available() && !phases_.active();

        ok &= blind_radio_power_.beacon == BeaconMode::Off;
        ok &= check_blind_view(BeaconMode::Off);
        ok &= check_blind_view(BeaconMode::WithFsk);
        ok &= check_blind_view(BeaconMode::BeaconOnly);
        return ok;
    }

private:
    static constexpr double tick_interval = 1. / 30.;
    struct TraceJob {
        Trace trace;
        std::string error;
        std::atomic<bool> done{};
        std::shared_ptr<ProcessingTelemetry> processing;
        std::jthread thread;
    };

    Fl_Box heading_, caption_;
    Fl_Button processing_;
    Fl_Choice mode_, cases_;
    Fl_Button power_, power_results_;
    Fl_Choice tx_source_, compute_, channel_;
    Fl_Button edit_;
    Fl_Choice planes_, tracks_, phases_, speed_;
    Fl_Button play_, follow_;
    Fl_Box status_;
    DetectorView canvas_;
    Fl_Scrollbar history_;
    Snapshot snapshot_;
    Trace trace_;
    std::optional<PlaybackTimeline> timeline_;
    std::optional<double> transmit_started_at_;
    std::unique_ptr<TraceJob> job_;
    std::shared_ptr<ProcessingTelemetry> processing_run_;
    datapump::gui::ResourceMonitor resource_monitor_;
    std::unique_ptr<ProcessingWindow> processing_window_;
    double last_processing_refresh_{};
    std::string error_;
    std::optional<SimulationSettings> custom_channel_;
    SimulationProfile custom_base_{SimulationProfile::Moderate};
    std::optional<RadioPowerSettings> radio_power_;
    RadioPowerSettings blind_radio_power_;
    bool power_results_ready_{};

    OperatingMode operating_mode() const { return static_cast<OperatingMode>(mode_.value()); }
    DetectorPlane plane() const { return static_cast<DetectorPlane>(planes_.value()); }

    bool is_custom() const { return channel_.value() == int(profile_labels.size()); }

    SimulationProfile selected_profile() const {
        return is_custom() ? custom_base_ : static_cast<SimulationProfile>(channel_.value());
    }

    SimulationSettings selected_channel() const {
        return is_custom() && custom_channel_ ? *custom_channel_ : settings_for(selected_profile());
    }

    void save_channel(const SimulationSettings& settings) {
        custom_base_ = selected_profile();
        custom_channel_ = settings;
        channel_.mode(int(profile_labels.size()), 0);
        channel_.value(int(profile_labels.size()));
        load();
    }

    static void enable(Fl_Widget& widget, bool available) {
        if (available) widget.activate();
        else widget.deactivate();
    }

    static void tick(void* context) {
        auto& app = *static_cast<Mockup*>(context);
        const double now = clock_seconds();
        if (app.job_) app.finish_trace(now);
        else if (app.timeline_ && app.playing_last_tick_) app.sync(now);
        app.refresh_processing(now);
        Fl::repeat_timeout(tick_interval, tick, context);
    }

    bool playing_last_tick_{};

    void refresh_processing(double now, bool force = false) {
        if (!processing_window_ || !processing_window_->shown() || !processing_run_) return;
        if (!force && now - last_processing_refresh_ < .25) return;
        last_processing_refresh_ = now;
        const auto history = resource_monitor_.history();
        const auto* live = history && !history->samples.empty() ? &history->samples.back() : nullptr;
        processing_window_->refresh(processing_run_->snapshot(), !error_.empty(), live);
    }

    void show_processing() {
        if (!processing_window_) {
            processing_window_ = std::make_unique<ProcessingWindow>();
            processing_window_->position(x() + 28, y() + 50);
        }
        resource_monitor_.start();
        processing_window_->show();
        refresh_processing(clock_seconds(), true);
    }

    static void handle_control(Fl_Widget* widget, void* context) {
        auto& app = *static_cast<Mockup*>(context);
        if (widget == &app.processing_) {
            app.show_processing();
            return;
        }
        if (widget == &app.edit_) {
            const bool full = app.operating_mode() == OperatingMode::Transmit
                && app.tx_source_.value() == static_cast<int>(TransmissionSource::FullOutput);
            const bool blind = app.operating_mode() == OperatingMode::SimulateBlind;
            if (const auto settings = edit_channel(app, app.selected_channel(), full, blind))
                app.save_channel(*settings);
            return;
        }
        if (widget == &app.mode_ || widget == &app.cases_ || widget == &app.tx_source_
            || widget == &app.compute_ || widget == &app.channel_) {
            app.load(widget == &app.mode_);
            return;
        }
        if (widget == &app.power_) {
            const bool blind = app.operating_mode() == OperatingMode::SimulateBlind;
            const auto initial = blind ? app.blind_radio_power_ : app.radio_power_.value_or(RadioPowerSettings{});
            if (auto settings = edit_radio_power(app, initial)) {
                if (blind) app.blind_radio_power_ = *settings;
                else app.radio_power_ = *settings;
                app.load();
            }
            return;
        }
        if (widget == &app.power_results_) {
            if (!app.power_results_.active()) return;
            const auto& drive = app.trace_.radio_drive;
            if (app.trace_.radio_power)
                show_radio_report(app, radio_report_text(*app.trace_.radio_power, *app.trace_.settings.radio_power,
                                                         drive ? &*drive : nullptr), true);
            else if (drive)
                show_radio_report(app, radio_drive_text(*drive), false);
            return;
        }
        if (app.timeline_) {
            const double now = clock_seconds();
            auto& timeline = *app.timeline_;
            if ((widget == &app.speed_ || widget == &app.play_) && !is_simulation(app.operating_mode()))
                return;
            if (widget == &app.speed_) timeline.set_speed(speeds[app.speed_.value()], now);
            else if (widget == &app.follow_) timeline.follow(now);
            else if (widget == &app.history_) timeline.scroll_to_first_row(app.history_.value(), now);
            else if (widget == &app.play_) {
                switch (timeline.state(now)) {
                case PlaybackState::Playing: timeline.pause(now); break;
                case PlaybackState::Paused: timeline.play(now); break;
                case PlaybackState::Finished: timeline.restart(now); break;
                }
            } else {
                app.update_controls(widget);
                return;
            }
            app.sync(now);
        } else app.update_controls(widget);
    }

    void load(bool new_mode = false) {
        if (job_) return;
        const auto mode = operating_mode();
        if (new_mode || mode != OperatingMode::Transmit) transmit_started_at_.reset();
        error_.clear();
        timeline_.reset();
        playing_last_tick_ = false;
        power_results_ready_ = false;
        snapshot_ = {};
        canvas_.show_snapshot(snapshot_);
        history_.hide();
        planes_.value(static_cast<int>(DetectorPlane::Joint));
        tracks_.value(0);
        phases_.value(0);
        processing_run_ = std::make_shared<ProcessingTelemetry>();

        if (mode == OperatingMode::Receive) {
            if (!capture(scenarios[cases_.value()], snapshot_, &error_, processing_run_.get()) && error_.empty())
                error_ = "No native snapshot was returned.";
            processing_run_->finish();
            canvas_.show_snapshot(snapshot_);
            std::string source = snapshot_.has_input
                ? format("Observed fixture  |  Generated IQ seed 0x%llx  |  Ordinal %llu",
                         static_cast<unsigned long long>(snapshot_.source_seed),
                         static_cast<unsigned long long>(snapshot_.public_ordinal))
                : "Missing input fixture";
            if (snapshot_.source_block_energy_db > 0)
                source += format("  |  Block E/N0 %.0f dB", snapshot_.source_block_energy_db);
            status_.copy_label(error_.empty() ? source.c_str() : error_.c_str());
            cases_.copy_tooltip(std::string(threshold_provenance).c_str());
        } else {
            const auto source = mode == OperatingMode::Transmit
                ? static_cast<TransmissionSource>(tx_source_.value()) : TransmissionSource::ModeledReceiver;
            const auto profile = selected_profile();
            auto settings = selected_channel();
            const bool blind = mode == OperatingMode::SimulateBlind;
            if (blind) {
                settings.radio_power = blind_radio_power_;
                settings.receiver_strategy = ReceiverStrategy::Automatic;
                settings.label_copies = 2;
                settings.blind_compute = static_cast<BlindCompute>(compute_.value());
            } else if (mode == OperatingMode::SimulateConfigured) settings.radio_power = radio_power_;
            status_.label(blind ? "Computing blind FSK simulation at full speed"
                : is_simulation(mode) ? "Computing configured-calendar simulation at full speed"
                                      : "Preparing transmit monitoring");
            if (blind) channel_.tooltip("Select the simulated channel. FSK estimates its timing from the capture. An optional Helper supplies frequency and phase evidence.");
            job_ = std::make_unique<TraceJob>();
            auto* job = job_.get();
            job->processing = processing_run_;
            job->thread = std::jthread([job, source, profile, settings, blind] {
                try {
                    const bool success = blind
                        ? simulate_blind_fsk(profile, settings, job->trace, &job->error, job->processing.get())
                        : simulate(source, profile, settings, job->trace, &job->error, nullptr, job->processing.get());
                    if (!success && job->error.empty())
                        job->error = "The native simulation returned no trace.";
                } catch (const std::exception& e) {
                    job->error = e.what();
                }
                job->processing->finish();
                job->done.store(true, std::memory_order_release);
            });
        }
        refresh_processing(clock_seconds(), true);
        update_controls(nullptr);
    }

    void finish_trace(double now) {
        if (!job_->done.load(std::memory_order_acquire)) return;
        trace_ = std::move(job_->trace);
        error_ = std::move(job_->error);
        job_.reset();
        if (!error_.empty() || trace_.blocks.empty()) {
            if (error_.empty()) error_ = "The native simulation returned no trace.";
            status_.copy_label(error_.c_str());
            update_controls(nullptr);
            return;
        }
        const bool tx = operating_mode() == OperatingMode::Transmit;
        timeline_.emplace(trace_.duration_seconds, trace_.blocks.size() * tone_count, tone_count,
                          tone_duration_seconds, trace_.row_origin_seconds);
        timeline_->set_speed(tx ? PlaybackSpeed::Normal : speeds[speed_.value()], now);
        if (tx && !transmit_started_at_) transmit_started_at_ = now;
        timeline_->restart(tx ? *transmit_started_at_ : now);
        history_.show();
        if (trace_.blind) {
            sync(now);
            return;
        }
        const auto& s = trace_.settings;
        std::string context = trace_.source == TransmissionSource::FullOutput
            ? format("Transmit peak %.3f  |  Direct receiver reference floor %.1f dBFS/bin",
                     trace_.tx_peak, trace_.noise_floor_bin_dbfs)
            : s.diffuse_doppler_width_hz > 0.
            ? format("Diffuse  |  %.2g Hz full Doppler width  |  %.2g ms excess delay  |  RF %+.4g Hz  |  E/N0 %.0f dB  |  Floor %.1f dBFS/bin",
                     s.diffuse_doppler_width_hz, s.delayed_path_seconds * 1000., s.oscillator_offset_hz,
                     s.block_energy_over_noise_db, trace_.noise_floor_bin_dbfs)
            : format("Model  |  RF %+.4g Hz / %+.4g Hz/s  |  Clock %+.1f ms / %+.0f ppm  |  Echo %.1f ms / %.2f Hz separation  |  E/N0 %.0f dB  |  Floor %.1f dBFS/bin",
                     s.oscillator_offset_hz, s.oscillator_drift_hz_per_second, s.arrival_offset_samples * 1000. / sample_rate_hz,
                     s.sample_clock_error_ppm, s.delayed_path_seconds * 1000., s.doppler_separation_hz,
                     s.block_energy_over_noise_db, trace_.noise_floor_bin_dbfs);
        if (s.label_copies > 2)
            context = format("%u label copies  |  %.2f s per word  |  ", s.label_copies,
                             s.label_copies * tone_count / 2. * tone_duration_seconds) + context;
        if (trace_.radio_power) context += format("  |  FSK grid %d bins", trace_.radio_power->fsk_positions);
        status_.copy_label(context.c_str());
        channel_.copy_tooltip(context.c_str());
        sync(now);
    }

    void layout_history() {
        const Rect rect = canvas_.history_rect();
        history_.resize(rect.x, rect.y, rect.w, rect.h);
    }

    void update_blind_status(double source_seconds, PlaybackState state) {
        const auto& report = *trace_.blind;
        const bool finished = state == PlaybackState::Finished;
        const bool timing_ready = report.data_onset_seconds && source_seconds >= report.data_acquisition_seconds;
        std::string status = timing_ready
            ? format("FSK timing acquired at %.2f s  |  Estimated FSK onset %.3f s",
                     report.data_acquisition_seconds, *report.data_onset_seconds)
            : finished ? "Capture ended  |  No FSK timing lock" : "Searching for FSK timing";
        if (timing_ready && report.first_ordinal) {
            const bool word_ready = std::any_of(trace_.blocks.begin(), trace_.blocks.end(), [&](const auto& block) {
                return block.score_ready_seconds <= source_seconds && word_accepted(block.detector.decision);
            });
            if (word_ready) status += format("  |  First ordinal %llu",
                static_cast<unsigned long long>(*report.first_ordinal));
        }
        if (report.helper_detected && source_seconds >= report.acquisition_seconds)
            status += format("  |  Helper RF offset %+.3f Hz", report.carrier_hz);
        else if (finished)
            status += "  |  No Helper lock";
        if (finished && report.clipped_samples != 0)
            status += format("  |  %zu clipped samples", report.clipped_samples);
        if (status != status_.label()) status_.copy_label(status.c_str());
    }

    void sync(double now) {
        if (!timeline_) return;
        auto& timeline = *timeline_;
        const double source_seconds = timeline.source_seconds(now);
        const bool aligned_rows_known = blind_grid_ready(trace_, source_seconds);
        const auto first = aligned_rows_known ? timeline.first_row(now) : 0;
        const auto reached = aligned_rows_known ? timeline.reached_rows(now) : 0;
        const bool tx = operating_mode() == OperatingMode::Transmit;
        canvas_.show_frame(trace_, first, reached, source_seconds, tx);
        layout_history();
        history_.value(static_cast<int>(first), static_cast<int>(tone_count), 0,
                       static_cast<int>(std::max(tone_count, reached)));
        enable(history_, aligned_rows_known && timeline.maximum_first_row(now) != 0);
        enable(follow_, !timeline.following());
        const auto state = timeline.state(now);
        playing_last_tick_ = state == PlaybackState::Playing;
        if (state == PlaybackState::Finished && (trace_.radio_power || trace_.radio_drive)) power_results_ready_ = true;
        if (trace_.blind) update_blind_status(source_seconds, state);
        if (!tx) play_.label(playing_last_tick_ ? "Pause" : (state == PlaybackState::Finished ? "Replay" : "Play"));
        update_controls(nullptr);
    }

    void update_controls(const Fl_Widget* changed) {
        const auto mode = operating_mode();
        const bool rx = mode == OperatingMode::Receive;
        const bool tx = mode == OperatingMode::Transmit;
        const bool blind = mode == OperatingMode::SimulateBlind;
        const bool replay = is_simulation(mode);
        const bool ready = !job_;
        enable(mode_, ready);
        enable(cases_, ready && rx);
        enable(power_, ready && replay);
        enable(power_results_, ready && replay && power_results_ready_);
        enable(tx_source_, ready && tx);
        enable(compute_, ready && blind);
        if (blind) compute_.show();
        else compute_.hide();
        enable(channel_, ready && !rx);
        enable(edit_, ready && !rx);
        enable(speed_, ready && replay && timeline_.has_value());
        enable(play_, replay && timeline_.has_value());
        if (replay) {
            cases_.hide();
            tx_source_.hide();
            power_.show();
            if (mode == OperatingMode::SimulateConfigured || blind_radio_power_.beacon == BeaconMode::Off)
                power_results_.show();
            else
                power_results_.hide();
            speed_.show();
            play_.show();
        } else {
            cases_.show();
            tx_source_.show();
            power_.hide();
            power_results_.hide();
            speed_.hide();
            play_.hide();
        }
        if (rx) follow_.hide();
        else follow_.show();
        if (!timeline_) follow_.deactivate();

        const bool available = timeline_.has_value() || (rx && snapshot_.has_spectrum);
        enable(planes_, available);
        enable(tracks_, available);
        if (plane() == DetectorPlane::Energy && tracks_.value() == 2) {
            if (changed == &planes_) tracks_.value(0);
            else planes_.value(static_cast<int>(DetectorPlane::Fft));
        }
        if (timeline_ && trace_.source == TransmissionSource::FullOutput
            && plane() == DetectorPlane::Energy && tracks_.value() == 0) tracks_.value(1);
        canvas_.show_options(plane(), tracks_.value(), phases_.value() == 1);
        enable(phases_, available && canvas_.phase_reference_available());
    }

    bool wait_for_trace(double timeout = 5.) {
        const double end_time = clock_seconds() + timeout;
        while (job_ && clock_seconds() < end_time) Fl::wait(.01);
        return !job_ && timeline_.has_value() && loaded();
    }

    bool check_blind_view(BeaconMode beacon) {
        const bool helper = beacon != BeaconMode::Off;
        const bool has_fsk = beacon != BeaconMode::BeaconOnly;
        const char* fixture = has_fsk ? (helper ? "Helper on" : "Helper off with noise cover") : "beacon only";
        channel_.value(static_cast<int>(SimulationProfile::Flat));
        blind_radio_power_.beacon = beacon;
        blind_radio_power_.cover_mode = helper ? CoverPowerMode::Off : CoverPowerMode::Absolute;
        blind_radio_power_.cover_value = helper ? 0. : .5;
        compute_.value(static_cast<int>(BlindCompute::Cpu));
        mode_.value(static_cast<int>(OperatingMode::SimulateBlind));
        const auto previous_processing = processing_run_;
        mode_.do_callback();
        bool processing_ok = job_ && processing_.active() && processing_run_ != previous_processing
            && compute_.visible() && !compute_.active();
        if (!helper) {
            processing_.do_callback();
            processing_ok &= processing_window_ && processing_window_->shown();
        }
        if (!wait_for_trace(30.) || !trace_.blind) {
            std::fprintf(stderr, "Native blind FSK UI (%s) did not load: %s\n", fixture,
                         error_.empty() ? "replay trace unavailable" : error_.c_str());
            return false;
        }
        const auto& blind = *trace_.blind;
        bool ok = blind.helper_detected == helper
            && blind.data_onset_seconds.has_value() == has_fsk
            && blind.first_ordinal.has_value() == has_fsk
            && timeline_->speed() == PlaybackSpeed::FitToThreeSeconds
            && speed_.active() && play_.visible() && power_.active() && !tx_source_.visible()
            && compute_.active() && trace_.settings.blind_compute == BlindCompute::Cpu
            && bool(trace_.radio_drive) == !helper && !power_results_.active()
            && bool(power_results_.visible()) == !helper;
        constexpr double replay_epoch = 100.;
        const auto recorded = processing_run_->snapshot();
        timeline_->restart(replay_epoch);
        timeline_->set_speed(PlaybackSpeed::Normal, replay_epoch);
        sync(replay_epoch);
        const auto at_normal_speed = processing_run_->snapshot();
        const auto& transforms = recorded.rows[static_cast<std::size_t>(ProcessingStage::Transform)];
        const auto& search = recorded.rows[static_cast<std::size_t>(ProcessingStage::WordSearch)];
        processing_ok &= recorded.finished && !recorded.any_active() && recorded.elapsed_seconds > 0.
            && transforms.assignments > 0 && transforms.work_units > transforms.assignments
            && search.assignments > 0 && search.work_units > transforms.work_units
            && !recorded.rows[static_cast<std::size_t>(ProcessingStage::WordSearchGpu)].assignments
            && recorded.elapsed_seconds == at_normal_speed.elapsed_seconds
            && search.total_seconds == at_normal_speed.rows[static_cast<std::size_t>(ProcessingStage::WordSearch)].total_seconds;
        ok &= processing_ok;
        if (!helper) {
            refresh_processing(clock_seconds(), true);
            if (processing_window_) processing_window_->hide();
            std::printf("Native Processing monitor, %llu FFT apertures and %llu word scores: %s\n",
                static_cast<unsigned long long>(transforms.work_units), static_cast<unsigned long long>(search.work_units),
                processing_ok ? "PASS" : "FAIL");
        }
        ok &= std::string_view(status_.label()) == "Searching for FSK timing"
            && !canvas_.score_available() && !history_.active();
        const auto completed = std::any_of(trace_.blocks.begin(), trace_.blocks.end(), [](const auto& block) {
            return block.completed_message;
        });
        if (!has_fsk) {
            sync(replay_epoch + trace_.duration_seconds + .001);
            ok &= !completed && canvas_.score_available() && canvas_.track() == TrackKind::None
                && std::string_view(status_.label()).starts_with("Capture ended  |  No FSK timing lock")
                && std::string_view(status_.label()).find("Helper RF offset") != std::string_view::npos;
            std::printf("Native blind FSK UI (%s), raw preview and timeout: %s\n",
                        fixture, ok ? "PASS" : "FAIL");
            return ok;
        }
        const auto first_word = std::find_if(trace_.blocks.begin(), trace_.blocks.end(), [](const auto& block) {
            return word_accepted(block.detector.decision);
        });
        if (first_word == trace_.blocks.end()) {
            std::printf("Native blind FSK UI (%s) first word: FAIL\n", fixture);
            return false;
        }
        ok &= trace_.row_origin_seconds > 0. && completed;
        sync(replay_epoch + first_word->score_ready_seconds - .001);
        ok &= std::string_view(status_.label()).find("First ordinal") == std::string_view::npos;
        sync(replay_epoch + first_word->score_ready_seconds + .001);
        ok &= std::string_view(status_.label()).starts_with("FSK timing acquired")
            && std::string_view(status_.label()).find("First ordinal") != std::string_view::npos;
        sync(replay_epoch + trace_.duration_seconds + .001);
        ok &= timeline_->state(replay_epoch + trace_.duration_seconds + .001) == PlaybackState::Finished
            && std::string_view(status_.label()).find(helper ? "Helper RF offset" : "No Helper lock")
                != std::string_view::npos && bool(power_results_.active()) == !helper;
        if (trace_.radio_drive) {
            const auto& drive = *trace_.radio_drive;
            const auto report = radio_drive_text(drive);
            ok &= drive.power.fsk_mw == 1. && drive.power.cover_mw == .5 && drive.peak_oversampling == 8
                && drive.required_pep_mw >= drive.sampled_peak_mw
                && report.find("Required radio PEP (modeled)") != std::string::npos
                && report.find("set peak drive amplitude") != std::string::npos;
            std::printf("Native blind transmit power estimate\n%s", report.c_str());
        }
        std::printf("Native blind FSK UI (%s), acquisition at %.2f s, onset %.3f s: %s\n",
                    fixture, blind.data_acquisition_seconds, blind.data_onset_seconds.value_or(0.),
                    ok ? "PASS" : "FAIL");
        return ok;
    }
};

bool check_capture() {
    bool passed = true;
    constexpr std::array expected{
        Decision::CoherentAccepted, Decision::PerToneAccepted, Decision::ScoredAbsent,
        Decision::Unscored, Decision::TransmitExpectation
    };
    for (std::size_t i = 0; i < scenarios.size(); ++i) {
        const auto& want = expected[i];
        Snapshot data;
        std::string error;
        const bool ok = capture(scenarios[i], data, &error);
        const bool valid = want != Decision::Unscored;
        bool this_pass = ok && data.decision == want && data.has_spectrum == valid && data.has_input == valid;
        if (valid) {
            this_pass &= data.has_energy && data.has_coherent && data.window_width_tones >= 2
                && data.window_width_tones <= tone_count && data.has_energy_spectrum && data.has_coherent_spectrum;
            this_pass &= (data.energy_aperture_width_bins == 1 && data.energy_evidence == data.energy_evidence_1bin)
                || (data.energy_aperture_width_bins == 5 && data.energy_evidence == data.energy_evidence_5bin);
            const auto window_width = data.window_width_tones;
            auto tree = data.coherent_corrected;
            for (std::size_t width = 2; width <= window_width && width <= tone_count; width *= 2)
                for (std::size_t row = 0; row < tone_count; row += width) {
                    tree[row].i += tree[row + width / 2].i;
                    tree[row].q += tree[row + width / 2].q;
                }
            if (window_width >= 2 && window_width <= tone_count)
                for (std::size_t row = 0; row < tone_count; ++row) {
                    const auto sum = tree[row / window_width * window_width];
                    this_pass &= data.coherent_window_sum[row].i == sum.i && data.coherent_window_sum[row].q == sum.q;
                }
        } else
            this_pass &= !data.has_energy && !data.has_coherent && data.display_track == TrackKind::None;
        if (want == Decision::ScoredAbsent) this_pass &= data.display_track == TrackKind::None;
        if (want == Decision::TransmitExpectation) {
            this_pass &= data.has_tx && data.display_track == TrackKind::TransmitTruth && data.loopback_word == 173;
            for (std::size_t row = 0; row < tone_count; ++row) {
                const auto begin = data.nominal_spectrum_db.begin() + row * position_count;
                const auto peak = std::max_element(begin, begin + position_count);
                this_pass &= peak - begin == data.tx_position[row];
            }
        }
        std::printf("%s: %s, %s, per-tone %.5f/%.5f, coherent %.5f/%.5f, word %d %s\n",
                    case_ids[i].data(), this_pass ? "PASS" : "FAIL", decision_label(data.decision).c_str(),
                    data.per_tone_score, data.cutoff_per_tone, data.coherent_score, data.cutoff_coherent,
                    data.winning_word, error.c_str());
        passed &= this_pass;
    }
    return passed;
}

bool check_simulation() {
    const bool correct_sampling = check_analytic_sampling();
    std::printf("Fractional arrival and clock sampling at center and band edges: %s\n",
                correct_sampling ? "PASS" : "FAIL");
    Trace full, low_floor, flat, moderate, stressed, long_tail;
    std::string error;
    constexpr double block_seconds = tone_count * tone_duration_seconds;
    auto tail_settings = settings_for(SimulationProfile::Flat);
    auto low_settings = tail_settings;
    low_settings.noise_variance_per_complex_sample = minimum_simulation_noise_variance;
    tail_settings.delayed_path_seconds = block_seconds;
    tail_settings.arrival_offset_samples = sample_count;
    tail_settings.sample_clock_error_ppm = 10'000.;
    if (!simulate(TransmissionSource::FullOutput, SimulationProfile::Stressed, full, &error)
        || !simulate(TransmissionSource::FullOutput, SimulationProfile::Flat, low_settings, low_floor, &error)
        || !simulate(TransmissionSource::ModeledReceiver, SimulationProfile::Flat, flat, &error)
        || !simulate(TransmissionSource::ModeledReceiver, SimulationProfile::Moderate, moderate, &error)
        || !simulate(TransmissionSource::ModeledReceiver, SimulationProfile::Stressed, stressed, &error)
        || !simulate(TransmissionSource::ModeledReceiver, SimulationProfile::Flat, tail_settings, long_tail, &error)) {
        std::fprintf(stderr, "Native simulation failed: %s\n", error.c_str());
        return false;
    }
    bool passed = correct_sampling && full.source == TransmissionSource::FullOutput
        && full.settings.oscillator_offset_hz == 0. && full.settings.oscillator_drift_hz_per_second == 0.
        && full.settings.arrival_offset_samples == 0. && full.settings.sample_clock_error_ppm == 0.
        && full.settings.delayed_path_seconds == 0. && full.settings.doppler_separation_hz == 0.
        && moderate.settings.oscillator_drift_hz_per_second != 0.
        && moderate.settings.sample_clock_error_ppm != 0.
        && moderate.settings.doppler_separation_hz > 0.
        && moderate.noise_floor_bin_dbfs != stressed.noise_floor_bin_dbfs
        && full.blocks.size() == 4 && low_floor.blocks.size() == 4 && flat.blocks.size() == 4 && moderate.blocks.size() == 5
        && stressed.blocks.size() == 4 && long_tail.blocks.size() == 7;
    for (const auto* trace : {&full, &low_floor, &flat, &moderate, &stressed, &long_tail}) {
        const bool full_output = trace->source == TransmissionSource::FullOutput;
        bool ok = trace->blocks.size() >= 4 && trace->blocks.size() <= 7
            && std::abs(trace->tx_peak - 1.) < 1e-6
            && trace->compute_seconds > 0.
            && std::abs(trace->noise_floor_bin_dbfs
                - 10. * std::log10(trace->settings.noise_variance_per_complex_sample / fft_size)) < 1e-9;
        double previous_receipt = 0.;
        bool open_message = false;
        int absences = 0;
        for (std::size_t k = 0; k < trace->blocks.size(); ++k) {
            const auto& block = trace->blocks[k];
            const auto& data = block.detector;
            ok &= block.row_start_seconds == k * block_seconds
                && block.score_ready_seconds >= std::max(previous_receipt, (k + 1) * block_seconds)
                        + data.search_seconds - 1e-9
                && block.score_ready_seconds <= trace->duration_seconds;
            previous_receipt = block.score_ready_seconds;
            ok &= block.transmitted == (k < 2)
                && data.has_tx == (full_output && block.transmitted);
            const auto decision = data.has_tx ? data.loopback_decision : data.decision;
            const int word = data.has_tx ? data.loopback_word : data.winning_word;
            const bool accepted = decision == Decision::PerToneAccepted || decision == Decision::CoherentAccepted
                || decision == Decision::SoftAccepted;
            bool finished = false;
            if (accepted) {
                open_message = true;
                absences = 0;
            } else if (decision == Decision::ScoredAbsent && open_message) {
                ++absences;
                finished = absences == 2;
                if (finished) open_message = false;
            } else absences = 0;
            ok &= block.completed_message == finished;
            if (trace == &full || trace == &flat) {
                ok &= block.transmitted ? accepted && word == 173 : decision == Decision::ScoredAbsent;
                ok &= block.completed_message == (k == 3);
            }
            if (full_output) {
                const auto& power = block.tx_monitor_power_above_noise_db;
                double noise_power = 0.;
                std::size_t noise_bins = 0;
                std::size_t below_floor = 0;
                std::size_t above_floor = 0;
                for (std::size_t row = 0; row < tone_count; ++row) {
                    const auto begin = power.begin() + row * position_count;
                    const auto end = begin + position_count;
                    const auto tone = block.transmitted ? std::max_element(begin, end) : end;
                    if (block.transmitted) {
                        ok &= tone - begin == data.tx_position[row];
                        ok &= std::abs(*tone + trace->noise_floor_bin_dbfs) < .75;
                    }
                    for (auto bin = begin; bin != end; ++bin) {
                        if (bin == tone) continue;
                        ok &= std::isfinite(*bin);
                        noise_power += std::pow(10., *bin / 10.);
                        below_floor += *bin < -3.f;
                        above_floor += *bin > 3.f;
                        ++noise_bins;
                    }
                }
                const double mean_noise = noise_power / noise_bins;
                ok &= mean_noise > .9 && mean_noise < 1.1
                    && below_floor > noise_bins / 5 && above_floor > noise_bins / 20;
                std::printf("TX monitor %s block %zu mean noise %.3f relative to reference\n",
                            block.transmitted ? "active" : "quiet", k + 1, mean_noise);
            }
        }
        std::printf("%s channel %d: %s (%zu blocks, %.2f s source, floor %.2f dBFS/bin)\n",
                    full_output ? "Full output" : (trace == &long_tail ? "Custom long tail" : "Modeled"),
                    static_cast<int>(trace->profile), ok ? "PASS" : "FAIL", trace->blocks.size(),
                    trace->duration_seconds, trace->noise_floor_bin_dbfs);
        passed &= ok;
    }
    if (!flat.blocks.empty() && !moderate.blocks.empty() && !stressed.blocks.empty()) {
        passed &= flat.blocks[0].receiver_power_above_noise_db != moderate.blocks[0].receiver_power_above_noise_db
            && moderate.blocks[0].receiver_power_above_noise_db != stressed.blocks[0].receiver_power_above_noise_db;
    }
    auto extended_settings = settings_for(SimulationProfile::Flat);
    extended_settings.label_copies = 8;
    Trace extended;
    std::string extended_error;
    if (!simulate(TransmissionSource::FullOutput, SimulationProfile::Flat,
                  extended_settings, extended, &extended_error) || extended.blocks.size() != 12) {
        std::fprintf(stderr, "Extended TX monitor failed: %s\n", extended_error.c_str());
        return false;
    }
    for (std::size_t k = 0; k < extended.blocks.size(); ++k) {
        const auto& row = extended.blocks[k];
        passed &= row.transmitted == (k < 4) && row.detector.has_tx == row.transmitted
            && row.detector.word_pending == ((k + 1) % 4 != 0)
            && row.completed_message == (k == 11);
        if (!row.detector.word_pending)
            std::printf("Extended TX monitor block %zu, accepted %d, score %.2f, closure %d\n",
                        k + 1, row.detector.loopback_word, row.detector.soft_score, row.completed_message);
    }
    passed &= extended.blocks[3].detector.loopback_word == 173
        && extended.blocks[3].detector.loopback_decision == Decision::SoftAccepted;
    return passed;
}

bool check_noise_cover() {
    std::vector<IqSample> tone(4096);
    for (std::size_t i = 0; i < tone.size(); ++i)
        tone[i] = std::polar(1.f, static_cast<float>(std::numbers::pi * double(i % 16) / 8.));
    CoverKey key{}, different_key{};
    different_key[0] = 1;
    CoverWaveforms a, repeat, other, off;
    std::string error;
    bool passed = make_noise_cover(tone, .5, a, &error, &key)
        && make_noise_cover(tone, .5, repeat, &error, &key)
        && make_noise_cover(tone, .5, other, &error, &different_key)
        && make_noise_cover(tone, 0., off, &error);
    if (!passed) {
        std::fprintf(stderr, "Noise-cover fixture failed: %s\n", error.c_str());
        return false;
    }
    const float tone_gain = static_cast<float>(std::sqrt(a.tone_mean_power / a.reference_mean_power));
    passed &= a.combined == repeat.combined && a.cover != other.cover && a.reference == off.combined
        && off.cover_mean_power == 0. && a.combined.front() == IqSample{} && a.combined.back() == IqSample{};
    for (std::size_t i = 0; i < tone.size(); ++i)
        passed &= std::abs(a.combined[i] - a.cover[i] - tone_gain * a.reference[i]) < 1e-5;

    Trace trace;
    auto settings = settings_for(SimulationProfile::Moderate);
    settings.cover_fraction = 1.;
    passed &= !simulate(TransmissionSource::ModeledReceiver, SimulationProfile::Moderate, settings, trace, &error);
    for (const double fraction : {.25, .5, .75}) {
        const auto profile = fraction == .5 ? SimulationProfile::Moderate : SimulationProfile::Flat;
        settings = settings_for(profile);
        if (fraction == .75) settings.block_energy_over_noise_db = 20.;
        settings.cover_fraction = fraction;
        error.clear();
        if (!simulate(TransmissionSource::ModeledReceiver, profile, settings, trace, &error) || !trace.noise_cover) {
            std::fprintf(stderr, "Noise-cover simulation failed: %s\n", error.c_str());
            return false;
        }
        const auto& report = *trace.noise_cover;
        const auto& obs = report.observers;
        const auto outcomes = [](const CoverRecovery& r) { return r.correct + r.absent + r.wrong; };
        const double component_share = report.cover_power / (report.tone_power + report.cover_power);
        const bool ok = std::abs(report.reference_power - report.combined_power) < 1e-6
            && std::abs(component_share - fraction) < 1e-6 && std::isfinite(report.peak_to_mean_db)
            && obs.reference_spectrum.pass_2800_26 && obs.covered_spectrum.pass_2800_26
            && obs.calibration_streams == 127 && obs.quiet_holdout_streams == 128
            && obs.configured.trials == 32 && obs.configured.block_e_over_n0_db == settings.block_energy_over_noise_db
            && obs.strong.trials == 32 && obs.strong.block_e_over_n0_db == 62.
            && obs.strong.energy_cover_hits == 32 && obs.strong.tone_cover_hits == 32
            && obs.strong.tone_prominence_cover_db < obs.strong.tone_prominence_reference_db
            && outcomes(report.reference) == 2 && outcomes(report.received) == 2
            && outcomes(report.exact_subtraction) == 2 && outcomes(report.phase_error) == 2
            && trace.blocks.size() >= 4 && !trace.blocks.back().transmitted
            && !trace.blocks[trace.blocks.size() - 2].transmitted
            && trace.blocks.back().detector.decision == Decision::ScoredAbsent
            && trace.blocks[trace.blocks.size() - 2].detector.decision == Decision::ScoredAbsent;
        std::printf("Cover fixture %d%%: %s (%.2f s native compute)\n%s\n", static_cast<int>(100. * fraction),
            ok ? "PASS" : "FAIL", trace.compute_seconds, cover_report_text(report, fraction).c_str());
        passed &= ok;
    }
    return passed;
}

bool check_radio_drive() {
    using detail::PowerUnit;
    double milliwatts{};
    const bool units = detail::parse_power_mw("0.025", PowerUnit::Watt, false, milliwatts) && milliwatts == 25.
        && detail::parse_power_mw("-60", PowerUnit::Dbm, true, milliwatts) && milliwatts == 1e-6
        && detail::parse_power_mw("-inf", PowerUnit::Dbm, true, milliwatts) && milliwatts == 0.
        && !detail::parse_power_mw("-inf", PowerUnit::Dbm, false, milliwatts)
        && !detail::parse_power_mw("3100", PowerUnit::Dbm, true, milliwatts);

    RadioPowerSettings radio{.full_output_mw = .9, .fsk_mw = .49,
                             .cover_mode = CoverPowerMode::Absolute, .cover_value = .09};
    RadioPowerPlan plan;
    if (!resolve_radio_power(radio, plan)) return false;
    std::array<IqSample, 64> mixed;
    for (std::size_t i = 0; i < mixed.size(); ++i) {
        const double phase = std::numbers::pi * static_cast<double>(i) / 4.;
        mixed[i] = static_cast<IqSample>(std::polar(.7, phase + std::numbers::pi / 4.) + std::polar(.3, -phase));
    }
    const auto intersample = estimate_radio_drive(mixed, plan, RadioPeakModel::ShapedBurst);
    const bool reconstructed = intersample && intersample->peak_oversampling == 8
        && intersample->sampled_peak_mw < radio.full_output_mw && intersample->reference_peak_amplitude() > 1.
        && std::abs(intersample->mean_mw - .58) < 1e-6 && std::abs(intersample->required_pep_mw - 1.) < 1e-6
        && radio_drive_text(*intersample).find("Requested powers exceed") != std::string::npos;

    radio.full_output_mw = 100.;
    radio.fsk_mw = 25.;
    radio.cover_value = 6.;
    if (!resolve_radio_power(radio, plan)) return false;
    std::vector<IqSample> tones(2 * sample_count, {1.f, 0.f});
    CoverSession session;
    CoverKey key{42};
    CoverNonce nonce{7};
    CoverWaveforms waveform;
    if (!new_cover_session(session, key, nonce) || !make_calibrated_noise_cover(tones, plan.fsk_mw, plan.cover_mw,
                                                                                waveform, nullptr, &session))
        return false;
    const auto drive = estimate_radio_drive(waveform.combined, plan, RadioPeakModel::ShapedBurst);
    bool calibrated = false;
    if (drive) {
        const double gain_squared = drive->unit_peak_gain() * drive->unit_peak_gain();
        const double restored_fsk = waveform.tone_mean_power * gain_squared * drive->required_pep_mw;
        const double restored_cover = waveform.cover_mean_power * gain_squared * drive->required_pep_mw;
        calibrated = std::abs(restored_fsk - 25.) < 1e-5 && std::abs(restored_cover - 6.) < 1e-5
            && drive->required_pep_mw >= drive->sampled_peak_mw && drive->peak_oversampling == 8;
        std::printf("Helper-off calibrated power fixture (%s)\n%s", calibrated ? "PASS" : "FAIL",
                    radio_drive_text(*drive).c_str());
    }
    BlindScenario shaped_fsk;
    shaped_fsk.channel = settings_for(SimulationProfile::Flat);
    shaped_fsk.radio = RadioPowerSettings{};
    shaped_fsk.emission = BlindEmission::DataWithoutHelper;
    shaped_fsk.onset_samples = 2 * sample_rate_hz;
    shaped_fsk.words = {173, 173};
    BlindCapture capture;
    if (!render_blind_capture(shaped_fsk, capture) || !capture.radio_drive) return false;
    const auto& shaped_drive = *capture.radio_drive;
    const bool verified_shaping = shaped_drive.peak_oversampling == 8 && shaped_drive.power.cover_mw == 0.
        && std::abs(shaped_drive.mean_mw - 1.) < 1e-6
        && std::abs(shaped_drive.sampled_peak_mw - 1.74915) < 1e-4
        && std::abs(shaped_drive.required_pep_mw - 2.27163) < 1e-4;
    std::printf("Shaped 1 mW FSK with cover off (%s)\n%s", verified_shaping ? "PASS" : "FAIL",
                radio_drive_text(shaped_drive).c_str());
    return units && reconstructed && calibrated && verified_shaping;
}

bool check_radio_power() {
    RadioPowerPlan plan;
    RadioPowerSettings radio;
    radio.cover_mode = CoverPowerMode::Absolute;
    radio.cover_value = 1e-6;
    bool ok = check_radio_drive() && resolve_radio_power(radio, plan) && plan.cover_mw == 1e-6 && plan.fsk_mw == 1.;
    radio.cover_mode = CoverPowerMode::RelativeToFsk;
    for (const auto ratio : {.25, .5, .75}) {
        radio.cover_value = ratio;
        ok &= resolve_radio_power(radio, plan) && plan.cover_mw == ratio && plan.fsk_mw == 1.;
    }
    radio.cover_mode = CoverPowerMode::ObserverGoal;
    radio.cover_value = 10.;
    ok &= resolve_radio_power(radio, plan) && plan.cover_mw == 3760.;
    radio.beacon = BeaconMode::WithFsk;
    const double auxiliary_cap_mw = std::pow(10., .6);
    ok &= resolve_radio_power(radio, plan) && plan.cover_mw == 1340. && !plan.average_over_reference()
        && std::abs(plan.auxiliary_straight_mw - auxiliary_cap_mw) < 1e-12;
    radio.auxiliary_cap_db = 0.;
    ok &= resolve_radio_power(radio, plan) && plan.auxiliary_straight_mw == 1.;
    radio.auxiliary_cap_db = 6.01;
    ok &= !resolve_radio_power(radio, plan);
    radio.auxiliary_cap_db = 6.;
    radio.beacon = BeaconMode::BeaconOnly;
    ok &= resolve_radio_power(radio, plan) && plan.fsk_mw == 0. && plan.fsk_reference_mw == 1.
        && plan.cover_mw == 1340.;
    std::vector<IqSample> over_reference(2 * sample_count);
    over_reference[fft_size] = {static_cast<float>(std::sqrt(2. * plan.full_output_mw)), 0.f};
    HelperBeacon beacon;
    ok &= make_helper_beacon(over_reference, plan, beacon) && !beacon.pilot_admitted
        && beacon.high_pilot_mw == 0. && beacon.low_pilot_mw == 0.
        && std::abs(beacon.auxiliary_peak_mw - auxiliary_cap_mw) < 1e-6;
    radio.fsk_stray_limit_db = -50.;
    const auto tight_layout = radio_layout(radio);
    ok &= tight_layout.helper_placement_ok && tight_layout.sampled_stray_db <= -50.
        && tight_layout.cover_band.flat_upper_hz - tight_layout.cover_band.flat_lower_hz == 64 * frequency_step_hz;
    radio.fsk_stray_limit_db = -300.;
    ok &= !radio_layout(radio).helper_placement_ok;
    radio.fsk_stray_limit_db = -30.;

    // Compare the extreme-ratio unmasked link with the previous +10 dB cover
    // target, plus representative beacon-only and idle occupancy states.
    struct Fixture { BeaconMode mode; CoverPowerMode cover; SimulationProfile profile; };
    constexpr auto flat = SimulationProfile::Flat;
    for (const auto& [mode, cover_mode, profile] : {Fixture{BeaconMode::Off, CoverPowerMode::Off, flat},
            Fixture{BeaconMode::Off, CoverPowerMode::Absolute, flat},
            Fixture{BeaconMode::WithFsk, CoverPowerMode::Off, flat},
            Fixture{BeaconMode::WithFsk, CoverPowerMode::Off, SimulationProfile::Moderate},
            Fixture{BeaconMode::WithFsk, CoverPowerMode::ObserverGoal, flat},
            Fixture{BeaconMode::BeaconOnly, CoverPowerMode::Off, flat},
            Fixture{BeaconMode::BeaconOnly, CoverPowerMode::ObserverGoal, flat},
            Fixture{BeaconMode::WithIdleFsk, CoverPowerMode::Off, flat}}) {
        auto settings = settings_for(profile);
        radio.beacon = mode;
        radio.cover_mode = cover_mode;
        radio.cover_value = mode == BeaconMode::Off ? 1e-6 : 10.;
        radio.full_output_mw = 100000.;
        settings.radio_power = radio;
        Trace trace;
        std::string error;
        if (!simulate(TransmissionSource::ModeledReceiver, profile, settings, trace, &error)
            || !trace.radio_power) {
            std::fprintf(stderr, "Radio power simulation failed: %s\n", error.c_str());
            return false;
        }
        const auto& result = *trace.radio_power;
        const bool helper = mode != BeaconMode::Off;
        const auto outcomes = [](const CoverRecovery& r) { return r.correct + r.absent + r.wrong; };
        bool passes = result.fsk_positions == (helper ? 128 : 352)
            && result.first_fsk_hz == (helper ? 1475. : 450.)
            && result.plan.pilot_reference_mw == (helper ? radio.full_output_mw : 0.)
            && result.plan.fsk_mw == (mode == BeaconMode::BeaconOnly ? 0. : 1.)
            && !result.plan.average_over_reference() && result.helper_placement_ok
            && result.peak_mw >= result.mean_mw && result.peak_mw <= radio.full_output_mw * (1. + 1e-6)
            && result.observers.emission.active_trials == 32 && result.observers.emission.null_trials == 128
            && result.observers.fsk_activity.active_trials == 32 && result.observers.fsk_activity.null_trials == 128
            && outcomes(result.received) == 2 && outcomes(result.energy_only) == 2 && outcomes(result.coherent_only) == 2
            && outcomes(result.no_cover) == 2 && !result.cancellation
            && outcomes(result.exact_subtraction) == 0 && outcomes(result.phase_error) == 0
            && outcomes(result.wideband_input) == (helper ? 2u : 0u)
            && trace.blocks.size() == (helper ? 5u : 4u)
            && trace.blocks.back().detector.decision == Decision::ScoredAbsent
            && bool(trace.radio_drive) == !helper;
        if (helper) {
            passes &= result.pilot_admitted && result.peak_mw > .99 * radio.full_output_mw
                && result.pilot_peak_mw > 0. && result.pilot_peak_mw <= radio.full_output_mw
                && (cover_mode != CoverPowerMode::Off || result.high_pilot_mw + result.low_pilot_mw > .49 * radio.full_output_mw)
                && std::abs(result.low_pilot_mw / result.high_pilot_mw - datapump::helper::low_pilot_relative_power) < 1e-6
                && result.auxiliary_mean_mw <= result.auxiliary_peak_mw
                && result.auxiliary_peak_mw <= auxiliary_cap_mw * (1. + 1e-6)
                && result.emitted_stray_db <= radio.fsk_stray_limit_db && result.legacy_aux_stray_db > result.emitted_stray_db;
        }
        if (mode == BeaconMode::WithFsk && cover_mode == CoverPowerMode::Off)
            passes &= result.received.correct == 2 && result.no_cover.correct == 2;
        if (mode == BeaconMode::Off && trace.radio_drive) {
            const auto& drive = *trace.radio_drive;
            passes &= drive.power.fsk_mw == result.plan.fsk_mw && drive.power.cover_mw == result.plan.cover_mw
                && drive.required_pep_mw >= drive.sampled_peak_mw;
            if (cover_mode == CoverPowerMode::Off)
                passes &= std::abs(drive.required_pep_mw - 1.) < 1e-6 && drive.peak_oversampling == 1
                    && result.received.correct == 2 && result.observers.emitted_spectrum.pass_2800_26;
        }
        if (!radio_sends_data(mode)) {
            passes &= result.received.correct == 0;
            if (cover_mode == CoverPowerMode::Off)
                passes &= result.received.absent == 2 && result.received.wrong == 0;
        }
        if (radio.cover_mode == CoverPowerMode::ObserverGoal)
            passes &= result.matched_cover_db && std::abs(*result.matched_cover_db - 10.) < 2.5;
        std::printf("Radio mode %d: %s (%.2f s)\n%s\n", static_cast<int>(mode), passes ? "PASS" : "FAIL",
            trace.compute_seconds, radio_report_text(result, radio,
                trace.radio_drive ? &*trace.radio_drive : nullptr).c_str());
        ok &= passes;
    }
    return ok;
}

bool check_keyed_cover(bool confirmation = false) {
    constexpr auto flat = SimulationProfile::Flat;
    constexpr auto moderate = SimulationProfile::Moderate;
    constexpr auto stressed = SimulationProfile::Stressed;
    constexpr std::array<std::uint64_t, 4> development_seeds{
        0xc5ea336722c4181dULL, 0x9bf04d21ac3eea53ULL, 0x17c79cb82e5d0957ULL, 0x45879df19b9289efULL};
    // These draws are separate from the fixtures used to choose the tracking and fit widths.
    constexpr std::array<std::uint64_t, 2> confirmation_seeds{0xd85b73f0bf08c0a9ULL, 0x7288b81437dca9c5ULL};
    const std::span<const std::uint64_t> seeds = confirmation
        ? std::span<const std::uint64_t>(confirmation_seeds) : std::span<const std::uint64_t>(development_seeds);
    const auto run = [](SimulationProfile profile, BeaconMode beacon, const CoverRecoveryFixture& fixture, Trace& trace,
                        double stray_limit_db = -30.) {
        auto settings = settings_for(profile);
        RadioPowerSettings radio;
        radio.beacon = beacon;
        radio.cover_mode = CoverPowerMode::ObserverGoal;
        radio.cover_value = 10.;
        radio.fsk_stray_limit_db = stray_limit_db;
        settings.radio_power = radio;
        std::string error;
        auto sparse_comparison = fixture;
        sparse_comparison.estimate_cover = true;
        if (!simulate(TransmissionSource::ModeledReceiver, profile, settings, trace, &error, &sparse_comparison)
            || !trace.radio_power || !trace.radio_power->cancellation) {
            std::fprintf(stderr, "Keyed cover fixture failed: %s\n", error.c_str());
            return false;
        }
        return true;
    };
    const auto same_outcome = [](const CoverRecovery& a, const CoverRecovery& b) {
        return a.correct == b.correct && a.absent == b.absent && a.wrong == b.wrong;
    };
    const auto same_detection = [](const RadioObserverContrast& a, const RadioObserverContrast& b) {
        return a.energy_null_hits == b.energy_null_hits && a.tone_null_hits == b.tone_null_hits
            && a.energy_active_hits == b.energy_active_hits && a.tone_active_hits == b.tone_active_hits
            && a.null_trials == b.null_trials && a.active_trials == b.active_trials;
    };
    bool ok = true;
    RadioObservers same_transmitter;
    for (const auto profile : {flat, moderate, stressed}) {
        unsigned raw_correct = 0, fit_correct = 0, exact_correct = 0, fit_wrong = 0;
        unsigned energy_hits = 0, tone_hits = 0, exposure_count = 0, emission_energy = 0, emission_tone = 0;
        unsigned null_energy_hits = 0, null_tone_hits = 0, null_count = 0;
        for (std::size_t draw = 0; draw < seeds.size(); ++draw) {
            const auto seed = seeds[draw];
            Trace trace;
            if (!run(profile, BeaconMode::WithFsk, CoverRecoveryFixture{seed}, trace)) return false;
            const auto& report = *trace.radio_power;
            const auto& activity = report.observers.fsk_activity;
            if (profile == flat && seed == seeds.front()) same_transmitter = report.observers;
            raw_correct += report.uncancelled.correct;
            fit_correct += report.received.correct;
            fit_wrong += report.received.wrong;
            exact_correct += report.exact_subtraction.correct;
            energy_hits += activity.energy_active_hits;
            tone_hits += activity.tone_active_hits;
            emission_energy += report.observers.emission.energy_active_hits;
            emission_tone += report.observers.emission.tone_active_hits;
            exposure_count += activity.active_trials;
            null_energy_hits += activity.energy_null_hits;
            null_tone_hits += activity.tone_null_hits;
            null_count += activity.null_trials;
            ok &= report.plan.cover_mw == 1340. && report.fsk_positions == 128
                && report.measured_cancellation_db.has_value()
                && trace.blocks.front().score_ready_seconds >=
                    double(sample_count + cover_cancellation_lookahead_samples) / sample_rate_hz + report.cancellation_seconds
                && trace.blocks.back().detector.decision == Decision::ScoredAbsent;
            std::printf("Profile %d, fixture %zu: raw %u/2, estimated %u/2, exact %u/2, residual reduction %.1f dB, %u fit windows, %.3f s fit\n",
                static_cast<int>(profile), draw, report.uncancelled.correct, report.received.correct,
                report.exact_subtraction.correct, report.measured_cancellation_db.value_or(0.),
                report.cancellation->fitted_windows, report.cancellation_seconds);
            if (profile == stressed) {
                for (std::size_t slot = 0; slot < report.fixture_slots.size(); ++slot) {
                    const auto& comparison = report.fixture_slots[slot];
                    const auto& data = trace.blocks[slot].detector;
                    std::printf("  Slot %zu exact %s, selected word %d, margin fit/exact energy %+.2f/%+.2f "
                                "coherent %+.2f/%+.2f, residual at scheduled bins %+.1f dB vs exact observation\n",
                        slot, comparison.exact_recovered ? "correct" : "miss", data.winning_word,
                        data.per_tone_score - data.cutoff_per_tone, comparison.exact_energy_score - data.cutoff_per_tone,
                        data.coherent_score - data.cutoff_coherent, comparison.exact_coherent_score - data.cutoff_coherent,
                        comparison.bin_residual_db);
                }
            }
        }
        const auto minimum_recovery = profile == flat ? 7u : (profile == moderate ? 6u : 3u);
        if (!confirmation) ok &= fit_correct >= minimum_recovery && fit_correct > raw_correct && fit_wrong == 0;
        const auto words = 2 * seeds.size();
        std::printf("Profile %d aggregate: raw %u/%zu, estimated %u/%zu (%u wrong), exact %u/%zu; "
                    "activity hits energy %u/%u, tone %u/%u; null hits energy %u/%u, tone %u/%u; "
                    "emission hits energy %u/%u, tone %u/%u\n",
            static_cast<int>(profile), raw_correct, words, fit_correct, words, fit_wrong, exact_correct, words,
            energy_hits, exposure_count, tone_hits, exposure_count, null_energy_hits, null_count, null_tone_hits, null_count,
            emission_energy, exposure_count, emission_tone, exposure_count);
    }
    if (confirmation) return ok;
    for (const auto fault : {CoverFixtureFault::WrongKey, CoverFixtureFault::WrongNonce, CoverFixtureFault::WrongCalendar}) {
        Trace trace;
        if (!run(flat, BeaconMode::WithFsk, CoverRecoveryFixture{seeds.front(), fault}, trace)) return false;
        const auto& report = *trace.radio_power;
        const auto& activity = report.observers.fsk_activity;
        ok &= report.cancellation->fitted_windows == 0 && same_outcome(report.received, report.uncancelled)
            && same_detection(activity, same_transmitter.fsk_activity)
            && same_detection(report.observers.emission, same_transmitter.emission)
            && report.observers.emitted_spectrum.occupied_99_hz == same_transmitter.emitted_spectrum.occupied_99_hz
            && report.observers.emitted_spectrum.peak_oob_db == same_transmitter.emitted_spectrum.peak_oob_db;
        std::printf("Cover fault %d: %u accepted windows, %u recovered words, observer activity %u/%u energy and %u/%u tone\n",
            static_cast<int>(fault), report.cancellation->fitted_windows, report.received.correct, activity.energy_active_hits,
            activity.active_trials, activity.tone_active_hits, activity.active_trials);
    }
    for (const auto profile : {flat, moderate}) {
        Trace trace;
        if (!run(profile, BeaconMode::BeaconOnly, CoverRecoveryFixture{seeds.back()}, trace)) return false;
        const auto& report = *trace.radio_power;
        ok &= report.cancellation->fitted_windows > 0 && report.received.absent == 2 && report.received.wrong == 0;
        std::printf("Cover-only DATA null, profile %d: %u absent, %u false words\n",
            static_cast<int>(profile), report.received.absent, report.received.wrong);
    }
    for (const auto fault : {CoverFixtureFault::None, CoverFixtureFault::WrongKey}) {
        Trace trace;
        if (!run(flat, BeaconMode::WithFsk, CoverRecoveryFixture{seeds.back(), fault}, trace, -50.)) return false;
        const auto& report = *trace.radio_power;
        ok &= report.fsk_positions == 64 && report.plan.cover_mw == 700.;
        if (fault == CoverFixtureFault::None)
            ok &= report.cancellation->fitted_windows > 0 && report.received.correct == 2;
        else
            ok &= report.cancellation->fitted_windows == 0 && same_outcome(report.received, report.uncancelled);
        std::printf("64-position fixture, fault %d: %u accepted windows, %u/2 words\n",
            static_cast<int>(fault), report.cancellation->fitted_windows, report.received.correct);
    }
    return ok;
}

bool parse_size(std::string_view value, int& width, int& height) {
    const auto separator = value.find('x');
    if (separator == std::string_view::npos) return false;
    const char* split = value.data() + separator;
    const char* end = value.data() + value.size();
    const auto w = std::from_chars(value.data(), split, width);
    const auto h = std::from_chars(split + 1, end, height);
    return w.ec == std::errc{} && w.ptr == split && h.ec == std::errc{} && h.ptr == end
        && width >= 960 && width <= 4096 && height >= 740 && height <= 2160;
}
} // namespace

int main(int argc, char** argv) {
    const BlindWordRuntime gpu_runtime;
    bool evidence = false;
    int scenario = 0, width = 1280, height = 850;
    OperatingMode mode = OperatingMode::Receive;
    auto tx_source = TransmissionSource::FullOutput;
    auto profile = SimulationProfile::DiffuseModerate;
    bool profile_selected = false;
    if (argc == 2 && std::string_view(argv[1]) == "--check") return check_capture() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-simulation") return check_simulation() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-blind-fsk") return check_blind_fsk() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-blind-fsk") return measure_blind_fsk() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-word-search") return check_word_search(false);
    if (argc == 2 && std::string_view(argv[1]) == "--require-word-search-gpu") return check_word_search(true);
    if (argc == 2 && std::string_view(argv[1]) == "--measure-word-search-bandwidth")
        return measure_word_search_bandwidth();
    if (argc == 3 && std::string_view(argv[1]) == "--measure-word-search-bandwidth") {
        const std::string_view mode(argv[2]);
        if (mode == "resident" || mode == "reload") return measure_word_search_bandwidth(mode == "resident");
    }
    if (argc == 2 && std::string_view(argv[1]) == "--require-word-search-reception-gpu")
        return check_word_search_reception();
    if (argc == 2 && std::string_view(argv[1]) == "--check-cover") return check_noise_cover() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-radio-power") return check_radio_power() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-keyed-cover") return check_keyed_cover() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--confirm-keyed-cover") return check_keyed_cover(true) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--sweep-diffuse-cover") return run_diffuse_cover_sweep(false) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-diffuse-cover") return run_diffuse_cover_sweep(true) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--confirm-diffuse-cover") return run_diffuse_cover_confirmation() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-soft-cover") return check_soft_cover(true) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-soft-cover") return check_soft_cover(false) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--confirm-soft-cover") return confirm_soft_cover() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-high-cover") return measure_high_cover() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--confirm-high-cover") return confirm_high_cover() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--confirm-disturbed-high-cover") return confirm_high_cover(true) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-unassisted-link") return check_unassisted_link(true) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-unassisted-link") return check_unassisted_link(false) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-long-unassisted") return measure_long_unassisted_link() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-quiet-unassisted") return measure_quiet_unassisted_link() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-unassisted-sync") return measure_unassisted_sync_link() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-unassisted-arrival") return check_unassisted_arrival() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-unassisted-arrival") return measure_unassisted_arrival_link() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--calibrate-unassisted-arrival") return calibrate_unassisted_arrival() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-unassisted-clock") return check_unassisted_clock() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-unassisted-clock") return measure_unassisted_clock_link() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--screen-unassisted-clock") return screen_unassisted_clock() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-long-fsk-link") return check_long_fsk_link() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-long-fsk-link") return measure_long_fsk_link() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--confirm-long-fsk-link") return confirm_long_fsk_link() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-long-fsk-day") return measure_long_fsk_day() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-long-fsk-profiles") return measure_long_fsk_profiles() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--measure-long-fsk-slow-profile") return measure_long_fsk_slow_profile() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--qualify-long-fsk-cutoff") return qualify_long_fsk_cutoff() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--check-long-capture") return check_long_capture() ? 0 : 1;
    if (argc >= 2 && std::string_view(argv[1]) == "--receive-long-fsk") {
        const std::vector<std::string_view> arguments(argv + 2, argv + argc);
        return receive_long_fsk(arguments);
    }
    if (argc == 2 && std::string_view(argv[1]) == "--calibrate-wide-unassisted-clock") return calibrate_wide_unassisted_clock() ? 0 : 1;
    if (argc == 3 && (std::string_view(argv[1]) == "--qualify-unassisted-arrival" ||
                     std::string_view(argv[1]) == "--qualify-wide-unassisted-clock")) {
        const std::string_view token(argv[2]);
        double cutoff{};
        const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), cutoff);
        if (error == std::errc{} && end == token.data() + token.size() && std::isfinite(cutoff) && cutoff >= 1.) {
            const bool wide = std::string_view(argv[1]) == "--qualify-wide-unassisted-clock";
            return (wide ? qualify_wide_unassisted_clock(cutoff) : qualify_unassisted_arrival(cutoff)) ? 0 : 1;
        }
        std::fprintf(stderr, "Supply the frozen multiplier from the corresponding calibration command.\n");
        return 2;
    }
    const bool check_ui = argc == 2 && std::string_view(argv[1]) == "--check-ui";
    for (int i = check_ui ? argc : 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--evidence") evidence = true;
        else if (arg == "--simulate" || arg == "--simulate-blind") mode = OperatingMode::SimulateBlind;
        else if (arg == "--simulate-configured") mode = OperatingMode::SimulateConfigured;
        else if (arg == "--tx-modeled") {
            mode = OperatingMode::Transmit;
            tx_source = TransmissionSource::ModeledReceiver;
        }
        else if (arg == "--profile" && i + 1 < argc) {
            constexpr std::array<std::string_view, 5> ids{"flat", "moderate", "stressed", "diffuse-moderate", "diffuse-disturbed"};
            const auto id = std::find(ids.begin(), ids.end(), std::string_view(argv[++i]));
            if (id == ids.end()) {
                std::fprintf(stderr, "Use flat, moderate, stressed, diffuse-moderate, or diffuse-disturbed.\n");
                return 2;
            }
            profile = static_cast<SimulationProfile>(id - ids.begin());
            profile_selected = true;
        }
        else if (arg == "--scenario" && i + 1 < argc) {
            const auto id = std::find(case_ids.begin(), case_ids.end(), std::string_view(argv[++i]));
            if (id == case_ids.end()) {
                std::fprintf(stderr, "Unknown replay fixture.\n");
                return 2;
            }
            scenario = static_cast<int>(id - case_ids.begin());
            if (scenarios[scenario] == Scenario::TxLoopback) mode = OperatingMode::Transmit;
        } else if (arg == "--size" && i + 1 < argc && parse_size(argv[++i], width, height)) {
            continue;
        } else {
            const bool help = arg == "--help";
            std::fprintf(help ? stdout : stderr,
                         "Usage: %s [--help | --check | --check-simulation | --check-cover | --check-radio-power | --check-keyed-cover | --confirm-keyed-cover | --sweep-diffuse-cover | --check-diffuse-cover | --confirm-diffuse-cover | --check-ui | --scenario weak|phase-reset|quiet|missing|tx | --tx-modeled | --simulate | --simulate-blind | --simulate-configured] "
                         "[--profile flat|moderate|stressed|diffuse-moderate|diffuse-disturbed] [--size WIDTHxHEIGHT] [--evidence] "
                         "[--check-blind-fsk | --measure-blind-fsk] "
                         "[--check-word-search | --require-word-search-gpu | --require-word-search-reception-gpu"
                         " | --measure-word-search-bandwidth [resident|reload]] "
                         "[--check-soft-cover | --measure-soft-cover | --confirm-soft-cover | --measure-high-cover"
                         " | --confirm-high-cover | --confirm-disturbed-high-cover]"
                         " [--check-unassisted-link | --measure-unassisted-link | --measure-long-unassisted"
                         " | --measure-quiet-unassisted | --measure-unassisted-sync | --check-unassisted-arrival"
                         " | --measure-unassisted-arrival | --check-unassisted-clock | --measure-unassisted-clock"
                         " | --calibrate-unassisted-arrival | --qualify-unassisted-arrival MULTIPLIER"
                         " | --screen-unassisted-clock | --calibrate-wide-unassisted-clock"
                         " | --qualify-wide-unassisted-clock MULTIPLIER]"
                         " [--check-long-fsk-link | --measure-long-fsk-link | --confirm-long-fsk-link | --measure-long-fsk-day"
                         " | --measure-long-fsk-profiles | --measure-long-fsk-slow-profile | --qualify-long-fsk-cutoff"
                         " | --check-long-capture | --receive-long-fsk PATH OPTIONS]\n"
                         "  --simulate              Simulation (fastest) with blind FSK acquisition.\n"
                         "  --simulate-blind        Alias for --simulate.\n"
                         "  --simulate-configured   Configured-calendar comparison.\n",
                         argv[0]);
            return help ? 0 : 2;
        }
    }
    if (!profile_selected && mode == OperatingMode::Transmit) profile = SimulationProfile::Moderate;
    Fl::scheme("gtk+");
    Mockup window(width, height, scenario, evidence, mode, tx_source, profile);
    if (!window.loaded()) return 1;
    window.show();
    if (check_ui) {
        const bool ok = window.check_view();
        std::printf("Native RX, TX, configured and blind replay, transmit power and history controls: %s\n",
                    ok ? "PASS" : "FAIL");
        return ok ? 0 : 1;
    }
    return Fl::run();
}
