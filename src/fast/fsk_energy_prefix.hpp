#pragma once
#include "datapump/fast/profile.hpp"
#include <algorithm>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::fast::detail {
// Shared raw-energy enclosure for timing windows. It neither classifies
// absence nor estimates a noise distribution.
class FskEnergyPrefix {
public:
    struct Energy {long double lower=0,upper=0;};
    bool prepare(std::span<const float> input,std::uint64_t input_first,std::stop_token stop={}) {
        ready_=false;first_=input_first;
        if(!environment_supported())
            throw Error("Fast FSK energy bounds require round-to-nearest arithmetic, gradual underflow and full precision");
        if(input.size()==std::numeric_limits<std::size_t>::max()||
           input.size()>std::numeric_limits<std::uint64_t>::max()-input_first)
            throw Error("Fast FSK energy prefix exceeds its bounded input range");
        lower_.assign(input.size()+1,0.L);upper_.assign(input.size()+1,0.L);
        for(std::size_t i=0;i<input.size();++i) {
            if(i%256==0&&stop.stop_requested())return false;
            if(!std::isfinite(input[i]))throw Error("Non-finite Fast FSK energy input");
            // A binary32 square needs at most48 significand bits. Both native
            // and Wasm long double have at least binary64 precision.
            static_assert(std::numeric_limits<float>::radix==2&&std::numeric_limits<float>::digits<=24);
            static_assert(std::numeric_limits<long double>::radix==2&&std::numeric_limits<long double>::digits>=48);
            static_assert(std::numeric_limits<long double>::max_exponent>=2*std::numeric_limits<float>::max_exponent);
            static_assert(std::numeric_limits<long double>::min_exponent-1<=
                2*(std::numeric_limits<float>::min_exponent-std::numeric_limits<float>::digits));
            const auto value=static_cast<long double>(input[i])*input[i];
            if(value==0&&upper_[i]==0)continue;
            lower_[i+1]=std::max(0.L,std::nextafter(lower_[i]+value,
                -std::numeric_limits<long double>::infinity()));
            upper_[i+1]=std::nextafter(upper_[i]+value,std::numeric_limits<long double>::infinity());
        }
        ready_=!stop.stop_requested();return ready_;
    }
    std::optional<Energy> energy(std::uint64_t first,std::uint64_t past) const noexcept {
        if(!ready_||!environment_supported()||first<first_||past<first)return {};
        const auto begin=first-first_,end=past-first_;
        if(end>=lower_.size())return {};
        if(begin==end||upper_[static_cast<std::size_t>(end)]==0)return Energy{};
        const auto lo=lower_[static_cast<std::size_t>(end)]-upper_[static_cast<std::size_t>(begin)];
        const auto hi=upper_[static_cast<std::size_t>(end)]-lower_[static_cast<std::size_t>(begin)];
        return Energy{std::max(0.L,std::nextafter(lo,-std::numeric_limits<long double>::infinity())),
            std::max(0.L,std::nextafter(hi,std::numeric_limits<long double>::infinity()))};
    }
    std::size_t workspace_bytes() const noexcept {
        return sizeof(*this)+(lower_.capacity()+upper_.capacity())*sizeof(long double);
    }
private:
    static bool environment_supported() noexcept {
        if(std::fegetround()!=FE_TONEAREST ||
           std::numeric_limits<long double>::has_denorm!=std::denorm_present)return false;
        // Type traits alone do not detect active flush/denormals-are-zero or
        // reduced x87 precision. Volatile operands exercise the actual type;
        // these checks neither change its mode nor substitute double arithmetic.
        volatile long double tiny=std::numeric_limits<long double>::denorm_min();
        volatile long double twice=tiny+tiny;
        if(!(tiny>0&&twice>tiny))return false;
        volatile long double one=1;
        volatile long double epsilon=std::numeric_limits<long double>::epsilon();
        volatile long double incremented=one+epsilon;
        volatile long double difference=incremented-one;
        return incremented>one&&difference==epsilon;
    }
    std::vector<long double> lower_,upper_;
    std::uint64_t first_=0;
    bool ready_=false;
};
} // namespace datapump::fast::detail
