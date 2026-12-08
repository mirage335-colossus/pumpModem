#include "../src/gui/application.hpp"
#include "../src/gui/matrix/waterfall.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <thread>

using namespace datapump;
using namespace datapump::gui;

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void guarded_waterfall_marks_received_tone() {
    matrix::Profile profile;
    profile.position_pool = matrix::PositionPool::hf_guarded_128;
    const auto begin = profile.position_begin();
    const auto width = static_cast<unsigned>(profile.position_count());
    constexpr unsigned tone = 32;
    auto receipt = std::make_shared<matrix::Receipt>();
    receipt->decision = matrix::Decision::data;
    receipt->detector.resize(1);
    receipt->detector.front().position = static_cast<int>(begin + tone);
    matrix_ui::Waterfall waterfall;
    waterfall.set_position_range(begin, width);
    waterfall.push(receipt);

    BitmapImage detector(width, 3);
    const auto paint = [&](BitmapImage& image) {
        waterfall.source().paint(full_bitmap_request(width, 3, false, true),
            [&](unsigned x, unsigned y, PixelBlock block) { image.blit(x, y, block); });
    };
    paint(detector);
    waterfall.set_view(matrix_ui::WaterfallView::fft_power);
    BitmapImage power(width, 3);
    paint(power);
    const auto marker = 3 * tone;
    check(!std::equal(detector.pixels().begin() + marker, detector.pixels().begin() + marker + 3,
                      power.pixels().begin() + marker),
          "Matrix waterfall lost the received tone marker in the guarded frequency pool");
}

const ui::Control& matrix_control(ui::Field field) {
    for (const auto& control : ui::matrix_screen())
        if (control.field == field) return control;
    throw std::runtime_error("Missing Matrix control declaration");
}

const ui::Control& matrix_page_control(ui::Field field, ui::Page page) {
    for (const auto& control : ui::matrix_screen())
        if (control.field == field && control.page == page) return control;
    throw std::runtime_error("Missing Matrix page control declaration");
}

const ui::Control& matrix_page_action(ui::Command command, ui::Page page) {
    for (const auto& control : ui::matrix_screen())
        if (control.command == command && control.page == page) return control;
    throw std::runtime_error("Missing Matrix page action declaration");
}

const ui::Control& matrix_bitmap(ui::Bitmap bitmap) {
    for (const auto& control : ui::matrix_screen())
        if (control.page == ui::Page::console && control.kind == ui::Kind::bitmap &&
            control.bitmap == bitmap) return control;
    throw std::runtime_error("Missing Matrix Console bitmap declaration");
}

const ui::Control& matrix_page_bitmap(ui::Bitmap bitmap, ui::Page page) {
    for (const auto& control : ui::matrix_screen())
        if (control.page == page && control.kind == ui::Kind::bitmap && control.bitmap == bitmap)
            return control;
    throw std::runtime_error("Missing Matrix page bitmap declaration");
}

const ui::Control& matrix_console_field(ui::Field field) {
    return matrix_page_control(field, ui::Page::console);
}

const ui::Control& matrix_console_command(ui::Command command) {
    return matrix_page_action(command, ui::Page::console);
}

void console_detector_layout(Application& app) {
    const auto controls = ui::console_screen();
    const auto& scope = matrix_bitmap(ui::Bitmap::matrix_scope);
    const auto& waterfall = matrix_bitmap(ui::Bitmap::matrix_waterfall);
    const auto& phase = matrix_bitmap(ui::Bitmap::matrix_detector_phase);
    const auto& decision = matrix_console_field(ui::Field::matrix_decision);

    for (const auto [width, height] : {
             std::pair{app.window_sizing().min_width, app.window_sizing().min_height},
             std::pair{app.window_sizing().width, app.window_sizing().height},
             std::pair{900, 720}}) {
        const auto scope_frame = app.control_layout(scope, width, height, controls).frame;
        const auto waterfall_frame = app.control_layout(waterfall, width, height, controls).frame;
        const auto phase_frame = app.control_layout(phase, width, height, controls).frame;
        const auto decision_frame = app.control_layout(decision, width, height, controls).frame;

        check(scope_frame.w >= width - 2 * ui::margin - 32,
              "Matrix Console scope is not full width");
        check(scope_frame.y + scope_frame.h <= waterfall_frame.y,
              "Matrix Console scope is not above the waterfall");
        check(waterfall_frame.x + waterfall_frame.w <= phase_frame.x,
              "Matrix Console phase plot is not to the right of the waterfall");
        check(decision_frame.x >= phase_frame.x &&
              decision_frame.y == waterfall_frame.y &&
              phase_frame.y >= decision_frame.y + decision_frame.h,
              "Matrix Console decision and phase inspector are out of order");
        check(phase_frame.x + phase_frame.w <= width - ui::margin &&
              decision_frame.x + decision_frame.w <= width - ui::margin,
              "Matrix Console inspector extends beyond the application window");
    }
}

void simulation_through_application() {
    using F = ui::Field;
    using C = ui::Command;
    Application app({.simulation_only = true});

    app.select(F::fast_mode, "matrix");
    check(app.field(F::fast_mode).selected == "matrix" &&
          app.field(F::fast_mode).options.size() >= 4,
          "Matrix Modem is missing from the modem dropdown");
    check(app.page() == ui::Page::console,
          "Selecting Matrix Modem did not open its Console");
    app.start();
    check(app.simulation_startup().ready,
          "Matrix simulation should start in simulation-only mode");
    const auto tabs = app.tab_layout(900, 720);
    check(std::ranges::any_of(tabs, [](const auto& tab) {
        return tab.page == ui::Page::matrix_simulation && tab.visible && tab.frame.x + tab.frame.w < 900;
    }), "Matrix simulation tab is outside the normal window");

    const auto& operation = matrix_console_field(F::matrix_source);
    const auto operation_view = app.control(operation);
    check(operation_view.visible && operation_view.state.selected == "simulation",
          "Matrix operation is not available on Console");
    check(app.control(matrix_console_field(F::matrix_results)).visible &&
          app.control(matrix_console_field(F::matrix_status)).visible,
          "Matrix receiver results and status are not visible on Console");
    check(app.control(matrix_console_command(C::matrix_play)).visible &&
          app.control(matrix_console_command(C::matrix_pause)).visible &&
          app.control(matrix_console_command(C::matrix_replay)).visible &&
          app.control(matrix_console_command(C::matrix_follow)).visible,
          "Matrix replay controls are not visible on Console");
    check(std::ranges::none_of(operation_view.state.options, [](const auto& option) {
        return option.id == "live" && option.enabled;
    }), "Simulation-only frontend offered Matrix live audio on Console");

    const auto& setup = matrix_control(F::matrix_source);
    const auto setup_view = app.control(setup);
    check(setup_view.visible && setup_view.state.selected == "simulation",
          "Matrix setup operation is not selected and visible");
    check(app.field(F::matrix_profile).selected == "hf" &&
          app.field(F::matrix_key).selected == "key:WARNING-Amateur" &&
          app.field(F::matrix_payload).text == "173" &&
          app.field(F::matrix_compute).selected == "automatic",
          "Matrix declared defaults changed unexpectedly");

    // Keep the GUI regression small with one word, one copy and a flat channel.
    app.select_page(ui::Page::matrix_setup);
    app.select(F::matrix_compute, "cpu");
    app.select(F::matrix_copies, "1");

    app.select_page(ui::Page::matrix_simulation);
    app.select(F::matrix_channel, "flat");
    app.edit(F::matrix_words, "173");
    app.edit(F::matrix_arrival, "0");
    app.edit(F::matrix_carrier, "0");
    app.edit(F::matrix_drift, "0");
    app.edit(F::matrix_spread, "0");
    const auto& tx_preview_control = matrix_page_action(C::matrix_preview, ui::Page::matrix_simulation);
    check(app.control(tx_preview_control).visible,
          "Matrix emitted TX preview is not available on the simulation page");
    app.select_page(ui::Page::console);
    check(app.control(matrix_console_command(C::matrix_start)).visible,
          "Matrix receiver action is not visible on Console");
    app.select(F::matrix_playback, "fit3");
    console_detector_layout(app);
    app.activate(matrix_console_command(C::matrix_start));
    check(app.field(F::matrix_status).text == "Matrix simulation running",
          "Matrix simulation did not start through Application");

    const auto& waterfall = matrix_bitmap(ui::Bitmap::matrix_waterfall);
    const auto& scope = matrix_bitmap(ui::Bitmap::matrix_scope);
    check(app.control(waterfall).visible,
          "Matrix waterfall is not visible on Console");
    check(app.control(scope).visible, "Matrix IQ scope is not visible on Console");
    check(app.control(matrix_bitmap(ui::Bitmap::matrix_detector_phase)).visible &&
          app.control(matrix_console_field(F::matrix_decision)).visible,
          "Matrix phase and receiver decision are not visible on Console");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    constexpr auto completed = "Simulation replay ended after scored Matrix message completion";
    std::optional<BitmapPresentation> observed_data;
    std::optional<BitmapPresentation> observed_phase;
    bool observed_decision = false;
    while (std::chrono::steady_clock::now() < deadline && app.field(F::matrix_status).text != completed) {
        app.tick();
        if (!observed_decision &&
            app.field(F::matrix_decision).text.find("DATA accepted · word 173\nOrdinal 0") != std::string::npos) {
            observed_decision = true;
            auto current = app.bitmap(waterfall, 256);
            if (current.caption.find("Position ") != std::string::npos)
                observed_data = std::move(current);
            const auto& phase = matrix_bitmap(ui::Bitmap::matrix_detector_phase);
            observed_phase = app.bitmap(phase, 256);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.field(F::matrix_status).text == completed &&
          app.field(F::matrix_results).text.find("word 173") != std::string::npos &&
          app.field(F::matrix_results).text.find("MESSAGE COMPLETE") != std::string::npos,
          "Matrix simulation did not complete its receiver stream and quiet-slot closure");
    check(app.field(F::matrix_decision).text.starts_with("Message complete\nOrdinal "),
          "Matrix Console did not show the latest completion receipt after two quiet blocks");
    check(app.field(F::matrix_processing).text.find("CPU assignments") != std::string::npos &&
          app.field(F::matrix_processing).text.find("workers") != std::string::npos &&
          app.field(F::matrix_processing).text.find("samples") != std::string::npos,
          "Matrix processing summary did not publish CPU assignment work");

    check(observed_decision && observed_data && observed_data->revision > 0,
          "Matrix simulation did not publish detector rows to the waterfall");
    check(observed_phase && observed_phase->revision > 0 &&
          observed_phase->caption.find("Phase") != std::string::npos,
          "Matrix phase plot did not render the admitted DATA receipt during replay");
    check(app.bitmap(scope, 256).caption.find("Observed IQ · sample ") != std::string::npos,
          "Matrix IQ scope did not retain real received samples in replay");
    const auto& phase = matrix_bitmap(ui::Bitmap::matrix_detector_phase);
    const auto quiet_phase = app.bitmap(phase, 256);
    check(quiet_phase.caption == "Scored absence",
          "Matrix Console phase plot did not follow the quiet completion receipt");
    BitmapImage data_phase_image(256, 96), quiet_phase_image(256, 96);
    observed_phase->source.paint(full_bitmap_request(256, 96, false, true),
        [&](unsigned x, unsigned y, PixelBlock block) { data_phase_image.blit(x, y, block); });
    quiet_phase.source.paint(full_bitmap_request(256, 96, false, true),
        [&](unsigned x, unsigned y, PixelBlock block) { quiet_phase_image.blit(x, y, block); });
    check(data_phase_image.pixels() != quiet_phase_image.pixels(),
          "The admitted Matrix receipt did not produce a phase trace");
    BitmapImage image(256, 96);
    observed_data->source.paint(full_bitmap_request(256, 96),
        [&](unsigned x, unsigned y, PixelBlock block) { image.blit(x, y, block); });
    check(!image.pixels().empty() &&
          std::any_of(image.pixels().begin(), image.pixels().end(),
                      [](unsigned char value) { return value != 0; }),
          "Matrix simulation waterfall rendered no detector data");

    const auto received = app.field(F::matrix_results).text;
    app.select_page(ui::Page::matrix_simulation);
    app.activate(tx_preview_control);
    const auto& transmit_preview = matrix_page_bitmap(ui::Bitmap::matrix_tx_preview,
                                                       ui::Page::matrix_simulation);
    const auto preview_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < preview_deadline &&
           app.bitmap(transmit_preview, 256).caption.find("AWGN reference") == std::string::npos) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.bitmap(transmit_preview, 256).caption.find("AWGN reference") != std::string::npos &&
          app.field(F::matrix_results).text == received,
          "Matrix emitted preview did not render independently of receiver history");

    app.select_page(ui::Page::console);
    app.activate(matrix_console_command(C::matrix_replay));
    check(app.field(F::matrix_results).text.find("MESSAGE COMPLETE") == std::string::npos &&
          app.bitmap(phase, 256).caption == "Waiting for receipt",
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
        guarded_waterfall_marks_received_tone();
        simulation_through_application();
        std::cout << "Matrix GUI Application checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
