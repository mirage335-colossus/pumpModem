#include "satellite_link.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/uplink.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <numbers>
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
satellite::RelayBudget path_budget(const satellite::Mode& mode,const satellite::Position& up,
                                  const satellite::Position& down,SatelliteSettings settings,double watts) {
    if(!(watts>0&&std::isfinite(watts)))return {};
    // Keep the radio setting and PEP calibration at the original drive.
    // Only the reduced mean uplink reaches the spacecraft input. Recompute
    // both noise contributions and shared limiting at this operating point.
    watts*=matrix::average_fraction(settings.courtesy);
    const satellite::RelaySignal signal{10*std::log10(watts)+settings.gain_db,satellite::transponder(mode)};
    return satellite::relay_budget(mode,up,down,signal,settings.gain_db,settings.noise,settings.health,settings.relay_model);
}
}
satellite::RelayBudget satellite_budget(const satellite::Mode& mode,const satellite::Position& up,
                    const satellite::Position& down,SatelliteSettings settings) {
    if(mode.receive_only())return {};
    const double watts=settings.automatic_power?
        satellite::uplink_watts(mode,up,settings.watts,settings.gain_db):settings.watts;
    return path_budget(mode,up,down,settings,watts);
}
double satellite_cn0(const satellite::Mode& mode,const satellite::Position& up,
                     const satellite::Position& down,SatelliteSettings settings,double rx_improvement_db) {
    return satellite_budget(mode,up,down,settings).with_rx_improvement(rx_improvement_db);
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
    result.courtesy=settings.courtesy;
    if(mode.receive_only()) {
        result.cn0_db_hz=result.relay.cn0_db_hz;
        result.plan.limit="Receive-only target has no Matrix relay.";
        return result;
    }
    result.effective_watts=settings.automatic_power?
        satellite::uplink_watts(mode,up,settings.watts,settings.gain_db):settings.watts;
    result.relay=path_budget(mode,up,down,settings,result.effective_watts);
    result.cn0_db_hz=result.relay.cn0_db_hz;
    if(!std::isfinite(result.cn0_db_hz)) {
        result.plan.limit=result.effective_watts>0?"Both stations must have a visible satellite path.":"Transmit power is unavailable.";
        return result;
    }
    auto& in=result.inputs;
    in.transmit_dbm=30+10*std::log10(result.effective_watts);
    // The system temperature has already been charged. Use the default Matrix
    // reference noise density only to express this C/N0 as an equivalent loss.
    // Reference the original watts so the Console cannot compensate by
    // raising calibrated drive, and the mean-power cost is included once.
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
double satellite_coverage_rad(const satellite::Mode& mode,double altitude_km,
                              SatelliteSettings settings,double offset) {
    if(mode.receive_only()||!(std::abs(offset)<mode.bandwidth_hz*.5)||
       !(altitude_km>0&&altitude_km<=100000.)||!settings.health.relay)return 0;

    // A reference pair on the same contour. The 6400 km enclosing
    // sphere bounds slant range and elevation for zero-height WGS-84
    // sites. Only the subpoint and altitude come from the actual orbit.
    constexpr double radius=6400.,rad=std::numbers::pi/180.,floor=5.*rad;
    const double orbital=radius+altitude_km;
    const auto path=[&](double angle) {
        const double vertical=orbital*std::cos(angle)-radius;
        const double horizontal=orbital*std::sin(angle);
        satellite::Position p{};
        p.altitude_km=altitude_km;
        p.elevation_deg=std::atan2(vertical,horizontal)/rad;
        p.range_km=std::hypot(vertical,horizontal);
        return p;
    };
    double outer=std::acos(radius*std::cos(floor)/orbital)-floor;
    const auto watts=[&](double angle) {
        return settings.automatic_power?
            satellite::uplink_watts(mode,path(angle),settings.watts,settings.gain_db):settings.watts;
    };
    // External microwave equipment has no IC-7100 power steps at RF.
    // Use the drive allowed at the shortest reference distance throughout.
    if(settings.automatic_power&&!satellite::ic7100_rated_watts(mode.uplink_hz)) {
        settings.watts=watts(0);
        settings.automatic_power=false;
    }
    const auto fits=[&](double angle,double drive) {
        auto budget=settings;
        budget.automatic_power=false;
        budget.watts=drive;
        const auto p=path(angle);
        try {
            return satellite_link(mode,p,p,budget,offset).plan.fits;
        } catch(const std::invalid_argument&) {
            // A quote outside the planner's range cannot stop radio tracking.
            return false;
        }
    };

    // Auto's allowed power increases in discrete steps with range. A
    // near-overhead signal may need less than the smallest available
    // step. Search from the outside, splitting at each power transition.
    // Both legs weaken monotonically within a constant-power interval.
    const double minimum=watts(0);
    while(outer>0) {
        const double drive=watts(outer);
        if(!(drive>0))return 0;
        if(fits(outer,drive))return outer;
        double previous=0,inner=0;
        if(drive>minimum) {
            inner=outer;
            for(int step=0;step<32;++step) {
                const double mid=(previous+inner)*.5;
                if(watts(mid)<drive)previous=mid;else inner=mid;
            }
        }
        if(fits(inner,drive)) {
            for(int step=0;step<16;++step) {
                const double mid=(inner+outer)*.5;
                if(fits(mid,drive))inner=mid;else outer=mid;
            }
            return inner;
        }
        outer=previous;
    }
    return 0;
}
SatelliteLink detail::sensitivity_quote(SatelliteLink quote,double rx_improvement_db) {
    if(!(std::isfinite(quote.cn0_db_hz)&&std::isfinite(rx_improvement_db)&&rx_improvement_db>=0))
        throw std::invalid_argument("Invalid satellite sensitivity comparison");
    quote.cn0_db_hz=quote.relay.with_rx_improvement(rx_improvement_db);
    quote.path_loss_db=quote.inputs.path_loss_db=
        std::ceil(quote.inputs.transmit_dbm-quote.inputs.noise_dbm_hz-quote.cn0_db_hz);
    if(quote.path_loss_db<0||quote.path_loss_db>matrix::max_link_path_loss_db) {
        quote.plan={};
        quote.plan.limit="Sensitivity comparison exceeds the supported link range.";
        quote.ten_seconds=0;
        return quote;
    }
    quote.plan=cached_plan(quote.inputs);
    quote.ten_seconds=quote.plan.fits?satellite_airtime(quote.plan.profile,1,
        quote.plan.profile.wide_eme_capture&&quote.plan.profile.eme_rolling_waveform()?
            quote.plan.recommended_lead_in_repeats:0):0;
    return quote;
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
