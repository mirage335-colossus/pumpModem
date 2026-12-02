#include "fast/coherent_quiet.hpp"
#include "fast/coherent_quiet_curve.hpp"
#include "fast/coherent_quiet_polynomial.hpp"
#include "fast/filter_history.hpp"
#include "fast/held_lock_confidence.hpp"
#include "fast_coherent_quiet_fixture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <vector>

// These are deterministic observations of the production helper, not a second
// coherence implementation or a modem PCM/sensitivity/performance experiment.
namespace {
using namespace datapump::fast::detail;
using datapump::fast::test::Fixture;
using datapump::fast::test::alternating;
using datapump::fast::test::off_center_signal;
using RollingFixture = datapump::fast::test::FastCoherentQuietCostFixture;
using C = std::complex<double>;
using Presence = CoherentQuietPresence;
unsigned assertions = 0;

void require(bool condition, const char* message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}

void expect(const CoherentQuietEvidence& result, Presence presence, const char* message) {
    ++assertions;
    if (result.presence != presence)
        throw std::runtime_error(std::string(message) + ": " + std::string(result.reason));
}

void not_absent(const CoherentQuietEvidence& result, const char* message) {
    require(result.presence != Presence::absent, message);
}

void require_identity_projection_reuse(const CoherentQuietEvidence& result) {
    require(result.filter_macs == 0,
        "Raw-equivalent identity projection performed unnecessary filter MACs");
    require(result.identity_projection_reuses == result.prepared_geometries * coherent_quiet_words,
        "Identity projections were not reused for every prepared public word");
    require(result.interpolation_samples == result.prepared_geometries *
        coherent_quiet_words * coherent_quiet_word_symbols,
        "Identity projection repeated or omitted public-sample interpolation");
}

void overlapping_filter_observations_are_shared() {
    Fixture f;
    std::ranges::fill(f.ring,C(.5,.25));
    for(auto& word:f.words) {
        word.filter_taps=coherent_quiet_filter_taps;
        word.weights.fill(1./coherent_quiet_filter_taps);
    }
    const auto result=f.score();
    expect(result,Presence::present,"Overlapping filter taps hid an observed public word");
    constexpr auto sites=2*(coherent_quiet_word_symbols-1)+coherent_quiet_filter_taps;
    const auto words=result.prepared_geometries*coherent_quiet_words;
    require(words>0&&result.interpolation_samples==words*sites&&
        result.filter_macs==words*coherent_quiet_word_symbols*coherent_quiet_filter_taps,
        "Shared cubic observations omitted filter terms or were recomputed");
}

void observed_zero_and_missing_history() {
    Fixture f;
    const auto zero = f.score();
    expect(zero, Presence::absent, "Fully observed exact zero was not absence");
    require(zero.fully_observed && zero.exact_zero,
        "Zero absence did not retain its full-observation evidence");
    require(zero.required_first_tick > 0 &&
        zero.required_past_last_tick <= f.past_last &&
        zero.required_first_tick < zero.required_past_last_tick,
        "Zero absence did not expose its required sample support");

    f.past_last = zero.required_past_last_tick - 1;
    const auto future = f.score();
    expect(future, Presence::pending, "Unobserved future samples became scored zeros");
    require(!future.fully_observed && !future.exact_zero,
        "Incomplete future history claimed a fully observed zero family");

    f.past_last = zero.required_first_tick + f.ring.size() + 1;
    const auto stale = f.score();
    expect(stale, Presence::unscored, "Overwritten history became scored zeros");
    require(!stale.fully_observed && !stale.exact_zero,
        "Overwritten history claimed a fully observed zero family");

    f.ring.clear();
    expect(f.score(), Presence::unscored, "An empty history became scored absence");
}

void observed_zero_curve_support() {
    constexpr std::uint64_t reference = 1002;
    constexpr std::uint64_t past_last = 1150;
    constexpr double nominal = 4.;
    std::array<C, 256> ring;
    CoherentQuietWord word;
    word.known.fill(1.);
    word.filter_taps = 3;
    word.weights = {.25, .5, .25};
    const CoherentQuietCell cell{-4., 3., 3.996, 4.004, -.001, .001};

    for (const bool raw : {true, false}) {
        const auto support = CoherentQuietCurve::required_support(word, raw, reference, cell, nominal);
        require(support.first < 1024 && support.past_last > 1024,
            "Exact-zero curve fixture did not wrap the native ring");
        const auto fill = [&] {
            ring.fill({1., .5});
            for (auto i = support.first; i < support.past_last; ++i)
                ring[i % ring.size()] = {i % 2 ? -0. : 0., -0.};
        };
        fill();
        const CoherentQuietCurve zero({ring, past_last}, word, raw, reference, cell, nominal);
        require(zero.intervals().size() == 1 && zero.diagnostics().arithmetic_operations == 0 &&
                zero.query(zero.low(), zero.high()) == 0.,
            "Fully observed zero cubic support did not produce one exact bound");
        require(zero.query(zero.low() - 1., zero.high()) == 1.,
            "Exact-zero curve covered an undeclared timing point");

        for (const auto tick : {support.first, support.past_last - 1}) {
            fill();
            ring[tick % ring.size()] = {std::numeric_limits<double>::denorm_min(), 0.};
            const CoherentQuietCurve mixed({ring, past_last}, word, raw, reference, cell, nominal);
            require(mixed.diagnostics().arithmetic_operations > 0,
                "Subnormal signal inside a cubic halo was treated as exact zero");
        }
        fill();
        bool pending = false, stale = false;
        try {(void)CoherentQuietCurve({ring, support.past_last - 1}, word, raw, reference, cell, nominal);}
        catch (const CoherentQuietCurveInputUnavailable&) {pending = true;}
        try {(void)CoherentQuietCurve({ring, support.first + ring.size() + 1}, word, raw, reference, cell, nominal);}
        catch (const CoherentQuietCurveInputUnavailable&) {stale = true;}
        require(pending && stale, "Unavailable cubic support became an exact-zero curve");
    }
}

void common_signal_and_fragment_vetoes() {
    Fixture f;
    constexpr std::array<C, 4> alphabet{C(1.), C(0., 1.), C(-1.), C(0., -1.)};
    for (std::size_t w = 0; w < f.words.size(); ++w)
        for (std::size_t k = 0; k < f.words[w].count; ++k)
            f.words[w].known[k] = alphabet[(3 * w + k) % alphabet.size()];
    f.points([&](std::size_t w, std::size_t k) {
        // A word-common carrier phase changes no matched coherence.
        return f.words[w].known[k] * std::polar(2., .21 * w);
    });
    expect(f.score(), Presence::present, "The actual complex public words did not veto absence");

    Fixture aggregate;
    aggregate.points([](std::size_t, std::size_t k) {
        // Every word has coherence .7: below the .8 fragment veto but above
        // the .64 common-family mean veto. No test-side scoring is performed.
        return C(std::sqrt(7. / 3.) + alternating(k));
    });
    const auto common = aggregate.score();
    expect(common, Presence::present, "Strong common-family aggregate did not veto absence");
    require(common.maximum_sampled_mean > .69 && common.maximum_sampled_mean < .71,
        "Common-family veto did not retain the observed aggregate");

    Fixture fragment;
    fragment.points([](std::size_t w, std::size_t k) {
        return C(w == 3 ? 1. : alternating(k));
    });
    expect(fragment.score(), Presence::present,
        "A compatible strong sixteen-symbol fragment was averaged into absence");

    Fixture classic;
    classic.ring.assign(65536, {});
    classic.reference = 32768;
    classic.past_last = classic.ring.size();
    for (std::size_t w = 0; w < classic.words.size(); ++w) {
        classic.words[w].first_symbol_offset = -512. + 128. * w;
        classic.words[w].symbol_offsets = {0, 1, 2, 3, 36, 37, 38, 39,
            72, 73, 74, 75, 108, 109, 110, 111};
    }
    classic.points([](std::size_t w, std::size_t k) {
        return C(w == 0 && k < 4 ? 1. : alternating(k));
    });
    expect(classic.score(), Presence::absent,
        "One four-symbol classic pilot was treated as a full fragment veto");
    classic.points([](std::size_t w, std::size_t k) {
        return C(w == 0 ? 1. : alternating(k));
    });
    expect(classic.score(), Presence::present,
        "Four spaced classic pilots did not form one actual sixteen-symbol fragment");
}

void held_lock_confidence_distinguishes_matched_power() {
    constexpr unsigned looks = 64;
    constexpr std::array<C, 4> alphabet{C(1.), C(0., 1.), C(-1.), C(0., -1.)};
    HeldLockConfidence tone, continuation;
    const auto score = [](HeldLockConfidence& confidence, const CoherentQuietEvidence& evidence) {
        if (evidence.fully_observed && evidence.presence == Presence::present)
            return confidence.observe(evidence.required_first_tick, evidence.required_past_last_tick, 1.);
        if (evidence.fully_observed && evidence.presence == Presence::absent &&
            evidence.family_partition_complete)
            return confidence.observe(evidence.required_first_tick, evidence.required_past_last_tick,
                evidence.largest_negative_leaf_mean_upper);
        confidence.interrupt();
        return false;
    };

    Fixture fixture;
    fixture.cell.center_high = 2.;
    for (unsigned look = 0; look < looks; ++look) {
        fixture.reference += fixture.ring.size();
        fixture.past_last += fixture.ring.size();
        // Fix the timing family and held words before either observation.
        for (std::size_t w = 0; w < fixture.words.size(); ++w)
            for (std::size_t k = 0; k < fixture.words[w].count; ++k)
                fixture.words[w].known[k] = alphabet[(look + 3 * w + k + k / 4) % alphabet.size()];

        // A constant complex input is a carrier at the mixer frequency.
        std::ranges::fill(fixture.ring, C(2.));
        const auto interfering = fixture.score();
        expect(interfering, Presence::absent, "An unaddressed tone fit the held words");
        require(!interfering.exact_zero && score(tone, interfering),
            "A fully observed nonzero tone yielded no held response bound");

        // Change only phase, retaining exactly the same power at every input
        // tick through the admitted timing shifts and cubic interpolation.
        for (std::size_t w = 0; w < fixture.words.size(); ++w)
            for (std::size_t k = 0; k < fixture.words[w].count; ++k)
                for (int phase = -2; phase <= 4; ++phase)
                    fixture.put(fixture.tick(w, k, phase), 2. * fixture.words[w].known[k]);
        require(std::ranges::all_of(fixture.ring, [](C sample) {return std::norm(sample) == 4.;}),
            "The tone and continuing held words had different input power");
        const auto wanted = fixture.score();
        expect(wanted, Presence::present, "Matched-power addressed continuation lost positive lock evidence");
        require(score(continuation, wanted), "Fully observed continuation lost its presence veto");
    }

    const auto tone_bound = tone.upper_mean();
    const auto continuation_bound = continuation.upper_mean();
    require(tone_bound && *tone_bound < .5 && continuation_bound && *continuation_bound == 1.,
        "The held-score confidence bound did not separate the matched-power controls");

    fixture.reference += fixture.ring.size();
    fixture.past_last = fixture.reference;
    const auto missing = fixture.score();
    expect(missing, Presence::pending, "Missing future samples were reported as scored input");
    require(!score(tone, missing) && !tone.upper_mean(),
        "Missing support carried an earlier negative bound through an observation gap");
    std::cout << "Fast held-lock component control: looks=" << looks
        << " common_power=4 tone_upper=" << *tone_bound
        << " continuation_upper=" << *continuation_bound << '\n';
}

void held_lock_confidence_checks_chronology_and_restarts() {
    HeldLockConfidence confidence;
    require(!confidence.upper_mean(), "A confidence bound existed before any held scores");
    constexpr std::uint64_t count = 64;
    const auto feed = [&](std::uint64_t start) {
        for (std::uint64_t i = start; i < start + count; ++i)
            require(confidence.observe(2 * i, 2 * i + 1, .25),
                "A valid chronological held score was rejected");
    };
    feed(0);
    const auto original = confidence.upper_mean();
    require(original && *original > .25 && *original < 1.,
        "A finite held-score segment did not yield a nontrivial upper bound");
    confidence.interrupt();
    require(!confidence.upper_mean(), "Interrupted observations still supplied a bound");
    require(!confidence.observe(2 * (count - 1), 2 * count, .25) && !confidence.upper_mean(),
        "An interrupted segment allowed the same physical samples to be rescored");

    feed(count);
    const auto restarted = confidence.upper_mean();
    require(restarted && *restarted > *original && *restarted < 1.,
        "Restarting spent the same confidence budget on the same score sequence");
    HeldLockConfidence abandoned;
    abandoned.abandon_attempt();
    for (std::uint64_t i=0; i<count; ++i)
        require(abandoned.observe(2*i,2*i+1,.25),"An abandoned attempt rejected fresh support");
    require(abandoned.upper_mean()==restarted,
        "A tested attempt with no scores failed to spend its confidence allocation");
    require(!confidence.observe(4 * count - 2, 4 * count + 1, .25) && !confidence.upper_mean(),
        "An overlapping observation supplied confidence evidence");

    constexpr auto next = 4 * count;
    for (const auto invalid : {std::numeric_limits<double>::quiet_NaN(),
             std::numeric_limits<double>::infinity(), -.01, 1.01})
        require(!confidence.observe(next, next + 1, invalid) && !confidence.upper_mean(),
            "An invalid held score supplied confidence evidence");
    require(!confidence.observe(next, next, .25) && !confidence.upper_mean(),
        "An empty observation supplied confidence evidence");
}

void shared_timing_avoids_independent_word_overfit() {
    Fixture f;
    f.cell.center_high = 7.;
    for (std::size_t w = 0; w < f.words.size(); ++w)
        for (std::size_t k = 0; k < f.words[w].count; ++k)
            for (int phase = -4; phase <= 12; ++phase)
                f.put(f.tick(w, k, phase), alternating(k) +
                    (phase == static_cast<int>(w) ? 1. : 0.));

    // Each word has a different phase with coherence .5. Independently
    // maximizing all eight words would produce mean .5 and reject absence.
    // Under one common phase only the local cubic bumps can contribute.
    const auto result = f.score();
    expect(result, Presence::absent, "Independent per-word timing overfit blocked shared-cell absence");
    require(result.fully_observed && !result.exact_zero && result.evaluated_cells > 0,
        "Shared timing control did not score the nonzero fully observed family");
}

void shared_clock_avoids_independent_word_overfit() {
    Fixture f;
    f.ring.assign(65536, {});
    f.past_last = f.ring.size();
    for (std::size_t w = 0; w < f.words.size(); ++w)
        f.words[w].first_symbol_offset = 1000. + 32. * w;
    f.cell.period_high = 32. + 7. / f.words.back().first_symbol_offset;
    for (std::size_t w = 0; w < f.words.size(); ++w)
        for (std::size_t k = 0; k < f.words[w].count; ++k)
            for (int phase = -4; phase <= 12; ++phase)
                f.put(f.tick(w, k, phase), alternating(k) +
                    (phase == static_cast<int>(w) ? 1. : 0.));
    // Word w prefers a period near 32 + w/first_symbol_offset. Those distinct
    // periods cannot all be selected by one physical receiver clock.
    const auto result = f.score();
    expect(result, Presence::absent, "Independent per-word clocks blocked common-clock absence");
    require(result.fully_observed && !result.exact_zero && result.evaluated_cells > 0,
        "Shared clock control did not score its nonzero observed family");
}

void complementary_fixed_projections_preserve_presence() {
    Fixture f;
    for (auto& word : f.words) {
        word.filter_taps = 3;
        word.weights.fill({});
        word.weights[0] = 1.;
    }
    f.points([](std::size_t w, std::size_t k) {
        return C(alternating(k) + (w < 4 ? 1. : 0.));
    });
    f.points([](std::size_t w, std::size_t k) {
        return C(alternating(k) + (w >= 4 ? 1. : 0.));
    }, -16);
    // Each complete branch has mean .25, but their complementary per-word
    // projections have mean .5 at this SAME physical timing/clock/CFO point.
    // The initial global-branch-only expected absence was rejected: it lost
    // valid public evidence. This changes no threshold or waveform search.
    const auto result = f.score();
    not_absent(result, "Complementary fixed raw/filter projections were certified absent");
    require(result.maximum_sampled_mean > .49 && result.maximum_sampled_mean < .51,
        "Complementary fixed projections did not retain their common-cell aggregate");
    const auto public_samples = result.prepared_geometries * coherent_quiet_words * coherent_quiet_word_symbols;
    require(result.prepared_geometries > 0 && result.identity_projection_reuses == 0 &&
        result.filter_macs == public_samples && result.interpolation_samples == 2 * public_samples,
        "Distinct shifted filter projection was incorrectly reused as raw identity");
}

void entire_cell_and_cubic_interior_are_covered() {
    auto f = off_center_signal();
    const auto whole = f.score();
    not_absent(whole, "A strong signal at the timing-cell boundary was certified absent");
    require(whole.fully_observed && !whole.exact_zero,
        "Off-center control did not inspect its complete nonzero support");
    f.cell.center_high = 0.;
    expect(f.score(), Presence::absent, "Mismatched timing point was not a negative control");
    f.cell.center_low = f.cell.center_high = 7.;
    expect(f.score(), Presence::present, "True boundary timing was not a positive control");

    Fixture cubic;
    cubic.cell.center_high = 1.;
    for (std::size_t w = 0; w < cubic.words.size(); ++w)
        for (std::size_t k = 0; k < cubic.words[w].count; ++k) {
            const auto noise = alternating(k);
            cubic.put(cubic.tick(w, k, -1), noise - 32.);
            cubic.put(cubic.tick(w, k), noise);
            cubic.put(cubic.tick(w, k, 1), noise);
            cubic.put(cubic.tick(w, k, 2), noise - 32.);
        }
    // Both integer endpoints are orthogonal; cubic interpolation produces
    // a coherent interior bump. Endpoint samples cannot bound this cell.
    expect(cubic.score(), Presence::present, "Cubic interior coherence escaped cell coverage");
    cubic.cell.center_low = cubic.cell.center_high = 0.;
    expect(cubic.score(), Presence::absent, "Left cubic endpoint was not a negative control");
    cubic.cell.center_low = cubic.cell.center_high = 1.;
    expect(cubic.score(), Presence::absent, "Right cubic endpoint was not a negative control");
}

void common_frequency_envelope_covers_mismatch() {
    Fixture f;
    const double true_frequency = 2. * std::numbers::pi / (16. * 32.);
    f.points([&](std::size_t, std::size_t k) {
        return std::polar(1., true_frequency * 32. * k);
    });
    expect(f.score(), Presence::absent, "Zero-CFO point did not expose the carrier mismatch");
    f.cell.frequency_low = f.cell.frequency_high = true_frequency;
    expect(f.score(), Presence::present, "True common CFO did not recover the public words");
    f.cell.frequency_low = 0.;
    f.cell.frequency_high = 1.25 * true_frequency;
    const auto envelope = f.score();
    not_absent(envelope, "A true common CFO inside the configured cell was certified absent");
    // Its initial midpoint is deliberately mismatched enough to require a
    // subdivision. Every CFO subcell retains the same timing/clock geometry.
    require(envelope.evaluated_cells >= 2 && envelope.prepared_geometries == 1,
        "CFO-only subdivisions repeated timing/filter preparation");
    require(envelope.carrier_tables == envelope.evaluated_cells &&
        envelope.interpolation_samples > 0,
        "Common carrier preparation or numerical-work counters lost their ownership");
    require_identity_projection_reuse(envelope);
}

void six_second_support_and_clock_endpoints() {
    Fixture f;
    f.ring.assign(1u << 19, {});
    // The reference itself cannot be represented exactly as a double.
    f.reference = (std::uint64_t{1} << 54) + 8193;
    f.past_last = f.reference + 400000;
    f.cell = {-.25, .25, 32. * (1. - .001), 32. * (1. + .001)};
    for (std::size_t w = 0; w < f.words.size(); ++w)
        f.words[w].first_symbol_offset = 1000. + 8985. * w / 7.;
    // First/last public samples span 9000 symbols * 32 samples/symbol:
    // exactly six seconds at 48 kHz. Both clock endpoints expand support.
    const auto first_offset = f.words.front().first_symbol_offset;
    const auto last_offset = f.words.back().first_symbol_offset + f.words.back().symbol_offsets.back();
    require((last_offset - first_offset) * 32. == 6. * 48000.,
        "Six-second fixture lost its public aperture");
    const auto minimum = static_cast<std::uint64_t>(std::floor(
        static_cast<long double>(f.cell.center_low) +
        static_cast<long double>(first_offset) * f.cell.period_low));
    const auto maximum = static_cast<std::uint64_t>(std::floor(
        static_cast<long double>(f.cell.center_high) +
        static_cast<long double>(last_offset) * f.cell.period_high));
    const auto full = f.score();
    expect(full, Presence::absent, "Fully observed six-second zero family was not scored");
    require(full.fully_observed && full.exact_zero,
        "Six-second zero decision lacked full observation");
    require(full.required_first_tick <= f.reference + minimum - 1 &&
        full.required_past_last_tick >= f.reference + maximum + 3,
        "Clock endpoints or cubic neighbor support were omitted");
    require(full.required_first_tick > f.reference + minimum - 4 &&
        full.required_past_last_tick < f.reference + maximum + 6,
        "Integer anchor precision was lost in public support calculation");

    f.past_last = f.reference + 320003;
    const auto nominal_only = f.score();
    expect(nominal_only, Presence::pending,
        "Nominal six-second support substituted for the full clock envelope");
    require(!nominal_only.fully_observed, "A missing clock endpoint claimed full observation");
    f.past_last = full.required_first_tick + f.ring.size() + 1;
    expect(f.score(), Presence::unscored, "A stale low-clock endpoint became scored absence");
}

void resource_and_invalid_input_fail_closed() {
    auto f = off_center_signal();
    const auto limited = f.score({1, 1});
    expect(limited, Presence::unscored, "Exhausted timing work became scored absence");
    require(limited.fully_observed && limited.evaluated_cells == 1,
        "Resource-exhaustion control did not reach its bounded nonzero cell");
    expect(f.score({0, 1}), Presence::unscored, "Zero numerical budget became scored absence");
    std::stop_source stop;
    stop.request_stop();
    const auto cancelled = f.score({}, stop.get_token());
    expect(cancelled, Presence::unscored, "Cancellation became successful absence");
    require(cancelled.evaluated_cells == 0, "Pre-cancelled cell work was still scored");

    Fixture malformed;
    malformed.words[0].count = 4;
    expect(malformed.score(), Presence::unscored,
        "An individual four-symbol classic pilot was accepted as a full fragment");
    malformed.words[0].count = 0;
    expect(malformed.score(), Presence::unscored, "Missing public word was accepted");
    malformed.words[0].count = 16;
    malformed.words[0].filter_taps = 2;
    expect(malformed.score(), Presence::unscored, "Unsupported filter geometry was accepted");
    malformed.words[0].filter_taps = 1;
    malformed.words[0].known.fill({});
    expect(malformed.score(), Presence::unscored,
        "Zero-energy public template bypassed validation through zero observed history");
    malformed.words[0].known.fill(1.);
    malformed.words[0].known[0] = std::numeric_limits<double>::quiet_NaN();
    expect(malformed.score(), Presence::unscored, "Nonfinite public word became absence");
    malformed.words[0].known[0] = 1.;
    malformed.put(malformed.tick(0, 0), std::numeric_limits<double>::quiet_NaN());
    expect(malformed.score(), Presence::unscored, "Nonfinite observed input became absence");
}

void cache_bounds_cover_native_points(CoherentQuietCurveCache& cache, const RollingFixture& f) {
    for (const double fraction : {0., .5, 1.}) {
        const auto interpolate = [fraction](double low, double high) {
            return low + fraction * (high - low);
        };
        CoherentQuietCell point;
        point.center_low = point.center_high = interpolate(f.cell.center_low, f.cell.center_high);
        point.period_low = point.period_high = interpolate(f.cell.period_low, f.cell.period_high);
        point.frequency_low = point.frequency_high = interpolate(f.cell.frequency_low, f.cell.frequency_high);
        const auto actual = coherent_quiet_point_presence(f.history(), f.words, f.reference, point);
        require(actual.fully_observed, "Cache control's native point was not fully observed");
        double mean_upper = 0.;
        for (std::size_t w = 0; w < f.words.size(); ++w) {
            const auto bound = cache.upper(w, point);
            require(bound && std::isfinite(*bound) && *bound >= 0. && *bound <= 1.,
                "Prepared public fragment did not expose a finite conservative bound");
            mean_upper += *bound / f.words.size();
        }
        require(mean_upper + 1.e-12 >= actual.maximum_sampled_mean,
            "Cached common-cell bound fell below actual native point coherence");
    }
}

void rolling_public_fragment_curve_cache() {
    auto f = datapump::fast::test::make_fast_coherent_quiet_cost_fixture();
    const CoherentQuietCell radio{-150.,150.,21.99,22.01,-.001,.001};
    const auto rounded_period=std::nextafter(22.,std::numeric_limits<double>::infinity());
    require(CoherentQuietCurve::counted_operation_bound(f.words.front(),false,radio,rounded_period)==
        CoherentQuietCurve::counted_operation_bound(f.words.front(),false,radio,22.),
        "A rounded integral half-period inflated the coherent preparation work bound");
    require(CoherentQuietCurve::workspace_bound(f.words.front(),false,radio,rounded_period,2)==
        CoherentQuietCurve::workspace_bound(f.words.front(),false,radio,22.,2),
        "A rounded integral half-period inflated the coherent segment reservation");
    constexpr double future_source_extent = 2000.;
    CoherentQuietCurveCache cache(RollingFixture::period, {}, future_source_extent);
    std::uint64_t source_reference = 10000;
    const auto prepare = [&] {
        cache.prepare(f.history(), f.words, f.reference, f.cell, source_reference);
    };
    prepare();
    require(cache.progress().prepared == 8 && cache.progress().reused == 0 &&
        cache.progress().unavailable == 0, "Initial public fragments were not all prepared");

    // Advance the actual source midpoint by110 symbols. Retain old fragments
    // 1..7, append the next real fragment, and recenter every descriptor.
    // The full timing rectangle transforms with both clock endpoints.
    auto rolling = f.words;
    for (std::size_t w = 0; w + 1 < rolling.size(); ++w) rolling[w] = f.words[w + 1];
    rolling.back() = f.words.back();
    rolling.back().first_symbol_offset += 110.;
    for (auto& word : rolling) word.first_symbol_offset -= 110.;
    f.words = rolling;
    source_reference += 110;
    f.cell.center_low += 110. * f.cell.period_low;
    f.cell.center_high += 110. * f.cell.period_high;
    prepare();
    require(cache.progress().prepared == 1 && cache.progress().reused == 7 &&
        cache.progress().unavailable == 0,
        "Rolling midpoint lost the one-new/seven-retained actual public identities");
    cache_bounds_cover_native_points(cache, f);

    f.words[0].weights[10] = .5;
    prepare();
    require(cache.progress().prepared == 1 && cache.progress().reused == 7 &&
        cache.progress().unavailable == 0,
        "Changed immutable filter weights reused an old public-fragment bound");
    cache_bounds_cover_native_points(cache, f);

    // Querying a prepared cache cannot silently extend its admitted clock or
    // CFO domain. Missing optional or the neutral unit bound is fail closed.
    CoherentQuietCell outside;
    outside.center_low = outside.center_high = (f.cell.center_low + f.cell.center_high) * .5;
    outside.period_low = outside.period_high = f.period;
    outside.frequency_low = outside.frequency_high = 2. * f.cell.frequency_high;
    const auto frequency_outside = cache.upper(0, outside);
    require(!frequency_outside || *frequency_outside >= 1.,
        "Out-of-domain CFO received an invalid cached absence bound");
    outside.frequency_low = outside.frequency_high = 0.;
    outside.center_low = outside.center_high = f.cell.center_high + f.ring.size();
    const auto timing_outside = cache.upper(0, outside);
    require(!timing_outside || *timing_outside >= 1.,
        "Out-of-domain sample timing received an invalid cached absence bound");
    outside.center_low = outside.center_high = (f.cell.center_low + f.cell.center_high) * .5;
    outside.period_low = outside.period_high = f.cell.period_high * 1.001;
    const auto clock_outside = cache.upper(0, outside);
    require(!clock_outside || *clock_outside >= 1.,
        "Out-of-domain clock received an invalid cached absence bound");
    f.cell.period_low *= .999;
    f.cell.period_high *= 1.001;
    f.cell.frequency_low *= 2.;
    f.cell.frequency_high *= 2.;
    prepare();
    require(cache.progress().prepared == 8 && cache.progress().reused == 0 &&
        cache.progress().unavailable == 0,
        "Wider clock/CFO domain reused bounds prepared for a narrower family");
    cache_bounds_cover_native_points(cache, f);

    // Identical numerical descriptors do not identify the same transmitted
    // fragment. A different public source identity must prepare its own entry.
    ++source_reference;
    prepare();
    require(cache.progress().prepared == 8 && cache.progress().reused == 0 &&
        cache.progress().unavailable == 0,
        "Different actual public IDs reused numerically identical descriptors");

    const auto observed = coherent_quiet_family(f.history(), f.words, f.reference,
        f.cell, {1, 1}, {}, &cache, source_reference);
    require(observed.fully_observed && observed.required_first_tick > 0,
        "Cached history control did not establish its complete required support");
    const auto future = coherent_quiet_family({f.ring, observed.required_past_last_tick - 1},
        f.words, f.reference, f.cell, {1, 1}, {}, &cache, source_reference);
    expect(future, Presence::pending, "A cached curve credited an unobserved future sample as absence");
    require(!future.fully_observed && future.evaluated_cells == 0,
        "Future-history preflight allowed cached scalar work before full observation");
    const auto stale = coherent_quiet_family({f.ring, observed.required_first_tick + f.ring.size() + 1},
        f.words, f.reference, f.cell, {1, 1}, {}, &cache, source_reference);
    expect(stale, Presence::unscored, "A cached curve credited stale history as absence");
    require(!stale.fully_observed && stale.evaluated_cells == 0,
        "Stale-history preflight allowed cached scalar work before full observation");
}

void measured_point_never_authorizes_absence() {
    Fixture f;
    const auto zero = coherent_quiet_point_presence({f.ring, f.past_last}, f.words, f.reference, f.cell);
    expect(zero, Presence::unscored, "A measured zero point escaped as successful physical absence");
    require(!zero.has_compatible_cell_hull, "Negative point created a narrowed compatible family");
    f.points([](std::size_t, std::size_t) { return C(1.); });
    const auto signal = coherent_quiet_point_presence({f.ring, f.past_last}, f.words, f.reference, f.cell);
    expect(signal, Presence::present, "Actual positive point failed to veto absence");
    require(!signal.has_compatible_cell_hull, "Positive point narrowed the full admitted family");
}

void adjacent_shifted_knot_with_negative_block() {
    // Materially different from the earlier T=[0,1], P=32 failure: a negative
    // block and noninteger P0 place the q=1 primitive knot at n-P0/2. Each
    // side is one long-double ULP wide and has no representable midpoint.
    using L = long double;
    constexpr L period = static_cast<L>(2.72);
    constexpr L source_knot = -2.;
    constexpr L shift = period * .5L;
    constexpr L knot = source_knot - shift;
    const auto low = std::nextafter(knot, -std::numeric_limits<L>::infinity());
    const auto high = std::nextafter(knot, std::numeric_limits<L>::infinity());
    require(low < knot && knot < high && std::nextafter(low, high) == knot &&
        std::nextafter(knot, high) == high, "Shifted-knot fixture lost its adjacent representable endpoints");

    std::array<C, 256> history{};
    for (std::size_t i = 0; i < history.size(); ++i)
        history[i] = {double(static_cast<int>((17 * i + 5) % 37) - 18) / 16.,
            double(static_cast<int>((13 * i + 7) % 29) - 14) / 32.};
    constexpr std::int64_t reference = 128;
    CoherentQuietWord word;
    constexpr std::array<C, 4> known{C(1.), C(0., 1.), C(-1.), C(0., -1.)};
    for (std::size_t k = 0; k < word.count; ++k) word.known[k] = known[(3 * k) % known.size()];

    bool before_seen = false, after_seen = false;
    std::size_t primitive_reads = 0;
    const auto read = [&](L origin, L source_floor, L primitive_shift) {
        ++primitive_reads;
        require(origin < 0. && std::isfinite(source_floor) && source_floor == std::floor(source_floor) &&
            std::abs(source_floor) < 0x1p51L,
            "Sweep callback did not provide a finite bounded integer source cell");
        const auto index = reference + static_cast<std::int64_t>(source_floor);
        require(index >= 1 && index + 2 < static_cast<std::int64_t>(history.size()),
            "Shifted-knot primitive escaped its actual four-sample history");
        if (primitive_shift == shift) {
            before_seen |= source_floor == source_knot - 1.;
            after_seen |= source_floor == source_knot;
            require(source_floor == source_knot - 1. || source_floor == source_knot,
                "Shifted-knot primitive selected neither one-sided source cell");
        }
        const auto i = static_cast<std::size_t>(index);
        const auto a = history[i - 1], b = history[i], c = history[i + 1], d = history[i + 2];
        // Block-local coefficients of the canonical four-sample cubic. The
        // supplied integer chooses the side; no midpoint or epsilon is used.
        const std::array<C, 4> p{b, (c - a) / 2., a - 2.5 * b + 2. * c - d / 2.,
            1.5 * (b - c) + (d - a) / 2.};
        const auto fraction = static_cast<double>(origin + primitive_shift - source_floor);
        SweepPrimitive result;
        result.polynomial = {p[0] + fraction * (p[1] + fraction * (p[2] + fraction * p[3])),
            p[1] + fraction * (2. * p[2] + 3. * fraction * p[3]),
            p[2] + 3. * fraction * p[3], p[3]};
        for (const auto sample : {a, b, c, d})
            result.input_l1 += std::abs(L(sample.real())) + std::abs(L(sample.imag()));
        result.arithmetic_operations = 256;
        return result;
    };
    std::vector<SweepSegment> segments;
    const auto work = sweep_quiet_polynomials(word, true, period, low, high, read,
        [&](const SweepSegment& segment) { segments.push_back(segment); });
    require(work.blocks == 1 && work.segments == 2 && segments.size() == 2 &&
        segments[0].low == low && segments[0].high == knot &&
        segments[1].low == knot && segments[1].high == high,
        "Sweep dropped, merged, or left a gap in an adjacent-endpoint interval");
    require(before_seen && after_seen && work.primitive_updates == 1,
        "Sweep did not retain both closed one-sided pieces of the shifted knot");

    L maximum_cross_error = 0., maximum_energy_error = 0.;
    for (const auto& segment : segments) for (const double z : {0., 1.}) {
        const auto t = z == 0. ? segment.low : segment.high;
        C actual_cross{};
        double actual_energy = 0.;
        for (std::size_t k = 0; k < word.count; ++k) {
            const auto q = 2 * static_cast<int>(word.symbol_offsets[k]) -
                static_cast<int>(word.symbol_offsets.back());
            const auto time = t + L(q) * period * .5L;
            const auto source_floor = std::floor(time);
            require(std::isfinite(source_floor) && std::abs(source_floor) < 0x1p51L,
                "Canonical point oracle exceeded its bounded native coordinate");
            const auto index = reference + static_cast<std::int64_t>(source_floor);
            require(index >= 1 && index + 2 < static_cast<std::int64_t>(history.size()),
                "Canonical point oracle lacked its actual four samples");
            const auto sample = cubic_history_point(history, static_cast<std::uint64_t>(index),
                static_cast<double>(time - source_floor));
            actual_cross += std::conj(word.known[k]) * sample;
            actual_energy += std::norm(sample);
        }
        C cross{};
        for (std::size_t i = segment.cross.size(); i-- > 0;) cross = cross * z + segment.cross[i];
        double energy = 0.;
        for (std::size_t i = segment.energy.size(); i-- > 0;) energy = energy * z + segment.energy[i];
        const L cross_error = std::abs(cross - actual_cross);
        const L energy_error = std::abs(energy - actual_energy);
        maximum_cross_error = std::max(maximum_cross_error, cross_error);
        maximum_energy_error = std::max(maximum_energy_error, energy_error);
        // Existing 1024-epsilon engineering roundoff scale, generously
        // amplified for the sixteen-symbol sums. This is no decision gate.
        const auto allowance = 16.L * 1024 * std::numeric_limits<double>::epsilon() *
            (1.L + segment.input_metric + std::abs(actual_cross) + actual_energy);
        require(std::isfinite(cross_error) && cross_error <= allowance,
            "Swept endpoint cross disagreed with canonical cubic_history_point");
        require(std::isfinite(energy_error) && energy_error <= allowance,
            "Swept endpoint energy disagreed with canonical cubic_history_point");
    }
    std::cout << "Fast shifted-knot regression: negative_block=1 nominal_period=2.72"
        << " adjacent_long_double_endpoints=1 primitive_reads=" << primitive_reads
        << " segments=" << work.segments << " maximum_cross_error=" << double(maximum_cross_error)
        << " maximum_energy_error=" << double(maximum_energy_error) << '\n';
}

void complete_partition_required_for_timing_receipt() {
    using Receipt = CoherentQuietTimingReceipt;
    auto f = off_center_signal();
    auto point_cell = f.cell;
    point_cell.center_low = point_cell.center_high = 6.25;
    const auto point = coherent_quiet_point_presence({f.ring, f.past_last}, f.words, f.reference, point_cell);
    require(point.fully_observed && point.has_nonabsence_point &&
        point.presence == Presence::unscored && point.maximum_sampled_mean > .30 &&
        point.maximum_sampled_mean < .64 && !point.has_compatible_cell_hull,
        "Timing-receipt control did not obtain an actual weak nonabsence point");
    const auto capped = f.score({1, 1});
    require(capped.fully_observed && capped.family_partition_complete && capped.has_compatible_cell_hull &&
        capped.evaluated_cells == 1 && capped.reason == "public timing work bound exhausted",
        "Capped family did not retain every unvisited cell in a complete partition");
    require(coherent_quiet_timing_receipt(capped, point) == Receipt::compatible,
        "Complete capped family rejected its actual retained nonabsence point");

    // Explicit metadata inference-boundary control. This does not reproduce
    // a late numerical fault: it asks whether a plausible PARTIAL hull can
    // incorrectly authorize transport after such a fault invalidates coverage.
    auto partial = capped;
    partial.family_partition_complete = false;
    require(coherent_quiet_timing_receipt(partial, point) == Receipt::unscored,
        "Partial family hull authorized a fresh weak timing receipt");
    require(coherent_quiet_timing_receipt(capped, point, true) == Receipt::unscored,
        "Cancellation authorized timing transport from otherwise valid evidence");

    Fixture quiet;
    const auto negative_family = quiet.score();
    const auto negative_point = coherent_quiet_point_presence(
        {quiet.ring, quiet.past_last}, quiet.words, quiet.reference, quiet.cell);
    require(negative_family.presence == Presence::absent && negative_family.fully_observed &&
        negative_family.family_partition_complete && !negative_point.has_nonabsence_point,
        "Negative timing-receipt controls did not retain their actual evidence types");
    // Deliberately combine contradictory evidence from the two controls to
    // test inference, not to claim that one received history produced both.
    require(coherent_quiet_timing_receipt(negative_family, point) == Receipt::contradiction,
        "Complete all-negative family ignored actual nonabsence evidence");
    require(coherent_quiet_timing_receipt(negative_family, negative_point) == Receipt::unscored,
        "All-negative evidence without a nonabsence point created a timing receipt");

    auto excluding = capped;
    excluding.compatible_cell_hull.center_high = 6.;
    require(coherent_quiet_timing_receipt(excluding, point) == Receipt::contradiction,
        "A complete family hull excluded its checked point without contradiction");
    require(coherent_quiet_timing_receipt(point, point) == Receipt::unscored,
        "Point-only evidence without a full family hull authorized timing transport");
    std::cout << "Fast timing-receipt inference boundary: actual_weak_point=1 actual_capped_family=1"
        << " synthetic_partial_metadata=1 numerical_fault_reproduced=0\n";
}

}

int main() {
    try {
        observed_zero_and_missing_history();
        overlapping_filter_observations_are_shared();
        observed_zero_curve_support();
        common_signal_and_fragment_vetoes();
        held_lock_confidence_checks_chronology_and_restarts();
        held_lock_confidence_distinguishes_matched_power();
        shared_timing_avoids_independent_word_overfit();
        shared_clock_avoids_independent_word_overfit();
        complementary_fixed_projections_preserve_presence();
        entire_cell_and_cubic_interior_are_covered();
        common_frequency_envelope_covers_mismatch();
        six_second_support_and_clock_endpoints();
        resource_and_invalid_input_fail_closed();
        rolling_public_fragment_curve_cache();
        measured_point_never_authorizes_absence();
        adjacent_shifted_knot_with_negative_block();
        complete_partition_required_for_timing_receipt();
        std::cout << "Fast coherent quiet helper contract passed: " << assertions << " assertions\n";
    } catch (const std::exception& error) {
        std::cerr << "Fast coherent quiet helper contract failed after " << assertions
                  << " assertions: " << error.what() << '\n';
        return 1;
    }
}
