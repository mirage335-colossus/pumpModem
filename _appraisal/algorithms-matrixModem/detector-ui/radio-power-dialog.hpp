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

enum class PowerUnit { Milliwatt, Watt, Dbm };

inline bool parse_power_mw(const char* input, PowerUnit unit, bool allow_zero, double& milliwatts) {
    if (allow_zero && unit == PowerUnit::Dbm && input && trim(input) == "-inf") {
        milliwatts = 0.;
        return true;
    }
    double value{};
    if (!parse_number(input, value)) return false;
    switch (unit) {
    case PowerUnit::Milliwatt: milliwatts = value; break;
    case PowerUnit::Watt: milliwatts = 1000. * value; break;
    case PowerUnit::Dbm: milliwatts = std::pow(10., value / 10.); break;
    }
    return std::isfinite(milliwatts)
        && (milliwatts > 0. || (allow_zero && unit != PowerUnit::Dbm && value == 0.));
}

inline std::string power_text(double milliwatts, PowerUnit unit) {
    switch (unit) {
    case PowerUnit::Milliwatt: return number(milliwatts);
    case PowerUnit::Watt: return number(milliwatts / 1000.);
    case PowerUnit::Dbm: return milliwatts == 0. ? "-inf" : number(10. * std::log10(milliwatts));
    }
    return {};
}

class RadioPowerDialog {
public:
    RadioPowerDialog(Fl_Window& parent, const RadioPowerSettings& initial)
        : window_(660, 497, "Simulation transmit power"), original_(initial) {
        window_.set_modal();
        window_.position(parent.x() + std::max(0, (parent.w() - window_.w()) / 2),
                         parent.y() + std::max(0, (parent.h() - window_.h()) / 2));
        window_.color(fl_rgb_color(242, 246, 248));

        configure_text(note_, "");
        configure_label(full_output_label_, "Radio peak reference (W)");
        configure_label(fsk_label_, "FSK tone power");
        configure_label(beacon_label_, "Waveform");
        configure_label(auxiliary_cap_label_, "Auxiliary ceiling (dB vs FSK)");
        configure_label(stray_limit_label_, "DATA stray limit (dB vs FSK)");
        configure_label(mode_label_, "Keyed noise cover");
        configure_label(preset_label_, "Cover preset");
        configure_label(cover_label_, "Integrated noise cover power");

        full_output_.value(number(initial.full_output_mw / 1000.).c_str());
        full_output_.tooltip("Calibrated radio peak envelope power. With Helper off, the simulation compares this limit with the required PEP.");
        fsk_.value(number(initial.fsk_mw).c_str());
        fsk_.tooltip("Power of one active tone. Beacon-only mode retains this reference for cover and auxiliary power.");
        auxiliary_cap_.value(number(initial.auxiliary_cap_db).c_str());
        auxiliary_cap_.tooltip("Maximum straight auxiliary power relative to one FSK tone. Enter +6 dB or lower.");
        stray_limit_.value(number(initial.fsk_stray_limit_db).c_str());
        stray_limit_.tooltip("Maximum sampled Helper stray bound in the DATA band relative to one FSK tone.");
        for (auto* input : {&full_output_, &fsk_, &auxiliary_cap_, &stray_limit_, &cover_}) {
            input->textsize(14);
            input->when(FL_WHEN_CHANGED);
            input->callback(values_changed, this);
        }
        for (auto* choice : {&beacon_, &mode_, &preset_}) choice->textsize(14);
        configure_units(fsk_units_);
        configure_units(cover_units_);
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
    inline static constexpr std::array observer_presets{
        Preset{"10 dB below tone", -10.}, Preset{"7.5 dB below tone", -7.5},
        Preset{"5 dB below tone", -5.}, Preset{"Equal to tone", 0.},
        Preset{"5 dB above tone", 5.}, Preset{"10 dB above tone", 10.}
    };

    Fl_Double_Window window_;
    Fl_Box note_{20, 12, 620, 39};
    Fl_Box full_output_label_{20, 59, 250, 27};
    Fl_Input full_output_{282, 59, 206, 27};
    Fl_Box fsk_label_{20, 93, 250, 27};
    Fl_Input fsk_{282, 93, 206, 27};
    Fl_Choice fsk_units_{498, 93, 80, 27};
    Fl_Box beacon_label_{20, 127, 250, 27};
    Fl_Choice beacon_{282, 127, 296, 27};
    Fl_Box auxiliary_cap_label_{20, 161, 250, 27};
    Fl_Input auxiliary_cap_{282, 161, 206, 27};
    Fl_Box stray_limit_label_{20, 195, 250, 27};
    Fl_Input stray_limit_{282, 195, 206, 27};
    Fl_Box mode_label_{20, 229, 250, 27};
    Fl_Choice mode_{282, 229, 296, 27};
    Fl_Box preset_label_{20, 263, 250, 27};
    Fl_Choice preset_{282, 263, 296, 27};
    Fl_Box cover_label_{20, 297, 250, 27};
    Fl_Input cover_{282, 297, 206, 27};
    Fl_Choice cover_units_{498, 297, 80, 27};
    Fl_Box geometry_{20, 329, 620, 26};
    Fl_Box summary_{20, 355, 620, 26};
    Fl_Box budget_{20, 385, 620, 43};
    Fl_Button cancel_{444, 456, 88, 27, "Cancel"};
    Fl_Return_Button save_{542, 456, 98, 27, "Save"};
    RadioPowerSettings original_;
    CoverPowerMode active_mode_{CoverPowerMode::Off};
    PowerUnit fsk_unit_{PowerUnit::Milliwatt};
    PowerUnit cover_unit_{PowerUnit::Milliwatt};
    std::array<std::string, 4> cover_values_{"", "0.000001", "50", "-10"};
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

    void configure_units(Fl_Choice& choice) {
        choice.add("mW");
        choice.add("W");
        choice.add("dBm");
        choice.value(static_cast<int>(PowerUnit::Milliwatt));
        choice.textsize(14);
        choice.callback(units_changed, this);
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

    static void units_changed(Fl_Widget* widget, void* context) {
        auto& dialog = *static_cast<RadioPowerDialog*>(context);
        const bool cover = widget == &dialog.cover_units_;
        auto& units = cover ? dialog.cover_units_ : dialog.fsk_units_;
        auto& input = cover ? dialog.cover_ : dialog.fsk_;
        auto& unit = cover ? dialog.cover_unit_ : dialog.fsk_unit_;
        const auto next = static_cast<PowerUnit>(units.value());
        double milliwatts{};
        if (parse_power_mw(input.value(), unit, cover, milliwatts)) {
            const auto converted = power_text(milliwatts, next);
            double round_trip{};
            // At the limits of double, a change of units can underflow or lose substantial power.
            if (parse_power_mw(converted.c_str(), next, cover, round_trip)
                && std::abs(round_trip - milliwatts) <= 2e-13 * milliwatts) {
                input.value(converted.c_str());
                unit = next;
            }
        }
        units.value(static_cast<int>(unit));
        dialog.refresh();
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
        if (selected < options.size()) {
            const double value = options[selected].displayed;
            const auto display = dialog.active_mode_ == CoverPowerMode::Absolute
                ? power_text(value, dialog.cover_unit_) : number(value);
            dialog.cover_.value(display.c_str());
        }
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
        if (active_mode_ == CoverPowerMode::Absolute) cover_units_.show();
        else cover_units_.hide();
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
                cover_label_.copy_label("Integrated noise cover power");
                cover_.tooltip("Total transmitted noise power across the cover band. Zero is shown as -inf dBm.");
                break;
            case CoverPowerMode::RelativeToFsk:
                cover_label_.copy_label("Cover (% of FSK tone power)");
                cover_.tooltip("Total transmitted noise power as a percentage of one active FSK tone's power.");
                break;
            case CoverPowerMode::ObserverGoal:
                cover_label_.copy_label("Cover above tone (dB per 160 ms bin)");
                cover_.tooltip("A positive value places the cover above the tone in a nominal 160 ms FFT bin.");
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
        double full_w{}, fsk_mw{}, cover_value{}, auxiliary_db{}, stray_db{};
        const bool full_ok = parse_number(full_output_.value(), full_w);
        const bool fsk_ok = parse_power_mw(fsk_.value(), fsk_unit_, false, fsk_mw);
        const bool cover_ok = active_mode_ == CoverPowerMode::Off ||
            (active_mode_ == CoverPowerMode::Absolute ? parse_power_mw(cover_.value(), cover_unit_, true, cover_value)
                                                     : parse_number(cover_.value(), cover_value));
        const auto waveform = static_cast<BeaconMode>(beacon_.value());
        const bool beacon_on = waveform != BeaconMode::Off;
        full_output_label_.copy_label(beacon_on ? "Radio peak reference (W)" : "Available radio PEP (W)");
        note_.copy_label(beacon_on
            ? "The simulation fits the beacon pilots into the radio peak headroom. The auxiliary has its own power ceiling."
            : "Set the FSK tone and optional transmitted noise powers. Power results shows the required radio PEP and drive after simulation.");
        const bool helper_ok = !beacon_on || (parse_number(auxiliary_cap_.value(), auxiliary_db) &&
            parse_number(stray_limit_.value(), stray_db));
        for (auto* control : std::array<Fl_Widget*, 4>{&auxiliary_cap_, &auxiliary_cap_label_,
                                                       &stray_limit_, &stray_limit_label_}) {
            if (beacon_on) control->activate();
            else control->deactivate();
        }
        const auto options = presets();
        std::size_t matching_preset = options.size();
        for (std::size_t index = 0; index < options.size(); ++index) {
            const double value = options[index].displayed;
            const bool matches = active_mode_ == CoverPowerMode::Absolute
                ? std::abs(cover_value - value) <= 1e-12 * value : cover_value == value;
            if (cover_ok && matches) matching_preset = index;
        }
        preset_.value(static_cast<int>(matching_preset));

        RadioPowerSettings settings = original_;
        settings.full_output_mw = full_w * 1000.;
        settings.fsk_mw = fsk_mw;
        settings.beacon = waveform;
        settings.cover_mode = active_mode_;
        settings.cover_value = cover_value / display_scale(active_mode_);
        if (beacon_on && helper_ok) {
            settings.auxiliary_cap_db = auxiliary_db;
            settings.fsk_stray_limit_db = stray_db;
        }
        char line[192];
        RadioPowerPlan plan;
        std::string error;
        RadioLayout layout;
        if (!(full_ok && fsk_ok && cover_ok && helper_ok))
            error = "Check the numbers and units. FSK power must be positive and noise cover power can be zero.";
        else if (beacon_on && auxiliary_db > 6.)
            error = "The auxiliary ceiling must be at most +6 dB relative to FSK.";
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
        std::snprintf(line, sizeof(line), "Flat DATA span %.0f–%.0f Hz   |   %.0f Hz skirt/edge",
                      band.flat_lower_hz, band.flat_upper_hz, band.transition_hz);
        std::string geometry = line;
        if (beacon_on) {
            if (std::isfinite(layout.sampled_stray_db)) {
                std::snprintf(line, sizeof(line), "   |   Sampled stray bound %.1f dB (%s)", layout.sampled_stray_db,
                              layout.helper_placement_ok ? "pass" : "fail");
                geometry += line;
            } else {
                geometry += "   |   Sampled stray unavailable";
            }
        }
        geometry_.copy_label(geometry.c_str());

        if (beacon_on) {
            std::snprintf(line, sizeof(line), "FSK %.6g mW   |   Cover %.6g mW   |   Auxiliary straight %.6g mW",
                          plan.fsk_mw, plan.cover_mw, plan.auxiliary_straight_mw);
        } else {
            std::snprintf(line, sizeof(line), "FSK %.6g mW   |   Cover %.6g mW",
                          plan.fsk_mw, plan.cover_mw);
        }
        summary_.copy_label(line);
        if (plan.cover_mw > plan.full_output_mw - plan.fsk_mw) {
            const double excess = plan.cover_mw - (plan.full_output_mw - plan.fsk_mw);
            std::snprintf(line, sizeof(line), "FSK and cover alone exceed the radio peak reference by %.6g mW "
                          "in their component average sum. The simulation keeps both powers.", excess);
            budget_.labelcolor(fl_rgb_color(170, 38, 38));
        } else {
            std::snprintf(line, sizeof(line), "%s %.6g W. %s",
                          beacon_on ? "Radio peak reference" : "Available radio PEP", plan.full_output_mw / 1000.,
                          beacon_on ? "The simulation allocates pilot power using the sampled composite peak."
                                    : "The requested component powers determine the required PEP.");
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
