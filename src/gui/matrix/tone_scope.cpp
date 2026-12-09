#include "tone_scope.hpp"

#include "../desktop_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <span>
#include <stdexcept>
#include <utility>

namespace datapump::gui::matrix_ui {
namespace {

struct Stroke {
    int first = std::numeric_limits<int>::max(), last = -1;

    void add(int a, int b) {
        first = std::min({first, a, b});
        last = std::max({last, a, b});
    }

    bool covers(int row) const { return row >= first && row <= last; }
};

struct Column {
    Stroke in_phase, quadrature;
    unsigned labels = 0;
    bool bracket = false, tip = false;
};

constexpr int rotating_tone_columns = 10;

// Digit columns are three pixels wide, with one pixel between digits.
constexpr std::array<std::array<unsigned, 5>, 10> digits{{
    {{7, 5, 5, 5, 7}}, {{2, 6, 2, 2, 7}}, {{7, 1, 7, 4, 7}}, {{7, 1, 7, 1, 7}}, {{5, 5, 7, 1, 1}},
    {{7, 4, 7, 1, 7}}, {{7, 4, 7, 5, 7}}, {{7, 1, 1, 1, 1}}, {{7, 5, 7, 5, 7}}, {{7, 5, 7, 1, 7}}
}};

void label_coherence(std::vector<Column>& columns, int first, int end, float coherence,
                     bool can_double, int lane, int lanes, int overlay_width, int overlay_height) {
    if (!std::isfinite(coherence)) return;
    int value = static_cast<int>(std::lround(100.f * std::clamp(coherence, 0.f, 1.f)));
    const int characters = value >= 100 ? 3 : value >= 10 ? 2 : 1;
    const int width = characters * 4 - 1;
    if (end - first < width + 2) return;
    int zoom = can_double && end - first >= 2 * width + 2 ? 2 : 1;
    int left = first + (end - first - zoom * width) / 2;
    int top = 10 * lane + (10 - 5 * zoom) / 2;
    if (left < overlay_width && top < overlay_height) {
        // Keep a label intact if the overlaid selector covers its upper lane.
        zoom = 1;
        left = first + (end - first - width) / 2;
        top = 10 * (lanes - 1) + 2;
        if (left < overlay_width && top < overlay_height) return;
    }
    for (int digit = characters - 1; digit >= 0; --digit, value /= 10) {
        const auto& glyph = digits[static_cast<unsigned>(value % 10)];
        for (int column = 0; column < 3; ++column) {
            unsigned rows = 0;
            for (int y = 0; y < 5; ++y) {
                if ((glyph[y] & (4U >> column)) == 0) continue;
                for (int dy = 0; dy < zoom; ++dy) rows |= 1U << (top + y * zoom + dy);
            }
            const int x = left + (4 * digit + column) * zoom;
            for (int dx = 0; dx < zoom; ++dx) columns[x + dx].labels |= rows;
        }
    }
}

struct Layout {
    int center, radius, bracket_y;
    int label_lanes;
};

Layout layout(unsigned height) {
    const int lanes=height>=48?2:height>=24?1:0;
    const int bracket=lanes?10*lanes+1:height>=8?0:-1;
    const int trace_top = bracket >= 0 ? bracket + 4 : 0;
    const int trace_bottom = static_cast<int>(height) - 1;
    return {(trace_top + trace_bottom) / 2, (trace_bottom - trace_top) / 2, bracket, lanes};
}

void record_sample(Stroke& stroke, int& previous, float value, const Layout& bounds, float scale) {
    if (!std::isfinite(value)) {
        previous = -1;
        return;
    }
    const int y = bounds.center - static_cast<int>(std::lround(bounds.radius * std::clamp(value / scale, -1.f, 1.f)));
    stroke.add(y, previous >= 0 ? previous : y);
    previous = y;
}

float interpolate(float a, float b, float fraction) {
    if (fraction == 0) return a;
    if (std::isfinite(a) && std::isfinite(b)) return std::lerp(a, b, fraction);
    return std::numeric_limits<float>::quiet_NaN();
}

void plot_signal(std::span<Column> columns, const matrix::ScopeTone& tone, long double left, long double right,
                 const Layout& bounds, float peak, bool rotate) {
    const int first = static_cast<int>(std::floor(std::max(0.L, left)));
    const int end = std::min(static_cast<int>(columns.size()), static_cast<int>(std::ceil(right)));
    const auto last = tone.iq.size() - 1;
    int previous_i = -1, previous_q = -1;
    for (int x = first; x < end; ++x) {
        const auto position = (x + .5L - left) / (right - left);
        if (position < 0 || position >= 1) continue;
        // The measured points sit at subdivision centers. Keep the nearest
        // value between an endpoint measurement and the physical tone edge.
        const auto sample = std::clamp(position * tone.iq.size() - .5L, 0.L, static_cast<long double>(last));
        const auto a = static_cast<std::size_t>(sample);
        const auto b = std::min(a + 1, last);
        const auto fraction = static_cast<float>(sample - a);
        matrix::Sample value{interpolate(tone.iq[a].real(), tone.iq[b].real(), fraction),
                             interpolate(tone.iq[a].imag(), tone.iq[b].imag(), fraction)};
        // Put two display cycles in each physical interval, including held
        // tones. A clipped interval keeps the same phase as the full tone.
        if (rotate) value *= std::polar(1.f, static_cast<float>(4 * std::numbers::pi_v<long double> * position));
        auto& column = columns[x];
        record_sample(column.in_phase, previous_i, value.real(), bounds, peak);
        record_sample(column.quadrature, previous_q, value.imag(), bounds, peak);
    }
}

void plot_tone(std::vector<Column>& columns, const matrix::ScopeTone& tone, long double left, long double right,
               const Layout& bounds, float peak, int overlay_width, int overlay_height) {
    const int first = static_cast<int>(std::floor(std::max(0.L, left)));
    const int end = std::min(static_cast<int>(columns.size()), static_cast<int>(std::ceil(right)));
    if (first >= end) return;
    if (bounds.label_lanes) {
        const auto lane=static_cast<int>(tone.slot%static_cast<unsigned>(bounds.label_lanes));
        label_coherence(columns, first, end, tone.coherence, bounds.radius >= 12, lane,
                        bounds.label_lanes, overlay_width, overlay_height);
    }
    for (int x = first; x < end; ++x) {
        auto& column = columns[x];
        column.bracket = true;
        column.tip |= (x == first && left >= 0) || x == end - 1;
    }
    // Below ten sampled columns, show the observed envelope rather than
    // undersample the display carrier. The newest such tone gets a detail.
    plot_signal(columns, tone, left, right, bounds, peak, right - left >= rotating_tone_columns);
}

struct Color { unsigned char r, g, b; };

Color color_at(const Column& column, int y, const Layout& bounds) {
    constexpr Color background{12, 16, 22}, grid{45, 54, 64}, bracket{135, 152, 167}, label{218, 226, 234};
    constexpr Color in_phase{144, 200, 152}, quadrature{224, 196, 128}, overlap{218, 224, 175};
    if (y < 10 * bounds.label_lanes && (column.labels & (1U << y))) return label;
    if (bounds.bracket_y >= 0 && column.bracket &&
        (y == bounds.bracket_y || (column.tip && y > bounds.bracket_y && y < bounds.bracket_y + 4))) return bracket;
    const bool i = column.in_phase.covers(y), q = column.quadrature.covers(y);
    if (i && q) return overlap;
    if (i) return in_phase;
    if (q) return quadrature;
    return y == bounds.center ? grid : background;
}

struct ToneDetail {
    int left = 0, bottom = 0;
    Layout bounds{};
    std::vector<Column> columns;

    bool contains(int x, int y) const {
        return x >= left && x - left < static_cast<int>(columns.size()) && y < bottom;
    }

    Color color(int x, int y) const {
        if (x == left || y == 0 || y == bottom - 1 || x - left == static_cast<int>(columns.size()) - 1)
            return {84, 96, 108};
        return color_at(columns[x - left], y, bounds);
    }
};

void paint_rows(const BitmapRequest& request, const BitmapSink& sink, bool color_enabled,
                const std::vector<Column>& columns, const Layout& bounds, const ToneDetail& detail) {
    const auto width = std::min(request.damage.width, request.width - request.damage.x);
    const auto height = std::min(request.damage.height, request.height - request.damage.y);
    const auto format = request.monochrome ? PixelFormat::mono1 :
        color_enabled && request.supports_rgb24 ? PixelFormat::rgb24 : PixelFormat::gray8;
    std::vector<unsigned char> output(pixel_row_bytes(width, format));
    for (unsigned y = request.damage.y; y < request.damage.y + height; ++y) {
        std::fill(output.begin(), output.end(), 0);
        for (unsigned x = 0; x < width; ++x) {
            const auto absolute_x = static_cast<int>(request.damage.x + x);
            const auto absolute_y = static_cast<int>(y);
            const auto color = detail.contains(absolute_x, absolute_y) ? detail.color(absolute_x, absolute_y) :
                color_at(columns[absolute_x], absolute_y, bounds);
            if (format == PixelFormat::rgb24) {
                output[3 * x] = color.r;
                output[3 * x + 1] = color.g;
                output[3 * x + 2] = color.b;
            } else {
                const auto luminance = (77U * color.r + 150U * color.g + 29U * color.b) / 256U;
                if (format == PixelFormat::gray8) output[x] = static_cast<unsigned char>(luminance);
                else if (luminance >= 128) output[x / 8] |= static_cast<unsigned char>(0x80U >> (x % 8));
            }
        }
        sink(request.damage.x, y, {width, 1, output.size(), format, output.data()});
    }
}

template<typename EachTone>
BitmapSource raster_tone_scope(EachTone each_tone, std::uint64_t end_sample, std::uint64_t window_samples,
                               unsigned requested_width, unsigned requested_height) {
    return BitmapSource([each_tone = std::move(each_tone), end_sample, window_samples]
        (const BitmapRequest& request, const BitmapSink& sink, bool color_enabled) {
        constexpr unsigned maximum_dimension = 16384;
        if (request.width > maximum_dimension || request.height > maximum_dimension)
            throw std::invalid_argument("Matrix tone scope dimensions exceed the display bound");
        if (!request.damage.width || !request.damage.height ||
            request.damage.x >= request.width || request.damage.y >= request.height) return;

        const auto bounds = layout(request.height);
        std::vector<Column> columns(request.width);
        ToneDetail detail;
        if (window_samples) {
            const auto first_sample = end_sample > window_samples ? end_sample - window_samples : 0;
            const auto each_visible_tone = [&](const auto& observe) {
                each_tone([&](const matrix::ScopeTone& tone) {
                    if (tone.first_sample < tone.end_sample && tone.end_sample <= end_sample &&
                        tone.end_sample > first_sample) observe(tone);
                });
            };
            const auto column = [&](std::uint64_t sample) {
                const auto age = static_cast<long double>(end_sample - sample);
                return (1.L - age / window_samples) * request.width;
            };
            const matrix::ScopeTone* newest = nullptr;
            float peak = 1.e-20f;
            each_visible_tone([&](const matrix::ScopeTone& tone) {
                for (const auto value : tone.iq) {
                    const auto magnitude = std::abs(value);
                    if (std::isfinite(magnitude)) peak = std::max(peak, magnitude);
                }
                if (!newest || tone.end_sample > newest->end_sample) newest = &tone;
            });
            const auto scale = static_cast<double>(request.height) / ui::matrix_scope_plot_h;
            const int overlay_width = static_cast<int>(std::ceil(ui::matrix_scope_overlay_w * scale));
            const int overlay_height = static_cast<int>(std::ceil(ui::matrix_scope_overlay_h * scale));
            each_visible_tone([&](const matrix::ScopeTone& tone) {
                plot_tone(columns, tone, column(tone.first_sample), column(tone.end_sample), bounds, peak,
                          overlay_width, overlay_height);
            });
            const int width = static_cast<int>(request.width);
            const int detail_width = std::min({144, width / 3, width - overlay_width - 4});
            if (newest && bounds.label_lanes && detail_width >= 48 &&
                column(newest->end_sample) - column(newest->first_sample) < rotating_tone_columns) {
                detail.left = width - detail_width;
                detail.bottom = 10 * bounds.label_lanes;
                detail.bounds = {detail.bottom / 2, detail.bottom / 2 - 2, -1, 0};
                detail.columns.resize(detail_width);
                auto inset = std::span(detail.columns).subspan(2, detail.columns.size() - 4);
                plot_signal(inset, *newest, 0, inset.size(), detail.bounds, peak, true);
            }
        }
        paint_rows(request, sink, color_enabled, columns, bounds, detail);
    }, BitmapSampling::continuous, {requested_width, requested_height, 0, 0});
}

} // namespace

BitmapSource tone_scope_source(std::vector<std::shared_ptr<const matrix::Receipt>> receipts,
                               std::uint64_t end_sample, std::uint64_t window_samples,
                               unsigned requested_width, unsigned requested_height) {
    return raster_tone_scope([receipts = std::move(receipts)](const auto& observe) {
        for (const auto& receipt : receipts) {
            if (!receipt || receipt->decision != matrix::Decision::data) continue;
            for (const auto& tone : receipt->scope_tones) observe(tone);
        }
    }, end_sample, window_samples, requested_width, requested_height);
}

BitmapSource transmit_tone_scope_source(std::vector<matrix::ScopeTone> tones,
                                       std::uint64_t end_sample, std::uint64_t window_samples,
                                       unsigned requested_width, unsigned requested_height) {
    return raster_tone_scope([tones = std::move(tones)](const auto& observe) {
        for (const auto& tone : tones) observe(tone);
    }, end_sample, window_samples, requested_width, requested_height);
}

} // namespace datapump::gui::matrix_ui
