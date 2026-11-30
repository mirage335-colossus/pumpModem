#include "fsk_spectrum.hpp"
#include <algorithm>
#include <bit>
#include <cmath>

namespace datapump::fast::detail {
namespace {
namespace fft=modem::detail::search_fft;
constexpr std::size_t maximum_transform_size=65536;

std::size_t checked_count(const Profile& p,const FskCompatibility& receipt) {
    validate(p);
    if(p.modulation!=ModulationFamily::fsk||!receipt.admitted)
        throw Error("Fast FSK spectrum requires an admitted FSK profile");
    const auto expected=static_cast<std::size_t>(fsk::symbol_samples_rounded(p.sample_rate));
    if(receipt.full_count!=expected||receipt.full_count<2||
       receipt.full_count>maximum_transform_size/2||receipt.core_count<2||
       receipt.core_first>receipt.full_count||
       receipt.core_count>receipt.full_count-receipt.core_first)
        throw Error("Fast FSK spectrum core does not match its fixed public geometry");
    return receipt.full_count;
}
void cancelled(std::stop_token stop) {
    if(stop.stop_requested())throw Error("Fast FSK spectrum preparation cancelled");
}
}

FskSpectrumPlan::FskSpectrumPlan(const Profile& p,const FskCompatibility& receipt,std::stop_token stop):
    full_count_(checked_count(p,receipt)),core_first_(receipt.core_first),core_count_(receipt.core_count),
    transform_size_(std::bit_ceil(2*full_count_)),
    bin_hz_(static_cast<double>(p.sample_rate)/transform_size_),
    power_scale_(1./(static_cast<double>(core_count_)*core_count_)),fft_(transform_size_,stop) {}

void FskSpectrumPlan::prepare(FskSpectrumScratch& scratch,std::stop_token stop) const {
    cancelled(stop);
    if(scratch.transform_.size()==transform_size_&&scratch.powers_.size()==positive_bin_count())return;
    if(!scratch.transform_.empty()||!scratch.powers_.empty())
        throw Error("Fast FSK spectrum scratch belongs to another transform geometry");
    // Temporary owners give preparation a strong exception guarantee. A
    // geometry change requires a new owner rather than uncharged hot-path growth.
    std::vector<std::complex<double>> transform(transform_size_);
    std::vector<double> powers(positive_bin_count());
    cancelled(stop);
    const auto allocated=sizeof(FskSpectrumScratch)+transform.capacity()*sizeof(std::complex<double>)+
        powers.capacity()*sizeof(double);
    if(allocated>workspace_bound())
        throw Error("Fast FSK spectrum allocation exceeds its workspace bound");
    scratch.transform_=std::move(transform);
    scratch.powers_=std::move(powers);
}

std::optional<std::span<const double>> FskSpectrumPlan::analyze(std::span<const float> window,
    FskSpectrumScratch& scratch,std::stop_token stop) const {
    if(window.size()!=full_count_||scratch.transform_.size()!=transform_size_||
       scratch.powers_.size()!=positive_bin_count()||scratch.workspace_bytes()>workspace_bound())
        throw Error("Fast FSK spectrum input or scratch does not match its fixed geometry");
    if(stop.stop_requested())return {};
    const auto core_past=core_first_+core_count_;
    for(std::size_t i=0;i<full_count_;++i) {
        if((i&1023U)==0&&stop.stop_requested())return {};
        const auto value=window[i];
        if(!std::isfinite(value))throw Error("Non-finite Fast FSK spectrum input sample");
        scratch.transform_[i]=i>=core_first_&&i<core_past?
            std::complex<double>{value,0.}:std::complex<double>{};
    }
    std::fill(scratch.transform_.begin()+static_cast<std::ptrdiff_t>(full_count_),scratch.transform_.end(),
        std::complex<double>{});
    try {
        fft::fft_prefix(scratch.transform_,false,fft_,positive_bin_count(),stop);
    } catch(const Error&) {
        if(stop.stop_requested())return {};
        throw;
    }
    for(std::size_t bin=0;bin<positive_bin_count();++bin) {
        if((bin&1023U)==0&&stop.stop_requested())return {};
        const auto value=scratch.transform_[bin];
        const auto power=std::norm(value)*power_scale_;
        if(!std::isfinite(value.real())||!std::isfinite(value.imag())||!std::isfinite(power))
            throw Error("Non-finite Fast FSK spectrum output");
        scratch.powers_[bin]=power;
    }
    if(stop.stop_requested())return {};
    return std::span<const double>(scratch.powers_);
}

std::size_t FskSpectrumScratch::workspace_bytes() const noexcept {
    return sizeof(*this)+transform_.capacity()*sizeof(std::complex<double>)+powers_.capacity()*sizeof(double);
}
std::size_t FskSpectrumPlan::workspace_bound() const noexcept {
    return sizeof(FskSpectrumScratch)+transform_size_*sizeof(std::complex<double>)+positive_bin_count()*sizeof(double);
}
std::size_t FskSpectrumPlan::workspace_bytes() const noexcept {return sizeof(*this)+fft_.working_bytes();}

} // namespace datapump::fast::detail
