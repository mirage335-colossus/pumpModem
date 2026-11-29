#pragma once

#include "replay.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Window.H>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cctype>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace matrix_detector_mockup {
namespace detail {

inline std::string_view trim(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
        text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
        text.remove_suffix(1);
    return text;
}

struct ChannelField {
    const char* name;
    const char* units;
    Fl_Box* label{};
    Fl_Input* input{};
};

inline std::string number(double value) {
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof buffer, value);
    if (result.ec != std::errc{}) return {};
    return std::string(buffer, result.ptr);
}

inline bool parse_number(const char* input, double& value) {
    std::string_view text = trim(input ? input : "");
    if (text.empty()) return false;
    if (text.front() == '+') {
        text.remove_prefix(1);
        if (text.empty() || text.front() == '+' || text.front() == '-') return false;
    }

    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value,
                                        std::chars_format::general);
    return parsed.ec == std::errc{}
        && parsed.ptr == text.data() + text.size()
        && std::isfinite(value);
}

class ChannelDialog {
public:
    ChannelDialog(Fl_Window& parent, const SimulationSettings& initial, bool full_output, bool blind_fsk)
        : window_(604, 501, "Simulation channel settings"),
          initial_(initial),
          full_output_(full_output),
          blind_fsk_(blind_fsk) {
        window_.set_modal();
        window_.position(parent.x() + std::max(0, (parent.w() - window_.w()) / 2),
                         parent.y() + std::max(0, (parent.h() - window_.h()) / 2));
        window_.color(fl_rgb_color(242, 246, 248));

        const char* introduction = full_output_
            ? "Full output uses the configured noise reference. Channel effects retain their values."
            : blind_fsk_ ? "Set the waveform and channel. The blind soft detector uses two copies per word."
            : "Set the received block and independent channel effects for this simulation.";
        note_.copy_label(introduction);
        note_.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
        note_.resize(20, 16, 564, 38);
        note_.labelsize(13);

        fields_ = {{
            {"Nominal 64-tone E/N0", "dB", nullptr, nullptr},
            {"Receiver noise reference", "dBFS/bin", nullptr, nullptr},
            {"RF offset", "Hz", nullptr, nullptr},
            {"RF drift", "Hz/s", nullptr, nullptr},
            {"Arrival adjustment", "ms", nullptr, nullptr},
            {"Sample clock error", "ppm", nullptr, nullptr},
            {"Delayed ray excess delay", "ms", nullptr, nullptr},
            {initial_.diffuse_doppler_width_hz > 0. ? "Diffuse Doppler width (2σ)" : "Ray Doppler separation",
             "Hz", nullptr, nullptr},
            {"Helper lead before FSK", "s", nullptr, nullptr}
        }};

        const auto initial_values = displayed_values(initial_);
        for (std::size_t index = 0; index < fields_.size(); ++index) {
            const int row_y = 61 + static_cast<int>(index) * 33;
            fields_[index].label = new Fl_Box(20, row_y, 275, 26);
            fields_[index].label->copy_label(
                (std::string(fields_[index].name) + "  (" + fields_[index].units + ")").c_str());
            fields_[index].label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
            fields_[index].label->labelsize(13);
            fields_[index].input = new Fl_Input(303, row_y, 205, 26);
            fields_[index].input->value(initial_values[index].c_str());
            fields_[index].input->align(FL_ALIGN_LEFT);
            fields_[index].input->textsize(14);
            fields_[index].input->when(FL_WHEN_ENTER_KEY);
            if (!blind_fsk_ && index == helper_lead_field) {
                fields_[index].input->hide();
                fields_[index].label->hide();
            }
            const bool enabled = !full_output_ || index == 1;
            if (!enabled) {
                fields_[index].input->deactivate();
                fields_[index].label->deactivate();
            }
        }

        strategy_label_.copy_label("Receiver strategy");
        strategy_label_.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        strategy_label_.labelsize(13);
        strategy_.add("Automatic");
        strategy_.add("Tone energy");
        strategy_.add("Joint (energy first)");
        strategy_.add("Soft combining");
        strategy_.value(static_cast<int>(initial_.receiver_strategy));
        strategy_.tooltip("Soft combining pools candidate evidence across the configured label copies before deciding a word.");
        strategy_.callback(strategy_changed, this);
        copies_label_.label("Label copies");
        copies_label_.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        copies_label_.labelsize(13);
        copies_.add("2  |  10.24 s");
        copies_.add("4  |  20.48 s");
        copies_.add("8  |  40.96 s");
        copies_.add("16  |  81.92 s");
        copies_.add("32  |  163.84 s");
        copies_.add("64  |  327.68 s");
        const auto copy_index = std::find(label_copy_values.begin(), label_copy_values.end(), initial_.label_copies);
        copies_.value(copy_index == label_copy_values.end() ? 0 : static_cast<int>(copy_index - label_copy_values.begin()));
        copies_.tooltip("Active airtime at fixed tone power. The 16, 32 and 64 copy settings use FSK only with cover off.");
        if (full_output_) {
            strategy_label_.deactivate();
            strategy_.deactivate();
        }
        update_copy_control();
        if (blind_fsk_) {
            strategy_label_.hide();
            strategy_.hide();
            copies_label_.hide();
            copies_.hide();
        }

        help_.copy_label(initial_.diffuse_doppler_width_hz > 0.
            ? "Noise variance = FFT size × 10^(noise dBFS/bin ÷ 10). Diffuse width is the full 2σ per path."
            : "Noise variance = FFT size × 10^(noise dBFS/bin ÷ 10). The delay is excess path delay, and Doppler is ray separation.");
        help_.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
        help_.resize(20, 398, 564, 38);
        help_.labelsize(11);

        errors_.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
        errors_.resize(20, 435, 564, 23);
        errors_.labelsize(12);
        errors_.labelcolor(fl_rgb_color(170, 38, 38));

        cancel_.copy_label("Cancel");
        cancel_.resize(390, 466, 88, 27);
        cancel_.callback(cancel_clicked, this);

        save_.copy_label("Save");
        save_.resize(488, 466, 96, 27);
        save_.callback(save_clicked, this);
        window_.callback(window_closed, this);

        window_.end();
    }

    std::optional<SimulationSettings> run() {
        window_.show();
        while (window_.shown()) Fl::wait();
        return result_;
    }

private:
    static constexpr std::array label_copy_values{2u, 4u, 8u, 16u, 32u, maximum_unassisted_label_copies};
    static constexpr std::size_t helper_lead_field = 8;
    static constexpr std::size_t field_count = helper_lead_field + 1;
    Fl_Double_Window window_;
    Fl_Box note_{0, 0, 0, 0};
    std::array<ChannelField, field_count> fields_{};
    Fl_Box strategy_label_{20, 325, 275, 26};
    Fl_Choice strategy_{303, 325, 205, 26};
    Fl_Box copies_label_{20, 358, 275, 26};
    Fl_Choice copies_{303, 358, 205, 26};
    Fl_Box help_{0, 0, 0, 0};
    Fl_Box errors_{0, 0, 0, 0};
    Fl_Button cancel_{0, 0, 0, 0};
    Fl_Return_Button save_{0, 0, 0, 0};
    SimulationSettings initial_;
    bool full_output_{};
    bool blind_fsk_{};
    std::optional<SimulationSettings> result_;

    std::array<std::string, field_count> displayed_values(const SimulationSettings& settings) const {
        const double fft_size = static_cast<double>(matrix_detector_mockup::fft_size);
        const double noise_dbfs_per_bin =
            10. * std::log10(settings.noise_variance_per_complex_sample / fft_size);
        const double sample_rate = static_cast<double>(matrix_detector_mockup::sample_rate_hz);
        return {{
            number(settings.block_energy_over_noise_db),
            number(noise_dbfs_per_bin),
            number(settings.oscillator_offset_hz),
            number(settings.oscillator_drift_hz_per_second),
            number(settings.arrival_offset_samples * 1000. / sample_rate),
            number(settings.sample_clock_error_ppm),
            number(settings.delayed_path_seconds * 1000.),
            number(settings.diffuse_doppler_width_hz > 0. ? settings.diffuse_doppler_width_hz : settings.doppler_separation_hz),
            number(settings.helper_lead_seconds)
        }};
    }

    static void cancel_clicked(Fl_Widget*, void* context) {
        static_cast<ChannelDialog*>(context)->window_.hide();
    }

    static void save_clicked(Fl_Widget*, void* context) {
        static_cast<ChannelDialog*>(context)->save();
    }

    static void window_closed(Fl_Widget*, void* context) {
        static_cast<ChannelDialog*>(context)->window_.hide();
    }

    static void strategy_changed(Fl_Widget*, void* context) {
        static_cast<ChannelDialog*>(context)->update_copy_control();
    }

    void update_copy_control() {
        const auto strategy = static_cast<ReceiverStrategy>(strategy_.value());
        if (!full_output_ && (strategy == ReceiverStrategy::Soft || strategy == ReceiverStrategy::Automatic)) {
            copies_label_.activate();
            copies_.activate();
        } else {
            if (!full_output_) copies_.value(0);
            copies_label_.deactivate();
            copies_.deactivate();
        }
    }

    void save() {
        std::array<double, field_count> value{};
        std::array<bool, field_count> invalid{};
        std::array<std::string, field_count> errors;
        bool valid = true;
        for (std::size_t index = 0; index < field_count; ++index) {
            if ((full_output_ && index != 1) || (!blind_fsk_ && index == helper_lead_field)) continue;
            if (!parse_number(fields_[index].input->value(), value[index])) {
                invalid[index] = true;
                errors[index] = "Enter one finite number.";
                valid = false;
            }
        }
        if (!valid) {
            display_errors(invalid, errors);
            return;
        }

        const double sample_rate = matrix_detector_mockup::sample_rate_hz;
        const double block_samples =
            static_cast<double>(matrix_detector_mockup::tone_count * fft_size);
        const double block_seconds = block_samples / sample_rate;
        const double noise_variance =
            fft_size * std::pow(10., value[1] / 10.);
        const auto original_display = displayed_values(initial_);
        const std::string_view noise_text = trim(fields_[1].input->value());
        const double selected_noise_variance =
            noise_text == original_display[1] ? initial_.noise_variance_per_complex_sample
                                               : noise_variance;

        check_range(0, value[0], -80., 80., "Use a value from −80 to 80 dB.", invalid, errors, valid);
        if (!(selected_noise_variance >= minimum_simulation_noise_variance
              && selected_noise_variance <= 1.)) {
            invalid[1] = true;
            errors[1] = "Use noise power between -327.09 and -27.09 dBFS/bin.";
            valid = false;
        }
        check_range(2, value[2], -sample_rate / 2., sample_rate / 2.,
                    "Offset must fit within ± half the sample rate.", invalid, errors, valid);
        check_range(3, value[3], -100., 100., "Use a value from −100 to 100 Hz/s.",
                    invalid, errors, valid);
        check_range(4, value[4], -block_seconds * 1000., block_seconds * 1000.,
                    "Start adjustment must fit within one block.", invalid, errors, valid);
        check_range(5, value[5], -10000., 10000.,
                    "Clock error must fit within ±10,000 ppm.", invalid, errors, valid);
        check_range(6, value[6], 0., block_seconds * 1000.,
                    "Ray delay must be from zero to one block.", invalid, errors, valid);
        if (blind_fsk_)
            check_range(helper_lead_field, value[helper_lead_field], 0., block_seconds,
                        "Helper lead must be from zero to one FSK block.", invalid, errors, valid);
        if (!full_output_) {
            if (initial_.diffuse_doppler_width_hz > 0.) {
                check_range(7, value[7], std::numeric_limits<double>::min(), 100.,
                            "Diffuse width must be positive and at most 100 Hz.", invalid, errors, valid);
            } else {
                check_range(7, value[7], 0., sample_rate / 2.,
                            "Ray separation must be from zero to half the sample rate.", invalid, errors, valid);
            }
        }
        if (!valid) {
            display_errors(invalid, errors);
            return;
        }

        SimulationSettings updated = initial_;
        if (!full_output_) {
            updated.block_energy_over_noise_db = value[0];
            updated.oscillator_offset_hz = value[2];
            updated.oscillator_drift_hz_per_second = value[3];
            updated.arrival_offset_samples = value[4] * sample_rate / 1000.;
            updated.sample_clock_error_ppm = value[5];
            updated.delayed_path_seconds = value[6] / 1000.;
            if (initial_.diffuse_doppler_width_hz > 0.) updated.diffuse_doppler_width_hz = value[7];
            else updated.doppler_separation_hz = value[7];
            if (blind_fsk_) updated.helper_lead_seconds = value[helper_lead_field];
            else {
                updated.receiver_strategy = static_cast<ReceiverStrategy>(strategy_.value());
                updated.label_copies = label_copy_values[static_cast<std::size_t>(copies_.value())];
            }
        }
        updated.noise_variance_per_complex_sample = selected_noise_variance;
        result_ = updated;
        window_.hide();
    }

    static void check_range(std::size_t index, double value, double minimum, double maximum,
                            const char* message, std::array<bool, field_count>& invalid,
                            std::array<std::string, field_count>& errors, bool& valid) {
        if (value >= minimum && value <= maximum) return;
        invalid[index] = true;
        errors[index] = message;
        valid = false;
    }

    void display_errors(const std::array<bool, field_count>& invalid,
                        const std::array<std::string, field_count>& errors) {
        std::string summary;
        std::size_t invalid_count = 0;
        for (std::size_t index = 0; index < fields_.size(); ++index) {
            if (!invalid[index]) {
                fields_[index].label->labelcolor(FL_FOREGROUND_COLOR);
                fields_[index].input->tooltip(nullptr);
                continue;
            }
            fields_[index].label->labelcolor(fl_rgb_color(170, 38, 38));
                fields_[index].input->copy_tooltip(errors[index].c_str());
            if (summary.empty()) {
                summary = fields_[index].name;
                summary += ": ";
                summary += errors[index];
            }
            ++invalid_count;
        }
        if (invalid_count > 1)
            summary += " Other highlighted fields need correction. Hover for limits.";
        errors_.copy_label(summary.c_str());
        window_.redraw();
    }
};

} // namespace detail

inline std::optional<SimulationSettings> edit_channel(
    Fl_Window& parent, const SimulationSettings& initial, bool full_output, bool blind_fsk) {
    detail::ChannelDialog dialog(parent, initial, full_output, blind_fsk);
    return dialog.run();
}

} // namespace matrix_detector_mockup
