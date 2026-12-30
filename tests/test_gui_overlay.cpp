#include "application.hpp"
#include "control_binding.hpp"
#include "overlay_fixture.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace datapump::gui;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
const ui::Control& instance(const ui::OverlayDefinition& view,unsigned id) {
    const auto found=std::find_if(view.controls.begin(),view.controls.end(),[&](const auto& c){return c.instance==id;});
    if(found==view.controls.end())throw std::runtime_error("Missing overlay fixture control");
    return *found;
}
const ui::Control& desktop(ui::Field field) {
    const auto& controls=ui::console_screen();
    const auto found=std::find_if(controls.begin(),controls.end(),[&](const auto& c){return c.field==field;});
    if(found==controls.end())throw std::runtime_error("Missing desktop fixture control");
    return *found;
}
void expect_follow(Application& app, std::uint64_t before) {
    check(app.revision()>before,"Overlay action did not update the shared history view");
}
void composition_and_layout() {
    Application app({.simulation=true});
    auto definition=test::overlay_fixture();app.show_overlay(definition);
    const auto view=app.overlay();
    check(view&&view->generation!=0,"Overlay did not receive an identity");
    for(const auto& c:view->controls)check(c.surface==view->generation,"Overlay declaration lost its input scope");
    definition.controls[0].label="Changed caller storage";
    check(std::string(instance(*view,701).label)=="Shared CPU preview","Overlay retained mutable caller declarations");
    for(const auto bounds:{ui::Rect{0,0,1180,866},ui::Rect{0,0,1560,1040}}) {
        const auto layout=[&](unsigned id){return app.control_layout(instance(*view,id),bounds.w,bounds.h,view->controls);};
        check(layout(701).frame==ui::Rect{16,92,bounds.w-32,bounds.h-160},"Overlay bitmap did not follow viewport insets");
        check(layout(702).frame==ui::Rect{16,36,180,28},"Overlay choice lost its fixed placement");
        check(layout(703).frame==ui::Rect{212,36,bounds.w-392,28},"Overlay editor did not fill the toolbar space");
        check(layout(704).frame==ui::Rect{bounds.w-164,36,148,28},"Overlay close action lost its right anchor");
        check(layout(705).frame==ui::Rect{16,bounds.h-44,228,28},"Overlay menu lost its bottom anchor");
        check(layout(701).caption_overlay&&layout(702).has_label,"Ordinary bitmap captions or control labels disappeared in an overlay");
    }
    const auto groups=ui::control_groups(view->controls);
    check(groups.size()==5&&groups.back().menu_items.size()==2,"Overlay menu entries were not grouped once");
    auto desktop_menu=instance(*view,705);desktop_menu.surface=0;
    std::vector<ui::Control> mixed{desktop_menu,view->controls[4],view->controls[5]};
    check(!ui::same_menu(mixed[0],mixed[1])&&ui::control_groups(mixed).size()==2,
          "A desktop menu merged with the same menu ID inside the overlay");
    app.show_overlay(test::overlay_fixture(1));const auto changed=app.overlay();
    check(changed->controls[1].instance==703&&std::string(instance(*changed,704).label)=="Return to console",
          "Replacement ignored shared control order or labels");
    check(app.control_layout(instance(*changed,701),1180,866,changed->controls).frame==ui::Rect{16,112,1148,670},
          "Replacement retained the old overlay geometry");
}
void shared_handlers_and_background() {
    Application app({.simulation=true});
    auto definition=test::overlay_fixture();
    definition.controls[2].submit=ui::Command::matrix_follow;
    ui::Control toggle{ui::Kind::toggle,ui::Field::matrix_gpu};toggle.instance=706;toggle.scope=ui::ScreenScope::matrix;
    ui::Control presets{ui::Kind::text,ui::Field::matrix_radio_fsk};presets.instance=707;presets.scope=ui::ScreenScope::matrix;
    ui::Control gesture{ui::Kind::label};gesture.instance=708;gesture.scope=ui::ScreenScope::matrix;gesture.click=ui::Command::matrix_follow;
    definition.controls.insert(definition.controls.end(),{toggle,presets,gesture});
    app.show_overlay(definition);const auto view=app.overlay();
    const auto before=app.field(ui::Field::matrix_link_command).text;
    app.edit(desktop(ui::Field::matrix_link_command),"COVERED");
    check(app.field(ui::Field::matrix_link_command).text==before,"Covered native editor changed the draft");
    check(app.field(ui::Field::matrix_link_command).enabled&&app.control(instance(*view,703)).enabled,
          "Background blocking disabled the field used by the overlay too");
    app.edit(instance(*view,703),"N0CALL");
    check(app.field(ui::Field::matrix_link_command).text=="N0CALL","Overlay editor did not use shared editing");
    app.select(instance(*view,702),"2");
    check(app.field(ui::Field::matrix_quiet_slots).selected=="2","Overlay choice did not use shared selection");
    app.toggle(instance(*view,706),false);
    check(!app.field(ui::Field::matrix_gpu).checked,"Overlay toggle did not use shared state");
    app.edit(ui::Field::matrix_radio_fsk,"4");app.preset(instance(*view,707),"1mW");
    check(app.field(ui::Field::matrix_radio_fsk).text=="1"&&app.field(ui::Field::matrix_radio_fsk_unit).selected=="mw","Overlay preset did not use declared options");
    app.report_error("Covered command unchanged");const auto before_covered=app.revision();
    app.dispatch(ui::Command::matrix_follow);
    check(app.revision()==before_covered&&app.field(ui::Field::matrix_status).text=="Covered command unchanged",
          "A background document command bypassed overlay policy");
    app.navigate(ui::Page::matrix_setup);
    check(app.page()==ui::Page::console&&app.overlay()==view,"A covered native tab bypassed overlay policy");
    const auto before_gesture=app.revision();
    app.gesture(instance(*view,708),ui::Command::matrix_follow);expect_follow(app,before_gesture);
    app.report_error("Submit pending");const auto before_submit=app.revision();
    check(app.submit(instance(*view,703),false,false),"Overlay editor did not consume its declared submit gesture");expect_follow(app,before_submit);
    const auto groups=ui::control_groups(view->controls);
    const auto menu=std::find_if(groups.begin(),groups.end(),[](const auto& group){return !group.menu_items.empty();});
    check(menu!=groups.end()&&app.menu(menu->menu_items).enabled,"Overlay menu did not inherit action availability");
    app.report_error("Menu pending");const auto before_menu=app.revision();
    app.select_menu(menu->menu_items,"0");expect_follow(app,before_menu);
    app.activate(instance(*view,704));check(!app.overlay()&&!app.closing(),"Declared overlay close action closed the application");
    definition.controls[2].submit=ui::Command::dismiss_overlay;
    app.show_overlay(definition);const auto submit_view=app.overlay();
    check(app.submit(instance(*submit_view,703),false,false)&&!app.overlay(),
          "Overlay editor submission bypassed application-owned commands");
}
void stale_generations() {
    Application app({.simulation=true});
    auto definition=test::overlay_fixture();definition.controls[2].submit=ui::Command::matrix_follow;
    app.show_overlay(definition);const auto old=app.overlay();
    app.show_overlay(definition);const auto replacement=app.overlay();
    check(old->generation!=replacement->generation,"Replacing an overlay reused its input generation");
    app.edit(instance(*replacement,703),"CURRENT");
    app.select(instance(*replacement,702),"1");
    app.report_error("Stale input unchanged");const auto before_stale=app.revision();
    app.edit(instance(*old,703),"STALE");app.select(instance(*old,702),"2");
    app.submit(instance(*old,703),false,false);
    app.dispatch(ui::Command::matrix_follow,old->generation);
    app.gesture(instance(*old,701),ui::Command::dismiss_overlay);
    app.activate(instance(*old,704));
    const auto old_groups=ui::control_groups(old->controls);app.select_menu(old_groups.back().menu_items,"1");
    check(app.revision()==before_stale&&app.overlay()==replacement&&app.field(ui::Field::matrix_link_command).text=="CURRENT"&&
          app.field(ui::Field::matrix_quiet_slots).selected=="1"&&app.field(ui::Field::matrix_status).text=="Stale input unchanged",
          "A retained callback from the replaced overlay changed current state");
    app.dismiss_overlay();app.show_overlay(definition);const auto reopened=app.overlay();
    check(reopened->generation!=replacement->generation,"Reopening an overlay reused its old input generation");
    app.activate(instance(*replacement,704));app.dispatch(ui::Command::dismiss_overlay,replacement->generation);
    check(app.overlay()==reopened,"A callback from a dismissed overlay closed its replacement");
    app.dispatch(ui::Command::dismiss_overlay,reopened->generation);
    check(!app.overlay(),"Scoped command dispatch rejected the current overlay generation");
}
void keyboard_and_layers() {
    {
        Application station({.simulation=true,.simulation_only=true});
        station.select(ui::Field::fast_mode,"fast");
        station.edit(ui::Field::fast_text,"CQ");
        const auto& controls=ui::console_screen();
        const auto tx=std::ranges::find(controls,ui::Slot::fast_transmit,&ui::Control::slot);
        check(tx!=controls.end()&&station.control(*tx).enabled,"No eligible Fast transmit action");
        station.show_overlay(test::overlay_fixture(1));
        const auto blocked=station.control(*tx);
        check(blocked.visible&&!blocked.enabled&&blocked.contextual_help.find("dialog")!=std::string::npos,
              "A dialog disabled Transmit without explaining why");
        station.dismiss_overlay();
        check(station.control(*tx).enabled&&station.control(*tx).contextual_help.empty(),
              "Clearing a dialog left a stale transmit warning");
        station.close();
    }
    Application app({.simulation=true});app.toggle(ui::Field::developer_mode,true);app.show_overlay(test::overlay_fixture());
    const auto initial=app.overlay();auto layers=app.overlay_layers();
    check(!layers.show_background&&!layers.enable_background&&layers.show_overlay&&layers.enable_overlay&&layers.present_services,
          "Default overlay layering did not isolate the composed view");
    check(layers.overlay_order<layers.service_order&&layers.service_order<layers.tooltip_order,"Shared layer priorities are inconsistent");
    check(!app.overlay_key({ui::Key::tab})&&!app.overlay_key({ui::Key::escape,true}),
          "Controls keyboard policy consumed an unbound or modified key");
    check(!app.overlay_key({ui::Key::escape},true)&&app.overlay()==initial,"Overlay key binding intercepted an active service dialog");
    check(!app.overlay_key({ui::Key::escape},false,true)&&app.overlay()==initial,
          "Overlay dismissal intercepted the Escape key owned by an open popup");
    auto invalid=test::overlay_fixture();invalid.policy.keys={{{ui::Key::other},ui::Command::dismiss_overlay}};
    const auto revision=app.revision();bool rejected=false;
    try {app.show_overlay(invalid);}catch(const std::invalid_argument&) {rejected=true;}
    check(rejected&&app.overlay()==initial&&app.revision()==revision,
          "Invalid key binding replaced or invalidated the existing overlay");
    app.set_service_active(true);
    check(!app.overlay_layers().enable_overlay&&!app.overlay_layers().enable_background,"Active service did not suppress other surfaces");
    const auto previous_command=app.field(ui::Field::matrix_link_command).text;
    app.edit(instance(*initial,703),"SERVICE BLOCKED");app.activate(instance(*initial,704));
    check(app.field(ui::Field::matrix_link_command).text==previous_command&&app.overlay()==initial,"Overlay controls bypassed an active service dialog");
    app.set_service_active(false);
    check(app.overlay_key({ui::Key::escape})&&!app.overlay(),"Declared Escape binding did not dismiss the overlay");

    app.show_overlay(test::overlay_fixture(1));const auto changed=app.overlay();layers=app.overlay_layers();
    check(layers.show_background&&!layers.enable_background&&!layers.present_services,"Changed shared background/service policy was ignored");
    const auto active_service=app.overlay_layers(true);
    check(active_service.present_services&&!active_service.enable_overlay&&!active_service.enable_background,
          "Deferred-service policy obstructed a service dialog that was already active");
    check(app.overlay_key({ui::Key::tab})&&app.overlay()==changed,"Consume policy leaked an unbound key to background controls");
    app.report_error("Changed key pending");const auto before_key=app.revision();
    check(app.overlay_key({ui::Key::escape}),"Replacement Escape binding was not consumed");expect_follow(app,before_key);
    check(app.overlay()==changed,"Adapter-style Escape dismissal bypassed the changed shared binding");
    check(app.overlay_key({ui::Key::enter,true})&&!app.overlay(),"Modified shared key binding did not close the overlay");

    auto nonblocking=test::overlay_fixture();nonblocking.policy.hide_background=false;nonblocking.policy.block_background=false;
    nonblocking.policy.restore_focus=false;nonblocking.policy.dismiss_on_page_change=false;
    app.show_overlay(nonblocking);layers=app.overlay_layers();
    check(layers.show_background&&layers.enable_background&&!layers.restore_focus,"Nonblocking shared overlay policy was ignored");
    app.edit(desktop(ui::Field::matrix_link_command),"BACKGROUND");
    check(app.field(ui::Field::matrix_link_command).text=="BACKGROUND","Nonblocking overlay still rejected the desktop editor");
    app.navigate(ui::Page::matrix_setup);check(app.page()==ui::Page::matrix_setup&&app.overlay(),"Persistent overlay did not survive an allowed page change");
    app.edit(instance(*app.overlay(),703),"OVERLAY ON SETUP");
    check(app.field(ui::Field::matrix_link_command).text=="OVERLAY ON SETUP","Overlay input incorrectly inherited its declaration's desktop page scope");
    app.close();check(!app.overlay(),"Closing the application retained an overlay");
}
void practice_guide_lifecycle() {
    using F=ui::Field;using C=ui::Command;using K=ui::Key;
    Application app({.simulation=true});
    app.select(F::fast_mode,"legacy");
    app.toggle(F::developer_mode,true);
    app.activate(C::legacy_practice_guide);
    check(!app.overlay(),"Practice guide opened outside the practice page");
    app.navigate(ui::Page::legacy_practice);
    check(app.key_edges_active()&&app.key_edge({K::down},true),"Could not hold practice key");
    app.activate(C::legacy_practice_guide);
    auto guide=app.overlay();
    check(guide&&!app.key_edges_active()&&!app.overlay_layers().enable_background,
          "Practice guide did not isolate the practice controls");
    const auto has_text=[](const ui::OverlayDefinition& view,const char* text) {
        return std::any_of(view.controls.begin(),view.controls.end(),[&](const auto& c) {
            return c.label&&std::string(c.label).find(text)!=std::string::npos;
        });
    };
    for(const auto* name:{"Classic","Single lever","Iambic A","Iambic B","Ultimatic","Bug","Sideswiper"})
        check(has_text(*guide,name),"Practice guide omitted a keyer");
    check(has_text(*guide,"Left = dot"),"Default paddle guide is incorrect");
    check(!app.key_edge({K::left},true),"Covered practice key reached the keyer");
    app.show_overlay(test::overlay_fixture());
    check(app.overlay()==guide,"Unrelated overlay replaced the practice guide");
    app.navigate(ui::Page::console);
    check(app.page()==ui::Page::legacy_practice,"Covered navigation escaped the guide");
    // A late release synchronizes Legacy overlays without starting a live
    // device session in this headless UI test.
    app.activate(C::legacy_practice_dot_release);
    check(app.overlay()==guide,"A pending paddle release dismissed the practice guide");
    check(app.overlay_key({K::escape})&&!app.overlay(),"Escape did not close the practice guide");
    check(app.key_edges_active()&&!app.key_edge({K::down},false),"Guide left a held practice key");
    app.toggle(F::legacy_practice_reverse,true);
    app.activate(C::legacy_practice_guide);guide=app.overlay();
    check(guide&&has_text(*guide,"Right = dot"),"Reversed paddle guide is incorrect");
    const auto close=std::find_if(guide->controls.begin(),guide->controls.end(),[](const auto& c) {
        return c.command==C::dismiss_overlay;
    });
    check(close!=guide->controls.end(),"Practice guide has no Close action");
    app.activate(*close);
    check(!app.overlay(),"Close did not dismiss the practice guide");
    app.navigate(ui::Page::console);
    app.edit(F::legacy_text,"SOS TEST MESSAGE");
    app.activate(C::legacy_transmit);
    const auto review=app.overlay();
    check(bool(review),"Distress review did not open");
    app.activate(C::legacy_practice_guide);
    check(app.overlay()==review,"Practice guide replaced the distress review");
    check(app.overlay_key({K::escape})&&!app.overlay()&&app.field(F::legacy_text).text=="SOS TEST MESSAGE",
          "Distress review dismissal lost the draft");
}
}
int main() {
    try {
        composition_and_layout();shared_handlers_and_background();stale_generations();keyboard_and_layers();practice_guide_lifecycle();
        std::cout<<"Shared overlay composition, scope, layout, input and lifecycle passed\n";
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
