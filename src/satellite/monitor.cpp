#include "datapump/satellite/monitor.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/so50.hpp"
#include "datapump/station_clock.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "analytic.hpp"
#include "dial_history.hpp"
#include "matrix_tuning_history.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <iterator>
#include <limits>
#include <mutex>
#include <numbers>
#include <utility>
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
#include <thread>
#define DATAPUMP_SATELLITE_THREADS
#endif

namespace datapump::satellite {
#ifdef DATAPUMP_SATELLITE_THREADS
namespace {
using Steady = std::chrono::steady_clock;
double utc_now() {
    return station_clock::utc_now();
}
constexpr bool fsk_data_profile(RigProfile profile) {
    return profile==RigProfile::data||profile==RigProfile::matrix_fm_data;
}
constexpr double fm_setup_budget_seconds=4., key_budget_seconds=2.,
    tx_proof_budget_seconds=.65, rx_budget_seconds=1.;
constexpr double so50_after_setup_budget_seconds=key_budget_seconds+so50_activation_seconds+
    tx_proof_budget_seconds+rx_budget_seconds+fm_setup_budget_seconds+key_budget_seconds;
// Rig::key_transmit has one two-second deadline for preflight, PTT
// and TX acknowledgement. Its authorization callback is after preflight.
// Charge only the remainder there and still reject an expired transaction.
bool so50_key_fits(Steady::time_point began,double utc,double deadline) {
    const double left=key_budget_seconds-std::chrono::duration<double>(Steady::now()-began).count();
    return left>0.&&utc+left<deadline;
}
// This profile is deliberately narrow: wide USB-D reception, a 67 Hz
// repeater access tone on the FM-D uplink, and CI-V PTT only.  In
// particular, a receive-only survey or externally keyed split must never
// inherit the Matrix FM playback authorization.
bool valid_matrix_fm_data(const RigPlan& p) {
    return p.profile==RigProfile::matrix_fm_data&&!p.receive_only&&!p.operator_ptt&&!p.tx_lsb&&
        p.wide_rx&&p.tone_tenths_hz==670&&p.tx_power_watts&&
        std::isfinite(*p.tx_power_watts)&&*p.tx_power_watts>0;
}
bool valid_so50_activation(std::size_t mode,const RigPlan& p) {
    return mode<catalog().size()&&catalog()[mode].norad==27607&&valid_matrix_fm_data(p)&&
        std::abs(p.tx_dial_hz-catalog()[mode].uplink_hz)<5000.;
}
// The pre-demodulator IF is a separate receive path. It must never be
// included in fsk_data_profile(), which also controls TX authorization.
bool valid_matrix_if(const RigPlan& p) {
    return p.profile==RigProfile::tunnel_if&&p.receive_only&&!p.operator_ptt&&
        !p.wide_rx&&!p.tx_power_watts&&p.tx_dial_hz==0&&!p.tone_tenths_hz;
}
bool matrix_receive_profile(const RigPlan& p) {
    return p.profile==RigProfile::data||valid_matrix_fm_data(p)||valid_matrix_if(p);
}
double physical_rx(const RigPlan& p) {
    return std::round(p.legacy_if_hz?p.legacy_if_hz:p.rx_dial_hz);
}
bool valid(RigPlan p,bool automatic) {
    // This split-output profile belongs to the owned Satellite Tunnel
    // session, not the shared passive radio monitor.
    if(p.tunnel_echo_if)return false;
    // A manually tuned station may monitor the actual 10 GHz downlink.
    const auto dial=[automatic](double hz) {
        return automatic?civ_dial_hz(hz):std::isfinite(hz)&&hz>0&&hz<=1e11;
    };
    if(p.profile==RigProfile::matrix_fm_data&&!valid_matrix_fm_data(p))return false;
    if(p.profile==RigProfile::tunnel_if&&!valid_matrix_if(p))return false;
    if(p.track_tx_power&&(p.profile!=RigProfile::data||p.receive_only||p.operator_ptt||
       !p.tx_power_watts||!std::isfinite(*p.tx_power_watts)||*p.tx_power_watts<=0||
       (automatic&&*p.tx_power_watts>ic7100_power_scale_watts(p.tx_dial_hz))))return false;
    if(!p.valid_if_owner()||(p.legacy_if_hz&&(!automatic||
       (p.profile!=RigProfile::data&&!console_data(p.profile))||!dial(p.legacy_if_hz))))return false;
    return dial(p.rx_dial_hz)&&(p.receive_only||(p.profile!=RigProfile::quiet&&dial(p.tx_dial_hz)));
}
bool same(RigPlan a,RigPlan b) {
    return a.profile==b.profile&&a.operator_ptt==b.operator_ptt&&a.track_tx_power==b.track_tx_power&&
        a.tunnel_echo_if==b.tunnel_echo_if&&
        std::round(a.legacy_if_hz)==std::round(b.legacy_if_hz)&&
        a.tone_tenths_hz==b.tone_tenths_hz&&a.wide_rx==b.wide_rx&&
        std::round(a.rx_dial_hz)==std::round(b.rx_dial_hz)&&
        a.receive_only==b.receive_only&&(a.receive_only||
        (std::round(a.tx_dial_hz)==std::round(b.tx_dial_hz)&&a.tx_lsb==b.tx_lsb&&a.tx_power_watts==b.tx_power_watts));
}
// Small tuning corrections within a receive window do not discard a partially
// accumulated FT frame. A change of window starts a new observation.
bool same_window(RigPlan a,RigPlan b) {
    if(console_profile(a.profile))return same(a,b);
    return a.profile==b.profile&&a.operator_ptt==b.operator_ptt&&
        std::abs(a.legacy_if_hz-b.legacy_if_hz)<1000.&&
        a.tone_tenths_hz==b.tone_tenths_hz&&a.wide_rx==b.wide_rx&&
        a.receive_only==b.receive_only&&std::abs(a.rx_dial_hz-b.rx_dial_hz)<1000.;
}
constexpr std::size_t block_samples=4096, block_count=64, max_results=128;
struct Block {
    std::array<float,block_samples> samples{};
    // Pack simultaneous channels into the existing bounded audio queue.
    // The primary channel always occupies the first size samples.
    std::array<int,audio::IfSlice::max_adjacent> offsets{};
    std::size_t adjacent=0;
    std::size_t size=0;
    std::uint32_t rate=0;
    double end_utc=0;
    std::uint64_t generation=0;
};
using detail::Dial;
struct FtMixer {
    static constexpr double rate=8000., tau=2*std::numbers::pi;
    detail::Analytic analytic;
    double phase=0, next_utc=0;
    bool reset() {
        analytic.reset();
        phase=next_utc=0;
        return false;
    }
    bool shift(std::span<const float> input,double first,std::span<float> output,
               std::span<const Dial> pieces) {
        // Mix at the time represented by the FIR output, including when the
        // delay straddles a physical retune. The oscillator phase never jumps.
        std::size_t piece=0;
        for(std::size_t i=0;i<input.size();++i) {
            const double at=first+i/rate;
            while(piece+1<pieces.size()&&pieces[piece+1].utc<=at)++piece;
            const auto& d=pieces[piece];
            const double hz=d.hz-virtual_at(d,at);
            if(!std::isfinite(input[i])||!std::isfinite(hz)||std::abs(hz)>1500.)return reset();
            std::complex<float> z;
            if(!analytic.push(input[i],z)) {output[i]=0;continue;}
            output[i]=(z*std::polar(1.f,static_cast<float>(phase))).real();
            if(!std::isfinite(output[i]))return reset();
            phase=std::remainder(phase+tau*(hz-.5*d.virtual_rate/rate)/rate,tau);
        }
        return true;
    }
};
struct SpectrumSnapshot {
    std::uint64_t display_epoch;
    std::vector<SpectrumRow> rows;
};
}

struct Monitor::Impl {
    mutable std::mutex mutex;
    // Serial handoff waits with mutex unlocked. A concurrent tune must not
    // withdraw that stop request while the worker still owns the port.
    std::mutex control;
    std::condition_variable wake;
    std::atomic<bool> dropped{false};
    std::atomic<std::uint64_t> connection_epoch{0};
    bool closing=false, requested=false, automatic=false, ready=false, radio_busy=false, transmitting=false;
    bool detector_failed=false, radio_failed=false, radio_owned=false, restore_on_stop=true;
    bool snapshot_lost=false, external_ptt=false, auto_reconnect=false;
    RadioRelease release_result=RadioRelease::no_session;
    bool key_requested=false, key_actions=false, keyed=false, manual_key=false, manual_checked=false, tx_fault=false, finish_requested=false;
    std::uint64_t key_ticket=0, key_done=0, finish_ticket=0, finish_done=0;
    std::stop_token key_stop;
    std::stop_source radio_open_stop;
    std::function<bool()> current_pass;
    std::optional<So50Activation> activation;
    Steady::time_point lease{}, manual_deadline{}, next_key_check{};
    Steady::time_point next_meter_check{};
    TransmitMeters peaks;
    std::shared_ptr<TransmitMeterLog> transmit_meter_log;
    std::uint64_t po_samples=0,alc_samples=0,swr_samples=0,vd_samples=0;
    bool extended_meters=false;
    std::uint64_t meter_session=0;
    std::size_t mode=0;
    RigPlan desired{}, applied{};
    double slope=0, dial_slope=0, beacon_hz=0, beacon_utc=0;
    CenterProbe center_probe=CenterProbe::off;
    std::uint64_t generation=0, display_epoch=0, request=0, window=0, verify_request=0, verify_done=0;
    std::uint64_t ft_request=0; // Odd while intensive search is requested.
    std::array<Block,block_count> queue{};
    std::size_t head=0, count=0;
    std::deque<Dial> dials;
    detail::MatrixTuningHistory matrix;
    std::vector<Reception> results;
    std::shared_ptr<const SpectrumSnapshot> spectrum_snapshot;
    double listen_after=0, ft_after=0, physical_ack_utc=0;
    std::string device;
    std::string state="Satellite listening is off", tx_error;
    std::optional<unsigned> usb_mod, rf_power;
    std::thread dsp, radio;
    std::function<std::unique_ptr<CivTransport>()> transport_factory;

    explicit Impl(std::function<std::unique_ptr<CivTransport>()> factory={}) : transport_factory(std::move(factory)) {
        dsp=std::thread([this]{dsp_loop();});
        try {radio=std::thread([this]{radio_loop();});}
        catch(...) {
            {std::lock_guard lock(mutex);closing=true;}
            wake.notify_all();
            dsp.join();
            throw;
        }
    }
    ~Impl() {
        {std::lock_guard lock(mutex);closing=true;radio_open_stop.request_stop();}
        wake.notify_all();
        if(dsp.joinable())dsp.join();
        if(radio.joinable())radio.join();
    }
    void clear_audio(bool keep_display=false) {
        ++generation;
        if(!keep_display)++display_epoch;
        head=count=0;
        results.clear();
    }
    void clear_meters(bool extended=false,bool clear_log=true) {
        ++meter_session;
        peaks={};
        po_samples=alc_samples=swr_samples=vd_samples=0;
        extended_meters=extended;
        if(clear_log)transmit_meter_log.reset();
    }
    bool acknowledged_power(std::size_t index,double watts) const {
        return std::isfinite(watts)&&watts>0&&requested&&automatic&&ready&&
            !radio_failed&&!detector_failed&&mode==index&&fsk_data_profile(applied.profile)&&
            (applied.profile!=RigProfile::matrix_fm_data||valid_matrix_fm_data(applied))&&
            !applied.receive_only&&!applied.operator_ptt&&usb_mod.value_or(0)&&
            applied.tx_power_watts&&*applied.tx_power_watts>0&&*applied.tx_power_watts<=watts;
    }
    // Between preflight and verified PTT keep the checked power, but
    // continue to follow both Doppler dials. The newest pending Auto step
    // becomes actionable as soon as the serial owner confirms TX.
    RigPlan tuning_plan() const {
        auto plan=desired;
        if(transmitting&&!keyed&&plan.track_tx_power&&applied.track_tx_power)
            plan.tx_power_watts=applied.tx_power_watts;
        return plan;
    }
    void boundary(bool keep_display=false) {
        // An authorization dialog can outlive this plan. Invalidate the
        // pending open before it can configure a dial the operator left.
        radio_open_stop.request_stop();
        ++connection_epoch;
        ++window;
        clear_audio(keep_display);
        dials.clear();
        matrix.reset();physical_ack_utc=0;
        ready=false;
        listen_after=ft_after=0;
    }
    void accept(RigPlan p,bool controlled,double rate,bool physical_ack=false) {
        const double now=utc_now();
        double virtual_hz=p.rx_dial_hz;
        if(!dials.empty()&&!valid_matrix_if(p)) {
            virtual_hz=virtual_at(dials.back(),now);
            // A clock step, stale trajectory or very large correction cannot
            // be safely represented in the existing audio window.
            if(now<dials.back().utc||std::abs(virtual_hz-p.rx_dial_hz)>1500.) {
                clear_audio(now>=dials.back().utc);dials.clear();virtual_hz=p.rx_dial_hz;
                listen_after=now+(controlled?0.35:0.);
            }
        }
        if(!ready)listen_after=now+(controlled?0.35:0.);
        applied=p;
        ready=true;
        if(controlled&&physical_ack) {
            physical_ack_utc=now;
            matrix.acknowledged(now,physical_rx(p));
        }
        if(dials.empty()||dials.back().hz!=p.rx_dial_hz||dials.back().virtual_rate!=rate) {
            dials.push_back({now,p.rx_dial_hz,virtual_hz,rate});
            while(dials.size()>4096||(!dials.empty()&&dials.front().utc<now-180.))
                dials.pop_front();
        }
        if(!key_actions)state=controlled?"IC-7100 USB · CI-V acknowledged":"Listening with the operator's dial";
    }
    // Retire every pending TX authorization before reopening a port. The
    // latest receive plan survives, but no PTT command or queued preflight
    // can cross this boundary. Frequent Doppler updates do not defeat the
    // retry interval. Stop and device handoff remain immediately interruptible.
    void retry_receive(std::unique_lock<std::mutex>& lock) {
        clear_meters();
        if(transmitting||key_actions||verify_request!=verify_done)tx_error=state;
        transmitting=keyed=key_requested=key_actions=finish_requested=false;
        key_done=key_ticket;finish_done=finish_ticket;verify_done=verify_request;
        current_pass={};key_stop={};
        external_ptt=false;
        boundary();
        tx_fault=true;
        state+=" · retrying receive";
        const auto previous=device;
        wake.notify_all();
        wake.wait_for(lock,std::chrono::seconds(1),[&]{
            return closing||!requested||!automatic||!auto_reconnect||device!=previous;
        });
        if(auto_reconnect)tx_fault=false;
    }
    void radio_loop() noexcept {
        for(;;) {
            std::string failure="Radio worker stopped";
            try { radio_session(); return; }
            catch(const std::exception& e) {failure+=std::string(": ")+e.what();}
            catch(...) {}
            // The Rig destructor has completed its bounded PTT cleanup.
            std::unique_lock lock(mutex);
            if(radio_owned)release_result=RadioRelease::unknown;
            radio_busy=radio_owned=false;
            state=std::move(failure);
            if(!auto_reconnect||closing) {
                clear_meters();
                radio_failed=true;ready=false;transmitting=keyed=false;clear_audio();
                tx_error=state;
                wake.notify_all();
                return;
            }
            snapshot_lost|=ready;
            retry_receive(lock);
        }
    }
    // One serial owner retains the activation and DATA handoff. Ordinary
    // Doppler updates may replace desired. A stop or receive-window change
    // invalidates the ticket and always returns the radio to RX.
    std::string activate_so50(Rig& rig,std::uint64_t ticket,std::uint64_t this_window,
                             std::stop_token stop,const So50Activation& limits) {
        const auto began=Steady::now();
        const double began_utc=utc_now();
        std::optional<double> verified_watts;
        std::optional<unsigned> verified_usb_mod;
        {
            std::lock_guard lock(mutex);
            verified_watts=applied.tx_power_watts;
            verified_usb_mod=usb_mod;
        }
        const auto current=[&](std::optional<Steady::time_point> key_began={}) {
            std::lock_guard lock(mutex);
            const double utc=utc_now();
            const double elapsed=std::chrono::duration<double>(Steady::now()-began).count();
            return !stop.stop_requested()&&ticket==key_ticket&&window==this_window&&
                requested&&automatic&&transmitting&&key_actions&&key_requested&&!manual_key&&
                !finish_requested&&!closing&&!tx_fault&&!radio_failed&&!detector_failed&&
                valid_so50_activation(mode,desired)&&
                desired.tx_power_watts==verified_watts&&applied.tx_power_watts==verified_watts&&
                utc>=limits.earliest_utc&&utc<limits.latest_ready_utc&&
                std::abs(utc-began_utc-elapsed)<.5&&
                (!key_began||(so50_key_fits(*key_began,utc,limits.latest_ready_utc-
                    (so50_after_setup_budget_seconds-key_budget_seconds))&&
                    (!current_pass||current_pass())));
        };
        RigPlan wake_plan;
        {
            std::lock_guard lock(mutex);
            wake_plan=tuning_plan();
            state="SO-50 · checking 74.4 Hz timer activation";
        }
        if(!current())return "SO-50 activation cancelled or outside its scheduled window";
        // The output device is already owned and has supplied no Matrix
        // samples. The radio's encoder provides the activation carrier.
        wake_plan.profile=RigProfile::tunnel_fm_data;
        wake_plan.wide_rx=false;
        wake_plan.tone_tenths_hz=so50_wake_tone_tenths_hz;
        if(auto error=rig.tune(wake_plan,true,false);!error.empty())return "SO-50 wake setup · "+error;
        if(rig.usb_mod_level()!=verified_usb_mod)return "SO-50 USB MOD changed during wake setup";
        if(!current())return "SO-50 activation cancelled before PTT";
        // Bound the remaining serial exchanges before emitting the carrier.
        // Key readback, dwell, RX, FM split restore and DATA keying each keep
        // the Rig deadlines. An activation that cannot leave room is unused.
        const auto wake_key_began=Steady::now();
        auto error=rig.key_transmit([&] {return current(wake_key_began);});
        if(!error.empty())return "SO-50 wake PTT · "+error;
        const auto wake_start=Steady::now();
        {
            std::lock_guard lock(mutex);
            state="SO-50 · 74.4 Hz timer carrier · 2 s";
        }
        while(current()&&Steady::now()-wake_start<std::chrono::duration<double>(so50_activation_seconds)) {
            std::unique_lock lock(mutex);
            wake.wait_for(lock,std::chrono::milliseconds(10));
        }
        const bool elapsed=current()&&Steady::now()-wake_start>=std::chrono::duration<double>(so50_activation_seconds);
        bool carrier=false;
        if(elapsed)error=rig.transmit_state(carrier);
        // Cancellation also uses a verified return to RX.
        const auto rx_error=rig.finish_transmit();
        if(!rx_error.empty())return "SO-50 wake RX verification · "+rx_error;
        if(!elapsed||!current())
            return "SO-50 activation cancelled; radio returned to RX";
        if(!error.empty())return "SO-50 wake carrier verification · "+error;
        if(!carrier)return "SO-50 wake carrier ended before activation completed";
        // Do not start the 3 s keyed playback lease while waiting for
        // a 12.288 s opening. Reserve the split restoration and keying
        // deadlines first. Take the most recent Doppler dials near DATA.
        const auto wait_in_rx=[&](double until) {
            while(current()&&utc_now()<until) {
                std::unique_lock lock(mutex);
                wake.wait_for(lock,std::chrono::milliseconds(10));
            }
        };
        double key_at=0.;
        if(const double period=limits.opening_period_seconds;period>0.) {
            const double latest_key=limits.latest_ready_utc-key_budget_seconds-.2;
            const double ready_by=utc_now()+fm_setup_budget_seconds;
            key_at=latest_key-period*std::max(0.,std::floor((latest_key-ready_by)/period));
            {
                std::lock_guard lock(mutex);
                state="SO-50 · timer active · waiting in RX for DATA";
            }
            wait_in_rx(key_at-fm_setup_budget_seconds);
        }
        RigPlan data_plan;
        {
            std::lock_guard lock(mutex);
            data_plan=tuning_plan();
            state="SO-50 · timer carrier complete · verifying 67 Hz DATA";
        }
        if(!current())return "SO-50 DATA cancelled before split restoration";
        if(auto error=rig.tune(data_plan,true,false);!error.empty())return "SO-50 DATA restore · "+error;
        if(rig.usb_mod_level()!=verified_usb_mod)return "SO-50 USB MOD changed during DATA restore";
        if(key_at>0.)wait_in_rx(key_at);
        if(!current())return "SO-50 DATA cancelled after timer activation";
        return {};
    }
    void radio_session() {
            std::unique_ptr<Rig> rig;
            bool acknowledged=false;
            std::string open_device;
            auto next_check=Steady::time_point::max();
            auto next_ptt=Steady::time_point::max();
            bool watch_ptt=false;
            std::unique_lock lock(mutex);
            for(;;) {
                const auto now=Steady::now();
                if(keyed&&now>=lease) {
                    tx_fault=true;transmitting=false;
                    state="Satellite playback stalled · returning radio to RX";
                    tx_error=state;
                }
                const bool abandoned=closing||!requested||!automatic||device!=open_device||detector_failed||tx_fault;
                // Cleanup precedes tuning, restoration or another key request.
                // No caller other than this worker sends CI-V keying bytes.
                if(key_actions&&(abandoned||finish_requested||!transmitting)) {
                    const bool manual=manual_key;
                    const auto cause=state;
                    if(manual)state="Release manual PTT now · waiting for radio RX";
                    radio_busy=true;
                    lock.unlock();
                    const auto error=rig?rig->finish_transmit(manual):std::string("Radio connection lost before RX verification");
                    lock.lock();radio_busy=false;
                    keyed=key_requested=key_actions=false;
                    ft_after=utc_now();
                    key_done=key_ticket;
                    if(!error.empty()) {
                        tx_fault=true;ready=false;
                        state="Satellite TX stopped · "+error;
                        tx_error=state;
                    } else if(tx_fault||!tx_error.empty())state=cause;
                    else state="IC-7100 RX confirmed · satellite playback stopped";
                    wake.notify_all();
                }
                if(finish_requested&&!key_actions) {
                    finish_requested=false;finish_done=finish_ticket;
                    wake.notify_all();
                }
                if(rig&&(abandoned||tx_fault)) {
                    const bool restore=!tx_fault&&(requested||restore_on_stop);
                    clear_meters();
                    lock.unlock();
                    const auto error=rig->release(restore);
                    rig.reset();
                    lock.lock();radio_owned=false;watch_ptt=external_ptt=false;
                    release_result=!error.empty()||!acknowledged||(restore&&snapshot_lost) ? RadioRelease::unknown :
                        restore ? RadioRelease::restored : RadioRelease::released;
                    acknowledged=false;
                    if(!error.empty()) {
                        state="Satellite control released · "+error;
                        if(transmitting||(!auto_reconnect&&(key_ticket||tx_fault)))tx_error=state;
                    }
                    wake.notify_all();
                }
                if(closing)break;
                if(tx_fault&&auto_reconnect&&requested&&automatic&&!detector_failed) {
                    retry_receive(lock);
                    continue;
                }
                if(!requested||!automatic||detector_failed||tx_fault) {
                    wake.wait(lock,[&]{return closing||finish_requested||
                        (requested&&automatic&&!detector_failed&&(!tx_fault||auto_reconnect))||
                        (rig&&(!requested||!automatic||device!=open_device));});
                    continue;
                }
                if(rig&&device!=open_device)continue;
                // The old profile still owns the physical dials even after
                // tune() requests a new receive window. Never exchange VFOs,
                // change power or follow Doppler under the operator's PTT.
                // A missing reply also cannot establish a safe return to RX.
                if(watch_ptt&&!key_actions&&(now>=next_ptt||now>=next_check||!ready||
                    !same(desired,applied)||verify_request>verify_done)) {
                    radio_busy=true;
                    lock.unlock();
                    bool active=false;
                    const auto error=rig->transmit_state(active);
                    lock.lock();radio_busy=false;
                    next_ptt=Steady::now()+std::chrono::milliseconds(200);
                    wake.notify_all();
                    if(closing||!requested||!automatic||device!=open_device||detector_failed||tx_fault)continue;
                    if(!error.empty()||active) {
                        if(!error.empty()) {
                            if(ready){snapshot_lost|=auto_reconnect;boundary();}
                            state="Waiting for IC-7100 RX verification · "+error;
                            if(auto_reconnect)tx_fault=true;
                        } else {
                            if(!external_ptt){clear_audio();matrix.reset();}
                            external_ptt=true;
                            state="Microphone PTT active · holding dials";
                        }
                        // An attempted handoff to computer playback fails
                        // promptly. The caller must explicitly try again.
                        if(verify_request>verify_done) {
                            verify_done=verify_request;tx_error=state;
                            wake.notify_all();
                        }
                        wake.wait_until(lock,next_ptt,[&]{return closing||!requested||!automatic||
                            device!=open_device||detector_failed||tx_fault||finish_requested||verify_request>verify_done;});
                        continue;
                    }
                    if(external_ptt)ft_after=utc_now();
                    if(external_ptt&&ready)state="IC-7100 USB · CI-V acknowledged";
                    external_ptt=false;
                }
                const auto verification=verify_request;
                const bool arming=verification>verify_done;
                const auto plan=tuning_plan();
                const bool unchanged=rig&&ready&&same(plan,applied);
                if(!unchanged||arming||now>=next_check) {
                    if(radio_open_stop.stop_requested())radio_open_stop=std::stop_source{};
                    open_device=device;
                    const auto rate=dial_slope;
                    const auto this_window=window;
                    const auto logical_tx=transmitting;
                    radio_owned=true;radio_busy=true;release_result=RadioRelease::unknown;
                    if(!ready||physical_rx(plan)!=physical_rx(applied))
                        matrix.changing(utc_now(),physical_rx(plan));
                    lock.unlock();
                    if(!rig)rig=transport_factory?std::make_unique<Rig>(transport_factory()):std::make_unique<Rig>(open_device);
                    auto error=rig->tune(plan,arming,logical_tx,radio_open_stop.get_token());
                    acknowledged|=error.empty();
                    watch_ptt=error.empty()&&(plan.operator_ptt||plan.profile!=RigProfile::data||plan.receive_only);
                    if(watch_ptt)next_ptt=Steady::now()+std::chrono::milliseconds(200);
                    const bool lost_snapshot=rig->previous_state_lost();
                    lock.lock();radio_busy=false;
                    snapshot_lost|=lost_snapshot;
                    if(arming) {
                        verify_done=verification;
                        if(!error.empty())tx_error=error;
                        else if(!rig->usb_mod_level().value_or(0))tx_error="IC-7100 USB MOD level is muted";
                        else if((fsk_data_profile(plan.profile)||console_data(plan.profile))&&requested&&automatic&&
                           !detector_failed&&!radio_failed&&!closing&&window==this_window) {
                            matrix.reset();
                            transmitting=true;
                        }
                    }
                    wake.notify_all();
                    if(!requested||!automatic||closing||window!=this_window)continue;
                    if(error.empty()) {
                        usb_mod=rig->usb_mod_level();
                        rf_power=rig->rf_power_level();
                        next_check=Steady::now()+std::chrono::seconds(5);
                        if(!ready||!same(plan,applied))accept(plan,true,rate,true);
                    } else {
                        if(ready){snapshot_lost|=auto_reconnect;clear_audio();dials.clear();}
                        matrix.reset();physical_ack_utc=0;
                        clear_meters();
                        ready=false;
                        state="Radio control failed: "+error;
                        if(transmitting||key_actions) {
                            tx_fault=true;transmitting=false;key_done=key_ticket;
                            tx_error=state;
                            wake.notify_all();continue;
                        }
                        if(auto_reconnect){tx_fault=true;continue;}
                        const auto before=window;
                        wake.wait_for(lock,std::chrono::seconds(2),[&]{
                            return closing||finish_requested||!requested||!automatic||window!=before;
                        });
                        continue;
                    }
                }
                if(key_requested&&Steady::now()>=next_key_check) {
                    const auto ticket=key_ticket;
                    const auto this_window=window;
                    const bool already_keyed=keyed;
                    const bool manual=manual_key;
                    const bool initial_manual=manual&&!manual_checked;
                    const auto key_plan=tuning_plan();
                    const auto key_stop_token=key_stop;
                    const auto wake_limits=activation;
                    radio_busy=true;
                    lock.unlock();
                    bool physical=false;
                    std::string error;
                    if(initial_manual) {
                        // Own cancellation before a transport can throw during
                        // fresh setup. The wait prompt appears only after RX
                        // and the whole preflight have been checked.
                        error=rig->transmit_state(physical,true);
                        if(error.empty()&&physical)error="Release manual PTT before preparing satellite playback";
                        if(error.empty())error=rig->tune(key_plan,true,false);
                        if(error.empty())error=rig->transmit_state(physical,true);
                        if(error.empty()&&physical)error="Release manual PTT before preparing satellite playback";
                    } else if(manual&&virtual_radio::active()) {
                        error=rig->key_virtual_operator([this,ticket,this_window,key_stop_token] {
                            std::lock_guard authorize(mutex);
                            return !key_stop_token.stop_requested()&&ticket==key_ticket&&window==this_window&&
                                requested&&automatic&&transmitting&&key_actions&&key_requested&&manual_key&&
                                !finish_requested&&!closing&&!tx_fault&&!radio_failed&&!detector_failed;
                        });
                        physical=error.empty();
                    } else if(!already_keyed&&!manual) {
                        if(wake_limits)error=activate_so50(*rig,ticket,this_window,key_stop_token,*wake_limits);
                        const auto key_began=Steady::now();
                        if(wake_limits&&error.empty()&&utc_now()+key_budget_seconds>=wake_limits->latest_ready_utc)
                            error="SO-50 DATA keying no longer fits the scheduled window";
                        if(error.empty())error=rig->key_transmit([this,ticket,this_window,key_stop_token,wake_limits,key_began] {
                            std::lock_guard authorize(mutex);
                            const double utc=utc_now();
                            const bool access=!wake_limits||(utc>=wake_limits->earliest_utc&&
                                so50_key_fits(key_began,utc,wake_limits->latest_ready_utc)&&
                                valid_so50_activation(mode,desired)&&desired.tx_power_watts==applied.tx_power_watts);
                            return access&&!key_stop_token.stop_requested()&&(!current_pass||current_pass())&&ticket==key_ticket&&window==this_window&&
                                requested&&automatic&&transmitting&&key_actions&&key_requested&&!manual_key&&
                                !finish_requested&&!closing&&!tx_fault&&!radio_failed&&!detector_failed;
                        });
                        physical=error.empty();
                    } else error=rig->transmit_state(physical,manual);
                    lock.lock();radio_busy=false;
                    if(wake_limits&&!error.empty()) {
                        ready=false;
                        matrix.reset();physical_ack_utc=0;
                    }
                    if(initial_manual)manual_checked=true;
                    if(physical&&error.empty())keyed=true;
                    if(closing||!requested||!transmitting||window!=this_window||ticket!=key_ticket) {
                        finish_requested=true;wake.notify_all();continue;
                    }
                    // The operator may spend up to 45 s waiting to key.
                    // Confirm the playback path after that wait and before
                    // releasing audio. Physical PTT remains operator-owned.
                    if(error.empty()&&manual&&physical&&!already_keyed&&
                       (key_stop_token.stop_requested()||(current_pass&&!current_pass())))
                        error="Satellite playback authorization changed while waiting for manual PTT";
                    if(error.empty()&&already_keyed&&!physical)error="Radio returned to RX during satellite playback";
                    if(error.empty()&&!physical&&Steady::now()>=manual_deadline)
                        error="No manual PTT detected before the playback wait expired";
                    if(!error.empty()) {
                        tx_fault=true;transmitting=false;ready=false;key_done=ticket;
                        state="Satellite TX stopped · "+error;tx_error=state;wake.notify_all();continue;
                    }
                    if(physical) {
                        if(!already_keyed) {
                            lease=Steady::now()+std::chrono::seconds(3);
                            next_meter_check=Steady::now()+std::chrono::milliseconds(500);
                        }
                        key_done=ticket;
                        state=manual?"Manual PTT verified · satellite playback":"CI-V PTT verified · satellite playback";
                        wake.notify_all();
                    } else state="Output ready · waiting for manual PTT (VOX off)";
                    next_key_check=Steady::now()+std::chrono::milliseconds(200);
                }
                // Sparse diagnostics share a 100 ms total budget and are
                // admitted only after keying, health and tuning work.
                if(keyed&&!finish_requested&&!tx_fault&&transmitting&&same(desired,applied)&&
                   Steady::now()>=next_meter_check&&lease-Steady::now()>std::chrono::milliseconds(200)) {
                    const auto session=meter_session;
                    const bool extended=extended_meters;
                    const auto sample_log=transmit_meter_log;
                    const auto sample_dial=applied.tx_dial_hz;
                    const auto sample_power=applied.tx_power_watts;
                    const auto sample_rf_power=rf_power;
                    const auto sample_usb_mod=usb_mod;
                    radio_busy=true;lock.unlock();
                    const auto meters=rig->transmit_meters(std::chrono::milliseconds(100),extended);
                    const double sample_utc=sample_log?utc_now():0.;
                    lock.lock();radio_busy=false;
                    // Preserve the established meter snapshot behavior for
                    // every keyed send, including Console. A late response
                    // may enter the optional timeline only while the same
                    // satellite send and acknowledged plan remain current.
                    if(session==meter_session) {
                        if(meters.forward) {
                            peaks.forward=std::max(peaks.forward.value_or(0),*meters.forward);
                            ++po_samples;
                        }
                        if(meters.alc) {
                            peaks.alc=std::max(peaks.alc.value_or(0),*meters.alc);
                            ++alc_samples;
                        }
                        if(meters.swr) {
                            peaks.swr=std::max(peaks.swr.value_or(0),*meters.swr);
                            ++swr_samples;
                        }
                        if(meters.vd) {
                            peaks.vd=std::min(peaks.vd.value_or(255),*meters.vd);
                            ++vd_samples;
                        }
                        // A device change invalidates meter_session. A newer
                        // requested Doppler step cannot reach the radio until
                        // this serial owner finishes the outstanding poll.
                        if(sample_log&&sample_log==transmit_meter_log&&keyed&&transmitting&&
                           applied.tx_dial_hz==sample_dial&&applied.tx_power_watts==sample_power)
                            sample_log->append({sample_utc,sample_dial,sample_power,
                                sample_rf_power,sample_usb_mod,meters});
                    }
                    next_meter_check=Steady::now()+std::chrono::seconds(1);
                    wake.notify_all();
                    // A stop that arrived during the bounded read wins over
                    // all subsequent work on this iteration.
                    if(finish_requested||closing||!transmitting)continue;
                }
                auto deadline=next_check;
                if(watch_ptt&&!key_actions)deadline=std::min(deadline,next_ptt);
                if(key_requested)deadline=std::min(deadline,next_key_check);
                if(keyed)deadline=std::min(deadline,lease);
                if(keyed&&next_meter_check>Steady::now())deadline=std::min(deadline,next_meter_check);
                const auto current_window=window;
                const auto current_key=key_ticket;
                wake.wait_until(lock,deadline,[&]{return closing||finish_requested||!requested||!automatic||
                    detector_failed||tx_fault||device!=open_device||!ready||verify_request>verify_done||
                    window!=current_window||key_ticket!=current_key||!same(tuning_plan(),applied);});
            }
    }
    // Under mutex, with the capture generation verified. A historical decode
    // is associated with the virtual dial at its burst, just like a live one.
    void publish(std::span<const Detection> events,std::size_t current_mode,double audio_end,int lane=0) {
        for(const auto& event:events) {
            if(!std::isfinite(event.utc)||event.utc<listen_after||!std::isfinite(event.audio_hz))continue;
            auto mapped=detail::associate(dials,current_mode,event,audio_end,automatic);
            if(!mapped)continue;
            if(lane) {
                // Keep audio in its measured passband for filter and spur
                // checks. The virtual dial carries the signed RF displacement.
                mapped->dial_hz+=lane;
                const auto rf=mapped->dial_hz+mapped->detection.audio_hz;
                if(std::any_of(results.rbegin(),results.rend(),[&](const Reception& prior) {
                    return prior.mode_index==current_mode&&prior.detection.kind==event.kind&&
                        std::abs(prior.dial_hz-mapped->dial_hz)>1000.&&
                        std::abs(prior.detection.utc-event.utc)<.2&&
                        std::abs(prior.dial_hz+prior.detection.audio_hz-rf)<8.;
                }))continue;
            }
            if(results.size()==max_results)results.erase(results.begin());
            results.push_back(std::move(*mapped));
        }
    }
    void dsp_loop() noexcept {
        try {
            Detector detector;
            struct Adjacent {
                int offset=0;
                std::unique_ptr<Detector> detector;
                std::vector<Detection> events;
            };
            std::array<Adjacent,audio::IfSlice::max_adjacent> channels;
            std::uint64_t previous_generation=std::numeric_limits<std::uint64_t>::max();
            std::uint64_t previous_epoch=0,applied_ft_request=0;
            std::uint32_t previous_rate=0;
            double next_utc=0;
            // Owned exclusively by the DSP worker. Capture never copies rows.
            std::vector<SpectrumRow> history;
            history.reserve(spectrum_history_rows);
            Block block;
            for(;;) {
                std::unique_lock lock(mutex);
                auto current=[&]{return ready&&generation==previous_generation&&!dropped.load(std::memory_order_acquire);};
                wake.wait(lock,[&]{return closing||count||applied_ft_request!=ft_request||
                    (current()&&detector.ft_pending());});
                if(closing)break;
                if(applied_ft_request!=ft_request) {
                    applied_ft_request=ft_request;
                    lock.unlock();
                    detector.set_ft_intensive((applied_ft_request&1)!=0);
                    continue;
                }
                // Never drain the whole retained window ahead of fresh audio.
                // Poll the live queue and tuning generation between slices.
                if(!count) {
                    lock.unlock();
                    auto events=detector.replay_ft();
                    lock.lock();
                    if(!closing&&current()&&applied_ft_request==ft_request)publish(events,mode,next_utc);
                    continue;
                }
                block=queue[head];
                head=(head+1)%block_count;
                --count;
                const auto current_mode=mode;
                const auto current_slope=slope;
                const double carrier=beacon_hz, carrier_epoch=beacon_utc, carrier_rate=dial_slope;
                const auto current_probe=center_probe;
                const auto current_epoch=display_epoch;
                double first=block.end_utc-static_cast<double>(block.size)/block.rate;
                const bool retune=previous_generation!=block.generation&&
                    previous_epoch==current_epoch&&previous_rate==block.rate;
                const bool gap=previous_generation!=block.generation||previous_rate!=block.rate||
                    std::abs(first-next_utc)>0.25;
                // A clock discontinuity can occur without a generation change.
                std::shared_ptr<const SpectrumSnapshot> stale;
                if(gap&&!retune)
                    stale.swap(spectrum_snapshot);
                if(!gap)first=next_utc;
                // Copy only the dial changes that intersect this capture block.
                std::vector<Dial> pieces;
                auto start=std::find_if(dials.rbegin(),dials.rend(),[&](const Dial& d){return d.utc<=first;});
                if(start!=dials.rend()) {
                    pieces.push_back(*start);
                    for(auto it=start.base();it!=dials.end()&&it->utc<first+double(block.size)/block.rate;++it)
                        pieces.push_back(*it);
                }
                lock.unlock();
                stale.reset();
                if(dropped.load(std::memory_order_acquire))continue;
                if(gap) {
                    detector.reset();
                    for(auto& ch:channels)ch={};
                    if(!retune)history.clear();
                    else if(!history.empty()) {
                        SpectrumRow marker;
                        marker.fill(160);
                        if(history.back()!=marker)history.push_back(marker);
                    }
                }
                next_utc=first+static_cast<double>(block.size)/block.rate;
                previous_generation=block.generation;
                previous_epoch=current_epoch;
                previous_rate=block.rate;
                // A block straddling a retune has no valid starting dial.
                // Drop its audio, retaining the last complete display.
                if(pieces.empty()) {
                    detector.reset();
                    for(auto& ch:channels)ch={};
                    continue;
                }
                for(std::size_t j=0;j<channels.size();++j) {
                    auto& ch=channels[j];
                    if(j>=block.adjacent) {if(ch.detector)ch={};continue;}
                    if(ch.offset!=block.offsets[j]) {
                        ch.offset=block.offsets[j];
                        ch.detector=std::make_unique<Detector>();
                    }
                    ch.events.clear();
                }
                std::vector<Detection> events;
                bool reset_spectrum=false;
                std::size_t offset=0;
                for(std::size_t i=0;i<pieces.size()&&offset<block.size;++i) {
                    const auto& d=pieces[i];
                    std::size_t end=block.size;
                    if(i+1<pieces.size())
                        end=std::min(block.size,static_cast<std::size_t>(std::max(0.,std::ceil((pieces[i+1].utc-first)*block.rate))));
                    if(end<=offset)continue;
                    const double at=first+double(offset)/block.rate;
                    const double shift=d.hz-virtual_at(d,at);
                    if(std::abs(shift)>1500.) {
                        detector.reset();history.clear();reset_spectrum=true;
                        for(auto& ch:channels)if(ch.detector)ch.detector->reset();
                        offset=end;continue;
                    }
                    const double expected_audio=carrier>0?
                        carrier+carrier_rate*(at-carrier_epoch)-virtual_at(d,at):0.;
                    auto found=detector.push({block.samples.data()+offset,end-offset},
                        static_cast<int>(block.rate),at,current_slope,shift,-d.virtual_rate,expected_audio,current_probe);
                    events.insert(events.end(),found.begin(),found.end());
                    for(std::size_t j=0;j<block.adjacent;++j) {
                        auto& ch=channels[j];
                        const auto* input=block.samples.data()+(j+1)*block.size+offset;
                        // Onboard CW searches use the power peaks in each
                        // channel. Keep transcription on the central dial.
                        auto hits=ch.detector->push({input,end-offset},static_cast<int>(block.rate),
                            at,current_slope,shift,-d.virtual_rate,carrier>0?1550.:0.,current_probe);
                        for(auto& hit:hits)if(hit.kind!=Detection::cw&&
                            (carrier>0||current_probe!=CenterProbe::off||hit.kind!=Detection::power))
                            ch.events.push_back(std::move(hit));
                    }
                    offset=end;
                }
                auto rows=detector.take_spectrum();
                std::shared_ptr<const SpectrumSnapshot> snapshot;
                if(!rows.empty()) {
                    const auto total=history.size()+rows.size();
                    if(total>spectrum_history_rows)
                        history.erase(history.begin(),history.begin()+static_cast<std::ptrdiff_t>(total-spectrum_history_rows));
                    history.insert(history.end(),rows.begin(),rows.end());
                    snapshot=std::make_shared<SpectrumSnapshot>(SpectrumSnapshot{current_epoch,history});
                }
                lock.lock();
                if(!ready||block.generation!=generation||dropped.load(std::memory_order_acquire)) {
                    lock.unlock();continue;
                }
                if(snapshot)snapshot.swap(spectrum_snapshot);
                else if(reset_spectrum)stale.swap(spectrum_snapshot);
                publish(events,current_mode,next_utc);
                for(std::size_t j=0;j<block.adjacent;++j)
                    publish(channels[j].events,current_mode,next_utc,channels[j].offset);
                lock.unlock(); // Release the previous snapshot outside the capture lock.
            }
        } catch(const std::exception& e) {
            std::lock_guard lock(mutex);
            detector_failed=true;ready=false;clear_audio();state=std::string("Passive detector stopped: ")+e.what();
            if(transmitting||key_actions)tx_error=state;
            wake.notify_all();
        } catch(...) {
            std::lock_guard lock(mutex);
            detector_failed=true;ready=false;clear_audio();state="Passive detector stopped";
            if(transmitting||key_actions)tx_error=state;
            wake.notify_all();
        }
    }
};

Monitor::Monitor():impl_(std::make_unique<Impl>()) {}
Monitor::Monitor(std::function<std::unique_ptr<CivTransport>()> factory):impl_(std::make_unique<Impl>(std::move(factory))) {}
Monitor::~Monitor()=default;
void Monitor::set_ft_intensive(bool enabled) {
    auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    if(((s.ft_request&1)!=0)==enabled)return;
    ++s.ft_request;
    s.wake.notify_all();
}
void Monitor::set_auto_reconnect(bool enabled) {
    auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    if(s.auto_reconnect==enabled)return;
    s.auto_reconnect=enabled;
    s.wake.notify_all();
}
void Monitor::tune(std::size_t mode,RigPlan p,double slope,bool automatic,double dial_slope,const std::string& device,
                   double beacon_hz,double beacon_utc,std::optional<double> matrix_dial_hz,CenterProbe probe) {
    auto& s=*impl_;
    std::lock_guard control(s.control);
    std::lock_guard lock(s.mutex);
    if(s.detector_failed||(automatic&&s.radio_failed))return;
    if(!valid(p,automatic)||!std::isfinite(slope)||std::abs(slope)>1000.||
       !std::isfinite(dial_slope)||std::abs(dial_slope)>2000.||
       !std::isfinite(beacon_hz)||beacon_hz<0||beacon_hz>1e11||!std::isfinite(beacon_utc)||
       (probe!=CenterProbe::off&&probe!=CenterProbe::bpsk&&probe!=CenterProbe::fm)) {
        s.requested=false;s.boundary();s.clear_meters();s.state="Invalid satellite tuning plan";
        if(s.transmitting||s.key_actions){s.tx_error=s.state;s.tx_fault=true;}
        s.wake.notify_all();return;
    }
    if(!s.requested&&!s.radio_owned)s.release_result=RadioRelease::no_session;
    if(!s.requested||device!=s.device)s.snapshot_lost=false;
    if(!s.requested||device!=s.device||automatic!=s.automatic)s.clear_meters();
    const double now=utc_now();
    // Matrix IF follows the predicted RF trajectory with a stable dial
    // offset. Ordinary Doppler commands retain the receiver epoch, even
    // at rates faster than the generic AF observation window.
    const bool tracked_if=automatic&&s.automatic&&s.requested&&s.ready&&s.radio_owned&&
        !s.transmitting&&!s.external_ptt&&!s.key_actions&&!s.tx_fault&&
        valid_matrix_if(p)&&valid_matrix_if(s.desired)&&valid_matrix_if(s.applied)&&
        matrix_dial_hz&&s.matrix.continuous_tracking(beacon_utc,*matrix_dial_hz,
            dial_slope,now,p.if_band,physical_rx(p));
    const bool new_window=device!=s.device||!s.requested||mode!=s.mode||automatic!=s.automatic||
        std::abs(slope-s.slope)>0.01||(!tracked_if&&!same_window(p,s.desired))||((beacon_hz>0)!=(s.beacon_hz>0))||
        probe!=s.center_probe;
    if((s.transmitting||s.key_actions)&&
        (console_profile(p.profile)||console_profile(s.desired.profile) ? new_window :
            (!fsk_data_profile(p.profile)||p.receive_only||(p.operator_ptt&&!virtual_radio::active())||
             p.track_tx_power!=s.desired.track_tx_power||
             (p.track_tx_power&&(mode!=s.mode||device!=s.device||automatic!=s.automatic))||
             (p.profile==RigProfile::matrix_fm_data&&!valid_matrix_fm_data(p))||
             p.wide_rx!=s.desired.wide_rx||bool(p.legacy_if_hz)!=bool(s.desired.legacy_if_hz)))) {
        s.transmitting=false;
        s.tx_error="Playback stopped for a radio profile or dial change";
    }
    if(new_window&&!s.requested&&!s.key_actions)s.tx_fault=false;
    if(new_window)s.boundary(s.requested&&device==s.device&&automatic==s.automatic&&
        p.profile!=RigProfile::tunnel_if&&s.desired.profile!=RigProfile::tunnel_if);
    const bool changed=new_window||!same(p,s.desired);
    s.restore_on_stop=true;
    s.device=device;s.requested=true;s.mode=mode;s.automatic=automatic;s.desired=p;s.slope=slope;s.dial_slope=dial_slope;
    s.beacon_hz=beacon_hz;s.beacon_utc=beacon_utc;s.center_probe=probe;
    // The virtual USB dial is a continuous model. Retain its epoch even
    // when no physical CI-V step is necessary.
    if(p.legacy_if_hz)matrix_dial_hz=p.rx_dial_hz;
    if(matrix_dial_hz&&automatic&&matrix_receive_profile(p)&&!s.transmitting&&
       !s.external_ptt&&!s.key_actions&&!s.tx_fault&&!s.detector_failed&&!s.radio_failed) {
        const auto target_dial=valid_matrix_if(p)&&IfAcquisition::covers(p.if_band,*matrix_dial_hz-physical_rx(p))?
            std::optional{physical_rx(p)}:std::nullopt;
        s.matrix.model(beacon_utc,*matrix_dial_hz,dial_slope,now,p.if_band,target_dial);
        if(s.ready&&s.radio_owned&&!s.radio_busy&&!s.matrix.has_dial()&&
           s.physical_ack_utc>0&&physical_rx(p)==physical_rx(s.applied))
            s.matrix.acknowledged(s.physical_ack_utc,physical_rx(s.applied));
    } else s.matrix.reset();
    if(changed)++s.request;
    if(!automatic&&(!s.ready||!same(p,s.applied)||s.dials.empty()||s.dials.back().virtual_rate!=dial_slope))
        s.accept(p,false,dial_slope);
    // Matrix IF already receives the dated trajectory above. The AF
    // detector must not reinterpret its physical VFO updates.
    else if(automatic&&s.ready&&!s.external_ptt&&same(p,s.applied)&&!valid_matrix_if(p)&&
            !s.dials.empty()&&s.dials.back().virtual_rate!=dial_slope)
        s.accept(p,true,dial_slope);
    else if(automatic&&!s.ready&&new_window)s.state="Waiting for IC-7100 CI-V";
    s.wake.notify_all();
}
bool Monitor::tuned(std::size_t mode) const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    return s.requested&&s.automatic&&s.ready&&!s.closing&&!s.tx_fault&&!s.radio_failed&&
        !s.detector_failed&&s.mode==mode&&same_window(s.desired,s.applied);
}
bool Monitor::tuned_exactly(std::size_t mode,const RigPlan& plan) const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    return s.requested&&s.automatic&&s.ready&&s.radio_owned&&!s.closing&&!s.tx_fault&&!s.radio_failed&&
        !s.detector_failed&&!s.external_ptt&&!s.transmitting&&s.mode==mode&&
        same(plan,s.desired)&&same(plan,s.applied);
}
std::uint64_t Monitor::connection_epoch() const noexcept {
    return impl_->connection_epoch.load();
}
audio::ReceiveTuning Monitor::matrix_tuning(std::weak_ptr<Monitor> radio) {
    return tracked_tuning(std::move(radio),false);
}
audio::ReceiveTuning Monitor::legacy_if_tuning(std::weak_ptr<Monitor> radio,bool passive) {
    return tracked_tuning(std::move(radio),true,passive);
}
audio::ReceiveTuning Monitor::tracked_tuning(std::weak_ptr<Monitor> radio,bool legacy,bool passive) {
    const auto initial=radio.lock();
    const auto epoch=initial?initial->connection_epoch():0;
    return [radio=std::move(radio),legacy,passive,epoch](double utc)->std::optional<audio::TuningSegment> {
        const auto owner=radio.lock();
        if(!owner)return {};
        auto& s=*owner->impl_;
        std::lock_guard lock(s.mutex);
        const double now=utc_now();
        // A delayed capture may use retained history, but future samples,
        // unowned radios, microphone PTT and unverified windows are invalid.
        if(!s.matrix.clock(now)||!std::isfinite(utc)||utc<now-180.||utc>now+.25||
           !s.requested||!s.automatic||!s.ready||!s.radio_owned||s.closing||
           s.tx_fault||s.radio_failed||s.detector_failed||s.transmitting||
           s.external_ptt||s.key_actions||s.verify_request!=s.verify_done||
           legacy!=bool(s.applied.legacy_if_hz)||
           (legacy&&s.connection_epoch.load()!=epoch)||
           utc<std::max(s.listen_after,s.ft_after))return {};
        if(legacy&&console_data(s.applied.profile)) {
            // A fixed dial does not expire with a satellite trajectory or
            // depend on UI polling. Its acknowledged window ends on a
            // retune, reconnect, handoff or PTT, even at the same RF.
            if(passive||!same(s.desired,s.applied)||s.physical_ack_utc<=0)return {};
            return audio::TuningSegment{s.applied.rx_dial_hz-physical_rx(s.applied),
                0.,utc+1.,s.generation,0,true,s.applied.if_band,s.applied.profile==RigProfile::console_lsb};
        }
        if(!matrix_receive_profile(s.applied))return {};
        double physical=0;
        auto segment=s.matrix.segment(utc,&physical);
        if(segment&&passive) {
            // Reconstruct exactly the AF the detector expects, including
            // its held dial until the next acknowledgement. Applying the
            // prediction slope here as well would double-count Doppler.
            const auto next=std::upper_bound(s.dials.begin(),s.dials.end(),utc,
                [](double t,const Dial& d){return t<d.utc;});
            if(next==s.dials.begin())return {};
            segment->offset_hz=std::prev(next)->hz-physical;
            segment->rate_hz_s=0;
            if(next!=s.dials.end())segment->until_utc=std::min(segment->until_utc,next->utc);
        }
        if(segment)segment->satellite_if=legacy||s.applied.profile==RigProfile::tunnel_if;
        return segment;
    };
}
Monitor::FtCorrector Monitor::ft_corrector(std::weak_ptr<Monitor> radio,std::size_t mode) {
    const auto initial=radio.lock();
    const auto epoch=initial?initial->connection_epoch():0;
    return [radio=std::move(radio),mode,epoch,mixer=FtMixer{}]
        (std::span<const float> input,double first_utc,std::span<float> output) mutable {
        const auto owner=radio.lock();
        const double end=first_utc+input.size()/FtMixer::rate;
        const double now=utc_now();
        if(!owner||input.empty()||input.size()!=output.size()||input.size()>block_samples||
           !std::isfinite(first_utc)||first_utc<now-180.||end>now+.25||
           (mixer.next_utc&&std::abs(first_utc-mixer.next_utc)>.001))return mixer.reset();
        const double first=first_utc-detail::hilbert_delay/FtMixer::rate;
        const double last=first+input.size()/FtMixer::rate;
        const auto& s=*owner->impl_;
        const auto usable=[&] {
            return s.connection_epoch.load()==epoch&&s.mode==mode&&s.requested&&s.automatic&&
                s.ready&&s.radio_owned&&!s.closing&&!s.tx_fault&&!s.radio_failed&&!s.detector_failed&&
                !s.transmitting&&!s.external_ptt&&!s.key_actions&&s.verify_request==s.verify_done&&
                !s.applied.legacy_if_hz&&(s.applied.profile==RigProfile::data||s.applied.profile==RigProfile::ssb_voice)&&
                first>=std::max(s.listen_after,s.ft_after)&&!s.dials.empty();
        };
        // A bounded copy for this block only. Do not run the FIR, mixer or
        // decoder while the serial worker or capture callback needs the lock.
        std::array<Dial,64> pieces;
        std::size_t count=0;
        const auto collect=[&] {
            std::lock_guard lock(s.mutex);
            if(!usable())return false;
            auto at=std::upper_bound(s.dials.begin(),s.dials.end(),first,
                [](double utc,const Dial& dial){return utc<dial.utc;});
            if(at==s.dials.begin())return false;
            for(--at;at!=s.dials.end()&&at->utc<last;++at) {
                if(count==pieces.size())return false;
                pieces[count++]=*at;
            }
            return count!=0;
        };
        if(!collect())return mixer.reset();
        if(!mixer.shift(input,first,output,{pieces.data(),count}))return false;
        bool valid;
        {
            std::lock_guard lock(s.mutex);
            valid=usable()&&s.dials.front().utc<=first;
            if(valid) {
                const auto after=std::lower_bound(s.dials.begin(),s.dials.end(),last,
                    [](const Dial& dial,double utc){return dial.utc<utc;});
                valid=after!=s.dials.begin()&&std::prev(after)->utc==pieces[count-1].utc;
            }
        }
        if(!valid)return mixer.reset();
        mixer.next_utc=end;
        return true;
    };
}
bool Monitor::physical_ptt() const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    return s.external_ptt&&s.radio_owned&&!s.radio_failed&&!s.closing;
}
RadioRelease Monitor::stop(bool restore_radio) {
    auto& s=*impl_;
    std::lock_guard control(s.control);
    std::unique_lock lock(s.mutex);
    s.restore_on_stop=restore_radio;
    s.requested=false;s.transmitting=false;++s.request;s.boundary();s.clear_meters();
    s.state="Satellite listening is off";
    s.wake.notify_all();
    // The GUI can give control back to another page as soon as we return.
    // The serial worker owns all in-flight exchanges and the bounded restore.
    s.wake.wait(lock,[&]{return !s.radio_owned||s.radio_failed||s.closing;});
    return s.release_result;
}
bool Monitor::begin_transmit(std::size_t mode,double watts,bool extended_meters,
                             std::shared_ptr<TransmitMeterLog> meter_log) {
    return verify_transmit(mode,watts,extended_meters,std::move(meter_log));
}
bool Monitor::begin_console_transmit(std::size_t mode) {
    return verify_transmit(mode,{},false,{});
}
bool Monitor::verify_transmit(std::size_t mode,std::optional<double> watts,bool extended_meters,
                              std::shared_ptr<TransmitMeterLog> meter_log) {
    auto& s=*impl_;
    std::lock_guard control(s.control);
    std::unique_lock lock(s.mutex);
    if(s.transmitting)return false;
    s.tx_error.clear();
    const auto eligible=[watts](const RigPlan& p) {
        if(p.receive_only||(p.operator_ptt&&!virtual_radio::active()))return false;
        if(!watts)return console_data(p.profile)&&!p.tx_power_watts&&
            std::round(p.rx_dial_hz)==std::round(p.tx_dial_hz)&&
            p.tx_lsb==(p.profile==RigProfile::console_lsb);
        return fsk_data_profile(p.profile)&&
            (p.profile!=RigProfile::matrix_fm_data||valid_matrix_fm_data(p))&&
            std::isfinite(*watts)&&*watts>0&&
            p.tx_power_watts&&*p.tx_power_watts>0&&*p.tx_power_watts<=*watts;
    };
    if(!s.requested||!s.automatic||s.external_ptt||s.key_actions||!eligible(s.desired)||
       s.radio_failed||s.detector_failed||s.tx_fault||s.closing||s.mode!=mode)return false;
    if(!watts&&(!s.ready||!same(s.desired,s.applied)||!s.usb_mod.value_or(0))) {
        if(s.ready&&!s.usb_mod.value_or(0))s.tx_error="IC-7100 USB MOD level is muted";
        return false;
    }
    const auto ticket=++s.verify_request;
    s.wake.notify_all();
    s.wake.wait(lock,[&]{return s.verify_done>=ticket||s.radio_failed||s.detector_failed||s.closing;});
    const bool verified=s.transmitting&&s.requested&&s.automatic&&s.ready&&
        !s.radio_failed&&!s.detector_failed&&!s.tx_fault&&!s.external_ptt&&s.mode==mode&&
        s.usb_mod.value_or(0)&&eligible(s.applied)&&same(s.desired,s.applied);
    if(!verified)s.transmitting=false;
    else {
        s.clear_meters(extended_meters);
        // Accept the caller's opt-in buffer only after the transmit plan has
        // passed every acknowledged hardware and power check.
        if(watts)s.transmit_meter_log=std::move(meter_log);
    }
    return verified;
}
bool Monitor::key_transmit(TransmitKeying keying,std::stop_token stop,std::function<bool()> current,
                           std::optional<So50Activation> activation) {
    auto& s=*impl_;
    const bool virtual_manual=virtual_radio::active()&&keying==TransmitKeying::manual;
    std::unique_lock lock(s.mutex);
    if(stop.stop_requested()||!s.transmitting||!s.ready||!s.requested||!s.automatic||
       s.external_ptt||s.desired.receive_only||s.applied.receive_only||
       ((!virtual_manual)&&(s.desired.operator_ptt||s.applied.operator_ptt))||
       !s.usb_mod.value_or(0)||s.desired.profile!=s.applied.profile||
       (s.applied.profile==RigProfile::matrix_fm_data&&
        (keying!=TransmitKeying::civ||!valid_matrix_fm_data(s.applied)))||
       (!fsk_data_profile(s.applied.profile)&&
        (!console_data(s.applied.profile)||keying!=TransmitKeying::civ||!same(s.desired,s.applied)))||
       s.key_actions||s.tx_fault||s.radio_failed||s.detector_failed||s.closing)return false;
    if(activation) {
        const double utc=utc_now();
        const auto& a=*activation;
        // The entire DATA reservation must fit the independently started
        // ten-minute timer. Never substitute an assumed prior activation.
        if(keying!=TransmitKeying::civ||!valid_so50_activation(s.mode,s.desired)||!valid_so50_activation(s.mode,s.applied)||
           !std::isfinite(a.earliest_utc)||!std::isfinite(a.latest_ready_utc)||!std::isfinite(a.latest_end_utc)||
           !(a.opening_period_seconds==0.||a.opening_period_seconds==12.288)||
           !(a.earliest_utc>=0&&a.latest_ready_utc>a.earliest_utc&&a.latest_end_utc>a.latest_ready_utc)||
           a.latest_end_utc-a.earliest_utc>so50_timer_seconds||utc<a.earliest_utc||
           utc+fm_setup_budget_seconds+so50_after_setup_budget_seconds>=a.latest_ready_utc||
           s.desired.tx_power_watts!=s.applied.tx_power_watts) {
            s.tx_error="SO-50 activation does not fit its authorized DATA window";
            return false;
        }
    }
    const auto ticket=++s.key_ticket;
    // Preserve the accepted log through PTT keying. Polls from this point on
    // belong to the one keyed send and use the new meter-session generation.
    s.clear_meters(s.extended_meters,false);
    s.key_stop=stop;s.current_pass=std::move(current);s.activation=activation;
    s.manual_key=keying==TransmitKeying::manual;
    s.manual_checked=false;
    s.key_requested=s.key_actions=true;s.keyed=false;
    s.next_key_check=Steady::now();s.manual_deadline=Steady::now()+std::chrono::seconds(45);
    s.state=virtual_manual?"Output ready · virtual operator PTT":
        s.manual_key?"Output ready · verifying manual PTT setup (remain in RX)":"Output ready · verifying CI-V PTT";
    s.wake.notify_all();
    // The UI stop/tune methods can acquire control while this callback waits.
    // All actual serial traffic remains with radio_loop.
    std::stop_callback cancel(stop,[&]{s.wake.notify_all();});
    s.wake.wait(lock,[&]{return stop.stop_requested()||s.key_done>=ticket||!s.transmitting||
        !s.requested||s.tx_fault||s.radio_failed||s.detector_failed||s.closing;});
    if(stop.stop_requested()) {
        s.transmitting=false;s.finish_requested=true;++s.finish_ticket;
        s.wake.notify_all();return false;
    }
    return s.key_done>=ticket&&s.keyed&&s.transmitting&&s.ready&&s.requested&&
        !s.tx_fault&&!s.radio_failed&&!s.detector_failed&&!s.closing;
}
bool Monitor::transmit_heartbeat() {
    auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    const auto now=Steady::now();
    if(!s.keyed||!s.transmitting||!s.ready||!s.requested||s.tx_fault||
       s.radio_failed||s.detector_failed||s.closing||now>=s.lease)return false;
    s.lease=now+std::chrono::seconds(3);
    s.wake.notify_all();
    return true;
}
bool Monitor::transmit_ready() const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    return s.transmitting&&s.ready&&s.requested&&!s.tx_fault&&!s.radio_failed&&!s.detector_failed&&!s.closing&&
        (fsk_data_profile(s.applied.profile)||console_data(s.applied.profile))&&
        (s.applied.profile!=RigProfile::matrix_fm_data||valid_matrix_fm_data(s.applied))&&
        (!s.key_actions||(!s.keyed&&Steady::now()<s.manual_deadline)||
         (s.keyed&&Steady::now()<s.lease));
}
std::string Monitor::transmit_error() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->tx_error;
}
TransmitMeters Monitor::meter_peaks() const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    return s.peaks;
}
std::string Monitor::meter_status() const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    const auto& peaks=s.peaks;
    std::string result;
    const auto add=[&](const char* label,std::optional<unsigned> value,std::uint64_t count) {
        if(!value)return;
        result+=" · ";
        result+=label+std::to_string(*value)+"/255 (n="+std::to_string(count)+")";
    };
    if(peaks.forward||peaks.alc) {
        result="Raw peaks";
        add("PO ",peaks.forward,s.po_samples);
        add("ALC ",peaks.alc,s.alc_samples);
    }
    if(peaks.swr||peaks.vd) {
        if(!result.empty())result+='\n';
        result+="Raw";
        add("SWR max ",peaks.swr,s.swr_samples);
        add("Vd min ",peaks.vd,s.vd_samples);
    }
    if(!result.empty())result+=" · uncalibrated";
    if(peaks.forward==0)
        result+="\nNo PO indicated yet · check TX audio, USB MOD and the radio";
    return result;
}
void Monitor::transmitting(bool active) {
    auto& s=*impl_;
    std::lock_guard control(s.control);
    std::unique_lock lock(s.mutex);
    if(active&&(s.external_ptt||s.desired.receive_only||s.applied.receive_only||
       ((!virtual_radio::active())&&(s.desired.operator_ptt||s.applied.operator_ptt))||
       (s.automatic&&s.usb_mod==0)||!fsk_data_profile(s.desired.profile)||
       !fsk_data_profile(s.applied.profile)||
       (s.desired.profile==RigProfile::matrix_fm_data&&
        (!valid_matrix_fm_data(s.desired)||!valid_matrix_fm_data(s.applied)))))return;
    if(active&&!s.transmitting) {
        s.matrix.reset();
        s.extended_meters=false;
    }
    s.transmitting=active;
    std::uint64_t finish=0;
    if(!active&&s.key_actions) {
        finish=++s.finish_ticket;s.finish_requested=true;
    }
    // Stop a pre-TX configuration exchange before allowing physical output.
    s.wake.notify_all();
    s.wake.wait(lock,[&]{return (!s.radio_busy&&(!finish||s.finish_done>=finish))||s.radio_failed||s.closing;});
    if(!active)s.transmit_meter_log.reset();
}
bool Monitor::power_ready(std::size_t mode,double watts) const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    return s.acknowledged_power(mode,watts)&&!s.radio_busy&&same(s.desired,s.applied);
}
bool Monitor::can_prepare_transmit(std::size_t mode,double watts) const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    // A pending drop may have a lower ceiling than the last acknowledged
    // level. Only Auto can prepare that transition. begin_transmit still
    // has to verify the requested level before PTT is available.
    const bool tracking=s.applied.track_tx_power&&s.desired.track_tx_power;
    if(tracking&&(!std::isfinite(watts)||!s.desired.tx_power_watts||*s.desired.tx_power_watts>watts))return false;
    if(!s.acknowledged_power(mode,tracking?s.applied.tx_power_watts.value_or(0):watts)||s.closing||s.external_ptt||s.tx_fault||
       s.key_actions||s.transmitting)return false;
    if(!s.radio_busy&&same(s.desired,s.applied))return true;
    // A paired CI-V update can take longer than the 200 ms tracking tick.
    // Admit small dial movements and opted-in Auto steps on a recently
    // verified split, never a new RF group, mode or sideband. No PTT is authorized
    // here. verify_transmit holds control and verifies the exact latest
    // request after the in-flight transaction, before playback can key.
    const double age=utc_now()-s.physical_ack_utc;
    if(!(age>=0&&age<=1.)||
       std::abs(s.desired.rx_dial_hz-s.applied.rx_dial_hz)>100.||
       std::abs(s.desired.tx_dial_hz-s.applied.tx_dial_hz)>100.||
       ic7100_power_group(s.desired.tx_dial_hz)!=ic7100_power_group(s.applied.tx_dial_hz))return false;
    auto pending=s.desired;
    if(tracking)pending.tx_power_watts=s.applied.tx_power_watts;
    pending.rx_dial_hz=s.applied.rx_dial_hz;
    pending.tx_dial_hz=s.applied.tx_dial_hz;
    return same(pending,s.applied);
}
void Monitor::audio(std::span<const float> samples,std::uint32_t rate,
                    std::optional<double> capture_end_utc,std::span<const audio::IfSlice> adjacent) noexcept {
    auto& s=*impl_;
    std::unique_lock lock(s.mutex,std::try_to_lock);
    if(!lock.owns_lock()) {
        // 48 kHz USB capture can deliver a 160-sample block followed
        // immediately by its 8-sample tail at 8 kHz. The DSP worker
        // may still be taking the first block. A single try_lock miss
        // would discard the entire FT window, even for a short overlap.
        // Never wait for a slow consumer or for serial I/O.
        const auto until=Steady::now()+std::chrono::microseconds(200);
        do {
            std::this_thread::yield();
            if(lock.try_lock())break;
        } while(Steady::now()<until);
        if(!lock.owns_lock()) {s.dropped.store(true,std::memory_order_release);return;}
    }
    if(samples.empty()||rate<8000||rate>192000) {
        s.clear_audio();s.dropped.store(false,std::memory_order_release);return;
    }
    // The FT/beacon detector consumes demodulated audio only. Matrix
    // converts IF separately, using the timestamped tuning callback.
    if(!s.requested||!s.ready||s.closing||s.external_ptt||s.applied.profile==RigProfile::quiet||
       s.applied.profile==RigProfile::tunnel_if||(s.applied.legacy_if_hz&&rate!=8000))return;
    if(!adjacent.empty()&&(!s.applied.legacy_if_hz||adjacent.size()>audio::IfSlice::max_adjacent||
       std::any_of(adjacent.begin(),adjacent.end(),[&](const auto& lane) {
           return !lane.offset_hz||lane.offset_hz< -12000||lane.offset_hz>15000||
                  lane.pcm.size()!=samples.size();
       }))) {s.clear_audio();return;}
    // A continuous survey can switch between narrow center probes and
    // FT within one capture. The overlapping 3 kHz lanes already cover FT.
    std::array<audio::IfSlice,audio::IfSlice::max_adjacent> browser{};
    if(adjacent.size()>audio::IfSlice::max_browser&&s.beacon_hz<=0&&s.center_probe==CenterProbe::off) {
        const auto last=std::copy_if(adjacent.begin(),adjacent.end(),browser.begin(),
            [](const auto& lane){return lane.offset_hz%audio::IfSlice::browser_step==0;});
        adjacent=std::span(browser.begin(),last);
    }
    const auto capacity=block_samples/(1+adjacent.size());
    const auto blocks=1+(samples.size()-1)/capacity;
    if(s.dropped.exchange(false,std::memory_order_acq_rel)||blocks>block_count-s.count) {
        s.clear_audio();
        if(blocks>block_count)return;
    }
    const double now=utc_now();
    const double end=capture_end_utc.value_or(now);
    if(!std::isfinite(end)||end<now-180.||end>now+.25) {s.clear_audio();return;}
    for(std::size_t i=0;i<blocks;++i) {
        auto& block=s.queue[(s.head+s.count)%block_count];
        const auto offset=i*capacity;
        block.size=std::min(capacity,samples.size()-offset);
        std::copy_n(samples.data()+offset,block.size,block.samples.data());
        block.adjacent=adjacent.size();
        for(std::size_t j=0;j<adjacent.size();++j) {
            block.offsets[j]=adjacent[j].offset_hz;
            std::copy_n(adjacent[j].pcm.data()+offset,block.size,block.samples.data()+(j+1)*block.size);
        }
        block.rate=rate;block.generation=s.generation;
        block.end_utc=end-static_cast<double>(samples.size()-offset-block.size)/rate;
        ++s.count;
    }
    s.wake.notify_all();
}
std::vector<Reception> Monitor::take() {
    std::lock_guard lock(impl_->mutex);
    std::vector<Reception> result;
    result.swap(impl_->results);
    return result;
}
std::vector<SpectrumRow> Monitor::spectrum() const {
    std::shared_ptr<const SpectrumSnapshot> snapshot;
    {
        std::lock_guard lock(impl_->mutex);
        if(!impl_->dropped.load(std::memory_order_acquire)&&impl_->spectrum_snapshot&&
           impl_->spectrum_snapshot->display_epoch==impl_->display_epoch)
            snapshot=impl_->spectrum_snapshot;
    }
    return snapshot?snapshot->rows:std::vector<SpectrumRow>{};
}
std::optional<unsigned> Monitor::usb_mod_level() const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    if(!s.ready||!s.automatic||!s.requested||s.applied.receive_only||s.radio_failed||
       (!fsk_data_profile(s.applied.profile)&&!console_data(s.applied.profile))||
       (s.applied.profile==RigProfile::matrix_fm_data&&!valid_matrix_fm_data(s.applied)))return {};
    return s.usb_mod;
}
std::optional<unsigned> Monitor::rf_power_level() const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    if(!s.ready||!s.automatic||!s.requested||s.applied.receive_only||s.radio_failed||s.radio_busy||
       !same(s.desired,s.applied))return {};
    return s.rf_power;
}
std::string Monitor::status() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->state+(impl_->snapshot_lost?" · previous radio settings could not be restored, check dials and split":"");
}
#else
struct Monitor::Impl {};
Monitor::Monitor():impl_(std::make_unique<Impl>()) {}
Monitor::Monitor(std::function<std::unique_ptr<CivTransport>()>):Monitor() {}
Monitor::~Monitor()=default;
void Monitor::tune(std::size_t,RigPlan,double,bool,double,const std::string&,double,double,std::optional<double>,CenterProbe) {}
audio::ReceiveTuning Monitor::matrix_tuning(std::weak_ptr<Monitor>) {
    return [](double)->std::optional<audio::TuningSegment>{return {};};
}
audio::ReceiveTuning Monitor::legacy_if_tuning(std::weak_ptr<Monitor>,bool) {
    return [](double)->std::optional<audio::TuningSegment>{return {};};
}
void Monitor::set_auto_reconnect(bool) {}
void Monitor::set_ft_intensive(bool) {}
bool Monitor::tuned_exactly(std::size_t,const RigPlan&) const {return false;}
std::uint64_t Monitor::connection_epoch() const noexcept {return 0;}
Monitor::FtCorrector Monitor::ft_corrector(std::weak_ptr<Monitor>,std::size_t) {
    return [](std::span<const float>,double,std::span<float>){return false;};
}
bool Monitor::tuned(std::size_t) const {return false;}
bool Monitor::physical_ptt() const {return false;}
RadioRelease Monitor::stop(bool) {return RadioRelease::no_session;}
bool Monitor::begin_transmit(std::size_t,double,bool,std::shared_ptr<TransmitMeterLog>) {return false;}
bool Monitor::begin_console_transmit(std::size_t) {return false;}
bool Monitor::key_transmit(TransmitKeying,std::stop_token,std::function<bool()>,std::optional<So50Activation>) {return false;}
bool Monitor::transmit_heartbeat() {return false;}
bool Monitor::transmit_ready() const {return false;}
std::string Monitor::transmit_error() const {return {};}
TransmitMeters Monitor::meter_peaks() const {return {};}
std::string Monitor::meter_status() const {return {};}
void Monitor::transmitting(bool) {}
bool Monitor::power_ready(std::size_t,double) const {return false;}
bool Monitor::can_prepare_transmit(std::size_t,double) const {return false;}
std::optional<unsigned> Monitor::usb_mod_level() const {return {};}
std::optional<unsigned> Monitor::rf_power_level() const {return {};}
void Monitor::audio(std::span<const float>,std::uint32_t,std::optional<double>,
                    std::span<const audio::IfSlice>) noexcept {}
std::vector<Reception> Monitor::take() {return {};}
std::vector<SpectrumRow> Monitor::spectrum() const {return {};}
std::string Monitor::status() const {return "Live satellite listening is unavailable in this build";}
#endif
}
