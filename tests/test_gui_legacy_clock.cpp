#include "legacy/clock_job.hpp"
#include "legacy/clock_rate.hpp"
#include "legacy/time_choices.hpp"
#include "legacy/time_scan.hpp"
#include "legacy/ats_guide.hpp"
#include "legacy/frequency_choices.hpp"
#include "legacy/reference_sweep.hpp"
#include "legacy/controller.hpp"
#include "legacy/ft_scan.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "legacy_pcsk_fixture.hpp"
#include <algorithm>
#include <array>
#include <thread>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <cmath>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump;
using namespace std::chrono;
namespace {
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
struct Fake {
    std::atomic<std::int64_t> wall=1800000000000LL,steady_ms=123456,written=0;
    std::atomic<unsigned> writes=0;
    std::atomic<bool> entered=false,deny=false,after_write_error=false;
    std::mutex mutex;
    std::condition_variable_any changed;
    bool allowed=false;
    legacy::ClockReview::Clock::time_point steady() const {
        return legacy::ClockReview::Clock::time_point(milliseconds(steady_ms.load()));
    }
    legacy::ClockAccess access() {
        return {[this]{return wall.load();},[this]{return steady();},{}};
    }
    legacy::TimeFix fix(std::int64_t delta=125,legacy::TimeSource source=legacy::TimeSource::wwv) const {
        return {source,wall.load()+delta,steady(),true};
    }
    gui::legacy_ui::ClockJob::Setter setter() {
        return [this](std::int64_t utc_us,auto reference,std::stop_token stop) {
            entered.store(true,std::memory_order_release);changed.notify_all();
            std::unique_lock lock(mutex);
            if(!changed.wait(lock,stop,[this]{return allowed;}))
                throw std::runtime_error("Injected clock operation cancelled");
            if(deny.load())throw std::runtime_error("Injected clock permission denied");
            if(stop.stop_requested())throw std::runtime_error("Injected clock operation cancelled");
            const auto elapsed=duration_cast<microseconds>(steady()-reference).count();
            written=(utc_us+elapsed)/1000;
            wall=written.load();++writes;
            if(after_write_error.load())throw std::runtime_error("Service readback failed after update");
        };
    }
    void advance(milliseconds value) {wall+=value.count();steady_ms+=value.count();}
    void allow() {{std::lock_guard lock(mutex);allowed=true;}changed.notify_all();}
};
template<class Predicate>void wait(Predicate done) {
    const auto due=steady_clock::now()+seconds(2);
    while(!done()) {
        if(steady_clock::now()>due)throw std::runtime_error("Clock task did not finish within two seconds");
        execution::pump();execution::sleep_for(milliseconds(1));
    }
}
void valid_layout(const std::string& text) {
    unsigned lines=0;
    for(std::size_t begin=0;begin<=text.size();) {
        auto end=text.find('\n',begin);if(end==std::string::npos)end=text.size();
        require(end-begin<=68,"Time preview exceeds 68 columns");++lines;
        if(end==text.size())break;
        begin=end+1;
    }
    require(lines<=4,"Time preview exceeds four lines");
}
// Different signals can place an edge at different times on the same
// local clock. Moving the wall for each signal would simulate a clock step.
legacy::TimeFix received_edge(const Fake& f,std::int64_t offset_us) {
    return {legacy::TimeSource::wwvb_am,f.wall+offset_us/60000000*60000,
            f.steady()-microseconds(offset_us%60000000),true};
}
void consensus_choices() {
    Fake f;
    gui::legacy_ui::TimeChoices c;
    std::array<legacy::TimeCorrection,16> out{};
    const auto date=[&](unsigned hz,std::int64_t us) {
        return c.calendar(received_edge(f,us),{0,f.steady(),f.wall*1000},hz);
    };
    require(date(60000,10000)&&date(60000,20000)&&c.selection(out).empty(),
            "One carrier manufactured agreement");
    require(date(5000000,30000)&&date(2500000,700000)&&c.selection(out).size()==2&&
            c.preview().starts_with("+25.000 ms"),"Wrong consensus or included an outlier");
    c.freeze(true);date(10000000,710000);
    require(c.selection(out).size()==2,"Hold changed the checked rows");
    c.freeze(false);
    require(!c.selected(),"Tied carrier groups produced a default selection");
    gui::ui::FieldState rows;
    c.publish(rows);require(c.toggle(rows.records.front().id),"Could not override defaults");
    date(20000000,26000);
    require(c.selection(out).size()==1&&out[0].delta_us==710000,"New fixes overrode manual selection");
    c.clear();
    require(date(60000,86400025000LL),"Dated disagreement rejected");
    c.publish(rows);
    require(rows.records.size()==2&&!c.selected()&&c.toggle(rows.records.back().id)&&
            c.selection(out).size()==1&&out[0].delta_us==25000,"Lost the within-hour correction");
    require(c.expire({0,f.steady()+hours(2),f.wall*1000+7200000000LL})&&!c.selected(),
            "Expired correction remained selected");
}
void relative_consensus_choices() {
    Fake f;
    gui::legacy_ui::TimeChoices c;
    gui::ui::FieldState rows;
    const auto date=[&](unsigned hz,std::int64_t us) {
        return c.calendar(received_edge(f,us),{0,f.steady(),f.wall.load()*1000},hz,800);
    };
    const auto phase=[&](unsigned hz,std::int32_t us,std::uint16_t period=1) {
        return c.phase({us,period,f.steady(),f.wall.load()*1000},hz,800);
    };
    const auto selected=[&] {
        std::array<legacy::TimeCorrection,16> out{};
        return c.selection(out).size();
    };

    require(phase(2500000,12000)&&phase(5000000,25000)&&selected()==2&&c.cue_since(0)==gui::legacy_ui::TimeChoices::Cue::phase&&
            c.preview().find("nearest cycle")!=std::string::npos,
            "Matching live relative signals did not default to the shared correction");
    c.clear();
    require(phase(2500000,12000,1)&&phase(2500000,13000,60)&&phase(5000000,15000,1)&&
            selected()==2,"Multiple periods at one RF counted as separate votes");
    c.clear();
    require(date(2500000,17000)&&phase(5000000,45000)&&selected()==2,
            "One matching dated correction did not join a relative majority");
    c.clear();
    require(date(2500000,500000)&&phase(5000000,15000)&&phase(10000000,20000)&&
            selected()==0,"A conflicting full calendar did not block relative auto-selection");
    c.clear();
    require(phase(2500000,12000)&&phase(5000000,12000)&&phase(10000000,300000)&&
            phase(15000000,300000)&&selected()==0,"Tied relative clusters were auto-selected");
    c.clear();
    require(date(2500000,10000)&&date(5000000,20000)&&date(10000000,700000)&&
            phase(15000000,25000)&&selected()==3,
            "Dated strict majority did not take precedence over a phase outlier");
    c.clear();
    require(date(60000,0)&&date(5000000,90000)&&phase(10000000,140000)&&
            selected()==2&&c.preview().starts_with("+45.000 ms"),
            "Chained partial estimate widened the full 100 ms window");
    c.clear();
    require(phase(2500000,10000)&&phase(5000000,12000),"Could not build manual test rows");
    c.publish(rows);
    require(c.toggle(rows.records.front().id)&&selected()==1&&phase(10000000,11000)&&selected()==1,
            "New evidence overrode an operator's manual selection");
}
void projected_time_review() {
    using namespace gui::legacy_ui;
    using Source=legacy::CaptureTiming::Source;
    Fake f;
    TimeChoices c;
    const auto before=f.wall*1000;
    require(c.phase({10000,1,f.steady(),before,{Source::provider,125000}},2500000),"Missing provider cue");
    f.advance(1s);f.wall+=35;
    const legacy::TimeCorrection now{0,f.steady(),f.wall*1000};
    require(c.phase({-25000,1,f.steady(),now.wall_us,{Source::arrival}},5000000)&&
            c.checked()==2&&c.preview(now).starts_with("-25.000 ms · mean of 2 · range +0.000 ms")&&
            c.preview(now).find("Audio delay unknown")!=std::string::npos,
            "Time preview mixed the two wall clocks or missed callback timing");
    gui::ui::FieldState rows;
    c.publish(rows);
    require(rows.records[0].cells[0].text.find("callback only")!=std::string::npos&&
            rows.records[1].cells[0].text.find("+10.000 ms")!=std::string::npos&&
            rows.records[1].cells[0].text.find("lag 125")!=std::string::npos,
            "Lost the original offset or the audio timing metadata");
    require(!c.phase({10000,1,f.steady(),now.wall_us,{Source::uncertain}},10000000),
            "An unreliable clock pair entered the review list");
    // Original offsets would have agreed within 100 ms. On the same clock
    // the signals disagree by 115 ms and cannot authorize a recommendation.
    c.clear();
    require(c.phase({10000,1,f.steady()-1s,before},2500000)&&
            c.phase({90000,1,f.steady(),now.wall_us},5000000)&&!c.selected(),
            "The host step manufactured cross-frequency agreement");
    const auto ppm=ClockRate::estimate_ppm(10000000000LL,10004428060LL);
    require(ppm&&std::abs(*ppm-442.806)<.001&&ClockRate::label(*ppm).find("+443 ppm")!=std::string::npos&&
            ClockRate::label(-10).empty()&&!ClockRate::estimate_ppm(0,100)&&!ClockRate::estimate_ppm(100,200),
            "Host rate comparison mislabeled a large adjustment or a discontinuity");
}
void frequency_choices() {
    using gui::legacy_ui::FrequencyChoices;
    using T=legacy::TimePreset;
    FrequencyChoices c;
    legacy::Settings settings;
    gui::ui::FieldState rows;
    const auto usb=[](unsigned dial) {
        return legacy::Frequency{"Time","",dial,"USB",1000,{},"",T::wwv_usb};
    };
    const auto progress=[](int microhz) {
        legacy::TimeProgress s;s.seconds=60;s.live=true;
        s.carrier={microhz,0,60};return s;
    };
    auto bad=progress(10);bad.live=false;
    require(!c.observe(usb(2499000),bad)&&!c.observe(usb(2499000),progress(26000000)),
            "Historical or unbounded beat offered");
    const auto choose=[&](unsigned dial,int microhz) {
        require(c.observe(usb(dial),progress(microhz)),"Missing frequency estimate");
        c.publish(rows);
        require(c.toggle(rows.records.front().id),"Could not select carrier");
    };
    const auto error=[](double dial) {
        return int(std::lround(((1000-dial*.25e-6)/(1+30e-6)-1000)*1e6));
    };
    choose(2499000,error(2499000));
    require(!c.apply()&&!c.active(),"One carrier calibrated two oscillators");
    choose(9999000,error(9999000));
    require(!c.active()&&c.preview().find("no consistency check")!=std::string::npos&&c.apply(),
            "Two USB carriers did not yield an explicit fit");
    c.configure(settings,"10000000","USB-D");
    require(std::abs(settings.rx_sample_ppm-30)<.002&&std::abs(settings.rx_shift_hz-2.5)<.00001,
            "Applied receiver calibration has wrong scale or sign");
    c.clear();
    c.configure(settings,"5000000","LSB");
    require(c.active()&&std::abs(settings.rx_shift_hz+1.25)<.00001,"Clear or retune lost calibration");
    choose(2499000,0);choose(9999000,0);
    require(c.apply(),"Re-measurement with active correction failed");
    c.configure(settings,"10000000","USB");
    require(std::abs(settings.rx_sample_ppm-30)<.002&&std::abs(settings.rx_shift_hz-2.5)<.00001,
            "Re-measurement compounded or erased calibration");
    c.configure(settings,"10000000","AM");
    require(!settings.rx_shift_hz&&settings.rx_sample_ppm>29,"AM invented a radio correction");
    c.reset();c.configure(settings,"10000000","USB");
    require(!c.active()&&!settings.rx_sample_ppm&&!settings.rx_shift_hz,"Reset did not bypass both stages");
    c.clear();
    choose(2499000,155505);choose(9999000,173123);
    auto independent=progress(155505);independent.sample_ppb=-5849;
    require(c.observe(usb(2499000),independent),"Lost separate subcarrier evidence");
    c.publish(rows);
    require(c.toggle(rows.records.front().id)&&!c.can_apply(),"Conflicting independent scale accepted");
    c.clear();
    require(c.observe(usb(2499000),independent),"Missing audio scale");
    c.publish(rows);
    require(rows.records.size()==2&&c.toggle(rows.records.back().id)&&c.apply(),"Audio-only estimate unavailable");
    c.configure(settings,"2499000","USB");
    require(std::abs(settings.rx_sample_ppm+5.849)<1e-5&&!settings.rx_shift_hz,
            "Audio-only estimate invented a radio correction");
    c.clear();c.reset();
    choose(2499000,155505);choose(4999000,111989);choose(9999000,173123);
    require(!c.can_apply(),"Unstable survey fit accepted");
}
void local_reference_sweep() {
    using gui::legacy_ui::FrequencyChoices;
    using gui::legacy_ui::ReferenceSweep;
    using namespace std::chrono;
    using Clock=steady_clock;
    const auto make=[](double rf_ppm,double sample_ppm,double drift_hz=0.) {
        ReferenceSweep sweep;
        const auto origin=Clock::time_point(seconds(1000));
        sweep.first=origin;
        for(unsigned i=0;i<ReferenceSweep::beats.size();++i) {
            const double t=std::array{1.,9.,20.,32.,46.}[i];
            const unsigned nominal=ReferenceSweep::beats[i];
            const double dial=ReferenceSweep::rf-nominal;
            const double ideal=(nominal-dial*rf_ppm*1e-6)/(1+sample_ppm*1e-6);
            const double offset=ideal-nominal+drift_hz*(t-20.);
            sweep.advance(ReferenceSweep::Point{offset,.0002,t},8);
        }
        return sweep;
    };
    const auto solve=[](const ReferenceSweep& s) {
        const auto m=s.result();return m?m->solve():std::nullopt;
    };
    const auto nominal=make(.12,-6.);
    const auto result=solve(nominal);
    require(result&&result->audio&&std::abs(result->shift-.12)<.001&&
            std::abs(result->audio->ppm+6.)<.01,
            "A trusted 10 MHz reference failed to distinguish RF shift and baseband signs");
    const auto reversed=make(-.18,8.);
    const auto other=solve(reversed);
    require(other&&other->audio&&std::abs(other->shift+.18)<.001&&
            std::abs(other->audio->ppm-8.)<.01,
            "The 10 MHz joint estimator changed sign on a second offset combination");
    const auto drifting=solve(make(.10,-4.,.00005));
    require(drifting&&drifting->audio&&std::abs(drifting->shift-.10)<.01&&
            std::abs(drifting->audio->ppm+4.)<.05,
            "Small linear drift over unequal dwell times biased the balanced sweep");

    ReferenceSweep damaged;
    damaged.first=Clock::time_point(seconds(2000));
    for(unsigned i=0;i<ReferenceSweep::beats.size();++i) {
        const double t=double(i)*8+1;
        const auto n=ReferenceSweep::beats[i];
        const auto d=ReferenceSweep::rf-n;
        const double ideal=(n-d*.12e-6)/(1-6e-6);
        const double bad=i==4?.06:0.;
        damaged.advance(ReferenceSweep::Point{ideal-n+bad,.0002,t},8);
    }
    require(!damaged.result(),"A contradictory revisit was fitted as oscillator accuracy");
    ReferenceSweep incomplete;
    incomplete.first=Clock::time_point(seconds(3000));
    for(unsigned i=0;i<ReferenceSweep::beats.size();++i) {
        const auto n=ReferenceSweep::beats[i];
        const auto d=ReferenceSweep::rf-n;
        const double ideal=(n-d*.12e-6)/(1-6e-6);
        incomplete.advance(i==2?std::optional<ReferenceSweep::Point>{}:
            std::optional{ReferenceSweep::Point{ideal-n,.0002,double(i)*8+1}},8);
    }
    const auto narrow=solve(incomplete);
    require(narrow&&narrow->audio&&std::abs(narrow->audio->ppm+6)<.01&&
            narrow->audio->error>result->audio->error&&std::abs(narrow->shift-.12)<.001,
            "Two repeated clean beat positions could not recover both clocks with a wider bound");
    auto conflicting=incomplete;
    conflicting.points[3]->offset_hz+=.01;
    require(!solve(conflicting),"A missing high beat bypassed return-drift checks");
    ReferenceSweep quiet;
    quiet.advance(nominal.points[0],8);
    quiet.advance({});
    require(quiet.finished()&&!solve(quiet),"Missing required beat caused futile retunes");
    ReferenceSweep outside;
    for(unsigned i=0;i<ReferenceSweep::beats.size();++i) {
        auto point=*nominal.points[i];
        if(i==2)point.offset_hz=8.;
        outside.advance(point,8);
    }
    require(!solve(outside),"An out-of-model high beat was treated as absent");
    for(auto& point:incomplete.points)if(point)point->error_hz=.003;
    require(incomplete.result()&&!incomplete.result()->audio,
            "Imprecise beat spacing fabricated a baseband estimate");

    auto clock_only=make(.12,-6.);
    const auto measurement=clock_only.result();
    require(measurement.has_value(),"Reference estimator rejected a clean numeric fixture");
    FrequencyChoices choices;
    choices.begin_scan(true);
    const auto first=choices.generation();
    require(choices.reference(*measurement,"IC-7100:fixture")&&choices.agreed_since(first)&&
            choices.has_scale_since(first)&&choices.checked()==1&&choices.can_apply(),
            "One coherent, multi-position source did not form one reviewable calibration");
    gui::ui::FieldState rows;
    choices.publish(rows);
    require(rows.records.size()==1&&rows.records.front().cells.front().text.find("10 MHz")!=std::string::npos,
            "One physical 10 MHz source was counted as several independent references");
    legacy::Settings applied;
    choices.configure(applied,"10000000","USB","IC-7100:fixture");
    const auto survey=choices.for_survey("IC-7100:fixture");
    require(applied.rx_sample_ppm==0&&applied.rx_shift_hz==0&&
            std::abs(survey.shift_ppm-.12)<.001&&std::abs(survey.sample_ppm+6)<.01&&
            choices.for_survey("another").shift_ppm==0,
            "A scan-only correction leaked into ordinary reception or across receivers");
    legacy::TimeProgress residual;residual.live=true;residual.seconds=45;
    residual.sample_ppb=0;residual.sample_uncertainty_ppb=300;residual.carrier={0,0,40};
    require(choices.observe({"Time","",4999000,"USB",1000,{},"",legacy::TimePreset::wwv_usb},
        residual,1307,17,measurement->measured+seconds(55),"IC-7100:fixture",&gui::ic7100,survey)&&
        choices.checked()==2&&choices.agreed_since(first),
        "Scan residuals were not converted back to raw oscillator coordinates");
    require(choices.apply(),"A useful local reference could not be applied");
    choices.configure(applied,"10000000","USB","IC-7100:fixture");
    require(std::abs(applied.rx_sample_ppm+6.)<.01&&std::abs(applied.rx_shift_hz-1.2)<.001,
            "The local reference applied the wrong correction sign or magnitude");
    require(!choices.can_apply()&&!choices.apply(),
            "The same local reference could be applied repeatedly without a new correction");
    const auto fresh=measurement->measured+seconds(60);
    require(!choices.apply_ft("IC-7100:fixture",25,7,fresh,fresh)&&
            std::abs(choices.applied("IC-7100:fixture").shift_ppm-.12)<.001,
            "A poorer FT sample estimate displaced the recent 10 MHz reference");
    auto expired=choices;
    const auto later=fresh+minutes(31);
    require(expired.apply_ft("IC-7100:fixture",25,7,later,later)&&
            expired.applied("IC-7100:fixture").sample_ppm==25&&
            std::abs(expired.applied("IC-7100:fixture").shift_ppm-.12)<.001&&
            expired.shift_measured()==choices.shift_measured()&&
            !expired.apply_ft("IC-7100:fixture",25,7,later,later),
            "Applying FT baseband refreshed or erased an independent RF correction");
    choices.begin_scan(true);
    const auto generation=choices.generation();
    require(choices.reference(*measurement,"IC-7100:fixture")&&choices.has_scale_since(generation),
            "A new local reference did not compare with the applied correction");
    require(!choices.can_apply(),"A measurement already inside uncertainty was treated as an improvement");
    const auto stored=choices.applied("IC-7100:fixture");
    auto confirmation=*measurement;
    confirmation.measured+=minutes(10);
    confirmation.audio->ppm+=.05;
    confirmation.center+=.0001;
    choices.begin_scan(true);
    require(choices.reference(confirmation,"IC-7100:fixture")&&choices.can_apply()&&
            choices.apply()&&!choices.can_apply()&&choices.sample_ppm()==stored.sample_ppm&&
            choices.shift_ppm()==stored.shift_ppm&&choices.sample_measured()==confirmation.measured&&
            choices.shift_measured()==confirmation.measured,
            "Fresh confirmation failed to renew both measurements without chasing jitter");

    gui::legacy_ui::TimeChoices times;
    gui::legacy_ui::TimeScanGoal timed{times.generation(),0,true,false};
    require(!timed.done(choices,times),"A pure carrier supplied the required time correction");
    const auto now=gui::legacy_ui::TimeChoices::local_pair();
    const legacy::TimePhase cue{1000,1,now.observed,now.wall_us};
    require(times.phase(cue,5000000)&&timed.done(choices,times),
            "A separate live time cue could not complete Quick + time");
    require(!choices.expire_scan(measurement->measured+minutes(31))&&choices.has_reference()&&
            choices.expire_scan(confirmation.measured+minutes(31))&&!choices.has_reference(),
            "An old 10 MHz observation remained eligible after calibration lifetime");
    FrequencyChoices partial;
    partial.begin_scan(true);
    require(partial.reference(*incomplete.result(),"fixture")&&partial.shift_only()&&
            !partial.agreed_since(0),"Missing high edge ended a joint scan");
    legacy::TimeProgress spacing;spacing.live=true;spacing.seconds=45;
    spacing.sample_ppb=-6000;spacing.sample_uncertainty_ppb=1000;
    require(partial.observe({"Time","",5000000,"AM",100,{},"",legacy::TimePreset::wwv},
            spacing,1307,47,incomplete.first+seconds(65),"fixture",&gui::ic7100)&&
            partial.checked()==2&&partial.agreed_since(0)&&partial.apply()&&
            std::abs(partial.shift_ppm()-.12)<.00001&&std::abs(partial.sample_ppm()+6)<.01,
            "WWV spacing did not resolve the RF-only local observation");
    require(partial.applied("different radio").shift_ppm==0,
            "Reference correction leaked across radio serials");
    auto masked=*incomplete.result();
    masked.measured+=minutes(2);
    partial.begin_scan(true);
    require(partial.reference(masked,"fixture")&&partial.agreed_since(0)&&!partial.can_apply(),
            "An unexpired, matching baseband correction was not reused");
    require(partial.expire_scan(incomplete.first+minutes(31))&&partial.has_reference()&&
            !partial.agreed_since(0),"A new observation renewed an old baseband measurement");
    FrequencyChoices unidentified;
    unidentified.begin_scan(true);
    require(!unidentified.reference(*measurement,"")&&!unidentified.has_reference(),
            "An undeclared local frequency source entered the reference pool");
}
#include "test_gui_frequency_choices.inc"
#include "test_gui_ats_calibration.inc"
#include "test_gui_frequency_age.inc"
#include "test_gui_quick_timing.inc"
void quick_progress_and_stop() {
    using namespace gui::legacy_ui;
    using T=legacy::TimePreset;
    auto progress=[](unsigned seconds,bool active,unsigned coherent=0,int offset=20000) {
        legacy::TimeProgress s;s.live=true;s.seconds=seconds;s.activity=active;
        s.carrier={offset,0,static_cast<std::uint16_t>(coherent)};
        return s;
    };
    auto deep=TimeDwell::target("quick",true);
    deep.observe(progress(1,false));
    require(!deep.ready(8,T::lf60),"Delayed poll substituted for eight seconds of audio");
    deep.observe(progress(8,false));
    require(deep.ready(8,T::lf60),"Weak revisit spent a full frame budget on silence");
    auto quick=TimeDwell::target("quick");
    quick.observe(progress(10,true));
    require(quick.ready(10,T::lf60)&&!quick.ready(10,T::wwv_usb),
            "Transient activity bypassed the fading-line check");
    quick.observe(progress(16,true));
    require(quick.ready(16,T::wwv_usb),"Transient activity took a whole time-code window");
    quick.observe(progress(16,true,7));
    require(!quick.ready(16,T::wwv_usb),"Late WWV lock cut off just before admission");
    quick.observe(progress(17,true,8));
    require(quick.ready(17,T::wwv_usb)&&!quick.ready(17,T::wwv_usb,QuickAim::time),
            "Late WWV carrier lost its bounded timing opportunity");
    quick.observe(progress(19,true,7));
    require(quick.ready(19,T::wwv_usb,QuickAim::time),"Intermittent WWV lock extended the visit indefinitely");
    quick=TimeDwell::target("quick");
    for(unsigned i=8;i<=17;++i)quick.observe(progress(i,true,i));
    require(!quick.ready(16,T::lf60)&&quick.ready(17,T::lf60)&&quick.ready(17,T::wwv_usb),
            "A stable unmodulated carrier waited for a time cue");
    auto pulsed=progress(17,true,17);pulsed.modulation=true;
    quick.observe(pulsed);
    using Aim=QuickAim;
    require(quick.limit(T::wwv_usb,Aim::time)==65&&quick.limit(T::wwv_usb,Aim::scale)==50&&
            quick.ready(17,T::wwv_usb,Aim::carrier,true)&&!quick.ready(17,T::wwv_usb,Aim::time,true),
            "A first time cue did not release the next stable carrier");
    require(quick.ready(17,T::wwv_usb,Aim::scale,false)&&!quick.ready(17,T::wwv_usb,Aim::time,false),
            "Quick and Quick + time behaved alike after a completed frequency fit");
    auto scale=progress(45,true,45);scale.sample_ppb=-6533;
    auto late=quick;late.observe(scale);
    require(late.ready(45,T::wwv_usb,Aim::scale,false)&&!late.ready(45,T::wwv_usb,Aim::time,false)&&
            late.ready(62,T::wwv_usb,Aim::carrier,false)&&late.ready(65,T::wwv_usb,Aim::time,false),
            "Final WWV scale lost the first phase or waited past its deadline");
    auto markers=progress(22,true,22);
    markers.notice.evidence=legacy::TimeIndicator::code_markers;
    quick.observe(markers);
    require(!quick.ready(40,T::wwv_usb,Aim::time)&&quick.ready(65,T::wwv_usb,Aim::time)&&
            quick.ready(40,T::wwv_usb,Aim::carrier),"First WWV phase opportunity lost its short deadline");
    quick=TimeDwell::target("quick");
    for(unsigned i=8;i<=17;++i)quick.observe(progress(i,true,i));
    quick.observe(progress(18,true,18,75000));
    require(!quick.ready(18,T::lf60),"Early exit used an unstable carrier");
    Fake f;
    auto lf=TimeDwell::target("quick");
    auto s=progress(20,true,20);
    legacy::LfProgress pulses;pulses.pulses=4;s.notice.evidence=pulses;
    lf.observe(s);
    require(!lf.ready(20,T::lf60)&&lf.ready(25,T::lf60)&&lf.priority()<deep.priority(),
            "LF evidence lost its bounded visit or revisit priority");
    auto historical=progress(30,false);historical.live=false;
    auto unobserved=TimeDwell::target("quick");
    unobserved.observe(historical);
    require(!unobserved.ready(20,T::lf60),"Historical audio decided the live dwell");
    require(!lf.ready(125,T::lf60,Aim::time,false)&&lf.ready(190,T::lf60,Aim::time,false),
            "Quick + time did not allow a bounded LF calendar opportunity");
    auto retry=TimeDwell::target("quick-time",true);
    retry.observe(progress(10,true));
    require(!retry.ready(10,T::wwv_usb,Aim::time,false)&&retry.ready(65,T::wwv_usb,Aim::time,false),
            "Weak WWV without an early envelope never got a phase opportunity");
    require(!TimeDwell::target("fine").ready(539,T::lf60,Aim::carrier,false)&&
            !TimeDwell::target("standard").ready(230,T::wwv_usb,Aim::carrier,false),
            "Quick ended a deliberate full sweep");

    TimeChoices clocks;
    const auto phase=[&](unsigned rf,int us) {
        return clocks.phase({us,1,f.steady(),f.wall.load()*1000},rf,1000);
    };
    const auto now=legacy::TimeCorrection{0,f.steady(),f.wall.load()*1000};
    gui::ui::FieldState rows;
    require(phase(2500000,1000)&&phase(5000000,2000),"Could not seed an earlier comparison");
    clocks.publish(rows);
    require(clocks.toggle(rows.records[0].id),"Prior manual time selection failed");
    clocks.begin_scan();
    require(!clocks.selected()&&phase(2500000,110000)&&!clocks.selected(),
            "A previous sweep supplied a vote");
    require(phase(5000000,120000)&&phase(10000000,-300000),"Missing relative-time evidence");
    clocks.finish_scan(now);
    require(clocks.checked()==2&&clocks.cue_since(0)==TimeChoices::Cue::phase&&clocks.preview().starts_with("+115.000 ms"),
            "Stop did not publish the fresh time consensus or credited phase as full UTC");
    clocks.publish(rows);
    require(clocks.toggle(rows.records.front().id),"Could not override proposed time cluster");
    clocks.finish_scan(now);
    require(clocks.checked()==3,"Stop ignored the operator's current selection");
    clocks.begin_scan();
    require(phase(5000000,1000)&&phase(2500000,-300000),"Cannot prepare a split vote");
    clocks.finish_scan(now);
    require(!clocks.selected(),"Stop accepted conflicting time evidence");
}
void time_scan_checks() {
    using namespace gui::legacy_ui;
    const auto all=time_queue("all",30.5,-97.8),hf=time_queue("hf",30.5,-97.8);
    const auto local=time_queue("regional",30.5,-97.8);
    require(all.size()==24&&hf.size()==6&&local.size()==6,"Unexpected Time scan size");
    require(std::ranges::any_of(local,[](auto i){return legacy::frequencies()[i].time_preset==legacy::TimePreset::lf60;}),
            "Regional HF duplicates displaced the nearby LF reference");
    for(auto i:all) {
        const auto& row=legacy::frequencies()[i];
        require(row.dial_hz>=30000&&row.group=="Time","Unsupported preset in time sweep");
        for(auto j:all)if(i!=j) {
            const auto& other=legacy::frequencies()[j];
            require(row.dial_hz!=other.dial_hz||row.radio_mode!=other.radio_mode,"Duplicate scan setting");
        }
    }
    const auto japan=time_queue("regional",37.4,140.85);
    require(!japan.empty()&&legacy::frequencies()[japan.front()].time_preset==legacy::TimePreset::jjy,
            "Geographic priority ignored the station");
    auto quick=TimeDwell::target("quick");
    legacy::TimeProgress quiet;quiet.live=true;quick.observe(quiet);
    require(!quick.ready(20),"Wall time alone ended screening");
    quiet.activity=false;quick.observe(quiet);
    require(!quick.ready(.49)&&quick.ready(.5),"Half-second screening skipped too early or too late");
    quick=TimeDwell::target("quick");quiet.activity=true;quick.observe(quiet);
    require(!quick.ready(1),"Weak narrowband activity skipped");
    quiet.activity=false;quiet.seconds=20;
    quick=TimeDwell::target("quick");
    quiet.carrier.seconds=4;quick.observe(quiet);
    require(!quick.ready(20)&&quick.ready(25),"Quick discarded a coherent signal");
    quick=TimeDwell::target("quick");
    quiet.carrier.seconds=0;quiet.notice.evidence=legacy::TimeIndicator::code_markers;
    quick.observe(quiet);require(!quick.ready(20),"Quick discarded weak code markers");
    auto dwell=TimeDwell::target("standard");
    require(!dwell.ready(299)&&dwell.ready(300),"Unqualified reference ended scan early or never timed out");
    Fake f;
    for(unsigned i=0;i<2;++i) {
        dwell.observe(f.fix(0,legacy::TimeSource::wwvb_am));f.advance(seconds(60));
    }
    legacy::TimeProgress progress;progress.live=true;progress.carrier.seconds=60;
    for(unsigned i=1;i<=10;++i){progress.seconds=i;dwell.observe(progress);}
    require(!dwell.ready(244)&&dwell.ready(245),"Consistent references did not satisfy dwell target");
    progress.seconds=11;progress.carrier.offset_microhz=100000;dwell.observe(progress);
    require(!dwell.ready(245),"Unstable carrier incorrectly met the target");
    TimeChoices choices;
    for(auto [hz,us,km]:std::array<std::array<int,3>,5>{{
        {60000,10000,1250},{5000000,20000,1250},{40000,300000,9750},{77500,310000,9900},{162000,320000,10100}}})
        choices.calendar(received_edge(f,us),{0,f.steady(),f.wall*1000},hz,km);
    require(choices.cue_since(0)==TimeChoices::Cue::dated&&choices.cue_since(choices.generation())==TimeChoices::Cue::none,
            "Old clocks incorrectly satisfied a fresh scan");
    require(choices.preview().starts_with("+15.000 ms"),"Farther observations overrode coherent local clocks");
    TimeScanGoal goal{0,0,true};
    FrequencyChoices refs;
    require(goal.aim(choices,refs)!=QuickAim::time&&!goal.done(refs,choices),"Clock agreement alone incorrectly ended frequency search");
    for(unsigned dial:{2499000,4999000,9999000}) {
        legacy::TimeProgress beat;beat.live=true;beat.seconds=60;
        beat.carrier={int(10000-dial/5),0,60};
        refs.observe({"Time","",dial,"USB",1000,{},"",legacy::TimePreset::wwv_usb},beat);
    }
    require(goal.done(refs,choices),
            "Fresh agreeing clock and frequency references still launched deep scan");
    const TimeScanGoal fresh{choices.generation(),refs.generation(),true};
    require(fresh.aim(choices,refs)==QuickAim::time&&!fresh.done(refs,choices),"Fresh scan used stale evidence");
}
void manual_choices() {
    using gui::legacy_ui::TimeChoices;
    Fake f;
    TimeChoices choices;
    gui::ui::FieldState list;
    const legacy::TimeCorrection pair{0,f.steady(),f.wall*1000};
    // No historical calibration, malformed phase, out-of-range or auto
    // selection can enter the set of accepted corrections.
    auto bad=f.fix();bad.live=false;
    require(!choices.calendar(bad,pair)&&!choices.phase({500000,1})&&
            !choices.phase({1,2})&&!choices.ft8(1000001,pair),"Untrusted clock choice accepted");
    require(choices.phase({25000,3600,f.steady(),pair.wall_us})&&choices.ft8(-5000,pair),
            "Missing eligible phase choices");
    choices.publish(list);
    require(list.records.size()==2&&!choices.selected()&&!choices.toggle("made up"),
            "New corrections changed the manual set");
    const auto first=list.records[0].id,second=list.records[1].id;
    require(choices.toggle(first)&&choices.toggle(second)&&choices.preview().starts_with("+10.000 ms"),
            "Selected corrections did not preview their signed average");
    require(choices.toggle(first)&&choices.preview().starts_with("+25.000 ms")&&choices.toggle(first),
            "Deselecting a correction did not update the average");
    for(int i=0;i<32;++i)choices.ft8(i,pair);
    choices.publish(list);
    std::array<legacy::TimeCorrection,16> out{};
    require(list.records.size()==16&&choices.selection(out).size()==2,"History replaced an accepted correction");
    gui::legacy_ui::ClockJob job(f.access(),f.setter());
    job.hold_average(choices.selection(out));
    require(job.held()&&job.can_sync()&&job.preview().starts_with("+10.000 ms")&&!f.entered,
            "Manual average was not frozen before explicit sync");
    choices.clear();
    job.sync();wait([&]{return f.entered.load();});f.allow();wait([&]{job.poll();return !job.busy();});
    require(f.writes==1&&f.written==1800000000010LL&&!job.can_sync(),"Average setter did not apply exactly once");
    job.release();job.close();
}
void delayed_service_and_latest() {
    Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());
    require(job.poll()&&!job.poll(),"Unchanged time review caused repeat revisions");
    job.receive(f.fix());job.hold();job.sync();
    require(job.busy()&&!job.can_sync()&&!job.can_hold(),"Asynchronous clock controls stayed enabled");
    wait([&]{return f.entered.load(std::memory_order_acquire);});
    require(f.writes==0,"Clock was written before fake permission completed");
    f.advance(seconds(23));
    job.receive(f.fix(-777,legacy::TimeSource::dcf_am));
    require(job.preview().find("+125 ms | WWV/WWVH | held")!=std::string::npos,"New reception changed the busy held selection");
    valid_layout(job.preview());
    bool rejected=false;
    try {job.release();}catch(const std::exception&) {rejected=true;}
    require(rejected,"Release replaced a held time during application");
    const auto target=f.wall+125;f.allow();
    wait([&]{job.poll();return !job.busy();});
    require(f.writes==1&&f.written==target,"Dated service target did not include authorization delay");
    require(job.preview().starts_with("System clock synchronized"),"Clock completion was not presented");
    require(!job.can_sync(),"Completed asynchronous hold could be applied twice");
    job.release();require(job.preview().starts_with("-902 ms | DCF77 AM"),"Completion overwrote a newer latest observation");
    valid_layout(job.preview());
    job.close();require(job.ready_to_close(),"Idle clock job did not close");
}
void invalidation_during_service() {
    Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());job.receive(f.fix());job.hold();job.sync();
    wait([&]{return f.entered.load(std::memory_order_acquire);});
    job.invalidate_latest();require(job.held(),"Invalidating latest lost the operator's hold");
    f.allow();wait([&]{job.poll();return !job.busy();});
    job.release();require(!job.can_hold()&&job.preview().starts_with("Waiting"),"Completion resurrected invalidated latest time");
}
void denied_and_cancelled() {
    {
        Fake f;f.deny=true;gui::legacy_ui::ClockJob job(f.access(),f.setter());
        job.receive(f.fix());job.hold();job.sync();f.allow();
        wait([&]{job.poll();return !job.busy();});
        require(f.writes==0&&job.preview().starts_with("Injected clock permission denied"),"Asynchronous permission failure was hidden");
        valid_layout(job.preview());
        require(!job.can_sync()&&job.can_hold(),"Failed service outcome kept its old write authorization");
        f.deny=false;job.hold();job.sync();wait([&]{job.poll();return !job.busy();});
        require(f.writes==1&&job.preview().find("permission denied")==std::string::npos,"Successful retry kept an obsolete error");
    }
    {
        Fake f;f.after_write_error=true;gui::legacy_ui::ClockJob job(f.access(),f.setter());
        job.receive(f.fix());job.hold();job.sync();f.allow();
        wait([&]{job.poll();return !job.busy();});
        require(f.writes==1&&!job.can_sync()&&job.can_hold(),"Service failure after a write retained stale authorization");
        require(job.preview().starts_with("Service readback failed after update"),"Service readback failure was hidden");
        valid_layout(job.preview());
    }
    {
        Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());
        job.receive(f.fix());job.hold();job.sync();wait([&]{return f.entered.load(std::memory_order_acquire);});
        job.close();
        wait([&]{return job.ready_to_close();});
        job.poll();require(!job.busy()&&!job.can_sync()&&!job.can_hold()&&f.writes==0,"Closing did not cancel pending clock application");
    }
}
void monitor_to_clock_controls() {
    using C=gui::ui::Command;
    using F=gui::ui::Field;
    std::atomic<int> attempts=0;
    std::atomic<std::int64_t> requested=0;
    gui::legacy_ui::Controller controller([]{return false;},[&](std::int64_t utc_us,auto,std::stop_token) {
        requested=utc_us;
        ++attempts;
        throw std::runtime_error("Injected permission failure");
    });
    controller.selected(true);
    const auto rows=legacy::frequencies();
    const auto row=std::find_if(rows.begin(),rows.end(),[](const auto& r){
        return r.time_preset==legacy::TimePreset::pcsk;
    });
    require(row!=rows.end(),"Missing PCSK time preset");
    controller.radio_page(false,true);
    controller.select(F::legacy_time_preset,std::to_string(1+(row-rows.begin())));
    const auto capture=controller.observer();
    const auto pcm=pcsk_fixture::signal(1000,1.871,std::numbers::pi/5,false,false,false,false,2);
    const auto start=steady_clock::now();
    capture({},8000);
    // Use the normal callback-arrival path. The extra test time is the
    // shortest two-packet PCSK broadcast, with no actual device or setter.
    for(std::size_t i=0;i<pcm.size();i+=800) {
        const auto n=std::min<std::size_t>(800,pcm.size()-i);
        std::this_thread::sleep_until(start+microseconds((i+n)*125));
        capture(std::span(pcm).subspan(i,n),8000);
        controller.poll();
    }
    wait([&]{controller.poll();return controller.enabled(C::legacy_hold_time);});
    const auto& preview=controller.field(F::legacy_time_review).text;
    require((preview.starts_with("+")||preview.starts_with("-"))&&preview.find(" ms | PCSK225")!=preview.npos&&
            preview.find("UNCALIBRATED")!=preview.npos,"Missing signed PCSK clock preview");
    const auto& choices=controller.field(F::legacy_time_choices).records;
    require(!choices.empty(),"Live calendar did not produce a correction choice");
    const auto id=choices.front().id;
    controller.select(F::legacy_time_choices,id);
    require(preview.find("Manual selection")!=preview.npos&&preview.find("Hold correction")!=preview.npos&&
            !attempts,"Selecting a correction changed the clock or lost the single-reading review");
    controller.toggle(F::legacy_correction_text,true);
    const auto& copy=controller.field(F::legacy_time_snapshot);
    const auto expected=choices.front().cells[0].text+"\n"+choices.front().cells[1].text;
    require(copy.visible&&copy.enabled&&copy.text.starts_with(expected)&&expected.starts_with("[x]")&&
            !controller.field(F::legacy_time_choices).visible&&!controller.enabled(C::legacy_hold_time),
            "Time text view omitted the checked correction or allowed a stale review");
    controller.select(F::legacy_time_choices,id);
    controller.edit(F::legacy_time_snapshot,"+999 ms");
    require(copy.text.starts_with(expected)&&choices.front().cells[0].text.starts_with("[x]")&&!attempts,
            "Editing the snapshot or a delayed row click changed the correction");
    controller.toggle(F::legacy_correction_text,false);
    require(!copy.visible&&copy.text.empty()&&controller.field(F::legacy_time_choices).visible,
            "Live review did not replace the time snapshot");
    controller.select(F::legacy_time_choices,id);
    require(preview.find("PCSK225")!=preview.npos,"Deselection did not restore the latest reading");
    controller.activate(C::legacy_sync_clock);
    require(!controller.enabled(C::legacy_sync_clock)&&attempts==0,"Received time bypassed Hold");
    controller.activate(C::legacy_hold_time);
    require(controller.enabled(C::legacy_sync_clock)&&attempts==0&&preview.find("held")!=preview.npos,
            "Hold changed the clock or failed to admit the held observation");
    controller.activate(C::legacy_copy_time);
    const auto requests=controller.take_services();
    require(requests.size()==1&&requests.front().kind==gui::ui::ServiceKind::clipboard&&
            requests.front().value.starts_with("[ ]")&&requests.front().value.find("PCSK225")!=std::string::npos,
            "Copy time list missed an unchecked observation while time was held");
    controller.complete_service({requests.front().id,false,{},"No clipboard"});
    require(controller.command_label(C::legacy_copy_time)=="Copy failed"&&controller.enabled(C::legacy_copy_time)&&
            controller.enabled(C::legacy_sync_clock)&&!attempts,"Clipboard failure affected the clock or prevented retry");
    controller.toggle(F::legacy_correction_text,true);
    require(copy.visible&&copy.enabled&&copy.text.starts_with("[ ]")&&!controller.enabled(C::legacy_sync_clock),
            "A held reading could not be copied safely");
    controller.toggle(F::legacy_correction_text,false);
    require(controller.enabled(C::legacy_sync_clock)&&!attempts,"Copying disturbed the held clock observation");
    capture({},0);controller.poll();
    controller.activate(C::legacy_sync_clock);
    wait([&]{controller.poll();return preview.find("Injected permission failure")!=preview.npos;});
    require(attempts==1&&requested/1000>pcsk_fixture::epoch+4500&&!controller.enabled(C::legacy_sync_clock),
            "Clock action did not advance the captured reference or allowed a double write");
    controller.activate(C::legacy_hold_time);
    require(!controller.enabled(C::legacy_hold_time)&&preview.find("Waiting")!=preview.npos,
            "Ended input left a stale reading actionable after Release");
    controller.close();wait([&]{controller.poll();return controller.ready_to_close();});
}
// NIST WWVB amplitude code, independently encoded from the published field
// positions. The 1003.7 Hz beat represents a small tuning error on USB.
std::vector<float> wwvb_audio() {
    using Frame=std::array<int,60>;
    const sys_time<milliseconds> first=sys_days{year{2026}/December/18}+hours{23}+minutes{56};
    std::vector<float> pcm;
    pcm.reserve(182*8000);
    double phase=.371;
    constexpr double step=2*std::numbers::pi*1003.7/8000;
    for(int minute=0;minute<4;++minute) {
        const auto date_time=first+minutes{minute};
        const auto day=floor<days>(date_time);
        const year_month_day date{day};
        const hh_mm_ss tod{date_time-day};
        const int doy=static_cast<int>((day-sys_days{date.year()/January/1}).count()+1);
        const int y=int(date.year())%100;
        const int h=static_cast<int>(tod.hours().count());
        const int m=static_cast<int>(tod.minutes().count());
        Frame frame{};
        for(int i:{0,9,19,29,39,49,59})frame[i]=2;
        const auto msb=[&](int pos,int count,int value) {
            for(int i=0;i<count;++i)frame[pos+i]=(value>>(count-i-1))&1;
        };
        msb(1,3,m/10);msb(5,4,m%10);
        msb(12,2,h/10);msb(15,4,h%10);
        msb(22,2,doy/100);msb(25,4,(doy/10)%10);msb(30,4,doy%10);
        msb(45,4,y/10);msb(50,4,y%10);
        frame[36]=frame[38]=1;frame[55]=date.year().is_leap();
        for(int sec=0;sec<60&&pcm.size()<182*8000;++sec) {
            const double width=frame[sec]==2?.8:frame[sec]==1?.5:.2;
            for(int i=0;i<8000;++i) {
                const double amp=i<width*8000?.14:1.;
                // WWVB's phase code begins 100 ms after the amplitude edge.
                const auto symbol=(pcm.size()+7200)/8000;
                const double flip=(symbol*7+symbol/3)%5<2?-1.:1.;
                pcm.push_back(static_cast<float>(.5*amp*flip*std::cos(phase)));
                phase+=step;
                if(phase>2*std::numbers::pi)phase-=2*std::numbers::pi;
            }
        }
    }
    return pcm;
}
void world_map_time_preset() {
    using F=gui::ui::Field;
    using C=gui::ui::Command;
    std::atomic<int> writes=0;
    gui::legacy_ui::Controller controller([]{return false;},[&](auto,auto,std::stop_token) {++writes;});
    controller.selected(true);
    controller.radio_page(false);
    controller.console_page(false);
    const auto& frequencies=legacy::frequencies();
    const auto entry=std::find_if(frequencies.begin(),frequencies.end(),[](const auto& f) {
        return f.group=="Time"&&f.label.find("WWVB / MSF / JJY 60 kHz")!=std::string_view::npos;
    });
    require(entry!=frequencies.end(),"60 kHz time preset is missing");
    const auto id=std::to_string(1+(entry-frequencies.begin()));
    controller.select(F::legacy_time_preset,id);
    require(controller.field(F::legacy_time_preset).selected==id,"World map did not select the 60 kHz preset");
    require(controller.field(F::legacy_dial).text=="59000"&&controller.field(F::legacy_sideband).selected=="USB",
            "60 kHz preset did not configure the 1 kHz USB beat");
    const auto& preview=controller.field(F::legacy_time_review).text;
    require(preview.find("Waiting")!=preview.npos,"World map omitted waiting state");
    const auto capture=controller.observer();
    const auto pcm=wwvb_audio();
    capture({},8000);
    bool progress=false;
    // Feed accelerated test audio with a bounded queue. This deliberately
    // makes the result historical, which must never authorize a clock write.
    for(std::size_t i=0;i<pcm.size();i+=4000) {
        capture(std::span(pcm).subspan(i,std::min<std::size_t>(4000,pcm.size()-i)),8000);
        controller.poll();
        if(i<100*8000&&preview.find("s audio")!=preview.npos&&
           preview.find("LF beat")!=preview.npos)progress=true;
        std::this_thread::sleep_for(milliseconds(35));
    }
    require(progress,"World map did not show LF beat and audio progress");
    wait([&]{controller.poll();return preview.find("2026-12-18")!=preview.npos;});
    require(preview.find("WWVB AM")!=preview.npos,"World map omitted the received UTC source");
    require(preview.find("historical input")!=preview.npos,"Accelerated input was marked as live");
    require(controller.field(F::legacy_time_choices).records.empty(),"Historical data offered for clock averaging");
    require(controller.field(F::legacy_frequency_choices).records.empty()&&
            !controller.enabled(C::legacy_apply_calibration)&&!controller.enabled(C::legacy_reset_calibration),
            "Historical replay offered frequency correction");
    require(controller.enabled(C::legacy_hold_time),"Decoded historical time could not be reviewed");
    controller.activate(C::legacy_hold_time);
    require(!controller.enabled(C::legacy_sync_clock)&&writes==0,"Decoded audio changed the clock");
    controller.activate(C::legacy_hold_time);
    controller.select(F::legacy_time_preset,"auto");
    controller.poll();
    require(!controller.enabled(C::legacy_hold_time)&&preview.find("Broadcast time off")!=preview.npos,
            "Retuning retained a stale time fix");
    capture({},0);
    controller.close();wait([&]{controller.poll();return controller.ready_to_close();});
    require(writes==0,"World map performed an unsolicited clock write");
}
void formatting_and_poll() {
    Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());
    auto fix=f.fix();fix.source=static_cast<legacy::TimeSource>(255);job.receive(fix);
    require(!job.has_reading()&&!job.can_hold()&&job.preview().find("source")!=std::string::npos,
            "Invalid source was retained by the GUI");
    job.receive(f.fix());job.hold();
    valid_layout(job.preview());job.poll();f.advance(seconds(1));require(job.poll(),"Observation age failed to update GUI revision");
    f.wall+=1000;require(job.poll()&&!job.can_sync(),"Clock step failed to update action state");
    require(job.preview().starts_with("System clock changed after Hold"),"A material clock change was below the preview");
    valid_layout(job.preview());
    gui::legacy_ui::ClockJob unavailable;require(!unavailable.can_sync(),"Default review has an unsolicited platform setter");
}
void ft_scan_policy() {
    using gui::legacy_ui::FtScan;
    using Mode=legacy::Mode;
    const auto rows=legacy::frequencies();
    const auto find=[&](unsigned hz,Mode mode) {
        for(std::size_t i=0;i<rows.size();++i)
            if(rows[i].dial_hz==hz&&rows[i].profile==mode&&!rows[i].satellite_norad)return i;
        throw std::runtime_error("Expected terrestrial FT preset is missing");
    };
    FtScan scan(false);
    const auto ft8_20=find(14074000,Mode::ft8),ft4_20=find(14080000,Mode::ft4);
    auto now=steady_clock::time_point(seconds(1234));
    require(!scan.satellites()&&scan.size()>20,"Terrestrial scan omitted supported FT presets");
    auto first=scan.terrestrial(now);
    require(first==ft8_20,"FT8 20 m is not the first terrestrial discovery preset");
    scan.finish(*first,now,1);
    auto second=scan.terrestrial(now);
    require(second==ft4_20,"FT4 20 m was not paired immediately after FT8");
    scan.finish(*second,now,0);
    auto third=scan.terrestrial(now);
    require(third==ft8_20,"Recent useful activity did not revisit its FT8 dial");
    scan.finish(*third,now,1);
    const auto fourth=scan.terrestrial(now);
    require(fourth==find(7074000,Mode::ft8),"Busy FT8 visit stopped discovery");
    scan.finish(*fourth,now,0);
    require(scan.terrestrial(now+minutes(10))==find(7047500,Mode::ft4),
            "Stale FT8 activity kept preempting discovery");

    // At UTC 2 s the current FT8 start was 1.5 s ago. Use the gap for
    // other dials without taking a rotation slot or losing the next start.
    FtScan gaps(false);
    require(gaps.next_dial(now,2.)==ft8_20,"Missing full-visit anchor");
    require(!gaps.reserve(ft8_20,now,1.,.1)&&!gaps.reserve(ft8_20,now,14.,.1)&&
            !gaps.reserve(ft8_20,now,2.,1.),"Survey interrupted a possible full frame or late handback");
    require(gaps.reserve(ft8_20,now,2.,.1),"Large FT8 gap was wasted");
    std::optional<std::size_t> heard;
    for(int i=0;i<7;++i) {
        const auto t=now+seconds(i*2);
        const auto dial=gaps.next_dial(t,2.+2*i);
        require(bool(dial),"No dial while surveying");
        if(!gaps.probing()) {
            require(*dial==ft8_20&&i>=2&&i<=5,"Did not return in time for the reserved FT8 start");
            require(!gaps.reserve(*dial,t,2.,.1),"Slow return created an endless loop of missed slots");
            gaps.finish(*dial,t,0);
            break;
        }
        require(*dial!=ft8_20&&!rows[*dial].satellite_norad&&dial!=heard,
                "Quick look reused its anchor, a relay, or a recently checked preset");
        gaps.sampled(*dial,t,!heard);
        if(!heard)heard=dial;
    }
    require(!gaps.probing()&&heard&&gaps.next_dial(now+seconds(16),18.)==heard,
            "The promising short look did not earn a full-slot revisit");
    FtScan gap4(false);
    require(gap4.reserve(ft4_20,now,2.,.1)&&gap4.return_due(now+seconds(5),7.)&&
            gap4.return_due(now,4.),"Short FT4 gap ignored the deadline or a clock jump");
    gap4.interrupt();
    gap4.tuned(3.);
    require(!gap4.probing()&&!gap4.reserve(ft4_20,now,2.,.1),
            "A slow receiver attempted an unsafe FT4 round trip");

    FtScan coverage(false);
    std::vector<bool> seen(rows.size());
    now=steady_clock::time_point(seconds(2000));
    for(std::size_t n=0;n<coverage.size()*2+2;++n) {
        const auto next=coverage.terrestrial(now);
        require(next.has_value(),"Terrestrial scan stalled before covering its preset list");
        seen[*next]=true;
        coverage.finish(*next,now,*next==ft8_20?7:1);
    }
    for(std::size_t i=0;i<rows.size();++i)
        if(!rows[i].satellite_norad&&rows[i].profile&&legacy::is_ft(*rows[i].profile))
            require(seen[i],"Adaptive activity revisits starved a terrestrial FT preset");

    const auto dwell_check=[&](Mode mode,double utc,bool active) {
        const double period=legacy::FtSlot::period(mode).count()*.001;
        const double offset=legacy::FtSlot::offset(mode).count()*.001;
        const double expected=std::ceil((utc+.1-offset)/period)*period+offset-utc+
            double(legacy::ftx_waveform_samples(mode))/legacy::sample_rate+
            (mode==Mode::ft4?1.4:2.)+(active?period:0.);
        require(std::abs(FtScan::dwell(mode,utc,active)-expected)<1e-9,
                "Dwell did not include a complete UTC waveform slot");
    };
    for(const auto mode:{Mode::ft4,Mode::ft8}) {
        const double phase=legacy::FtSlot::offset(mode).count()*.001;
        const double period=legacy::FtSlot::period(mode).count()*.001;
        dwell_check(mode,phase-.01,false);
        dwell_check(mode,phase+.01,false);
        const double quiet=FtScan::dwell(mode,phase+.01,false);
        const double active=FtScan::dwell(mode,phase+.01,true);
        require(std::abs((active-quiet)-period)<1e-9,
                "A productive dial did not receive one additional complete slot");
        require(FtScan::dwell(mode,phase-.2,false)<FtScan::dwell(mode,phase+.2,false),
                "Dwell failed to bridge a UTC slot boundary");

        const auto i=mode==Mode::ft8?ft8_20:ft4_20;
        FtScan parity(false);
        const double start=phase+.01;
        parity.completed(i,now,start,0);
        parity.sampled(i,now,false);
        parity.interrupt();
        parity.finish(i,now,0,true);
        require(std::abs(parity.listen_seconds(i,start+2*period,false)-active)<1e-9&&
                std::abs(parity.listen_seconds(i,start+period,false)-quiet)<1e-9,
                "A quiet, interrupted or failed visit stranded senders on the other parity");
        parity.completed(i,now,start+2*period,0);
        require(std::abs(parity.listen_seconds(i,start+4*period,false)-quiet)<1e-9,
                "A completed pair kept imposing extra slots on a quiet dial");
    }

    // Exercise two whole quiet rotations including each band's different
    // period. A stable setup delay must never lock a quiet dial to one side.
    for(double delay:{.1,1.25,3.}) {
        FtScan sweep(false);
        std::vector<unsigned> covered(rows.size());
        double utc=1801000000.;
        for(std::size_t n=0;n<2*sweep.size();++n) {
            const auto i=*sweep.terrestrial(now);
            utc+=delay;
            const auto mode=*rows[i].profile;
            const double period=legacy::FtSlot::period(mode).count()*.001;
            const double offset=legacy::FtSlot::offset(mode).count()*.001;
            const auto slot=static_cast<long long>(std::ceil((utc+.1-offset)/period));
            const double seconds=sweep.listen_seconds(i,utc,false);
            covered[i]|=1u<<(slot%2);
            if(seconds>FtScan::dwell(mode,utc,false)+.5*period)covered[i]|=3;
            sweep.completed(i,now,utc,0);
            utc+=seconds;
        }
        for(std::size_t i=0;i<rows.size();++i)
            if(!rows[i].satellite_norad&&rows[i].profile&&legacy::is_ft(*rows[i].profile))
                require(covered[i]==3,"A weak station could be missed every sweep on one parity");
    }

    FtScan disabled(false),enabled(true);
    require(!disabled.satellites()&&enabled.satellites(),"Satellite FT4 opt-in did not gate relay search");
    FtScan location(true);
    for(const auto expected:{ft8_20,ft4_20,find(144174000,Mode::ft8),
                             find(432174000,Mode::ft8),find(144170000,Mode::ft4)}) {
        const auto visit=location.terrestrial(now);
        require(visit==expected,"Local bands were too far apart in satellite FT discovery");
        location.completed(*visit,now,1000.,0);
    }
    std::array<std::size_t,2> relay{};unsigned nr=0;
    for(std::size_t i=0;i<rows.size()&&nr<relay.size();++i)
        if(rows[i].satellite_norad&&rows[i].profile==Mode::ft4&&rows[i].satellite_norad!=43700)
            relay[nr++]=i;
    require(nr==relay.size(),"Could not find two satellite FT4 presets for policy check");
    auto pick=enabled.satellite(now,[&](std::size_t i){return i==relay[0]||i==relay[1];});
    require(pick&&*pick==relay[0],"First simultaneous satellite pass was not selected");
    enabled.finish(*pick,now,0);
    pick=enabled.satellite(now,[&](std::size_t i){return i==relay[0]||i==relay[1];});
    require(pick&&*pick==relay[1],"Overlapping satellite passes did not rotate to the other preset");
    enabled.finish(*pick,now,0,true);
    pick=enabled.satellite(now,[&](std::size_t i){return i==relay[0]||i==relay[1];});
    require(pick&&*pick==relay[0],"A failed radio preparation blocked an overlapping pass");
    enabled.finish(*pick,now,0);
    pick=enabled.satellite(now,[&](std::size_t i){return i==relay[0]||i==relay[1];});
    require(pick&&*pick==relay[0],"Satellite fairness did not return to the first equal-age pass");
    enabled.finish(*pick,now,0,true);
    require(!enabled.satellite(now+seconds(29),[&](std::size_t i){return i==relay[0];}),
            "Failed radio preparation cooldown was ignored");
    pick=enabled.satellite(now+seconds(31),[&](std::size_t i){return i==relay[0];});
    require(pick.has_value(),"Failed radio preparation remained blocked after its cooldown");
}
}
int main() {
    try {
        consensus_choices();relative_consensus_choices();projected_time_review();frequency_choices();local_reference_sweep();frequency_defaults();ats_calibration();
        cross_checked_wwv_shift();coarse_wwv_shift();partial_wwv_shift();direct_wwv_scale();frequency_calibration_age();calibration_limits();frequency_history_age();quick_timing();quick_goals();
        quick_progress_and_stop();time_scan_checks();manual_choices();delayed_service_and_latest();invalidation_during_service();denied_and_cancelled();formatting_and_poll();monitor_to_clock_controls();world_map_time_preset();ft_scan_policy();
        std::cout<<"Legacy asynchronous clock review, cancellation and latest observations passed\n";
    }catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
