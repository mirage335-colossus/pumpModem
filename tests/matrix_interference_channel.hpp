#pragma once

#include "matrix/simulation_interference.hpp"

#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

inline void check_interference_channel() {
    using namespace datapump::matrix;
    using datapump::matrix::detail::SimulationInterferenceSource;
    const Simulation defaults;
    if(defaults.interference)throw std::runtime_error("Matrix interference must default off");

    constexpr double rate=12000.,spacing=62.5;
    constexpr std::uint64_t samples=rate*4;
    const auto average_power=[&](SimulationInterference settings,std::uint64_t seed) {
        const SimulationInterferenceSource source(settings,seed,rate,spacing);
        long double sum=0.;
        for(std::uint64_t i=0;i<samples;++i)sum+=std::norm(source.sample(i));
        return double(sum/samples);
    };
    const auto require=[](bool ok,std::string_view what) {
        if(!ok)throw std::runtime_error(std::string(what));
    };
    const auto low=SimulationInterference{InterferenceKind::carriers,20.};
    const auto high=SimulationInterference{InterferenceKind::carriers,30.};
    const double p20=average_power(low,0x80ab);
    const double p30=average_power(high,0x80ab);
    require(std::abs(10.*std::log10(p20)-20.)<.35,"Carrier interference misses configured mean power");
    require(std::abs(10.*std::log10(p30/p20)-10.)<1.e-7,
            "Carrier interference dB increments do not scale linearly");

    const SimulationInterferenceSource whole(low,0x1badf00d,rate,spacing);
    const SimulationInterferenceSource split(low,0x1badf00d,rate,spacing);
    // Independent render fragments address the common absolute sample clock.
    for(const auto start:{0ULL,1ULL,4095ULL,4096ULL,100003ULL})
        for(unsigned i=0;i<97;++i)
            require(whole.sample(start+i)==split.sample(start+i),
                    "Carrier interference changes at render-block boundaries");
    const SimulationInterferenceSource other(low,0x1badf00e,rate,spacing);
    require(whole.sample(7200)!=other.sample(7200),"Interference seed did not randomize the fixture");

    const auto mixed=SimulationInterference{InterferenceKind::mixed,20.};
    const double mixed_db=10.*std::log10(average_power(mixed,0x58e9));
    require(std::abs(mixed_db-20.)<1.25,"Mixed interference misses configured aggregate mean power");
    bool different=false;
    const SimulationInterferenceSource mixed_source(mixed,0x58e9,rate,spacing);
    for(std::uint64_t i=0;i<1000;++i)different|=mixed_source.sample(i)!=whole.sample(i);
    require(different,"Mixed interference collapsed to the carrier fixture");

    // Every new deterministic shape has the same requested long-run mean
    // power. Impulsive fixtures get a deliberately broader tolerance because
    // their event rates are low; the PAPR checks ensure they remain impulses.
    constexpr std::array added_kinds{InterferenceKind::whistle,InterferenceKind::am_harmonics,
        InterferenceKind::comb,InterferenceKind::lightning,InterferenceKind::ignition};
    for(const auto kind:added_kinds) {
        const auto fixture=SimulationInterference{kind,20.};
        const double measured=average_power(fixture,0x12345);
        const double tolerance=(kind==InterferenceKind::lightning || kind==InterferenceKind::ignition)?2.5:1.0;
        require(std::abs(10.*std::log10(measured)-20.)<tolerance,
                "Interference fixture misses configured long-run mean power");
        const SimulationInterferenceSource first(fixture,0x12345,rate,spacing);
        const SimulationInterferenceSource same(fixture,0x12345,rate,spacing);
        const SimulationInterferenceSource independent(fixture,0x12346,rate,spacing);
        bool differs=false;
        for(const auto start:{0ULL,4095ULL,4096ULL,100003ULL})for(unsigned i=0;i<32;++i) {
            require(first.sample(start+i)==same.sample(start+i),
                    "Interference fixture changes across deterministic render blocks");
            differs|=first.sample(start+i)!=independent.sample(start+i);
        }
        // Sparse triggers can be silent in all the short boundary slices.
        for(std::uint64_t i=0;!differs && i<samples;++i)
            differs=first.sample(i)!=independent.sample(i);
        require(differs,"Interference seed did not randomize the fixture");
    }
    // Recover the actual instantaneous frequency from phase differences.
    // This catches an excursion in radians/s mistakenly treated as Hz.
    const SimulationInterferenceSource whistle({InterferenceKind::whistle,20.},0x12345,rate,spacing);
    double low_hz=rate,high_hz=-rate;
    for (std::uint64_t i=0;i<6*rate;i+=16) {
        const double hz=std::arg(whistle.sample(i+1)*std::conj(whistle.sample(i)))*rate/(2*std::numbers::pi);
        low_hz=std::min(low_hz,hz);
        high_hz=std::max(high_hz,hz);
    }
    require(std::abs(high_hz-low_hz-1560.)<.1,"Whistle did not cross the specified passband");
    for(const auto kind:{InterferenceKind::lightning,InterferenceKind::ignition}) {
        const SimulationInterference fixture{kind,20.};
        const SimulationInterferenceSource source(fixture,0x7771,rate,spacing);
        double peak=0.,mean=0.;
        for(std::uint64_t i=0;i<samples;++i) {
            const double p=std::norm(source.sample(i));
            peak=std::max(peak,p);mean+=p;
        }
        mean/=samples;
        require(peak/mean>8.,"Impulsive interference lost its high-PAPR stress character");
    }

    bool invalid=false;
    try { (void)SimulationInterferenceSource({InterferenceKind::carriers,5.},1,rate,spacing); }
    catch(const std::invalid_argument&) { invalid=true; }
    require(invalid,"Unlisted interference strength was accepted");
    invalid=false;
    try { (void)SimulationInterferenceSource({static_cast<InterferenceKind>(255),20.},1,rate,spacing); }
    catch(const std::invalid_argument&) { invalid=true; }
    require(invalid,"Unknown interference kind was accepted");

    // Check the actual simulator boundary. After DATA, the observed IQ
    // must still contain the same interference at the same absolute index.
    // Compare against the generated wave, allowing fresh background noise.
    const Profile profile{.copies=1,.waveform=Waveform::mid_15_62,
                          .coded_mfsk=true,.mfsk_looks=4};
    const Search search{.ordinal_count=1,.carrier_radius_hz=0,.workers=1,
                        .compute=Compute::cpu,.keep_detector=false,.configured_start=true};
    for (const auto disturbance : {low, mixed}) {
        const Simulation settings{.channel=Channel::flat,.block_en0_db=100.,.seed=0x21ab09,
                                  .carrier_hz=0.,.drift_hz_per_second=0.,.clock_ppm=0.,
                                  .arrival_seconds=0.,.delay_ms=0.,.spread_hz=0.,
                                  .interference=disturbance};
        const SimulationInterferenceSource expected(disturbance,settings.seed,
            profile.iq_rate_hz(),profile.tone_spacing_hz());
        double error=0.;
        std::size_t seen=0;
        simulate(profile,datapump::Crypto::amateur(),search,std::array<std::uint16_t,1>{173},
                 settings,[](SessionUpdate){},{},{},{},[&](CaptureRow row) {
            for (unsigned i=0; i<row.sample_count; ++i) {
                const auto at=row.first_sample+i;
                if (at<profile.block_samples()+512) continue;
                error+=std::norm(std::complex<double>(row.iq[i])-expected.sample(at));
                ++seen;
            }
        });
        require(seen>=profile.block_samples()/2 && error/seen<.001,
                "Simulator lost or retimed interference in the physical quiet interval");
    }

    // Sub-9kHz's actual IQ clock is 2.56 samples/s, while EME uses a
    // standard 32 kHz lattice. Verify the bounded waveform at both ends.
    for(const auto [slow_rate,slow_spacing]:{std::pair{2.56,.01},std::pair{32000.,15.625}})
        for(const auto kind:{InterferenceKind::carriers,InterferenceKind::mixed,InterferenceKind::whistle,
                InterferenceKind::am_harmonics,InterferenceKind::comb,InterferenceKind::lightning,InterferenceKind::ignition}) {
            const SimulationInterferenceSource source({kind,20.},0x9abcdef0,slow_rate,slow_spacing);
            for(std::uint64_t i=0;i<256;++i) {
                const auto v=source.sample(i);
                require(std::isfinite(v.real())&&std::isfinite(v.imag()),
                        "Interference waveform invalid at a supported sample rate");
            }
        }
}
