#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/device.hpp"

#include "datapump/audio.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::virtual_radio {
namespace {
constexpr std::size_t queue_blocks = 8;
constexpr std::size_t hilbert_taps = 129;

std::array<double, hilbert_taps> hilbert_coefficients() {
    std::array<double, hilbert_taps> coefficients{};
    constexpr auto middle = static_cast<long>(hilbert_taps / 2);
    for (std::size_t i = 0; i < hilbert_taps; ++i) {
        const auto k = static_cast<long>(i) - middle;
        if (k == 0 || k % 2 == 0) continue;
        const auto index = static_cast<double>(i);
        const auto center = static_cast<double>(k);
        const double window = 0.42 - 0.5 * std::cos(2 * std::numbers::pi * index / (hilbert_taps - 1)) +
                              0.08 * std::cos(4 * std::numbers::pi * index / (hilbert_taps - 1));
        coefficients[i] = 2.0 / (std::numbers::pi * center) * window;
    }
    return coefficients;
}

class IfDemodulator {
public:
    Samples process(const Samples& input) {
        Samples output{};
        constexpr double omega = 2.0 * std::numbers::pi * 12000.0 / sample_rate;
        for (std::size_t n = 0; n < input.size(); ++n) {
            delay_[position_] = std::isfinite(input[n]) ? input[n] : 0.f;
            double quadrature = 0;
            for (std::size_t tap = 0; tap < hilbert_taps; ++tap) {
                const auto index = (position_ + hilbert_taps - tap) % hilbert_taps;
                quadrature += coefficients_[tap] * delay_[index];
            }
            const auto aligned = delay_[(position_ + hilbert_taps - hilbert_taps / 2) % hilbert_taps];
            const double phase = omega * static_cast<double>(phase_index_);
            // Select the positive USB half of the IF and translate its carrier
            // to zero. A bounded one-pole low pass removes the image band.
            const double i = aligned * std::cos(phase) + quadrature * std::sin(phase);
            const double q = quadrature * std::cos(phase) - aligned * std::sin(phase);
            constexpr double alpha = 0.67;
            low_i_ += alpha * (i - low_i_);
            low_q_ += alpha * (q - low_q_);
            output[n] = static_cast<float>(std::clamp(low_i_, -1.0, 1.0));
            phase_index_ = (phase_index_ + 1) % sample_rate;
            position_ = (position_ + 1) % hilbert_taps;
        }
        return output;
    }

private:
    std::array<double, hilbert_taps> coefficients_ = hilbert_coefficients();
    std::array<double, hilbert_taps> delay_{};
    std::size_t position_ = 0;
    std::uint64_t phase_index_ = 0;
    double low_i_ = 0, low_q_ = 0;
};

class AudioDecimator {
public:
    unsigned rate = 0;
    void configure(unsigned factor) {
        if (rate == factor) return;
        rate = factor;
        double sum = 0;
        const double cutoff = 0.48 / static_cast<double>(factor);
        for (std::size_t i = 0; i < coefficients_.size(); ++i) {
            const auto displacement = static_cast<double>(i) - static_cast<double>(coefficients_.size() / 2);
            const double argument = 2 * cutoff * displacement;
            const double sinc = std::abs(argument) < 1e-12 ? 1.0 :
                std::sin(std::numbers::pi * argument) / (std::numbers::pi * argument);
            const double window = 0.42 - 0.5 * std::cos(2 * std::numbers::pi * static_cast<double>(i) /
                                static_cast<double>(coefficients_.size() - 1)) +
                                  0.08 * std::cos(4 * std::numbers::pi * static_cast<double>(i) /
                                static_cast<double>(coefficients_.size() - 1));
            coefficients_[i] = 2 * cutoff * sinc * window;
            sum += coefficients_[i];
        }
        if (std::abs(sum) > 1e-12)
            for (auto& coefficient : coefficients_) coefficient /= sum;
    }

    void push(float input) {
        history_[position_] = std::isfinite(input) ? input : 0.f;
        position_ = (position_ + 1) % history_.size();
    }

    float sample() const {
        double output = 0;
        for (std::size_t tap = 0; tap < coefficients_.size(); ++tap)
            output += coefficients_[tap] * history_[(position_ + history_.size() - 1 - tap) % history_.size()];
        return static_cast<float>(std::clamp(output, -1.0, 1.0));
    }

private:
    std::array<double, 129> coefficients_{};
    std::array<float, 129> history_{};
    std::size_t position_ = 0;
};
}

Speaker::Speaker(std::string device) : device_(std::move(device)) {
    if (device_.empty() || device_ == device_id || device_.starts_with("plughw:"))
        throw std::invalid_argument("Choose an enumerated local speaker or headphone output.");
    const auto devices = audio::devices();
    if (std::ranges::none_of(devices, [&](const auto& item) { return item.id == device_; }))
        throw std::invalid_argument("The selected local speaker output is unavailable.");
    worker_ = std::jthread([this](std::stop_token stop) { run(stop); });
}

Speaker::~Speaker() {
    worker_.request_stop();
    ready_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void Speaker::push(const Samples& samples, const Radio& radio, unsigned speed) {
    speed_.store(speed, std::memory_order_relaxed);
    if (speed != 1 && speed != 2 && speed != 6) {
        ready_.notify_one();
        return;
    }
    Samples rendered = samples;
    if (radio.rx_mode == Mode::if12) {
        // The IF mixer and ordinary receiver both use 12 kHz USB. This tap
        // produces the corresponding audible AF without changing station PCM.
        static thread_local IfDemodulator demodulator;
        rendered = demodulator.process(samples);
    }
    {
        std::lock_guard lock(mutex_);
        if (queue_.size() == queue_blocks) queue_.pop_front();
        queue_.push_back(std::move(rendered));
    }
    speed_.store(speed, std::memory_order_relaxed);
    ready_.notify_one();
}

void Speaker::run(std::stop_token stop) {
    try {
        // Keep the local device at 48 kHz. A fixed anti-alias low pass before
        // stride selection keeps accelerated listening within its passband.
        std::size_t sample_index = 0;
        Samples current{};
        bool have_block = false;
        AudioDecimator decimator;
        const auto count = [&](std::span<float> out) -> std::size_t {
            std::size_t produced = 0;
            while (produced < out.size() && !stop.stop_requested()) {
                const auto factor = speed_.load(std::memory_order_relaxed);
                if (factor != 1 && factor != 2 && factor != 6) {
                    std::fill(out.begin() + static_cast<std::ptrdiff_t>(produced), out.end(), 0.f);
                    return out.size();
                }
                decimator.configure(factor);
                float filtered = 0;
                for (unsigned n = 0; n < factor; ++n) {
                    if (!have_block) {
                        std::unique_lock lock(mutex_);
                        ready_.wait(lock, stop, [&] { return !queue_.empty(); });
                        if (stop.stop_requested()) return 0;
                        current = std::move(queue_.front());
                        queue_.pop_front();
                        have_block = true;
                    }
                    decimator.push(current[sample_index]);
                    if (++sample_index == block_size) {
                        sample_index = 0;
                        have_block = false;
                    }
                }
                filtered = decimator.sample();
                out[produced++] = filtered;
            }
            return produced;
        };
        audio::Options options;
        options.virtual_monitor = true;
        audio::playback(sample_rate, device_, count, stop, {}, audio::ChannelMode::left_mono,
                        std::move(options));
    } catch (...) {
        failed_.store(true, std::memory_order_relaxed);
    }
}

} // namespace datapump::virtual_radio
