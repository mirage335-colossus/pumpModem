#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <span>
#include <vector>

namespace datapump::fast::acoustic_ofdm {

// Short, forward-only physical evidence for square-QAM carrier grids.
// The fourth phase of an adjacent same-carrier product removes the four
// QPSK rotations regardless of the transmitted labels or the fixed channel.
// Local frequency groups tolerate delay and clock slope across the band.
// Require distributed agreement so narrow lines cannot establish this lock.
class OfdmGridLock {
public:
    explicit OfdmGridLock(std::size_t tones) : previous_(tones) {}

    double offset(std::size_t samples) const {
        return static_cast<double>(phase_ * samples) / phase_count;
    }

    void reset() {
        phase_ = count_ = matched_ = misses_ = 0;
        locked_ = false;
    }

    bool observe(std::span<const std::complex<double>> bins, double floor) {
        if (count_) {
            if (matches(bins, floor)) {
                matched_ = std::min(matched_ + 1, 2U);
                if (matched_ == 2) locked_ = true;
                misses_ = 0;
            } else {
                ++misses_;
            }
        }
        if ((locked_ && misses_ >= 3) || (!locked_ && count_ == 3)) {
            locked_ = false;
            phase_ = (phase_ + 1) % phase_count;
            count_ = matched_ = misses_ = 0;
        } else {
            count_ = std::min(count_ + 1, 3U);
            std::ranges::copy(bins, previous_.begin());
        }
        return locked_;
    }

    std::size_t workspace_bytes() const { return previous_.capacity()*sizeof(previous_.front()); }

private:
    static constexpr unsigned phase_count = 8;
    static constexpr std::size_t groups = 8;

    bool matches(std::span<const std::complex<double>> bins, double floor) const {
        std::array<std::complex<double>, groups> moment{};
        std::array<std::complex<double>, groups> first_moment{};
        std::array<unsigned, groups> used{};
        for(std::size_t i=0;i<bins.size();++i) {
            const auto power=std::norm(bins[i]);
            const auto previous_power=std::norm(previous_[i]);
            if(power<floor||previous_power<floor)continue;
            const auto group=i*groups/bins.size();
            auto phasor=bins[i]*std::conj(previous_[i])/std::sqrt(power*previous_power);
            first_moment[group]+=phasor;
            phasor*=phasor;
            phasor*=phasor;
            moment[group]+=phasor;
            ++used[group];
        }
        double statistic=0;
        unsigned supported=0, phase_consistent=0;
        for(std::size_t i=0;i<groups;++i) {
            if(used[i]<6)continue;
            const auto fourth=std::norm(moment[i])/used[i];
            const auto first=std::norm(first_moment[i])/used[i];
            const auto concentration=std::max(0.,fourth-first);
            statistic+=concentration;
            ++supported;
            phase_consistent+=concentration>3.;
        }
        // A group of independent uniform phases has mean concentration 1.
        // Summing gives an approximate gamma statistic in that null model.
        // Repeated observations and multiple groups add protection against
        // the dependence introduced by filtering short capture windows.
        return phase_consistent>=4&&statistic>supported+5*std::sqrt(supported)+8;
    }

    std::vector<std::complex<double>> previous_;
    unsigned phase_=0,count_=0,matched_=0,misses_=0;
    bool locked_=false;
};

}
