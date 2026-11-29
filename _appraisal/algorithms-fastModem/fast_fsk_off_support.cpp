// Pure geometry audit of the canonical OFF timing scorer, not a waveform or
// communication trial. The zero-filter/zero-effect subcase is deliberate:
// current support-only trimming can discard observable edges even when the
// realized waveform has no filter tail. This is an algorithm limitation, not
// a lower bound on every physical channel or on FSK timing information.
#include "datapump/fast/profile.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/fsk_schedule.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump;
using namespace datapump::fast;
namespace {
std::size_t assertions=0,receipt_calls=0,rows=0,subcase_reserve_obstructions=0;
void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
    ++assertions;
}
Channel mode_channel(std::size_t index) {
    // Match the existing seven clean operating controls; the 64-tone wide
    // waveform exceeds the SSB passband and uses its supported wire profile.
    if(index==4)return Channel::wire;
    return index==3||index==6?Channel::acoustic_short:Channel::ssb;
}
void row(std::size_t index,std::uint32_t working_rate) {
    auto wire=capacity_profile(mode_channel(index));
    apply_fsk_mode(wire,fsk_modes()[index].id);
    wire.sample_rate=48000;
    const auto identity=profile_id(wire);
    const ChannelAssumptions none;
    const detail::FskReceiveGeometry geometry{working_rate,true};
    ++receipt_calls;
    check(receipt_calls<=21,"OFF-support audit exceeded its fixed receipt-call inventory");
    const auto r=detail::fsk_compatibility(wire,none,geometry);
    check(profile_id(wire)==identity,"Local geometry changed the wire profile identity");
    check(r.sample_rate==working_rate&&r.wire_sample_rate==wire.sample_rate&&r.unconverted_input,
          "OFF-support receipt lost wire/working geometry provenance");
    ++rows;
    std::cout<<"off_support mode="<<index<<" id="<<fsk_modes()[index].id
        <<" channel="<<channel_name(wire.channel)<<" wire_Fs="<<wire.sample_rate
        <<" working_Fs="<<working_rate<<" admitted="<<r.admitted;
    if(!r.admitted) {
        std::cout<<" reason="<<std::quoted(r.reason)<<'\n';
        return;
    }
    check(r.clock_ppm==0&&r.delay_ms==0&&r.doppler_hz==0&&r.phase_variance_rate==0,
          "None fixture acquired nonzero physical effects");
    const auto duration=fsk::symbol_tick(working_rate,fsk::group_off_symbols);
    const auto physical=static_cast<long double>(working_rate)*
        (r.delay_ms*.001L+r.input_support_seconds)+duration*static_cast<long double>(r.clock_ppm)*1.e-6L;
    check(std::isfinite(physical)&&physical>=0&&physical<std::numeric_limits<std::uint64_t>::max()-2,
          "OFF support does not fit bounded integer coordinates");
    // This is EXACTLY measure_off_timing's physical trim: DATA reserve U and
    // the ramp INSIDE ON are excluded; TX boundary and working-cell rounding
    // are distinct. This source audits the caller, not a second policy.
    const auto guard=static_cast<std::uint64_t>(std::ceil(physical))+r.transmit_boundary_samples+1;
    check(guard>=2&&2*guard+4<duration,"No nonempty four-OFF core remains");
    const auto radius=guard-1;
    // Place the true epoch away from input zero so input availability cannot
    // clip the ambiguity. All integer representatives in [-radius,+radius]
    // and their half-sample cells are in a broad public acquisition aperture.
    const auto epoch=static_cast<long double>(4*r.full_count);
    for(const auto sign:{-1,1}) {
        const auto candidate=epoch+sign*static_cast<long double>(radius);
        const auto first=std::ceil(candidate+.5L+guard);
        const auto past=std::floor(candidate-.5L+duration-guard);
        check(first>=epoch&&past<=epoch+duration&&past>first,
              "Claimed zero-tail cell reads an ON sample");
    }
    // Monotonic interval endpoints prove the same containment for EVERY
    // intermediate integer cell. In the unfiltered exact-zero OFF subcase,
    // its edge/whole energies therefore cannot reject any of these cells.
    // Retained hull radius is at least radius+.5; this is not a universal
    // channel-delay ambiguity or an assumption about nonzero-noise outcomes.
    const auto zero_gap_hull_radius=static_cast<long double>(radius)+.5L;
    const auto allowed=static_cast<long double>(working_rate)*r.timing_error_seconds;
    const bool obstruction=zero_gap_hull_radius>allowed;
    subcase_reserve_obstructions+=obstruction;
    std::cout<<" base_ms="<<1000*r.timing_base_seconds<<" timing_ms="<<1000*r.timing_error_seconds
        <<" timing_ticks="<<allowed<<" J="<<r.bucket_half_width<<" rank="<<r.projection_rank
        <<" input_support_ms="<<1000*r.input_support_seconds
        <<" TX_boundary_ticks="<<r.transmit_boundary_samples<<" OFF_guard_ticks="<<guard
        <<" zero_gap_hull_radius_ticks="<<zero_gap_hull_radius
        <<" zero_gap_hull_radius_ms="<<1000*zero_gap_hull_radius/working_rate
        <<" unfiltered_subcase_reserve_obstruction="<<obstruction
        <<" DATA_guard_ticks="<<r.guard_samples<<" core_ticks="<<r.core_count
        <<" R="<<r.correct_energy_lower<<" C="<<r.competing_energy_upper<<'\n';
}
}
int main() try {
    std::cout<<std::setprecision(14)
        <<"FSK_OFF_support_audit policy_receipt_calls_max=21 receive_instances=0"
        <<" waveform_samples=0 zero_effects=1 wire_Fs=48000"
        <<" hardware_rates=44100,48000,96000"
        <<" scope=unfiltered_allowed_subcase_existing_algorithm_not_physical_impossibility\n";
    for(std::size_t mode=0;mode<fsk_modes().size();++mode)
        for(const auto rate:std::array<std::uint32_t,3>{44100,48000,96000})row(mode,rate);
    check(rows==21&&receipt_calls==21,"OFF-support table omitted a requested catalog/rate row");
    std::cout<<"FSK_OFF_support_audit_pass assertions="<<assertions<<" rows="<<rows
        <<" receipt_calls="<<receipt_calls<<" unfiltered_subcase_reserve_obstructions="
        <<subcase_reserve_obstructions<<" communication_claims=0\n";
} catch(const std::exception& error) {
    std::cerr<<"FSK_OFF_support_audit_failed passed_assertions="<<assertions
        <<" rows="<<rows<<" receipt_calls="<<receipt_calls<<" waveform_samples=0 reason="<<error.what()<<'\n';
    return 1;
}
