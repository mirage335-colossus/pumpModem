#include "waterfall.hpp"
#include "tone_scope.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iomanip>
#include <limits>
#include <numbers>
#include <sstream>
#include <stdexcept>

namespace datapump::gui::matrix_ui {
namespace {
using namespace datapump;

constexpr unsigned maximum_dimension = 16384;
constexpr std::size_t row_columns = matrix::grid_positions;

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

bool on_tone_bracket(unsigned y, std::size_t row, std::size_t rows, unsigned height) {
    const auto first = bin_edge(row, rows, height);
    const auto end = bin_edge(row + 1, rows, height);
    const auto length = std::min(3U, end - first);
    const auto top = first + (end - first - length) / 2;
    return y >= top && y < top + length;
}

bool on_waterfall_cursor(unsigned x, unsigned width, ToneFootprint tone) {
    const auto length = std::min(3U, width / 12);
    return (x < length || x >= width - length) && !tone.contains(x) && !tone.beside(x);
}

float row_value(const matrix::DetectorRow& row, WaterfallView view, unsigned position) {
    if (position >= row_columns) return std::numeric_limits<float>::quiet_NaN();
    switch (view) {
    case WaterfallView::detector:
    case WaterfallView::fft_power:
        return row.power_db[position];
    case WaterfallView::evidence:
        return row.evidence[position];
    }
    return std::numeric_limits<float>::quiet_NaN();
}

double normalized_value(float value, WaterfallView view) {
    if (!std::isfinite(value)) return 0.;
    if (view == WaterfallView::evidence)
        return std::clamp(static_cast<double>(value), 0., 1.);
    // One shared fixed scale, not per-row contrast stretching.
    return std::clamp((static_cast<double>(value) + 12.) / 30., 0., 1.);
}

double normalized_live_power(float value) {
    // Raw audio FFT levels are dBFS (usually well below the detector's
    // normalized scoring range), so keep a fixed readable -100 to -20 dBFS
    // scale instead of stretching each row independently.
    if (!std::isfinite(value)) return 0.;
    return std::clamp((static_cast<double>(value) + 100.) / 80., 0., 1.);
}

float capture_noise_db(const matrix::CaptureRow& row, std::size_t begin, std::size_t count) {
    std::array<float, matrix::grid_positions> reference{};
    const auto first=row.power_db.begin()+static_cast<std::ptrdiff_t>(begin);
    const auto end=std::copy_if(first,first+static_cast<std::ptrdiff_t>(count),reference.begin(),
        [](float value){return std::isfinite(value);});
    if(end==reference.begin())return 0;
    const auto median=reference.begin()+(end-reference.begin())/2;
    std::nth_element(reference.begin(),median,end);
    // Match the receiver's median-power/ln(2) noise reference in dB. In
    // simulation the observed signal has no audio full-scale reference.
    return *median-10.f*std::log10(std::numbers::ln2_v<float>);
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
std::pair<std::uint64_t,std::uint64_t> tone_interval(const matrix::Receipt& receipt,
        std::size_t index,const std::optional<matrix::Profile>& profile) {
    if(!profile||receipt.detector.size()>profile->tone_count()) {
        const auto start=receipt.score_first_sample+index*matrix::cell_samples;
        return {start,start+matrix::cell_samples};
    }
    const auto first_retained=profile->tone_count()-receipt.detector.size();
    const auto start=receipt.score_first_sample+profile->tone_offset(first_retained+index);
    return {start,start+profile->tone_samples()};
}
}

void Waterfall::push(std::shared_ptr<const matrix::Receipt> receipt) {
    if (!receipt || receipt->detector.empty()) return;
    // Scored detector rows annotate the already visible capture timeline at
    // their original sample positions; the raw spectrum remains untouched.
    if (!live_rows_.empty()) {
        for (std::size_t index = 0; index < receipt->detector.size(); ++index) {
            const auto [first,last]=row_interval({receipt,index});
            auto found=std::lower_bound(live_rows_.begin(),live_rows_.end(),first,
                [](const LiveRow& row,std::uint64_t sample) {
                    return row.capture->first_sample+row.capture->sample_count<=sample;
                });
            for(;found!=live_rows_.end()&&found->capture->first_sample<last;++found) {
                found->receipt = receipt;
                found->detector_index = index;
            }
        }
    }
    const auto append_start = receipt->detector.size() > history_capacity ?
        receipt->detector.size() - history_capacity : 0;
    const auto appended = receipt->detector.size() - append_start;
    const auto primary = receipt;
    rows_.reserve(std::min(history_capacity, rows_.size() + appended));
    for (std::size_t index = append_start; index < receipt->detector.size(); ++index)
        rows_.push_back({primary, index});
    const auto excess = rows_.size() > history_capacity ? rows_.size() - history_capacity : 0;
    if (excess) rows_.erase(rows_.begin(), rows_.begin() + static_cast<std::ptrdiff_t>(excess));
    if (!live_rows_.empty()) {
        // The live capture timeline owns selection while present.
    } else if (follow_) selected_row_ = 0;
    else {
        const auto selected_after_append = selected_row_ + appended;
        selected_row_ = rows_.empty() ? 0 : std::min(selected_after_append, rows_.size() - 1);
    }
}

void Waterfall::configure_profile(const matrix::Profile& profile) {
    profile_ = profile;
    set_zoom(zoom_);
    position_begin_ = profile.position_begin();
    // The spectrum includes the FFT bins between the keyed tone positions.
    position_count_ = profile.position_extent();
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
    const bool row_gap=capture.gap_before||capture.first_sample>live_iq_summary_last_end_;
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

void Waterfall::push_live(matrix::CaptureRow capture) {
    capture.sample_count=std::min(capture.sample_count,capture.iq.size());
    if(!capture.sample_count)return;
    const auto replay_noise_db=replay_through_?
        std::optional{capture_noise_db(capture,position_begin_,position_count_)}:std::nullopt;
    bool appended = false;
    const auto capture_sample = capture.first_sample;
    if (!live_rows_.empty() && capture_sample <= live_rows_.back().capture->first_sample) {
        const auto duplicate = std::lower_bound(live_rows_.begin(), live_rows_.end(), capture_sample,
            [](const LiveRow& row, std::uint64_t sample) { return row.capture->first_sample < sample; });
        if (duplicate != live_rows_.end() && duplicate->capture->first_sample == capture_sample) {
            duplicate->capture = std::make_shared<const matrix::CaptureRow>(std::move(capture));
            duplicate->replay_noise_db=replay_noise_db;
            reset_iq_summary();
            for(const auto& row:live_rows_)append_iq_summary(*row.capture);
        } else {
            live_rows_.clear();
            rows_.clear();
            selected_row_ = 0;
            live_seek_.reset();
            reset_iq_summary();
        }
    }
    if (live_rows_.empty() || capture_sample > live_rows_.back().capture->first_sample) {
        live_rows_.push_back({std::make_shared<const matrix::CaptureRow>(std::move(capture)), {}, 0,replay_noise_db});
        appended = true;
        append_iq_summary(*live_rows_.back().capture);
    }
    if (live_rows_.size() > history_capacity)
        live_rows_.erase(live_rows_.begin(), live_rows_.begin() +
            static_cast<std::ptrdiff_t>(live_rows_.size() - history_capacity));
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
            live_seek_.reset();
        }
        selected_row_ = static_cast<std::size_t>(live_rows_.end() - anchor - 1);
    }
}

void Waterfall::clear() {
    rows_.clear();
    live_rows_.clear();
    search_observation_.reset();
    replay_through_.reset();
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
    auto interval=tone_interval(receipt,row.index,profile_);
    if(profile_&&receipt.detector.size()<=profile_->tone_count()) {
        const auto slot=profile_->tone_count()-receipt.detector.size()+row.index;
        const auto tone=std::ranges::lower_bound(receipt.scope_tones,slot,{},&matrix::ScopeTone::slot);
        if(tone!=receipt.scope_tones.end()&&tone->slot==slot)
            return {tone->first_sample,tone->end_sample};
    }
    if(row.index+1==receipt.detector.size()&&receipt.scope_sample_count)
        interval.second=std::max(interval.second,receipt.scope_first_sample+receipt.scope_sample_count);
    return interval;
}

Waterfall::Cursor Waterfall::cursor() const {
    if(!live_rows_.empty()) {
        const auto& row=live_rows_[live_rows_.size()-1-selected_row_];
        const auto& capture=*row.capture;
        if(live_seek_)return {capture.first_sample,live_seek_->sample+1,live_seek_->data.receipt};
        if(replay_through_&&follow_)
            return {capture.first_sample,*replay_through_,rows_.empty()?nullptr:rows_.back().receipt};
        return {capture.first_sample,capture.first_sample+capture.sample_count,row.receipt};
    }
    if(const auto* row=selected_ref()) {
        const auto [first,end]=row_interval(*row);
        return {first,end,row->receipt};
    }
    return {};
}

bool Waterfall::seek_data(std::uint64_t sample,std::uint64_t ordinal) {
    for(std::size_t age=0;age<rows_.size();++age) {
        const auto& row=rows_[rows_.size()-1-age];
        if(row.receipt->decision!=matrix::Decision::data||row.receipt->ordinal!=ordinal)continue;
        const auto [first,end]=row_interval(row);
        if(sample<first||sample>=end)continue;
        if(live_rows_.empty()) {
            select_row(age);
            return true;
        }
        const auto after=std::ranges::upper_bound(live_rows_,sample,{},
            [](const LiveRow& live){return live.capture->first_sample;});
        if(after==live_rows_.begin())return false;
        const auto& capture=*(after-1)->capture;
        if(sample>=capture.first_sample+capture.sample_count&&(!replay_through_||sample>=*replay_through_))
            return false;
        // A live FFT row can straddle DATA and quiet. Use the exact DATA
        // aperture when replay uses the nearest retained capture row as well.
        select_row(static_cast<std::size_t>(live_rows_.end()-after));
        live_seek_=LiveSeek{sample,row};
        return true;
    }
    return false;
}

const Waterfall::RowRef* Waterfall::selected_ref() const {
    if(live_seek_)return &live_seek_->data;
    if(replay_through_&&follow_&&!rows_.empty())return &rows_.back();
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

const matrix::DetectorRow* Waterfall::selected() const {
    const auto* row = selected_ref();
    if (!row) return nullptr;
    const auto branch_rows = rows_for_track(*row->receipt, track_);
    return row->index < branch_rows.size() ? &branch_rows[row->index] : nullptr;
}

std::string Waterfall::inspector_text() const {
    if (!live_rows_.empty()&&!live_seek_&&!(replay_through_&&follow_&&!rows_.empty())) {
        const auto& live = live_rows_[live_rows_.size() - 1 - std::min(selected_row_, live_rows_.size() - 1)];
        if (!live.receipt) {
            const auto low = matrix::grid_center_hz + (profile_ ? profile_->nominal_shift_hz : 0) +
                position_hz(position_begin_);
            float peak=-std::numeric_limits<float>::infinity();
            for (const auto value : std::span(live.capture->power_db).subspan(position_begin_, position_count_))
                if (std::isfinite(value)) peak = std::max(peak, value);
            return std::string(replay_through_?"Replayed capture · detector pending · sample ":
                "Live capture · detector pending · sample ") +
                std::to_string(live.capture->first_sample) + " · peak " + number(peak-live.replay_noise_db.value_or(0), 1) +
                (live.replay_noise_db?" dB above bin noise":" dBFS") + " · audio grid begins " + number(low, 1) + " Hz" +
                (live.capture->gap_before ? (replay_through_?" · unsampled interval before row":" · input gap before row") : "");
        }
        if (live.receipt->decision == matrix::Decision::uncertain)
            return "Live capture scored · receiver evidence uncertain";
        if (live.receipt->decision != matrix::Decision::data)
            return "Live capture scored · no DATA at this scheduled opportunity";
    }
    const auto* reference = selected_ref();
    const auto* row = selected();
    if (!reference) return "Waiting for Matrix receiver observations";
    if (!row) return "Selected branch has no corresponding row";
    const auto& receipt = *reference->receipt;
    if (track_ == WaterfallTrack::automatic &&
        !receipt_is_data(receipt))
        return receipt.decision == matrix::Decision::uncertain ?
            "Receiver evidence is inconclusive" : "No admitted DATA in this block";
    if (row->position < 0 || row->position >= static_cast<int>(row_columns))
        return "Selected row has no tone maximum";
    const auto position = static_cast<unsigned>(row->position);
    const auto branch = branch_for_track(receipt, track_);
    const auto branch_score = branch ? branch->score : receipt.score;
    const auto branch_cutoff = branch ? branch->cutoff : receipt.cutoff;
    const auto carrier = branch ? branch->carrier_hz : receipt.carrier_hz;
    const auto window = branch ? branch->coherent_window : receipt.coherent_window;
    const auto statistical = branch ? branch->statistical : receipt.statistical;
    const auto clock = branch ? branch->clock_ppm : receipt.clock_ppm;
    const auto drift = branch ? branch->drift_hz_per_second : receipt.drift_hz_per_second;
    const auto frequency = matrix::grid_center_hz + receipt.nominal_shift_hz + carrier + position_hz(position);
    const auto phase = phase_ == WaterfallPhase::corrected ? row->corrected_phase : row->raw_phase;
    std::ostringstream output;
    output << "Position " << position << " · " << number(frequency, 2)
           << " Hz · " << number(row->power_db[position], 1) << " dB · "
           << (phase_ == WaterfallPhase::corrected ? "corrected" : "raw")
           << " phase " << number(phase * 180. / 3.14159265358979323846, 1)
           << "° · block score " << number(branch_score, 2)
           << " / " << number(branch_cutoff, 2)
           << (branch_score > branch_cutoff ? " · above cutoff" : " · at or below cutoff");
    if (window) output << " · coherent window " << window;
    if (statistical) output << " · diffuse covariance";
    if (clock != 0) output << " · clock " << number(clock, 1) << " ppm";
    if (drift != 0) output << " · drift " << number(drift, 4) << " Hz/s";
    return output.str();
}

std::string Waterfall::decision_text() const {
    const auto* reference = selected_ref();
    if (!reference) return live_rows_.empty()?"Waiting for a scored Matrix receipt":
        replay_through_?"Replay has reached no scored receipt\nRaw FFT and IQ are observations only":
        "Live capture pending detector scoring\nRaw FFT and IQ are observations only";

    const auto& receipt = *reference->receipt;
    std::ostringstream output;
    output << decision_name(receipt.decision);
    if (receipt.payload) output << " · word " << *receipt.payload;
    output << (receipt.address_mode == matrix::AddressMode::utc ? "\nUTC address " : "\nOrdinal ")
           << receipt.ordinal << " · block score " << number(receipt.score, 2)
           << " / " << number(receipt.cutoff, 2);

    if (track_ == WaterfallTrack::automatic) {
        if (receipt.decision == matrix::Decision::data) {
            const auto coherent = receipt.coherent_window != 0 || receipt.statistical;
            output << "\nAutomatic " << (coherent ? "coherent" : "per-tone") << " decision branch";
            if (const auto* row = selected(); row && row->position >= 0)
                output << " · tone row " << reference->index + 1 << " of " << receipt.detector.size();
        } else {
            output << "\nNo admitted DATA candidate";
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
    const auto shift = profile_ ? profile_->nominal_shift_hz : 0;
    const auto low = matrix::grid_center_hz + shift + position_hz(position_begin_);
    const auto high = matrix::grid_center_hz + shift + position_hz(position_begin_ + position_count_ - 1);
    std::ostringstream text;
    text << number(low, 1) << "–" << number(high, 1)
         << " Hz audio · tune " << matrix::grid_center_hz + shift << " Hz";
    if(zoom_)text << " · " << history_viewport_rows() << " rows in view";
    return text.str();
}

std::string Waterfall::live_caption() const {
    std::ostringstream text;
    if (live_rows_.empty()) return "Waiting for live IQ capture";
    if (!follow_) {
        const auto end=selected_capture_end();
        return "History · "+number(end/static_cast<double>(iq_rate()),2)+
            " s · "+inspector_text();
    }
    text << "Live capture · " << iq_rate() << " IQ samples/s";
    if (!live_rows_.empty()) {
        const auto first = live_rows_.front().capture->first_sample;
        const auto& last = *live_rows_.back().capture;
        const auto gap_count = std::count_if(live_rows_.begin(), live_rows_.end(),
            [](const LiveRow& row) { return row.capture->gap_before; });
        text << " · samples " << first << "–" << last.first_sample
             << " · " << number((last.first_sample - first + last.sample_count) / static_cast<double>(iq_rate()), 1)
             << " s scrollback · " << live_rows_.size() << "/" << history_capacity << " rows"
             << " · " << gap_count << " input gaps";
    }
    return text.str();
}

std::string Waterfall::phase_caption() const {
    const auto* reference = selected_ref();
    if (!reference) return "Waiting for receipt";
    const auto& receipt = *reference->receipt;
    const auto rows = rows_for_track(receipt, track_);
    if (track_ == WaterfallTrack::automatic && !receipt_is_data(receipt))
        return receipt.decision == matrix::Decision::uncertain ? "No admitted DATA" : "Scored absence";
    if (reference->index >= rows.size()) return "Branch unavailable";
    const auto& selected_row = rows[reference->index];
    const auto selected_phase = phase_ == WaterfallPhase::corrected ?
        selected_row.corrected_phase : selected_row.raw_phase;
    if (selected_row.position < 0 || !std::isfinite(selected_phase))
        return "No tone phase";
    const auto label = std::string(track_ == WaterfallTrack::automatic ? "Phase" : "Exploratory phase") +
        " ±180° · tone " + std::to_string(reference->index + 1) + "/" + std::to_string(rows.size());
    return zoom_ ? label + " · " + number(static_cast<double>(scope_window_samples())/iq_rate()) +
        " s window" : label;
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
            for (std::size_t index=0;index<rows.size();++index) {
                const auto& row=rows[index];
                const auto value = phase_ == WaterfallPhase::corrected ? row.corrected_phase : row.raw_phase;
                auto position=static_cast<double>(index)/static_cast<double>(std::max<std::size_t>(1,rows.size()-1));
                if(zoom_) {
                    const auto [first,last]=row_interval({reference->receipt,index});
                    const auto age=end-std::min(end,last);
                    position=first<end&&age<=duration?1.-static_cast<double>(age)/static_cast<double>(duration):-1.;
                    // Mark the selected observation at the shared cursor even
                    // when the live capture bin straddles two fitted tones.
                    if(index==reference->index)position=1.;
                }
                positions.push_back(position);
                has_phase.push_back(position>=0&&index<=reference->index&&row.position>=0&&std::isfinite(value));
                phase.push_back(value);
            }
            selected_index = reference->index;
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
    const auto center_hz=matrix::grid_center_hz+(profile_?profile_->nominal_shift_hz:0);
    const auto rate=static_cast<double>(iq_rate());
    const auto iq_span = "I/Q baseband ±" + number(rate / 2., 0) +
        " Hz · audio tune " + number(center_hz,0) + " Hz";
    const auto word_samples=profile_?profile_->block_samples():matrix::Profile{}.block_samples();
    const auto desired=scope_window_samples();
    const auto window_label=number(desired/rate,2)+" s window";
    if (!live_rows_.empty()) {
        const auto anchor=live_rows_.size()-1-std::min(selected_row_,live_rows_.size()-1);
        const auto end=selected_capture_end();
        const auto requested_first=end>desired?end-desired:0;
        const auto available_first=live_iq_summary_enabled_&&!live_iq_summary_.empty() ?
            live_iq_summary_.front().first_sample : live_rows_.front().capture->first_sample;
        const auto first=std::max(available_first,requested_first);
        const auto actual=std::min<std::uint64_t>(end-first,desired);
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
        const auto word_seconds=word_samples/rate;
        return std::string(selected_ref() ? "Captured IQ · detector scored · " : "Captured IQ · waiting for detector · ") +
            "ending at sample " + std::to_string(end) + " · " + window_label + " · configured word " +
            number(word_seconds,2) + " s · " + number(actual/rate,2) + " s history" +
            (live_iq_summary_enabled_ ? " · buffered overview" : "") +
            (gaps ? " · " + std::to_string(gaps) + (replay_through_?" unsampled intervals marked":" input gaps marked") : "") +
            " · " + iq_span;
    }
    const auto* reference=selected_ref();
    const auto receipt=reference?reference->receipt:search_observation_;
    if(!receipt)return "Waiting for received IQ samples · " + window_label + " · " + iq_span;
    const auto& observed=*receipt;
    if(observed.scope_iq.empty()||!observed.scope_sample_count)return "No observed IQ scope samples in this receipt · " + iq_span;
    if(!reference)return "Raw acquisition observation · below cutoff · not DATA or closure · " + iq_span;
    const auto end=selected_capture_end();
    const auto first=std::max(observed.scope_first_sample,end>desired?end-desired:0);
    const auto observed_end=std::min(end,observed.scope_first_sample+observed.scope_sample_count);
    const auto observed_count=observed_end>first?observed_end-first:0;
    const auto duration=observed_count/rate;
    const auto expected=profile_?profile_->block_samples():0;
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
    const auto word=profile_.value_or(matrix::Profile{}).block_samples();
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
        const auto first=std::max(available_first,requested_first);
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
    const matrix::Receipt* previous=nullptr;
    for(const auto& row:rows_) {
        if(row.receipt.get()==previous)continue;
        previous=row.receipt.get();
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
        const auto& tones=receipt->scope_tones;
        const auto visible=std::ranges::upper_bound(tones,first,{},&matrix::ScopeTone::end_sample);
        if(visible!=tones.end()&&(zoom_?visible->first_sample<timeline.end:visible->end_sample<=timeline.end))
            timeline.receipts.push_back(receipt);
    };
    if(live_seek_)include(live_seek_->data.receipt);
    const matrix::Receipt* previous=nullptr;
    for(const auto& row:rows_) {
        if(!row.receipt||row.receipt.get()==previous)continue;
        previous=row.receipt.get();
        if(previous->decision!=matrix::Decision::data||(live_seek_&&row.receipt==live_seek_->data.receipt))continue;
        include(row.receipt);
    }
    if(live_seek_)std::ranges::sort(timeline.receipts,{},[](const auto& receipt){
        return receipt->first_sample;
    });
    return timeline;
}

BitmapSource Waterfall::tone_source(unsigned width,unsigned height,bool fallback_to_iq) const {
    auto timeline=tone_timeline();
    if(fallback_to_iq&&timeline.receipts.empty())return scope_source(width,height);
    return tone_scope_source(std::move(timeline.receipts),timeline.end,timeline.duration,width,height,zoom_!=0);
}

std::string Waterfall::tone_caption(bool fallback_to_iq) const {
    const auto timeline=tone_timeline();
    if(fallback_to_iq&&timeline.receipts.empty())return scope_caption();
    const bool unverified_alignment=std::ranges::any_of(timeline.receipts,[](const auto& receipt) {
        const auto& tone=receipt->scope_tones.front();
        return std::isfinite(tone.expected_phase)&&!tone.phase_alignment_verified;
    });
    const auto rate=static_cast<double>(iq_rate());
    const auto span=number(timeline.duration/rate,2)+" s window";
    const auto first=timeline.end>timeline.duration?timeline.end-timeline.duration:0;
    for(auto row=timeline.receipts.rbegin();row!=timeline.receipts.rend();++row) {
        const auto& tones=(*row)->scope_tones;
        const auto upper=zoom_?std::ranges::lower_bound(tones,timeline.end,{},&matrix::ScopeTone::first_sample):
            std::ranges::upper_bound(tones,timeline.end,{},&matrix::ScopeTone::end_sample);
        if(upper==tones.begin())continue;
        const auto& tone=*(upper-1);
        if(tone.end_sample<=first)continue;
        const auto& receipt=**row;
        const auto elapsed=(tone.first_sample-receipt.first_sample+(tone.end_sample-tone.first_sample)/2.)/rate;
        const auto tone_offset=position_hz(static_cast<std::size_t>(tone.position));
        const auto fitted_audio=matrix::grid_center_hz+receipt.nominal_shift_hz+
            (tone_offset+receipt.scope_carrier_hz)*(1.+receipt.clock_ppm*1.e-6)+
            receipt.drift_hz_per_second*elapsed;
        const auto coherence=std::isfinite(tone.coherence)?number(tone.coherence*100,0)+"%":"unavailable";
        return "Tone "+std::to_string(tone.slot+1)+" · coherence "+coherence+" · "+
            (unverified_alignment?"Phase alignment unverified · ":"")+
            number(fitted_audio,2)+" Hz · "+number(timeline.end/rate,2)+
            " s end · "+span+" · "+number(tone.if_timebase.frequency_hz(),1)+" Hz downmix · "+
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
    const auto viewport_rows=history_viewport_rows();
    if (!live_rows_.empty()) {
        auto live = live_rows_;
        if(live_seek_) {
            auto& row=live[live.size()-1-selected_row_];
            row.receipt=live_seek_->data.receipt;
            row.detector_index=live_seek_->data.index;
        }
        const auto begin = position_begin_, count = position_count_;
        const auto selected_age = selected_row_;
        const auto follow = follow_;
        const auto view = view_;
        const auto track = track_;
        return BitmapSource([live, begin, count, selected_age, follow, view, track, viewport_rows]
            (const BitmapRequest& request,const BitmapSink& sink,bool color_enabled) {
            if(!request.width||!request.height||!request.damage.width||!request.damage.height)return;
            if(request.width>maximum_dimension||request.height>maximum_dimension)
                throw std::invalid_argument("Matrix live waterfall dimensions exceed the display bound");
            if(request.damage.x>=request.width||request.damage.y>=request.height)return;
            const auto width=std::min(request.damage.width,request.width-request.damage.x);
            const auto height=std::min(request.damage.height,request.height-request.damage.y);
            const auto format=request.monochrome?PixelFormat::mono1:
                color_enabled&&request.supports_rgb24?PixelFormat::rgb24:PixelFormat::gray8;
            const Color gap{95,75,52};
            constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
            std::vector<unsigned char> output(pixel_row_bytes(width,format));
            for(unsigned y=request.damage.y;y<request.damage.y+height;++y) {
                std::fill(output.begin(),output.end(),0);
                const auto visual=static_cast<std::size_t>(std::uint64_t(y)*viewport_rows/request.height);
                const auto age=selected_age+(viewport_rows-1-visual);
                const bool has_row=age<live.size();
                const LiveRow* row=has_row?&live[live.size()-1-age]:nullptr;
                const matrix::DetectorRow* scored_row=nullptr;
                const matrix::Receipt* receipt=nullptr;
                const matrix::DetectorTrack* branch=nullptr;
                if(row&&row->receipt) {
                    receipt=row->receipt.get();
                    branch=branch_for_track(*receipt,track);
                    const auto branch_rows=rows_for_track(*receipt,track);
                    if(row->detector_index<branch_rows.size())scored_row=&branch_rows[row->detector_index];
                }
                const bool automatic_admitted=receipt&&receipt_is_data(*receipt)&&track==WaterfallTrack::automatic;
                const bool explicit_marker=track!=WaterfallTrack::automatic&&receipt&&scored_row&&scored_row->position>=0;
                const auto branch_score=branch?branch->score:(receipt?receipt->score:0.f);
                const auto branch_cutoff=branch?branch->cutoff:(receipt?receipt->cutoff:0.f);
                const auto tone=tone_footprint(scored_row?scored_row->position:-1,begin,count,request.width);
                const bool bracket=(automatic_admitted||explicit_marker)&&
                    on_tone_bracket(y,visual,viewport_rows,request.height);
                const bool rejected=explicit_marker&&branch_score<=branch_cutoff;
                const bool cursor=row&&!follow&&age==selected_age&&y+1==request.height;
                for(unsigned lx=0;lx<width;++lx) {
                    const auto x=request.damage.x+lx;
                    const auto pos=begin+std::min(count-1,static_cast<std::size_t>(std::uint64_t(x)*count/request.width));
                    Color c=empty_waterfall_color(pos-begin);
                    if(row&&(view==WaterfallView::fft_power||
                            (view==WaterfallView::detector&&!scored_row&&!row->receipt))) {
                        const auto power_db=row->capture->power_db[pos];
                        c=level_color(row->replay_noise_db?
                            normalized_value(power_db-*row->replay_noise_db,WaterfallView::detector):
                            normalized_live_power(power_db));
                    } else if(scored_row) {
                        c=level_color(normalized_value(row_value(*scored_row,view,static_cast<unsigned>(pos)),view));
                    }
                    if(row&&row->capture->gap_before) {
                        if(x<2)c=gap;
                        else c=Color{static_cast<unsigned char>(c.red/2),static_cast<unsigned char>(c.green/2),static_cast<unsigned char>(c.blue/2)};
                    }
                    if(cursor&&on_waterfall_cursor(x,request.width,tone))c=waterfall_cursor;
                    if(bracket&&tone.beside(x)&&(!rejected||((x+y)&1U)==0))
                        c=rejected?rejected_tone:admitted_tone;
                    if(format==PixelFormat::rgb24){output[3*lx]=c.red;output[3*lx+1]=c.green;output[3*lx+2]=c.blue;}
                    else if(format==PixelFormat::gray8)output[lx]=static_cast<unsigned char>((77U*c.red+150U*c.green+29U*c.blue)/256U);
                    else {const unsigned lum=(77U*c.red+150U*c.green+29U*c.blue)/256U;if(lum>=bayer[y%4][x%4]*16+8)output[lx/8]|=static_cast<unsigned char>(0x80U>>(lx%8));}
                }
                sink(request.damage.x,y,{width,1,output.size(),format,output.data()});
            }
        },BitmapSampling::continuous,{frequency_width,1,0,0});
    }
    const auto rows = rows_;
    const auto view = view_;
    const auto track = track_;
    const auto selected = selected_row_;
    const auto follow = follow_;
    const auto position_begin=position_begin_;
    const auto position_count=position_count_;
    return BitmapSource([rows, view, track, selected, follow, position_begin, position_count, viewport_rows]
        (const BitmapRequest& request, const BitmapSink& sink, bool color_enabled) {
        if (!request.width || !request.height || !request.damage.width || !request.damage.height) return;
        if (request.width > maximum_dimension || request.height > maximum_dimension)
            throw std::invalid_argument("Matrix waterfall dimensions exceed the display bound");
        if (request.damage.x >= request.width || request.damage.y >= request.height) return;
        const auto width = std::min(request.damage.width, request.width - request.damage.x);
        const auto height = std::min(request.damage.height, request.height - request.damage.y);
        const auto format = request.monochrome ? PixelFormat::mono1 :
            color_enabled && request.supports_rgb24 ? PixelFormat::rgb24 : PixelFormat::gray8;
        const auto columns = position_count;
        std::vector<unsigned char> output(pixel_row_bytes(width, format));
        constexpr unsigned bayer[4][4] = {{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        for (unsigned y = request.damage.y; y < request.damage.y + height; ++y) {
            std::fill(output.begin(), output.end(), 0);
            const auto visual_row = static_cast<std::size_t>(
                (static_cast<std::uint64_t>(y) * viewport_rows) / request.height);
            const auto age=selected+viewport_rows-1-visual_row;
            const auto* reference=age<rows.size()?&rows[rows.size()-1-age]:nullptr;
            const matrix::DetectorRow* data = nullptr;
            const matrix::DetectorTrack* branch = nullptr;
            const matrix::Receipt* receipt = nullptr;
            if (reference) {
                receipt = reference->receipt.get();
                branch = branch_for_track(*receipt, track);
                const auto branch_rows = rows_for_track(*receipt, track);
                if (reference->index < branch_rows.size()) data = &branch_rows[reference->index];
            }
            const auto tone=tone_footprint(data?data->position:-1,position_begin,columns,request.width);
            const bool automatic_admitted=track==WaterfallTrack::automatic&&receipt&&receipt_is_data(*receipt);
            const bool explicit_marker=track!=WaterfallTrack::automatic&&data&&data->position>=0;
            const bool bracket=view==WaterfallView::detector&&(automatic_admitted||explicit_marker)&&
                on_tone_bracket(y,visual_row,viewport_rows,request.height);
            const bool rejected=explicit_marker&&
                (branch?branch->score<=branch->cutoff:receipt&&receipt->score<=receipt->cutoff);
            const bool cursor=reference&&!follow&&age==selected&&y+1==request.height;
            for (unsigned local_x = 0; local_x < width; ++local_x) {
                const auto x = request.damage.x + local_x;
                const auto position = position_begin+std::min(columns - 1,
                    static_cast<std::size_t>(static_cast<std::uint64_t>(x) * columns / request.width));
                Color color = empty_waterfall_color(position-position_begin);
                if (data) color = level_color(normalized_value(row_value(*data, view,
                    static_cast<unsigned>(position)), view));
                if(cursor&&on_waterfall_cursor(x,request.width,tone))color=waterfall_cursor;
                if(bracket&&tone.beside(x)&&(!rejected||((x+y)&1U)==0))
                    color=rejected?rejected_tone:admitted_tone;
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
    text<<"Expected emitted composite · TX preview only · AWGN reference "
        <<number(preview.noise_reference_db,1)<<" dB · "<<number(preview.first_hz,1)
        <<" to "<<number(preview.first_hz+(matrix::preview_columns-1)*preview.bin_spacing_hz,1)
        <<" Hz · "<<number(duration,2)<<" s · "<<matrix::preview_columns<<"-sample FFT · "<<preview.iq_rate<<" IQ samples/s";
    return text.str();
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
