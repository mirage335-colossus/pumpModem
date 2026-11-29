#pragma once

#include "channel-dialog.hpp"
#include "helper-beacon.hpp"

#include <FL/Fl_Choice.H>

#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <span>
#include <string>

namespace matrix_detector_mockup {
namespace detail {

class RadioPowerDialog {
public:
    RadioPowerDialog(Fl_Window& parent, const RadioPowerSettings& initial)
        : window_(660, 429, "Simulation transmit power"), original_(initial) {
        window_.set_modal();
        window_.position(parent.x() + std::max(0, (parent.w() - window_.w()) / 2),
                         parent.y() + std::max(0, (parent.h() - window_.h()) / 2));
        window_.color(fl_rgb_color(242, 246, 248));

        configure_text(note_, "All power is referenced to the modeled radio output. "
                              "An enabled beacon requests full output for its two pilots and auxiliary metadata.");
        configure_label(full_output_label_, "Radio full output reference (W)");
        configure_label(fsk_label_, "FSK tone reference (mW)");
        configure_label(beacon_label_, "Waveform");
        configure_label(mode_label_, "Keyed noise cover");
        configure_label(preset_label_, "Cover preset");
        configure_label(cover_label_, "Integrated cover power (mW)");

        full_output_.value(number(initial.full_output_mw / 1000.).c_str());
        full_output_.tooltip("Calibrated single-tone RF output. This gives the CW reference used for the power budget.");
        fsk_.value(number(initial.fsk_mw).c_str());
        fsk_.tooltip("Power of the active data tone. In beacon-only mode it remains the reference for sizing the cover.");
        cover_.tooltip("In observer mode, a positive value places the cover above the tone in a nominal 160 ms FFT bin.");
        for (auto* input : {&full_output_, &fsk_, &cover_}) {
            input->textsize(14);
            input->when(FL_WHEN_CHANGED);
            input->callback(values_changed, this);
        }
        for (auto* choice : {&beacon_, &mode_, &preset_}) choice->textsize(14);
        beacon_.add("FSK only");
        beacon_.add("Beacon only");
        beacon_.add("Beacon + FSK");
        beacon_.add("Beacon + idle FSK");
        beacon_.value(static_cast<int>(initial.beacon));
        beacon_.callback(values_changed, this);
        mode_.add("Off");
        mode_.add("Absolute cover power");
        mode_.add("Relative to FSK tone");
        mode_.add("Observer-bin cover target");
        mode_.value(static_cast<int>(initial.cover_mode));
        mode_.callback(mode_changed, this);
        preset_.callback(preset_changed, this);

        configure_text(geometry_, "");
        configure_text(summary_, "");
        configure_text(budget_, "");
        save_.callback(save_clicked, this);
        cancel_.callback(close_clicked, this);
        window_.callback(close_clicked, this);

        active_mode_ = initial.cover_mode;
        if (active_mode_ != CoverPowerMode::Off) {
            const auto index = static_cast<std::size_t>(active_mode_);
            cover_values_[index] = number(initial.cover_value * display_scale(active_mode_));
        }
        set_mode();
        window_.end();
    }

    std::optional<RadioPowerSettings> run() {
        window_.show();
        while (window_.shown()) Fl::wait();
        return result_;
    }

private:
    struct Preset {
        const char* name;
        double displayed;
    };

    inline static constexpr std::array absolute_presets{Preset{"1 nW", .000001}};
    inline static constexpr std::array relative_presets{
        Preset{"25% of FSK", 25.}, Preset{"50% of FSK", 50.}, Preset{"75% of FSK", 75.}
    };
    inline static constexpr std::array observer_presets{Preset{"10 dB above tone", 10.}};

    Fl_Double_Window window_;
    Fl_Box note_{20, 12, 620, 39};
    Fl_Box full_output_label_{20, 59, 250, 27};
    Fl_Input full_output_{282, 59, 206, 27};
    Fl_Box fsk_label_{20, 93, 250, 27};
    Fl_Input fsk_{282, 93, 206, 27};
    Fl_Box beacon_label_{20, 127, 250, 27};
    Fl_Choice beacon_{282, 127, 296, 27};
    Fl_Box mode_label_{20, 161, 250, 27};
    Fl_Choice mode_{282, 161, 296, 27};
    Fl_Box preset_label_{20, 195, 250, 27};
    Fl_Choice preset_{282, 195, 296, 27};
    Fl_Box cover_label_{20, 229, 250, 27};
    Fl_Input cover_{282, 229, 206, 27};
    Fl_Box geometry_{20, 261, 620, 26};
    Fl_Box summary_{20, 287, 620, 26};
    Fl_Box budget_{20, 317, 620, 43};
    Fl_Button cancel_{444, 388, 88, 27, "Cancel"};
    Fl_Return_Button save_{542, 388, 98, 27, "Save"};
    RadioPowerSettings original_;
    CoverPowerMode active_mode_{CoverPowerMode::Off};
    std::array<std::string, 4> cover_values_{"", "0.000001", "50", "10"};
    std::optional<RadioPowerSettings> result_;

    static void configure_label(Fl_Box& box, const char* label) {
        box.copy_label(label);
        box.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        box.labelsize(13);
    }

    static void configure_text(Fl_Box& box, const char* label) {
        configure_label(box, label);
        box.align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
    }

    static double display_scale(CoverPowerMode mode) {
        return mode == CoverPowerMode::RelativeToFsk ? 100. : 1.;
    }

    std::span<const Preset> presets() const {
        switch (active_mode_) {
        case CoverPowerMode::Off: return {};
        case CoverPowerMode::Absolute: return absolute_presets;
        case CoverPowerMode::RelativeToFsk: return relative_presets;
        case CoverPowerMode::ObserverGoal: return observer_presets;
        }
        return {};
    }

    static void values_changed(Fl_Widget*, void* context) {
        static_cast<RadioPowerDialog*>(context)->refresh();
    }

    static void mode_changed(Fl_Widget*, void* context) {
        auto& dialog = *static_cast<RadioPowerDialog*>(context);
        dialog.cover_values_[static_cast<std::size_t>(dialog.active_mode_)] = dialog.cover_.value();
        dialog.active_mode_ = static_cast<CoverPowerMode>(dialog.mode_.value());
        dialog.set_mode();
    }

    static void preset_changed(Fl_Widget*, void* context) {
        auto& dialog = *static_cast<RadioPowerDialog*>(context);
        const auto options = dialog.presets();
        const auto selected = static_cast<std::size_t>(dialog.preset_.value());
        if (selected < options.size())
            dialog.cover_.value(number(options[selected].displayed).c_str());
        else {
            dialog.cover_.take_focus();
            dialog.cover_.insert_position(dialog.cover_.size(), 0);
            return;
        }
        dialog.refresh();
    }

    static void save_clicked(Fl_Widget*, void* context) {
        auto& dialog = *static_cast<RadioPowerDialog*>(context);
        dialog.result_ = dialog.refresh();
        if (dialog.result_) dialog.window_.hide();
    }

    static void close_clicked(Fl_Widget*, void* context) {
        static_cast<RadioPowerDialog*>(context)->window_.hide();
    }

    void set_mode() {
        preset_.clear();
        for (const auto& preset : presets()) preset_.add(preset.name);
        if (active_mode_ == CoverPowerMode::Off) {
            cover_label_.copy_label("Cover power");
            cover_.deactivate();
            preset_.add("Disabled");
            preset_.deactivate();
        } else {
            switch (active_mode_) {
            case CoverPowerMode::Absolute:
                cover_label_.copy_label("Integrated cover power (mW)");
                break;
            case CoverPowerMode::RelativeToFsk:
                cover_label_.copy_label("Cover (% of FSK tone power)");
                break;
            case CoverPowerMode::ObserverGoal:
                cover_label_.copy_label("Cover above tone (dB per 160 ms bin)");
                break;
            case CoverPowerMode::Off:
                break;
            }
            cover_.activate();
            preset_.add("Custom");
            preset_.activate();
        }
        cover_.value(cover_values_[static_cast<std::size_t>(active_mode_)].c_str());
        refresh();
    }

    std::optional<RadioPowerSettings> refresh() {
        double full_w{}, fsk_mw{}, cover_value{};
        const bool full_ok = parse_number(full_output_.value(), full_w);
        const bool fsk_ok = parse_number(fsk_.value(), fsk_mw);
        const bool cover_ok = active_mode_ == CoverPowerMode::Off || parse_number(cover_.value(), cover_value);
        const auto options = presets();
        std::size_t matching_preset = options.size();
        for (std::size_t index = 0; index < options.size(); ++index) {
            if (cover_ok && cover_value == options[index].displayed) matching_preset = index;
        }
        preset_.value(static_cast<int>(matching_preset));

        RadioPowerSettings settings = original_;
        settings.full_output_mw = full_w * 1000.;
        settings.fsk_mw = fsk_mw;
        settings.beacon = static_cast<BeaconMode>(beacon_.value());
        settings.cover_mode = active_mode_;
        settings.cover_value = cover_value / display_scale(active_mode_);
        char line[192];
        RadioPowerPlan plan;
        std::string error;
        RadioLayout layout;
        if (!(full_ok && fsk_ok && cover_ok))
            error = "Enter a finite number in each active power field.";
        else {
            layout = radio_layout(settings);
            if (!resolve_radio_power(settings, plan, &error, layout.cover_band.observer_bins()) && error.empty())
                error = "The requested power plan is out of range.";
        }
        if (!error.empty()) {
            geometry_.copy_label("");
            summary_.copy_label("");
            budget_.labelcolor(fl_rgb_color(170, 38, 38));
            budget_.copy_label(error.c_str());
            save_.deactivate();
            return {};
        }

        const auto& band = layout.cover_band;
        std::snprintf(line, sizeof(line), "Flat cover %.0f–%.0f Hz   |   %.0f Hz rolloff%s",
                      band.flat_lower_hz, band.flat_upper_hz, band.transition_hz,
                      layout.helper_placement_ok ? " per edge" : "   |   Helper guard fails");
        geometry_.copy_label(line);

        std::snprintf(line, sizeof(line), "Helper %.6g mW   |   FSK %.6g mW   |   Cover %.6g mW",
                      plan.helper_mw, plan.fsk_mw, plan.cover_mw);
        summary_.copy_label(line);
        if (plan.average_over_reference()) {
            const double excess = plan.cover_mw - (plan.full_output_mw - plan.helper_mw - plan.fsk_mw);
            std::snprintf(line, sizeof(line), "Over radio reference by %.6g mW at %.6g W requested average. "
                          "The simulation keeps these powers.",
                          excess, plan.nominal_total_mw / 1000.);
            budget_.labelcolor(fl_rgb_color(170, 38, 38));
        } else {
            const double headroom = 10. * (std::log10(plan.full_output_mw) - std::log10(plan.nominal_total_mw));
            std::snprintf(line, sizeof(line), "Requested average %.6g W   |   %.2f dB below the CW reference. "
                          "The simulation measures composite peaks.",
                          plan.nominal_total_mw / 1000., headroom);
            budget_.labelcolor(FL_FOREGROUND_COLOR);
        }
        budget_.copy_label(line);
        save_.activate();
        return settings;
    }
};

} // namespace detail

inline std::optional<RadioPowerSettings> edit_radio_power(Fl_Window& parent, const RadioPowerSettings& initial) {
    detail::RadioPowerDialog dialog(parent, initial);
    return dialog.run();
}

} // namespace matrix_detector_mockup
