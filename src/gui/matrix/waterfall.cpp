#include "waterfall.hpp"

#include "../theme.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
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

Color level_color(double level) {
    const auto t = std::clamp(level, 0., 1.);
    // A subdued blue-grey palette keeps faint noise and strong tones readable.
    return {
        static_cast<unsigned char>(18 + 77 * t),
        static_cast<unsigned char>(25 + 105 * t),
        static_cast<unsigned char>(35 + 150 * t)
    };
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
}

void Waterfall::push(std::shared_ptr<const matrix::Receipt> receipt) {
    if (!receipt || receipt->detector.empty()) return;
    const auto append_start = receipt->detector.size() > history_capacity ?
        receipt->detector.size() - history_capacity : 0;
    const auto appended = receipt->detector.size() - append_start;
    const auto primary = receipt;
    rows_.reserve(std::min(history_capacity, rows_.size() + appended));
    for (std::size_t index = append_start; index < receipt->detector.size(); ++index)
        rows_.push_back({primary, index});
    const auto excess = rows_.size() > history_capacity ? rows_.size() - history_capacity : 0;
    if (excess) rows_.erase(rows_.begin(), rows_.begin() + static_cast<std::ptrdiff_t>(excess));
    if (follow_) selected_row_ = 0;
    else {
        const auto selected_after_append = selected_row_ + appended;
        selected_row_ = rows_.empty() ? 0 : std::min(selected_after_append, rows_.size() - 1);
    }
}

void Waterfall::clear() {
    rows_.clear();
    search_observation_.reset();
    selected_row_ = 0;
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
    if (follow_ && !rows_.empty()) selected_row_ = 0;
}

void Waterfall::select_row(std::size_t newest_index) {
    follow_ = false;
    selected_row_ = rows_.empty() ? 0 : std::min(newest_index, rows_.size() - 1);
}

const Waterfall::RowRef* Waterfall::selected_ref() const {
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
    const auto frequency = matrix::grid_center_hz + receipt.nominal_shift_hz + carrier +
        matrix::first_bin * matrix::spacing_hz +
        position * matrix::spacing_hz;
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
    if (!reference) return "Waiting for a scored Matrix receipt";

    const auto& receipt = *reference->receipt;
    std::ostringstream output;
    output << decision_name(receipt.decision);
    if (receipt.payload) output << " · word " << *receipt.payload;
    output << "\nOrdinal " << receipt.ordinal << " · block score " << number(receipt.score, 2)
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
    return std::string(track_ == WaterfallTrack::automatic ? "Phase" : "Exploratory phase") +
        " ±180° · tone " + std::to_string(reference->index + 1) + "/" + std::to_string(rows.size());
}

BitmapSource Waterfall::phase_source(unsigned requested_width, unsigned requested_height) const {
    const auto* reference = selected_ref();
    std::vector<float> phase;
    std::vector<bool> has_phase;
    std::size_t selected_index = 0;
    bool available = false;
    if (reference) {
        const auto& receipt = *reference->receipt;
        const auto rows = rows_for_track(receipt, track_);
        if (!(track_ == WaterfallTrack::automatic && !receipt_is_data(receipt)) &&
            reference->index < rows.size()) {
            phase.reserve(rows.size());
            has_phase.reserve(rows.size());
            for (const auto& row : rows) {
                const auto value = phase_ == WaterfallPhase::corrected ? row.corrected_phase : row.raw_phase;
                has_phase.push_back(row.position >= 0 && std::isfinite(value));
                phase.push_back(value);
            }
            selected_index = reference->index;
            available = true;
        }
    }

    return BitmapSource([phase = std::move(phase), has_phase = std::move(has_phase), selected_index, available]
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
                sample_x[index] = request.width > 1 && phase.size() > 1 ?
                    static_cast<int>(std::lround(static_cast<double>(index) * (request.width - 1) /
                        (phase.size() - 1))) : 0;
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
    const auto* reference=selected_ref();
    const auto receipt=reference?reference->receipt:search_observation_;
    if(!receipt)return "Waiting for received IQ samples";
    const auto& observed=*receipt;
    if(observed.scope_iq.empty())return "No observed IQ scope samples in this receipt";
    if(!reference)return "Raw acquisition observation · below cutoff · not DATA or closure";
    float peak=0;
    for(const auto& sample:observed.scope_iq)peak=std::max(peak,std::abs(sample));
    const auto duration=observed.scope_iq.size()/static_cast<double>(matrix::sample_rate);
    std::ostringstream text;
    text<<"Observed IQ · sample "<<observed.scope_first_sample<<" · "<<observed.scope_iq.size()
        <<" samples / "<<number(duration*1000,2)<<" ms · peak "<<number(peak,3)<<" · I / Q";
    return text.str();
}

BitmapSource Waterfall::scope_source(unsigned requested_width,unsigned requested_height) const {
    const auto* reference=selected_ref();
    const auto receipt=reference?reference->receipt:search_observation_;
    return BitmapSource([receipt](const BitmapRequest& request,const BitmapSink& sink,bool color_enabled) {
        if(!receipt)return;
        const auto& samples=receipt->scope_iq;
        if(!request.width||!request.height||!request.damage.width||!request.damage.height||samples.empty())return;
        if(request.width>maximum_dimension||request.height>maximum_dimension)
            throw std::invalid_argument("Matrix scope dimensions exceed the display bound");
        if(request.damage.x>=request.width||request.damage.y>=request.height)return;
        const auto width=std::min(request.damage.width,request.width-request.damage.x);
        const auto height=std::min(request.damage.height,request.height-request.damage.y);
        const auto format=request.monochrome?PixelFormat::mono1:
            color_enabled&&request.supports_rgb24?PixelFormat::rgb24:PixelFormat::gray8;
        const auto center=static_cast<int>(request.height/2);
        float peak=0;
        for(const auto& sample:samples)peak=std::max(peak,std::max(std::abs(sample.real()),std::abs(sample.imag())));
        const auto scale=std::max(peak,1e-6f);
        std::vector<int> i_trace(request.width),q_trace(request.width);
        for(unsigned x=0;x<request.width;++x) {
            const auto coordinate=request.width>1?static_cast<double>(x)*(samples.size()-1)/(request.width-1):0.;
            const auto left=static_cast<std::size_t>(coordinate);
            const auto right=std::min(left+1,samples.size()-1);
            const auto fraction=static_cast<float>(coordinate-left);
            const auto i=samples[left].real()*(1-fraction)+samples[right].real()*fraction;
            const auto q=samples[left].imag()*(1-fraction)+samples[right].imag()*fraction;
            const auto amplitude=std::max(1,static_cast<int>(request.height*0.42));
            i_trace[x]=center-static_cast<int>(std::lround(i/scale*amplitude));
            q_trace[x]=center-static_cast<int>(std::lround(q/scale*amplitude));
        }
        struct Color {unsigned char r,g,b;};
        const Color background{12,16,22},grid{45,54,64},in_phase{144,200,152},quadrature{224,196,128};
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        std::vector<unsigned char> output(pixel_row_bytes(width,format));
        for(unsigned y=request.damage.y;y<request.damage.y+height;++y) {
            std::fill(output.begin(),output.end(),0);
            for(unsigned local_x=0;local_x<width;++local_x) {
                const auto x=request.damage.x+local_x;
                Color color=background;
                if(x%std::max(1U,request.width/8)==0||y==static_cast<unsigned>(center)||
                   y==request.height/4||y==3*request.height/4)color=grid;
                if(std::abs(static_cast<int>(y)-i_trace[x])<=1)color=in_phase;
                if(std::abs(static_cast<int>(y)-q_trace[x])<=1)color=quadrature;
                if(format==PixelFormat::rgb24) {
                    output[3*local_x]=color.r;output[3*local_x+1]=color.g;output[3*local_x+2]=color.b;
                } else if(format==PixelFormat::gray8) {
                    output[local_x]=static_cast<unsigned char>((77U*color.r+150U*color.g+29U*color.b)/256U);
                } else {
                    const unsigned luminance=(77U*color.r+150U*color.g+29U*color.b)/256U;
                    if(luminance>=bayer[y%4][x%4]*16+8)output[local_x/8]|=static_cast<unsigned char>(0x80U>>(local_x%8));
                }
            }
            sink(request.damage.x,y,{width,1,output.size(),format,output.data()});
        }
    },BitmapSampling::continuous,{requested_width,requested_height,0,0});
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
        const Color background{12,16,22},grid{31,39,48},below_cutoff{123,111,87};
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        const auto rows=std::span<const matrix::DetectorRow>(receipt->detector);
        std::vector<unsigned char> output(pixel_row_bytes(width,format));
        for(unsigned y=request.damage.y;y<request.damage.y+height;++y) {
            std::fill(output.begin(),output.end(),0);
            const auto row_index=std::min(rows.size()-1,static_cast<std::size_t>(
                static_cast<std::uint64_t>(y)*rows.size()/request.height));
            const auto& row=rows[row_index];
            for(unsigned local_x=0;local_x<width;++local_x) {
                const auto x=request.damage.x+local_x;
                const auto position=position_begin+std::min(position_count-1,static_cast<std::size_t>(
                    static_cast<std::uint64_t>(x)*position_count/request.width));
                Color color=std::isfinite(row.power_db[position])?
                    level_color(normalized_value(row.power_db[position],WaterfallView::detector)):background;
                if((position-position_begin)%64==0)color=grid;
                if(row.position>=0&&row.position<static_cast<int>(row_columns)&&
                   std::abs(static_cast<int>(position)-row.position)<=1&&((x+y)&1U)==0)color=below_cutoff;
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
    const auto rows = rows_;
    const auto view = view_;
    const auto track = track_;
    const auto selected = selected_row_;
    const auto follow = follow_;
    const auto position_begin=position_begin_;
    const auto position_count=position_count_;
    return BitmapSource([rows, view, track, selected, follow, frequency_width,position_begin,position_count]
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
        const Color background{12, 16, 22};
        const Color grid{31, 39, 48};
        const Color selection{175, 150, 85};

        for (unsigned y = request.damage.y; y < request.damage.y + height; ++y) {
            std::fill(output.begin(), output.end(), 0);
            const auto visual_row = static_cast<std::size_t>(
                (static_cast<std::uint64_t>(y) * rows.size()) / std::max(1U, request.height));
            const auto chronological_row = rows.empty() ? rows.size() :
                rows.size() - 1 - std::min(visual_row, rows.size() - 1);
            const auto* reference = rows.empty() ? nullptr : &rows[chronological_row];
            const matrix::DetectorRow* data = nullptr;
            const matrix::DetectorTrack* branch = nullptr;
            const matrix::Receipt* receipt = nullptr;
            if (reference) {
                receipt = reference->receipt.get();
                branch = branch_for_track(*receipt, track);
                const auto branch_rows = rows_for_track(*receipt, track);
                if (reference->index < branch_rows.size()) data = &branch_rows[reference->index];
            }
            const auto row_top = static_cast<unsigned>(
                static_cast<std::uint64_t>(visual_row) * request.height / std::max<std::size_t>(1, rows.size()));
            const auto row_bottom = static_cast<unsigned>(
                static_cast<std::uint64_t>(visual_row + 1) * request.height / std::max<std::size_t>(1, rows.size()));
            const auto newest_index = rows.empty() ? 0 : rows.size() - 1 - chronological_row;
            for (unsigned local_x = 0; local_x < width; ++local_x) {
                const auto x = request.damage.x + local_x;
                const auto position = position_begin+std::min(columns - 1,
                    static_cast<std::size_t>(static_cast<std::uint64_t>(x) * columns / request.width));
                Color color = background;
                if (data) color = level_color(normalized_value(row_value(*data, view,
                    static_cast<unsigned>(position)), view));
                if ((position-position_begin) % 64 == 0) color = grid;
                if (!rows.empty() && newest_index == selected && !follow) color = selection;
                const bool automatic_outline = view == WaterfallView::detector &&
                    track == WaterfallTrack::automatic &&
                    receipt && receipt_is_data(*receipt);
                const bool explicit_outline = view == WaterfallView::detector &&
                    track != WaterfallTrack::automatic &&
                    data && data->position >= 0;
                if (data && data->position >= static_cast<int>(position_begin) &&
                    data->position < static_cast<int>(position_begin + columns) &&
                    (automatic_outline || explicit_outline)) {
                    const auto difference = std::abs(static_cast<int>(position) - data->position);
                    const auto y_in_row = y - row_top;
                    const auto row_height = std::max(1U, row_bottom - row_top);
                    const bool edge = difference == 1 || y_in_row == 0 || y_in_row + 1 == row_height;
                    const bool dotted = track != WaterfallTrack::automatic &&
                        (branch ? branch->score <= branch->cutoff :
                         receipt && receipt->score <= receipt->cutoff);
                    if (difference <= 1 && edge && (!dotted || ((x + y) % 2 == 0)))
                        color = dotted ? Color{123, 111, 87} : Color{216, 191, 112};
                }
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
        (void)frequency_width;
    }, BitmapSampling::continuous, {frequency_width, 1, 0, 0});
}

std::string Waterfall::transmit_preview_caption() const {
    if(!transmit_preview_||transmit_preview_->rows.empty())
        return "No emitted composite preview generated · expected transmitter output, not a receiver observation";
    const auto& preview=*transmit_preview_;
    const auto first=preview.rows.front().first_sample;
    const auto last=preview.rows.back().first_sample;
    const auto duration=(last-first+512)/static_cast<double>(matrix::sample_rate);
    std::ostringstream text;
    text<<"Expected emitted composite · TX preview only · AWGN reference "
        <<number(preview.noise_reference_db,1)<<" dB · "<<number(preview.first_hz,1)
        <<" to "<<number(preview.first_hz+(matrix::preview_columns-1)*matrix::spacing_hz,1)
        <<" Hz · "<<number(duration,2)<<" s · 512-sample FFT · 3200 IQ samples/s";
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
        const Color background{12,16,22},grid{31,39,48};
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
                Color color=std::isfinite(value)?level_color(std::clamp((delta+18.)/36.,0.,1.)):background;
                if(column%64==0)color=grid;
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
