#pragma once

#include "datapump/satellite/detector.hpp"
#include <complex>
#include <memory>
#include <vector>

namespace datapump::satellite::detail {
// Receives contiguous 8 kHz analytic samples on the virtual USB clock.
// expected_hz is the predicted carrier frequency on that clock.
class BeaconCw {
public:
    BeaconCw();
    ~BeaconCw();
    BeaconCw(const BeaconCw&)=delete;
    BeaconCw& operator=(const BeaconCw&)=delete;
    void reset();
    void push(std::complex<float> sample,double utc,double expected_hz,std::vector<Detection>& out);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
