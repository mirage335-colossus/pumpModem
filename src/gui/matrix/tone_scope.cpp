#include "tone_scope.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <ranges>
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

struct Color { unsigned char r, g, b; };

struct Column {
    Stroke reference, measured, excursion, envelope, impulse;
    Color excursion_edge{}, excursion_fill{};
    int reference_center = -1, measured_center = -1;
    unsigned labels = 0;
    bool bracket = false, tip = false;
};

constexpr int minimum_columns_per_cycle = 6;
constexpr float reference_level = .78f;
constexpr Color background{12, 16, 22}, grid{45, 54, 64};
constexpr Color coherent_blue{108, 174, 255}, unreferenced_gray{177, 191, 207}, impulse_red{255, 107, 91};
constexpr Color measured_envelope{108, 122, 139};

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

int signal_row(float value, const Layout& bounds) {
    return bounds.center - static_cast<int>(std::lround(bounds.radius * std::clamp(value, -1.f, 1.f)));
}

void connect(Stroke& stroke, int& previous, int y) {
    if (y >= 0) stroke.add(y, previous >= 0 ? previous : y);
    previous = y;
}

float interpolate(float a, float b, float fraction) {
    if (fraction == 0) return a;
    if (std::isfinite(a) && std::isfinite(b)) return std::lerp(a, b, fraction);
    return std::numeric_limits<float>::quiet_NaN();
}

Color blend(Color a, Color b, float fraction) {
    const auto channel = [fraction](unsigned char first, unsigned char second) {
        return static_cast<unsigned char>(std::lerp(static_cast<float>(first), static_cast<float>(second), fraction));
    };
    return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b)};
}

void color_excursion(Column& column, matrix::Sample measured, matrix::Sample expected) {
    constexpr Color amber{247, 170, 75}, red{252, 85, 74};
    const auto difference = std::abs(measured - expected);
    const auto severity = std::clamp((difference - .1f) / .9f, 0.f, 1.f);
    column.excursion_edge = blend(amber, red, severity);
    column.excursion_fill = blend(background, column.excursion_edge, std::lerp(.25f, .65f, severity));
}

void plot_impulses(std::span<Column> columns, const matrix::ScopeTone& tone, long double left,
                   long double right, long double visible_right, const Layout& bounds) {
    const auto duration = tone.end_sample - tone.first_sample;
    for (const auto& impulse : tone.impulses) {
        if (!std::isfinite(impulse.crest) || impulse.crest <= 0 || impulse.sample_offset >= duration) continue;
        const auto position = (impulse.sample_offset + .5L) / duration;
        const auto x = std::lerp(left, right, position);
        if (x < 0 || x >= visible_right || x >= columns.size()) continue;
        const auto extent = std::max(1, static_cast<int>(bounds.radius * std::clamp(.5f + .05f * impulse.crest, .65f, 1.f)));
        columns[static_cast<std::size_t>(x)].impulse.add(bounds.center - extent, bounds.center + extent);
    }
}

struct ToneInterval {
    long double left, right, visible_right;
    std::size_t measured_points;

    long double position(long double x) const {
        return (x - left) / (right - left);
    }
};

void plot_signal(std::span<Column> columns, const matrix::ScopeTone& tone,
                 const ToneInterval& interval, const Layout& bounds, float level) {
    const auto left = interval.left;
    const int first = static_cast<int>(std::floor(std::max(0.L, left)));
    const int end = std::min(static_cast<int>(columns.size()), static_cast<int>(std::ceil(interval.visible_right)));
    const bool has_reference = std::isfinite(tone.expected_phase);
    const auto expected = has_reference ? std::polar(1.f, tone.expected_phase) : matrix::Sample{};
    const auto correction = std::polar(1.f, tone.phase_correction);
    const auto duration = tone.end_sample - tone.first_sample;
    const auto carrier = [&](long double position) {
        const auto offset = tone.first_sample % matrix::scope_if_period_samples + position * duration;
        const auto angle = 2 * std::numbers::pi_v<long double> * offset / matrix::scope_if_period_samples;
        return std::polar(1.f, static_cast<float>(angle));
    };
    const auto measured_end = std::min(duration,interval.measured_points * std::uint64_t(tone.if_sample_stride));
    int previous = -1;
    for (int x = first; x < end; ++x) {
        const auto position = interval.position(x + .5L);
        if (position < 0 || position >= 1 || x + .5L >= interval.visible_right) continue;
        const auto reference = carrier(position);
        auto& column = columns[x];
        if (has_reference) {
            const auto expected_at = [&](long double edge) {
                return signal_row(reference_level * (expected * carrier(interval.position(edge))).real(), bounds);
            };
            column.reference_center = signal_row(reference_level * (expected * reference).real(), bounds);
            column.reference.add(expected_at(std::max(static_cast<long double>(x), left)),
                                 expected_at(std::min(x + 1.L, interval.visible_right)));
            column.reference.add(column.reference_center, column.reference_center);
        }
        const auto offset = position * duration;
        if (offset >= measured_end) continue;
        // These are already downmixed I/Q samples. Interpolate between their
        // actual bin centers in capture time without imposing a display cycle.
        const auto last = interval.measured_points - 1;
        const auto nearest = std::min(static_cast<std::size_t>(offset / tone.if_sample_stride), last);
        const auto a = offset < tone.if_sample_offset(nearest) && nearest ? nearest - 1 : nearest;
        const auto b = std::min(a + 1, last);
        const auto center_a = tone.if_sample_offset(a), center_b = tone.if_sample_offset(b);
        const auto fraction = a == b ? 0.f : static_cast<float>(
            std::clamp((offset - center_a) / (center_b - center_a), 0.L, 1.L));
        const auto measured = (correction * matrix::Sample{
            interpolate(tone.if_samples[a].real(), tone.if_samples[b].real(), fraction),
            interpolate(tone.if_samples[a].imag(), tone.if_samples[b].imag(), fraction)}) / level;
        const auto observed = reference_level * measured.real();
        const int measured_y = std::isfinite(observed) ? signal_row(observed, bounds) : -1;
        const int expected_y = column.reference_center;
        // Suppress a one-pixel discrepancy from interpolation or amplitude
        // rounding, so a close match still reads as a single blue trace.
        if (has_reference && measured_y >= 0 && std::abs(measured_y - expected_y) <= 1) {
            previous = -1;
            continue;
        }
        column.measured_center = measured_y;
        connect(column.measured, previous, measured_y);
        if (has_reference && measured_y >= 0 && measured_y != expected_y) {
            column.excursion.add(expected_y, measured_y);
            color_excursion(column, measured, expected * reference);
        }
    }
}

void plot_envelope(std::span<Column> columns, const matrix::ScopeTone& tone, const ToneInterval& interval,
                   const Layout& bounds, float peak) {
    const auto width = static_cast<int>(columns.size());
    const auto duration = tone.end_sample - tone.first_sample;
    for (std::size_t i = 0; i < interval.measured_points; ++i) {
        const auto level = std::abs(tone.if_samples[i]);
        if (!std::isfinite(level))continue;
        const auto start = i * static_cast<long double>(tone.if_sample_stride) / duration;
        const auto end_time = std::min(1.L,(i + 1) * static_cast<long double>(tone.if_sample_stride) / duration);
        const auto lo = std::lerp(interval.left, interval.right, start);
        const auto hi = std::lerp(interval.left, interval.right, end_time);
        const auto first = static_cast<int>(std::floor(std::clamp(lo, 0.L, static_cast<long double>(width))));
        const auto end = static_cast<int>(std::ceil(std::clamp(hi, 0.L, interval.visible_right)));
        for (int x = first; x < end; ++x)
            columns[x].envelope.add(signal_row(reference_level * level / peak, bounds),
                                    signal_row(-reference_level * level / peak, bounds));
    }
}

void plot_tone(std::vector<Column>& columns, const matrix::ScopeTone& tone, const ToneInterval& interval,
               const Layout& bounds, float peak, bool resolve_waveform) {
    const auto left = interval.left;
    const int first = static_cast<int>(std::floor(std::max(0.L, left)));
    const int end = std::min(static_cast<int>(columns.size()), static_cast<int>(std::ceil(interval.visible_right)));
    if (first >= end) return;
    if (bounds.label_lanes) {
        const auto lane=static_cast<int>(tone.slot%static_cast<unsigned>(bounds.label_lanes));
        label_coherence(columns, first, end, tone.coherence, bounds.radius >= 12, lane);
    }
    for (int x = first; x < end; ++x) {
        auto& column = columns[x];
        column.bracket = true;
        column.tip |= (x == first && left >= 0) || (x == end - 1 && interval.right <= interval.visible_right);
    }
    // When the IF cannot be resolved, aggregate observed magnitude rather
    // than drawing an aliased reference.
    if (resolve_waveform)
        plot_signal(columns, tone, interval, bounds, peak);
    else
        plot_envelope(columns, tone, interval, bounds, peak);
    plot_impulses(columns, tone, left, interval.right, interval.visible_right, bounds);
}

Color color_at(const Column& column, int y, const Layout& bounds) {
    constexpr Color bracket{135, 152, 167}, label{218, 226, 234};
    if (y < 10 * bounds.label_lanes && (column.labels & (1U << y))) return label;
    if (bounds.bracket_y >= 0 && column.bracket &&
        (y == bounds.bracket_y || (column.tip && y > bounds.bracket_y && y < bounds.bracket_y + 4))) return bracket;
    if (column.impulse.covers(y)) return impulse_red;
    if (column.reference_center == y) return coherent_blue;
    if (column.measured_center == y)
        return column.excursion.covers(y) ? column.excursion_edge : unreferenced_gray;
    if (column.excursion.covers(y)) return column.excursion_fill;
    if (column.reference.covers(y)) return coherent_blue;
    if (column.measured.covers(y)) return column.excursion.last >= 0 ? column.excursion_edge : unreferenced_gray;
    if (column.envelope.covers(y)) return measured_envelope;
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
                               unsigned requested_width, unsigned requested_height, bool allow_partial_end) {
    return BitmapSource([each_tone = std::move(each_tone), end_sample, window_samples, allow_partial_end]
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
            const bool resolve_waveform = static_cast<long double>(window_samples) * minimum_columns_per_cycle <=
                static_cast<long double>(request.width) * matrix::scope_if_period_samples;
            const auto each_visible_tone = [&](const auto& observe) {
                each_tone([&](const matrix::ScopeTone& tone) {
                    if (tone.first_sample < std::min(tone.end_sample, end_sample) &&
                        (allow_partial_end || tone.end_sample <= end_sample) && tone.end_sample > first_sample)
                        observe(tone);
                });
            };
            const auto column = [](std::uint64_t sample, std::uint64_t end, std::uint64_t window,
                                   unsigned width) {
                const auto delta = sample < end ? -static_cast<long double>(end - sample) :
                    static_cast<long double>(sample - end);
                return (1.L + delta / window) * width;
            };
            const auto interval = [&](const matrix::ScopeTone& tone, std::uint64_t end,
                                      std::uint64_t window, unsigned width) {
                const auto left = column(tone.first_sample,end,window,width);
                const auto right = column(tone.end_sample,end,window,width);
                const auto visible_right = std::min(right,static_cast<long double>(width));
                // A bin contributes only when its entire average precedes
                // the cursor. This keeps a later excursion out of a seek.
                const auto visible = std::min(tone.end_sample,end) - tone.first_sample;
                const auto bins = std::views::iota(std::size_t{0},tone.if_samples.size());
                const auto complete = std::ranges::partition_point(bins,[&](std::size_t i) {
                    return tone.if_bin_end(i) <= visible;
                });
                const auto points = tone.if_sample_stride ? static_cast<std::size_t>(complete - bins.begin()) : 0;
                return ToneInterval{left,right,visible_right,points};
            };
            const matrix::ScopeTone* newest = nullptr;
            std::vector<float> representative_levels;
            each_visible_tone([&](const matrix::ScopeTone& tone) {
                const auto visible = interval(tone,end_sample,window_samples,request.width);
                const auto points = visible.measured_points;
                const auto count = std::min<std::size_t>(points,16);
                for (std::size_t i = 0; i < count; ++i) {
                    const auto sample = (2 * i + 1) * points / (2 * count);
                    const auto magnitude = std::abs(tone.if_samples[sample]);
                    if (std::isfinite(magnitude)) representative_levels.push_back(magnitude);
                }
                if (!newest || tone.end_sample > newest->end_sample) newest = &tone;
            });
            // One level for the whole view. A short fade or impulse should
            // remain local in the comparison, without scaling every tone.
            float scale = 1.e-20f;
            if (!representative_levels.empty()) {
                const auto quartile = representative_levels.begin() + representative_levels.size() * 3 / 4;
                std::nth_element(representative_levels.begin(),quartile,representative_levels.end());
                const auto level = *quartile > 0 ? *quartile : std::ranges::max(representative_levels);
                scale = std::max(scale,level);
            }
            each_visible_tone([&](const matrix::ScopeTone& tone) {
                plot_tone(columns,tone,interval(tone,end_sample,window_samples,request.width),
                          bounds,scale,resolve_waveform);
            });
            const int width = static_cast<int>(request.width);
            const int detail_width = std::min(144, width / 3);
            if (!resolve_waveform && newest && bounds.label_lanes && detail_width >= 48) {
                detail.left = width - detail_width;
                detail.bottom = 10 * bounds.label_lanes;
                detail.bounds = {detail.bottom / 2, detail.bottom / 2 - 2, -1, 0};
                detail.columns.resize(detail_width);
                auto inset = std::span(detail.columns).subspan(2, detail.columns.size() - 4);
                constexpr auto inset_window = 2 * matrix::scope_if_period_samples;
                const auto inset_end = std::min(newest->end_sample,end_sample);
                const auto visible = interval(*newest,inset_end,inset_window,static_cast<unsigned>(inset.size()));
                plot_signal(inset,*newest,visible,detail.bounds,scale);
                plot_impulses(inset,*newest,visible.left,visible.right,visible.visible_right,detail.bounds);
            }
        }
        paint_rows(request, sink, color_enabled, columns, bounds, detail);
    }, BitmapSampling::continuous, {requested_width, requested_height, 0, 0});
}

} // namespace

BitmapSource tone_scope_source(std::vector<std::shared_ptr<const matrix::Receipt>> receipts,
                               std::uint64_t end_sample, std::uint64_t window_samples,
                               unsigned requested_width, unsigned requested_height, bool allow_partial_end) {
    return raster_tone_scope([receipts = std::move(receipts)](const auto& observe) {
        for (const auto& receipt : receipts) {
            if (!receipt || receipt->decision != matrix::Decision::data) continue;
            for (const auto& tone : receipt->scope_tones) observe(tone);
        }
    }, end_sample, window_samples, requested_width, requested_height, allow_partial_end);
}

BitmapSource transmit_tone_scope_source(std::vector<std::shared_ptr<const matrix::ScopeTone>> tones,
                                       std::uint64_t end_sample, std::uint64_t window_samples,
                                       unsigned requested_width, unsigned requested_height, bool allow_partial_end) {
    return raster_tone_scope([tones = std::move(tones)](const auto& observe) {
        for (const auto& tone : tones)
            if (tone) observe(*tone);
    }, end_sample, window_samples, requested_width, requested_height, allow_partial_end);
}

} // namespace datapump::gui::matrix_ui
