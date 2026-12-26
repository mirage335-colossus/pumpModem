#pragma once

#include "../src/gui/satellite_clock.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

namespace datapump::test {

// Accelerate the same 5 s visibility ticks, evidence, review, daily receipt
// and OS handoff used by the GUI. The two inputs replaced here are decoder
// outputs and the clock-setting adapter. No clock-setting privileges needed.
// Retain both time axes. A receive offset has no authority over TX timing.
class BroadcastClockReplay {
    struct Sample { double host,receive; };
    std::vector<Sample> samples_;
    int jumps_=0;
    int steps_=0,first_=-1,first_signal_=-1,first_rx_=-1;
    double host_square_=0,receive_square_=0,worst_=0;
    static constexpr int cadence=5;
    static constexpr double epoch=1800000060.;
    struct Receipts {
        std::filesystem::path path=std::filesystem::temp_directory_path()/
            ("datapump-tunnel-clock-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        Receipts() {
            if(!std::filesystem::create_directory(path))throw std::runtime_error("Clock replay directory unavailable");
        }
        ~Receipts(){std::error_code ec;std::filesystem::remove_all(path,ec);}
    };
    const Sample& at(double elapsed) const {
        if(!std::isfinite(elapsed)||elapsed<0.)throw std::runtime_error("Invalid clock replay time");
        if(elapsed>=samples_.size()*cadence)throw std::runtime_error("Clock replay overrun");
        return samples_[static_cast<std::size_t>(elapsed/cadence)];
    }
public:
    explicit BroadcastClockReplay(int ppm,unsigned days=7,bool veto=false,int initial_ms=0) {
        using namespace std::chrono;
        using Evidence=gui::SatelliteClockEvidence;
        if(days<1||days>367||ppm< -50||ppm>50||initial_ms< -4320||initial_ms>4320)
            throw std::runtime_error("Invalid clock replay horizon, phase or rate");
        const int duration=int(days)*86400;
        samples_.reserve(duration/cadence);
        Receipts receipts;
        const gui::SatelliteClock::Time origin{};
        std::atomic<std::int64_t> target=0;
        gui::fast_ui::ClockControl adapter{{},[&](std::int64_t micros,auto,std::stop_token stop) {
            if(stop.stop_requested())throw std::runtime_error("Clock replay stopped");
            target.store(micros);
        }};
        gui::SatelliteClock clock;
        double offset=initial_ms*.001;
        int previous=-86400,announced=-1;
        std::mt19937 rng(1468972);
        for(int t=0;t<duration;t+=cadence) {
            if(t)offset+=ppm*1.e-6*cadence;
            const double true_time=epoch+t;
            const auto now=origin+seconds(t);
            // A recurring 12-minute satellite window every 96 min. A time
            // service gets a complete scan only between those windows. In
            // addition to missed visits, lose both services for 2 h daily.
            const bool idle=t%5760>=720;
            const int local=t%86400;
            const bool outage=local>=27000&&local<34200;
            if(idle&&!outage&&(t%1200==180||t%1200==540)&&rng()%8) {
                if(first_signal_<0)first_signal_=t;
                const bool lf=t%1200==540;
                // Paired deterministic triangular decoding jitter of ±40 ms
                // and occasional gross disagreement. Only signed numeric
                // phase and a decoded UTC reach the real admission filter.
                const int first=int(rng()%41);
                const int noise=first-int(rng()%41);
                const int ms=int(std::lround(-1000.*offset))+noise+((rng()%53)==0?650:0);
                clock.evidence.observe_broadcast(lf?Evidence::wwvb:Evidence::wwv_wwvh,
                    lf?60000:5000000,ms,true_time-60.,true_time+offset);
            }
            if(veto&&t==17*3600) {
                if(announced<0||!clock.can_clear())throw std::runtime_error("No proposal to reject");
                clock.reject(true_time+offset);
                if(clock.evidence.receive_ms(true_time+offset)||clock.can_clear())
                    throw std::runtime_error("Clock rejection retained the receive adjustment");
                announced=-1;
            }
            const auto tick=[&]{clock.tick(now,true_time+offset,true,idle,true,receipts.path,adapter);};
            tick();
            if(announced<0&&clock.status().find(" min · Clear received")!=std::string::npos)announced=t;
            if(clock.applying()) {
                const auto deadline=steady_clock::now()+seconds(3);
                while(!target.load()&&steady_clock::now()<deadline)std::this_thread::sleep_for(milliseconds(1));
                const auto micros=target.exchange(0);
                if(!micros)throw std::runtime_error("No clock handoff during replay");
                const auto step=std::llround((micros*.000001-true_time-offset)*1000.);
                if(!idle||announced<0||t-announced<10800||t-previous<86400||
                   std::abs(step)<1000||std::abs(step)>4320)
                    throw std::runtime_error("Clock handoff bypassed a guard");
                offset+=step*.001;
                while(clock.applying()&&steady_clock::now()<deadline) {
                    tick();
                    if(clock.applying())std::this_thread::sleep_for(milliseconds(1));
                }
                if(!clock.status().starts_with("Applied ")||clock.status().find("failed")!=std::string::npos)
                    throw std::runtime_error("Clock replay handoff incomplete");
                if(!steps_++)first_=t;
                previous=t;
                announced=-1;
            }
            const auto phase=clock.evidence.receive_ms(true_time+offset);
            if(phase&&first_rx_<0)first_rx_=t;
            const double corrected=offset+.001*phase.value_or(0);
            if(!samples_.empty()&&std::abs(corrected-samples_.back().receive)>.25)++jumps_;
            samples_.push_back({offset,corrected});
            host_square_+=offset*offset;
            receive_square_+=corrected*corrected;
            worst_=std::max(worst_,std::abs(corrected));
        }
    }
    double receive_error(double elapsed_seconds) const {return at(elapsed_seconds).receive;}
    double host_error(double elapsed_seconds) const {return at(elapsed_seconds).host;}
    double receive_rms_ms() const {return 1000.*std::sqrt(receive_square_/samples_.size());}
    double host_rms_ms() const {return 1000.*std::sqrt(host_square_/samples_.size());}
    double worst_receive_ms() const {return 1000.*worst_;}
    int steps() const {return steps_;}
    int first_step_s() const {return first_;}
    int first_signal_s() const {return first_signal_;}
    int first_receive_fix_s() const {return first_rx_;}
    int jumps() const {return jumps_;}
};
}
