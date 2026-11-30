#pragma once

#include "coherent_quiet.hpp"
#include "datapump/types.hpp"

#include <array>
#include <complex>
#include <memory>
#include <span>
#include <stop_token>

namespace datapump::fast::detail {
class SsbWorkPool;

class CoherentQuietCurveInputUnavailable:public Error {
public:
    using Error::Error;
};
class CoherentQuietCurveCapacityUnavailable:public Error {
public:
    using Error::Error;
};
inline constexpr std::size_t coherent_quiet_preparation_operation_limit=500'000'000;
struct CoherentQuietCurveSupport {
    std::uint64_t first=0,past_last=0;
};

struct CoherentQuietCurveInterval {
    long double low=0,high=0,q=1,n_lower=0;
    long double nominal_q=1,native_error=0;
};
struct CoherentQuietCurveCheck {
    long double low=0,high=0;
    std::array<std::complex<double>,4> cross{};
    std::array<double,7> energy{};
    long double input_metric=0,coefficient_error=0;
};
struct CoherentQuietCurveDiagnostics {
    // Reserved retained-plus-peak construction storage, including polynomial
    // scratch. Shared pool/stacks are charged separately by the owner.
    std::size_t observable_segments=0,tap_terms=0,workspace_bytes=0;
    std::size_t retained_bytes=0,temporary_bytes=0;
    std::size_t blocks=0,primitive_rebuilds=0,primitive_updates=0,symbol_updates=0,arithmetic_operations=0;
    long double maximum_coefficient_majorant=0;
    // Read-only breakdown for the retained-boundary clock-locality check.
    long double nominal_period=0,delta_period=0,global_derivative=0,clock_error=0,phase_error=0;
};

// Prepared bounds on the complete native cubic family. Construction borrows
// observed history and an optional existing numerical pool only until return.
// The shared receiver owner remains responsible for pool and thread stacks.
class CoherentQuietCurve {
public:
    CoherentQuietCurve(CoherentQuietHistory,CoherentQuietWord,bool raw,
        std::uint64_t reference,CoherentQuietCell initial,double nominal_period,
        std::shared_ptr<SsbWorkPool> workers={},std::stop_token stop={});
    ~CoherentQuietCurve();
    CoherentQuietCurve(CoherentQuietCurve&&) noexcept;
    CoherentQuietCurve& operator=(CoherentQuietCurve&&) noexcept;
    CoherentQuietCurve(const CoherentQuietCurve&)=delete;
    CoherentQuietCurve& operator=(const CoherentQuietCurve&)=delete;
    long double query(long double low,long double high) const;
    long double low() const noexcept;
    long double high() const noexcept;
    std::span<const CoherentQuietCurveInterval> intervals() const noexcept;
    std::span<const CoherentQuietCurveCheck> checks() const noexcept;
    const CoherentQuietCurveDiagnostics& diagnostics() const noexcept;
    // Geometry-only peak lease before construction; includes the capped flat
    // parallel buffer even for lanes=1, conservatively covering serial use.
    static std::size_t workspace_bound(CoherentQuietWord,bool raw,CoherentQuietCell,
        double nominal_period,unsigned lanes=1);
    // Conservative bound on the existing counted sparse-sweep arithmetic.
    // Derivative scanning, normalization, sorting and allocation are outside
    // this engineering counter; it is not a complete CPU-time certificate.
    static std::size_t counted_operation_bound(CoherentQuietWord,bool raw,CoherentQuietCell,
        double nominal_period);
    static CoherentQuietCurveSupport required_support(CoherentQuietWord,bool raw,
        std::uint64_t reference,CoherentQuietCell,double nominal_period);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::fast::detail
