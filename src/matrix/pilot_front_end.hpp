#pragma once

#include "pilot_tuner.hpp"
#include "receive_if.hpp"

#include <optional>

namespace datapump::matrix::detail {

// The simulated radio keeps a wider complex scene than the selected IF.
// Tune first, then filter each component of the noisy mixture. Only this
// output reaches the pilot detector, DATA scorer and display. Oscillator
// commands never reprocess earlier samples or reset the channel renderer.
class PilotFrontEnd {
    PilotTuner tuner_;
    const double rate_;
    std::optional<ReceiveIf> ssb_;
    std::vector<float> filter_;
    std::vector<Sample> history_;
    std::size_t next_ = 0;
    std::complex<double> phase_{1.,0.};
public:
    PilotFrontEnd(const Profile& p, double radius, SsbFilter filter = SsbFilter::off)
        : tuner_(p,radius,false), rate_(p.iq_rate()), filter_(filter == SsbFilter::off ? p.iq_rate()/125+1 : 0),
          history_(2*filter_.size()) {
        // A selected radio filter replaces the baseline IF. The pilot
        // detector and DATA stream must both see its attenuated edges.
        if (filter != SsbFilter::off) {
            ssb_.emplace(p.iq_rate(), filter);
            return;
        }
        // Symmetric 8 ms Blackman low pass. The causal delay is 4 ms.
        // Pass both pilot bands and Auxiliary when centered, with a
        // transition outside the ordinary Helper-capable audio band.
        const auto half = int(filter_.size()/2);
        double sum = 0.;
        for (int i = -half; i <= half; ++i) {
            const double x = std::numbers::pi * i;
            const auto sinc = i ? std::sin(3500.*x/rate_)/x : 3500./rate_;
            const auto tap = sinc * (.42 + .5*std::cos(x/half) + .08*std::cos(2*x/half));
            filter_[i+half] = float(tap);
            sum += tap;
        }
        for (auto& tap : filter_) tap /= float(sum);
    }
    std::size_t working_bytes() const {
        return sizeof(*this) + tuner_.working_bytes() + filter_.capacity()*sizeof(float)
            + history_.capacity()*sizeof(Sample)
            + (ssb_ ? ReceiveIf::workspace_bytes(int(rate_)) - sizeof(ReceiveIf) : 0);
    }
    const HelperTuningReport& report() const { return tuner_.report(); }
    void select_dial(double hz) { tuner_.select_dial(hz); }
    void process(std::span<Sample> samples, std::stop_token stop) {
        const auto n = filter_.size();
        while (!samples.empty() && !stop.stop_requested()) {
            const auto packet = samples.first(std::min(tuner_.remaining(), samples.size()));
            const auto step = std::polar(1., -2*std::numbers::pi*tuner_.offset_hz()/rate_);
            for (auto& z : packet) {
                z *= Sample(phase_);
                phase_ *= step;
                if (ssb_) continue;
                history_[next_] = history_[next_+n] = z;
                if (++next_ == n) next_ = 0;
                const auto* input = history_.data()+next_;
                Sample sum = input[n/2] * filter_[n/2];
                for (std::size_t i=0; i<n/2; ++i)
                    sum += (input[i] + input[n-1-i]) * filter_[i];
                z = sum;
            }
            if (ssb_) ssb_->process(packet,stop);
            tuner_.observe(packet,stop);
            samples = samples.subspan(packet.size());
        }
    }
};

} // namespace datapump::matrix::detail
