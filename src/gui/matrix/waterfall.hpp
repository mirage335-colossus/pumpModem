#pragma once

#include "../bitmap.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/matrix/preview.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace datapump::gui::matrix_ui {

enum class WaterfallView { detector, fft_power, evidence };
enum class WaterfallTrack { automatic, per_tone_maximum, coherent_maximum };
enum class WaterfallPhase { corrected, raw };

// Presentation-only, bounded Matrix observations. A row belongs to the
// immutable public receive receipt and never contains transmitter expectations.
class Waterfall {
public:
    static constexpr std::size_t history_capacity = 512;

    void push(std::shared_ptr<const datapump::matrix::Receipt>);
    void clear();
    void set_view(WaterfallView);
    void set_track(WaterfallTrack);
    void set_phase(WaterfallPhase);
    void set_position_range(std::size_t begin,std::size_t count);
    void set_search_observation(std::shared_ptr<const datapump::matrix::Receipt>);
    void set_transmit_preview(std::shared_ptr<const datapump::matrix::TransmitPreview>);
    void set_follow(bool);
    bool follow() const { return follow_; }
    std::size_t history_size() const { return rows_.size(); }
    std::size_t selected_row() const { return selected_row_; }
    void select_row(std::size_t newest_index);
    std::string inspector_text() const;
    std::string decision_text() const;
    std::string scope_caption() const;
    BitmapSource scope_source(unsigned width = 640, unsigned height = 112) const;
    std::string phase_caption() const;
    BitmapSource phase_source(unsigned width = 640, unsigned height = 112) const;
    std::string search_observation_caption() const;
    BitmapSource search_observation_source(unsigned width = 640, unsigned height = 112) const;
    BitmapSource source(unsigned frequency_width = 640) const;
    std::string transmit_preview_caption() const;
    BitmapSource transmit_preview_source(unsigned width = 640) const;

private:
    struct RowRef {
        std::shared_ptr<const datapump::matrix::Receipt> receipt;
        std::size_t index = 0;
    };

    const datapump::matrix::DetectorRow* selected() const;
    const RowRef* selected_ref() const;

    std::vector<RowRef> rows_;
    std::shared_ptr<const datapump::matrix::Receipt> search_observation_;
    std::shared_ptr<const datapump::matrix::TransmitPreview> transmit_preview_;
    std::size_t selected_row_ = 0;
    WaterfallView view_ = WaterfallView::detector;
    WaterfallTrack track_ = WaterfallTrack::automatic;
    WaterfallPhase phase_ = WaterfallPhase::corrected;
    bool follow_ = true;
    std::size_t position_begin_ = 0, position_count_ = datapump::matrix::grid_positions;
};

} // namespace datapump::gui::matrix_ui
