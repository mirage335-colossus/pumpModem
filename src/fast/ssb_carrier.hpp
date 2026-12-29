#pragma once

#include "datapump/fast/modem.hpp"
#include "datapump/if_projector.hpp"

namespace datapump::fast::detail::ssb_carrier {

// Receiver-local frequency translation only. An integer multiple of the
// parallel FSK and OFDM bins keeps the original training grid intact.
inline constexpr double satellite_if_shift_hz=10500.;

// Origins are inclusive candidate times of the ordinary transmission start,
// relative to this current native-rate input window. The epoch hypotheses
// are obtained from the window midpoint by the normal acquisition calendar.
struct Search {
    const Profile& profile;
    std::uint32_t input_rate;
    std::span<const float> pcm;
    std::size_t first_origin,last_origin;
    std::span<const std::uint64_t> epochs;
    const WaveformSettings& waveform;
    const ChannelAssumptions& assumptions;
    double bound_hz;
    std::stop_token stop;
    double if_shift_hz=0.;
};

struct Proposal {
    std::uint64_t epoch;
    std::size_t origin;
    double offset_hz;
    double score;
};

// Number of native samples needed after the latest candidate origin, including
// all reference windows and their receive filter support.
std::size_t ofdm_search_samples(const Profile&,std::uint32_t input_rate);
std::size_t qam_search_samples(const Profile&,std::uint32_t input_rate);
std::size_t fsk_search_samples(const Profile&,std::uint32_t input_rate);
std::optional<Proposal> find_ofdm(const Search&);
std::optional<Proposal> find_qam(const Search&);
std::optional<Proposal> find_fsk(const Search&);

class Acquisition {
public:
    Acquisition(const Profile&,std::uint32_t rate,ChannelAssumptions,WaveformSettings,std::stop_token,
                double if_radius_hz=0.);
    std::size_t consume(std::span<const float>,std::uint64_t batch_end);
    const std::optional<Proposal>& proposal() const noexcept {return proposal_;}
    std::uint64_t opening_tick() const noexcept;
    std::uint64_t history_tick() const noexcept {return front_;}
    std::span<const float> history() const noexcept {return pcm_;}
    void advance();
    void release();
    std::size_t workspace_bytes() const noexcept;
private:
    Profile profile_;
    std::uint32_t rate_;
    ChannelAssumptions assumptions_;
    WaveformSettings waveform_;
    std::stop_token stop_;
    double if_radius_hz_;
    std::size_t region_,horizon_,retention_,first_origin_=0;
    std::uint64_t front_=0;
    std::vector<float> pcm_;
    std::optional<Proposal> proposal_;
};

// Unit-rate real audio translation with an odd-symmetric quadrature FIR.
// Output sample coordinates match input coordinates after finite lookahead.
class Translation {
public:
    Translation(std::uint32_t sample_rate,double observed_offset_hz,bool satellite_if=false);
    std::span<const float> push(std::span<const float>);
    std::size_t workspace_bytes() const noexcept;
    std::size_t radius() const noexcept {return radius_;}
    static constexpr std::size_t maximum_block=2048;
private:
    std::optional<audio::IfProjector<1>> filter_;
    double if_dial_=0.;
    std::size_t warmup_=0;
    std::vector<double> kernel_;
    std::vector<float> pcm_,output_;
    std::size_t radius_,center_,rotation_count_=0;
    std::complex<double> rotation_{1.,0.},step_;
};

}
