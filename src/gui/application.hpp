#pragma once
#include "bitmap.hpp"
#include "control_layout.hpp"
#include "ui_document.hpp"
#include "overlay.hpp"
#include "launch_command.hpp"
#include <filesystem>
#include <functional>
#include <memory>
#include <string_view>

namespace datapump::gui {
namespace matrix_ui {struct SatelliteHardware;}
// Raw pointer phases let the shared tuning bar distinguish a click from a
// sweep, pick the half at press time, and reset without recalling a preset.
enum class BitmapPhase { sample, press, release, cancel, reset };
struct Launch {
    bool color=true,simulation=false,smoke=false;
    bool verbose=false; // Developer timing evidence; no persisted GUI control.
    std::filesystem::path verbose_file;
    double audio_test_seconds=0;
    std::string audio_test_device="default";
    std::string virtual_speaker;
    double hold=0,timeout=100,scroll=0;
    ui::Page page=ui::Page::console;
    std::filesystem::path smoke_directory;
    std::optional<launch_command::MatrixLinkPatch> matrix_link;
    bool simulation_only=false; // Lab embedding: no physical-audio mode.
    bool native_stations=true; // A pipe worker has a separate host audio provider.
    bool separate_windows=true;
};
struct WindowSizing {
    int width=ui::default_width,height=ui::default_height;
    int min_width=ui::min_width,min_height=ui::min_height;
    bool fit_display_height=false;
    bool operator==(const WindowSizing&) const = default;
};
WindowSizing initial_window_sizing(const Launch& options);
struct BitmapPresentation {
    BitmapSource source;
    std::uint64_t revision=0;
    std::string title,caption;
    ui::TextTone caption_tone=ui::TextTone::muted;
    // Delay left clicks until release. A drag sends its origin first
    // (dragging, !click), followed by absolute samples (dragging, click).
    bool pannable=false;
};
struct DetachedMonitorPresentation {
    ui::Control plot;
    ui::Field readout=ui::Field::count;
    std::string title,readout_label,quarantine_label;
    bool quarantine_enabled=false;
    ui::ScrollPosition history;
    std::uint64_t open_request=0;
};
struct ControlPresentation {
    const ui::FieldState& state;
    std::string label;
    bool enabled=true,visible=true;
    std::string contextual_help;
    bool copy_on_activate=false;
    std::string_view help(const ui::Control& declaration) const {
        return contextual_help.empty()?std::string_view(declaration.help):std::string_view(contextual_help);
    }
};
struct MenuPresentation {
    std::vector<ui::Option> options;
    bool enabled=false,visible=false;
};
// Shared lifecycle, presentation and workflow. Adapters pump native events,
// translate declared bindings, and render a tick. This facade exposes only the
// toolkit-neutral vocabulary; models, workers and bitmap producers are private.
class Application {
public:
    explicit Application(Launch options);
    Application(Launch options, matrix_ui::SatelliteHardware station);
    ~Application();
    Launch launch;
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    void start();
    ui::SimulationStartup simulation_startup() const;
    bool tick(); // Polls active modems at 25 Hz. True when presentation is due.
    bool idle_view() const; // Adapters may wait longer between event-loop wakeups.
    bool audio_allowed() const; // Also covers audio devices provided by a host.
    bool finished() const;
    int result() const;
    void close();
    bool closing() const;
    void edit(ui::Field field,std::string text);
    void edit(const ui::Control& control,std::string text);
    void preset(const ui::Control& control,const std::string& id);
    void select(ui::Field field,std::string option_id);
    void select(const ui::Control& control,std::string option_id);
    void toggle(ui::Field field,bool value);
    void toggle(const ui::Control& control,bool value);
    void scroll(const ui::Control& control,int position,bool dragging);
    void activate(ui::Command command);
    void activate(const ui::Control& control);
    void press(const ui::Control& control,bool down);
    // Focused main-window edges run before ordinary control navigation.
    // Always forward releases, even if modifiers changed during a press.
    bool key_edges_active() const;
    bool key_edge(ui::KeyStroke stroke,bool down,bool repeat=false);
    void release_keys();
    void scroll_detached_monitor(int wheel);
    void seek_detached_monitor(int position,bool dragging=false);
    void gesture(const ui::Control& control,ui::Command command);
    void bitmap_pointer(const ui::Control& control,unsigned x,unsigned y,unsigned width,unsigned height,
        bool click,std::uint64_t revision,bool detached=false,bool dragging=false,bool right=false,
        BitmapPhase phase=BitmapPhase::sample);
    void bitmap_wheel(const ui::Control&,int steps,std::uint64_t revision,unsigned width,
                      unsigned y,unsigned height);
    void text_hover(const ui::Control& control,std::size_t byte_offset,std::uint64_t text_revision);
    std::optional<DetachedMonitorPresentation> detached_monitor() const;
    void close_detached_monitor();
    void detached_monitor_quarantine();
    void set_local_key_files_available(bool);
    std::shared_ptr<const ui::OverlayDefinition> overlay() const;
    void show_overlay(ui::OverlayDefinition definition);
    void dismiss_overlay();
    bool overlay_key(ui::KeyStroke key,bool service_active=false,bool popup_active=false);
    ui::OverlayLayers overlay_layers(bool service_active=false) const;
    void set_service_active(bool active);
    // Native callbacks use scoped dispatch. Programmatic activate/select_page
    // remain available to shared workflows independently of displayed layers.
    void dispatch(ui::Command command,std::uint64_t surface=0);
    void navigate(ui::Page page);
    ui::ControlLayout control_layout(const ui::Control& control,int width,int height,
        std::span<const ui::Control> declarations=ui::console_screen()) const;
    WindowSizing window_sizing() const;
    ui::Rect page_bounds(int width,int height) const;
    ui::Rect tabs_bounds(int width,int height) const;
    std::vector<ui::TabLayout> tab_layout(int width,int height) const;
    ControlPresentation control(const ui::Control& control) const;
    MenuPresentation menu(std::span<const ui::Control* const> items) const;
    void select_menu(std::span<const ui::Control* const> items,const std::string& id);
    const ui::FieldState& field(ui::Field field) const;
    bool enabled(ui::Command command) const;
    std::string command_label(ui::Command command) const;
    void complete_service(ui::ServiceResult result);
    void enable_service_completions(bool enabled);
    std::vector<ui::ServiceCompletion> take_service_completions();
    std::vector<ui::ServiceRequest> take_services();
    void report_error(std::string message);
    std::uint64_t revision() const;
    std::uint64_t poll_count() const; // Native event-loop conformance diagnostic.
    // Recheck visibility when a queued navigation arrives after a mode change.
    bool page_visible(ui::Page page) const;
    void select_page(ui::Page page);
    ui::Page page() const;
    bool smoke_passed() const;
    // Pure shared keyboard policy for asynchronous renderers that must decide
    // whether to consume the native key event before dispatch can complete.
    bool submit_gesture(const ui::Control& control,bool ctrl,bool shift) const;
    bool submit(const ui::Control& control,bool ctrl,bool shift);
    // Nonzero only for the clipboard request created by this activation.
    std::uint64_t activate_record(const ui::Control& control,const std::string& id);
    BitmapPresentation bitmap(const ui::Control& control,unsigned pixel_width=640,
                              unsigned pixel_height=0,bool detached=false) const;
    std::shared_ptr<const ui::DocumentNode> document(ui::Page page,int width);
private:
    void sync_legacy_overlay();
    void install_overlay(ui::OverlayDefinition definition);
    bool accepts_surface(std::uint64_t surface) const;
    bool accepts_input(const ui::Control& control) const;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// Identical flags, defaults and display-free checks for every selected backend.
int gui_main(int argc,char** argv,const char* backend,const std::function<int(Launch)>& run,
             const char* program_name="datapump-gui");
void gui_self_check();
}
