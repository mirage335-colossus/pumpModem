#include "replay.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <string_view>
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
    case Decision::ScoredAbsent: return "Scored absence";
    case Decision::Unscored: return "Unscored";
    }
    return {};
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
        snapshot_ = &snapshot;
        selected_tone_ = 23;
        evidence_ = raw_phase_ = false;
        track_choice_ = 0;
        redraw();
    }

    void show_options(bool evidence, int track_choice, bool raw_phase) {
        evidence_ = evidence;
        track_choice_ = track_choice;
        raw_phase_ = raw_phase;
        redraw();
    }

    TrackKind track() const {
        if (track_choice_ == 1 && snapshot_->per_tone_available) return TrackKind::PerToneWinner;
        if (track_choice_ == 2 && snapshot_->coherent_available) return TrackKind::CoherentWinner;
        if (snapshot_->has_tx) return TrackKind::TransmitTruth;
        if (evidence_ && snapshot_->display_track != TrackKind::PerToneWinner) return TrackKind::None;
        return snapshot_->display_track;
    }

private:
    static constexpr std::size_t tone_values = tone_count;
    const Snapshot* snapshot_{};
    std::vector<Rgb> pixels_;
    std::size_t selected_tone_ = 23;
    bool evidence_{};
    bool raw_phase_{};
    int track_choice_{};
    Rect heat_{};

    void draw() override {
        if (!snapshot_) return;
        constexpr int scope_h = 138;
        constexpr int gap = 16;
        constexpr int side_w = 328;
        const Rect scope{x(), y(), w(), scope_h};
        const Rect detector{x(), y() + scope_h + gap, w() - gap - side_w, h() - scope_h - gap};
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
        if (!snapshot_ || !snapshot_->has_spectrum) return Fl_Widget::handle(event);
        if (event == FL_PUSH && Fl::event_inside(heat_.x, heat_.y, heat_.w, heat_.h)) {
            take_focus();
            selected_tone_ = std::min(tone_values - 1,
                std::size_t((Fl::event_y() - heat_.y) * tone_values / heat_.h));
            redraw();
            return 1;
        }
        if (event == FL_KEYDOWN) {
            switch (Fl::event_key()) {
            case FL_Up:
                if (selected_tone_ > 0) --selected_tone_;
                break;
            case FL_Down:
                selected_tone_ = std::min(tone_values - 1, selected_tone_ + 1);
                break;
            default:
                return Fl_Widget::handle(event);
            }
            redraw();
            return 1;
        }
        return Fl_Widget::handle(event);
    }

    void draw_scope(Rect area) const {
        card(area);
        text("Detector input scope", area.x + 16, area.y + 22, title, 15, FL_HELVETICA_BOLD);
        const auto erasures = std::count(snapshot_->input_erased.begin(), snapshot_->input_erased.end(), 1);
        right_text(snapshot_->has_input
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
        if (!snapshot_->has_input) {
            text("Input unavailable", scope.x + 16, zero - 8, amber);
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

    const std::array<float, grid_size>& spectrum() const {
        if (track() == TrackKind::PerToneWinner && snapshot_->has_energy_spectrum)
            return snapshot_->energy_spectrum_db;
        if (track() == TrackKind::CoherentWinner && snapshot_->has_coherent_spectrum)
            return snapshot_->coherent_spectrum_db;
        return snapshot_->nominal_spectrum_db;
    }

    const std::array<std::int16_t, tone_count>* positions() const {
        switch (track()) {
        case TrackKind::TransmitTruth: return &snapshot_->tx_position;
        case TrackKind::PerToneWinner: return &snapshot_->energy_position;
        case TrackKind::CoherentWinner: return &snapshot_->coherent_position;
        case TrackKind::None: return nullptr;
        }
        return nullptr;
    }

    int aperture_start() const {
        if (evidence_ || track() == TrackKind::PerToneWinner) return snapshot_->energy_time_samples;
        if (track() == TrackKind::CoherentWinner) return snapshot_->coherent_coarse_time_samples;
        return 0;
    }

    bool admitted_track() const {
        const auto decision = snapshot_->has_tx ? snapshot_->loopback_decision : snapshot_->decision;
        return (decision == Decision::PerToneAccepted && track() == TrackKind::PerToneWinner)
            || (decision == Decision::CoherentAccepted && track() == TrackKind::CoherentWinner);
    }

    std::string track_label() const {
        if (track() == TrackKind::TransmitTruth) return "TX planned marks";
        if (track() == TrackKind::None) return "No selected track";
        if (admitted_track()) return snapshot_->has_tx ? "Local admitted track" : "Admitted track";
        const bool per_tone = track() == TrackKind::PerToneWinner;
        const bool passed = per_tone ? snapshot_->per_tone_score > snapshot_->cutoff_per_tone
                                     : snapshot_->coherent_score > snapshot_->cutoff_coherent;
        return passed ? "Alternate passing maximum" : "Below-cutoff candidate";
    }

    void draw_detector(Rect area) {
        card(area);
        text("Detector waterfall", area.x + 16, area.y + 24, title, 16, FL_HELVETICA_BOLD);
        right_text(track_label(), area.x + area.w - 16, area.y + 24,
                   admitted_track() ? green : blue);
        const double offset_ms = aperture_start() * 1000. / sample_rate_hz;
        const bool available = evidence_ ? snapshot_->has_energy : snapshot_->has_spectrum;
        std::string caption = "No aperture evaluated";
        if (available)
            caption = evidence_
                ? format("Per-tone evidence  |  %u-bin aperture  |  FFT at %+.0f ms",
                         snapshot_->energy_aperture_width_bins, offset_ms)
                : format("Native FFT bin power  |  aperture at %+.0f ms from nominal", offset_ms);
        text(caption, area.x + 16, area.y + 45);

        heat_ = {area.x + 56, area.y + 62, area.w - 74, area.h - 129};
        if (available) {
            draw_heat();
            draw_track();
        } else {
            fl_color(background);
            fl_rectf(heat_.x, heat_.y, heat_.w, heat_.h);
            text("Detector data unavailable", heat_.x + 13, heat_.y + 26, amber);
        }
        fl_color(Fl::focus() == this ? blue : border_color);
        fl_rect(heat_.x, heat_.y, heat_.w, heat_.h);
        draw_axes();
        draw_legend(area, available);
    }

    void draw_heat() {
        pixels_.resize(std::size_t(heat_.w) * heat_.h);
        const auto& bins = spectrum();
        for (int y = 0; y < heat_.h; ++y) {
            const auto row = std::min(tone_values - 1, std::size_t(y) * tone_values / heat_.h);
            for (int x = 0; x < heat_.w; ++x) {
                const auto pos = std::min(position_count - 1, std::size_t(x) * position_count / heat_.w);
                const std::size_t index = row * position_count + pos;
                const double db = bins[index];
                const double unit = evidence_ ? snapshot_->energy_evidence[index] / 15.
                    : (std::isfinite(db) ? (db + 12.) / 30. : 0.);
                pixels_[std::size_t(y) * heat_.w + x] = heat_color(unit);
            }
        }
        static_assert(sizeof(Rgb) == 3);
        fl_draw_image(pixels_.front().data(), heat_.x, heat_.y, heat_.w, heat_.h, 3);
    }

    int row_y(std::size_t row) const {
        return heat_.y + static_cast<int>((row * heat_.h + tone_values - 1) / tone_values);
    }

    void draw_track() const {
        if (track() == TrackKind::CoherentWinner && snapshot_->window_width_tones > 0) {
            const auto width = snapshot_->window_width_tones;
            const auto start = selected_tone_ / width * width;
            const int top = row_y(start);
            const int bottom = row_y(std::min(tone_values, start + width)) - 1;
            line(heat_.x - 6, top, heat_.x - 6, bottom, blue);
            line(heat_.x - 6, top, heat_.x - 1, top, blue);
            line(heat_.x - 6, bottom, heat_.x - 1, bottom, blue);
        }
        const int row_center = (row_y(selected_tone_) + row_y(selected_tone_ + 1)) / 2;
        line(heat_.x, row_center, heat_.x + heat_.w - 1, row_center, border_color);
        const auto* marks = positions();
        if (!marks) return;
        const auto regular_color = admitted_track() ? green : blue;
        const bool provisional = track() != TrackKind::TransmitTruth && !admitted_track();
        fl_push_clip(heat_.x, heat_.y, heat_.w, heat_.h);
        for (std::size_t row = 0; row < tone_values; ++row) {
            const int position = (*marks)[row];
            if (position < 0 || position >= static_cast<int>(position_count)) continue;
            const int center = heat_.x + (position * 2 + 1) * heat_.w / (2 * int(position_count));
            const int top = row_y(row);
            const int height = std::max(3, row_y(row + 1) - top);
            const auto color = row == selected_tone_ ? amber : regular_color;
            const int aperture = track() == TrackKind::PerToneWinner ? snapshot_->energy_aperture_width_bins : 1;
            const int box_width = std::max(7, (aperture * heat_.w + int(position_count) - 1) / int(position_count));
            if (provisional) fl_line_style(FL_DOT);
            fl_color(color);
            fl_rect(center - box_width / 2, top, box_width, height);
            fl_line_style(0);
        }
        fl_pop_clip();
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
        for (auto row : time_ticks) {
            const int y_tick = row_y(row);
            line(heat_.x - 4, y_tick, heat_.x, y_tick, muted);
            const double t = row * tone_duration_seconds;
            right_text(format("%.2f", t), heat_.x - 10, y_tick + 4, muted, 11);
        }
        text("s", heat_.x - 42, heat_.y - 9, muted, 11);
        text("Time from aperture start", heat_.x, heat_.y + heat_.h + 34, muted, 11);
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
        text(evidence_ ? "0 to 15 evidence code" : "-12 to +18 dB vs row median",
             x + width + 8, y, muted, 11);
        right_text("64 cells  |  160 ms each", area.x + area.w - 16, y, muted, 11);
    }

    void draw_inspector(Rect area) const {
        card(area);
        const auto& data = *snapshot_;
        const int left = area.x + 16;
        const int right = area.x + area.w - 16;
        const int top = area.y;
        text("Block decision", left, top + 24, title, 16, FL_HELVETICA_BOLD);
        if (data.has_spectrum) right_text("Nominal 1% per block", right, top + 24, muted, 11);
        const bool accepted = data.decision == Decision::CoherentAccepted
                              || data.decision == Decision::PerToneAccepted;
        const auto label = decision_label(data.decision);
        text(accepted ? label + format("  %03d", data.winning_word) : label,
             left, top + 49, accepted ? green : (data.decision == Decision::Unscored ? amber : blue),
             16, FL_HELVETICA_BOLD);
        const int branch_top = data.has_tx ? top + 94 : top + 74;
        if (data.has_tx)
            text(format("Local detector: %s %03d", decision_label(data.loopback_decision).c_str(), data.loopback_word),
                 left, top + 73);
        draw_score("Per-tone", data.per_tone_available, data.per_tone_score, data.cutoff_per_tone,
                   left, right, branch_top);
        draw_score("Coherent", data.coherent_available, data.coherent_score, data.cutoff_coherent,
                   left, right, branch_top + 20);
        line(left, branch_top + 31, right, branch_top + 31, border_color);

        const bool coherent = track() == TrackKind::CoherentWinner && data.has_coherent
            && data.window_width_tones != 0;
        if (coherent) draw_phase(area, branch_top + 54);
        else draw_other_selection(area, branch_top + 54);

        const int service_y = top + area.h - 65;
        line(left, service_y - 12, right, service_y - 12, border_color);
        text("Search service", left, service_y + 3, title, 14, FL_HELVETICA_BOLD);
        if (data.has_spectrum)
            text(format("%.2f ms search + capture  /  10.24 s input", data.search_seconds * 1000.),
                 left, service_y + 23);
        else
            text("Input missing  |  block unscored", left, service_y + 23, amber);
        text("Live backlog unavailable in this replay", left, service_y + 44);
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
        const auto* marks = positions();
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

        const int phase_height = std::min(100, area.h - (data.has_tx ? 394 : 374));
        const Rect plot{left + 32, y + 70, right - left - 36, phase_height};
        const int bottom = plot.y + plot.h;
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
};

class Mockup final : public Fl_Double_Window {
public:
    Mockup(int w, int h, int scenario, bool evidence)
        : Fl_Double_Window(w, h, "Matrix FSK detector mockup"),
          heading_(24, 11, 560, 34, "Matrix FSK detector"),
          caption_(440, 16, w - 464, 24, "Seeded HF reference replay  |  6.25 Hz  |  FHSS off"),
          cases_(24, 65, 226, 31, "Replay case"),
          planes_(266, 65, 208, 31, "Detector plane"),
          tracks_(490, 65, 198, 31, "Track"),
          phases_(704, 65, 186, 31, "Phase reference"),
          canvas_(24, 112, w - 48, h - 132) {
        color(background);
        size_range(960, 740);
        heading_.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        heading_.labelsize(27);
        heading_.labelfont(FL_HELVETICA_BOLD);
        heading_.labelcolor(title);
        caption_.align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
        caption_.labelcolor(muted);
        for (auto* choice : {&cases_, &planes_, &tracks_, &phases_}) {
            choice->align(FL_ALIGN_TOP_LEFT);
            choice->labelcolor(muted);
            choice->labelsize(12);
            choice->textsize(14);
            choice->textcolor(title);
            choice->color(panel);
            choice->selection_color(border_color);
            choice->callback(handle_choice, this);
        }
        for (auto* label : case_labels) cases_.add(label);
        planes_.add("FFT bin power");
        planes_.add("Per-tone evidence");
        tracks_.add("Block decision");
        tracks_.add("Per-tone maximum");
        tracks_.add("Coherent maximum");
        phases_.add("Corrected");
        phases_.add("Raw projection");
        planes_.tooltip("View the native transform power or the exact quantized energy scoring inputs.");
        tracks_.tooltip("Inspect the admitted track or either branch's highest scoring candidate.");
        phases_.tooltip("Corrected projections remove scheduled phase and apply the selected timing and frequency fit.");
        cases_.value(scenario);
        load();
        if (evidence && snapshot_.has_energy) {
            planes_.value(1);
            update(&planes_);
        }
        resizable(canvas_);
        end();
    }

    bool loaded() const { return error_.empty(); }

    bool check_view() {
        const auto entry_decision = snapshot_.decision;
        const auto entry_score = snapshot_.coherent_score;
        bool ok = loaded() && canvas_.track() == TrackKind::CoherentWinner && phases_.active();
        planes_.value(1);
        planes_.do_callback();
        ok &= canvas_.track() == TrackKind::None && !phases_.active();
        Fl::check();
        tracks_.value(1);
        tracks_.do_callback();
        ok &= canvas_.track() == TrackKind::PerToneWinner && planes_.value() == 1;
        tracks_.value(2);
        tracks_.do_callback();
        ok &= canvas_.track() == TrackKind::CoherentWinner && planes_.value() == 0 && phases_.active();
        phases_.value(1);
        phases_.do_callback();
        ok &= snapshot_.decision == entry_decision && snapshot_.coherent_score == entry_score;
        Fl::check();
        size(960, 740);
        Fl::check();
        ok &= canvas_.w() == w() - 48;
        cases_.value(3);
        cases_.do_callback();
        Fl::check();
        ok &= loaded() && snapshot_.decision == Decision::Unscored && canvas_.track() == TrackKind::None
            && !phases_.active() && !planes_.active() && !tracks_.active();
        cases_.value(4);
        cases_.do_callback();
        ok &= loaded() && canvas_.track() == TrackKind::TransmitTruth && !phases_.active();
        tracks_.value(2);
        tracks_.do_callback();
        Fl::check();
        ok &= snapshot_.decision == Decision::TransmitExpectation
            && canvas_.track() == TrackKind::CoherentWinner && phases_.active();
        return ok;
    }

private:
    Fl_Box heading_, caption_;
    Fl_Choice cases_, planes_, tracks_, phases_;
    DetectorView canvas_;
    Snapshot snapshot_;
    std::string error_;

    static void handle_choice(Fl_Widget* widget, void* context) {
        auto& app = *static_cast<Mockup*>(context);
        if (widget == &app.cases_) app.load();
        else app.update(widget);
    }

    void load() {
        error_.clear();
        if (!capture(scenarios[cases_.value()], snapshot_, &error_)) {
            if (error_.empty()) error_ = "No native snapshot was returned.";
            std::fprintf(stderr, "%s\n", error_.c_str());
        }
        if (snapshot_.has_input) {
            auto source = format("Seed 0x%llx, ordinal %u. Generated complex baseband.",
                                 static_cast<unsigned long long>(snapshot_.source_seed), snapshot_.public_ordinal);
            if (snapshot_.source_block_energy_db > 0)
                source += format(" Block E/N0 %.0f dB.", snapshot_.source_block_energy_db);
            source += "\n";
            source += threshold_provenance;
            cases_.copy_tooltip(source.c_str());
        } else cases_.tooltip("Missing input fixture. No samples supplied.");
        canvas_.show_snapshot(snapshot_);
        tracks_.replace(0, snapshot_.has_tx ? "TX planned marks" : "Block decision");
        planes_.value(0);
        tracks_.value(0);
        phases_.value(0);
        update(nullptr);
    }

    void update(const Fl_Widget* changed) {
        if (planes_.value() == 1 && tracks_.value() == 2) {
            if (changed == &planes_) tracks_.value(0);
            else planes_.value(0);
        }
        if (snapshot_.has_tx && planes_.value() == 1 && tracks_.value() == 0) {
            if (changed == &planes_) tracks_.value(1);
            else planes_.value(0);
        }
        if (snapshot_.has_energy) planes_.activate(); else planes_.deactivate();
        if (snapshot_.has_spectrum) tracks_.activate(); else tracks_.deactivate();
        canvas_.show_options(planes_.value() == 1, tracks_.value(), phases_.value() == 1);
        if (canvas_.track() == TrackKind::CoherentWinner && snapshot_.has_coherent) phases_.activate();
        else phases_.deactivate();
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
    bool evidence = false;
    int scenario = 0, width = 1280, height = 850;
    if (argc == 2 && std::string_view(argv[1]) == "--check") return check_capture() ? 0 : 1;
    const bool check_ui = argc == 2 && std::string_view(argv[1]) == "--check-ui";
    for (int i = check_ui ? argc : 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--evidence") evidence = true;
        else if (arg == "--scenario" && i + 1 < argc) {
            const auto id = std::find(case_ids.begin(), case_ids.end(), std::string_view(argv[++i]));
            if (id == case_ids.end()) return 2;
            scenario = static_cast<int>(id - case_ids.begin());
        } else if (arg == "--size" && i + 1 < argc && parse_size(argv[++i], width, height)) {
            continue;
        } else {
            std::fprintf(stderr, "Usage: %s [--check | --check-ui | --scenario weak|phase-reset|quiet|missing|tx] [--size WIDTHxHEIGHT] [--evidence]\n",
                         argv[0]);
            return 2;
        }
    }
    Fl::scheme("gtk+");
    Mockup window(width, height, scenario, evidence);
    if (!window.loaded()) return 1;
    window.show();
    if (check_ui) {
        const bool ok = window.check_view();
        std::printf("Native dropdowns, resizing, and unavailable states: %s\n", ok ? "PASS" : "FAIL");
        return ok ? 0 : 1;
    }
    return Fl::run();
}
