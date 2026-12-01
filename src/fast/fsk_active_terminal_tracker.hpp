#pragma once

#include "fsk_active_binary_transition.hpp"
#include "fsk_active_completion.hpp"
#include "fsk_active_quaternary_transition.hpp"
#include "fsk_active_terminal_probe.hpp"
#include "fsk_noise_tail_match.hpp"
#include "fsk_schedule.hpp"
#include "ssb_acquisition_workers.hpp"
#include "ssb_quiet.hpp"

#include <array>
#include <complex>
#include <cstdint>
#include <memory>
#include <optional>
#include <stop_token>
#include <vector>

namespace datapump::fast::fsk::active {

struct StreamTerminal;

struct SameBandTerminalConfig {
    std::uint32_t sample_rate=48000;
    long double payload_amplitude=.4L;
    std::uint64_t maximum_path_samples{};
    long double clock_ppm{};
    // Center and half-span of each tone's constant frequency offset over
    // the current paired groups. The half-span includes capture clock
    // frequency uncertainty. Unmodeled phase motion remains disturbance.
    double carrier_offset_hz{},carrier_error_hz{};
    // Independent residual allowance in centered native samples, ADDITIVE
    // to the actual measured off-tone and independent held-out mismatch.
    // Bounds on unseen coherent changes cannot come from a fitted residual.
    std::optional<long double> extra_disturbance_rms_upper;
    // L2 change of the unit-emission filtered transfer coefficients
    // across the evaluated apertures. No bound is borrowed from old DATA.
    long double transfer_variation{};
    // Add the known sampled marker leakage for a declared causal L1 path
    // bound. If absent, the extra disturbance bound already covers leakage.
    std::optional<long double> marker_path_l1_upper;
    unsigned tone_count=4;
    // Only the full public receiver supplies earlier live pilot words.
    bool binary_causal_calibration=false;
    unsigned calibration_prefix_slots{};
};

class SameBandTerminal {
public:
    explicit SameBandTerminal(SameBandTerminalConfig);
    TerminalObservation observe(const StreamTerminal&,std::stop_token={});
    void interrupt() noexcept;
    // Set before scoring a newly verified closing word. The independent
    // acoustic sample-ratio proposal used by broadband folding is retained.
    void set_carrier_center(double hertz) noexcept;
    std::size_t workspace_bytes() const noexcept;
    unsigned worker_budget() const noexcept;
    unsigned started_helpers() const;

private:
    struct Key {
        std::uint64_t group,first,last;
        bool operator==(const Key&) const = default;
    };
    enum class Signature { waiting, missing, present };
    using SignedWindows=std::array<std::array<TerminalProbeWindow,4>,2>;
    static constexpr auto maximum_data_apertures=4*active_group_symbols;
    struct CellProof {
        long double margin{};
        std::array<std::uint8_t,maximum_data_apertures> explained{};
    };

    std::optional<MarkerWindow> boundary(const Key&,std::uint64_t symbol) const;
    bool prepare_band(const StreamTerminal&,std::uint64_t first,std::uint64_t past,
        std::uint64_t phase_reference,std::stop_token);
    std::optional<TerminalToneObservation> tones(TerminalProbeWindow,
        std::uint64_t phase_reference,std::stop_token,std::span<const float> filtered={},
        long double additional_disturbance=0.L) const;
    std::optional<TerminalToneObservation> signed_tones(const StreamTerminal&,TerminalProbeWindow,
        std::uint64_t phase_reference,std::stop_token);
    std::optional<TerminalProbeWindow> tone_run(const Key&,std::uint64_t first,std::uint64_t past) const;
    std::optional<TerminalProbeWindow> steady_sign(const Key&,std::uint64_t symbol,TerminalProbeWindow) const;
    bool broadband(const StreamTerminal&,const Key&,std::uint64_t symbol,std::stop_token,
        unsigned repetitions=1);
    Signature signature(const StreamTerminal&,const Key&,std::stop_token);
    std::optional<long double> exclude_unit(const StreamTerminal&,const Key&,std::uint64_t first_symbol,
        std::stop_token);
    std::optional<long double> binary_causal_margin(const StreamTerminal&,const Key&,std::uint64_t,
        const SignedWindows&,bool short_compatible,long double margin,std::stop_token);
    std::optional<long double> quaternary_causal_margin(const StreamTerminal&,
        const SignedWindows&,std::span<const TerminalProbeWindow>,std::stop_token);
    void prepare_workers();

    SameBandTerminalConfig config_;
    double carrier_center_hz_;
    TerminalNoiseMatcher matcher_;
    detail::SsbQuietRun ledger_;
    std::vector<float> filtered_;
    std::vector<float> signed_samples_;
    std::vector<float> marker_stack_;
    std::vector<TerminalToneBasisRow> basis_;
    std::vector<std::complex<double>> credited_;
    std::vector<Key> cells_;
    std::vector<CellProof> cell_proofs_;
    std::unique_ptr<detail::SsbWorkPool> workers_;
    std::size_t worker_stack_bytes_{};
    bool workers_resolved_{};
    std::uint64_t band_first_{};
    long double nominal_marker_leakage_{};
    long double signed_marker_leakage_{};
    std::optional<Key> key_;
    std::optional<Key> signed_cell_;
    std::optional<calibration::BinaryTransitionFit> binary_pilot_,binary_previous_pilot_;
    std::optional<calibration::QuaternaryTransitionFit> quaternary_pilot_;
    Signature signature_{Signature::waiting};
    std::uint64_t unit_{};
    TerminalObservation result_;
};

} // namespace datapump::fast::fsk::active
