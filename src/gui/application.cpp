#include "application.hpp"
#include "controller.hpp"
#include "fast/clock_command.hpp"
#include "fast/controller.hpp"
#include "fast/screen.hpp"
#include "legacy/controller.hpp"
#include "legacy/screen.hpp"
#include "matrix/controller.hpp"
#include "matrix/activity_window.hpp"
#include "matrix/screen.hpp"
#include "bitmap_sources.hpp"
#include "gui_smoke.hpp"
#include "../audio_trace.hpp"
#include "audio_diagnostic.hpp"
#include <condition_variable>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include "inspection_page.hpp"
#include "link_planner_page.hpp"
#include "text_policy.hpp"
#include "screen_overlay.hpp"
#include "datapump/tuning.hpp"
#include <algorithm>
#include <chrono>
#include <charconv>
#include <limits>
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>

namespace datapump::gui {
using Clock=std::chrono::steady_clock;
namespace {
bool is_matrix_page(ui::Page page) {
    return page==ui::Page::matrix_setup||page==ui::Page::matrix_simulation||
           page==ui::Page::matrix_processing||page==ui::Page::matrix_transmission||
           page==ui::Page::matrix_fhss||page==ui::Page::matrix_test_suite;
}
bool starts_in_matrix(const Launch& launch) {
    return !launch.require_gpu&&!launch.finite_duplex&&!launch.smoke&&
        (launch.matrix_link||is_matrix_page(launch.page));
}
constexpr WindowSizing matrix_window_sizing{
    .width=ui::default_width,.height=ui::matrix_default_height,
    .min_width=ui::min_width,.min_height=ui::matrix_min_height,.fit_display_height=true};
}
struct Application::Impl {
    explicit Impl(const Launch& launch):controller({launch.simulation||launch.smoke,launch.smoke,launch.settings,launch.require_gpu,launch.finite_duplex,launch.simulation_only}),
        fast_controller([this] {
            if(legacy_controller.active())return false;
            // The first attempt can initiate asynchronous device closure.
            // Remember that attempt even before its acknowledgement arrives.
            audio_suspended=true;return controller.try_suspend_capture();
        },launch.simulation_only),legacy_controller([this] {
            if(fast_controller.active())return false;
            audio_suspended=true;return controller.try_suspend_capture();
        }),matrix_controller([this] {
            if(fast_controller.active()||legacy_controller.active())return false;
            audio_suspended=true;return controller.try_suspend_capture();
        },[this] {return controller.selected_matrix_key();},launch.simulation_only,[this] {return resources.history();}) {
        if(launch.simulation)matrix_controller.select(ui::Field::matrix_source,"simulation");
        if(launch.matrix_link)matrix_controller.load_link_settings(*launch.matrix_link);
        if(controller.matrix_key_ready())matrix_key_selection={controller.field(ui::Field::key).selected,
            controller.field(ui::Field::key_path).text};
        matrix_key_revision=controller.matrix_key_revision();
        matrix_private=matrix_controller.private_ready();
    }
    // Outlives every controller/audio worker, so its footer follows their joins.
    std::unique_ptr<audio::trace::Scope> trace;
    Controller controller;
    fast_ui::Controller fast_controller;
    legacy_ui::Controller legacy_controller;
    ResourceMonitor resources;
    matrix_ui::Controller matrix_controller;
    bool audio_suspended=false;
    std::size_t device_count=0;
    BitmapSources bitmaps;
    Clock::time_point next=Clock::now(),next_presentation=next,started=next,completed=next;
    std::unique_ptr<Smoke> smoke;
    bool started_session=false,passed=false;
    std::string traced_error;
    Clock::time_point next_trace=Clock::now();
    std::uint64_t poll_count=0,presentation_revision=0;
    std::shared_ptr<const ui::OverlayDefinition> overlay;
    std::uint64_t overlay_generation=0;
    bool service_active=false;
    ui::FieldState developer_mode,shellcode_mode,fast_mode;
    // Invalidate copies already handed to an adapter before it dispatches
    // them. Cancelling only the eventual reply would be too late.
    void revoke_clipboard() {
        for(auto it=service_routes.begin();it!=service_routes.end();) {
            const auto& route=it->second;
            if(!route.valid) {++it;continue;}
            *route.valid=false;
            ui::ServiceResult cancelled{route.original,true,{},{}};
            if(route.source==ui::ScreenScope::fast)fast_controller.complete_service(std::move(cancelled));
            else if(route.source==ui::ScreenScope::matrix)matrix_controller.complete_service(std::move(cancelled));
            else controller.complete_service(std::move(cancelled));
            it=service_routes.erase(it);
        }
    }
    void set_shellcode(bool value) {
        if(value&&(!developer_mode.checked||(matrix_selected()&&!matrix_controller.private_ready())))return;
        if(shellcode_mode.checked==value)return;
        shellcode_mode.checked=value;
        if(!value)revoke_clipboard();
        controller.set_shellcode_mode(value&&!matrix_selected());
        fast_controller.set_shellcode_mode(value&&!matrix_selected());
        legacy_controller.set_shellcode_mode(value&&!matrix_selected());
        matrix_controller.set_shellcode_mode(value&&matrix_selected());
        bitmaps.update(controller);
        ++presentation_revision;
    }
    bool fast_selected() const {return fast_mode.selected=="fast";}
    bool legacy_selected() const {return fast_mode.selected=="legacy";}
    bool regular_selected() const {return fast_mode.selected=="robust";}
    bool matrix_selected() const {return fast_mode.selected=="matrix";}
    void update_shellcode_availability() {
        shellcode_mode.enabled=developer_mode.checked&&(!matrix_selected()||matrix_controller.private_ready());
    }
    struct Modem {
        const char* id;
        const char* label;
        ui::SimulationStartup (*simulation_startup)(const Impl&);
    };
    static const Modem modems[];
    bool auxiliary_active() const {return fast_controller.active()||legacy_controller.active()||matrix_controller.active();}
    bool matrix_key_controls_available() const {
        return matrix_selected()&&!fast_controller.active()&&!legacy_controller.active()&&
            !matrix_controller.transmitting()&&(!matrix_controller.active()||matrix_controller.listening());
    }
    ui::FieldState matrix_security{.options={{"amateur","Public Amateur"},{"private","Private keyfile"}}};
    ui::FieldState matrix_key_status;
    ui::FieldState matrix_observer_ratio;
    std::pair<std::string,std::string> matrix_key_selection;
    std::uint64_t matrix_key_revision=0;
    bool matrix_private=false;
    void sync_matrix_key() {
        const auto selection=controller.matrix_key_ready()?
            std::pair{controller.field(ui::Field::key).selected,controller.field(ui::Field::key_path).text}:
            std::pair<std::string,std::string>{};
        const auto revision=controller.matrix_key_revision();
        if(matrix_key_selection==selection&&matrix_key_revision==revision) {
            update_shellcode_availability();return;
        }
        matrix_key_selection=selection;matrix_key_revision=revision;
        if(matrix_selected())set_shellcode(false);
        matrix_controller.key_changed(matrix_private);
        matrix_private=matrix_controller.private_ready();
        update_shellcode_availability();
    }
    ui::Page regular_page=ui::Page::console;
    std::uint64_t mode_generation=0,next_service=0;
    struct ServiceRoute {std::uint64_t original,generation;ui::ScreenScope source;bool matrix;std::shared_ptr<bool> valid;ui::ServiceKind kind;};
    bool service_completions_enabled=false;
    std::map<std::pair<ui::ScreenScope,std::uint64_t>,std::uint64_t> service_completion_routes;
    std::map<std::uint64_t,ServiceRoute> service_routes;
    ui::Page page=ui::Page::console;
    struct Document {
        std::shared_ptr<const Inspection> model;
        std::shared_ptr<const ui::DocumentNode> root;
        std::size_t first=0;
        int width=0;
        bool closing=false;
        std::string pending;
    };
    std::map<ui::Page,Document> documents;
    struct PlannerDocument {
        std::shared_ptr<const planner::Model> model;
        std::shared_ptr<const planner::Model> previous;
        std::shared_ptr<const ui::DocumentNode> root;
        int width=0;
        bool details=false,draft=false,closing=false,can_load=false,can_sample=false;
    } planner_document;
};
const Application::Impl::Modem Application::Impl::modems[]={
    {"fast","Fast Modem",[](const Impl& app){return app.fast_controller.simulation_startup();}},
    {"robust","Robust Modem",[](const Impl& app){return app.controller.simulation_startup();}},
    {"legacy","Legacy Modem",nullptr},
    {"matrix","Matrix Modem",[](const Impl& app){return app.matrix_controller.simulation_startup();}}
};
Application::Application(Launch options):launch(std::move(options)),impl_(std::make_unique<Impl>(launch)) {
    // Smoke runs exercise every page; ordinary launches start with the simpler view.
    impl_->developer_mode.checked=launch.smoke;
    impl_->controller.set_developer_mode(launch.smoke);
    impl_->fast_controller.set_developer_mode(launch.smoke);
    impl_->shellcode_mode.visible=launch.smoke;
    const bool robust_required=launch.require_gpu||launch.finite_duplex;
    for(const auto& modem:Impl::modems) {
        std::string label=modem.label;
        const bool supports_mode=!launch.simulation_only||modem.simulation_startup;
        if(!supports_mode)label+=" · live audio only";
        impl_->fast_mode.options.push_back({modem.id,std::move(label),
            supports_mode&&(!robust_required||std::string_view(modem.id)=="robust")});
    }
    // Explicit Robust simulation/settings/page launches keep their requested work.
    if(starts_in_matrix(launch))
        impl_->fast_mode.selected="matrix";
    else
        impl_->fast_mode.selected=robust_required||launch.simulation_only||launch.simulation||launch.smoke||
            launch.settings||launch.page!=ui::Page::console?"robust":"fast";
    impl_->fast_mode.enabled=std::ranges::count_if(impl_->fast_mode.options,&ui::Option::enabled)>1;
    impl_->update_shellcode_availability();
    select_page(launch.page);
}
Application::~Application()=default;
ui::SimulationStartup Application::simulation_startup() const {
    if(!impl_->started_session)return {};
    const auto mode=std::ranges::find(Impl::modems,impl_->fast_mode.selected,&Impl::Modem::id);
    if(mode==std::end(Impl::modems)||!mode->simulation_startup)
        return {false,"The selected modem has no simulation controller."};
    return mode->simulation_startup(*impl_);
}
WindowSizing initial_window_sizing(const Launch& options) {
    if(starts_in_matrix(options))return matrix_window_sizing;
    const bool fast=!(options.require_gpu||options.finite_duplex||options.simulation_only||options.simulation||
        options.smoke||options.settings||options.matrix_link||options.page!=ui::Page::console);
    return fast?WindowSizing{ui::default_width,ui::fast_default_height,ui::min_width,ui::fast_min_height}:WindowSizing{};
}
WindowSizing Application::window_sizing() const {
    if(impl_->fast_selected())return {ui::default_width,ui::fast_default_height,ui::min_width,ui::fast_min_height};
    if(impl_->legacy_selected())return {ui::legacy_default_width,ui::legacy_default_height,ui::legacy_min_width,ui::legacy_min_height};
    if(impl_->matrix_selected())return matrix_window_sizing;
    return {ui::default_width,ui::default_height,ui::min_width,ui::min_height};
}
void Application::start() {
    if(impl_->started_session)return;
    if(launch.verbose) {
        impl_->trace=std::make_unique<audio::trace::Scope>(launch.verbose_file);
        std::cerr<<"Verbose timing trace: "<<impl_->trace->path()<<'\n';
        audio::trace::record("gui_start",[&](auto& f){f.add("version",DATAPUMP_VERSION);
            f.add("simulation",launch.simulation);});
    }
    impl_->started_session=true;
    impl_->next=impl_->next_presentation=impl_->started=Clock::now();
    if(launch.smoke)impl_->smoke=std::make_unique<Smoke>();
    impl_->controller.start(impl_->regular_selected());
    if(impl_->regular_selected()||impl_->matrix_selected())impl_->resources.start();
    impl_->audio_suspended=!impl_->regular_selected();
    impl_->bitmaps.update(impl_->controller);
    if(impl_->fast_selected()&&!launch.simulation&&!launch.smoke)impl_->fast_controller.set_selected(true);
    if(impl_->matrix_selected()&&!launch.smoke)impl_->matrix_controller.selected(true);
}
bool Application::tick() {
    const auto now=Clock::now();
    if(now>=impl_->next) {
        impl_->next=now+std::chrono::milliseconds(40);
        if(impl_->started_session&&(impl_->regular_selected()||impl_->matrix_selected())&&!closing())impl_->resources.start();
        const bool expanded_spectrum = impl_->overlay && std::ranges::any_of(impl_->overlay->controls, [](const auto& control) {
            return control.bitmap==ui::Bitmap::waterfall_detail || control.bitmap==ui::Bitmap::waterfall_helper_detail;
        });
        // A pending keyfile operation invalidates Matrix's key this poll.
        // Wait for auxiliary workers to release audio before using the input.
        impl_->controller.poll(expanded_spectrum,impl_->regular_selected()&&impl_->page==ui::Page::planner,
            !impl_->auxiliary_active());
        const auto& devices=impl_->controller.audio_devices();
        if(impl_->device_count!=devices.size()) {
            impl_->fast_controller.set_devices(devices);impl_->legacy_controller.set_devices(devices);
            impl_->matrix_controller.set_devices(devices);
            impl_->device_count=devices.size();
        }
        impl_->sync_matrix_key();
        impl_->fast_controller.poll();impl_->legacy_controller.poll();impl_->matrix_controller.poll();impl_->bitmaps.update(impl_->controller);
        if(impl_->audio_suspended&&!impl_->auxiliary_active()&&impl_->regular_selected()) {
            impl_->controller.resume_capture();impl_->audio_suspended=false;
        }
        ++impl_->poll_count;
        if(impl_->smoke&&!closing()) {
            impl_->smoke->step(impl_->controller, &impl_->bitmaps);
            if(!impl_->passed&&impl_->smoke->done()) {
                impl_->passed=true;impl_->completed=now;select_page(launch.page);
                std::cout<<"Shared GUI smoke passed: editor controls, dropdowns, declarations and native Robust session.\n";
            }
            if(!impl_->passed) {
                const auto& definitions=ui::pages();
                select_page(definitions[static_cast<std::size_t>(std::chrono::duration<double>(now-impl_->started).count())%definitions.size()].id);
            } else if(std::chrono::duration<double>(now-impl_->completed).count()>=launch.hold)close();
        }
    }
    if(now<impl_->next_presentation)return false;
    impl_->next_presentation=now+std::chrono::milliseconds(100);
    return true;
}
bool Application::finished() const { return impl_->controller.ready_to_close()&&impl_->fast_controller.ready_to_close()&&impl_->legacy_controller.ready_to_close()&&impl_->matrix_controller.ready_to_close(); }
int Application::result() const { return launch.smoke&&!impl_->passed?1:0; }
void Application::close() {
    dismiss_overlay();
    impl_->revoke_clipboard();
    impl_->resources.stop();
    impl_->controller.close();impl_->fast_controller.close();impl_->legacy_controller.close();impl_->matrix_controller.close();
    impl_->service_routes.clear();impl_->service_completion_routes.clear();
}
bool Application::closing() const { return impl_->controller.closing(); }
void Application::edit(ui::Field field,std::string text) {
    if(closing()||field==ui::Field::count||!this->field(field).visible)return;
    if(legacy_ui::owns(field)) {if(impl_->legacy_selected())impl_->legacy_controller.edit(field,std::move(text));}
    else if(fast_ui::owns(field)) {if(impl_->fast_selected()&&!impl_->legacy_controller.active())impl_->fast_controller.edit(field,std::move(text));}
    else if(matrix_ui::owns(field)) {if(impl_->matrix_selected())impl_->matrix_controller.edit(field,std::move(text));}
    else if(impl_->regular_selected()&&!impl_->auxiliary_active())impl_->controller.edit(field,std::move(text));
}
void Application::edit(const ui::Control& declaration,std::string text) {
    if(declaration.field==ui::Field::count||declaration.read_only||!accepts_input(declaration))return;
    if(const auto problem=ui::edit_error(declaration,text);!problem.empty()) {report_error(problem);return;}
    edit(declaration.field,std::move(text));
}
void Application::preset(const ui::Control& declaration,const std::string& id) {
    if(declaration.kind!=ui::Kind::text||declaration.read_only||!accepts_input(declaration))return;
    const auto& options=control(declaration).state.options;
    const auto found=std::find_if(options.begin(),options.end(),[&](const auto& option){return option.id==id&&option.enabled;});
    if(found==options.end())return;
    if(declaration.field==ui::Field::matrix_fec_channel&&id=="suggest") {
        impl_->matrix_controller.suggest_fec_channel();
        return;
    }
    if(declaration.field==ui::Field::matrix_radio_fsk) {
        if(const auto problem=ui::edit_error(declaration,found->id);!problem.empty()) {report_error(problem);return;}
        impl_->matrix_controller.preset_transmit_power(found->id);
        return;
    }
    if(declaration.field==ui::Field::matrix_link_rf_shift) {
        edit(declaration,launch_command::format_matrix_rf_shift(launch_command::parse_matrix_rf_shift(found->id)));
        return;
    }
    edit(declaration,found->id);
    if(!fast_ui::owns(declaration.field)&&!legacy_ui::owns(declaration.field))impl_->controller.commit_target(declaration.field);
}
void Application::select(ui::Field field,std::string id) {
    if(closing()||field==ui::Field::count||!this->field(field).visible)return;
    if(field==ui::Field::fast_mode) {
        const auto& mode=impl_->fast_mode;
        const auto option=std::ranges::find(mode.options,id,&ui::Option::id);
        if(!mode.enabled||option==mode.options.end()||!option->enabled||mode.selected==id)return;
        dismiss_overlay();++impl_->mode_generation;
        impl_->revoke_clipboard();
        // A received-content exception must be explicitly enabled in Matrix.
        if(impl_->matrix_selected()||id=="matrix")impl_->set_shellcode(false);
        if(impl_->regular_selected()) {
            impl_->regular_page=impl_->page;
            impl_->audio_suspended=true;
            (void)impl_->controller.try_suspend_capture();
        }
        if(impl_->legacy_selected())impl_->legacy_controller.selected(false);
        if(impl_->fast_selected())impl_->fast_controller.set_selected(false);
        if(impl_->matrix_selected())impl_->matrix_controller.selected(false);
        impl_->page=ui::Page::console;
        impl_->fast_mode.selected=std::move(id);
        impl_->sync_matrix_key();
        if(impl_->legacy_selected())impl_->legacy_controller.selected(true);
        if(impl_->fast_selected()&&impl_->started_session&&(launch.simulation_only||(!launch.simulation&&!launch.smoke)))
            impl_->fast_controller.set_selected(true);
        if(impl_->matrix_selected()&&impl_->started_session&&!launch.smoke)
            impl_->matrix_controller.selected(true);
        if(impl_->regular_selected()) {
            select_page(impl_->regular_page);
            if(impl_->audio_suspended&&!impl_->auxiliary_active()) {
                impl_->controller.resume_capture();impl_->audio_suspended=false;
            }
        }
        ++impl_->presentation_revision;
    } else if(field==ui::Field::matrix_key) {
        if(impl_->matrix_key_controls_available()) {
            impl_->controller.select(ui::Field::key,std::move(id));impl_->sync_matrix_key();
        }
    } else if(field==ui::Field::matrix_security) {
        if(!impl_->matrix_key_controls_available()||id==impl_->controller.matrix_key_security())return;
        if(id=="amateur")activate(ui::Command::load_amateur);
        else if(id=="private")activate(ui::Command::open_keyfile);
    } else if(legacy_ui::owns(field)) {if(impl_->legacy_selected())impl_->legacy_controller.select(field,std::move(id));}
    else if(fast_ui::owns(field)) {if(impl_->fast_selected()&&!impl_->legacy_controller.active())impl_->fast_controller.select(field,std::move(id));}
    else if(matrix_ui::owns(field)) {
        if(!impl_->matrix_selected())return;
        impl_->matrix_controller.select(field,std::move(id));
        if(!page_visible(page()))select_page(ui::Page::console);
    }
    else if(impl_->regular_selected()&&!impl_->auxiliary_active()) {
        impl_->controller.select(field,std::move(id));impl_->sync_matrix_key();
    }
}
void Application::select(const ui::Control& declaration,std::string id) {
    if((declaration.kind==ui::Kind::choice||declaration.kind==ui::Kind::list)&&accepts_input(declaration))
        select(declaration.field,std::move(id));
}
void Application::toggle(ui::Field field,bool value) {
    if(closing()||field==ui::Field::count||!this->field(field).visible)return;
    // The modem selector only accepts choice IDs; obsolete toggle callbacks are inert.
    if(field==ui::Field::fast_mode)return;
    if(legacy_ui::owns(field)) {
        if(impl_->legacy_selected())impl_->legacy_controller.toggle(field,value);
    } else if(fast_ui::owns(field)) {
        if(impl_->fast_selected()&&!impl_->legacy_controller.active())impl_->fast_controller.toggle(field,value);
    } else if(matrix_ui::owns(field)) {
        if(impl_->matrix_selected())impl_->matrix_controller.toggle(field,value);
    } else if(field==ui::Field::developer_mode) {
        if(impl_->developer_mode.checked==value)return;
        impl_->developer_mode.checked=value;
        impl_->controller.set_developer_mode(value);
        impl_->fast_controller.set_developer_mode(value);
        impl_->shellcode_mode.visible=value;
        if(!value)impl_->set_shellcode(false);
        impl_->update_shellcode_availability();
        if(!page_visible(page()))select_page(ui::Page::console);
        ++impl_->presentation_revision;
    } else if(field==ui::Field::shellcode_mode) {
        if(impl_->developer_mode.checked&&(!value||!impl_->matrix_selected()||impl_->matrix_controller.private_ready()))
            impl_->set_shellcode(value);
    } else if(impl_->regular_selected()&&!impl_->auxiliary_active())impl_->controller.toggle(field,value);
}
void Application::toggle(const ui::Control& declaration,bool value) {
    if(declaration.kind==ui::Kind::toggle&&accepts_input(declaration))toggle(declaration.field,value);
}
void Application::scroll(const ui::Control& declaration,int position,bool dragging) {
    if(declaration.kind==ui::Kind::scrollbar&&declaration.field==ui::Field::matrix_history_scroll&&
       accepts_input(declaration))impl_->matrix_controller.scroll_history(position,dragging);
}
void Application::activate(ui::Command command) {
    if(closing())return;
    if(legacy_ui::owns(command)) {
        if(impl_->legacy_selected())impl_->legacy_controller.activate(command);
        return;
    }
    if(command==ui::Command::dismiss_overlay) {dismiss_overlay();return;}
    if(command==ui::Command::fast_toggle_qr_expanded||command==ui::Command::toggle_qr_expanded) {
        if(enabled(command)) {
            if(impl_->overlay)dismiss_overlay();
            else if(command==ui::Command::fast_toggle_qr_expanded)
                show_overlay(ui::qr_overlay_definition(ui::Bitmap::fast_qr,ui::ScreenScope::fast));
            else if(impl_->matrix_selected())
                show_overlay(ui::qr_overlay_definition(ui::Bitmap::matrix_qr,ui::ScreenScope::matrix));
            else show_overlay(ui::qr_overlay_definition());
        }
        return;
    }
    if(impl_->matrix_selected()&&(command==ui::Command::open_keyfile||command==ui::Command::generate_keyfile||
       command==ui::Command::load_amateur||command==ui::Command::show_key_folder||
       command==ui::Command::acknowledge_key_failure)) {
        if(!enabled(command))return;
        impl_->controller.activate(command);impl_->sync_matrix_key();return;
    }
    if(fast_ui::owns(command)) {
        if(impl_->fast_selected()&&!impl_->legacy_controller.active())impl_->fast_controller.activate(command);
        return;
    }
    if(matrix_ui::owns(command)) {
        if(!impl_->matrix_selected())return;
        if(command==ui::Command::matrix_load_link_command&&!enabled(command))return;
        impl_->matrix_controller.activate(command);
        if(!page_visible(page()))select_page(ui::Page::console);
        return;
    }
    if(!impl_->regular_selected()||impl_->auxiliary_active())return;
    if(command==ui::Command::toggle_waterfall_expanded) {
        if(!enabled(command))return;
        if(impl_->overlay)dismiss_overlay();else show_overlay(ui::waterfall_overlay_definition());
    } else if(command==ui::Command::toggle_helper_waterfall_expanded) {
        if(!enabled(command))return;
        if(impl_->overlay)dismiss_overlay();else show_overlay(ui::helper_waterfall_overlay_definition());
    } else if(command==ui::Command::dismiss_overlay) {
        dismiss_overlay();
    } else {impl_->controller.activate(command);impl_->sync_matrix_key();}
}
void Application::activate(const ui::Control& declaration) {
    if(accepts_input(declaration))activate(declaration.command);
}
void Application::gesture(const ui::Control& declaration,ui::Command command) {
    if(command==ui::Command::none)return;
    if(command!=declaration.click&&command!=declaration.right_click&&command!=declaration.double_click&&
       command!=declaration.wheel_up&&command!=declaration.wheel_down&&
       command!=declaration.ctrl_wheel_up&&command!=declaration.ctrl_wheel_down)return;
    if(accepts_input(declaration)&&enabled(command))activate(command);
}
std::shared_ptr<const ui::OverlayDefinition> Application::overlay() const {return impl_->overlay;}
void Application::show_overlay(ui::OverlayDefinition definition) {
    if(closing()||impl_->legacy_selected())return;
    if(impl_->matrix_selected())impl_->matrix_controller.end_history_drag();
    for(const auto& binding:definition.policy.keys)
        if(binding.stroke.key==ui::Key::other)throw std::invalid_argument("Overlay key bindings require a named key");
    definition.generation=++impl_->overlay_generation;
    for(auto& control:definition.controls)control.surface=definition.generation;
    impl_->overlay=std::make_shared<const ui::OverlayDefinition>(std::move(definition));
    ++impl_->presentation_revision;
}
void Application::dismiss_overlay() {
    if(impl_->overlay) {impl_->overlay.reset();++impl_->presentation_revision;}
}
bool Application::overlay_key(ui::KeyStroke key,bool service_active,bool popup_active) {
    if(closing())return false;
    const auto action=ui::overlay_key_action(impl_->overlay.get(),key,service_active||impl_->service_active,popup_active);
    if(action.consumed&&action.command!=ui::Command::none&&enabled(action.command))activate(action.command);
    return action.consumed;
}
ui::OverlayLayers Application::overlay_layers(bool service_active) const {
    return ui::overlay_layers(impl_->overlay.get(),service_active||impl_->service_active);
}
void Application::set_service_active(bool active) {impl_->service_active=active;}
bool Application::accepts_surface(std::uint64_t surface) const {
    if(closing()||impl_->service_active)return false;
    if(surface)return impl_->overlay&&impl_->overlay->generation==surface;
    const auto layers=overlay_layers();return layers.enable_background;
}
void Application::dispatch(ui::Command command,std::uint64_t surface) {
    if(accepts_surface(surface)&&enabled(command))activate(command);
}
void Application::navigate(ui::Page page) {if(accepts_surface(0))select_page(page);}
ui::ControlLayout Application::control_layout(const ui::Control& declaration,int width,int height,
        std::span<const ui::Control> declarations) const {
    return ui::control_layout(declaration,control(declaration).state,width,height,declarations,
                              field(ui::Field::transmit_scope).visible,field(ui::Field::force_transmit).visible,
                              page_bounds(width,height),impl_->matrix_selected()&&impl_->developer_mode.checked);
}
ui::Rect Application::page_bounds(int width,int height) const {
    if(impl_->fast_selected())return ui::fast_page_rect(width,height);
    if(impl_->matrix_selected())return ui::matrix_page_rect(width,height);
    return ui::page_rect(width,height);
}
ui::Rect Application::tabs_bounds(int width,int height) const {
    if(impl_->fast_selected()||impl_->matrix_selected())
        return {ui::margin,ui::fast_page_top-28,width-2*ui::margin,28};
    return ui::tabs_rect(width,height);
}
std::vector<ui::TabLayout> Application::tab_layout(int width,int height) const {
    auto result=ui::tab_layout(width,height,ui::pages());
    const bool matrix=impl_->matrix_selected();
    for(auto& tab:result)tab.visible=page_visible(tab.page);
    if(matrix) {
        const auto suite=std::ranges::find(result,ui::Page::matrix_test_suite,&ui::TabLayout::page);
        if(suite!=result.end())std::rotate(suite,suite+1,result.end());
    }
    const auto bounds=tabs_bounds(width,height);
    if(impl_->fast_selected()||matrix) {
        int total_width=0;
        for(const auto& tab:result)if(tab.visible)total_width+=tab.frame.w;
        int available=total_width;
        if(matrix) {
            const bool developer=impl_->developer_mode.checked;
            const auto controls=ui::DesktopLayout(width,height,true,false,developer);
            const auto& choice=controls[developer?ui::Slot::matrix_link_preset:ui::Slot::matrix_qr_brightness];
            available=std::clamp(choice.x-bounds.x-8,0,total_width);
        }
        int used=0;
        int x=bounds.x;
        for(auto& tab:result) {
            tab.frame.x=x;
            tab.frame.y=bounds.y;
            if(!tab.visible)continue;
            used+=tab.frame.w;
            const int end=bounds.x+used*available/total_width;
            tab.frame.w=end-x;
            x=end;
        }
    }
    return result;
}
bool Application::page_visible(ui::Page page) const {
    const bool fast_page=page==ui::Page::fast_modem||page==ui::Page::fast_simulation;
    const bool matrix_page=is_matrix_page(page);
    if(impl_->fast_selected()) {
        if(page!=ui::Page::console&&!fast_page)return false;
    } else if(impl_->matrix_selected()) {
        if(page!=ui::Page::console&&!matrix_page)return false;
        if(launch.simulation_only&&page==ui::Page::matrix_transmission)return false;
        if(page==ui::Page::matrix_fhss)return field(ui::Field::matrix_fhss).selected=="fake-list";
    } else if(!impl_->regular_selected()||fast_page||matrix_page)return false;
    const auto& definitions=ui::pages();
    const auto found=std::find_if(definitions.begin(),definitions.end(),[&](const auto& item){return item.id==page;});
    return found!=definitions.end()&&(!found->developer_only||impl_->developer_mode.checked);
}
bool Application::accepts_input(const ui::Control& declaration) const {
    if(!accepts_surface(declaration.surface)||(!declaration.surface&&!declaration.persistent&&declaration.page!=page()))return false;
    const auto view=control(declaration);
    return view.enabled&&view.visible;
}
ControlPresentation Application::control(const ui::Control& declaration) const {
    static const ui::FieldState empty;
    const auto& state=declaration.field==ui::Field::count?empty:field(declaration.field);
    ControlPresentation view{state,declaration.label,state.enabled,state.visible};
    if(declaration.developer_only&&!impl_->developer_mode.checked)view.visible=false;
    if(declaration.command==ui::Command::matrix_previous_text_page||declaration.command==ui::Command::matrix_next_text_page)
        view.visible=view.visible&&(impl_->matrix_controller.enabled(ui::Command::matrix_previous_text_page)||
                                    impl_->matrix_controller.enabled(ui::Command::matrix_next_text_page));
    if(impl_->developer_mode.checked&&
       (declaration.field==ui::Field::matrix_qr_brightness||declaration.bitmap==ui::Bitmap::matrix_qr))
        view.visible=false;
    // These controls sit in the tab bar, outside the Console page's widget
    // container, but their contents belong only to the Console.
    if((declaration.field==ui::Field::matrix_qr_brightness||declaration.field==ui::Field::matrix_link_preset)&&
       page()!=ui::Page::console)
        view.visible=false;
    if(!declaration.surface&&!declaration.persistent&&!page_visible(declaration.page))view.visible=false;
    if(!declaration.surface&&(declaration.field==ui::Field::planner_target||declaration.field==ui::Field::planner_command||
                             declaration.field==ui::Field::search_arithmetic||declaration.field==ui::Field::receiver_strategy||
                             declaration.field==ui::Field::receiver_cpu_budget))
        view.visible=view.visible&&page()==ui::Page::planner;
    if(declaration.surface) {
        view.visible=view.visible&&impl_->overlay&&impl_->overlay->generation==declaration.surface;
    }
    view.enabled=view.enabled&&accepts_surface(declaration.surface);
    if(declaration.field==ui::Field::wrong_key_admission) {
        view.visible=view.visible&&impl_->regular_selected();
        view.enabled=view.enabled&&impl_->regular_selected();
    }
    if(declaration.field==ui::Field::gpu) {
        if(impl_->auxiliary_active())view.enabled=false;
        if(impl_->matrix_selected())view.visible=false;
    }
    if(declaration.field==ui::Field::live_noise_dbfs_hz&&field(ui::Field::simulation).selected=="yes")
        view.enabled=false;
    if(declaration.kind==ui::Kind::label&&declaration.field!=ui::Field::count) {
        view.label=state.text;
        if(declaration.field==ui::Field::fast_status || declaration.field==ui::Field::status) {
            const auto& key_notice=field(declaration.field==ui::Field::fast_status?ui::Field::fast_key_path:ui::Field::key_path).text;
            if(key_notice.starts_with("WARNING: OS-only entropy") && !view.label.starts_with("WARNING: OS-only entropy"))
                view.label="WARNING: OS-only entropy · "+view.label;
            else if(key_notice.starts_with("WARNING - Amateur") && view.label.find("Public amateur key")==std::string::npos)
                view.label="WARNING: Amateur key is public · "+view.label;
        }
    }
    if(declaration.kind==ui::Kind::text&&!state.display_text.empty()) {
        if(declaration.field==ui::Field::matrix_signal_detail)view.label=state.display_text;
        else if(declaration.field==ui::Field::doppler)view.label="Doppler · "+state.display_text;
        else if(declaration.field==ui::Field::helper_power)view.label="Helper Carrier Power · "+state.display_text;
        else if(declaration.field==ui::Field::snr||declaration.field==ui::Field::planner_target)
            view.label+=" · Budget target "+state.display_text;
        else if(declaration.field==ui::Field::audio_sample_rate||declaration.field==ui::Field::matrix_message_bits)
            view.label+=" · "+state.display_text;
    }
    if(declaration.kind==ui::Kind::text&&
       (declaration.field==ui::Field::matrix_message_text||declaration.field==ui::Field::matrix_message_bits)) {
        const auto& mode=field(ui::Field::matrix_editor_mode).selected;
        const bool text=declaration.field==ui::Field::matrix_message_text;
        if(text&&mode=="file")view.label="File → "+impl_->matrix_controller.attachment_label();
        else if((text&&mode=="text")||(!text&&mode=="bits"))view.label+=" →";
    }
    if(declaration.scope==ui::ScreenScope::matrix&&
       (declaration.bitmap==ui::Bitmap::matrix_scope||declaration.bitmap==ui::Bitmap::matrix_waterfall))
        view.label=impl_->matrix_controller.bitmap_title(declaration.bitmap);
    if(declaration.kind==ui::Kind::action) {
        const auto current=matrix_ui::owns(declaration.command)?
            impl_->matrix_controller.command_label(declaration.command):
            fast_ui::owns(declaration.command)?
                impl_->fast_controller.command_label(declaration.command,view.visible&&declaration.page==page()):
                command_label(declaration.command);
        if(!current.empty())view.label=current;
        const bool available=enabled(declaration.command);
        view.enabled=view.enabled&&available;
        if(declaration.command==ui::Command::acknowledge_key_failure||declaration.command==ui::Command::matrix_toggle_signal_text)
            view.visible=view.visible&&available;
        if(declaration.command==ui::Command::matrix_file_draft)
            view.visible=view.visible&&impl_->matrix_controller.has_attachment();
    }
    if(declaration.scope==ui::ScreenScope::regular) {
        view.visible=view.visible&&impl_->regular_selected();
        view.enabled=view.enabled&&!impl_->auxiliary_active();
    } else if(declaration.scope==ui::ScreenScope::fast) {
        view.visible=view.visible&&impl_->fast_selected();
        view.enabled=view.enabled&&!impl_->legacy_controller.active();
    } else if(declaration.scope==ui::ScreenScope::matrix) {
        view.visible=view.visible&&impl_->matrix_selected();
        view.enabled=view.enabled&&!impl_->fast_controller.active()&&!impl_->legacy_controller.active();
        if(declaration.field==ui::Field::matrix_key)view.enabled=view.enabled&&impl_->matrix_key_controls_available();
        if(declaration.field==ui::Field::matrix_observer_ratio&&enabled(ui::Command::acknowledge_key_failure))
            view.visible=false;
        if(declaration.command==ui::Command::acknowledge_key_failure)view.label=declaration.label;
    } else if(declaration.scope==ui::ScreenScope::legacy)view.visible=view.visible&&impl_->legacy_selected();
    return view;
}
MenuPresentation Application::menu(std::span<const ui::Control* const> items) const {
    MenuPresentation view;
    for(std::size_t i=0;i<items.size();++i) {
        const auto item=control(*items[i]);
        if(!item.visible)continue;
        view.visible=true;view.enabled=view.enabled||item.enabled;
        view.options.push_back({std::to_string(i),item.label,item.enabled});
    }
    return view;
}
void Application::select_menu(std::span<const ui::Control* const> items,const std::string& id) {
    for(std::size_t i=0;i<items.size();++i)if(id==std::to_string(i)) {activate(*items[i]);return;}
}
const ui::FieldState& Application::field(ui::Field field) const {
    if(field==ui::Field::fast_mode)return impl_->fast_mode;
    if(field==ui::Field::shellcode_mode)return impl_->shellcode_mode;
    if(field==ui::Field::matrix_key)return impl_->controller.field(ui::Field::key);
    if(field==ui::Field::matrix_security) {
        auto& state=impl_->matrix_security;
        state.selected=impl_->controller.matrix_key_security();
        state.options[0].enabled=enabled(ui::Command::load_amateur);
        state.options[1].enabled=enabled(ui::Command::open_keyfile);
        state.enabled=state.options[0].enabled||state.options[1].enabled;
        return state;
    }
    if(field==ui::Field::matrix_key_status) {
        impl_->matrix_key_status.text=impl_->controller.matrix_key_status();
        return impl_->matrix_key_status;
    }
    if(field==ui::Field::matrix_observer_ratio) {
        auto& state=impl_->matrix_observer_ratio;
        state.text="Observer/RX —";
        const auto ratio=impl_->matrix_controller.observer_time_ratio();
        if(!ratio||!impl_->controller.matrix_key_ready())return state;
        char buffer[32];
        const auto number=std::to_chars(buffer,buffer+sizeof(buffer),*ratio,std::chars_format::general,
                                        matrix_ui::observer_ratio_digits);
        if(number.ec==std::errc{})state.text="Observer/RX ≈"+std::string(buffer,number.ptr)+"×";
        return state;
    }
    if(matrix_ui::owns(field))return impl_->matrix_controller.field(field);
    if(field==ui::Field::gpu&&!impl_->regular_selected()) {
        static const ui::FieldState unavailable{.enabled=false};
        return unavailable;
    }
    if(legacy_ui::owns(field))return impl_->legacy_controller.field(field);
    if(fast_ui::owns(field))return impl_->fast_controller.field(field);
    return field==ui::Field::developer_mode?impl_->developer_mode:impl_->controller.field(field);
}
bool Application::enabled(ui::Command command) const {
    if(command==ui::Command::dismiss_overlay)return !closing()&&bool(impl_->overlay);
    if(command==ui::Command::fast_toggle_qr_expanded)return !closing()&&impl_->fast_selected()&&page()==ui::Page::console;
    if(command==ui::Command::toggle_qr_expanded&&impl_->matrix_selected())
        return !closing()&&page()==ui::Page::console&&!impl_->developer_mode.checked&&
            impl_->matrix_controller.qr_available();
    if(command==ui::Command::matrix_load_link_command&&!impl_->developer_mode.checked)return false;
    if(impl_->matrix_selected()&&(command==ui::Command::open_keyfile||command==ui::Command::generate_keyfile||
       command==ui::Command::load_amateur||command==ui::Command::show_key_folder||
       command==ui::Command::acknowledge_key_failure))
        return !closing()&&impl_->matrix_key_controls_available()&&impl_->controller.enabled(command);
    if(legacy_ui::owns(command))return impl_->legacy_selected()&&impl_->legacy_controller.enabled(command);
    if(fast_ui::owns(command))return impl_->fast_selected()&&!impl_->legacy_controller.active()&&impl_->fast_controller.enabled(command);
    if(matrix_ui::owns(command))return impl_->matrix_selected()&&impl_->matrix_controller.enabled(command);
    if(!impl_->regular_selected()||impl_->auxiliary_active())return false;
    if(command==ui::Command::toggle_qr_expanded)return !closing()&&page()==ui::Page::console;
    if(command==ui::Command::toggle_waterfall_expanded)return !closing()&&page()==ui::Page::console;
    if(command==ui::Command::toggle_helper_waterfall_expanded)return !closing()&&page()==ui::Page::console&&impl_->controller.spectrum_helper_band().has_value();
    if(command==ui::Command::dismiss_overlay)return !closing()&&bool(impl_->overlay);
    return impl_->controller.enabled(command);
}
std::string Application::command_label(ui::Command command) const {
    if(legacy_ui::owns(command))return impl_->legacy_controller.command_label();
    if(matrix_ui::owns(command))return impl_->matrix_controller.command_label(command);
    return fast_ui::owns(command)?impl_->fast_controller.command_label(command):impl_->controller.command_label(command);
}
void Application::complete_service(ui::ServiceResult result) {
    const auto found=impl_->service_routes.find(result.id);
    if(found==impl_->service_routes.end())return;
    const auto global=result.id;
    const auto route=found->second;impl_->service_routes.erase(found);result.id=route.original;
    const bool active_mode=route.source==ui::ScreenScope::fast?impl_->fast_selected():route.matrix?impl_->matrix_selected():impl_->regular_selected();
    if(route.generation!=impl_->mode_generation||!active_mode)result.cancelled=true;
    result.track_completion=result.track_completion&&impl_->service_completions_enabled&&
        route.kind==ui::ServiceKind::save_file&&!result.cancelled;
    if(result.track_completion)impl_->service_completion_routes[{route.source,route.original}]=global;
    if(route.source==ui::ScreenScope::fast)impl_->fast_controller.complete_service(std::move(result));
    else if(route.source==ui::ScreenScope::matrix)impl_->matrix_controller.complete_service(std::move(result));
    else {impl_->controller.complete_service(std::move(result));impl_->sync_matrix_key();}
}
void Application::enable_service_completions(bool enabled) {
    impl_->service_completions_enabled=enabled;
    if(!enabled) {impl_->service_completion_routes.clear();take_service_completions();}
}
std::vector<ui::ServiceCompletion> Application::take_service_completions() {
    std::vector<ui::ServiceCompletion> result;
    const auto collect=[&](std::vector<ui::ServiceCompletion> incoming,ui::ScreenScope source) {
        for(auto& completion:incoming) {
            const auto found=impl_->service_completion_routes.find({source,completion.id});
            if(found==impl_->service_completion_routes.end())continue;
            completion.id=found->second;impl_->service_completion_routes.erase(found);
            if(impl_->service_completions_enabled)result.push_back(std::move(completion));
        }
    };
    collect(impl_->controller.take_service_completions(),ui::ScreenScope::regular);
    collect(impl_->fast_controller.take_service_completions(),ui::ScreenScope::fast);
    collect(impl_->matrix_controller.take_service_completions(),ui::ScreenScope::matrix);
    return result;
}
std::vector<ui::ServiceRequest> Application::take_services() {
    if(!impl_->service_completions_enabled)take_service_completions();
    std::vector<ui::ServiceRequest> result;
    const auto collect=[&](std::vector<ui::ServiceRequest> incoming,ui::ScreenScope source) {
        for(auto& request:incoming) {
            const bool fast=source==ui::ScreenScope::fast,matrix_owned=source==ui::ScreenScope::matrix;
            const bool matrix=!fast&&impl_->matrix_selected();
            if(!(fast?impl_->fast_selected():matrix_owned?matrix:impl_->regular_selected()||matrix)) {
                ui::ServiceResult cancelled{request.id,true,{},{}};
                if(fast)impl_->fast_controller.complete_service(std::move(cancelled));
                else if(matrix_owned)impl_->matrix_controller.complete_service(std::move(cancelled));
                else impl_->controller.complete_service(std::move(cancelled));
                continue;
            }
            const auto id=++impl_->next_service;
            auto valid=request.kind==ui::ServiceKind::clipboard?std::make_shared<bool>(true):nullptr;
            request.valid=valid;
            impl_->service_routes.emplace(id,Impl::ServiceRoute{request.id,impl_->mode_generation,source,matrix,std::move(valid),request.kind});
            request.id=id;result.push_back(std::move(request));
        }
    };
    collect(impl_->controller.take_services(),ui::ScreenScope::regular);collect(impl_->fast_controller.take_services(),ui::ScreenScope::fast);
    collect(impl_->matrix_controller.take_services(),ui::ScreenScope::matrix);
    return result;
}
void Application::report_error(std::string message) {
    if(impl_->legacy_selected())impl_->legacy_controller.report_error(std::move(message));
    else if(impl_->fast_selected())impl_->fast_controller.report_error(std::move(message));
    else if(impl_->matrix_selected())impl_->matrix_controller.report_error(std::move(message));
    else impl_->controller.report_error(std::move(message));
}
std::uint64_t Application::revision() const { return impl_->controller.revision()+impl_->fast_controller.revision()+impl_->legacy_controller.revision()+impl_->matrix_controller.revision()+impl_->presentation_revision; }
std::uint64_t Application::poll_count() const { return impl_->poll_count; }
void Application::select_page(ui::Page page) {
    if(page_visible(page)) {
        if(impl_->matrix_selected()&&page!=impl_->page)impl_->matrix_controller.end_history_drag();
        if(impl_->page!=page&&impl_->overlay&&impl_->overlay->policy.dismiss_on_page_change)dismiss_overlay();
        impl_->page=page;
        if(page==ui::Page::planner&&!closing())impl_->controller.request_link_plan();
    }
}
ui::Page Application::page() const { return impl_->page; }
bool Application::smoke_passed() const { return impl_->passed; }
bool Application::submit_gesture(const ui::Control& control,bool ctrl,bool shift) const {
    if(control.read_only)return false;
    if(control.kind==ui::Kind::text&&(control.field==ui::Field::snr||control.field==ui::Field::planner_target)&&!ctrl&&!shift)return true;
    if(control.submit==ui::Command::none||shift)return false;
    if(control.field==ui::Field::legacy_text&&control.submit==ui::Command::legacy_transmit)return ctrl;
    const bool wants_ctrl=(control.field==ui::Field::fast_text&&control.submit==ui::Command::fast_transmit)||
        (control.submit_mode!=ui::Field::count&&impl_->controller.field(control.submit_mode).selected=="ctrl-enter");
    return ctrl==wants_ctrl;
}
bool Application::submit(const ui::Control& control,bool ctrl,bool shift) {
    if(!submit_gesture(control,ctrl,shift))return false;
    if(control.kind==ui::Kind::text&&(control.field==ui::Field::snr||control.field==ui::Field::planner_target)&&!ctrl&&!shift) {
        if(accepts_input(control))impl_->controller.commit_target(control.field);
        return true;
    }
    if(control.field==ui::Field::legacy_text&&control.submit==ui::Command::legacy_transmit) {
        if(accepts_input(control)&&impl_->legacy_selected())impl_->legacy_controller.transmit();
        return true;
    }
    if(accepts_input(control)&&enabled(control.submit))activate(control.submit);
    return true; // Consume the declared submit gesture even when unavailable.
}
void Application::activate_record(const ui::Control& control,const std::string& id) {
    if(control.activate_record==ui::Command::none||control.field==ui::Field::count||!accepts_input(control))return;
    const auto& state=field(control.field);
    const auto found=std::find_if(state.records.begin(),state.records.end(),[&](const auto& record){return record.id==id;});
    if(!state.enabled||!state.visible||found==state.records.end()||!found->enabled||!found->activatable)return;
    select(control.field,id);
    if(field(control.field).selected==id&&enabled(control.activate_record))activate(control.activate_record);
}
BitmapPresentation Application::bitmap(const ui::Control& control,unsigned width) const {
    const bool suite_activity=control.bitmap==ui::Bitmap::matrix_suite_cpu_activity ||
        control.bitmap==ui::Bitmap::matrix_suite_gpu_activity;
    if(suite_activity || control.bitmap==ui::Bitmap::matrix_cpu_activity || control.bitmap==ui::Bitmap::matrix_gpu_activity) {
        const auto history=impl_->resources.history();
        const auto& processing=impl_->matrix_controller.processing();
        const auto& counts=suite_activity?impl_->matrix_controller.recent_suite_work():
            impl_->matrix_controller.recent_processing_work();
        const bool cpu=control.bitmap==ui::Bitmap::matrix_cpu_activity || control.bitmap==ui::Bitmap::matrix_suite_cpu_activity;
        const auto active_gpu=cpu||suite_activity?std::nullopt:
            matrix_ui::processing_gpu(processing,history.get());
        const auto plot=plots::PlotSnapshot::resource_activity(cpu?ResourceMetric::cpu:ResourceMetric::gpu,
            history,active_gpu,counts[cpu?0:1],!suite_activity&&processing.rolling_projection&&!processing.simulation_work,suite_activity);
        BitmapPresentation view;view.source=plot;view.title=control.label;
        view.revision=(history?history->revision:0)+(suite_activity?impl_->matrix_controller.suite_activity_revision():
            impl_->matrix_controller.activity_revision());
        return view;
    }
    const auto metric=[&]() -> std::optional<ResourceMetric> {
        switch(control.bitmap) {
        case ui::Bitmap::cpu_utilization:return ResourceMetric::cpu;
        case ui::Bitmap::ram_usage:return ResourceMetric::ram;
        case ui::Bitmap::gpu_utilization:return ResourceMetric::gpu;
        case ui::Bitmap::vram_usage:return ResourceMetric::vram;
        default:return {};
        }
    }();
    if(metric) {
        const auto history=impl_->resources.history();
        const auto& snapshot=impl_->controller.snapshot();
        const auto& matrix=impl_->matrix_controller.processing();
        const bool matrix_plot=control.scope==ui::ScreenScope::matrix;
        const auto plot=plots::PlotSnapshot::resource_history(*metric,history,
            matrix_plot?matrix.device_uuid:snapshot.gpu_device_uuid,
            matrix_plot?matrix.workers:snapshot.receiver_workers);
        BitmapPresentation view;
        view.source=plot;
        view.title=control.label;
#ifdef DATAPUMP_EXECUTION_FIBERS
        view.caption="Compute-host telemetry unavailable in browser-only execution";
#else
        view.caption=plot.caption(width);
#endif
        if(history)view.revision=history->revision;
        return view;
    }
    if(control.scope==ui::ScreenScope::matrix) {
        BitmapPresentation view;
        view.source=impl_->matrix_controller.bitmap(control.bitmap);
        view.revision=impl_->matrix_controller.bitmap_revision(control.bitmap);
        view.title=impl_->matrix_controller.bitmap_title(control.bitmap);
        if(view.title.empty())view.title=control.label;
        view.caption=impl_->matrix_controller.bitmap_caption(control.bitmap,width);
        if(control.bitmap==ui::Bitmap::matrix_qr)
            view.caption_tone=impl_->matrix_controller.field(ui::Field::matrix_qr_brightness).selected=="normal"?
                ui::TextTone::inverse:ui::TextTone::muted;
        return view;
    }
    if(control.scope==ui::ScreenScope::legacy) {
        BitmapPresentation view;view.source=impl_->legacy_controller.bitmap();view.revision=impl_->legacy_controller.bitmap_revision();
        view.title=impl_->legacy_controller.bitmap_title();view.caption=impl_->legacy_controller.bitmap_caption();return view;
    }
    if(control.scope==ui::ScreenScope::fast) {
        BitmapPresentation view;
        view.source=impl_->fast_controller.bitmap(control.bitmap);
        view.revision=impl_->fast_controller.bitmap_revision(control.bitmap);
        view.title=impl_->fast_controller.bitmap_title(control.bitmap);
        if(view.title.empty())view.title=control.label;
        view.caption=impl_->fast_controller.bitmap_caption(control.bitmap,width);
        if(control.bitmap==ui::Bitmap::fast_qr)
            view.caption_tone=impl_->fast_controller.field(ui::Field::fast_qr_brightness).selected=="normal"?ui::TextTone::inverse:ui::TextTone::muted;
        return view;
    }
    BitmapPresentation view;view.source=impl_->bitmaps.get(control.bitmap);view.revision=impl_->bitmaps.version(control.bitmap);
    view.title=impl_->bitmaps.title(control.bitmap);
    if(view.title.empty())view.title=control.field==ui::Field::count?control.label:impl_->controller.field(control.field).text;
    if(control.bitmap_caption==ui::BitmapCaption::overlay_error) {
        view.caption=impl_->bitmaps.error(control.bitmap);
        view.caption_tone=impl_->controller.field(ui::Field::qr_brightness).selected=="normal"?ui::TextTone::inverse:ui::TextTone::muted;
    } else view.caption=impl_->bitmaps.caption(control.bitmap,width);
    return view;
}
std::shared_ptr<const ui::DocumentNode> Application::document(ui::Page page,int width) {
    const auto definition=std::find_if(ui::pages().begin(),ui::pages().end(),[&](const auto& p){return p.id==page;});
    if(definition==ui::pages().end()||!definition->document)return {};
    width=std::max(ui::document_min_content_width,width);
    if(page==ui::Page::planner) {
        auto& cached=impl_->planner_document;
        const auto model=impl_->controller.link_plan();
        if(model->available)cached.previous=model;
        const bool updating=model->calculating&&cached.previous;
        auto displayed=updating?cached.previous:model;
        const bool details=impl_->controller.planner_details(),draft=impl_->controller.planner_uses_draft();
        const bool closing=impl_->controller.closing();
        const bool can_load=impl_->controller.enabled(ui::Command::planner_load_command);
        const bool can_sample=impl_->controller.enabled(ui::Command::planner_sample);
        if(!cached.root||cached.model!=model||cached.width!=width||cached.details!=details||
            cached.draft!=draft||cached.closing!=closing||cached.can_load!=can_load||cached.can_sample!=can_sample) {
            if(updating) {
                // Numerical results and plots remain explicitly previous,
                // while navigation always belongs to the current inputs.
                auto current_actions=std::make_shared<planner::Model>(*cached.previous);
                current_actions->calculating=true;
                current_actions->stronger_fit_target=model->stronger_fit_target;
                current_actions->weaker_fit_target=model->weaker_fit_target;
                displayed=std::move(current_actions);
            }
            auto root=planner_page::build(*displayed,static_cast<float>(width),details,draft,
                updating?"Updating · previous plan":std::string{});
            std::function<void(ui::DocumentNode&)> enable=[&](auto& node) {
                if(node.kind==ui::DocumentKind::action)node.enabled=node.enabled&&impl_->controller.enabled(node.command);
                for(auto& child:node.children)enable(child);
            };
            enable(root);
            cached={model,cached.previous,std::make_shared<const ui::DocumentNode>(std::move(root)),width,details,draft,closing,can_load,can_sample};
        }
        return cached.root;
    }
    auto& cached=impl_->documents[page];
    const auto model=impl_->controller.inspection();
    const auto first=impl_->controller.pattern_first();
    const auto pending=impl_->controller.field(ui::Field::inspection).text;
    if(!cached.root||cached.model!=model||cached.first!=first||cached.width!=width||cached.closing!=impl_->controller.closing()||(!model&&cached.pending!=pending)) {
        auto document=inspection_page::build(model.get(),page==ui::Page::flow,static_cast<float>(width),first,pending);
        std::function<void(ui::DocumentNode&)> enable=[&](auto& node) {
            if(node.kind==ui::DocumentKind::action)node.enabled=impl_->controller.enabled(node.command);
            for(auto& child:node.children)enable(child);
        };
        enable(document.root);
        cached={model,std::make_shared<const ui::DocumentNode>(std::move(document.root)),impl_->controller.pattern_first(),width,impl_->controller.closing(),pending};
    }
    return cached.root;
}
void gui_self_check() {
    controller_self_check();
    const std::string text="Data Pump shared GUI self-check";
    BitmapImage bitmap(137,101);const auto plot=plots::PlotSnapshot::qr(encode_qr(text),plots::QrBrightness::normal);
    plot.paint(full_bitmap_request(137,101,false,true),[&](unsigned x,unsigned y,PixelBlock block){bitmap.blit(x,y,block);});
    std::cout<<"Data Pump shared GUI self-check passed; no display required.\n";
}
int gui_main(int argc,char** argv,const char* backend,const std::function<int(Launch)>& run,const char* program_name) {
#if defined(_WIN32) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
    if(const auto status=fast_ui::handle_clock_command(argc,argv))return *status;
#endif
    bool self_check_requested=false;
    try {
        Launch launch;bool audio_device_option=false;
        const auto frontend_label=std::string_view(program_name)=="datapump-gui"?"GUI backend: ":"Frontend: ";
        std::vector<std::string> settings_arguments;
        for(int i=1;i<argc;++i) {
            const std::string arg=argv[i];
            if(arg=="--help") {
                std::cout<<"Data Pump console\n"<<frontend_label<<backend<<" (selected at build time)\nUsage: "<<program_name
                    <<" [--color|--monochrome] [--self-check] [--smoke-test]\n"
                    <<"Robust uses the native three-carrier modem. Live peers use a shared UTC calendar by default.\n"
                    <<"Match the waveform profile and key at both peers.\n"
                    <<"Saved settings: --keyfile PATH | --keyset amateur, --key-name NAME,\n"
                    <<"--rate HZ --carrier HZ --shift HZ --target-snr DB-Hz --helper-power WATTS.\n"
                    <<"--audio-sample-rate auto|HZ sets the shared logical Robust audio sample rate (default auto).\n"
                    <<"--calendar-epoch auto|UTC selects the shared or a custom calendar. --calendar-ordinal N applies to a custom calendar.\n"
                    <<"--live-noise-dbfs-hz auto|DBFS/Hz|unspecified selects automatic, fixed, or transmit-only live noise handling. --gpu yes|no overrides automatic GPU selection.\n"
                    <<"--minimum-carrier-spacing 0|3.5|6.25|18.75|31.25|62.50|125|265 sets the adjacent Robust carrier spacing floor in Hz (default 31.25).\n"
                    <<"--data-cadence scheduled|scheduled-fill|scheduled-bridge|continuous selects the shared Robust cadence.\n"
                    <<"  The startup selection is scheduled-bridge. The legacy default value is an alias for scheduled-bridge.\n"
                    <<"--wrong-key-admission current|guarded|strict|very-strict|extreme|maximum\n"
                    <<"selects a browser filter (default Unfiltered).\n"
                    <<"Matrix Console: --modem matrix [--simulation]\n"
                    <<"  Default link: --tx-power 2mW --path-loss-db 130 --noise-dbm-hz -137 --extra-margin-db 10\n"
                    <<"  --oscillator crystal --rf-oscillator ic-7100 --spread-preset ft8-disturbed\n"
                    <<"  --waveform auto --shift 14000000 --carrier auto --oscillator-environment auto\n"
                    <<"  --helper-power WATTS --helper-ratio-limit 10|20|40|60|80|90 --helper-callsign TEXT\n"
                    <<"  --aux-only Off|+3dB|-3dB|-20dB|40W|4W|100mW|2mW selects auxiliary-only carrier power.\n"
                    <<"  --carrier auto|FREQUENCY selects the absolute carrier including RF shift.\n"
                    <<"  --fec-channel LABEL selects the shared Matrix FEC channel (1–5 lowercase ASCII letters or 1–5 digits, default 0).\n"
                    <<"  --fhss off|fake-fcc|fake-eu|fake-list selects the Matrix hopping profile.\n"
                    <<"  --fhss-dwell auto|0.4|1|2|4|10|20|40 sets dwell in seconds.\n"
                    <<"  --fhss-list 'FREQUENCY,FREQUENCY,...' supplies 2 to 512 Shift frequencies (16 KiB maximum).\n"
                    <<"  --clock-sync default|GPS_10ms-10ms_region-0ms_offset guides Matrix UTC arrival search.\n"
                    <<"  --audio-error default|DURATION sets the per-station audio lag allowance (default 70ms).\n"
                    <<"  --doppler VELOCITY gives a fixed external RF shift adjustment, e.g. \"100 knots\".\n"
                    <<"  --oscillator-environment auto|steady-room|indoor-hvac|rapid-thermal|verified-lock|offset-only (default auto).\n"
                    <<"  --baseband-oscillator-environment ID and --rf-oscillator-environment ID override the common preset for each reference.\n"
                    <<"  --carrier-slew-hz-per-second 0.005 supplies a measured override in Hz/s.\n"
                    <<"  --experimental-daily-carrier opts into conditional daily-motion planning.\n"
                    <<"Developer trace: --verbose [--verbose-file NEW-PATH]\n"
                    <<"Physical audio instrument: --audio-timing-test 5..300 [--audio-test-device DEVICE]\n"
                    <<"Smoke controls: --smoke-hold SECONDS --smoke-view NAME --smoke-scroll 0..1\n";
                return 0;
            }
            if(arg=="--version") {std::cout<<"Data Pump "<<DATAPUMP_VERSION<<' '<<frontend_label<<backend<<'\n';return 0;}
            if(arg=="--self-check") {self_check_requested=true;continue;}
            if(arg=="--color")launch.color=true;
            else if(arg=="--monochrome")launch.color=false;
            else if(arg=="--simulation")launch.simulation=true;
            else if(arg=="--modem"||arg.starts_with("--modem=")) {
                const std::string_view value=arg=="--modem"?
                    (i+1<argc?std::string_view(argv[++i]):std::string_view{}):std::string_view(arg).substr(8);
                if(value!="matrix")throw Error("--modem currently accepts matrix");
                launch.matrix_link.emplace();
            }
            else if(arg=="--smoke-test")launch.smoke=true;
            else if(arg=="--verbose")launch.verbose=true;
            else if(arg=="--verbose-file"&&i+1<argc){launch.verbose=true;launch.verbose_file=std::filesystem::u8path(argv[++i]);}
            else if(arg=="--audio-test-device"&&i+1<argc){audio_device_option=true;launch.audio_test_device=argv[++i];}
            else if(arg=="--audio-timing-test"&&i+1<argc) {
                const std::string value=argv[++i];std::size_t used=0;launch.audio_test_seconds=std::stod(value,&used);
                if(used!=value.size()||!std::isfinite(launch.audio_test_seconds)||launch.audio_test_seconds<5||launch.audio_test_seconds>300)
                    throw Error("Audio timing test must be 5..300 seconds");
            }
            else if(arg=="--smoke-dir"&&i+1<argc)launch.smoke_directory=std::filesystem::u8path(argv[++i]);
            else if((arg=="--smoke-hold"||arg=="--smoke-timeout"||arg=="--smoke-scroll")&&i+1<argc) {
                const std::string value=argv[++i];std::size_t used=0;const double number=std::stod(value,&used);
                if(used!=value.size()||!std::isfinite(number)||number<0)throw Error("Invalid smoke argument");
                if(arg=="--smoke-hold"&&number<=60)launch.hold=number;
                else if(arg=="--smoke-timeout"&&number>=10&&number<=1200)launch.timeout=number;
                else if(arg=="--smoke-scroll"&&number<=1)launch.scroll=number;
                else throw Error("Smoke argument out of range");
            } else if(arg=="--smoke-view"&&i+1<argc) {
                const std::string name=argv[++i];
                const auto page=std::find_if(ui::pages().begin(),ui::pages().end(),[&](const auto& p){return name==p.name;});
                if(page==ui::pages().end())throw Error("Unknown smoke view");
                launch.page=page->id;
            } else {
                if(!arg.starts_with("--"))throw Error("Unknown or incomplete option: "+arg);
                settings_arguments.push_back(arg);
                if(arg!="--experimental-daily-carrier"&&arg.find('=')==std::string::npos&&i+1<argc)
                    settings_arguments.emplace_back(argv[++i]);
            }
        }
        if(launch.matrix_link) {
            if(launch.smoke)throw Error("--modem matrix cannot combine with --smoke-test");
            if(!settings_arguments.empty())launch.matrix_link=launch_command::parse_matrix_link_arguments(settings_arguments);
        } else if(!settings_arguments.empty())launch.settings=launch_command::parse_arguments(settings_arguments);
        if(audio_device_option&&!launch.audio_test_seconds)throw Error("--audio-test-device requires --audio-timing-test");
        if(launch.audio_test_seconds) {
            if(launch.smoke||launch.simulation||self_check_requested||launch.settings||launch.matrix_link)
                throw Error("Audio timing test cannot combine with modem settings, Simulation, smoke or self-check");
            std::unique_ptr<audio::trace::Scope> trace;
            if(launch.verbose) {trace=std::make_unique<audio::trace::Scope>(launch.verbose_file);std::cerr<<"Verbose timing trace: "<<trace->path()<<'\n';}
            // Device/driver teardown is not guaranteed to honor a stop token.
            // A stuck diagnostic exits124 rather than hanging or reporting success.
            std::mutex mutex;std::condition_variable changed;bool finished=false;
            std::jthread watchdog([&]{std::unique_lock lock(mutex);
                if(!changed.wait_for(lock,std::chrono::duration<double>(launch.audio_test_seconds+30),[&]{return finished;}))std::_Exit(124);});
            const auto finish=[&]{{std::lock_guard lock(mutex);finished=true;}changed.notify_one();};
            try {const auto result=audio_diagnostic::run_audio_timing_test(launch.audio_test_seconds,launch.audio_test_device,std::cout);finish();return result;}
            catch(...){finish();throw;}
        }
        if(self_check_requested) {gui_self_check();return 0;}
        return run(launch);
    }catch(const std::exception& error){std::cerr<<"Data Pump "<<backend<<": "<<error.what()<<'\n';return 1;}
}
}
