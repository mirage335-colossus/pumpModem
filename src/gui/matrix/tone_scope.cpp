#include "tone_scope.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <limits>
#include <numbers>
#include <ranges>
#include <span>
#include <sstream>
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

struct Excursion {
    int ideal = -1, measured = -1;

    int distance_from_ideal(int row) const {
        if (row >= std::min(ideal, measured) && row <= std::max(ideal, measured))
            return std::abs(row - ideal);
        return std::numeric_limits<int>::max();
    }
};

struct Column {
    Stroke reference, measured, envelope, impulse;
    Excursion above, below;
    const matrix::ScopeTone* tone = nullptr;
    int reference_center = -1;
    unsigned labels = 0;
    float strength = 0, bracket_strength = -1;
    bool tip = false;
};

constexpr int minimum_columns_per_cycle = 6;
constexpr float reference_level = .78f;
constexpr Color background{12, 16, 22}, grid{45, 54, 64};
constexpr Color coherent_blue{108, 174, 255}, unreferenced_gray{177, 191, 207}, impulse_red{255, 107, 91};
constexpr Color measured_red{255, 78, 82};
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

Layout layout(unsigned height, bool staggered_labels = true) {
    const int lanes=staggered_labels&&height>=48?2:height>=24?1:0;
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

std::vector<Color> excursion_palette(int radius) {
    // Match the endpoints in the scope's grayscale conversion. Tone level
    // controls brightness separately and the measured edge stays prominent.
    constexpr Color amber{64, 39, 8}, red{107, 16, 12};
    const auto reference_amplitude = std::max(1.f, reference_level * radius);
    std::vector<Color> colors(2 * radius + 1);
    for (std::size_t row = 0; row < colors.size(); ++row) {
        const auto fraction = std::clamp((row / reference_amplitude - .12f) / .68f, 0.f, 1.f);
        colors[row] = blend(amber, red, fraction);
    }
    return colors;
}

void plot_excursion(Column& column, const Layout& bounds, float ideal, float measured) {
    const int expected_y = signal_row(reference_level * ideal, bounds);
    const int measured_y = signal_row(reference_level * measured, bounds);
    // Hide subpixel differences so a coherent symbol reads as one thin sine.
    if (std::abs(measured_y - expected_y) <= 1) return;
    const bool above = measured_y < expected_y;
    auto& excursion = above ? column.above : column.below;
    const bool extends = above ? measured_y < excursion.measured : measured_y > excursion.measured;
    if (excursion.measured < 0 || extends ||
        (measured_y == excursion.measured &&
         std::abs(measured_y - expected_y) > std::abs(excursion.measured - excursion.ideal)))
        excursion = {expected_y, measured_y};
}

struct ToneInterval {
    long double left, right, visible_left, visible_right;
    std::size_t measured_points;

    long double position(long double x) const {
        return (x - left) / (right - left);
    }
};

void plot_impulses(std::span<Column> columns, const matrix::ScopeTone& tone,
                   const ToneInterval& interval, const Layout& bounds) {
    const auto duration = tone.end_sample - tone.first_sample;
    for (const auto& impulse : tone.impulses) {
        if (!std::isfinite(impulse.crest) || impulse.crest <= 0 || impulse.sample_offset >= duration) continue;
        const auto position = (impulse.sample_offset + .5L) / duration;
        const auto x = std::lerp(interval.left, interval.right, position);
        if (x < std::max(0.L, interval.visible_left) || x >= interval.visible_right || x >= columns.size()) continue;
        const auto extent = std::max(1, static_cast<int>(bounds.radius * std::clamp(.5f + .05f * impulse.crest, .65f, 1.f)));
        columns[static_cast<std::size_t>(x)].impulse.add(bounds.center - extent, bounds.center + extent);
    }
}

struct VisibleTone {
    const matrix::ScopeTone* tone;
    ToneInterval interval;
    float strength;
};

std::size_t measured_points_through(const matrix::ScopeTone& tone, std::uint64_t end_sample) {
    if (!tone.if_sample_stride || tone.first_sample >= std::min(tone.end_sample, end_sample)) return 0;
    // A bin contributes only when its entire average precedes the cursor.
    const auto visible = std::min(tone.end_sample, end_sample) - tone.first_sample;
    const auto bins = std::views::iota(std::size_t{0}, tone.if_samples.size());
    const auto complete = std::ranges::partition_point(bins, [&](std::size_t i) {
        return tone.if_bin_end(i) <= visible;
    });
    return static_cast<std::size_t>(complete - bins.begin());
}

float typical_tone_level(const matrix::ScopeTone& tone, std::uint64_t end_sample) {
    std::array<float, 16> levels;
    const auto points = measured_points_through(tone, end_sample);
    const auto count = std::min(points, levels.size());
    auto end = levels.begin();
    // The complex magnitude avoids the real trace's zero crossings. A
    // median of the in-tone samples keeps brief bursts from setting its level.
    for (std::size_t i = 0; i < count; ++i) {
        const auto sample = (2 * i + 1) * points / (2 * count);
        const auto level = std::abs(tone.if_samples[sample]);
        if (std::isfinite(level)) *end++ = level;
    }
    if (end == levels.begin()) return 0;
    const auto middle = levels.begin() + (end - levels.begin()) / 2;
    std::nth_element(levels.begin(), middle, end);
    return *middle;
}

void plot_signal(std::span<Column> columns, const matrix::ScopeTone& tone,
                 const ToneInterval& interval, const Layout& bounds, float level, float strength) {
    const auto left = interval.left;
    const int first = static_cast<int>(std::floor(std::max(0.L, interval.visible_left)));
    const int end = std::min(static_cast<int>(columns.size()), static_cast<int>(std::ceil(interval.visible_right)));
    const bool has_reference = std::isfinite(tone.expected_phase);
    const auto correction = std::polar(1.f, tone.phase_correction);
    const auto duration = tone.end_sample - tone.first_sample;
    const auto start_cycles = tone.if_timebase.cycles_at(tone.first_sample);
    const auto period = tone.if_timebase.period_samples();
    const auto ideal_at = [&](long double offset) {
        const auto angle = 2 * std::numbers::pi_v<long double> * (start_cycles + offset / period);
        return static_cast<float>(std::cos(angle + tone.expected_phase));
    };
    const auto measured_at = [&](std::size_t index) {
        return (correction * tone.if_samples[index]).real() / level;
    };
    int previous = -1;
    for (int x = first; x < end; ++x) {
        const auto center = x + .5L;
        if (center < interval.visible_left || center >= interval.visible_right) continue;
        const auto pixel_left = interval.position(std::max(static_cast<long double>(x), interval.visible_left)) * duration;
        const auto pixel_right = interval.position(std::min(x + 1.L, interval.visible_right)) * duration;
        const auto offset = interval.position(center) * duration;
        auto& column = columns[x];
        // The tone covering the pixel center owns its trace. A measured
        // sample from the other side of a keyed phase change cannot join it.
        if (column.tone != &tone) {
            column.tone = &tone;
            column.strength = strength;
            column.reference = {};
            column.measured = {};
            column.above = {};
            column.below = {};
            column.reference_center = -1;
        }
        float ideal = 0;
        if (has_reference) {
            ideal = ideal_at(offset);
            column.reference_center = signal_row(reference_level * ideal, bounds);
            column.reference.add(signal_row(reference_level * ideal_at(pixel_left), bounds),
                                 signal_row(reference_level * ideal_at(pixel_right), bounds));
            column.reference.add(column.reference_center, column.reference_center);
        }
        // Do not hold amplitude beyond the first or last available center.
        // A flat extrapolation against the sine looks like a false excursion.
        if (!interval.measured_points) continue;
        const auto last = interval.measured_points - 1;
        if (offset < tone.if_sample_offset(0) || offset > tone.if_sample_offset(last)) continue;
        // Interpolate the already downmixed waveform at the pixel center.
        const auto nearest = std::min(static_cast<std::size_t>(offset / tone.if_sample_stride), last);
        const auto a = offset < tone.if_sample_offset(nearest) && nearest ? nearest - 1 : nearest;
        const auto b = std::min(a + 1, last);
        const auto center_a = tone.if_sample_offset(a), center_b = tone.if_sample_offset(b);
        const auto fraction = a == b ? 0.f : static_cast<float>(
            std::clamp((offset - center_a) / (center_b - center_a), 0.L, 1.L));
        const auto measured = interpolate(measured_at(a), measured_at(b), fraction);
        if (has_reference) {
            if (std::isfinite(measured)) plot_excursion(column, bounds, ideal, measured);
        } else {
            const int row = std::isfinite(measured) ? signal_row(reference_level * measured, bounds) : -1;
            connect(column.measured, previous, row);
        }
    }
    // More than one measured point can fall into the same resolved pixel.
    // Include each one at its own timestamp so a narrow peak survives.
    for (std::size_t i = 0; i < interval.measured_points; ++i) {
        const auto offset = tone.if_sample_offset(i);
        const auto x = std::lerp(left, interval.right, static_cast<long double>(offset) / duration);
        if (x < std::max(0.L, interval.visible_left) || x >= interval.visible_right) continue;
        const auto measured = measured_at(i);
        if (!std::isfinite(measured)) continue;
        auto& column = columns[static_cast<std::size_t>(x)];
        if (!column.tone) column.tone = &tone;
        if (column.tone != &tone) continue;
        if (has_reference) {
            plot_excursion(column, bounds, ideal_at(offset), measured);
        } else {
            const auto row = signal_row(reference_level * measured, bounds);
            column.measured.add(row, row);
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
        const auto first = static_cast<int>(std::floor(std::clamp(std::max(lo, interval.visible_left),
            0.L, static_cast<long double>(width))));
        const auto end = static_cast<int>(std::ceil(std::clamp(hi, 0.L, interval.visible_right)));
        for (int x = first; x < end; ++x)
            columns[x].envelope.add(signal_row(reference_level * level / peak, bounds),
                                    signal_row(-reference_level * level / peak, bounds));
    }
}

void plot_tone(std::vector<Column>& columns, const matrix::ScopeTone& tone, const ToneInterval& interval,
               const Layout& bounds, float peak, float strength, bool resolve_waveform) {
    const auto left = interval.visible_left;
    const int first = static_cast<int>(std::floor(std::max(0.L, left)));
    const int end = std::min(static_cast<int>(columns.size()), static_cast<int>(std::ceil(interval.visible_right)));
    if (first >= end) return;
    if (bounds.label_lanes) {
        const auto lane=static_cast<int>(tone.slot%static_cast<unsigned>(bounds.label_lanes));
        label_coherence(columns, first, end, tone.coherence, bounds.radius >= 12, lane);
    }
    for (int x = first; x < end; ++x) {
        auto& column = columns[x];
        column.bracket_strength = strength;
        column.tip |= (x == first && left >= 0) || (x == end - 1 && interval.right <= interval.visible_right);
    }
    // When the IF cannot be resolved, aggregate observed magnitude rather
    // than drawing an aliased reference.
    if (resolve_waveform)
        plot_signal(columns, tone, interval, bounds, peak, strength);
    else
        plot_envelope(columns, tone, interval, bounds, peak);
    plot_impulses(columns, tone, interval, bounds);
}

Color color_at(const Column& column, int y, const Layout& bounds, std::span<const Color> gradient) {
    constexpr Color dim_bracket{48, 57, 68}, bright_bracket{135, 152, 167}, label{218, 226, 234};
    if (y < 10 * bounds.label_lanes && (column.labels & (1U << y))) return label;
    if (bounds.bracket_y >= 0 && column.bracket_strength >= 0 &&
        (y == bounds.bracket_y || (column.tip && y > bounds.bracket_y && y < bounds.bracket_y + 4)))
        return blend(dim_bracket, bright_bracket, column.bracket_strength);
    if (column.impulse.covers(y)) return impulse_red;
    if (column.reference_center == y) return coherent_blue;
    if (y == column.above.measured || y == column.below.measured) return measured_red;
    const auto distance = std::min(column.above.distance_from_ideal(y), column.below.distance_from_ideal(y));
    // Fade weak excursions toward the background while keeping the same
    // brightest fill below the measured edge.
    if (distance != std::numeric_limits<int>::max())
        return blend(background, gradient[distance], column.strength * column.strength);
    if (column.reference.covers(y)) return coherent_blue;
    if (column.measured.covers(y)) return unreferenced_gray;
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

    Color color(int x, int y, std::span<const Color> gradient) const {
        if (x == left || y == 0 || y == bottom - 1 || x - left == static_cast<int>(columns.size()) - 1)
            return {84, 96, 108};
        return color_at(columns[x - left], y, bounds, gradient);
    }
};

void paint_rows(const BitmapRequest& request, const BitmapSink& sink, bool color_enabled,
                const std::vector<Column>& columns, const Layout& bounds, const ToneDetail& detail) {
    const auto width = std::min(request.damage.width, request.width - request.damage.x);
    const auto height = std::min(request.damage.height, request.height - request.damage.y);
    const auto format = request.monochrome ? PixelFormat::mono1 :
        color_enabled && request.supports_rgb24 ? PixelFormat::rgb24 : PixelFormat::gray8;
    const auto gradient = excursion_palette(bounds.radius);
    const auto detail_gradient = excursion_palette(detail.bounds.radius);
    std::vector<unsigned char> output(pixel_row_bytes(width, format));
    for (unsigned y = request.damage.y; y < request.damage.y + height; ++y) {
        std::fill(output.begin(), output.end(), 0);
        for (unsigned x = 0; x < width; ++x) {
            const auto absolute_x = static_cast<int>(request.damage.x + x);
            const auto absolute_y = static_cast<int>(y);
            const auto color = detail.contains(absolute_x, absolute_y) ?
                detail.color(absolute_x, absolute_y, detail_gradient) :
                color_at(columns[absolute_x], absolute_y, bounds, gradient);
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
                               unsigned requested_width, unsigned requested_height, bool allow_partial_end,
                               unsigned excerpt_zoom) {
    return BitmapSource([each_tone = std::move(each_tone), end_sample, window_samples, allow_partial_end, excerpt_zoom]
        (const BitmapRequest& request, const BitmapSink& sink, bool color_enabled) {
        constexpr unsigned maximum_dimension = 16384;
        if (request.width > maximum_dimension || request.height > maximum_dimension)
            throw std::invalid_argument("Matrix tone scope dimensions exceed the display bound");
        if (!request.damage.width || !request.damage.height ||
            request.damage.x >= request.width || request.damage.y >= request.height) return;

        auto bounds = layout(request.height);
        std::vector<Column> columns(request.width);
        ToneDetail detail;
        if (window_samples) {
            const auto first_sample = end_sample > window_samples ? end_sample - window_samples : 0;
            const auto resolve_waveform = [&](const matrix::ScopeTone& tone) {
                return static_cast<long double>(window_samples) * minimum_columns_per_cycle <=
                    static_cast<long double>(request.width) * tone.if_timebase.period_samples();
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
                return ToneInterval{left,right,left,visible_right,measured_points_through(tone,end)};
            };
            std::vector<VisibleTone> visible_tones;
            each_tone([&](const matrix::ScopeTone& tone, float strength) {
                if (!tone.if_timebase.spacing_samples || tone.first_sample >= std::min(tone.end_sample, end_sample) ||
                    (!allow_partial_end && tone.end_sample > end_sample) || tone.end_sample <= first_sample) return;
                visible_tones.push_back({&tone, interval(tone,end_sample,window_samples,request.width), strength});
            });

            // Lay out the measured intervals with empty columns between them.
            // Keep this layout as the cells grow under zoom, then restore the
            // time axis once it fits within a single excerpt. Switching as
            // soon as the cycles resolve could shrink a viewport-wide trace.
            const auto sub9_overview = [&](const matrix::ScopeTone& tone) {
                return tone.if_timebase.iq_rate == matrix::sub9_iq_rate_hz && !resolve_waveform(tone);
            };
            const auto has_excerpt_in_window = [&](const VisibleTone& visible) {
                return sub9_overview(*visible.tone) || visible.tone->first_sample >= first_sample;
            };
            const bool strip = columns.size() >= 2 * minimum_columns_per_cycle &&
                std::ranges::all_of(visible_tones, [&](const VisibleTone& visible) {
                    const auto& tone = *visible.tone;
                    return sub9_overview(tone) ||
                        (tone.sampled_excerpt && window_samples > tone.end_sample - tone.first_sample);
                }) && std::ranges::any_of(visible_tones, has_excerpt_in_window);
            if (strip) {
                constexpr std::size_t excerpt_width = 80, gap = 6;
                const auto width = columns.size();
                auto tone_width = std::min(excerpt_width, width);
                for (unsigned step = 0; step < excerpt_zoom && tone_width < width; ++step)
                    tone_width = std::min(tone_width * 2, width);
                const auto pitch = tone_width + gap;
                const auto capacity = (width + gap) / pitch;
                std::erase_if(visible_tones, [&](const VisibleTone& visible) { return !has_excerpt_in_window(visible); });
                std::ranges::sort(visible_tones, {}, [](const VisibleTone& visible) { return visible.tone->first_sample; });
                if (visible_tones.size() > capacity)
                    visible_tones.erase(visible_tones.begin(), visible_tones.end() - capacity);
                bounds = layout(request.height, false);
                for (std::size_t index = 0; index < visible_tones.size(); ++index) {
                    auto& visible = visible_tones[index];
                    const auto& tone = *visible.tone;
                    const auto display_left = static_cast<long double>(index * pitch);
                    const auto measured_end = std::min(tone.end_sample, end_sample);
                    auto& clip = visible.interval;
                    if (sub9_overview(tone) && !tone.sampled_excerpt) {
                        // Keep the measured tail at the real IF frequency. A
                        // full Sub9 visit can hold forty cycles, too many to
                        // resolve in one column strip at the word scale.
                        const auto excerpt_window = tone.if_timebase.spacing_samples;
                        const auto measured_span = measured_end - std::max(first_sample, tone.first_sample);
                        const auto omitted = excerpt_window - std::min<std::uint64_t>(measured_span, excerpt_window);
                        clip = interval(tone, measured_end, excerpt_window, static_cast<unsigned>(tone_width));
                        clip.left += display_left;
                        clip.right += display_left;
                        clip.visible_left = display_left + static_cast<long double>(omitted) * tone_width / excerpt_window;
                        clip.visible_right += display_left;
                    } else {
                        const auto fraction = static_cast<long double>(measured_end - tone.first_sample) /
                            (tone.end_sample - tone.first_sample);
                        clip.left = clip.visible_left = display_left;
                        clip.right = clip.left + tone_width;
                        clip.visible_right = std::lerp(clip.left, clip.right, fraction);
                    }
                }
            }

            std::vector<float> representative_levels;
            for (const auto& visible : visible_tones) {
                const auto points = visible.interval.measured_points;
                const auto count = std::min<std::size_t>(points,16);
                for (std::size_t i = 0; i < count; ++i) {
                    const auto sample = (2 * i + 1) * points / (2 * count);
                    const auto magnitude = std::abs(visible.tone->if_samples[sample]);
                    if (std::isfinite(magnitude)) representative_levels.push_back(magnitude);
                }
            }
            // One level for the whole view. A short fade or impulse should
            // remain local in the comparison, without scaling every tone.
            float scale = 1.e-20f;
            if (!representative_levels.empty()) {
                const auto quartile = representative_levels.begin() + representative_levels.size() * 3 / 4;
                std::nth_element(representative_levels.begin(),quartile,representative_levels.end());
                const auto level = *quartile > 0 ? *quartile : std::ranges::max(representative_levels);
                scale = std::max(scale,level);
            }
            const VisibleTone* newest = nullptr;
            for (const auto& visible : visible_tones) {
                plot_tone(columns,*visible.tone,visible.interval,bounds,scale,
                          visible.strength,strip || resolve_waveform(*visible.tone));
                if (!newest || visible.tone->end_sample > newest->tone->end_sample) newest = &visible;
            }
            const int width = static_cast<int>(request.width);
            const int detail_width = std::min(144, width / 3);
            if (!strip && newest && !resolve_waveform(*newest->tone) && bounds.label_lanes && detail_width >= 48) {
                detail.left = width - detail_width;
                detail.bottom = 10 * bounds.label_lanes;
                detail.bounds = {detail.bottom / 2, detail.bottom / 2 - 2, -1, 0};
                detail.columns.resize(detail_width);
                auto inset = std::span(detail.columns).subspan(2, detail.columns.size() - 4);
                // The detail spans two IF cycles, one nominal bin interval.
                const auto& tone = *newest->tone;
                const auto inset_window = tone.if_timebase.spacing_samples;
                const auto inset_end = std::min(tone.end_sample,end_sample);
                const auto visible = interval(tone,inset_end,inset_window,static_cast<unsigned>(inset.size()));
                plot_signal(inset,tone,visible,detail.bounds,scale,newest->strength);
                plot_impulses(inset,tone,visible,detail.bounds);
            }
        }
        paint_rows(request, sink, color_enabled, columns, bounds, detail);
    }, BitmapSampling::continuous, {requested_width, requested_height, 0, 0});
}

} // namespace

std::string scope_downmix_caption(const matrix::ScopeTimebase& timebase) {
    const auto hertz = timebase.frequency_hz();
    std::ostringstream text;
    if (hertz < 1.) text << std::setprecision(4) << hertz * 1000. << " mHz downmix";
    else text << std::fixed << std::setprecision(1) << hertz << " Hz downmix";
    return text.str();
}

std::string scope_duration_caption(double seconds, const matrix::ScopeTimebase& timebase) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(2);
    if (timebase.iq_rate == matrix::sub9_iq_rate_hz && seconds >= 3600.) text << seconds / 3600. << " h";
    else text << seconds << " s";
    return text.str();
}

BitmapSource tone_scope_source(std::vector<std::shared_ptr<const matrix::Receipt>> receipts,
                               std::uint64_t end_sample, std::uint64_t window_samples,
                               unsigned requested_width, unsigned requested_height, bool allow_partial_end,
                               unsigned excerpt_zoom) {
    return raster_tone_scope([receipts = std::move(receipts), end_sample, allow_partial_end](const auto& observe) {
        std::vector<float> levels;
        for (const auto& receipt : receipts) {
            if (!receipt || receipt->decision != matrix::Decision::data) continue;
            levels.clear();
            float strongest = 0;
            for (const auto& tone : receipt->scope_tones) {
                const auto level = tone.if_timebase.spacing_samples && (allow_partial_end || tone.end_sample <= end_sample) ?
                    typical_tone_level(tone, end_sample) : 0.f;
                levels.push_back(level);
                strongest = std::max(strongest, level);
            }
            // Compare to the strongest typical level in the scored word
            // through the cursor, including tones left of a zoomed view.
            for (std::size_t i = 0; i < levels.size(); ++i)
                observe(receipt->scope_tones[i], strongest > 0 ? levels[i] / strongest : 0.f);
        }
    }, end_sample, window_samples, requested_width, requested_height, allow_partial_end, excerpt_zoom);
}

BitmapSource transmit_tone_scope_source(std::vector<std::shared_ptr<const matrix::ScopeTone>> tones,
                                       std::uint64_t end_sample, std::uint64_t window_samples,
                                       unsigned requested_width, unsigned requested_height, bool allow_partial_end,
                                       unsigned excerpt_zoom) {
    return raster_tone_scope([tones = std::move(tones), end_sample](const auto& observe) {
        for (const auto& tone : tones)
            if (tone) observe(*tone, std::min(1.f, typical_tone_level(*tone, end_sample)));
    }, end_sample, window_samples, requested_width, requested_height, allow_partial_end, excerpt_zoom);
}

} // namespace datapump::gui::matrix_ui
