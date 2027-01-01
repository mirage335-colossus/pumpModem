#include "waterfall.hpp"
#include "tone_scope.hpp"
#include "../theme.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iomanip>
#include <limits>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace datapump::gui::matrix_ui {
namespace {
using namespace datapump;

constexpr unsigned maximum_dimension = 16384;
constexpr std::size_t row_columns = matrix::grid_positions;
constexpr double long_detector_min_db = -.5;
constexpr double long_detector_max_db = 3.;
constexpr std::pair<double, double> modeled_fft_range{-12., 18.};
constexpr std::pair<double, double> ordinary_spectrum_range{-3., 9.};
constexpr std::size_t minimum_narrow_spectrum_looks = 16;

struct CaptureBins {
    std::size_t begin, count;
    int first_bin;
};

CaptureBins capture_bins(const matrix::Profile& profile, std::size_t begin, std::size_t count,
                         double guard_hz = 0., bool include_carriers = false) {
    if (profile.sub9()) {
        constexpr auto half = std::size_t(matrix::cell_samples / 2);
        const auto guard = static_cast<std::size_t>(std::ceil(std::min(guard_hz / profile.bin_spacing_hz(), double(half))));
        const auto capture_begin = begin + (half + matrix::first_bin);
        const auto first = capture_begin - std::min(capture_begin, guard);
        const auto after = std::min<std::size_t>(matrix::cell_samples, capture_begin + count + guard);
        return {first, after - first, -static_cast<int>(half)};
    }
    constexpr auto half = std::size_t(matrix::cell_samples / 2);
    if (profile.wide_if_capture) {
        const auto radius = std::min(half - 1, static_cast<std::size_t>(profile.capture_iq_edge_hz() / profile.bin_spacing_hz()));
        return {half - radius, 2 * radius + 1, -static_cast<int>(half)};
    }
    const auto spacing = profile.bin_spacing_hz();
    const auto guard = static_cast<int>(std::ceil(std::min(guard_hz / spacing, double(half))));
    int low = std::max(matrix::first_bin, matrix::first_bin + static_cast<int>(begin) - guard);
    int high = std::min(matrix::first_bin + matrix::grid_positions - 1,
                        matrix::first_bin + static_cast<int>(begin + count - 1) + guard);
    if (include_carriers) {
        // The display includes the fixed pilots and the modulated Auxiliary
        // even before any signal has been observed. Allow for its sidebands.
        const auto frequencies = matrix::carrier_frequencies(profile);
        const auto center = profile.transmit_audio_center_hz();
        const auto carrier_low = std::min({frequencies.low_hz, frequencies.high_hz, frequencies.auxiliary_hz});
        const auto carrier_high = std::max({frequencies.low_hz, frequencies.high_hz, frequencies.auxiliary_hz});
        low = std::min(low, static_cast<int>(std::floor((carrier_low - center - 125.) / spacing)) - guard);
        high = std::max(high, static_cast<int>(std::ceil((carrier_high - center + 125.) / spacing)) + guard);
    }
    low = std::clamp(low, -static_cast<int>(half), static_cast<int>(half) - 1);
    high = std::clamp(high, low, static_cast<int>(half) - 1);
    return {static_cast<std::size_t>(low + static_cast<int>(half)), static_cast<std::size_t>(high - low + 1),
            -static_cast<int>(half)};
}

CaptureBins receive_bins(const matrix::Profile& profile, std::size_t begin, std::size_t count,
                         double guard_hz, std::size_t fft_samples, bool full_fft, bool include_carriers) {
    const auto coarse = capture_bins(profile, begin, count, guard_hz, include_carriers);
    if (!full_fft) return coarse;
    const auto factor = static_cast<int>(fft_samples / matrix::cell_samples);
    const auto first = -static_cast<int>(fft_samples / 2);
    const auto low = (coarse.first_bin + static_cast<int>(coarse.begin)) * factor;
    return {static_cast<std::size_t>(low - first), (coarse.count - 1) * factor + 1, first};
}

CaptureBins data_scale_bins(matrix::Profile profile, std::size_t begin, std::size_t count) {
    // Display the whole capture band, but estimate the noise floor and
    // adaptive contrast from the keyed DATA band. Wide IF and carrier guard
    // bins can contain much stronger pilots.
    profile.wide_if_capture=false;
    return capture_bins(profile,begin,count);
}

struct CarrierScaleExclusion {
    explicit CarrierScaleExclusion(const matrix::Profile& profile, bool visible)
        : frequencies(matrix::carrier_frequencies(profile)), center(profile.transmit_audio_center_hz()),
          spacing(profile.bin_spacing_hz()), enabled(visible && !profile.sub9()) {}
    bool contains(std::size_t fft_bin) const {
        if (!enabled) return false;
        const auto hz=center+(static_cast<int>(fft_bin)-matrix::cell_samples/2)*spacing;
        const auto pilot_guard=std::max(25.,2*spacing);
        const auto auxiliary_guard=125.+spacing;
        return std::abs(hz-frequencies.low_hz)<=pilot_guard ||
               std::abs(hz-frequencies.high_hz)<=pilot_guard ||
               std::abs(hz-frequencies.auxiliary_hz)<=auxiliary_guard;
    }
    matrix::CarrierFrequencies frequencies;
    double center, spacing;
    bool enabled;
};

std::span<const float> capture_power(const matrix::CaptureRow& capture, const matrix::Profile& /*profile*/) {
    return capture.wide_power_db.size() == matrix::cell_samples ?
        std::span<const float>(capture.wide_power_db) : std::span<const float>(capture.power_db);
}

struct Color {
    unsigned char red, green, blue;
};

constexpr Color waterfall_background{12, 16, 22};
constexpr Color waterfall_grid{31, 39, 48};
constexpr Color waterfall_cursor{175, 150, 85};
constexpr Color admitted_tone{216, 191, 112};
constexpr Color rejected_tone{123, 111, 87};

constexpr auto waterfall_palette = [] {
    constexpr std::array<Color, 5> stops{{
        {8, 17, 36}, {21, 48, 104}, {53, 99, 179}, {113, 165, 231}, {255, 255, 255}
    }};
    constexpr std::size_t last = 255;
    std::array<Color, last + 1> colors{};
    for (std::size_t i = 0; i < colors.size(); ++i) {
        const auto scaled = i * (stops.size() - 1);
        const auto segment = std::min(scaled / last, stops.size() - 2);
        const auto offset = scaled - segment * last;
        const auto channel = [offset](unsigned low, unsigned high) {
            return static_cast<unsigned char>((low * (last - offset) + high * offset) / last);
        };
        const auto low = stops[segment], high = stops[segment + 1];
        colors[i] = {channel(low.red, high.red), channel(low.green, high.green),
                     channel(low.blue, high.blue)};
    }
    return colors;
}();

Color level_color(double level) {
    const auto t = level > 0. ? std::min(level, 1.) : 0.;
    return waterfall_palette[static_cast<std::size_t>(t * (waterfall_palette.size() - 1))];
}

Color empty_waterfall_color(std::size_t column) {
    return column % 64 == 0 ? waterfall_grid : waterfall_background;
}

// The raster samples bins with floor(pixel * bins / pixels). Its exact
// inverse edges use ceiling, so compressed or off-screen bins stay unmarked.
unsigned bin_edge(std::size_t bin, std::size_t bins, unsigned pixels) {
    return static_cast<unsigned>((std::uint64_t{bin} * pixels + bins - 1) / bins);
}

struct ToneFootprint {
    unsigned first = 0, end = 0;

    bool contains(unsigned x) const { return x >= first && x < end; }
    bool beside(unsigned x) const { return first < end && (x + 1 == first || x == end); }
};

ToneFootprint tone_footprint(int position, std::size_t begin, std::size_t count, unsigned width) {
    if (position < static_cast<int>(begin) || position >= static_cast<int>(begin + count))
        return {};
    const auto bin = static_cast<std::size_t>(position) - begin;
    return {bin_edge(bin, count, width), bin_edge(bin + 1, count, width)};
}

ToneFootprint spectrum_tone_footprint(int position, const CaptureBins& bins, unsigned width) {
    if (bins.count <= width) return tone_footprint(position, bins.begin, bins.count, width);
    if (position < static_cast<int>(bins.begin) || position >= static_cast<int>(bins.begin + bins.count))
        return {};
    const auto x = bin_edge(static_cast<std::size_t>(position) - bins.begin + 1, bins.count, width) - 1;
    return {x, x + 1};
}

bool on_tone_bracket(unsigned y, unsigned first, unsigned end) {
    const auto length = std::min(3U, end - first);
    const auto top = first + (end - first - length) / 2;
    return y >= top && y < top + length;
}

bool on_tone_bracket(unsigned y, std::size_t row, std::size_t rows, unsigned height) {
    return on_tone_bracket(y, bin_edge(row, rows, height), bin_edge(row + 1, rows, height));
}

bool on_waterfall_cursor(unsigned x, unsigned width, ToneFootprint tone) {
    const auto length = std::min(3U, width / 12);
    return (x < length || x >= width - length) && !tone.contains(x) && !tone.beside(x);
}

float row_value(const matrix::DetectorRow& row, WaterfallView view, unsigned position) {
    if (position >= row_columns) return std::numeric_limits<float>::quiet_NaN();
    switch (view) {
    case WaterfallView::detector:
        return row.power_db[position];
    case WaterfallView::evidence:
        return row.evidence[position];
    case WaterfallView::fft_power:
    case WaterfallView::receive_spectrum:
        break;
    }
    return std::numeric_limits<float>::quiet_NaN();
}

double normalized_value(float value, WaterfallView view, bool long_hold = false) {
    if (!std::isfinite(value)) return 0.;
    if (view == WaterfallView::evidence)
        return std::clamp(static_cast<double>(value), 0., 1.);
    // Keep faint contrast visible above the normalized background at 0 dB.
    // Reserve white for approximately twice that mean total bin power.
    if (long_hold) return std::clamp((value - long_detector_min_db) /
        (long_detector_max_db - long_detector_min_db), 0., 1.);
    return std::clamp((static_cast<double>(value) + 12.) / 30., 0., 1.);
}

double normalized_live_power(float value) {
    // Raw audio FFT levels are dBFS (usually well below the detector's
    // normalized scoring range), so keep a fixed readable -100 to -20 dBFS
    // scale instead of stretching each row independently.
    if (!std::isfinite(value)) return 0.;
    return std::clamp((static_cast<double>(value) + 100.) / 80., 0., 1.);
}

std::pair<double, double> relative_spectrum_range(bool averaged, bool sub9) {
    if (averaged && sub9) return {-5., 10.};
    if (averaged) return {-1., 3.};
    return ordinary_spectrum_range;
}

double normalized_spectrum_power(float level, bool noise_relative, std::pair<double, double> range,
                                 std::optional<double> ceiling_db) {
    if (!noise_relative) return normalized_live_power(level);
    if (!std::isfinite(level)) return 0.;
    // An extended scale keeps the same palette below the original midpoint.
    // The upper half separates the tone peaks from their measured leakage.
    const auto midpoint = (range.first + range.second) / 2.;
    if (ceiling_db && level > midpoint)
        return .5 + .5 * (level - midpoint) / (*ceiling_db - midpoint);
    return (static_cast<double>(level) - range.first) / (range.second - range.first);
}

const matrix::DetectorTrack* branch_for_track(const matrix::Receipt& receipt, WaterfallTrack track) {
    if (track == WaterfallTrack::automatic) return nullptr;
    const auto wants_coherent = track == WaterfallTrack::coherent_maximum;
    if ((receipt.coherent_window != 0 || receipt.statistical) == wants_coherent) return nullptr;
    if (receipt.alternate && ((receipt.alternate->coherent_window != 0 || receipt.alternate->statistical) == wants_coherent))
        return &*receipt.alternate;
    return nullptr;
}

std::span<const matrix::DetectorRow> rows_for_track(const matrix::Receipt& receipt, WaterfallTrack track) {
    if (track == WaterfallTrack::automatic) return receipt.detector;
    if ((receipt.coherent_window != 0 || receipt.statistical) == (track == WaterfallTrack::coherent_maximum))
        return receipt.detector;
    if (receipt.alternate &&
        ((receipt.alternate->coherent_window != 0 || receipt.alternate->statistical) ==
          (track == WaterfallTrack::coherent_maximum)))
        return receipt.alternate->rows;
    return {};
}

bool receipt_is_data(const matrix::Receipt& receipt) {
    return receipt.decision == matrix::Decision::data;
}

int capture_tone_position(int position, const matrix::Receipt& receipt, const matrix::DetectorTrack* branch,
                          const matrix::Profile& profile, int first_bin, std::uint64_t sample,
                          std::size_t fft_samples = matrix::cell_samples) {
    // The detector's corrected bin is not a physical FFT bin. Stationary
    // and affine fits can be mapped at the observed time. A long trajectory
    // uses piecewise search offsets that these display receipts do not carry.
    if (position < 0 || receipt.section_tracked_carrier || receipt.carrier_wander_hz != 0 ||
        (profile.long_tone_energy() && receipt.drift_hz_per_second != 0)) return -1;
    const auto start = branch ? branch->first_sample : receipt.score_first_sample;
    const auto age = static_cast<long double>(sample) - start + (branch ? 0 : receipt.missing_prefix_samples);
    const auto elapsed = static_cast<double>(age / profile.iq_rate_hz());
    const bool returned = !branch && receipt.carrier_restart_tone &&
        age >= profile.tone_offset(receipt.carrier_restart_tone,receipt.ordinal);
    const auto carrier = branch ? branch->carrier_hz : returned ? receipt.carrier_after_restart_hz : receipt.carrier_hz;
    const auto drift = branch ? branch->drift_hz_per_second : receipt.drift_hz_per_second;
    const auto clock = branch ? branch->clock_ppm : receipt.clock_ppm;
    const auto offset = profile.position_hz(static_cast<std::size_t>(position));
    const auto physical = (offset + carrier) * (1. + clock * 1.e-6) + drift * elapsed;
    const auto corrected = (physical + receipt.receive_audio_center_hz - profile.receive_audio_center_hz()) *
        fft_samples / profile.iq_rate_hz() - first_bin;
    const auto columns = first_bin == matrix::first_bin ? matrix::grid_positions : fft_samples;
    if (!(corrected > -.5 && corrected < columns - .5)) return -1;
    return static_cast<int>(std::lround(corrected));
}

std::string number(double value, int decimals = 2) {
    if (!std::isfinite(value)) return "unavailable";
    std::ostringstream output;
    output << std::fixed << std::setprecision(decimals) << value;
    return output.str();
}

const char* decision_name(matrix::Decision decision) {
    switch (decision) {
    case matrix::Decision::data: return "DATA accepted";
    case matrix::Decision::quiet: return "Scored absence";
    case matrix::Decision::uncertain: return "Uncertain";
    case matrix::Decision::complete: return "Message complete";
    }
    return "Unavailable";
}

struct IQChunk {
    std::shared_ptr<const void> owner;
    const matrix::Sample* samples = nullptr;
    std::size_t count = 0;
    std::uint64_t first_sample = 0;
    bool gap_before = false;
};

BitmapSource iq_overview_source(std::vector<IQChunk> chunks, std::uint64_t first_sample,
                                std::uint64_t end_sample, std::uint64_t window_samples, unsigned requested_width,
                                unsigned requested_height,
                                std::vector<std::shared_ptr<const matrix::Receipt>> recorded = {},
                                std::vector<IQSummaryBucket> summaries = {}) {
    return BitmapSource([chunks=std::move(chunks),first_sample,end_sample,window_samples,recorded=std::move(recorded),
                         summaries=std::move(summaries)]
        (const BitmapRequest& request,const BitmapSink& sink,bool color_enabled) {
        if(!request.width||!request.height||!request.damage.width||!request.damage.height||!window_samples)return;
        if(request.width>maximum_dimension||request.height>maximum_dimension)
            throw std::invalid_argument("Matrix IQ overview dimensions exceed the display bound");
        if(request.damage.x>=request.width||request.damage.y>=request.height)return;
        const auto width=std::min(request.damage.width,request.width-request.damage.x);
        const auto height=std::min(request.damage.height,request.height-request.damage.y);
        const auto format=request.monochrome?PixelFormat::mono1:
            color_enabled&&request.supports_rgb24?PixelFormat::rgb24:PixelFormat::gray8;
        std::vector<matrix::Receipt::ScopeBin> envelope(request.width);
        std::vector<bool> gaps(request.width);
        float peak=0;
        // Work backward from the right edge. Early captures leave unused space
        // on the left even when a full window would begin before sample zero.
        const auto pixel_numerator=[&](std::uint64_t sample) {
            return (window_samples-(end_sample-sample))*request.width;
        };
        const auto add_summary=[&](const IQSummaryBucket& bucket) {
            const auto clipped_first=std::max(first_sample,bucket.first_sample);
            const auto clipped_end=std::min(end_sample,bucket.first_sample+bucket.sample_count);
            if(clipped_end<=clipped_first)return;
            const auto x0=pixel_numerator(clipped_first)/window_samples;
            const auto x1=(pixel_numerator(clipped_end)+window_samples-1)/window_samples;
            const auto& bin=bucket.envelope;
            for(auto x=x0;x<x1;++x) {
                auto& e=envelope[x];
                e.i_min=std::min(e.i_min,bin.i_min);e.i_max=std::max(e.i_max,bin.i_max);
                e.q_min=std::min(e.q_min,bin.q_min);e.q_max=std::max(e.q_max,bin.q_max);
            }
            if(bucket.gap_before&&bucket.first_sample>=first_sample)gaps[x0]=true;
            if(std::isfinite(bin.i_min))peak=std::max(peak,std::abs(bin.i_min));
            if(std::isfinite(bin.i_max))peak=std::max(peak,std::abs(bin.i_max));
            if(std::isfinite(bin.q_min))peak=std::max(peak,std::abs(bin.q_min));
            if(std::isfinite(bin.q_max))peak=std::max(peak,std::abs(bin.q_max));
        };
        for(const auto& receipt:recorded) {
            const auto bin_count=receipt->scope_iq.size();
            for(std::size_t index=0;index<bin_count;++index) {
                const auto first=receipt->scope_sample_count*index/bin_count;
                const auto end=receipt->scope_sample_count*(index+1)/bin_count;
                // A recorded extrema bin cannot be split into observed and
                // later samples when the inspection cursor falls inside it.
                if(receipt->scope_first_sample+end>end_sample)break;
                add_summary({receipt->scope_first_sample+first,end-first,receipt->scope_iq[index]});
            }
        }
        if(recorded.empty()) {
            for(const auto& bucket:summaries)add_summary(bucket);
            for(const auto& chunk:chunks) {
                if(chunk.gap_before&&chunk.first_sample>=first_sample&&chunk.first_sample<end_sample)
                    gaps[pixel_numerator(chunk.first_sample)/window_samples]=true;
                for(std::size_t i=0;i<chunk.count;++i) {
                    const auto sample_index=chunk.first_sample+i;
                    if(sample_index<first_sample||sample_index>=end_sample)continue;
                    const auto& sample=chunk.samples[i];
                    const bool valid_i=std::isfinite(sample.real()), valid_q=std::isfinite(sample.imag());
                    if(valid_i)peak=std::max(peak,std::abs(sample.real()));
                    if(valid_q)peak=std::max(peak,std::abs(sample.imag()));
                    const auto start=pixel_numerator(sample_index)/window_samples;
                    const auto stop=window_samples<request.width?
                        (pixel_numerator(sample_index+1)+window_samples-1)/window_samples:start+1;
                    for(auto x=start;x<stop;++x) {
                        auto& e=envelope[x];
                        if(valid_i) {
                            e.i_min=std::min(e.i_min,sample.real());e.i_max=std::max(e.i_max,sample.real());
                        }
                        if(valid_q) {
                            e.q_min=std::min(e.q_min,sample.imag());e.q_max=std::max(e.q_max,sample.imag());
                        }
                    }
                }
            }
        }
        const auto scale=std::max(peak,1e-6f);
        const auto center=static_cast<int>(request.height/2);
        const auto amplitude=std::max(1,static_cast<int>(request.height*.42));
        const auto map_y=[&](float v){return center-static_cast<int>(std::lround(v/scale*amplitude));};
        struct C { unsigned char r,g,b; };
        const C bg{12,16,22},grid{45,54,64},ic{144,200,152},qc{224,196,128},gap{180,105,83};
        std::vector<unsigned char> output(pixel_row_bytes(width,format));
        for(unsigned y=request.damage.y;y<request.damage.y+height;++y) {
            std::fill(output.begin(),output.end(),0);
            for(unsigned lx=0;lx<width;++lx) {
                const auto x=request.damage.x+lx;
                C c=(y==static_cast<unsigned>(center)||x%std::max(1U,request.width/8)==0)?grid:bg;
                const auto& e=envelope[x];
                if(std::isfinite(e.i_min)) {
                    const auto i0=map_y(e.i_max),i1=map_y(e.i_min);
                    if(static_cast<int>(y)>=std::min(i0,i1)&&static_cast<int>(y)<=std::max(i0,i1))c=ic;
                }
                if(std::isfinite(e.q_min)) {
                    const auto q0=map_y(e.q_max),q1=map_y(e.q_min);
                    if(static_cast<int>(y)>=std::min(q0,q1)&&static_cast<int>(y)<=std::max(q0,q1))c=qc;
                }
                if(gaps[x]&&y%4<2)c=gap;
                if(format==PixelFormat::rgb24){output[3*lx]=c.r;output[3*lx+1]=c.g;output[3*lx+2]=c.b;}
                else if(format==PixelFormat::gray8)output[lx]=static_cast<unsigned char>((77U*c.r+150U*c.g+29U*c.b)/256U);
                else {const unsigned lum=(77U*c.r+150U*c.g+29U*c.b)/256U;if(lum>=((y%4)*4+(x%4))*16+8)output[lx/8]|=static_cast<unsigned char>(0x80U>>(lx%8));}
            }
            sink(request.damage.x,y,{width,1,output.size(),format,output.data()});
        }
    },BitmapSampling::continuous,{requested_width,requested_height,0,0});
}
// Detector rows and scope slots keep their logical indices. Within a lane
// the rounds arrive in order, but each depth and lane has its own permutation.
std::size_t chronological_row(const matrix::Receipt& receipt,std::size_t count,std::size_t index) {
    if(!receipt.mfsk_lane||receipt.mfsk_depth<2||
       receipt.mfsk_depth>matrix::Profile::mfsk_max_message_words||
       *receipt.mfsk_lane>=receipt.mfsk_depth)return index;
    // Only one lane is being viewed. Avoid a quadratic table of every
    // possible width even when both stations agreed a very long span.
    std::array<unsigned char,matrix::symbols> visits{};
    for(unsigned i=0;i<matrix::symbols;++i)
        visits[matrix::Profile::mfsk_visit(receipt.mfsk_depth,i,*receipt.mfsk_lane)]=static_cast<unsigned char>(i);
    // When the detector retains a suffix, the initial round contains only
    // its final logical slots. Walk those slots in physical order.
    const auto partial=count%matrix::symbols;
    if(index<partial) {
        const auto skipped=matrix::symbols-partial;
        for(auto slot:visits)if(slot>=skipped) {
            if(!index)return slot-skipped;
            --index;
        }
    }
    const auto visit=(index-partial)%matrix::symbols;
    return index-visit+visits[visit];
}

std::pair<std::uint64_t,std::uint64_t> tone_interval(std::uint64_t first,double ppm,std::size_t rows,
        std::size_t index,const std::optional<matrix::Profile>& profile,const matrix::Receipt& receipt,
        std::uint64_t missing_prefix_samples) {
    const auto scale=1.+ppm*1.e-6;
    if(!std::isfinite(scale)||scale<=0.)return {};
    const bool has_tones=profile&&rows<=profile->tone_count();
    const auto slot=has_tones?profile->tone_count()-rows+index:index;
    const auto offset=!has_tones?index*matrix::cell_samples:
        receipt.mfsk_lane?profile->mfsk_interleaved_tone(*receipt.mfsk_lane,slot,receipt.mfsk_depth)*profile->tone_samples():
        profile->tone_offset(slot,receipt.ordinal);
    const auto samples=has_tones?profile->tone_samples():matrix::cell_samples;
    // Projection reads at branch_start + nominal_offset / scale. A pixel
    // depicts integer samples in that half-open physical aperture.
    const auto physical=[&](std::size_t nominal) {
        const auto distance=static_cast<std::uint64_t>(std::ceil(static_cast<double>(nominal)/scale));
        return first+(distance-std::min(distance,missing_prefix_samples));
    };
    return {physical(offset),physical(offset+samples)};
}

const matrix::ScopeTone* last_visible_tone(const matrix::Receipt& receipt,
        std::uint64_t first,std::uint64_t end,bool partial) {
    const auto& tones=receipt.scope_tones;
    if(receipt.mfsk_lane) {
        // Missing visits can leave the scope sparse. Its slot order is
        // distinct from chronological order in an interleaved receipt.
        const matrix::ScopeTone* latest=nullptr;
        for(const auto& tone:tones)
            if(tone.end_sample>first&&(partial?tone.first_sample<end:tone.end_sample<=end)&&
               (!latest||tone.end_sample>latest->end_sample))latest=&tone;
        return latest;
    }
    const auto after=partial?std::ranges::lower_bound(tones,end,{},&matrix::ScopeTone::first_sample):
        std::ranges::upper_bound(tones,end,{},&matrix::ScopeTone::end_sample);
    return after==tones.begin()||(after-1)->end_sample<=first?nullptr:&*(after-1);
}
}

void Waterfall::push(std::shared_ptr<const matrix::Receipt> receipt) {
    if (!receipt) return;
    if (replay_through_ && (!receipt->detector.empty() || !receipt->scope_tones.empty())) {
        replay_receipts_.push_back(receipt);
        if (replay_receipts_.size() > history_capacity) replay_receipts_.pop_front();
    }
    if (receipt->detector.empty()) return;
    // Scored detector rows annotate the already visible capture timeline at
    // their original sample positions; the raw spectrum remains untouched.
    if (!live_rows_.empty()) {
        for (std::size_t time = 0; time < receipt->detector.size(); ++time) {
            const auto index=chronological_row(*receipt,receipt->detector.size(),time);
            const auto [first,last]=row_interval({receipt,index});
            if (last <= first) continue;
            auto found=std::lower_bound(live_rows_.begin(),live_rows_.end(),first,
                [](const LiveRow& row,std::uint64_t sample) {
                    return row.capture->first_sample+row.capture->sample_count<=sample;
                });
            for(;found!=live_rows_.end()&&found->capture->first_sample<last;++found) {
                // A capture can span several visits, even across a lane
                // boundary. Keep its latest physical observation.
                if(receipt->mfsk_lane&&found->receipt&&found->receipt!=receipt&&
                   row_interval({found->receipt,found->detector_index}).first>first)continue;
                found->receipt = receipt;
                found->detector_index = index;
            }
        }
    }
    const auto capacity = observation_capacity();
    const auto append_start = receipt->detector.size() > capacity ? receipt->detector.size() - capacity : 0;
    const auto available = receipt->detector.size() - append_start;
    const auto primary = receipt;
    const auto previous_size=rows_.size();
    rows_.reserve(std::min(capacity, rows_.size() + available));
    for (std::size_t index = append_start; index < receipt->detector.size(); ++index) {
        RowRef ref{primary, chronological_row(*receipt,receipt->detector.size(),index)};
        if (receipt->missing_prefix_samples && row_interval(ref).second <= receipt->score_first_sample) continue;
        rows_.push_back(std::move(ref));
    }
    const auto appended = rows_.size() - previous_size;
    // Lanes are committed in logical order. Merge in capture order before
    // trimming so a late lane cannot evict the end of an earlier lane.
    if(receipt->mfsk_lane&&*receipt->mfsk_lane&&profile_) {
        const auto middle=rows_.begin()+static_cast<std::ptrdiff_t>(previous_size);
        auto begin=middle;
        while(begin!=rows_.begin()&&(begin-1)->receipt->mfsk_lane&&
              (begin-1)->receipt->score_first_sample+profile_->block_samples()>=receipt->score_first_sample)--begin;
        std::inplace_merge(begin,middle,rows_.end(),[&](const RowRef& a,const RowRef& b) {
            return row_interval(a).first<row_interval(b).first;
        });
    }
    const auto excess = rows_.size() > capacity ? rows_.size() - capacity : 0;
    if (excess) {
        const auto retained = rows_.begin() + static_cast<std::ptrdiff_t>(excess);
        if (!replay_through_ && live_seek_ && live_seek_->sampled_excerpt &&
            std::ranges::any_of(rows_.begin(), retained, [&](const RowRef& row) {
                return row.receipt == live_seek_->data.receipt && row.index == live_seek_->data.index;
            })) live_seek_.reset();
        rows_.erase(rows_.begin(), retained);
    }
    if (!live_rows_.empty()) {
        // The live capture timeline owns selection while present.
    } else if (follow_) selected_row_ = 0;
    else {
        const auto selected_after_append = selected_row_ + appended;
        selected_row_ = rows_.empty() ? 0 : std::min(selected_after_append, rows_.size() - 1);
    }
}

void Waterfall::configure_profile(const matrix::Profile& profile, double carrier_guard_hz, bool averaged_replay,
                                  double carrier_slew_hz_per_second) {
    profile_ = profile;
    carrier_guard_hz_ = std::isfinite(carrier_guard_hz) ? std::max(0., carrier_guard_hz) : 0.;
    averaged_replay_ = averaged_replay;
    set_zoom(zoom_);
    position_begin_ = profile.position_begin();
    // The spectrum includes the FFT bins between the keyed tone positions.
    position_count_ = profile.position_extent();
    explicit_position_range_ = false;
    live_spectrum_look_limit_ = 0;
    if (!averaged_replay && !profile.sub9() && profile.long_tone_energy()) {
        live_spectrum_look_limit_ = std::min<std::size_t>(256, profile.cells_per_tone / 4);
        if (std::isfinite(carrier_slew_hz_per_second) && carrier_slew_hz_per_second > 0.) {
            const auto cell_seconds = matrix::cell_samples / profile.iq_rate_hz();
            const auto half_bin_looks = profile.bin_spacing_hz() / (2. * carrier_slew_hz_per_second * cell_seconds);
            live_spectrum_look_limit_ = static_cast<std::size_t>(std::min<double>(live_spectrum_look_limit_, half_bin_looks));
        }
    }
    for (auto& row : live_rows_) row.spectrum_average.reset();
    reset_iq_summary();
    const auto target=static_cast<std::uint64_t>(normal_scope_window_samples());
    live_iq_summary_enabled_=target>std::uint64_t(history_capacity)*matrix::cell_samples;
    if(!live_iq_summary_enabled_)return;
    constexpr std::uint64_t target_bins=1536;
    live_iq_summary_bucket_samples_=std::max<std::uint64_t>(matrix::cell_samples,
        ((target+target_bins*matrix::cell_samples-1)/(target_bins*matrix::cell_samples))*matrix::cell_samples);
    const auto retained=target+std::uint64_t(history_capacity)*matrix::cell_samples+
        live_iq_summary_bucket_samples_;
    live_iq_summary_capacity_=static_cast<std::size_t>((retained+live_iq_summary_bucket_samples_-1)/
        live_iq_summary_bucket_samples_)+2;
    for(const auto& row:live_rows_)append_iq_summary(*row.capture);
}

void Waterfall::calibrate_live_spectrum(LiveRow& row, std::span<const LiveRow> preceding) const {
    row.live_bin_noise_db.reset();
    row.live_spectrum_ceiling_db.reset();
    row.spectrum_average.reset();
    const auto& capture = *row.capture;
    if (replay_through_ || averaged_replay_ || capture.noise_reference_db) return;
    const auto profile = profile_.value_or(matrix::Profile{});
    const auto bins = data_scale_bins(profile, position_begin_, position_count_);
    const auto power = capture_power(capture, profile);
    if (power.size() < bins.begin + bins.count) return;
    const CarrierScaleExclusion carriers(profile, carrier_band_visible_ && !explicit_position_range_);
    std::array<float, matrix::cell_samples> reference;
    auto count = std::size_t{0};
    auto peak = -std::numeric_limits<float>::infinity();
    for (std::size_t index=bins.begin;index<bins.begin+bins.count;++index) {
        if(carriers.contains(index))continue;
        const auto bin=power[index];
        if (!std::isfinite(bin)) continue;
        reference[count++] = bin;
        peak = std::max(peak, bin);
    }
    if (!count) return;
    const auto median = reference.begin() + count / 2;
    std::nth_element(reference.begin(), median, reference.begin() + count);
    // A complex Gaussian FFT bin has exponential power. Relate its median
    // to mean power and normalize partial rows to a common FFT length first.
    if (*median <= -230.f) return;
    const auto length_adjustment = 10.f * std::log10(float(capture.sample_count) / matrix::cell_samples);
    const auto floor_db = *median - 10.f * std::log10(std::numbers::ln2_v<float>) + length_adjustment;
    const auto* previous = preceding.empty() ? nullptr : &preceding.back();
    const bool contiguous = previous && !capture.gap_before &&
        capture.first_sample == previous->capture->first_sample + previous->capture->sample_count;
    const auto old_floor = contiguous ? previous->live_bin_noise_db : std::nullopt;
    const auto row_seconds = double(capture.sample_count) / iq_rate();
    // Follow a falling floor sooner so a loud interval cannot mask the next
    // weak traces after the input quiets down.
    const auto floor_seconds = old_floor && floor_db < *old_floor ? .5 : 2.;
    const auto weight = -std::expm1(-row_seconds / floor_seconds);
    row.live_bin_noise_db = old_floor ? std::lerp(*old_floor, floor_db, weight) : floor_db;
    if (profile.sub9()) return;

    // Lift the high end as soon as a strong signal arrives. Release it in
    // capture time so the response is independent of FFT rate or GUI redraws.
    const auto noise = *row.live_bin_noise_db - length_adjustment;
    const auto peak_above_noise = double(peak) - noise;
    constexpr double headroom_db = 3.;
    constexpr double release_db_per_second = 24.;
    const auto old_ceiling = contiguous ? previous->live_spectrum_ceiling_db : std::nullopt;
    auto target = ordinary_spectrum_range.second;
    if (peak_above_noise > modeled_fft_range.second) {
        const auto white_at = noise + ordinary_spectrum_range.second;
        const auto saturated = std::count_if(reference.begin(), reference.begin() + count,
            [white_at](float power_db) { return power_db > white_at; });
        // A sparse line can use white without compressing other tones.
        if (static_cast<std::size_t>(saturated) >= std::max<std::size_t>(2, (count + 9) / 10))
            target = peak_above_noise + headroom_db;
    }
    const auto ceiling = std::max(target, old_ceiling.value_or(target) - release_db_per_second * row_seconds);
    if (ceiling > ordinary_spectrum_range.second) row.live_spectrum_ceiling_db = ceiling;
    if (live_spectrum_look_limit_ > 1 && capture.sample_count == matrix::cell_samples &&
        target == ordinary_spectrum_range.second)
        average_live_spectrum(row, preceding, contiguous);
}

void Waterfall::average_live_spectrum(LiveRow& row, std::span<const LiveRow> preceding, bool contiguous) const {
    const auto& profile = *profile_;
    const auto limit = live_spectrum_look_limit_;
    const auto power = capture_power(*row.capture, profile);
    const auto expected_bins = std::size_t(matrix::cell_samples);
    if (power.size() != expected_bins) return;
    auto* last = contiguous ? preceding.back().spectrum_average.get() : nullptr;
    // Replacing an early retained row may leave fewer available inputs than
    // its predecessor's average used before scrollback removed older cells.
    if (last && (last->looks > limit || last->looks > preceding.size() || last->power_sum.size() != power.size()))
        last = nullptr;
    const auto full = last && last->looks == limit;
    const auto* expired = full ? &preceding[preceding.size() - limit] : nullptr;
    const auto expired_power = expired ? capture_power(*expired->capture, profile) : std::span<const float>{};
    auto average = std::make_shared<LiveSpectrumAverage>();
    average->looks = last ? std::min(limit, last->looks + 1) : 1;
    average->power_sum.resize(power.size());
    average->relative_power_db.resize(power.size());
    // Sum calibrated linear powers. Keep one causal estimate on this row's
    // time interval even though contributing apertures precede it.
    const auto ratio = [](float power_db, float noise_db) {
        return std::isfinite(power_db) ? std::pow(10., (double(power_db) - noise_db) / 10.) : 0.;
    };
    for (std::size_t bin = 0; bin < power.size(); ++bin) {
        auto sum = (last ? last->power_sum[bin] : 0.) + ratio(power[bin], *row.live_bin_noise_db);
        if (expired) sum -= ratio(expired_power[bin], *expired->live_bin_noise_db);
        sum = std::max(0., sum);
        average->power_sum[bin] = sum;
        average->relative_power_db[bin] = sum > 0. ? float(10. * std::log10(sum / average->looks)) :
            -std::numeric_limits<float>::infinity();
    }
    row.spectrum_average = std::move(average);
}

std::optional<Waterfall::SpectrumRef> Waterfall::receive_spectrum(const LiveRow& row) const {
    const auto& capture = *row.capture;
    const auto end = capture.first_sample + capture.sample_count;
    if (averaged_replay_) {
        const auto& summary = capture.averaged_spectrum;
        if (!summary || !summary->looks || summary->first_sample >= end ||
            summary->fft_samples < matrix::cell_samples || !std::has_single_bit(summary->fft_samples) ||
            summary->power_db.size() != summary->fft_samples) return {};
        const auto aperture = summary->aperture_samples ? summary->aperture_samples : summary->fft_samples;
        if (aperture > summary->fft_samples || aperture > (end - summary->first_sample) / summary->looks) return {};
        return SpectrumRef{summary->power_db, summary->noise_reference_db, summary->fft_samples,
            aperture, summary->looks, summary->first_sample, end, summary->noise_reference_db.has_value(), {}, {}};
    }
    if (row.spectrum_average) return SpectrumRef{row.spectrum_average->relative_power_db, 0.f,
        matrix::cell_samples, matrix::cell_samples, row.spectrum_average->looks, capture.first_sample, end,
        false, row.live_spectrum_ceiling_db, row.spectrum_average};
    auto noise = capture.noise_reference_db;
    if (!noise && row.live_bin_noise_db)
        noise = *row.live_bin_noise_db - 10.f * std::log10(float(capture.sample_count) / matrix::cell_samples);
    const auto profile = profile_.value_or(matrix::Profile{});
    return SpectrumRef{capture_power(capture, profile), noise, matrix::cell_samples, capture.sample_count, 1,
        capture.first_sample, end, capture.noise_reference_db.has_value(),
        capture.noise_reference_db ? replay_spectrum_ceiling_db_ : row.live_spectrum_ceiling_db, {}};
}

std::optional<Waterfall::SpectrumRef> Waterfall::selected_receive_spectrum() const {
    const auto end = selected_capture_end();
    const auto duration = waterfall_window_samples();
    const auto first = end > duration ? end - duration : 0;
    for (auto row = live_rows_.rbegin(); row != live_rows_.rend(); ++row) {
        if (row->capture->first_sample + row->capture->sample_count <= first) break;
        auto spectrum = receive_spectrum(*row);
        if (spectrum && spectrum->first < end && spectrum->end > first &&
            (!replay_through_ || !follow_ || spectrum->end <= end)) return spectrum;
    }
    return {};
}

void Waterfall::reset_iq_summary() {
    live_iq_summary_.clear();
    live_iq_cell_summary_.clear();
    live_iq_summary_origin_=0;
    live_iq_summary_last_end_=0;
    live_iq_summary_has_origin_=false;
}

void Waterfall::append_iq_summary(const matrix::CaptureRow& capture) {
    if(!live_iq_summary_enabled_||!live_iq_summary_bucket_samples_)return;
    if(!live_iq_summary_has_origin_) {
        live_iq_summary_origin_=capture.first_sample;
        live_iq_summary_last_end_=capture.first_sample;
        live_iq_summary_has_origin_=true;
    } else if(capture.first_sample<live_iq_summary_origin_||
              (live_iq_summary_last_end_&&capture.first_sample<live_iq_summary_last_end_)) {
        reset_iq_summary();
        live_iq_summary_origin_=capture.first_sample;
        live_iq_summary_last_end_=capture.first_sample;
        live_iq_summary_has_origin_=true;
    }
    const bool row_gap=capture.gap_before||
        (!capture.snapshot_step_samples&&capture.first_sample>live_iq_summary_last_end_);
    IQSummaryBucket cell{capture.first_sample,capture.sample_count,{},row_gap};
    for(std::size_t i=0;i<capture.sample_count;++i) {
        const auto sample_index=capture.first_sample+i;
        const auto bucket_index=(sample_index-live_iq_summary_origin_)/live_iq_summary_bucket_samples_;
        const auto bucket_first=live_iq_summary_origin_+bucket_index*live_iq_summary_bucket_samples_;
        if(live_iq_summary_.empty()||live_iq_summary_.back().first_sample!=bucket_first) {
            live_iq_summary_.push_back({bucket_first,live_iq_summary_bucket_samples_,{},false});
            while(live_iq_summary_.size()>live_iq_summary_capacity_)live_iq_summary_.pop_front();
        }
        auto& bucket=live_iq_summary_.back();
        if(i==0&&row_gap)bucket.gap_before=true;
        const auto& sample=capture.iq[i];
        if(std::isfinite(sample.real())) {
            bucket.envelope.i_min=std::min(bucket.envelope.i_min,sample.real());
            bucket.envelope.i_max=std::max(bucket.envelope.i_max,sample.real());
            cell.envelope.i_min=std::min(cell.envelope.i_min,sample.real());
            cell.envelope.i_max=std::max(cell.envelope.i_max,sample.real());
        }
        if(std::isfinite(sample.imag())) {
            bucket.envelope.q_min=std::min(bucket.envelope.q_min,sample.imag());
            bucket.envelope.q_max=std::max(bucket.envelope.q_max,sample.imag());
            cell.envelope.q_min=std::min(cell.envelope.q_min,sample.imag());
            cell.envelope.q_max=std::max(cell.envelope.q_max,sample.imag());
        }
    }
    live_iq_cell_summary_.push_back(std::move(cell));
    // The partial coarse bucket is at the oldest raw row, not at the live edge.
    const auto seam_cells=history_capacity+
        static_cast<std::size_t>(live_iq_summary_bucket_samples_/matrix::cell_samples)+1;
    while(live_iq_cell_summary_.size()>seam_cells)live_iq_cell_summary_.pop_front();
    live_iq_summary_last_end_=std::max(live_iq_summary_last_end_,capture.first_sample+capture.sample_count);
}

void Waterfall::push_live(matrix::CaptureRow capture, Clock::time_point now) {
    capture.sample_count=std::min(capture.sample_count,capture.iq.size());
    push_live(std::make_shared<const matrix::CaptureRow>(std::move(capture)),now);
}

void Waterfall::push_live(std::shared_ptr<const matrix::CaptureRow> capture, Clock::time_point now) {
    if(!capture||!capture->sample_count||capture->sample_count>capture->iq.size()||
       capture->first_sample>std::numeric_limits<std::uint64_t>::max()-capture->sample_count)return;
    if (capture->wide_power_db.empty()) {
        // Accept older or synthetic DATA-grid-only rows without inventing
        // measurements outside their recorded bandwidth.
        auto full = std::make_shared<matrix::CaptureRow>(*capture);
        full->wide_power_db.assign(matrix::cell_samples, std::numeric_limits<float>::quiet_NaN());
        std::copy(full->power_db.begin(), full->power_db.end(),
                  full->wide_power_db.begin() + matrix::cell_samples / 2 + matrix::first_bin);
        capture = std::move(full);
    }
    bool appended = false;
    const auto capture_sample = capture->first_sample;
    if (!live_rows_.empty() && capture_sample <= live_rows_.back().capture->first_sample) {
        const auto duplicate = std::lower_bound(live_rows_.begin(), live_rows_.end(), capture_sample,
            [](const LiveRow& row, std::uint64_t sample) { return row.capture->first_sample < sample; });
        if (duplicate != live_rows_.end() && duplicate->capture->first_sample == capture_sample) {
            // A later summary of this same interval must keep its boundary.
            if(duplicate->capture->gap_before&&!capture->gap_before) {
                auto marked=std::make_shared<matrix::CaptureRow>(*capture);
                marked->gap_before=true;
                capture=std::move(marked);
            }
            if(capture->gap_before&&!duplicate->break_height)
                duplicate->break_height=theme::waterfall_break_height;
            duplicate->capture = std::move(capture);
            reset_iq_summary();
            for(const auto& row:live_rows_)append_iq_summary(*row.capture);
            for (auto row = duplicate; row != live_rows_.end(); ++row)
                calibrate_live_spectrum(*row, std::span{live_rows_}.first(row - live_rows_.begin()));
        } else {
            live_rows_.clear();
            rows_.clear();
            replay_receipts_.clear();
            selected_row_ = 0;
            live_seek_.reset();
            reset_iq_summary();
        }
    }
    if (live_rows_.empty() || capture_sample > live_rows_.back().capture->first_sample) {
        unsigned break_height=interruption_.finish(now);
        if(break_height) {
            auto marked=std::make_shared<matrix::CaptureRow>(*capture);
            marked->gap_before=true;
            capture=std::move(marked);
        } else if(capture->gap_before) {
            // Physical gaps can be measured on a continuous sample timeline.
            // A sparse snapshot or a restarted clock provides no such duration.
            break_height=theme::waterfall_break_height;
            if(!live_rows_.empty()) {
                const auto& previous=*live_rows_.back().capture;
                const auto previous_end=previous.first_sample+previous.sample_count;
                if(!previous.snapshot_step_samples&&!capture->snapshot_step_samples&&capture_sample>previous_end) {
                    break_height=WaterfallBreak::sample_gap(capture_sample-previous_end,iq_rate());
                }
            }
        }
        LiveRow row{std::move(capture), {}, 0, {}, {}, {}};
        row.break_height=break_height;
        calibrate_live_spectrum(row, live_rows_);
        live_rows_.push_back(std::move(row));
        appended = true;
        append_iq_summary(*live_rows_.back().capture);
    }
    const auto capacity = observation_capacity();
    if (live_rows_.size() > capacity)
        live_rows_.erase(live_rows_.begin(), live_rows_.begin() +
            static_cast<std::ptrdiff_t>(live_rows_.size() - capacity));
    if (appended) {
        const auto& newest = *live_rows_.back().capture;
        for (const auto& reference : rows_) {
            if (!reference.receipt || reference.index >= reference.receipt->detector.size()) continue;
            const auto [first,last]=row_interval(reference);
            if (first<newest.first_sample+newest.sample_count&&newest.first_sample<last) {
                live_rows_.back().receipt = reference.receipt;
                live_rows_.back().detector_index = reference.index;
            }
        }
    }
    if (follow_) {
        selected_row_ = 0;
        selected_sample_ = live_rows_.back().capture->first_sample;
    } else {
        auto anchor = std::lower_bound(live_rows_.begin(), live_rows_.end(), selected_sample_,
            [](const LiveRow& row, std::uint64_t sample) { return row.capture->first_sample < sample; });
        if (anchor == live_rows_.end() || anchor->capture->first_sample != selected_sample_) {
            anchor = live_rows_.begin();
            selected_sample_ = anchor->capture->first_sample;
            if (live_seek_ && !live_seek_->sampled_excerpt) live_seek_.reset();
        }
        selected_row_ = static_cast<std::size_t>(live_rows_.end() - anchor - 1);
    }
}

std::size_t Waterfall::observation_capacity() const {
    return replay_through_ ? matrix::simulation_capture_row_limit : history_capacity;
}

void Waterfall::begin_replay(std::span<const std::shared_ptr<const matrix::CaptureRow>> captures) {
    clear();
    replay_through_ = 0;
    if (!profile_ || averaged_replay_ || profile_->sub9()) return;

    const auto bins = data_scale_bins(*profile_, position_begin_, position_count_);
    const CarrierScaleExclusion carriers(*profile_, carrier_band_visible_ && !explicit_position_range_);
    auto peak = modeled_fft_range.second;
    for (const auto& capture : captures) {
        if (!capture || !capture->noise_reference_db || !std::isfinite(*capture->noise_reference_db)) continue;
        const auto power = capture_power(*capture, *profile_);
        // Legacy grid-only captures have no measurements outside the DATA
        // grid. Intersect their recorded bins with the displayed FFT range.
        const auto grid_offset=std::size_t(matrix::cell_samples/2+matrix::first_bin);
        const auto offset=power.size()==matrix::grid_positions?grid_offset:std::size_t{0};
        const auto low=std::max(bins.begin,offset);
        const auto high=std::min(bins.begin+bins.count,offset+power.size());
        if(low>=high)continue;
        for (auto index=low;index<high;++index) {
            if(carriers.contains(index))continue;
            const auto level=power[index-offset];
            if (std::isfinite(level)) peak = std::max(peak, double(level) - *capture->noise_reference_db);
        }
    }
    if (peak > modeled_fft_range.second) {
        constexpr double scale_step_db = 6.;
        replay_spectrum_ceiling_db_ = scale_step_db * std::ceil(peak / scale_step_db);
    }
}

void Waterfall::interrupt(Clock::time_point now) {
    if(!live_rows_.empty())interruption_.start(now);
}

void Waterfall::clear(bool preserve_interruption) {
    if(!preserve_interruption)interruption_.reset();
    rows_.clear();
    replay_receipts_.clear();
    live_rows_.clear();
    search_observation_.reset();
    replay_through_.reset();
    replay_spectrum_ceiling_db_.reset();
    selected_row_ = 0;
    selected_sample_ = 0;
    live_seek_.reset();
    reset_iq_summary();
}

void Waterfall::set_view(WaterfallView view) { view_ = view; }
void Waterfall::set_track(WaterfallTrack track) { track_ = track; }
void Waterfall::set_phase(WaterfallPhase phase) { phase_ = phase; }
void Waterfall::set_position_range(std::size_t begin,std::size_t count) {
    if(!count||begin>matrix::grid_positions||count>matrix::grid_positions-begin)
        throw std::invalid_argument("Matrix waterfall position range exceeds the public grid");
    position_begin_=begin;
    position_count_=count;
    explicit_position_range_=true;
}
void Waterfall::set_search_observation(std::shared_ptr<const matrix::Receipt> receipt) {
    if(receipt&&(receipt->decision!=matrix::Decision::uncertain||receipt->payload))receipt.reset();
    search_observation_=std::move(receipt);
}
void Waterfall::set_transmit_preview(std::shared_ptr<const matrix::TransmitPreview> preview) {
    transmit_preview_=std::move(preview);
}

void Waterfall::set_follow(bool follow) {
    follow_ = follow;
    if(follow)live_seek_.reset();
    if (follow_ && (!live_rows_.empty() || !rows_.empty())) {
        selected_row_ = 0;
        if (!live_rows_.empty()) selected_sample_ = live_rows_.back().capture->first_sample;
    }
}

void Waterfall::set_zoom(unsigned level) {
    zoom_ = std::min(level, maximum_zoom());
}

unsigned Waterfall::maximum_zoom() const {
    // Keep at least one period of the profile's decoded-tone scope visible.
    const auto minimum_window=static_cast<std::size_t>(std::ceil(scope_timebase().period_samples()));
    const auto intervals = std::max<std::size_t>(1,normal_scope_window_samples()/minimum_window);
    return static_cast<unsigned>(std::bit_width(intervals)-1);
}

std::size_t Waterfall::history_viewport_rows() const {
    const auto normal = live_rows_.empty() ? std::min(rows_.size(),live_viewport_rows) : live_viewport_rows;
    return std::max<std::size_t>(1,normal>>zoom_);
}

std::uint64_t Waterfall::waterfall_row_samples() const {
    if (!live_rows_.empty()) {
        const auto& capture = *live_rows_[live_rows_.size() - 1 - selected_row_].capture;
        return std::max<std::uint64_t>(matrix::cell_samples,capture.snapshot_step_samples);
    }
    if (profile_ && !rows_.empty() && rows_.back().receipt->detector.size() <= profile_->tone_count())
        return profile_->tone_samples();
    return matrix::cell_samples;
}

std::uint64_t Waterfall::waterfall_window_samples() const {
    const auto rows=history_viewport_rows();
    return std::min(waterfall_row_samples(),std::numeric_limits<std::uint64_t>::max()/rows)*rows;
}

void Waterfall::select_row(std::size_t newest_index) {
    follow_ = false;
    live_seek_.reset();
    const auto count = live_rows_.empty() ? rows_.size() : live_rows_.size();
    selected_row_ = count == 0 ? 0 : std::min(newest_index, count - 1);
    if (!live_rows_.empty())
        selected_sample_ = live_rows_[live_rows_.size() - 1 - selected_row_].capture->first_sample;
}

std::pair<std::uint64_t,std::uint64_t> Waterfall::row_interval(const RowRef& row) const {
    const auto& receipt=*row.receipt;
    auto interval=tone_interval(receipt.score_first_sample,receipt.clock_ppm,receipt.detector.size(),row.index,
                                profile_,receipt,receipt.missing_prefix_samples);
    if(profile_&&receipt.detector.size()<=profile_->tone_count()) {
        const auto slot=profile_->tone_count()-receipt.detector.size()+row.index;
        const auto tone=std::ranges::lower_bound(receipt.scope_tones,slot,{},&matrix::ScopeTone::slot);
        // Sparse scope excerpts occupy only part of the scored detector row.
        if(tone!=receipt.scope_tones.end()&&tone->slot==slot&&!tone->sampled_excerpt)
            return {tone->first_sample,tone->end_sample};
    }
    if(!receipt.mfsk_lane&&row.index+1==receipt.detector.size()&&receipt.scope_sample_count)
        interval.second=std::max(interval.second,receipt.scope_first_sample+receipt.scope_sample_count);
    return interval;
}

std::pair<std::uint64_t,std::uint64_t> Waterfall::detector_interval(const RowRef& reference) const {
    const auto& receipt=*reference.receipt;
    if(replay_through_&&follow_&&receipt.scored_through>*replay_through_)return {};
    const auto rows=rows_for_track(receipt,track_);
    if(reference.index>=rows.size())return {};
    const auto* branch=branch_for_track(receipt,track_);
    const auto first=branch?branch->first_sample:receipt.score_first_sample;
    const auto ppm=branch?branch->clock_ppm:receipt.clock_ppm;
    return tone_interval(first,ppm,rows.size(),reference.index,profile_,receipt,branch?0:receipt.missing_prefix_samples);
}

template<class Visit>
bool Waterfall::visit_detector_rows(std::uint64_t first, std::uint64_t end, Visit&& visit) const {
    if (!replay_through_) {
        for (const auto& ref : rows_) {
            const auto [a,b]=detector_interval(ref);
            if (a<end && b>first && visit(ref,a,b)) return true;
        }
        return false;
    }
    // Seek directly to the visible portion of each word. Expanding the
    // entire simulation into individual RowRefs can cost millions of rows.
    for (const auto& receipt : replay_receipts_) {
        if (follow_ && receipt->scored_through>*replay_through_) continue;
        const auto count=rows_for_track(*receipt,track_).size();
        std::size_t low=0, high=count;
        while (low<high) {
            const auto mid=low+(high-low)/2;
            if (detector_interval({receipt,chronological_row(*receipt,count,mid)}).second<=first)low=mid+1;
            else high=mid;
        }
        for (;low<count;++low) {
            const RowRef ref{receipt,chronological_row(*receipt,count,low)};
            const auto [a,b]=detector_interval(ref);
            if (a>=end)break;
            if (b>first && visit(ref,a,b))return true;
        }
    }
    return false;
}

bool Waterfall::has_visible_detector() const {
    const auto end=selected_capture_end();
    const auto duration=waterfall_window_samples();
    const auto first=end>duration?end-duration:0;
    return visit_detector_rows(first,end,[](const RowRef&,auto,auto){return true;});
}

Waterfall::Cursor Waterfall::cursor() const {
    if (replay_through_ && follow_) {
        const auto* reference = selected_ref();
        const auto first = live_rows_.empty() ? 0 : live_rows_.back().capture->first_sample;
        return {first, *replay_through_, reference ? reference->receipt : nullptr};
    }
    if (live_seek_ && live_seek_->sampled_excerpt) {
        const auto& row = live_seek_->data;
        return {row_interval(row).first, live_seek_->sample + 1, row.receipt};
    }
    if(!live_rows_.empty()) {
        const auto& row=live_rows_[live_rows_.size()-1-selected_row_];
        const auto& capture=*row.capture;
        if(live_seek_)return {capture.first_sample,live_seek_->sample+1,live_seek_->data.receipt};
        return {capture.first_sample,capture.first_sample+capture.sample_count,row.receipt};
    }
    if(const auto* row=selected_ref()) {
        const auto [first,end]=row_interval(*row);
        return {first,end,row->receipt};
    }
    return {};
}

bool Waterfall::seek_data(std::uint64_t sample,std::uint64_t ordinal) {
    const auto seek=[&](const RowRef& row,std::size_t age) {
        const auto& tones=row.receipt->scope_tones;
        const auto slot=profile_&&row.receipt->detector.size()<=profile_->tone_count()?
            profile_->tone_count()-row.receipt->detector.size()+row.index:row.index;
        const auto excerpt=std::ranges::lower_bound(tones,slot,{},&matrix::ScopeTone::slot);
        const bool retained_excerpt=excerpt!=tones.end()&&excerpt->slot==slot&&excerpt->sampled_excerpt&&
            excerpt->first_sample<=sample&&sample<excerpt->end_sample;
        if(live_rows_.empty()) {
            select_row(age);
            if(retained_excerpt)live_seek_=LiveSeek{sample,row,true};
            return true;
        }
        const auto after=std::ranges::upper_bound(live_rows_,sample,{},
            [](const LiveRow& live){return live.capture->first_sample;});
        if(!retained_excerpt) {
            if(after==live_rows_.begin())return false;
            const auto& capture=*(after-1)->capture;
            if(sample>=capture.first_sample+capture.sample_count&&(!replay_through_||sample>=*replay_through_))
                return false;
        }
        // The stored tone excerpt can outlast the raw FFT row at its time.
        const auto raw_age=after==live_rows_.begin() ? live_rows_.size()-1 :
            static_cast<std::size_t>(live_rows_.end()-after);
        select_row(raw_age);
        live_seek_=LiveSeek{sample,row,retained_excerpt};
        return true;
    };
    if(replay_through_ && !live_rows_.empty()) {
        for(const auto& receipt:replay_receipts_) {
            if(receipt->ordinal!=ordinal||receipt->decision!=matrix::Decision::data)continue;
            const auto count=receipt->detector.size();
            std::size_t low=0, high=count;
            while(low<high) {
                const auto mid=low+(high-low)/2;
                if(row_interval({receipt,chronological_row(*receipt,count,mid)}).second<=sample)low=mid+1;
                else high=mid;
            }
            if(low<count) {
                const RowRef row{receipt,chronological_row(*receipt,count,low)};
                if(row_interval(row).first<=sample)return seek(row,0);
            }
        }
        return false;
    }
    for(std::size_t age=0;age<rows_.size();++age) {
        const auto& row=rows_[rows_.size()-1-age];
        if(row.receipt->decision!=matrix::Decision::data||row.receipt->ordinal!=ordinal)continue;
        const auto [first,end]=row_interval(row);
        if(sample<first||sample>=end)continue;
        return seek(row,age);
    }
    return false;
}

const Waterfall::RowRef* Waterfall::selected_ref() const {
    if(live_seek_)return &live_seek_->data;
    if(replay_through_&&follow_) {
        if (!*replay_through_) return nullptr;
        // A decision can be disclosed after its observed aperture closes.
        // Follow keeps that decision visible until a newer one is disclosed.
        for (auto row=rows_.rbegin();row!=rows_.rend();++row) {
            if(row->receipt->scored_through<=*replay_through_)return &*row;
        }
        return nullptr;
    }
    if (!live_rows_.empty()) {
        const auto newest = std::min(selected_row_, live_rows_.size() - 1);
        const auto& live = live_rows_[live_rows_.size() - 1 - newest];
        if (!live.receipt || live.detector_index >= live.receipt->detector.size()) return nullptr;
        selected_cache_ = {live.receipt, live.detector_index};
        return &selected_cache_;
    }
    if (rows_.empty()) return nullptr;
    const auto newest = std::min(selected_row_, rows_.size() - 1);
    return &rows_[rows_.size() - 1 - newest];
}

std::string Waterfall::latest_score_caption(const RowRef& reference) const {
    if(!replay_through_||!follow_||!*replay_through_)return {};
    const auto [first,end]=detector_interval(reference);
    const auto sample=*replay_through_-1;
    if(first<=sample&&sample<end)return {};
    return " · latest scored at "+number(reference.receipt->scored_through/static_cast<double>(iq_rate()),2)+" s";
}

const matrix::DetectorRow* Waterfall::selected() const {
    const auto* row = selected_ref();
    if (!row) return nullptr;
    const auto branch_rows = rows_for_track(*row->receipt, track_);
    return row->index < branch_rows.size() ? &branch_rows[row->index] : nullptr;
}

std::string Waterfall::inspector_text() const {
    if (view_ == WaterfallView::receive_spectrum) {
        const auto spectrum = selected_receive_spectrum();
        if (!spectrum) return averaged_replay_ ? "Waiting for receive spectrum averages" : "Waiting for received spectrum";
        const auto profile = profile_.value_or(matrix::Profile{});
        const auto bins = receive_bins(profile, position_begin_, position_count_, carrier_guard_hz_, spectrum->fft_samples,
                                       averaged_replay_, profile_.has_value() && carrier_band_visible_ && !explicit_position_range_);
        if (spectrum->power_db.size() < bins.begin + bins.count) return "No received spectrum in view";
        auto peak = -std::numeric_limits<float>::infinity();
        for (const auto power : spectrum->power_db.subspan(bins.begin, bins.count))
            if (std::isfinite(power)) peak = std::max(peak, power);
        return "Peak " + number(peak - spectrum->noise_db.value_or(0), 1) +
            (spectrum->noise_db ? " dB vs noise" : " dBFS");
    }
    if (view_ == WaterfallView::fft_power) {
        if (live_rows_.empty()) return "Waiting for captured FFT samples";
        const auto& capture = *live_rows_[live_rows_.size() - 1 - selected_row_].capture;
        const auto end=selected_capture_end();
        const auto duration=waterfall_window_samples();
        if(capture.first_sample>=end||(end>duration&&capture.first_sample+capture.sample_count<=end-duration))
            return "No captured FFT samples in view";
        const auto profile = profile_.value_or(matrix::Profile{});
        const auto bins = capture_bins(profile, position_begin_, position_count_, carrier_guard_hz_,
                                       profile_.has_value() && carrier_band_visible_ && !explicit_position_range_);
        const auto power = capture_power(capture, profile);
        if (power.size() < bins.begin + bins.count) return "No captured FFT samples in view";
        float peak=-std::numeric_limits<float>::infinity();
        for (const auto value : power.subspan(bins.begin, bins.count))
            if (std::isfinite(value)) peak = std::max(peak, value);
        const auto scale = capture.noise_reference_db;
        return "Measured FFT · sample " + std::to_string(capture.first_sample) + " · peak " +
            number(peak-scale.value_or(0),1) + (scale ? " dB above modeled bin noise" : " dBFS") +
            (capture.sample_count<matrix::cell_samples ? " · partial FFT snapshot" : "") +
            (capture.gap_before ? " · input gap before row" : "");
    }
    const auto* reference = selected_ref();
    const auto* row = selected();
    if (!reference) return "No detector aperture at cursor";
    const auto latest=latest_score_caption(*reference);
    if (!row) return "Selected branch has no corresponding row"+latest;
    const auto& receipt = *reference->receipt;
    if (track_ == WaterfallTrack::automatic &&
        !receipt_is_data(receipt))
        return (receipt.decision == matrix::Decision::uncertain ?
            "Receiver evidence is inconclusive" : "No admitted DATA in this block")+latest;
    if (row->position < 0 || row->position >= static_cast<int>(row_columns))
        return "Selected row has no tone maximum"+latest;
    const auto position = static_cast<unsigned>(row->position);
    const auto branch = branch_for_track(receipt, track_);
    const auto branch_score = branch ? branch->score : receipt.score;
    const auto branch_cutoff = branch ? branch->cutoff : receipt.cutoff;
    const auto carrier = branch ? branch->carrier_hz : receipt.carrier_hz;
    const auto window = branch ? branch->coherent_window : receipt.coherent_window;
    const auto statistical = branch ? branch->statistical : receipt.statistical;
    const auto clock = branch ? branch->clock_ppm : receipt.clock_ppm;
    const auto drift = branch ? branch->drift_hz_per_second : receipt.drift_hz_per_second;
    const auto frequency = receipt.receive_audio_center_hz + position_hz(position);
    const auto phase = phase_ == WaterfallPhase::corrected ? row->corrected_phase : row->raw_phase;
    const bool long_hold = profile_ && profile_->long_tone_energy();
    std::ostringstream output;
    output << "Position " << position << " · " << number(frequency, profile_&&profile_->sub9()?5:2)
           << " Hz corrected · " << number(row->power_db[position], long_hold ? 2 : 1)
           << (long_hold ? " dB vs normalized background · " : " dB · ")
           << (phase_ == WaterfallPhase::corrected ? "corrected" : "raw")
           << " phase " << number(phase * 180. / 3.14159265358979323846, 1)
           << (std::isfinite(phase) ? "°" : "")
           << (!branch && receipt.keyed_placement ? " · keyed placement score " :
               !branch && receipt.carrier_score_bounded ? " · evaluated score " : " · block score ")
           << number(branch_score, 2)
           << " / " << number(branch_cutoff, 2)
           << (branch_score > branch_cutoff ? " · above cutoff" : " · at or below cutoff");
    if (window) output << " · coherent window " << window;
    if (statistical) output << " · diffuse covariance";
    if (carrier != 0) output << " · fitted carrier " << number(carrier, 2) << " Hz";
    if (clock != 0) output << " · clock " << number(clock, 1) << " ppm";
    if (drift != 0) output << " · drift " << number(drift, 4) << " Hz/s";
    output << latest;
    return output.str();
}

std::string Waterfall::decision_text(bool recorded) const {
    const auto* reference = selected_ref();
    if (!reference) return live_rows_.empty()?"Waiting for a scored Matrix receipt":
        (replay_through_||recorded)?"Waiting for a scored replay receipt\nRaw FFT and IQ are observations only":
        "Live capture pending detector scoring\nRaw FFT and IQ are observations only";

    const auto& receipt = *reference->receipt;
    std::ostringstream output;
    output << decision_name(receipt.decision);
    if (receipt.payload) output << " · word " << *receipt.payload;
    if (profile_ && receipt.missing_prefix_samples)
        output << " · late capture · first " << number(receipt.missing_prefix_samples / profile_->iq_rate_hz())
               << " s unavailable (est.)";
    output << (receipt.address_mode == matrix::AddressMode::utc ? "\nUTC address " : "\nOrdinal ")
           << receipt.ordinal << (receipt.keyed_placement ? " · keyed placement score " :
               receipt.carrier_score_bounded ? " · evaluated score " : " · block score ")
           << number(receipt.score, 2)
           << " / " << number(receipt.cutoff, 2) << latest_score_caption(*reference);

    if (track_ == WaterfallTrack::automatic) {
        if (receipt.decision == matrix::Decision::data) {
            const auto coherent = receipt.coherent_window != 0 || receipt.statistical;
            output << "\nAutomatic " << (coherent ? "coherent" : "per-tone") << " decision branch";
            if (const auto* row = selected(); row && row->position >= 0)
                output << " · tone row " << reference->index + 1 << " of " << receipt.detector.size();
            if(receipt.mfsk_lane)
                output << " · interleaved word " << *receipt.mfsk_lane+1 << "/" << receipt.mfsk_depth;
        } else {
            output << (receipt.carrier_score_bounded ? "\nRemaining carrier candidates bounded below DATA admission" :
                "\nNo admitted DATA candidate");
        }
        return output.str();
    }

    const auto* row = selected();
    const auto branch_rows = rows_for_track(receipt, track_);
    if (branch_rows.empty()) {
        output << "\nExploratory "
               << (track_ == WaterfallTrack::per_tone_maximum ? "per-tone" : "coherent")
               << " branch unavailable · no candidate score";
        return output.str();
    }
    const auto* branch = branch_for_track(receipt, track_);
    const auto score = branch ? branch->score : receipt.score;
    const auto cutoff = branch ? branch->cutoff : receipt.cutoff;
    output << "\nExploratory " << (track_ == WaterfallTrack::per_tone_maximum ? "per-tone" : "coherent")
           << " branch · " << number(score, 2) << " / " << number(cutoff, 2);
    if (receipt.decision != matrix::Decision::data)
        output << " · not a DATA receipt";
    if (row && row->position >= 0)
        output << "\nTone row " << reference->index + 1 << " · position " << row->position;
    else
        output << "\nNo tone candidate in this branch";
    return output.str();
}

std::string Waterfall::band_caption() const {
    const bool receiving = view_ == WaterfallView::receive_spectrum;
    const bool raw = view_ == WaterfallView::fft_power;
    const auto profile = profile_.value_or(matrix::Profile{});
    const auto spectrum = receiving ? selected_receive_spectrum() : std::nullopt;
    const auto fft_samples = spectrum ? spectrum->fft_samples : matrix::cell_samples;
    const auto bins = receiving ? receive_bins(profile, position_begin_, position_count_, carrier_guard_hz_, fft_samples,
                                               averaged_replay_, profile_.has_value() && carrier_band_visible_ && !explicit_position_range_) :
        raw ? capture_bins(profile, position_begin_, position_count_, carrier_guard_hz_,
                           profile_.has_value() && carrier_band_visible_ && !explicit_position_range_) :
        CaptureBins{position_begin_, position_count_, matrix::first_bin};
    const auto center = profile.receive_audio_center_hz();
    const auto spacing = profile.iq_rate_hz() / fft_samples;
    const auto low = center + (bins.first_bin + static_cast<int>(bins.begin)) * spacing;
    const auto high = low + (bins.count - 1) * spacing;
    std::ostringstream text;
    text << number(low, profile.sub9()?5:1) << "–" << number(high, profile.sub9()?5:1)
         << " Hz audio";
    const auto padded = spectrum && spectrum->aperture_samples < fft_samples;
    const auto fine_spectrum = padded && (profile.sub9() || averaged_replay_);
    if ((raw || receiving) && !fine_spectrum) {
        text << " · tune ";
        if (profile.sub9()) text << number(center, 5);
        else text << center;
        text << " Hz";
    }
    else if (!receiving) text << " · corrected detector grid";
    if (view_ == WaterfallView::detector && profile.long_tone_energy())
        text << " · tone-averaged power · " << number(long_detector_min_db, 1) << " to +"
             << number(long_detector_max_db, 1) << " dB vs normalized background";
    if ((view_ == WaterfallView::detector || view_ == WaterfallView::evidence) && !has_visible_detector())
        text << " · no detector aperture in view";
    if (spectrum) {
        if (fine_spectrum) {
            const auto resolution = 1000. * profile.iq_rate_hz() / spectrum->aperture_samples;
            text << " · " << number(1000. * spacing) << " mHz steps / " << number(resolution) << " mHz resolution";
        } else {
            text << " · " << number(spacing, profile.sub9()?6:2) << " Hz bins";
            if (padded) text << " / " << number(profile.iq_rate_hz() / spectrum->aperture_samples) << " Hz resolution";
        }
        if (spectrum->noise_db) {
            const auto averaged = averaged_replay_ ||
                (spectrum->live_average && spectrum->looks >= minimum_narrow_spectrum_looks);
            const auto [low_db, high_db] = relative_spectrum_range(averaged, profile.sub9());
            text << " · " << number(low_db, 0) << " to +"
                 << number(spectrum->ceiling_db.value_or(high_db), 0) << " dB vs "
                 << (spectrum->modeled_noise ? "modeled" : "estimated") << " noise";
            if (spectrum->ceiling_db) text << (spectrum->modeled_noise ? " · compressed highs" : " · adaptive highs");
        } else text << " · -100 to -20 dBFS";
        if (fine_spectrum)
            text << " · " << spectrum->looks << " × " << number(spectrum->aperture_samples / double(iq_rate()), 0)
                 << " s looks";
        else if (averaged_replay_)
            text << " · " << spectrum->looks << " × " << number(spectrum->aperture_samples / double(iq_rate()), 2)
                 << " s FFTs over " << number((spectrum->end - spectrum->first) / double(iq_rate()), 2) << " s";
        else if (spectrum->live_average && spectrum->looks > 1)
            text << " · " << spectrum->looks << " recent FFTs over "
                 << number(spectrum->looks * spectrum->aperture_samples / iq_rate(), 2) << " s";
    }
    if (raw && !live_rows_.empty()) {
        const auto& capture = *live_rows_[live_rows_.size()-1-selected_row_].capture;
        if (capture.noise_reference_db && replay_spectrum_ceiling_db_)
            text << " · " << number(modeled_fft_range.first, 0) << " to +"
                 << number(*replay_spectrum_ceiling_db_, 0) << " dB vs modeled noise · compressed highs";
        if (capture.snapshot_step_samples)
            text << " · " << number(matrix::cell_samples/static_cast<double>(iq_rate()),2)
                 << " s FFT snapshots every " << number(capture.snapshot_step_samples/static_cast<double>(iq_rate()),2)
                 << " s";
    }
    if (replay_through_ || zoom_ || (!live_rows_.empty() && live_rows_.back().capture->snapshot_step_samples))
        text << " · " << number(waterfall_window_samples()/static_cast<double>(iq_rate()),2) << " s window";
    return text.str();
}

std::string_view Waterfall::view_title() const {
    switch (view_) {
    case WaterfallView::receive_spectrum: return "Receive spectrum waterfall";
    case WaterfallView::fft_power: return "Captured FFT waterfall";
    case WaterfallView::evidence: return "Detector evidence waterfall";
    case WaterfallView::detector: return "Detector waterfall";
    }
    return "Detector waterfall";
}

std::string Waterfall::live_caption(bool recorded) const {
    std::ostringstream text;
    if (live_rows_.empty()) return recorded?"Waiting for recorded IQ":"Waiting for live IQ capture";
    if (!follow_) {
        const auto end=selected_capture_end();
        return "History · "+number(end/static_cast<double>(iq_rate()),2)+
            " s · "+inspector_text();
    }
    text << (recorded?"Recorded pass":"Live capture") << " · " << iq_rate() << " IQ samples/s";
    if (!live_rows_.empty()) {
        const auto first = live_rows_.front().capture->first_sample;
        const auto& last = *live_rows_.back().capture;
        const auto gap_count = std::count_if(live_rows_.begin(), live_rows_.end(),
            [](const LiveRow& row) { return row.capture->gap_before; });
        text << " · samples " << first << "–" << last.first_sample
             << " · " << number((last.first_sample - first + last.sample_count) / static_cast<double>(iq_rate()), 1)
             << " s scrollback · " << live_rows_.size() << "/" << observation_capacity() << " rows"
             << " · " << gap_count << " input gaps";
    }
    return text.str();
}

std::string Waterfall::phase_caption() const {
    const auto* reference = selected_ref();
    if (!reference) return "Waiting for receipt";
    const auto& receipt = *reference->receipt;
    const auto rows = rows_for_track(receipt, track_);
    const auto latest=latest_score_caption(*reference);
    if (track_ == WaterfallTrack::automatic && !receipt_is_data(receipt))
        return (receipt.decision == matrix::Decision::uncertain ? "No admitted DATA" : "Scored absence")+latest;
    if (reference->index >= rows.size()) return "Branch unavailable"+latest;
    const auto& selected_row = rows[reference->index];
    const auto selected_phase = phase_ == WaterfallPhase::corrected ?
        selected_row.corrected_phase : selected_row.raw_phase;
    if (selected_row.position < 0 || !std::isfinite(selected_phase))
        return "No tone phase"+latest;
    const auto label = std::string(track_ == WaterfallTrack::automatic ? "Phase" : "Exploratory phase") +
        " ±180° · tone " + std::to_string(reference->index + 1) + "/" + std::to_string(rows.size());
    return label+(zoom_ ? " · " + number(static_cast<double>(scope_window_samples())/iq_rate()) +
        " s window" : "")+latest;
}

BitmapSource Waterfall::phase_source(unsigned requested_width, unsigned requested_height) const {
    const auto* reference = selected_ref();
    std::vector<double> positions;
    std::vector<float> phase;
    std::vector<bool> has_phase;
    std::size_t selected_index = 0;
    bool available = false;
    if (reference) {
        const auto& receipt = *reference->receipt;
        const auto rows = rows_for_track(receipt, track_);
        if (!(track_ == WaterfallTrack::automatic && !receipt_is_data(receipt)) &&
            reference->index < rows.size()) {
            positions.reserve(rows.size());
            phase.reserve(rows.size());
            has_phase.reserve(rows.size());
            const auto end=selected_capture_end();
            const auto duration=scope_window_samples();
            bool past_selection=false;
            for (std::size_t time=0;time<rows.size();++time) {
                const auto index=chronological_row(receipt,rows.size(),time);
                if(index==reference->index)selected_index=time;
                const auto& row=rows[index];
                const auto value = phase_ == WaterfallPhase::corrected ? row.corrected_phase : row.raw_phase;
                auto position=static_cast<double>(time)/static_cast<double>(std::max<std::size_t>(1,rows.size()-1));
                if(receipt.mfsk_lane&&profile_&&rows.size()<=profile_->tone_count()) {
                    const auto slot=profile_->tone_count()-rows.size()+index;
                    const auto physical=profile_->mfsk_interleaved_tone(*receipt.mfsk_lane,slot,receipt.mfsk_depth);
                    position=static_cast<double>(physical)/(profile_->tone_count()*receipt.mfsk_depth-1);
                }
                if(zoom_) {
                    const auto [first,last]=row_interval({reference->receipt,index});
                    const auto age=end-std::min(end,last);
                    position=first<end&&age<=duration?1.-static_cast<double>(age)/static_cast<double>(duration):-1.;
                    // Mark the selected observation at the shared cursor even
                    // when the live capture bin straddles two fitted tones.
                    if(index==reference->index)position=1.;
                }
                if(receipt.missing_prefix_samples &&
                   row_interval({reference->receipt,index}).second<=receipt.score_first_sample)position=-1.;
                positions.push_back(position);
                has_phase.push_back(position>=0&&!past_selection&&row.position>=0&&std::isfinite(value));
                phase.push_back(value);
                if(index==reference->index)past_selection=true;
            }
            available = true;
        }
    }

    return BitmapSource([positions = std::move(positions), phase = std::move(phase),
        has_phase = std::move(has_phase), selected_index, available]
        (const BitmapRequest& request, const BitmapSink& sink, bool color_enabled) {
        if (!request.width || !request.height || !request.damage.width || !request.damage.height) return;
        if (request.width > maximum_dimension || request.height > maximum_dimension)
            throw std::invalid_argument("Matrix phase dimensions exceed the display bound");
        if (request.damage.x >= request.width || request.damage.y >= request.height) return;

        const auto width = std::min(request.damage.width, request.width - request.damage.x);
        const auto height = std::min(request.damage.height, request.height - request.damage.y);
        const auto format = request.monochrome ? PixelFormat::mono1 :
            color_enabled && request.supports_rgb24 ? PixelFormat::rgb24 : PixelFormat::gray8;
        const Color background{12, 16, 22}, grid{45, 54, 64}, trace{122, 207, 227};
        const Color selected{241, 187, 94};
        std::vector<unsigned char> output(pixel_row_bytes(width, format));
        const auto center = static_cast<int>(request.height / 2);
        std::vector<int> phase_y(request.width, center);
        std::vector<bool> phase_point(request.width, false);
        std::vector<int> sample_x(phase.size());
        std::vector<int> sample_y(phase.size(), center);
        const auto map_phase = [&](float value) {
            const auto degrees = std::clamp(static_cast<double>(value) *
                180. / 3.14159265358979323846, -180., 180.);
            return static_cast<int>(std::lround((180. - degrees) *
                std::max(0, static_cast<int>(request.height) - 1) / 360.));
        };
        if (available && !phase.empty()) {
            for (std::size_t index = 0; index < phase.size(); ++index) {
                sample_x[index] = static_cast<int>(std::lround(positions[index]*(request.width-1)));
                if (has_phase[index]) sample_y[index] = map_phase(phase[index]);
                if (has_phase[index] && request.width)
                    phase_point[static_cast<unsigned>(sample_x[index])] = true;
                if (has_phase[index] && request.width)
                    phase_y[static_cast<unsigned>(sample_x[index])] = sample_y[index];
            }
        }
        const auto selected_x = available && selected_index < sample_x.size() ?
            sample_x[selected_index] : -1;
        const auto selected_y = available && selected_index < sample_y.size() ?
            sample_y[selected_index] : center;

        for (unsigned y = request.damage.y; y < request.damage.y + height; ++y) {
            std::fill(output.begin(), output.end(), 0);
            for (unsigned local_x = 0; local_x < width; ++local_x) {
                const auto x = request.damage.x + local_x;
                Color color = background;
                const bool axis = y == 0 || y == static_cast<unsigned>(center) || y + 1 == request.height;
                if (axis) color = grid;
                if (available && selected_x >= 0 && static_cast<int>(x) == selected_x && y % 2 == 0)
                    color = {91, 70, 42};
                if (available && selected_index < has_phase.size() && has_phase[selected_index] &&
                    static_cast<int>(x) == selected_x && std::abs(static_cast<int>(y) - selected_y) <= 1)
                    color = selected;
                else if (phase_point[x] && std::abs(static_cast<int>(y) - phase_y[x]) <= 1)
                    color = trace;
                if (format == PixelFormat::rgb24) {
                    output[3 * local_x] = color.red;
                    output[3 * local_x + 1] = color.green;
                    output[3 * local_x + 2] = color.blue;
                } else if (format == PixelFormat::gray8) {
                    output[local_x] = static_cast<unsigned char>(
                        (77U * color.red + 150U * color.green + 29U * color.blue) / 256U);
                } else {
                    const unsigned luminance = (77U * color.red + 150U * color.green + 29U * color.blue) / 256U;
                    if (luminance >= ((y % 4) * 4 + (x % 4)) * 16 + 8)
                        output[local_x / 8] |= static_cast<unsigned char>(0x80U >> (local_x % 8));
                }
            }
            sink(request.damage.x, y, {width, 1, output.size(), format, output.data()});
        }
    }, BitmapSampling::continuous, {requested_width, requested_height, 0, 0});
}

std::string Waterfall::scope_caption() const {
    const auto profile=profile_.value_or(matrix::Profile{});
    const auto center_hz=profile.receive_audio_center_hz();
    const auto rate=static_cast<double>(iq_rate());
    const auto edge = profile.wide_if_capture ? profile.capture_iq_edge_hz() : rate / 2.;
    const auto iq_span = "I/Q baseband ±" + number(edge, 0) +
        " Hz · audio tune " + number(center_hz,0) + " Hz";
    const auto word_seconds=profile_.value_or(matrix::Profile{}).mean_word_seconds();
    const auto desired=scope_window_samples();
    const auto window_label=number(desired/rate,2)+" s window";
    if (!live_rows_.empty()) {
        const auto anchor=live_rows_.size()-1-std::min(selected_row_,live_rows_.size()-1);
        const auto end=selected_capture_end();
        const auto requested_first=end>desired?end-desired:0;
        const auto available_first=live_iq_summary_enabled_&&!live_iq_summary_.empty() ?
            live_iq_summary_.front().first_sample : live_rows_.front().capture->first_sample;
        const auto first=std::clamp(available_first,requested_first,end);
        const auto actual=end-first;
        std::size_t gaps=0;
        const auto raw_first=live_rows_.front().capture->first_sample;
        auto summary_end=first;
        if(live_iq_summary_enabled_) {
            for(const auto& bucket:live_iq_summary_) {
                const auto bucket_end=bucket.first_sample+bucket.sample_count;
                if(bucket.first_sample>=first&&bucket_end<=raw_first&&bucket_end<=end) {
                    if(bucket.gap_before)++gaps;
                    summary_end=std::max(summary_end,bucket_end);
                }
            }
            const auto seam_first=std::max(first,summary_end);
            for(const auto& cell:live_iq_cell_summary_)
                if(cell.gap_before&&cell.first_sample>=seam_first&&
                   cell.first_sample+cell.sample_count<=raw_first&&
                   cell.first_sample+cell.sample_count<=end)++gaps;
        }
        for(std::size_t i=0;i<=anchor;++i) {
            const auto& capture=*live_rows_[i].capture;
            if(capture.first_sample+capture.sample_count>first&&capture.first_sample<end&&capture.gap_before)++gaps;
        }
        const auto sampled=live_rows_[anchor].capture->snapshot_step_samples!=0;
        const auto* reference=selected_ref();
        const auto latest=reference?latest_score_caption(*reference):std::string{};
        return std::string("Captured IQ") + (!latest.empty()?latest+" · ":
            reference?" · detector scored · ":" · waiting for detector · ") +
            "ending at sample " + std::to_string(end) + " · " + window_label +
            (profile.packed()?" · mean configured word ":" · configured word ") +
            number(word_seconds,2) + " s · " + number(actual/rate,2) + (sampled ? " s span · sampled IQ" : " s history") +
            (live_iq_summary_enabled_ ? " · buffered overview" : "") +
            (gaps ? " · " + std::to_string(gaps) + " input gaps marked" : "") +
            " · " + iq_span;
    }
    const auto* reference=selected_ref();
    const auto receipt=reference?reference->receipt:search_observation_;
    if(!receipt)return "Waiting for received IQ samples · " + window_label + " · " + iq_span;
    const auto& observed=*receipt;
    if(observed.scope_iq.empty()||!observed.scope_sample_count)return "No observed IQ scope samples in this receipt · " + iq_span;
    if(!reference)return "Raw acquisition observation · unconfirmed · " + iq_span;
    const auto end=selected_capture_end();
    const auto first=std::max(observed.scope_first_sample,end>desired?end-desired:0);
    const auto observed_end=std::min(end,observed.scope_first_sample+observed.scope_sample_count);
    const auto observed_count=observed_end>first?observed_end-first:0;
    const auto duration=observed_count/rate;
    const auto expected=profile_?profile_->word_samples(receipt->ordinal):0;
    std::ostringstream text;
    text<<"Recorded IQ · "<<window_label<<" · "<<number(duration,2)<<" s recorded"
        <<(expected&&observed_count>=expected?" · full configured word":" · partial word")
        <<" · ending at sample "<<end<<" · "<<iq_span;
    return text.str();
}

std::uint64_t Waterfall::selected_capture_end() const {
    return cursor().end;
}

matrix::ScopeTimebase Waterfall::scope_timebase() const {
    return matrix::ScopeTimebase::from_profile(profile_.value_or(matrix::Profile{}));
}

double Waterfall::position_hz(std::size_t position) const {
    return profile_.value_or(matrix::Profile{}).position_hz(position);
}

std::size_t Waterfall::normal_scope_window_samples() const {
    const auto word=profile_.value_or(matrix::Profile{}).max_word_samples();
    return word+word/5;
}

std::size_t Waterfall::scope_window_samples() const {
    return std::max<std::size_t>(1,normal_scope_window_samples()>>zoom_);
}

BitmapSource Waterfall::scope_source(unsigned requested_width,unsigned requested_height) const {
    const auto desired=scope_window_samples();
    if (!live_rows_.empty()) {
        const auto anchor=live_rows_.size()-1-std::min(selected_row_,live_rows_.size()-1);
        const auto end=selected_capture_end();
        const auto requested_first=end>desired?end-desired:0;
        const auto& anchor_capture=*live_rows_[anchor].capture;
        if(live_seek_&&replay_through_&&end>anchor_capture.first_sample+anchor_capture.sample_count&&
           !live_seek_->data.receipt->scope_iq.empty())
            return iq_overview_source({},requested_first,end,desired,requested_width,requested_height,
                {live_seek_->data.receipt});
        const auto available_first=live_iq_summary_enabled_&&!live_iq_summary_.empty() ?
            live_iq_summary_.front().first_sample : live_rows_.front().capture->first_sample;
        const auto first=std::clamp(available_first,requested_first,end);
        const auto raw_first=live_rows_.front().capture->first_sample;
        std::vector<IQSummaryBucket> summaries;
        auto summary_end=first;
        if(live_iq_summary_enabled_) {
            for(const auto& bucket:live_iq_summary_) {
                const auto bucket_end=bucket.first_sample+bucket.sample_count;
                if(bucket.first_sample>=first&&bucket_end<=end&&bucket_end<=raw_first) {
                    summaries.push_back(bucket);
                    summary_end=std::max(summary_end,bucket_end);
                }
            }
            const auto seam_first=std::max(first,summary_end);
            for(const auto& cell:live_iq_cell_summary_) {
                const auto cell_end=cell.first_sample+cell.sample_count;
                if(cell.first_sample>=seam_first&&cell_end<=raw_first&&cell_end<=end)
                    summaries.push_back(cell);
            }
        }
        std::vector<IQChunk> chunks;
        for(std::size_t i=0;i<=anchor;++i) {
            const auto capture=live_rows_[i].capture;
            if(capture->first_sample+capture->sample_count<=first||capture->first_sample>=end)continue;
            chunks.push_back({capture,capture->iq.data(),capture->sample_count,capture->first_sample,capture->gap_before});
        }
        return iq_overview_source(std::move(chunks),first,end,desired,requested_width,requested_height,{},std::move(summaries));
    }
    auto end=selected_capture_end();
    std::vector<std::shared_ptr<const matrix::Receipt>> recorded;
    if(rows_.empty()&&search_observation_) {
        end=search_observation_->scope_first_sample+search_observation_->scope_sample_count;
        recorded.push_back(search_observation_);
    }
    const auto first=end>desired?end-desired:0;
    std::unordered_set<const matrix::Receipt*> recorded_lanes;
    const matrix::Receipt* previous=nullptr;
    for(const auto& row:rows_) {
        if(row.receipt.get()==previous)continue;
        previous=row.receipt.get();
        if(previous->mfsk_lane&&!recorded_lanes.insert(previous).second)continue;
        if(previous->scope_first_sample<end&&previous->scope_first_sample+previous->scope_sample_count>first)
            recorded.push_back(row.receipt);
    }
    return iq_overview_source({},first,end,desired,requested_width,requested_height,std::move(recorded));
}

Waterfall::ToneTimeline Waterfall::tone_timeline() const {
    ToneTimeline timeline;
    timeline.duration=scope_window_samples();
    timeline.end=selected_capture_end();
    const auto first=timeline.end>timeline.duration?timeline.end-timeline.duration:0;
    const auto include=[&](const std::shared_ptr<const matrix::Receipt>& receipt) {
        const auto* latest=last_visible_tone(*receipt,first,timeline.end,zoom_!=0);
        if(!latest)return;
        timeline.receipts.push_back(receipt);
        if(!timeline.latest_tone||timeline.latest_tone->end_sample<latest->end_sample) {
            timeline.latest_tone=latest;
            timeline.latest_receipt=receipt.get();
        }
    };
    if(live_seek_)include(live_seek_->data.receipt);
    std::unordered_set<const matrix::Receipt*> included_lanes;
    const matrix::Receipt* previous=nullptr;
    const auto consider=[&](const auto& receipt) {
        if(!receipt || receipt.get()==previous)return;
        previous=receipt.get();
        if(replay_through_&&follow_&&receipt->scored_through>*replay_through_)return;
        if(previous->decision!=matrix::Decision::data || (live_seek_&&receipt==live_seek_->data.receipt))return;
        if(receipt->mfsk_lane&&!included_lanes.insert(previous).second)return;
        include(receipt);
    };
    if(replay_through_) {
        for(const auto& receipt:replay_receipts_)consider(receipt);
    } else {
        for(const auto& row:live_rows_)consider(row.receipt);
        for(const auto& row:rows_)consider(row.receipt);
    }
    std::ranges::sort(timeline.receipts,{},[](const auto& receipt){
        return receipt->first_sample;
    });
    const auto repeated=std::ranges::unique(timeline.receipts);
    timeline.receipts.erase(repeated.begin(),repeated.end());
    return timeline;
}

BitmapSource Waterfall::tone_source(unsigned width,unsigned height,bool fallback_to_iq) const {
    auto timeline=tone_timeline();
    if(fallback_to_iq&&timeline.receipts.empty())return scope_source(width,height);
    return tone_scope_source(std::move(timeline.receipts),timeline.end,timeline.duration,width,height,zoom_!=0,zoom_);
}

std::string Waterfall::tone_caption(bool fallback_to_iq) const {
    const auto timeline=tone_timeline();
    if(fallback_to_iq&&timeline.receipts.empty())return scope_caption();
    const bool unverified_alignment=std::ranges::any_of(timeline.receipts,[](const auto& receipt) {
        const auto& tone=receipt->scope_tones.front();
        return std::isfinite(tone.expected_phase)&&!tone.phase_alignment_verified;
    });
    const auto rate=static_cast<double>(iq_rate());
    const auto span=scope_duration_caption(timeline.duration/rate,scope_timebase())+" window";
    if(timeline.latest_tone) {
        const auto& tone=*timeline.latest_tone;
        const auto& receipt=*timeline.latest_receipt;
        const auto tone_offset=position_hz(static_cast<std::size_t>(tone.position));
        const auto audio_center=receipt.receive_audio_center_hz;
        const auto samples=tone.end_sample-tone.first_sample;
        auto fitted_audio=audio_center+tone_offset+tone.excerpt_carrier_hz;
        if(!tone.sampled_excerpt) {
            const auto origin=receipt.mfsk_lane?receipt.score_first_sample:receipt.first_sample;
            const auto offset=static_cast<double>(tone.first_sample)-static_cast<double>(origin);
            const auto elapsed=(offset+receipt.missing_prefix_samples+samples/2.)/rate;
            fitted_audio=audio_center+(tone_offset+receipt.scope_carrier_hz)*(1.+receipt.clock_ppm*1.e-6)+
                receipt.drift_hz_per_second*elapsed;
        }
        const bool sub9=tone.if_timebase.iq_rate==matrix::sub9_iq_rate_hz;
        const auto frequency=number(fitted_audio,sub9?5:2)+(tone.sampled_excerpt?" Hz mixer · ":" Hz · ");
        const auto elapsed=[&](std::uint64_t samples) { return scope_duration_caption(samples/rate,tone.if_timebase); };
        auto time=elapsed(timeline.end)+" end · "+span;
        if(tone.sampled_excerpt) {
            const auto shown=std::min(tone.end_sample,timeline.end);
            time=elapsed(samples)+" sampled I/Q per tone · excerpt through "+elapsed(shown);
            if(shown!=timeline.end)time+=" · cursor "+elapsed(timeline.end);
        }
        if(sub9&&timeline.duration>tone.if_timebase.spacing_samples)
            time+=" · overview uses measured excerpts";
        const auto coherence=std::isfinite(tone.coherence)?number(tone.coherence*100,0)+"%":"unavailable";
        return "Tone "+std::to_string(tone.slot+1)+" · coherence "+coherence+" · "+
            (tone.hop_shift_hz?"FHSS start shift "+number(*tone.hop_shift_hz,2)+" Hz · ":"")+
            (unverified_alignment?"Phase alignment unverified · ":"")+frequency+time+
            " · "+scope_downmix_caption(tone.if_timebase)+" · "+
            (std::isfinite(tone.expected_phase)?"Blue reference · red measured":
                "Gray measured trace · reference unavailable")+" · impulse spikes";
    }
    return "Decoded tones · "+span+" · waiting for scored DATA in view";
}

std::string Waterfall::search_observation_caption() const {
    if(!search_observation_)return "No pending or failed acquisition aperture";
    std::ostringstream text;
    text<<"Below-cutoff raw acquisition aperture · sample "<<search_observation_->score_first_sample
        <<" · score "<<number(search_observation_->score,2)<<" / "<<number(search_observation_->cutoff,2)
        <<" · not a DATA receipt, message history entry, or completion decision";
    return text.str();
}

BitmapSource Waterfall::search_observation_source(unsigned requested_width,unsigned requested_height) const {
    const auto receipt=search_observation_;
    const auto position_begin=position_begin_,position_count=position_count_;
    return BitmapSource([receipt,position_begin,position_count](const BitmapRequest& request,const BitmapSink& sink,bool color_enabled) {
        if(!receipt||receipt->detector.empty()||!request.width||!request.height||
           !request.damage.width||!request.damage.height)return;
        if(request.width>maximum_dimension||request.height>maximum_dimension)
            throw std::invalid_argument("Matrix raw acquisition dimensions exceed the display bound");
        if(request.damage.x>=request.width||request.damage.y>=request.height)return;
        const auto width=std::min(request.damage.width,request.width-request.damage.x);
        const auto height=std::min(request.damage.height,request.height-request.damage.y);
        const auto format=request.monochrome?PixelFormat::mono1:
            color_enabled&&request.supports_rgb24?PixelFormat::rgb24:PixelFormat::gray8;
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        const auto rows=std::span<const matrix::DetectorRow>(receipt->detector);
        std::vector<unsigned char> output(pixel_row_bytes(width,format));
        for(unsigned y=request.damage.y;y<request.damage.y+height;++y) {
            std::fill(output.begin(),output.end(),0);
            const auto row_index=std::min(rows.size()-1,static_cast<std::size_t>(
                static_cast<std::uint64_t>(y)*rows.size()/request.height));
            const auto& row=rows[row_index];
            const auto tone=tone_footprint(row.position,position_begin,position_count,request.width);
            const bool bracket=on_tone_bracket(y,row_index,rows.size(),request.height);
            for(unsigned local_x=0;local_x<width;++local_x) {
                const auto x=request.damage.x+local_x;
                const auto position=position_begin+std::min(position_count-1,static_cast<std::size_t>(
                    static_cast<std::uint64_t>(x)*position_count/request.width));
                Color color=std::isfinite(row.power_db[position])?
                    level_color(normalized_value(row.power_db[position],WaterfallView::detector)):
                    empty_waterfall_color(position-position_begin);
                if(bracket&&tone.beside(x)&&((x+y)&1U)==0)color=rejected_tone;
                if(format==PixelFormat::rgb24) {
                    output[3*local_x]=color.red;output[3*local_x+1]=color.green;output[3*local_x+2]=color.blue;
                } else if(format==PixelFormat::gray8) {
                    output[local_x]=static_cast<unsigned char>((77U*color.red+150U*color.green+29U*color.blue)/256U);
                } else {
                    const unsigned luminance=(77U*color.red+150U*color.green+29U*color.blue)/256U;
                    if(luminance>=bayer[y%4][x%4]*16+8)output[local_x/8]|=static_cast<unsigned char>(0x80U>>(local_x%8));
                }
            }
            sink(request.damage.x,y,{width,1,output.size(),format,output.data()});
        }
    },BitmapSampling::continuous,{requested_width,requested_height,0,0});
}

BitmapSource Waterfall::source(unsigned frequency_width) const {
    struct ScoredInterval {
        std::shared_ptr<const matrix::Receipt> receipt;
        const matrix::DetectorTrack* branch;
        const matrix::DetectorRow* row;
        std::uint64_t first, end;
    };
    struct SpectrumRow {
        std::shared_ptr<const matrix::CaptureRow> capture;
        SpectrumRef spectrum;
    };
    const auto end = selected_capture_end();
    const auto duration = waterfall_window_samples();
    const auto first = end > duration ? end - duration : 0;
    const auto view = view_;
    const auto track = track_;
    const auto follow = follow_;
    const auto profile = profile_.value_or(matrix::Profile{});
    const auto averaged = averaged_replay_;
    const auto spectrum_range = relative_spectrum_range(averaged, profile.sub9());
    const auto raw_ceiling = replay_spectrum_ceiling_db_;
    const auto receiving = view == WaterfallView::receive_spectrum;
    const auto raw_view = view == WaterfallView::fft_power;
    const auto selected_spectrum = receiving ? selected_receive_spectrum() : std::nullopt;
    const auto fft_samples = selected_spectrum ? selected_spectrum->fft_samples : matrix::cell_samples;
    const auto bins = receiving ? receive_bins(profile, position_begin_, position_count_, carrier_guard_hz_, fft_samples,
                                               averaged, profile_.has_value() && carrier_band_visible_ && !explicit_position_range_) :
        raw_view ? capture_bins(profile, position_begin_, position_count_, carrier_guard_hz_,
                                profile_.has_value() && carrier_band_visible_ && !explicit_position_range_) :
        CaptureBins{position_begin_, position_count_, matrix::first_bin};
    std::vector<std::shared_ptr<const matrix::CaptureRow>> captures;
    std::vector<std::pair<std::uint64_t,unsigned>> boundaries;
    std::vector<SpectrumRow> spectra;
    const auto oldest = std::lower_bound(live_rows_.begin(),live_rows_.end(),first,
        [](const LiveRow& row,std::uint64_t sample) {
            return row.capture->first_sample+row.capture->sample_count<=sample;
        });
    for (auto row = oldest; row != live_rows_.end(); ++row) {
        const auto& capture = row->capture;
        if (capture->first_sample >= end && !(receiving && averaged)) break;
        if (capture->first_sample < end) captures.push_back(capture);
        if (row->break_height && capture->first_sample < end)
            boundaries.emplace_back(capture->first_sample,row->break_height);
        if (!selected_spectrum) continue;
        auto spectrum = receive_spectrum(*row);
        if (!spectrum) continue;
        if (spectrum->first >= end) break;
        if (spectrum->fft_samples == fft_samples && spectrum->power_db.size() >= bins.begin + bins.count &&
            (!replay_through_ || !follow_ || spectrum->end <= end))
            spectra.push_back({capture, std::move(*spectrum)});
    }

    // A scored interval is data in its own coordinate grid. Its power is
    // defined over the detector aperture, independently of the short raw FFT
    // snapshots retained in that part of the capture.
    std::vector<ScoredInterval> scores;
    std::optional<ScoredInterval> sought;
    visit_detector_rows(first,end,[&](const RowRef& reference,auto row_first,auto row_end) {
        const auto& receipt=*reference.receipt;
        const auto rows=rows_for_track(receipt,track);
        const ScoredInterval interval{reference.receipt,branch_for_track(receipt,track),&rows[reference.index],
            row_first,row_end};
        if(live_seek_&&reference.receipt==live_seek_->data.receipt&&reference.index==live_seek_->data.index)
            sought=interval;
        else scores.push_back(interval);
        return false;
    });
    if(sought)scores.push_back(*sought);
    return BitmapSource([captures=std::move(captures),boundaries=std::move(boundaries),spectra=std::move(spectra),scores=std::move(scores),
                         view,track,follow,bins,profile,first,end,duration,raw_view,receiving,spectrum_range,
                         raw_ceiling,fft_samples,interrupted=interruption_.pending()]
        (const BitmapRequest& request, const BitmapSink& sink, bool color_enabled) {
        if (!request.width || !request.height || !request.damage.width || !request.damage.height || !duration) return;
        if (request.width > maximum_dimension || request.height > maximum_dimension)
            throw std::invalid_argument("Matrix waterfall dimensions exceed the display bound");
        if (request.damage.x >= request.width || request.damage.y >= request.height) return;
        const auto width = std::min(request.damage.width, request.width - request.damage.x);
        const auto height = std::min(request.damage.height, request.height - request.damage.y);
        const auto format = request.monochrome ? PixelFormat::mono1 :
            color_enabled && request.supports_rgb24 ? PixelFormat::rgb24 : PixelFormat::gray8;
        struct PixelTime {
            const matrix::CaptureRow* capture = nullptr;
            const ScoredInterval* score = nullptr;
            unsigned capture_first = 0, capture_end = 0, score_first = 0, score_end = 0;
            std::size_t spectrum_first = 0, spectrum_end = 0;
        };
        std::vector<PixelTime> timeline(height);
        const auto y_at=[&](std::uint64_t sample) {
            return static_cast<long double>(duration-(end-sample))*request.height/duration;
        };
        const auto pixels=[&](std::uint64_t interval_first,std::uint64_t interval_end) {
            return std::pair{static_cast<unsigned>(std::floor(y_at(std::max(first,interval_first)))),
                std::min(request.height,static_cast<unsigned>(std::ceil(y_at(std::min(end,interval_end)))))};
        };
        // Draw boundaries in display pixels so even a short capture cell
        // remains visible at large time scales and on partial redraws.
        std::vector<bool> breaks(height);
        const auto mark_break=[&](unsigned start,unsigned thickness) {
            thickness=std::min(request.height,thickness);
            start=std::min(start,request.height-thickness);
            for(auto y=std::max(start,request.damage.y);
                y<std::min(start+thickness,request.damage.y+height);++y)
                breaks[y-request.damage.y]=true;
        };
        for(const auto& [sample,thickness]:boundaries)
            if(sample>=first&&sample<end)
                mark_break(static_cast<unsigned>(std::floor(y_at(sample))),thickness);
        if(interrupted&&follow&&end)mark_break(request.height,theme::waterfall_break_height);
        for(const auto& capture:captures) {
            const auto [y0,y1]=pixels(capture->first_sample,capture->first_sample+capture->sample_count);
            for(auto y=std::max(y0,request.damage.y);y<std::min(y1,request.damage.y+height);++y) {
                auto& time=timeline[y-request.damage.y];
                time.capture=capture.get();
                time.capture_first=y0;
                time.capture_end=y1;
            }
        }
        for (std::size_t index = 0; index < spectra.size(); ++index) {
            const auto& spectrum = spectra[index].spectrum;
            const auto [y0, y1] = pixels(spectrum.first, spectrum.end);
            for (auto y = std::max(y0, request.damage.y); y < std::min(y1, request.damage.y + height); ++y) {
                auto& time = timeline[y - request.damage.y];
                if (time.spectrum_end == 0) time.spectrum_first = index;
                time.spectrum_end = index + 1;
            }
        }
        for(const auto& score:scores) {
            const auto [y0,y1]=pixels(score.first,score.end);
            for(auto y=std::max(y0,request.damage.y);y<std::min(y1,request.damage.y+height);++y) {
                auto& time=timeline[y-request.damage.y];
                time.score=&score;
                time.score_first=y0;
                time.score_end=y1;
            }
        }

        std::vector<unsigned char> output(pixel_row_bytes(width, format));
        // Use mean power over each raster time pixel. If pixels outnumber
        // observations, retain the nearest physical observation unchanged.
        const auto fft_levels = [&](const PixelTime& time, unsigned y, std::span<double> levels,
                                    std::optional<double>& ceiling_db) {
            std::ranges::fill(levels, 0.);
            double weight_sum = 0.;
            const auto& latest = spectra[time.spectrum_end - 1].spectrum;
            for (auto index = time.spectrum_first; index < time.spectrum_end; ++index) {
                const auto& spectrum = spectra[index].spectrum;
                if (spectrum.noise_db.has_value() != latest.noise_db.has_value() ||
                    bool(spectrum.live_average) != bool(latest.live_average)) continue;
                const auto bottom = std::min(static_cast<long double>(y + 1), y_at(std::min(end, spectrum.end)));
                const auto top = std::max(static_cast<long double>(y), y_at(std::max(first, spectrum.first)));
                const auto weight = static_cast<double>(bottom - top);
                if (weight <= 0.) continue;
                ceiling_db = std::max(ceiling_db, spectrum.ceiling_db);
                const auto power_db = spectrum.power_db.subspan(bins.begin, bins.count);
                for (std::size_t bin = 0; bin < bins.count; ++bin) {
                    if (std::isfinite(power_db[bin]))
                        levels[bin] += weight * std::pow(10., (power_db[bin] - spectrum.noise_db.value_or(0)) / 10.);
                }
                weight_sum += weight;
            }
            if (weight_sum > 0.) for (auto& level : levels)
                level = level > 0. ? 10. * std::log10(level / weight_sum) : -std::numeric_limits<double>::infinity();
        };
        std::vector<double> merged_levels(receiving ? bins.count : 0);
        constexpr unsigned bayer[4][4] = {{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        for (unsigned y = request.damage.y; y < request.damage.y + height; ++y) {
            std::fill(output.begin(), output.end(), 0);
            const auto& time=timeline[y-request.damage.y];
            const auto* capture=time.capture;
            const auto* score=time.score;
            const auto* detector=score&&!raw_view&&!receiving?score->row:nullptr;
            const auto raw = capture&&raw_view ? capture_power(*capture, profile) : std::span<const float>{};
            const bool use_raw=raw.size()>=bins.begin+bins.count;
            const auto tone_sample=capture?capture->first_sample+capture->sample_count/2:0;
            const auto* spectrum = time.spectrum_end ? &spectra[time.spectrum_end - 1].spectrum : nullptr;
            const auto merged = spectrum && time.spectrum_end - time.spectrum_first > 1;
            auto spectrum_ceiling = spectrum ? spectrum->ceiling_db : std::nullopt;
            if (merged) fft_levels(time, y, merged_levels, spectrum_ceiling);
            const auto row_range = spectrum && spectrum->live_average && spectrum->looks >= minimum_narrow_spectrum_looks ?
                relative_spectrum_range(true, false) : spectrum_range;
            const auto padded = spectrum && spectrum->aperture_samples < spectrum->fft_samples && bins.count < request.width;
            const auto spectrum_level = [&](std::size_t candidate) {
                return merged ? static_cast<float>(merged_levels[candidate]) :
                    spectrum->power_db[bins.begin + candidate] - spectrum->noise_db.value_or(0);
            };
            int position=-1;
            bool bracket=false,rejected=false;
            if(score&&(track!=WaterfallTrack::automatic||receipt_is_data(*score->receipt))) {
                if(view==WaterfallView::detector) {
                    position=score->row->position;
                    bracket=on_tone_bracket(y,time.score_first,time.score_end);
                }
                if(view==WaterfallView::fft_power&&capture&&score->first<=tone_sample&&tone_sample<score->end) {
                    position=capture_tone_position(score->row->position,*score->receipt,score->branch,profile,
                                                   bins.first_bin,tone_sample);
                    bracket=on_tone_bracket(y,time.capture_first,time.capture_end);
                }
                if (receiving && spectrum && on_tone_bracket(y, time.score_first, time.score_end)) {
                    const auto after_midpoint = static_cast<std::uint64_t>((request.height - y - .5L) * duration / request.height);
                    const auto sample = end - std::min(end, after_midpoint);
                    const auto in_score = std::clamp(sample, score->first, score->end - 1);
                    position = capture_tone_position(score->row->position, *score->receipt, score->branch,
                                                     profile, bins.first_bin, in_score, fft_samples);
                    bracket = true;
                }
                const auto& receipt=*score->receipt;
                rejected=track!=WaterfallTrack::automatic&&(score->branch?
                    score->branch->score<=score->branch->cutoff:receipt.score<=receipt.cutoff);
            }
            const auto tone = receiving ? spectrum_tone_footprint(position, bins, request.width) :
                tone_footprint(position, bins.begin, bins.count, request.width);
            const bool cursor=!follow&&end&&y+1==request.height;
            for (unsigned local_x = 0; local_x < width; ++local_x) {
                const auto x = request.damage.x + local_x;
                const auto bin=bins.begin+std::size_t(std::uint64_t(x)*bins.count/request.width);
                Color color=empty_waterfall_color(bin-bins.begin);
                if (spectrum) {
                    float level = -std::numeric_limits<float>::infinity();
                    if (padded) {
                        const auto coordinate = std::clamp((x + .5) * bins.count / request.width - .5,
                            0., double(bins.count - 1));
                        const auto lower = static_cast<std::size_t>(coordinate);
                        const auto a = spectrum_level(lower);
                        const auto b = spectrum_level(std::min(lower + 1, bins.count - 1));
                        level = std::isfinite(a) && std::isfinite(b) ? std::lerp(a, b, float(coordinate - lower)) :
                            spectrum_level(bin - bins.begin);
                    } else {
                        const auto first_bin = bin - bins.begin;
                        const auto after_bin = std::max(first_bin + 1, std::size_t(std::uint64_t(x + 1) * bins.count / request.width));
                        for (auto candidate = first_bin; candidate < after_bin; ++candidate) {
                            const auto value = spectrum_level(candidate);
                            if (std::isfinite(value)) level = std::max(level, value);
                        }
                    }
                    color = level_color(normalized_spectrum_power(level, spectrum->noise_db.has_value(),
                                                                  row_range, spectrum_ceiling));
                } else if(use_raw) {
                    const auto power_db=raw[bin];
                    color=level_color(normalized_spectrum_power(power_db-capture->noise_reference_db.value_or(0),
                        capture->noise_reference_db.has_value(), modeled_fft_range, raw_ceiling));
                } else if(detector) {
                    color=level_color(normalized_value(row_value(*detector,view,static_cast<unsigned>(bin)),view,
                        profile.long_tone_energy()));
                }
                if(cursor&&on_waterfall_cursor(x,request.width,tone))color=waterfall_cursor;
                if(bracket&&tone.beside(x)&&(!rejected||((x+y)&1U)==0))
                    color=rejected?rejected_tone:admitted_tone;
                if(breaks[y-request.damage.y])
                    color=format==PixelFormat::rgb24?Color{theme::waterfall_break.red,theme::waterfall_break.green,theme::waterfall_break.blue}:
                        Color{255,255,255};
                if (format == PixelFormat::rgb24) {
                    output[3 * local_x] = color.red;
                    output[3 * local_x + 1] = color.green;
                    output[3 * local_x + 2] = color.blue;
                } else if (format == PixelFormat::gray8) {
                    output[local_x] = static_cast<unsigned char>(
                        (77U * color.red + 150U * color.green + 29U * color.blue) / 256U);
                } else {
                    const unsigned luminance = (77U * color.red + 150U * color.green + 29U * color.blue) / 256U;
                    if (luminance >= bayer[y % 4][x % 4] * 16 + 8)
                        output[local_x / 8] |= static_cast<unsigned char>(0x80U >> (local_x % 8));
                }
            }
            sink(request.damage.x, y, {width, 1, output.size(), format, output.data()});
        }
    }, BitmapSampling::continuous, {frequency_width, 1, 0, 0});
}

std::string Waterfall::transmit_preview_caption() const {
    if(!transmit_preview_||transmit_preview_->rows.empty())
        return "No emitted composite preview generated · expected transmitter output, not a receiver observation";
    const auto& preview=*transmit_preview_;
    const auto first=preview.rows.front().first_sample;
    const auto last=preview.rows.back().first_sample;
    const auto duration=(last-first+matrix::preview_columns)/static_cast<double>(preview.iq_rate);
    std::ostringstream text;
    text<<"Expected emitted composite · TX preview only";
    if(preview.coded_glide_limit_ms>0.)
        text<<" · Adaptive transitions up to "<<number(preview.coded_glide_limit_ms,1)<<" ms";
    text<<" · AWGN reference "
        <<number(preview.noise_reference_db,1)<<" dB · "<<number(preview.first_hz,1)
        <<" to "<<number(preview.first_hz+(matrix::preview_columns-1)*preview.bin_spacing_hz,1)
        <<" Hz · "<<number(duration,2)<<" s · "<<matrix::preview_columns<<"-sample FFT · "<<preview.iq_rate<<" IQ samples/s";
    return text.str();
}

BitmapSource Waterfall::survey_source(std::vector<satellite::SpectrumRow> rows) {
    // Keep the same time and frequency scales while the buffer fills. Take
    // the peak over each pixel's footprint so a narrow carrier stays visible.
    return BitmapSource([rows=std::move(rows)](const BitmapRequest& req,const BitmapSink& sink,bool color) {
        const auto& d=req.damage;
        if(!d.width||!d.height||d.x>=req.width||d.y>=req.height)return;
        if(req.width>maximum_dimension||req.height>maximum_dimension)
            throw std::invalid_argument("Survey dimensions exceed the display bound");
        const auto w=std::min(d.width,req.width-d.x),h=std::min(d.height,req.height-d.y);
        constexpr auto bins=std::tuple_size_v<satellite::SpectrumRow>;
        constexpr auto history=satellite::spectrum_history_rows;
        const auto format=req.monochrome?PixelFormat::mono1:
            color&&req.supports_rgb24?PixelFormat::rgb24:PixelFormat::gray8;
        std::vector<unsigned char> line(pixel_row_bytes(w,format));
        for(unsigned y=d.y;y<d.y+h;++y) {
            const auto start=y*history/req.height;
            const auto end=std::min(rows.size(),((y+1)*history+req.height-1)/req.height);
            std::fill(line.begin(),line.end(),0);
            for(unsigned i=0;i<w;++i) {
                const auto x=d.x+i;
                const auto first=x*bins/req.width,last=((x+1)*bins+req.width-1)/req.width;
                std::uint8_t peak=0;
                for(auto j=start;j<end;++j) {
                    const auto& row=rows[rows.size()-1-j];
                    peak=std::max(peak,*std::max_element(row.begin()+first,row.begin()+last));
                }
                if(format==PixelFormat::rgb24) {
                    const auto c=waterfall_palette[peak];
                    line[3*i]=c.red;line[3*i+1]=c.green;line[3*i+2]=c.blue;
                } else if(format==PixelFormat::gray8)line[i]=peak;
                else if(peak>=128)line[i/8]|=static_cast<unsigned char>(0x80U>>(i%8));
            }
            sink(d.x,y,{w,1,line.size(),format,line.data()});
        }
    });
}

BitmapSource Waterfall::transmit_preview_source(unsigned requested_width) const {
    const auto preview=transmit_preview_;
    return BitmapSource([preview](const BitmapRequest& request,const BitmapSink& sink,bool color_enabled) {
        if(!preview||preview->rows.empty()||!request.width||!request.height||
           !request.damage.width||!request.damage.height)return;
        if(request.width>maximum_dimension||request.height>maximum_dimension)
            throw std::invalid_argument("Matrix TX preview dimensions exceed the display bound");
        if(request.damage.x>=request.width||request.damage.y>=request.height)return;
        const auto width=std::min(request.damage.width,request.width-request.damage.x);
        const auto height=std::min(request.damage.height,request.height-request.damage.y);
        const auto format=request.monochrome?PixelFormat::mono1:
            color_enabled&&request.supports_rgb24?PixelFormat::rgb24:PixelFormat::gray8;
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        std::vector<unsigned char> output(pixel_row_bytes(width,format));
        for(unsigned y=request.damage.y;y<request.damage.y+height;++y) {
            std::fill(output.begin(),output.end(),0);
            const auto visual_row=static_cast<std::size_t>(static_cast<std::uint64_t>(y)*preview->rows.size()/request.height);
            const auto& row=preview->rows[preview->rows.size()-1-std::min(visual_row,preview->rows.size()-1)];
            for(unsigned local_x=0;local_x<width;++local_x) {
                const auto x=request.damage.x+local_x;
                const auto column=std::min<std::size_t>(matrix::preview_columns-1,
                    static_cast<std::uint64_t>(x)*matrix::preview_columns/request.width);
                const auto value=row.power_db[column];
                const auto delta=value-preview->noise_reference_db;
                Color color=std::isfinite(value)?level_color(std::clamp((delta+18.)/36.,0.,1.)):
                    empty_waterfall_color(column);
                if(format==PixelFormat::rgb24) {
                    output[3*local_x]=color.red;output[3*local_x+1]=color.green;output[3*local_x+2]=color.blue;
                } else if(format==PixelFormat::gray8) {
                    output[local_x]=static_cast<unsigned char>((77U*color.red+150U*color.green+29U*color.blue)/256U);
                } else {
                    const unsigned luminance=(77U*color.red+150U*color.green+29U*color.blue)/256U;
                    if(luminance>=bayer[y%4][x%4]*16+8)output[local_x/8]|=static_cast<unsigned char>(0x80U>>(local_x%8));
                }
            }
            sink(request.damage.x,y,{width,1,output.size(),format,output.data()});
        }
    },BitmapSampling::continuous,{requested_width,1,0,0});
}

} // namespace datapump::gui::matrix_ui
