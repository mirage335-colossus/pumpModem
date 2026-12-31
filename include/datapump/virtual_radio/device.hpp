#pragma once

#include "frame.hpp"
#include "datapump/station_clock.hpp"
#include <chrono>
#include <memory>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>

namespace datapump::satellite {struct RigPlan;}
namespace datapump::virtual_radio {
struct Diagnostic;
// Single station in a native process. A stream holds its original endpoint
// through cancellation, so it can never fall through to a physical device.
struct Endpoint : station_clock::Source {
    virtual ~Endpoint() = default;
    virtual void log(const Diagnostic&) noexcept {}
    virtual bool guest() const noexcept = 0;
    virtual double utc() const noexcept = 0;
    virtual unsigned speed() const noexcept = 0;
    virtual int noise_db() const noexcept {return -60;}
    virtual std::uint64_t epoch() const noexcept = 0;
    // This station's actual ADC/DAC error, positive for a fast clock.
    virtual double sample_clock_ppm() const noexcept {return 0.;}
    virtual void tune(const satellite::RigPlan&) = 0;
    virtual void key(bool) = 0;
    virtual bool keyed() const = 0;
    virtual bool begin_capture() = 0;
    virtual void end_capture() = 0;
    virtual bool begin_playback() {return keyed();}
    virtual void end_playback() {}
    // Available only to an explicitly keyed Tunnel burst. Completion is
    // separate so cancellation cannot turn a prefix into a full return.
    virtual void packet_waveform(std::span<const std::uint8_t>,std::span<const std::uint8_t>) {
        throw std::runtime_error("Virtual packet relay unavailable");
    }
    virtual void packet_complete() {}
    virtual bool read(Samples&, double& utc, std::uint64_t& epoch, std::stop_token) = 0;
    virtual bool write(const Samples&, std::stop_token) = 0;
};
using station_clock::station;
inline std::shared_ptr<Endpoint> endpoint() noexcept {return std::dynamic_pointer_cast<Endpoint>(station.load());}
inline bool active() noexcept {return bool(endpoint());}
inline bool guest() noexcept {auto e=endpoint();return e && e->guest();}
inline constexpr std::string_view device_id = "virtual:datapump";
using station_clock::utc_now;
using station_clock::now;

// Owns the short virtual PTT window for one user-started audio playback.
// A PTT already held by the operator remains operator-owned.
class ScopedOperatorPtt {
public:
    explicit ScopedOperatorPtt(bool requested) {
        if(!requested)return;
        endpoint_=virtual_radio::endpoint();
        if(!endpoint_)throw std::runtime_error("Virtual radio endpoint is unavailable");
        if(endpoint_->keyed())return;
        try {endpoint_->key(true);}
        catch(...) {
            try {endpoint_->key(false);} catch(...) {}
            throw;
        }
        owns_=true;
        if(!endpoint_->keyed()) {
            release();
            throw std::runtime_error("Virtual radio PTT did not engage");
        }
    }
    ScopedOperatorPtt(const ScopedOperatorPtt&)=delete;
    ScopedOperatorPtt& operator=(const ScopedOperatorPtt&)=delete;
    ScopedOperatorPtt(ScopedOperatorPtt&& other) noexcept
        : endpoint_(std::move(other.endpoint_)), owns_(std::exchange(other.owns_,false)) {}
    ScopedOperatorPtt& operator=(ScopedOperatorPtt&& other) noexcept {
        if(this!=&other) {
            release();
            endpoint_=std::move(other.endpoint_);
            owns_=std::exchange(other.owns_,false);
        }
        return *this;
    }
    ~ScopedOperatorPtt(){release();}
    explicit operator bool() const noexcept {return bool(endpoint_);}
    void release() noexcept {
        if(!owns_)return;
        owns_=false;
        try {endpoint_->key(false);} catch(...) {}
    }
private:
    std::shared_ptr<Endpoint> endpoint_;
    bool owns_=false;
};
}
