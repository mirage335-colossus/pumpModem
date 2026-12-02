#pragma once

#include "datapump/fast/modem.hpp"
#include "sync_keystream.hpp"

namespace datapump::fast::fsk {
namespace parallel {class Transmitter;}

class Transmitter {
public:
    Transmitter(Profile,IntervalReader,SymbolObserver={},std::optional<detail::WaveformContext> context={});
    ~Transmitter();
    Transmitter(Transmitter&&) noexcept;
    Transmitter& operator=(Transmitter&&) noexcept;
    Transmitter(const Transmitter&)=delete;
    Transmitter& operator=(const Transmitter&)=delete;
    std::size_t read(std::span<float>);
    std::size_t read_analytic(std::span<std::complex<float>>);
    bool finished() const;
    std::uint64_t samples_generated() const;
    std::size_t workspace_bytes() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::unique_ptr<parallel::Transmitter> parallel_;
};

} // namespace datapump::fast::fsk
