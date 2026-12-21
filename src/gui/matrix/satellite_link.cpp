#include "satellite_link.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/satellite/path_loss.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <stdexcept>

namespace datapump::gui::matrix_ui {
namespace {
matrix::LinkPlan cached_plan(const matrix::LinkInputs& in,std::optional<matrix::Waveform> waveform={}) {
    // A full Auto search costs roughly a millisecond on the desktop. Forecasts
    // and moving readouts revisit the same conservative bins many times. Only
    // these four inputs and the requested waveform vary.
    struct Quote {
        double dbm,loss,reserve,carrier;
        std::optional<matrix::Waveform> waveform;
        matrix::LinkPlan plan;
    };
    static thread_local std::deque<Quote> quotes;
    for(const auto& q:quotes)
        if(q.dbm==in.transmit_dbm&&q.loss==in.path_loss_db&&q.reserve==in.reserve_db&&
           q.carrier==*in.carrier_hz&&q.waveform==waveform)return q.plan;
    matrix::Profile base;
    base.address_mode=matrix::AddressMode::utc;
    auto plan=matrix::plan_link(in,base,waveform);
    if(quotes.size()>=128)quotes.pop_front();
    quotes.push_back({in.transmit_dbm,in.path_loss_db,in.reserve_db,*in.carrier_hz,waveform,plan});
    return plan;
}
}
double satellite_cn0(const satellite::Mode& mode,const satellite::Position& up,
                     const satellite::Position& down,SatelliteSettings settings) {
    if(!(up.elevation_deg>0&&down.elevation_deg>0&&up.range_km>0&&down.range_km>0&&
         settings.watts>0&&mode.uplink_hz>0&&mode.downlink_hz>0))
        return -std::numeric_limits<double>::infinity();
    // Conditional transparent-relay scenario. See the assumptions and sensitivity
    // calculations in _ref/satellite/Astra-6.3/pass-link-budget.md. The reference
    // uplink just reaches an assumed per-carrier allocation. Weaker inputs lose
    // output one-for-one, stronger ones cannot take the entire transponder.
    const bool geo=mode.norad==43700;
    const double reference_dbw=geo?10*std::log10(5.)+21:10*std::log10(40.);
    const satellite::RelaySignal signal{10*std::log10(settings.watts)+settings.gain_db,
                                       reference_dbw,geo?38000.:1000.,geo?-10.:-20.};
    return satellite::relay_budget(mode,up,down,signal,settings.gain_db,settings.noise).cn0_db_hz;
}
double satellite_airtime(const matrix::Profile& p,std::size_t payload_words,unsigned repeats,
                         unsigned quiet_slots,std::uint64_t first_ordinal) {
    if(!payload_words||payload_words>matrix::private_train_limit||repeats>matrix::max_acquisition_repeats||
       (quiet_slots!=1&&quiet_slots!=2))
        throw std::invalid_argument("Invalid Matrix satellite train length");
    const auto preamble=repeats?repeats*(matrix::acquisition_words().size()+quiet_slots):0;
    const auto samples=p.word_offset(first_ordinal,payload_words+preamble+quiet_slots);
    return static_cast<double>(samples)/p.iq_rate_hz();
}
SatelliteLink satellite_link(const satellite::Mode& mode,const satellite::Position& up,
                             const satellite::Position& down,SatelliteSettings settings,double offset) {
    SatelliteLink result;
    result.cn0_db_hz=satellite_cn0(mode,up,down,settings);
    if(!std::isfinite(result.cn0_db_hz)) {
        result.plan.limit="Both stations must have a visible satellite path.";
        return result;
    }
    auto& in=result.inputs;
    in.transmit_dbm=30+10*std::log10(settings.watts);
    // The system temperature has already been charged. Use the default Matrix
    // reference noise density only to express this C/N0 as an equivalent loss.
    result.path_loss_db=in.path_loss_db=std::ceil(in.transmit_dbm-in.noise_dbm_hz-result.cn0_db_hz);
    in.reserve_db=settings.margin_db;
    in.carrier_hz=mode.uplink_hz+offset;
    in.shift_hz=*in.carrier_hz-matrix::grid_center_hz;
    in.nominal_rf_shift_hz=in.shift_hz;
    in.shift_oscillator="ic-7100";
    in.spread="hf-best";
    in.allow_dense_mfsk=true;
    result.plan=cached_plan(in);
    if(result.plan.fits) {
        const auto& p=result.plan.profile;
        const auto repeats=p.wide_eme_capture&&p.eme_rolling_waveform()?result.plan.recommended_lead_in_repeats:0;
        result.ten_seconds=satellite_airtime(p,1,repeats);
    }
    return result;
}
std::optional<double> satellite_15hz_seconds(const SatelliteLink& quote) {
    if(!quote.plan.fits||quote.plan.profile.tone_spacing_hz()<=15.625||!quote.inputs.carrier_hz)return {};
    matrix::LinkPlan plan;
    try {
        plan=cached_plan(quote.inputs,matrix::Waveform::mid_15);
    } catch(const std::invalid_argument&) {
        // An unavailable comparison must never interrupt the active survey.
        return {};
    }
    const auto& p=plan.profile;
    if(!plan.fits||p.tone_spacing_hz()!=15.625||plan.margin_db<quote.inputs.reserve_db)return {};
    return satellite_airtime(p,1,p.wide_eme_capture&&p.eme_rolling_waveform()?plan.recommended_lead_in_repeats:0);
}
}
