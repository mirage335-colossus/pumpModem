#include "tone_scope.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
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

// Digit columns are three pixels wide, with one pixel between digits.
constexpr std::array<std::array<unsigned, 5>, 10> digits{{
    {{7, 5, 5, 5, 7}}, {{2, 6, 2, 2, 7}}, {{7, 1, 7, 4, 7}}, {{7, 1, 7, 1, 7}}, {{5, 5, 7, 1, 1}},
    {{7, 4, 7, 1, 7}}, {{7, 4, 7, 5, 7}}, {{7, 1, 1, 1, 1}}, {{7, 5, 7, 5, 7}}, {{7, 5, 7, 1, 7}}
}};

void label_coherence(std::vector<Column>& columns, int first, int end, float coherence,
                     bool can_double, int lane) {
    if (!std::isfinite(coherence)) return;
    int value = static_cast<int>(std::lround(100.f * std::clamp(coherence, 0.f, 1.f)));
    const int characters = value >= 100 ? 3 : value >= 10 ? 2 : 1;
    const int width = characters * 4 - 1;
    if (end - first < width + 2) return;
    const int zoom = can_double && end - first >= 2 * width + 2 ? 2 : 1;
    const int left = first + (end - first - zoom * width) / 2;
    const int top = 10 * lane + (10 - 5 * zoom) / 2;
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

void plot_tone(std::vector<Column>& columns, const matrix::ScopeTone& tone, long double left, long double right,
               const Layout& bounds, float peak) {
    const int first = static_cast<int>(std::floor(std::max(0.L, left)));
    const int end = std::min(static_cast<int>(columns.size()), static_cast<int>(std::ceil(right)));
    if (first >= end) return;
    if (bounds.label_lanes) {
        const auto lane=static_cast<int>(tone.slot%static_cast<unsigned>(bounds.label_lanes));
        label_coherence(columns,first,end,tone.coherence,bounds.radius>=12,lane);
    }
    for (int x = first; x < end; ++x) {
        auto& column = columns[x];
        column.bracket = true;
        column.tip |= (x == first && left >= 0) || x == end - 1;
    }

    // Measurements sit at the centers of equal subdivisions of this tone.
    // In particular, a boundary column may bracket both neighboring tones,
    // but must not join the last measurement of one with the first of the next.
    const auto last = tone.iq.size() - 1;
    int previous_i = -1, previous_q = -1;
    for (int x = first; x < end; ++x) {
        const auto sample = (x + .5L - left) / (right - left) * tone.iq.size() - .5L;
        if (sample < 0 || sample > last) continue;
        const auto a = static_cast<std::size_t>(sample);
        const auto b = std::min(a + 1, last);
        const auto fraction = static_cast<float>(sample - a);
        const auto i = interpolate(tone.iq[a].real(), tone.iq[b].real(), fraction);
        const auto q = interpolate(tone.iq[a].imag(), tone.iq[b].imag(), fraction);
        auto& column = columns[x];
        record_sample(column.in_phase, previous_i, i, bounds, peak);
        record_sample(column.quadrature, previous_q, q, bounds, peak);
    }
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

void paint_rows(const BitmapRequest& request, const BitmapSink& sink, bool color_enabled,
                const std::vector<Column>& columns, const Layout& bounds) {
    const auto width = std::min(request.damage.width, request.width - request.damage.x);
    const auto height = std::min(request.damage.height, request.height - request.damage.y);
    const auto format = request.monochrome ? PixelFormat::mono1 :
        color_enabled && request.supports_rgb24 ? PixelFormat::rgb24 : PixelFormat::gray8;
    std::vector<unsigned char> output(pixel_row_bytes(width, format));
    for (unsigned y = request.damage.y; y < request.damage.y + height; ++y) {
        std::fill(output.begin(), output.end(), 0);
        for (unsigned x = 0; x < width; ++x) {
            const auto color = color_at(columns[request.damage.x + x], static_cast<int>(y), bounds);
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
        if (window_samples) {
            const auto first_sample = end_sample > window_samples ? end_sample - window_samples : 0;
            const auto each_visible_tone = [&](const auto& observe) {
                each_tone([&](const matrix::ScopeTone& tone) {
                    if (tone.first_sample < tone.end_sample && tone.end_sample <= end_sample &&
                        tone.end_sample > first_sample) observe(tone);
                });
            };
            float peak = 1.e-20f;
            each_visible_tone([&](const matrix::ScopeTone& tone) {
                for (const auto value : tone.iq) {
                    if (std::isfinite(value.real())) peak = std::max(peak, std::abs(value.real()));
                    if (std::isfinite(value.imag())) peak = std::max(peak, std::abs(value.imag()));
                }
            });
            const auto column = [&](std::uint64_t sample) {
                const auto age = static_cast<long double>(end_sample - sample);
                return (1.L - age / window_samples) * request.width;
            };
            each_visible_tone([&](const matrix::ScopeTone& tone) {
                plot_tone(columns, tone, column(tone.first_sample), column(tone.end_sample), bounds, peak);
            });
        }
        paint_rows(request, sink, color_enabled, columns, bounds);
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
