#pragma once

#include "datapump/virtual_radio/satellite.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include <complex>
#include <span>
#include <vector>

namespace datapump::virtual_radio {

// Attenuation of a nominal ground interferer mixed with a packet return.
double packet_interference_gain(const Radio& tx,const Radio& rx,double delay_seconds);

// One half-duplex spacecraft. Receivers never own a satellite decision or a
// private copy of a reply. Only an explicitly keyed source can submit tones.
class PacketRelay {
public:
    explicit PacketRelay(unsigned id):norad(id) {}
    void advance(std::span<const Input>,double utc,SatellitePaths&);
    struct Ray {
        std::span<const std::complex<float>> carrier;
        std::int64_t first;
        double offset_hz,field,start_utc;
    };
    std::optional<Ray> downlink(const Radio&,double utc) const;
private:
    const unsigned norad;
    std::optional<satellite::Orbit> orbit;
    std::optional<std::uint32_t> source;
    Radio tx{};
    double start=0,frequency=0,reply=0,shadow=0;
    double worst_offset=0,uplink_dbm=0;
    bool measured_uplink=false;
    std::size_t symbols=0,blocks=0;
    std::vector<std::uint8_t> tones;
    std::vector<std::complex<float>> carrier;
    bool collect(const Input&,double utc);
    bool captured(double end);
    void emit();
    void report(Outcome,Reason=Reason::none) const;
};
}
