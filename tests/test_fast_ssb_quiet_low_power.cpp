#include "datapump/fast/modem.hpp"
#include "fast/ssb_equalizer.hpp"
#include "fast/ssb_quiet_low_power.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
namespace fast = datapump::fast;
using namespace datapump::fast::detail;
using Complex = std::complex<double>;

void require(bool condition, const char* failure) {
    if (!condition) throw std::runtime_error(failure);
}

std::vector<Complex> frontend(const SsbFrontendGeometry& geometry, std::span<const float> pcm) {
    std::vector<Complex> centers;
    SsbFrontend receiver(geometry, [&](const SsbFrontendOutput& block) {
        require(block.first_center_input_sample == geometry.radius() + centers.size() * geometry.decimation,
            "Fast SSB low-power fixture changed the observed center grid");
        centers.insert(centers.end(), block.samples.begin(), block.samples.end());
    });
    require(receiver.push(pcm) == pcm.size(), "Fast SSB low-power fixture lost input support");
    return centers;
}

SsbAcquisitionView view_for(const SsbFrontendGeometry& geometry, std::span<const Complex> values) {
    return {geometry.radius(), geometry.decimation, values};
}

SsbAcquisitionView crop(SsbAcquisitionView view, SsbCenterRange range) {
    const auto first = (range.first - view.first_center_input_tick) / view.stride;
    const auto count = (range.past_last - range.first) / view.stride;
    return {range.first, view.stride, view.samples.subspan(first, count)};
}

enum class Interference { white, tone, colored };

std::vector<Complex> make_noise(const SsbFrontendGeometry& geometry, std::size_t count, Interference kind) {
    std::vector<float> pcm(count);
    std::mt19937 random(0x41d7);
    std::normal_distribution<double> normal;
    double colored = 0.;
    for (std::size_t i = 0; i < count; ++i) {
        const auto tone = std::cos(2. * std::numbers::pi * 1877. * i / geometry.input_rate);
        const auto z = normal(random);
        colored = .60 * colored + .80 * z;
        switch (kind) {
            case Interference::white: pcm[i] = static_cast<float>(.00535 * z); break;
            case Interference::tone: pcm[i] = static_cast<float>(.00210 * tone); break;
            case Interference::colored: pcm[i] = static_cast<float>(.00230 * colored + .00130 * tone); break;
        }
    }
    return frontend(geometry, pcm);
}

struct Fixture {
    fast::Profile profile = fast::capacity_profile(fast::Channel::ssb);
    SsbFrontendGeometry geometry = make_ssb_frontend_geometry(profile.sample_rate, profile.carrier_hz);
    SsbAcquisitionLock lock{geometry.radius() + 4096, -double(geometry.radius() + 4096), 0.,
        {{0., 0., 1.}}, {}};
    SsbEqualizer model{profile, geometry, lock};
    std::vector<Complex> live;
    std::vector<SsbCenterRange> anchors, groups;
    std::size_t pcm_count = 0;

    Fixture() {
        const SingleCarrierSchedule schedule(profile);
        require(schedule.pilot_count == 16 && schedule.pilot_stride == 16 &&
            profile.constellation == 4, "Expected current canonical SSB quiet-control waveform");
        std::uint64_t state = 0x79c539b859e0d4f1ULL;
        unsigned generated = 0;
        fast::Transmitter tx(profile, [&](std::span<std::uint8_t> bits) {
            if (generated++ >= 3) return false;
            for (auto& bit : bits) {
                state ^= state << 13;
                state ^= state >> 7;
                state ^= state << 17;
                bit = state & 1U;
            }
            return true;
        });
        pcm_count = fast::transmission_samples(profile, 3);
        std::vector<float> pcm(pcm_count);
        require(tx.read(pcm) == pcm.size(), "Fast SSB low-power fixture transmitter ended early");
        live = frontend(geometry, pcm);
        const auto signal = view_for(geometry, live);
        anchors = model.quiet_groups(0);
        const auto decoded = model.estimate(signal, 0);
        require(decoded && decoded->presence.present && model.commit_present(*decoded, signal),
            "Fast SSB low-power fixture lacks a predictively verified signal");
        groups = model.quiet_groups(1);
    }

    SsbLowPowerQuiet anchored() const {
        SsbLowPowerQuiet quiet(geometry.input_rate, geometry.decimation, geometry.radius());
        require(quiet.verified_signal(view_for(geometry, live), anchors.front(), anchors.back()),
            "Fast SSB low-power fixture could not establish its actual reference");
        return quiet;
    }

    SsbQuietUnitDiagnostics measured(SsbAcquisitionView view, std::size_t index) const {
        SsbQuietUnitDiagnostics diagnostics;
        const auto scored = model.score_group(view, 1, index, {}, {}, &diagnostics);
        require(scored && *scored != SsbPublicPresence::unscored &&
            diagnostics.count >= ssb_quiet_minimum_groups, "Fast SSB low-power fixture public scoring failed");
        return diagnostics;
    }
};

void check_weak_coherent(const Fixture& fixture) {
    for (const auto gain : {.05, .02, .01}) {
        auto quiet = fixture.anchored();
        auto small = fixture.live;
        for (auto& sample : small) sample *= gain;
        const auto view = view_for(fixture.geometry, small);
        SsbQuietUnitDiagnostics diagnostics;
        const auto baseline = fixture.model.score_group(view, 1, 0, {}, {}, &diagnostics);
        require(baseline && *baseline != SsbPublicPresence::present,
            "Weak coherent control did not exercise the former amplitude boundary");
        const auto decision = quiet.observe(view, fixture.groups[0], *baseline, diagnostics,
            fixture.groups[0].first);
        require(decision.coherent_veto && decision.count == 1 &&
            decision.receipts[0].presence == SsbPublicPresence::present && !quiet.waiting() && !quiet.ceiling(),
            "Fast SSB low-power route missed a continuing weak public word");
        if (gain == .01) {
            const auto values = crop(view, fixture.groups[0]).samples;
            double sum = 0.;
            for (const auto sample : values) sum += std::norm(sample);
            require(sum / values.size() < *fixture.anchored().hard_ceiling(),
                "Weak coherent control did not cross below the independent raw power cap");
        }
        std::cout << "weak_gain=" << gain << " coherence=" << diagnostics.mean_squared_coherence
                  << " projected_amplitude=" << diagnostics.mean_amplitude << " veto=1\n";
    }
}

void check_calibration(const Fixture& fixture, Interference kind, std::string_view name) {
    const auto noise = make_noise(fixture.geometry, fixture.pcm_count, kind);
    const auto view = view_for(fixture.geometry, noise);
    // The first complete unit can straddle the physical support guard.
    // Start this calibration only at the next complete public unit.
    constexpr std::size_t first_index = 1;
    const auto guard = fixture.groups[first_index].first;
    auto quiet = fixture.anchored();
    const auto hard = *quiet.hard_ceiling();
    const auto a = fixture.measured(view, first_index);
    const auto b = fixture.measured(view, first_index + 1);
    const auto c = fixture.measured(view, first_index + 2);
    // Feed the valid native projections through the no-detection branch.
    // This isolates calibration from any separately established mixture null.
    constexpr auto pending = SsbPublicPresence::no_detection;
    const auto first = quiet.observe(view, fixture.groups[first_index], pending, a, guard);
    require(!first.count && quiet.waiting() && !quiet.ceiling(),
        "Fast SSB calibration credited its fitting unit before validation");
    const auto paired = quiet.observe(view, fixture.groups[first_index + 1], pending, b, guard);
    require(paired.count == 2 && quiet.ceiling() && !quiet.waiting() &&
        paired.receipts[0].range.first == fixture.groups[first_index].first &&
        paired.receipts[1].range.past_last == fixture.groups[first_index + 1].past_last &&
        paired.receipts[0].power_ceiling && paired.receipts[1].power_ceiling,
        "Fast SSB calibration did not independently validate both actual units");
    SsbQuietRun ledger(fixture.geometry.input_rate, fixture.geometry.decimation);
    for (const auto& receipt : std::span(paired.receipts).first(paired.count)) {
        require(!ledger.observe(view, receipt.range, receipt.presence, receipt.power_ceiling),
            "Fast SSB calibration pair claimed physical end");
    }
    require(ledger.elapsed_input_ticks() == paired.receipts[1].range.past_last - paired.receipts[0].range.first,
        "Fast SSB low-power ledger lost the exact retained calibration span");
    const auto cap = *quiet.ceiling();
    const auto accepted = quiet.observe(view, fixture.groups[first_index + 2], pending, c, guard);
    require(accepted.count == 1 && accepted.receipts[0].power_ceiling == cap,
        "Fast SSB calibrated route did not score subsequent low input");
    std::cout << name << " H=" << hard << " C=" << cap << " A_mean=" << *first.measured_mean_power
              << " B_mean=" << *paired.measured_mean_power << " subsequent_mean="
              << *accepted.measured_mean_power << " subsequent_peak10ms="
              << *accepted.measured_peak_block_mean << '\n';

    if (kind != Interference::white) return;
    auto louder = noise;
    for (auto& value : louder) value *= 8.;
    const auto loud = view_for(fixture.geometry, louder);
    const auto blocked = quiet.observe(loud, fixture.groups[first_index + 3], pending, fixture.measured(loud, first_index + 3), guard);
    require(blocked.count == 1 && !blocked.receipts[0].power_ceiling && quiet.ceiling() == cap,
        "Fast SSB low-power route raised its floor for loud unrelated input");
    const auto resumed = quiet.observe(view, fixture.groups[first_index + 4], pending, fixture.measured(view, first_index + 4), guard);
    require(resumed.count == 1 && resumed.receipts[0].power_ceiling == cap,
        "Fast SSB low-power route changed its frozen floor after interference");

    auto missing = fixture.anchored();
    require(!missing.observe(view, fixture.groups[first_index], pending, a, guard).count,
        "Fast SSB stale calibration control did not hold A");
    const auto expired = missing.observe(crop(view, fixture.groups[first_index + 1]), fixture.groups[first_index + 1], pending, b, guard);
    require(expired.count == 2 && expired.receipts[0].presence == SsbPublicPresence::unscored &&
        !expired.receipts[0].power_ceiling && !expired.receipts[1].power_ceiling && !missing.ceiling(),
        "Fast SSB low-power route credited discarded calibration samples");

    auto unscored = fixture.anchored();
    const auto invalid = unscored.observe(view, fixture.groups[first_index], SsbPublicPresence::unscored, a, guard);
    require(invalid.count == 1 && !invalid.receipts[0].power_ceiling && !unscored.waiting(),
        "Fast SSB low-power route admitted an unscored public range");

    auto before_guard = fixture.anchored();
    const auto early = before_guard.observe(view, fixture.groups[first_index], pending, a, guard + fixture.geometry.decimation);
    require(early.count == 1 && !early.receipts[0].power_ceiling && !before_guard.waiting(),
        "Fast SSB low-power route calibrated across the physical tail guard");
}

void check_relative_cap(const Fixture& fixture) {
    auto low = fixture.live;
    for (auto& sample : low) sample *= .40;
    const auto view = view_for(fixture.geometry, low);
    const auto power = [&](SsbCenterRange range) {
        const auto input = crop(view, range).samples;
        double total = 0.;
        for (const auto sample : input) total += std::norm(sample);
        return total / input.size();
    };
    SsbLowPowerQuiet quiet(fixture.geometry.input_rate, fixture.geometry.decimation, fixture.geometry.radius());
    require(quiet.verified_signal(view, fixture.anchors.front(), fixture.anchors.back()),
        "Fast SSB scaled reference was unsupported");
    const auto expected = .001 * std::min(power(fixture.anchors.front()), power(fixture.anchors.back()));
    require(expected < 2.5e-5 && std::abs(*quiet.hard_ceiling() - expected) < 1e-15,
        "Fast SSB low-power ceiling lost its independent relative cap");
}

SsbQuietUnitDiagnostics quiet_diagnostics(bool coherent = false) {
    SsbQuietUnitDiagnostics diagnostics;
    diagnostics.count = ssb_quiet_minimum_groups;
    for (auto& group : std::span(diagnostics.groups).first(diagnostics.count))
        group = {1, 1., 1., 1., coherent ? 1. : 0., 0., 0., true, coherent};
    return diagnostics;
}

void check_certified_marker_null(const Fixture& fixture) {
    const auto noise = make_noise(fixture.geometry, fixture.pcm_count, Interference::white);
    const auto view = view_for(fixture.geometry, noise);
    const auto stride = fixture.geometry.decimation;
    const auto radius = fixture.geometry.radius();
    const auto block_centers = (fixture.geometry.input_rate + 100 * stride - 1) / (100 * stride);
    const auto trim = (2 * radius + stride - 1) / stride;
    const auto core_count = 2 * trim + 4 * block_centers;
    const SsbCenterRange core{view.first_center_input_tick,
        view.first_center_input_tick + core_count * stride};
    const auto minimum_gap = ((2 * radius + 1 + stride - 1) / stride) * stride;
    const auto first_following = core.past_last + minimum_gap;
    const auto unit_centers = 2 * block_centers;
    const SsbCenterRange first{first_following, first_following + unit_centers * stride};
    const SsbCenterRange second{first.past_last, first.past_last + unit_centers * stride};
    require(second.past_last <= view.first_center_input_tick + view.samples.size() * stride,
        "Fast SSB certified-null fixture lacks complete following observations");

    SsbLowPowerQuiet certified(fixture.geometry.input_rate, stride, radius);
    const auto overlapping_gap = (2 * radius / stride) * stride;
    require(!certified.calibrate_marker_null(view, core,
        core.past_last - stride + overlapping_gap),
        "Fast SSB accepted overlapping marker-core and scored-body FIR support");
    require(!certified.calibrate_marker_null(view, core, core.past_last),
        "Fast SSB accepted an adjacent marker core without disjoint FIR support");
    const SsbCenterRange partial{core.first, core.first + 16 * stride};
    require(!certified.calibrate_marker_null(view, partial, first_following),
        "Fast SSB calibrated from an incomplete marker-core observation");
    auto zero = noise;
    std::fill(zero.begin(), zero.end(), 0.F);
    const auto zero_view = view_for(fixture.geometry, zero);
    require(!certified.calibrate_marker_null(zero_view, core, first_following),
        "Fast SSB accepted a zero-power core with no measurable noise ceiling");

    require(certified.calibrate_marker_null(view, core, first_following) && certified.ceiling(),
        "Fast SSB rejected a complete disjoint certified marker-null core");
    const auto initial_frozen = *certified.ceiling();
    require(!certified.calibrate_marker_null(view, partial, first_following) &&
        certified.ceiling() == initial_frozen,
        "Fast SSB invalid recalibration discarded its safe frozen ceiling");
    double core_power = 0.;
    const auto core_samples = view.samples.first(core_count);
    for (const auto sample : core_samples.subspan(trim, core_count - 2 * trim))
        core_power += std::norm(sample);
    const auto expected_ceiling = 3. * core_power / (core_count - 2 * trim);
    require(std::abs(*certified.ceiling() - expected_ceiling) <= expected_ceiling * 1e-12 &&
        certified.hard_ceiling() && *certified.hard_ceiling() > expected_ceiling,
        "Fast SSB certified-null calibration did not freeze its measured core statistics");

    const auto quiet = quiet_diagnostics();
    const auto initial = certified.observe(view, first, SsbPublicPresence::no_detection, quiet,
        first_following);
    require(initial.count == 1 && initial.receipts[0].power_ceiling == certified.ceiling(),
        "Fast SSB failed to apply the certified marker-null ceiling to its next body unit");
    const auto frozen = *certified.ceiling();

    auto louder = noise;
    for (auto& sample : louder) sample *= 4.F;
    const auto loud_view = view_for(fixture.geometry, louder);
    const auto raised = certified.observe(loud_view, second, SsbPublicPresence::no_detection, quiet,
        first_following);
    require(raised.count == 1 && !raised.receipts[0].power_ceiling &&
        certified.ceiling() == frozen,
        "Fast SSB raised or replaced the certified frozen noise ceiling after a power rise");

    auto coherent = SsbLowPowerQuiet(fixture.geometry.input_rate, stride, radius);
    require(coherent.calibrate_marker_null(view, core, first_following),
        "Fast SSB coherent-veto fixture failed marker-null calibration");
    const auto veto = coherent.observe(view, first, SsbPublicPresence::no_detection,
        quiet_diagnostics(true), first_following);
    require(veto.coherent_veto && veto.count == 1 &&
        veto.receipts[0].presence == SsbPublicPresence::present && !coherent.ceiling(),
        "Fast SSB certified-null quiet route dropped its coherent presence veto");
}

void check_certified_long_unit(const Fixture& fixture) {
    const auto noise = make_noise(fixture.geometry, fixture.pcm_count, Interference::white);
    const auto view = view_for(fixture.geometry, noise);
    const auto stride = fixture.geometry.decimation;
    const auto radius = fixture.geometry.radius();
    const auto block_centers = (fixture.geometry.input_rate + 100 * stride - 1) / (100 * stride);
    const auto trim = (2 * radius + stride - 1) / stride;
    const auto core_count = 2 * trim + 4 * block_centers;
    const SsbCenterRange core{view.first_center_input_tick,
        view.first_center_input_tick + core_count * stride};
    const auto gap = ((2 * radius + 1 + stride - 1) / stride) * stride;
    const auto first_following = core.past_last + gap;
    // The low-power acoustic decoder has a fixed maximum public unit of
    // 18,440 native ticks (about 384 ms), independent of source length.
    constexpr std::uint64_t long_unit_ticks = 18440;
    const auto long_unit_centers = static_cast<std::size_t>((long_unit_ticks + stride - 1) / stride);
    const SsbCenterRange long_unit{first_following, first_following + long_unit_centers * stride};
    const SsbCenterRange over_bound{long_unit.first, long_unit.past_last + stride};
    const SsbCenterRange last_anchor{long_unit.past_last + trim * stride,
        long_unit.past_last + (trim + long_unit_centers) * stride};
    require(over_bound.past_last <= view.first_center_input_tick + view.samples.size() * stride,
        "Fast SSB long-unit fixture lacks complete native observations");
    require(last_anchor.past_last <= view.first_center_input_tick + view.samples.size() * stride,
        "Fast SSB long-anchor fixture lacks complete native observations");
    const auto diagnostics = quiet_diagnostics();

    SsbLowPowerQuiet exact_anchor(fixture.geometry.input_rate, stride, radius, long_unit_centers);
    require(exact_anchor.verified_signal(view, long_unit, last_anchor) && exact_anchor.hard_ceiling(),
        "Fast SSB rejected verified signal anchors at the exact public observation bound");
    SsbLowPowerQuiet over_anchor(fixture.geometry.input_rate, stride, radius, long_unit_centers);
    require(!over_anchor.verified_signal(view, over_bound, last_anchor),
        "Fast SSB accepted a verified signal anchor one center over its public observation bound");
    const SsbCenterRange short_anchor{long_unit.first, long_unit.first + (block_centers - 1) * stride};
    SsbLowPowerQuiet partial_anchor(fixture.geometry.input_rate, stride, radius, long_unit_centers);
    require(!partial_anchor.verified_signal(view, short_anchor, last_anchor),
        "Fast SSB accepted a partial verified signal anchor");
    auto zero = noise;
    std::fill(zero.begin(), zero.end(), Complex{});
    SsbLowPowerQuiet zero_anchor(fixture.geometry.input_rate, stride, radius, long_unit_centers);
    require(!zero_anchor.verified_signal(view_for(fixture.geometry, zero), long_unit, last_anchor),
        "Fast SSB accepted zero-power verified signal anchors");

    SsbLowPowerQuiet legacy(fixture.geometry.input_rate, stride, radius);
    require(legacy.calibrate_marker_null(view, core, first_following),
        "Fast SSB legacy-bound fixture failed its marker-null calibration");
    const auto legacy_result = legacy.observe(view, long_unit, SsbPublicPresence::no_detection,
        diagnostics, first_following);
    require(legacy_result.count == 1 && !legacy_result.receipts[0].power_ceiling && !legacy.ceiling(),
        "Fast SSB silently expanded the default observation bound");

    SsbLowPowerQuiet extended(fixture.geometry.input_rate, stride, radius, long_unit_centers);
    require(extended.calibrate_marker_null(view, core, first_following),
        "Fast SSB extended-bound fixture failed its marker-null calibration");
    const auto accepted = extended.observe(view, long_unit, SsbPublicPresence::no_detection,
        diagnostics, first_following);
    require(accepted.count == 1 && accepted.receipts[0].power_ceiling == extended.ceiling(),
        "Fast SSB rejected a complete 384 ms public quiet unit within its fixed geometry bound");
    SsbLowPowerQuiet bounded(fixture.geometry.input_rate, stride, radius, long_unit_centers);
    require(bounded.calibrate_marker_null(view, core, first_following),
        "Fast SSB over-bound fixture failed marker-null calibration");
    const auto rejected = bounded.observe(view, over_bound, SsbPublicPresence::no_detection,
        diagnostics, first_following);
    require(rejected.count == 1 && !rejected.receipts[0].power_ceiling && !bounded.ceiling(),
        "Fast SSB accepted a body unit just beyond the declared public geometry bound");
}

void check_observation_capacity() {
    constexpr std::uint32_t input_rate = 48000;
    constexpr std::size_t stride = 10;
    constexpr std::size_t radius = 5;
    SsbLowPowerQuiet capacity(input_rate, stride, radius,
        ssb_low_power_maximum_observation_centers);
    require(!capacity.waiting(), "Fast SSB rejected the maximum native observation capacity");
    bool rejected_over_capacity = false;
    try {
        SsbLowPowerQuiet over(input_rate, stride, radius,
            ssb_low_power_maximum_observation_centers + 1);
    } catch (const std::invalid_argument&) {
        rejected_over_capacity = true;
    }
    require(rejected_over_capacity,
        "Fast SSB low-power bound exceeded the fixed native observation capacity");

    // A supported manual geometry can exceed one second after decimation:
    // 1,200 public symbols at 800 baud and 48 kHz / 10 yields 7,200 centers.
    constexpr std::size_t public_symbols = 1200;
    constexpr std::size_t supported_centers = public_symbols * input_rate / 800 / stride;
    constexpr std::size_t declared_centers = supported_centers;
    SsbLowPowerQuiet extended(input_rate, stride, radius, declared_centers);
    std::vector<Complex> samples(100 + 3 + declared_centers + 1, Complex{.01, 0.});
    const SsbAcquisitionView view{0, stride, samples};
    const SsbCenterRange core{0, 100 * stride};
    const auto following = core.past_last + 3 * stride;
    require(extended.calibrate_marker_null(view, core, following),
        "Fast SSB failed calibration for a supported >1 second public unit");
    const SsbCenterRange unit{following, following + declared_centers * stride};
    const auto accepted = extended.observe(view, unit, SsbPublicPresence::no_detection,
        quiet_diagnostics(), following);
    require(accepted.count == 1 && accepted.receipts[0].power_ceiling == extended.ceiling(),
        "Fast SSB rejected the longest supported derived public-unit example");

    SsbLowPowerQuiet bounded(input_rate, stride, radius, declared_centers);
    require(bounded.calibrate_marker_null(view, core, following),
        "Fast SSB failed calibration for the over-bound control");
    const SsbCenterRange over_unit{unit.first, unit.past_last + stride};
    const auto rejected = bounded.observe(view, over_unit, SsbPublicPresence::no_detection,
        quiet_diagnostics(), following);
    require(rejected.count == 1 && !rejected.receipts[0].power_ceiling && !bounded.ceiling(),
        "Fast SSB accepted one center beyond the locally declared public-unit bound");
}
} // namespace

int main() {
    Fixture fixture;
    check_weak_coherent(fixture);
    check_relative_cap(fixture);
    check_calibration(fixture, Interference::white, "white");
    check_calibration(fixture, Interference::tone, "tone");
    check_calibration(fixture, Interference::colored, "colored");
    check_certified_marker_null(fixture);
    check_certified_long_unit(fixture);
    check_observation_capacity();
}
