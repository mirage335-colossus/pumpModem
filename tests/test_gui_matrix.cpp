#include "../src/gui/application.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>

using namespace datapump;
using namespace datapump::gui;

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

const ui::Control& matrix_control(ui::Field field) {
    for (const auto& control : ui::matrix_screen())
        if (control.field == field) return control;
    throw std::runtime_error("Missing Matrix control declaration");
}

const ui::Control& matrix_action(ui::Command command) {
    for (const auto& control : ui::matrix_screen())
        if (control.command == command) return control;
    throw std::runtime_error("Missing Matrix action declaration");
}

const ui::Control& matrix_bitmap(ui::Bitmap bitmap) {
    for (const auto& control : ui::matrix_screen())
        if (control.page == ui::Page::matrix_simulation && control.kind == ui::Kind::bitmap &&
            control.bitmap == bitmap) return control;
    throw std::runtime_error("Missing Matrix simulation bitmap declaration");
}

void simulation_through_application() {
    using F = ui::Field;
    using C = ui::Command;
    Application app({.simulation_only = true});

    app.select(F::fast_mode, "matrix");
    check(app.field(F::fast_mode).selected == "matrix" &&
          app.field(F::fast_mode).options.size() >= 4,
          "Matrix Modem is missing from the modem dropdown");
    app.start();
    check(app.simulation_startup().ready,
          "Matrix simulation should start in simulation-only mode");
    const auto tabs = app.tab_layout(900, 720);
    check(std::ranges::any_of(tabs, [](const auto& tab) {
        return tab.page == ui::Page::matrix_simulation && tab.visible && tab.frame.x + tab.frame.w < 900;
    }), "Matrix simulation tab is outside the normal window");

    const auto& setup = matrix_control(F::matrix_source);
    const auto setup_view = app.control(setup);
    check(setup_view.visible && setup_view.state.selected == "simulation",
          "Matrix simulation source is not selected and visible");
    check(std::ranges::none_of(setup_view.state.options, [](const auto& option) {
        return option.id == "live" && option.enabled;
    }), "Simulation-only frontend offered Matrix live audio");
    check(app.field(F::matrix_profile).selected == "hf" &&
          app.field(F::matrix_key).selected == "key:WARNING-Amateur" &&
          app.field(F::matrix_payload).text == "173" &&
          app.field(F::matrix_compute).selected == "automatic",
          "Matrix declared defaults changed unexpectedly");

    // Keep the GUI regression small with one word, one copy and a flat channel.
    app.select(F::matrix_compute, "cpu");
    app.select(F::matrix_copies, "1");
    app.select(F::matrix_channel, "flat");
    app.edit(F::matrix_words, "173");
    app.edit(F::matrix_arrival, "0");
    app.edit(F::matrix_carrier, "0");
    app.edit(F::matrix_drift, "0");
    app.edit(F::matrix_spread, "0");
    app.select(F::matrix_playback, "fit3");

    app.select_page(ui::Page::matrix_simulation);
    check(app.control(matrix_action(C::matrix_start)).visible,
          "Matrix simulation action is not visible on the simulation page");
    app.activate(C::matrix_start);
    check(app.field(F::matrix_status).text == "Matrix receiver running",
          "Matrix simulation did not start through Application");

    const auto& waterfall = matrix_bitmap(ui::Bitmap::matrix_waterfall);
    const auto& scope = matrix_bitmap(ui::Bitmap::matrix_scope);
    check(app.control(waterfall).visible,
          "Matrix waterfall is not visible on the simulation page");
    check(app.control(scope).visible, "Matrix IQ scope is not visible on the simulation page");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    constexpr auto completed = "Simulation replay ended after scored Matrix message completion";
    std::optional<BitmapPresentation> observed_data;
    while (std::chrono::steady_clock::now() < deadline && app.field(F::matrix_status).text != completed) {
        app.tick();
        if (!observed_data && app.field(F::matrix_results).text.find("word 173") != std::string::npos) {
            auto current = app.bitmap(waterfall, 256);
            if (current.caption.find("Position ") != std::string::npos)
                observed_data = std::move(current);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.field(F::matrix_status).text == completed &&
          app.field(F::matrix_results).text.find("word 173") != std::string::npos &&
          app.field(F::matrix_results).text.find("MESSAGE COMPLETE") != std::string::npos,
          "Matrix simulation did not complete its receiver stream and quiet-slot closure");
    check(app.field(F::matrix_processing).text.find("CPU assignments") != std::string::npos &&
          app.field(F::matrix_processing).text.find("workers") != std::string::npos &&
          app.field(F::matrix_processing).text.find("samples") != std::string::npos,
          "Matrix processing summary did not publish CPU assignment work");

    check(observed_data && observed_data->revision > 0,
          "Matrix simulation did not publish detector rows to the waterfall");
    check(app.bitmap(scope, 256).caption.find("Observed IQ · sample ") != std::string::npos,
          "Matrix IQ scope did not retain real received samples in replay");
    BitmapImage image(256, 96);
    observed_data->source.paint(full_bitmap_request(256, 96),
        [&](unsigned x, unsigned y, PixelBlock block) { image.blit(x, y, block); });
    check(!image.pixels().empty() &&
          std::any_of(image.pixels().begin(), image.pixels().end(),
                      [](unsigned char value) { return value != 0; }),
          "Matrix simulation waterfall rendered no detector data");

    const auto received = app.field(F::matrix_results).text;
    app.activate(C::matrix_preview);
    const auto& transmit_preview = matrix_bitmap(ui::Bitmap::matrix_tx_preview);
    const auto preview_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < preview_deadline &&
           app.bitmap(transmit_preview, 256).caption.find("AWGN reference") == std::string::npos) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.bitmap(transmit_preview, 256).caption.find("AWGN reference") != std::string::npos &&
          app.field(F::matrix_results).text == received,
          "Matrix emitted preview did not render independently of receiver history");

    app.activate(C::matrix_replay);
    check(app.field(F::matrix_results).text.find("MESSAGE COMPLETE") == std::string::npos,
          "Matrix replay inherited an earlier completion decision");

    app.select(F::fast_mode, "robust");
    check(app.field(F::fast_mode).selected == "robust" &&
          !app.control(waterfall).visible &&
          app.field(F::matrix_payload).text == "173",
          "Switching away from Matrix did not hide its surface or retain its draft");
    app.close();
}
}

int main() {
    try {
        simulation_through_application();
        std::cout << "Matrix GUI Application checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
