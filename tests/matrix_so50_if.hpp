#pragma once

#include "datapump/audio.hpp"
#include "datapump/audio_output.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/satellite/monitor.hpp"
#include "../src/gui/matrix/satellite_if_plan.hpp"
#include "../src/gui/matrix/satellite_link.hpp"
#include "../src/matrix/fm_exciter.hpp"
#include "../src/matrix/fm_relay.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <random>
#include <ranges>
#include <span>
#include <stdexcept>

namespace datapump::test {

// Shared captured-side synthetic SO-50 IF. The same native waveform, FM
// relay, UTC opening, frequency offset and Doppler-tuned SSB projection feed
// both the focused IF receiver check and the ordinary saved-pass GUI test.
class So50SyntheticIf {
public:
    static constexpr std::size_t rate=48'000;
    static constexpr std::uint16_t payload=1004;
    static constexpr double slope_hz_s=-23.5;

    So50SyntheticIf(const matrix::Profile& profile,matrix::UtcTime start,
                    double cn0_db_hz=30.66,double residual_hz=-3187.5,
                    bool one_second_fade=false,bool signal_present=true)
        : origin_(start-std::chrono::milliseconds(250)),
          frames_(std::llround(profile.mean_word_seconds()*rate)),lead_(rate/4),
          count_(lead_+(1+matrix::satellite_quiet_slots)*frames_+4*rate),
          residual_hz_(residual_hz),
          fade_(one_second_fade),signal_(signal_present),
          mode_(find_mode()),plan_(gui::matrix_ui::matrix_if_plan(mode_,0,0,false)),
          tx_(profile,matrix::make_utc_opening_schedule(profile,Crypto::amateur(),
              matrix::utc_opening_address(start,profile)),payload),
          relay_(matrix::FmRelay{.uplink_cn0_db_hz=68.,.uplink_error_hz=100.},profile,27607) {
        if(!profile.fm_compact||!profile.mfsk_sparse_utc||tx_.size_samples()!=frames_)
            throw std::invalid_argument("SO-50 fixture needs one public sparse FM word");
        rng_.seed(27607);
        noise_=std::normal_distribution<float>(0,peak_*std::sqrt(rate/(4*std::pow(10.,cn0_db_hz/10))));
    }

    [[nodiscard]] std::size_t frames() const noexcept { return count_; }
    [[nodiscard]] std::size_t data_frames() const noexcept { return frames_; }
    [[nodiscard]] matrix::UtcTime origin() const noexcept { return origin_; }

    audio::TuningSegment tuning(double utc) const {
        const double epoch=std::chrono::duration<double>(origin_.time_since_epoch()).count();
        const auto frame=std::size_t(std::max(0LL,std::llround((utc-epoch)*rate)));
        const auto until=(frame/hold_+1)*hold_;
        const double center=mode_.downlink_hz+matrix::fm::sideband_center_hz;
        const auto held=frame/hold_*hold_;
        const double dial=plan_.tune(center+slope_hz_s*held/rate,{},{},{}).radio_hz;
        const double model=plan_.tune(center+slope_hz_s*frame/rate,{},{},{}).model_hz;
        return {model-dial,slope_hz_s,epoch+(until-.25)/rate,1,0,true,plan_.band};
    }

    void fill(std::span<float> out,std::size_t first) {
        if(first!=next_frame_||first+out.size()>count_)
            throw std::logic_error("SO-50 fixture requested out of sample order");
        std::fill(out.begin(),out.end(),0.f);
        const auto begin=std::max(first,lead_);
        const auto end=std::min(first+out.size(),lead_+frames_);
        if(end>begin) {
            auto block=out.subspan(begin-first,end-begin);
            if(exciter_.render(tx_,block,begin-lead_,matrix::fm::playback_amplitude)!=block.size())
                throw std::runtime_error("Truncated SO-50 synthetic DATA");
            const double center=mode_.downlink_hz+matrix::fm::sideband_center_hz;
            for(std::size_t j=0;j<block.size();++j) {
                const auto frame=begin+j;
                relay_.push(block[j]);
                const auto data_frame=frame-lead_;
                const bool faded=fade_&&data_frame>=frames_/2&&data_frame<frames_/2+rate;
                block[j]=signal_&&!faded?
                    float(peak_)*std::real(relay_.sample()*std::polar(1.f,float(phase_))):0.f;
                const auto held=frame/hold_*hold_;
                const double hz=12000.+center+residual_hz_+
                    slope_hz_s*(frame+.5)/rate-plan_.tune(center+slope_hz_s*held/rate,{},{},{}).radio_hz;
                phase_=std::remainder(phase_+2*std::numbers::pi*hz/rate,2*std::numbers::pi);
            }
        }
        for(auto& sample:out)sample+=noise_(rng_);
        next_frame_+=out.size();
    }

private:
    static constexpr double peak_=.012;
    static constexpr std::size_t hold_=rate/5;
    static satellite::Mode find_mode() {
        const auto modes=satellite::catalog();
        const auto it=std::ranges::find(modes,27607,&satellite::Mode::norad);
        if(it==modes.end())throw std::runtime_error("Missing SO-50");
        return *it;
    }

    matrix::UtcTime origin_;
    std::size_t frames_,lead_,count_,next_frame_=0;
    double residual_hz_;
    bool fade_,signal_;
    satellite::Mode mode_;
    gui::matrix_ui::MatrixIfPlan plan_;
    matrix::AudioWaveform tx_;
    matrix::detail::FmRepeater relay_;
    matrix::detail::FmExciter exciter_;
    std::mt19937 rng_;
    std::normal_distribution<float> noise_;
    double phase_=0;
};

} // namespace datapump::test
