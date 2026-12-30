#include "../src/gui/application.hpp"
#include "../src/gui/legacy/controller.hpp"
#include "../src/gui/legacy/presentation.hpp"
#include "../src/gui/legacy/plots.hpp"
#include "../src/gui/tunnel/screen.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/legacy/practice.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace datapump;
using namespace datapump::gui;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
const ui::Control& control(ui::Field field) {
    for(const auto& c:ui::console_screen())if(c.field==field)return c;
    throw std::runtime_error("Missing Legacy control");
}
const ui::Control& control(ui::Command command,ui::Page page=ui::Page::console) {
    for(const auto& c:ui::console_screen())if(c.command==command&&c.page==page)return c;
    throw std::runtime_error("Missing Legacy action");
}
void satellite_geometry(const Application& app) {
    using F=ui::Field;using B=ui::Bitmap;using P=ui::Page;using C=ui::Command;
    const auto& screen=ui::console_screen();
    const auto satellite=[&](auto match)->const ui::Control& {
        for(const auto& c:screen)if(c.page==P::legacy_satellite&&match(c))return c;
        throw std::runtime_error("Missing Legacy Satellite control");
    };
    const auto field=[&](F id)->const ui::Control& {
        return satellite([&](const auto& c){return c.field==id;});
    };
    const auto command=[&](C id)->const ui::Control& {
        return satellite([&](const auto& c){return c.command==id;});
    };
    const auto& map=satellite([](const auto& c){return c.bitmap==B::legacy_sat_map;});
    const auto tuning=std::ranges::find(screen,B::satellite_tuning_bar,&ui::Control::bitmap);
    check(tuning!=screen.end()&&std::ranges::count(screen,B::satellite_tuning_bar,&ui::Control::bitmap)==1&&
          tuning->persistent&&tuning->scope==ui::ScreenScope::shared&&tuning->slot==ui::Slot::transceiver_scale&&
          tuning->pointer_coordinates&&tuning->bitmap_wheel&&tuning->hide_label&&tuning->wide_bitmap&&app.control(*tuning).visible,
          "Legacy needs the shared, clickable and scrollable transceiver scale");
    const auto& waterfall=satellite([](const auto& c){return c.bitmap==B::legacy_waterfall;});
    const auto& full=satellite([](const auto& c){return c.command==ui::Command::legacy_sat_full_map;});
    const auto& timeline=field(F::legacy_sat_history);
    check(timeline.kind==ui::Kind::scrollbar&&timeline.horizontal_scrollbar&&app.control(timeline).enabled,
          "Legacy satellite preview needs an enabled horizontal scrollbar");
    const auto& history=control(F::legacy_historical_search);
    const auto& gpu=control(F::legacy_ft_gpu);
    check(map.pointer_coordinates&&map.secondary_pointer&&field(F::legacy_sat_projection).kind==ui::Kind::choice&&
          field(F::legacy_ft_slot).kind==ui::Kind::choice&&field(F::legacy_sat_status).read_only&&
          full.kind==ui::Kind::action,"Satellite needs a clickable map, projection, full map and live tuning controls");
    check(history.kind==ui::Kind::toggle&&history.persistent&&history.slot==ui::Slot::ft_intensive&&
          gpu.kind==ui::Kind::toggle&&gpu.persistent&&gpu.slot==ui::Slot::gpu&&
          app.control(history).label=="FT4/FT8 Intensive"&&app.control(gpu).label=="GPU"&&
          std::ranges::count(screen,F::legacy_ft_gpu,&ui::Control::field)==1&&
          std::ranges::count(screen,F::legacy_historical_search,&ui::Control::field)==1,
          "Legacy satellite and console must share one pair of FT header toggles");
    for(const auto size:{ui::Rect{0,0,ui::legacy_min_width,ui::legacy_min_height},
                         ui::Rect{0,0,ui::legacy_default_width,ui::legacy_default_height},
                         ui::Rect{0,0,1920,1080}}) {
        const auto frame=[&](const ui::Control& c){return app.control_layout(c,size.w,size.h).frame;};
        const auto world=frame(map),list=frame(field(F::legacy_sat_list)),detail=frame(field(F::legacy_sat_detail));
        const auto passes=frame(field(F::legacy_sat_passes));
        const auto scope=frame(field(F::legacy_sat_pass_scope)),tracking=frame(command(C::legacy_sat_listen));
        const auto satellites_tab=frame(command(C::legacy_sat_satellites));
        const auto passes_tab=frame(command(C::legacy_sat_passes)),setup_tab=frame(command(C::legacy_sat_setup));
        const auto status=frame(field(F::legacy_sat_status)),projection=frame(field(F::legacy_sat_projection));
        const auto orbit=frame(field(F::legacy_sat_orbit)),expand=frame(full),backend=frame(field(F::legacy_ft_status));
        const auto header=frame(control(F::matrix_header_status)),intensive=frame(history),acceleration=frame(gpu);
        const auto slot=frame(field(F::legacy_ft_slot));
        const auto plot=frame(waterfall),transcript=frame(field(F::legacy_transcript)),draft=frame(field(F::legacy_text));
        const auto slider=frame(timeline);
        const auto scale=app.control_layout(*tuning,size.w,size.h);
        check(scale.widget.h>=28&&scale.widget.w>=320&&header.y+header.h<=scale.frame.y&&
              scale.frame.x>=0&&scale.frame.x+scale.frame.w<=size.w&&
              scale.frame.y+scale.frame.h<=ui::fast_page_top-28,
              "The satellite tuning scale must fit between the modem selector and page tabs");
        check(scope.y==tracking.y&&tracking.x+tracking.w<scope.x&&scope.x+scope.w<size.w&&
              scope.w>=100&&tracking.w>=100&&scope.y+scope.h<=setup_tab.y,
              "Pass filter overlaps station controls or satellite tabs");
        check(world.w>=430&&world.h>=240&&world.x+world.w<list.x&&list.w>=360&&world.y==satellites_tab.y&&
              satellites_tab.x==list.x&&satellites_tab.x+satellites_tab.w<=passes_tab.x&&
              passes_tab.x+passes_tab.w<=setup_tab.x&&setup_tab.x+setup_tab.w<=list.x+list.w+1&&
              satellites_tab.w>=90&&passes_tab.w>=90&&setup_tab.w>=90&&
              satellites_tab.y+satellites_tab.h<list.y&&passes==list&&
              setup_tab.y+setup_tab.h<=frame(field(F::legacy_sat_latitude)).label_above().y&&
              frame(field(F::legacy_sat_latitude)).y+frame(field(F::legacy_sat_latitude)).h<=
                  frame(field(F::legacy_sat_port)).label_above().y&&
              frame(field(F::legacy_sat_port)).y+frame(field(F::legacy_sat_port)).h<=
                  frame(field(F::legacy_sat_trim_target)).label_above().y&&
              frame(field(F::legacy_sat_trim_target)).y+frame(field(F::legacy_sat_trim_target)).h<=
                  frame(field(F::legacy_sat_qo_rx_lo)).label_above().y&&
              frame(field(F::legacy_sat_qo_rx_lo)).y+frame(field(F::legacy_sat_qo_rx_lo)).h<=detail.label_above().y&&
              slider.x==world.x&&slider.y>=world.y+world.h&&slider.y+slider.h<status.y&&
              detail.x==list.x&&detail.y+detail.h<=status.y&&list.y+list.h<status.y&&
              status.h>=64&&status.y+status.h<size.h,
              "Satellite setup and list must share the space next to a live, readable map");
        check(header.x+header.w<intensive.x&&intensive.w>=160&&intensive.x+intensive.w<acceleration.x&&
              intensive.y==acceleration.y,"Legacy FT header toggles overlap the shared status or each other");
        check(status.x+status.w<orbit.x&&orbit.w>=64&&orbit.x+orbit.w<projection.x&&projection.x+projection.w<expand.x&&expand.x+expand.w<slot.x&&
              projection.w>=100&&expand.w>=100&&expand.y==projection.y&&slot.y==expand.y&&
              slot.x+slot.w<size.w&&slot.w>=105&&slot.y+slot.h<=backend.y&&
              backend.x==orbit.x&&backend.y+backend.h<frame(field(F::legacy_profile)).label_above().y&&
              plot.w>=340&&plot.h>=150&&plot.x+plot.w<transcript.x&&
              transcript.y+transcript.h<draft.label_above().y&&draft.x+draft.w<size.w,
              "Satellite FT search, waterfall or real-time text controls overlap");
    }
}
void satellite_offset() {
    using F=ui::Field;
    Application app({.simulation=true});
    app.select(F::fast_mode,"legacy");
    app.select_page(ui::Page::legacy_satellite);
    satellite_geometry(app);
    const auto& offset=control(F::legacy_sat_offset);
    const auto& state=app.field(offset.field);
    check(!app.field(F::developer_mode).checked&&app.control(offset).visible&&app.control(offset).enabled&&
          state.text.empty()&&state.transient_text=="Auto"&&state.disabled_text=="Auto",
          "Ordinary satellite tuning must present Auto without inserting it into the editor");
    app.edit(offset.field,"+5000");
    app.activate(ui::Command::legacy_sat_apply);
    for(bool developer:{true,false}) {
        app.toggle(F::developer_mode,developer);
        check(app.control(offset).visible&&state.text=="+5000"&&state.transient_text.empty()&&state.disabled_text.empty(),
              "Developer mode hid or replaced the channel offset");
    }
    app.edit(offset.field,"");
    check(state.transient_text=="Auto · Apply","Clearing a manual channel prematurely indicated Auto");
    app.activate(ui::Command::legacy_sat_apply);
    check(state.text.empty()&&state.transient_text=="Auto","Applying a blank offset did not restore Auto");
    const auto& transmit=control(ui::Command::legacy_transmit,ui::Page::legacy_satellite);
    app.select(F::legacy_sat_operation,"voice");
    const auto voice=app.control(transmit);
    check(voice.visible&&!voice.enabled&&voice.contextual_help.find("Voice")!=std::string::npos&&
          voice.contextual_help.find("Morse / data")!=std::string::npos,
          "Satellite Transmit must explain the Voice setting even with an empty draft");
    app.select(F::legacy_sat_operation,"data");
    const auto data=app.control(transmit);
    check(!data.enabled&&!data.contextual_help.empty()&&data.contextual_help.find("Voice")==std::string::npos,
          "Switching to satellite data left a stale Voice warning");
}
void shared_ft_controls() {
    using F=ui::Field;using P=ui::Page;
    // No session start or audio polling. Exercise the real shared controls
    // without opening a radio, including updates to the inactive modem.
    Application app({.simulation=true});
    const auto& legacy=control(F::legacy_historical_search);
    const auto& matrix=control(F::satellite_ft_intensive);
    const auto& gpu=control(F::legacy_ft_gpu);
    app.select(F::fast_mode,"legacy");
    const bool matrix_gpu=app.field(F::matrix_gpu).checked;
    const bool legacy_gpu=app.field(gpu.field).checked;
    check(app.control(legacy).visible&&!app.control(matrix).visible&&
          !app.field(legacy.field).checked&&!app.field(matrix.field).checked,
          "FT4/FT8 Intensive must start off and appear only for the active modem");
    app.toggle(legacy,true);
    check(app.field(legacy.field).checked&&app.field(matrix.field).checked,
          "Legacy console did not update the Matrix satellite intensive preference");
    app.select_page(P::legacy_satellite);
    check(app.page()==P::legacy_satellite&&app.control(legacy).visible&&app.control(gpu).visible&&
          app.control(legacy).state.checked,"Legacy Satellite lost the shared console toggles");
    const auto& satellites=control(F::legacy_sat_list);
    const auto& passes=control(F::legacy_sat_passes);
    const auto& scope=control(F::legacy_sat_pass_scope);
    const auto& setup=control(F::legacy_sat_latitude);
    check(app.control(satellites).visible&&!app.control(passes).visible&&!app.control(setup).visible&&
          !app.control(scope).visible,
          "Legacy Satellite did not start on the satellite list");
    app.activate(ui::Command::legacy_sat_passes);
    check(!app.control(satellites).visible&&app.control(passes).visible&&!app.control(setup).visible&&
          app.control(scope).visible&&app.control(scope).enabled&&app.field(scope.field).selected=="all",
          "Passes subtab did not show the forecast list");
    const auto target=app.field(F::legacy_sat_target).selected,op=app.field(F::legacy_sat_operation).selected;
    app.select(scope,"radio");
    check(app.field(scope.field).selected=="radio"&&app.field(F::legacy_sat_target).selected==target&&
          app.field(F::legacy_sat_operation).selected==op,"Pass filter changed the radio selection");
    app.activate(ui::Command::legacy_sat_setup);
    check(!app.control(satellites).visible&&!app.control(passes).visible&&!app.control(setup).visible&&
          !app.control(scope).visible&&app.control(control(F::legacy_sat_minimum)).visible,
          "Ordinary Setup must hide coordinate editors and show elevation");
    app.toggle(F::developer_mode,true);
    check(app.control(setup).visible&&app.control(control(F::legacy_sat_longitude)).visible,
          "Developer Setup did not show station coordinates");
    app.toggle(F::developer_mode,false);
    app.activate(ui::Command::legacy_sat_passes);
    check(app.field(scope.field).selected=="radio","Switching subtabs lost the forecast filter");
    app.select(scope,"all");
    app.activate(ui::Command::legacy_sat_satellites);
    check(app.control(satellites).visible&&!app.control(passes).visible&&!app.control(setup).visible,
          "Satellites subtab did not restore the satellite list");
    app.toggle(gpu,!legacy_gpu);
    check(app.field(gpu.field).checked!=legacy_gpu&&app.field(F::matrix_gpu).checked==matrix_gpu&&
          app.field(legacy.field).checked,"Legacy GPU changed the Matrix GPU or intensive preference");
    app.select(control(F::legacy_sat_projection),"globe");
    app.activate(ui::Command::legacy_sat_full_map);
    const auto overlay=app.overlay();
    check(overlay&&app.field(F::legacy_sat_projection).selected=="globe"&&
          std::ranges::any_of(overlay->controls,[](const auto& c){return c.bitmap==ui::Bitmap::legacy_sat_map;}),
          "Legacy full map did not open with the selected globe");
    const auto radius=std::ranges::find(overlay->controls,F::legacy_sat_radius,&ui::Control::field);
    const auto rotation=std::ranges::find(overlay->controls,F::legacy_sat_rotation,&ui::Control::field);
    const auto orbit=std::ranges::find(overlay->controls,F::legacy_sat_orbit,&ui::Control::field);
    const auto timeline=std::ranges::find(overlay->controls,F::legacy_sat_history,&ui::Control::field);
    check(timeline!=overlay->controls.end()&&timeline->horizontal_scrollbar&&app.control(*timeline).enabled,
          "Legacy full map has no time preview");
    check(radius!=overlay->controls.end()&&app.control(*radius).enabled&&
          app.field(F::legacy_sat_radius).selected=="5"&&
          std::ranges::any_of(app.field(F::legacy_sat_radius).options,[](const auto& o){return o.id=="0";}),
          "Legacy full map did not expose the default and exact-site certainty choices");
    check(rotation!=overlay->controls.end()&&app.control(*rotation).enabled&&
          orbit!=overlay->controls.end(),"Legacy full map lost its globe rotation or orbit control");
    std::vector<ui::Rect> frames;
    for(const auto& c:overlay->controls) {
        const auto r=app.control_layout(c,ui::legacy_min_width,ui::legacy_min_height,overlay->controls).frame;
        check(app.control(c).visible&&r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&
              r.x+r.w<=ui::legacy_min_width&&r.y+r.h<=ui::legacy_min_height,"Legacy full map control clipped");
        for(const auto& f:frames)
            check(r.x+r.w<=f.x||f.x+f.w<=r.x||r.y+r.h<=f.y||f.y+f.h<=r.y,"Legacy full map controls overlap");
        frames.push_back(r);
    }
    const auto projection=std::ranges::find(overlay->controls,F::legacy_sat_projection,&ui::Control::field);
    check(projection!=overlay->controls.end(),"Legacy full map cannot switch projections");
    app.select(*projection,"sky");
    check(app.field(projection->field).selected=="sky"&&app.control(*rotation).enabled,
          "Legacy full map cannot rotate the local sky");
    app.select(*rotation,"east");
    app.select(*projection,"NW");
    check(app.field(projection->field).selected=="NW"&&!app.control(*rotation).enabled,
          "Legacy full map did not lock compass north-west up");
    app.select(*projection,"globe");
    app.select(*radius,"25");
    check(app.overlay_key({ui::Key::escape})&&!app.overlay()&&app.page()==P::legacy_satellite&&
          app.field(F::legacy_sat_projection).selected=="globe"&&app.field(F::legacy_sat_radius).selected=="25",
          "Escape failed to restore the Legacy satellite page and camera");
    app.select(F::fast_mode,"matrix");
    check(!app.control(legacy).visible&&!app.control(matrix).visible,
          "FT4/FT8 Intensive leaked into the Matrix console");
    app.select_page(P::matrix_satellite);
    check(app.control(matrix).visible&&app.control(matrix).state.checked,
          "Matrix Satellite lost the Legacy intensive preference");
    app.toggle(matrix,false);
    check(!app.field(matrix.field).checked&&!app.field(legacy.field).checked&&
          app.field(gpu.field).checked!=legacy_gpu&&app.field(F::matrix_gpu).checked==matrix_gpu,
          "Matrix Satellite did not update Legacy independently of GPU settings");
    app.select(F::fast_mode,"legacy");
    check(!app.control(legacy).state.checked,"Returning to Legacy restored an obsolete intensive preference");
    app.close();
}
void presentation_and_isolation() {
    using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});
    app.toggle(F::developer_mode,true);
    app.select(F::fast_mode,"matrix");
    app.edit(F::matrix_message_bits,"00101011 0");
    app.select_page(ui::Page::matrix_simulation);
    const auto encryption=app.field(F::matrix_security).selected,carrier=app.field(F::matrix_link_carrier).text;
    app.select(F::fast_mode,"fast");app.edit(F::fast_text,"retained fast text");
    app.select(F::fast_profile,"wire"); // The short acoustic default only offers QPSK.
    app.select(F::fast_expected_snr,"70");
    app.select(F::fast_constellation,"256");app.select(F::fast_encryption,"private");
    app.select(F::fast_mode,"legacy");
    const auto& choices=app.field(F::fast_mode).options;
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    check(choices.size()==11&&choices[8].id=="virtual-recording"&&
          choices[8].label=="Virtual Transceiver Recording","Missing recording choice after Legacy Monitor");
#else
    check(choices.size()==10,"Unexpected Legacy dropdown size");
#endif
    check(app.field(F::fast_mode).options[2].label=="Satellite Tunnel"&&
          app.field(F::fast_mode).options[5].label=="Legacy Modem"&&
          app.field(F::fast_mode).options[6].id=="legacy-satellite"&&
          app.field(F::fast_mode).options[7].label=="Legacy Monitor"&&
          choices[choices.size()-2].label=="Satellite Predictions"&&
          choices.back().label=="Satellite Recovery","Legacy dropdown choice missing");
    const auto legacy_sizing=app.window_sizing();
    check(legacy_sizing.width==ui::legacy_default_width&&legacy_sizing.height==ui::legacy_default_height&&
          legacy_sizing.min_width==ui::legacy_min_width&&legacy_sizing.min_height==ui::legacy_min_height,
          "Legacy selection must apply its compact native window size");
    std::size_t actions=0,editors=0,plots=0;
    for(const auto& c:ui::console_screen()) {
        const auto view=app.control(c);
        if(c.scope==ui::ScreenScope::matrix||c.scope==ui::ScreenScope::fast)check(!view.visible,"Another modem's controls leaked into Legacy");
        if(c.scope==ui::ScreenScope::legacy&&c.page==ui::Page::console) {
            if(c.field==F::legacy_labels)check(!view.visible,"Label snapshot should start hidden");
            else check(view.visible,"Legacy control is hidden");
            if(c.kind==ui::Kind::action)++actions;
            if(c.kind==ui::Kind::text&&c.multiline)++editors;
            if(c.kind==ui::Kind::bitmap)++plots;
            for(const auto size:{ui::Rect{0,0,ui::legacy_min_width,ui::legacy_min_height},
                                 ui::Rect{0,0,ui::legacy_default_width,ui::legacy_default_height},
                                 ui::Rect{0,0,1920,1080}}) {
                const auto r=app.control_layout(c,size.w,size.h).frame;
                check(r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=size.w&&r.y+r.h<=size.h,"Legacy control lies outside the desktop");
            }
        }
    }
    check(actions==13&&editors==3&&plots==1&&app.enabled(C::legacy_clear_received)&&
          !app.enabled(C::legacy_find_verified),"Legacy console is missing its history, message, monitor or key actions");
    app.activate(C::legacy_read_labels);
    check(app.control(control(F::legacy_labels)).visible&&!app.control(control(F::legacy_transcript)).visible&&
          app.field(F::legacy_labels).text=="No visible waterfall labels.","Label snapshot did not replace the transcript");
    app.activate(C::legacy_read_labels);
    check(!app.control(control(F::legacy_labels)).visible&&app.control(control(F::legacy_transcript)).visible,
          "Chat did not return after closing the label snapshot");
    check(app.page_visible(ui::Page::console)&&app.page_visible(ui::Page::legacy_trust)&&app.page_visible(ui::Page::legacy_map)&&
          !app.page_visible(ui::Page::fast_modem)&&!app.page_visible(ui::Page::matrix_setup),
          "Legacy must expose Console, Web of trust and World map without other modem tabs");
    const auto& transcript=control(F::legacy_transcript);
    check(transcript.read_only&&app.control(transcript).enabled,"Transcript must remain selectable while read-only");
    check(control(F::legacy_verification).read_only&&app.control(control(F::legacy_verification)).visible,
          "Console lacks the read-only signature result");
    const auto& bar=control(F::legacy_history_scroll);
    check(bar.wheel_up==C::legacy_wheel_newer&&bar.wheel_down==C::legacy_wheel_older&&bar.click==C::none,
          "Live RX history must run from live at the top to older audio below");
    app.edit(transcript,"must not modify transcript");check(app.field(F::legacy_transcript).text.empty(),"Read-only transcript accepted an edit");
    const auto& modes=app.field(F::legacy_profile).options;
    check(app.field(F::legacy_carrier).text=="1500"&&
          std::ranges::count_if(modes,[](const auto& option){return option.enabled;})==18,
          "Legacy frequency or modes are incorrect");
    constexpr std::array<std::string_view,10> first_modes={
        "group-bpsk31","bpsk31","bpsk63","bpsk125","group-qpsk31","qpsk31","qpsk63","qpsk125",
        "group-olivia4-2000","olivia4-2000"};
    check(modes.size()==23,"Legacy modulation groups are missing");
    for(std::size_t i=0;i<first_modes.size();++i) {
        check(modes[i].id==first_modes[i],"PSK families must appear in order");
        check(modes[i].enabled==!modes[i].id.starts_with("group-"),"A modulation heading is selectable");
    }
    app.select(F::legacy_profile,"group-qpsk31");
    check(app.field(F::legacy_profile).selected=="bpsk31","A heading was selected as a profile");
    for(const auto& id:{"qpsk63","qpsk125","olivia8-250","olivia16-1000","olivia32-1000","contestia4-125","contestia8-250",
                        "contestia16-500","contestia32-1000","contestia64-2000"}) {
        app.select(F::legacy_profile,id);
        check(app.field(F::legacy_profile).selected==id,"New MFSK profile unavailable at the default carrier");
    }
    app.select(F::legacy_profile,"qpsk31");
    check(app.field(F::legacy_profile).selected=="qpsk31","No QPSK31 profile");
    check(!app.enabled(C::legacy_transmit),"Empty Legacy draft enabled TX");
    check(app.field(F::legacy_squelch).selected=="normal","Legacy squelch default changed");
    const auto& channels=control(F::transceiver_channels);
    const bool developer=app.field(F::developer_mode).checked;
    app.toggle(F::developer_mode,false);
    check(!app.control(channels).visible,"Channels must be hidden in the ordinary Legacy view");
    app.toggle(F::developer_mode,true);
    check(channels.kind==ui::Kind::choice&&app.control(channels).visible&&
          app.field(F::legacy_mono).selected=="left"&&app.control(channels).state.selected=="left"&&
          app.field(F::legacy_mono).options.size()==3,"Legacy and shared channel dropdowns disagree");
    for(const auto mode:{"right","stereo","left"}) {
        app.select(channels,mode);
        check(app.field(F::legacy_mono).selected==mode&&app.control(channels).state.selected==mode,
              "Shared channel selection did not reach Legacy");
    }
    app.toggle(F::developer_mode,developer);
    app.select(F::legacy_squelch,"high");
    check(app.field(F::legacy_squelch).selected=="high","Legacy squelch selection ignored");
    app.select(F::legacy_squelch,"normal");
    app.edit(F::legacy_text,"CQ TEST\n");app.edit(F::legacy_carrier,"1700");app.select(F::legacy_profile,"bpsk125");
    check(app.enabled(C::legacy_transmit),"Legacy text draft did not enable TX");
    check(transcript.styled_text&&control(F::legacy_hovered_key).read_only&&
          control(F::legacy_signature).kind==ui::Kind::toggle&&
          control(F::legacy_receive_keys).kind==ui::Kind::toggle&&
          control(F::legacy_historical_search).kind==ui::Kind::toggle,
          "Legacy authentication and monitoring controls are missing");
    const auto& sos=control(F::legacy_sos_search);
    const auto& notifications=control(F::legacy_sos_notifications);
    check(notifications.kind==ui::Kind::toggle&&app.control(notifications).enabled&&
          app.field(F::legacy_sos_notifications).checked&&notifications.slot==ui::Slot::legacy_sos_notifications,
          "SOS notifications must be enabled by default on the Legacy console");
    check(sos.kind==ui::Kind::toggle&&sos.slot==ui::Slot::legacy_sos_search&&
          std::string_view(sos.label)=="Morse SOS historical search"&&app.control(sos).enabled&&
          !app.field(F::legacy_sos_search).checked,"Morse SOS historical search must be opt-in");
    app.toggle(F::legacy_sos_search,true);
    check(app.field(F::legacy_sos_search).checked&&!app.field(F::legacy_historical_search).checked&&
          app.field(F::legacy_profile).selected=="bpsk125"&&app.field(F::legacy_carrier).text=="1700",
          "SOS search changed tuning or enabled FT history");
    app.toggle(F::legacy_sos_notifications,false);
    check(!app.field(F::legacy_sos_notifications).checked&&app.field(F::legacy_sos_search).checked,
          "SOS notifications changed historical search");
    app.toggle(F::legacy_sos_search,false);
    check(!app.field(F::legacy_sos_notifications).checked,"Historical search changed SOS notifications");
    app.toggle(F::legacy_sos_notifications,true);
    app.toggle(F::legacy_sos_search,true);
    app.select_page(ui::Page::legacy_trust);
    check(app.page()==ui::Page::legacy_trust&&control(F::legacy_key_list).kind==ui::Kind::list&&
          control(F::legacy_cipher).read_only&&control(F::legacy_identity).kind==ui::Kind::choice&&
          control(F::legacy_filter).kind==ui::Kind::toggle&&control(F::legacy_not_filter).kind==ui::Kind::toggle,
          "Legacy trust controls are missing");
    check(!app.field(F::legacy_filter).checked&&app.field(F::legacy_filter_text).text=="party-*",
          "Legacy trust filter must default to unchecked with the party pattern");
    app.select_page(ui::Page::legacy_map);
    check(app.page()==ui::Page::legacy_map&&control(F::legacy_map_detail).read_only&&
          control(F::legacy_map_list).kind==ui::Kind::list,"World map presentation is missing");
    for(auto field:{F::legacy_map_ft,F::legacy_map_psk,F::legacy_map_olivia,F::legacy_map_contestia,F::legacy_map_morse}) {
        check(app.field(field).checked,"World map sources should default on");
        app.toggle(field,false);check(!app.field(field).checked,"Map source could not be disabled");
        app.toggle(field,true);
    }
    check(!app.enabled(C::legacy_map_clear)&&app.field(F::legacy_text).text=="CQ TEST\n",
          "Empty map has reports or discarded the draft");
    app.select_page(ui::Page::console);
    app.edit(F::matrix_message_bits,"111");app.select(F::fast_encryption,"amateur_zeros");app.edit(F::fast_text,"stale fast");
    app.select(F::fast_mode,"matrix");
    check(app.field(F::matrix_message_bits).text=="00101011 0"&&
          app.field(F::matrix_security).selected==encryption&&app.field(F::matrix_link_carrier).text==carrier,
          "Legacy changed Matrix settings or draft");
    app.edit(F::legacy_text,"stale hidden Legacy draft");
    app.edit(F::legacy_text,"stale hidden Legacy draft");
    app.select(F::fast_mode,"fast");
    const auto fast_sizing=app.window_sizing();
    check(fast_sizing.width==ui::default_width&&fast_sizing.height==ui::fast_default_height&&
          fast_sizing.min_width==ui::min_width&&fast_sizing.min_height==ui::fast_min_height,
          "Fast selection must retain its existing compact window size");
    check(app.field(F::fast_text).text=="retained fast text"&&app.field(F::fast_encryption).selected=="private"&&app.field(F::fast_constellation).selected=="256",
        "Legacy changed Fast source/encryption/modulation settings");
    app.select(F::fast_mode,"legacy");
    check(app.field(F::legacy_text).text=="CQ TEST\n"&&app.field(F::legacy_carrier).text=="1700"&&app.field(F::legacy_profile).selected=="bpsk125",
        "Legacy settings/draft were not retained");
    check(app.field(F::legacy_sos_search).checked,"Switching modems lost the SOS search preference");
    app.toggle(F::legacy_sos_search,false);
    check(!app.field(F::legacy_sos_search).checked,"Morse SOS search could not be disabled");
    app.close();
}
void tunnel_navigation_isolation() {
    using F=ui::Field;using P=ui::Page;using C=ui::Command;
    Application app({.page=P::fast_modem});
    const auto& selector=app.field(F::fast_mode);
    check(selector.options.size()>2&&selector.options[1].label=="Fast Modem"&&
          selector.options[2].id=="tunnel"&&selector.options[2].label=="Satellite Tunnel",
          "Satellite Tunnel must follow Fast Modem for every launch");
    const auto& clear=*std::ranges::find_if(ui::console_screen(),[](const auto& c){return c.command==C::tunnel_clear_received;});
    const auto& echo=*std::ranges::find_if(tunnel_ui::screen(),[](const auto& c){return c.field==F::tunnel_monitor_echo;});
    const auto& fail=*std::ranges::find_if(tunnel_ui::screen(),[](const auto& c){return c.field==F::tunnel_test_to_fail;});
    const auto& suite=*std::ranges::find_if(tunnel_ui::screen(),[](const auto& c){return c.command==C::tunnel_suite_all;});
    app.toggle(F::developer_mode,true);
    app.select(F::fast_mode,"tunnel");
    check(app.page()==P::tunnel_satellite&&app.page_visible(P::tunnel_satellite)&&
          !app.page_visible(P::console)&&app.page_visible(P::tunnel_live)&&!app.audio_allowed()&&
          app.control(clear).visible&&app.control(clear).enabled,
          "Tunnel must open its Satellite page without a Console or inherited radio session");
    app.select_page(P::tunnel_live);
    check(app.page()==P::tunnel_live,"Tunnel Live / Test tab did not open");
    auto revision=app.revision();
    app.toggle(F::tunnel_test_to_fail,true);
    check(app.field(F::tunnel_test_to_fail).checked&&app.revision()>revision,
          "Tunnel control changes did not advance the application revision");
    app.toggle(F::developer_mode,false);
    check(app.page()==P::tunnel_satellite&&!app.page_visible(P::tunnel_live)&&
          !app.control(echo).visible&&!app.control(echo).enabled&&
          !app.control(fail).visible&&!app.control(fail).enabled&&
          !app.field(F::tunnel_test_to_fail).checked&&!app.enabled(C::tunnel_suite_all),
          "Disabling Developer mode did not disarm and hide Tunnel Live / Test");
    revision=app.revision();
    app.toggle(F::tunnel_monitor_echo,true);
    app.toggle(F::tunnel_test_to_fail,true);
    app.activate(C::tunnel_suite_all);
    check(!app.field(F::tunnel_monitor_echo).checked&&!app.field(F::tunnel_test_to_fail).checked&&
          !app.enabled(C::tunnel_suite_all)&&app.revision()==revision,
          "Hidden Tunnel developer controls accepted direct commands");
    app.start();
    app.toggle(F::developer_mode,true);
    app.select_page(P::tunnel_live);
    check(app.enabled(C::tunnel_suite_all),"Visible Developer suite command was unexpectedly gated");
    app.select_page(P::tunnel_satellite);
    revision=app.revision();
    app.activate(C::tunnel_suite_all);
    check(!app.enabled(C::tunnel_suite_all)&&app.revision()==revision,
          "Tunnel suite command remained directly callable outside Live / Test");
    app.select(F::fast_mode,"fast");
    check(app.page_visible(P::console)&&!app.page_visible(P::tunnel_satellite),
          "Leaving Tunnel did not restore the selected modem's pages");
    app.close();
}
void matrix_to_tunnel_drains_active_owner() {
    using F=ui::Field;using P=ui::Page;using C=ui::Command;
    matrix_ui::SatelliteHardware hardware;
    hardware.discover=[](auto,auto){return matrix_ui::Ic7100Usb{.error="Test radio disconnected"};};
    Application app({.simulation=true},std::move(hardware));
    app.start();
    app.select_page(P::console);
    app.activate(C::load_amateur);
    app.select(F::matrix_source,"simulation");
    app.toggle(F::matrix_gpu,false);
    app.select(F::matrix_link_preset,"acoustic");
    app.edit(F::matrix_message_text,"e");
    check(app.enabled(C::matrix_start),"Mock Matrix receiver was not ready to start");
    app.activate(C::matrix_start);
    if(!app.enabled(C::matrix_cancel))
        throw std::runtime_error("Matrix simulation did not retain an active worker: "+app.field(F::matrix_status).text);
    app.select(F::fast_mode,"tunnel");
    check(app.field(F::tunnel_source).selected=="live","Normal Tunnel startup should use Live audio");
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!app.enabled(C::tunnel_listen)&&std::chrono::steady_clock::now()<deadline) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(app.page()==P::tunnel_satellite&&app.enabled(C::tunnel_listen),
          "Tunnel did not acquire its independent station after the active Matrix owner drained");
    app.close();
    const auto shutdown=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!app.finished()&&std::chrono::steady_clock::now()<shutdown) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(app.finished(),"Matrix-to-Tunnel handoff did not close cleanly");
}
void shared_distress_header() {
    using F=ui::Field;using P=ui::Page;
    Application app({.simulation=true});
    app.toggle(F::developer_mode,true);
    const auto& header=control(F::matrix_header_status);
    check(header.kind==ui::Kind::label&&header.scope==ui::ScreenScope::shared&&
          header.persistent&&header.slot==ui::Slot::matrix_header_status&&
          header.purpose==ui::ControlPurpose::presentation,
          "Distress status must use a shared persistent header control");
    for(const auto& [modem,page]:std::array{
            std::pair{"fast",P::fast_modem},std::pair{"matrix",P::matrix_setup},
            std::pair{"legacy",P::legacy_trust}}) {
        app.select(F::fast_mode,modem);
        check(app.control(header).visible,"Shared header missing on a modem console");
        app.select_page(page);
        const auto view=app.control(header);
        check(app.page()==page&&view.visible&&view.label==app.field(F::matrix_header_status).text,
              "Shared header missing or bound to another modem on a settings page");
        if(std::string_view(modem)=="matrix")
            check(!view.label.empty(),"Matrix lost its ordinary status when no SOS is latched");
        else check(view.label.empty(),"A stale Matrix status leaked into another modem");
    }
    app.close();
}
void practice_arrows() {
    using F=ui::Field;using C=ui::Command;using P=ui::Page;using K=ui::Key;
    Application app({.simulation=true});
    app.select(F::fast_mode,"legacy");
    app.edit(F::legacy_text,"draft");
    app.toggle(F::developer_mode,true);
    auto edge=[&](K key,bool down) {return app.key_edge({key},down);};
    auto status=[&](std::string_view word) {return app.field(F::legacy_practice_status).text.find(word)!=std::string::npos;};
    auto marks=[&] {return app.field(F::legacy_practice_marks).text;};
    check(!app.key_edges_active()&&!edge(K::up,true),"Console intercepted practice arrows");
    app.select_page(P::legacy_practice);
    check(app.key_edges_active()&&status("Key up")&&!status("Inverted"),"Practice did not start idle");
    const auto& example=control(F::legacy_practice_example);
    check(!example.read_only&&control(F::legacy_practice_preview).read_only&&
          example.submit==C::legacy_practice_transmit&&!app.enabled(example.submit),"Invalid example controls");
    const auto& play_example=control(C::legacy_practice_transmit,P::legacy_practice);
    check(app.control(play_example).contextual_help.find("Morse example")!=std::string::npos,
          "Practice Transmit did not explain its empty example");
    app.edit(example.field,"A B");
    check(app.field(F::legacy_practice_preview).text==".- / -..."&&app.enabled(example.submit),
          "Missing real-time Morse translation");
    app.edit(example.field,"A#");
    check(!app.enabled(example.submit)&&app.field(F::legacy_practice_preview).text.find("character 2")!=std::string::npos,
          "Unsupported character retained a stale, playable example");
    app.edit(example.field,"a b");
    auto play=[&] {
        check(app.submit(example,false,false)&&status("Playing example")&&
              !app.enabled(C::legacy_transmit)&&app.field(F::legacy_text).text=="draft",
              "Example submission did not stay local");
    };
    play();app.release_keys();
    check(status("Key up"),"Focus loss left the example active");
    play();app.select(F::legacy_practice_pitch,"750");
    check(status("Key up"),"Changing pitch did not stop example");
    play();app.activate(C::legacy_practice_clear);
    check(status("Key up")&&app.field(example.field).text=="a b","Clear failed to stop or lost the example");
    play();app.select_page(P::console);app.select_page(P::legacy_practice);
    check(status("Key up")&&app.field(example.field).text=="a b","Leaving the tab did not stop playback");
    app.edit(example.field,"");
    check(!edge(K::space,true)&&!app.key_edge({K::left,true},true)&&
          !app.key_edge({K::right,false,true},true)&&!app.key_edge({K::down,false,false,true},true),
          "Modified or unrelated keys consumed by practice");
    check(edge(K::left,true)&&edge(K::left,true)&&app.key_edge({K::left},true,true)&&
          edge(K::left,false)&&edge(K::right,true)&&edge(K::right,false)&&marks()==".-",
          "Expected one element per physical Left or Right press");
    app.activate(C::legacy_practice_clear);
    check(edge(K::down,true)&&status("Key down")&&app.key_edge({K::down,true},false)&&status("Key up"),
          "Modifier change stranded the straight key");
    check(edge(K::up,true)&&status("Inverted")&&status("Key up")&&edge(K::up,false)&&status("Key down"),
          "Up did not arm inversion and sound on release");
    check(edge(K::up,true)&&edge(K::up,true)&&status("Key up")&&edge(K::up,false)&&status("Key down"),
          "Repeated Up did not mute and resume");
    check(edge(K::down,true)&&!status("Inverted")&&status("Key down")&&edge(K::down,false)&&status("Key up"),
          "Down did not restore straight keying");
    edge(K::up,true);edge(K::down,true);edge(K::up,false);
    check(status("Key down")&&!status("Inverted"),"Late Up release latched over Down");
    app.activate(C::legacy_practice_key);edge(K::down,false);
    check(status("Key down"),"Down release lifted a held button");
    edge(K::down,true);app.activate(C::legacy_practice_release);
    check(status("Key down"),"Button release lifted held Down");
    edge(K::down,false);
    edge(K::up,true);app.release_keys();
    check(!edge(K::up,false)&&status("Key up")&&!status("Inverted"),"Focus loss left a pending inversion");
    auto invert=[&] {edge(K::up,true);edge(K::up,false);check(status("Inverted")&&status("Key down"),"Cannot invert");};
    auto idle=[&] {check(status("Key up")&&!status("Inverted"),"Practice reset left the key active");};
    invert();app.release_keys();idle();
    invert();app.set_service_active(true);idle();
    check(!edge(K::left,true),"Background keying during service dialog");
    app.set_service_active(false);
    invert();app.select(F::legacy_practice_wpm,"20");idle();
    invert();app.activate(C::legacy_practice_clear);idle();
    invert();app.select_page(P::console);idle();
    app.select_page(P::legacy_practice);idle();
    invert();app.toggle(F::developer_mode,false);idle();
    check(!app.key_edges_active()&&!edge(K::right,true)&&app.field(F::legacy_text).text=="draft"&&
          !app.field(F::legacy_practice_audio).checked,"Practice arrows escaped practice or enabled audio");
    app.close();
}
void practice_paddles() {
    using F=ui::Field;using C=ui::Command;using P=ui::Page;using K=ui::Key;
    Application app({.simulation=true});
    app.select(F::fast_mode,"legacy");app.toggle(F::developer_mode,true);
    app.select_page(P::legacy_practice);
    const auto& controls=ui::console_screen();
    const auto left=std::ranges::find(controls,C::legacy_practice_dot,&ui::Control::command);
    const auto right=std::ranges::find(controls,C::legacy_practice_dash,&ui::Control::command);
    check(left!=controls.end()&&right!=controls.end()&&left->release==C::legacy_practice_dot_release&&
          right->release==C::legacy_practice_dash_release,"Paddle buttons must deliver independent releases");
    const auto& choice=app.field(F::legacy_practice_keyer);
    check(choice.selected=="classic"&&choice.options.size()==7&&!app.field(F::legacy_practice_reverse).checked,
          "Classic paddle defaults changed");
    app.select(F::legacy_practice_keyer,"unknown");
    check(choice.selected=="classic","Unknown practice keyer accepted");
    app.toggle(F::legacy_practice_reverse,true);
    check(app.control(*left).label=="Left · Dash"&&app.control(*right).label=="Right · Dot",
          "Reversing paddles left stale captions");
    app.key_edge({K::left},true);app.key_edge({K::left},false);
    app.activate(*right);
    check(app.field(F::legacy_practice_marks).text=="-.","Keyboard and screen did not swap together");
    auto sounding=[&] {return app.field(F::legacy_practice_status).text.starts_with("Key down");};
    app.select(F::legacy_practice_keyer,"sideswiper");
    check(app.control(*left).label=="Left · Key"&&app.control(*right).label=="Right · Key",
          "Sideswiper still labels the contacts as timed elements");
    app.press(*left,true);app.key_edge({K::left},true);app.press(*left,false);
    check(sounding(),"Pointer release lifted the keyboard paddle");
    app.key_edge({K::right},true);app.key_edge({K::left},false);
    check(sounding(),"Releasing the first sideswiper paddle lifted the second");
    app.key_edge({K::right},false);check(!sounding(),"Both sideswiper contacts up still keyed");
    app.press(*right,true);app.toggle(F::legacy_practice_reverse,false);
    check(!sounding(),"Changing paddle direction did not cancel a held key");
    app.press(*right,false);
    for(const auto& keyer:{"single","iambic-a","iambic-b","ultimatic","bug"}) {
        app.select(F::legacy_practice_keyer,keyer);
        check(choice.selected==keyer&&app.key_edge({K::left},true),"Cannot key with selected paddle mode");
        app.press(*right,true);
        app.key_edge({K::down},true);app.press(*right,false);
        check(sounding()&&!app.key_edge({K::left},false),"Stale paddle release interrupted straight key");
        app.key_edge({K::down},false);check(!sounding(),"Manual takeover left a paddle down");
        app.key_edge({K::right},true);app.release_keys();
        check(!sounding()&&!app.key_edge({K::right},false),"Focus loss retained a paddle");
    }
    app.close();
}
// Follow the displayed notation with Classic taps on a virtual clock.
// A mixed drill must be possible to pass at exactly the indicated pace.
void key_practice_preview(unsigned speed,const std::string& passage,const std::string& preview) {
    legacy::MorsePractice key;
    key.configure(speed,700);
    const auto dot=std::chrono::microseconds(1200000/speed);
    auto now=legacy::MorsePractice::Clock::now();
    key.start_sending_check(passage,now);
    bool checked_readout=false;
    for(char c:preview) {
        // Every mark includes the first quiet dot. A space adds two,
        // so the three tokens in " / " bring a word gap to seven.
        if(c==' '||c=='/')now+=2*dot;
        else {
            key.element(c=='-',now);
            now+=(c=='-'?4:2)*dot;
        }
        const auto progress=key.sending_check();
        if(!checked_readout&&progress.next>=8) {
            check(key.text().starts_with("CQ TEST"),"Practice timing split the first correctly keyed words");
            checked_readout=true;
        }
        if(!progress.active)break;
    }
    const auto score=key.sending_check();
    check(checked_readout&&score.passed&&!score.errors&&score.target_wpm==speed&&std::abs(score.wpm-speed)<.01,
          "Following the generated Morse preview did not pass the sending check");
}
void practice_proficiency() {
    using F=ui::Field;using C=ui::Command;using P=ui::Page;
    Application app({.simulation=true});
    app.select(F::fast_mode,"legacy");
    app.toggle(F::developer_mode,true);
    app.select_page(P::legacy_practice);
    const auto& controls=ui::console_screen();
    const auto prompt=std::ranges::find(controls,F::legacy_practice_prompt,&ui::Control::field);
    const auto status=std::ranges::find(controls,F::legacy_sending_status,&ui::Control::field);
    const auto fill=std::ranges::find(controls,C::legacy_fill_practice,&ui::Control::command);
    const auto check_button=std::ranges::find(controls,C::legacy_sending_check,&ui::Control::command);
    check(prompt!=controls.end()&&status!=controls.end()&&fill!=controls.end()&&check_button!=controls.end(),
          "Sending check controls missing");
    check(prompt->read_only&&!app.control(*prompt).visible&&app.control(*status).visible&&
          !app.enabled(C::legacy_fill_practice)&&!app.enabled(C::legacy_sending_check),
          "Sending check should require a fixed speed and a passage");
    app.edit(F::legacy_practice_example,"CQ TEST");
    app.select(F::legacy_practice_wpm,"15");
    check(!app.enabled(C::legacy_fill_practice)&&!app.enabled(C::legacy_sending_check),
          "A speed below the benchmark admitted a check");
    for(const unsigned speed:{20u,40u,60u}) {
        app.select(F::legacy_practice_wpm,std::to_string(speed));
        app.edit(F::legacy_practice_example,"CQ TEST");
        check(app.enabled(C::legacy_fill_practice)&&!app.enabled(C::legacy_sending_check),
              "Short passage admitted a five-minute check");
        app.activate(C::legacy_fill_practice);
        const auto passage=app.field(F::legacy_practice_example).text;
        const auto normalized=legacy::MorsePractice::passage_at(passage,speed).text;
        for(char symbol:std::string_view("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,?/"))
            check(normalized.find(symbol)!=std::string::npos,"Generated exercise omitted a practice symbol");
        check(passage.starts_with("CQ TEST")&&passage.size()>7&&
              legacy::MorsePractice::passage_at(passage,speed).samples>=300*8000ULL&&
              app.field(F::legacy_practice_preview).text.starts_with("-.-. --.- / - . ... -"),
              "Fill did not preserve the draft and provide five minutes of correctly timed text");
        check(app.enabled(C::legacy_sending_check),"Sufficient passage did not enable the sending check");
        if(speed==20||speed==40)
            key_practice_preview(speed,passage,app.field(F::legacy_practice_preview).text);
        app.activate(C::legacy_fill_practice);
        check(app.field(F::legacy_practice_example).text==passage,"Fill changed an already sufficient passage");
        app.activate(C::legacy_sending_check);
        check(app.control(*prompt).visible&&!app.control(*fill).enabled&&
              !app.enabled(C::legacy_practice_transmit)&&app.control(*check_button).label.find("End")!=std::string::npos,
              "Active check did not expose a prompt or prevent automatic playback");
        app.activate(C::legacy_practice_dot);
        app.activate(C::legacy_sending_check);
        check(!app.control(*prompt).visible&&app.field(F::legacy_sending_status).text.find("PASS")==std::string::npos,
              "An incomplete check appeared to pass");
        check(app.field(F::legacy_practice_example).text==passage,"Ending a check lost the draft");
        app.activate(C::legacy_sending_check);
        app.select(F::legacy_practice_wpm,"auto");
        check(!app.control(*prompt).visible&&!app.enabled(C::legacy_sending_check)&&
              !app.enabled(C::legacy_fill_practice),"Changing speed left an active check");
    }
    app.select(F::legacy_practice_wpm,"20");
    app.edit(F::legacy_practice_example,"Bad # text");
    check(!app.enabled(C::legacy_fill_practice)&&!app.enabled(C::legacy_sending_check),
          "Invalid Morse text was admitted to a check");
    app.edit(F::legacy_practice_example,"CQ");
    app.activate(C::legacy_fill_practice);
    app.activate(C::legacy_sending_check);
    app.activate(C::legacy_practice_clear);
    check(!app.control(*prompt).visible&&app.field(F::legacy_sending_status).text.find("PASS")==std::string::npos,
          "Clear left a stale sending result");
    app.close();
}
void radio_and_keying() {
    using F=ui::Field;using C=ui::Command;using P=ui::Page;
    Application app({.simulation=true});
    app.select(F::fast_mode,"legacy");
    app.edit(F::legacy_text,"CQ TEST");
    const auto slow=app.field(F::legacy_duration).text;
    app.select(F::legacy_profile,"bpsk125");
    check(slow.starts_with("Est. TX")&&slow!=app.field(F::legacy_duration).text&&
          app.field(F::legacy_duration).text.ends_with("s"),"Draft airtime did not follow modulation");
    app.edit(F::legacy_carrier,"1000");
    const auto& console_dial=control(F::transceiver_rf_shift);
    check(console_dial.persistent&&app.control(console_dial).visible&&!console_dial.read_only&&app.control(console_dial).enabled,
          "Console is missing its editable RF Shift");
    app.edit(console_dial,"14070001");
    check(app.field(F::legacy_shift_oscillator).selected=="custom"&&
          app.field(F::legacy_rf_detail).text.find("14.071001 MHz")!=std::string::npos,
          "Console shift did not set a custom dial and update the RF display");
    app.select_page(P::legacy_radio);
    const auto& declarations=ui::console_screen();
    const auto& scan=control(F::legacy_scan_list);
    check(scan.kind==ui::Kind::list&&scan.page==P::legacy_radio&&scan.list_row_height>=40&&
          app.control(scan).visible&&app.control(control(F::legacy_scan_status)).visible,
          "Frequencies must show a two-line scan list and receiver status");
    for(auto command:{C::legacy_scan_add,C::legacy_scan_group,C::legacy_scan_remove,
                      C::legacy_scan_clear,C::legacy_scan_start}) {
        const auto it=std::ranges::find(declarations,command,&ui::Control::command);
        check(it!=declarations.end()&&it->page==P::legacy_radio&&it->kind==ui::Kind::action&&
              app.control(*it).visible,"Missing Legacy scan list action");
    }
    check(std::ranges::count(declarations,F::transceiver_rf_shift,&ui::Control::field)==1&&
          std::ranges::none_of(declarations,[](const auto& c){return c.field==F::legacy_dial;})&&
          app.control(console_dial).enabled&&app.control(console_dial).visible&&
          app.control(console_dial).state.text=="14070001"&&app.field(F::legacy_dial).text=="14070001",
          "Radio tab did not share the Console RF Shift");
    const auto& shifts=app.field(F::legacy_shift_oscillator).options;
    const auto shift=[&](std::string_view id)->const ui::Option& {
        const auto found=std::ranges::find(shifts,id,&ui::Option::id);
        if(found==shifts.end())throw std::runtime_error("Missing Legacy shift oscillator preset");
        return *found;
    };
    check(shift("30000000").label=="30 MHz · HF"&&
          shift("144000000").label=="144 MHz · VHF"&&
          shift("67500").label=="0.0675 MHz · BPC"&&
          shift("14071500").label.find("Olivia")!=std::string::npos&&
          shift("5000000").label.find("WWV")!=std::string::npos&&
          shift("5000000").label.find("HLA")!=std::string::npos&&
          shift("custom").enabled&&shift("0").enabled,
          "Shift oscillator names or shared frequency labels are missing");
    check(std::ranges::count(shifts,std::string("5000000"),&ui::Option::id)==1,
          "Shared shift oscillator frequency has duplicate IDs");
    app.select(F::legacy_shift_oscillator,"30000000");
    check(app.control(console_dial).state.text=="30000000"&&app.field(F::legacy_dial).text=="30000000"&&
          app.field(F::legacy_rf_detail).text.find("30.001000 MHz")!=std::string::npos,
          "USB did not add the carrier to the shift oscillator");
    app.select(F::transceiver_mode,"LSB");
    check(app.field(F::legacy_sideband).selected=="LSB"&&app.field(F::legacy_rf_detail).text.find("29.999000 MHz")!=std::string::npos,
          "LSB did not subtract the carrier from the shift oscillator");
    app.edit(console_dial,"14074001");
    check(app.field(F::legacy_shift_oscillator).selected=="custom"&&
          app.field(F::legacy_rf_detail).text.find("14.073001 MHz")!=std::string::npos,"Custom shift was ignored");
    app.select_page(P::console);
    check(app.control(console_dial).state.text=="14074001","Frequencies edit did not reach the Console");
    app.edit(console_dial,"30000000");
    check(app.field(F::legacy_shift_oscillator).selected=="30000000","Known Console dial did not select its preset");
    app.select_page(P::legacy_radio);
    app.select(F::legacy_frequency_group,"Time");
    const auto& rows=app.field(F::legacy_frequencies).records;
    check(rows.size()>=15,"Time preset group incomplete");
    const auto time_count=rows.size();
    const auto id=rows.front().id;
    app.select(F::legacy_frequencies,id);
    check(app.field(F::legacy_frequencies).selected==id&&app.field(F::legacy_sideband).selected=="AM"&&
          app.control(control(F::transceiver_mode)).state.selected=="AM"&&
          app.field(F::legacy_profile).selected=="bpsk125"&&app.field(F::legacy_carrier).text=="1000",
          "Time reference changed the chat mode or failed to load radio settings");
    app.edit(console_dial,"24999000");
    check(app.field(F::legacy_rf_detail).text.find("Radio time decoding is off")!=std::string::npos,
          "Manual tuning unexpectedly enabled radio time decoding");
    app.select(F::legacy_frequency_group,"Olivia");
    const auto olivia=app.field(F::legacy_frequencies).records.front().id;
    app.select(F::legacy_frequencies,olivia);
    check(app.field(F::legacy_profile).selected=="olivia8-250"&&app.field(F::legacy_carrier).text=="1500"&&
          app.field(F::legacy_sideband).selected=="USB","Calling preset did not apply modem settings");
    app.select_page(P::legacy_map);
    check(app.field(F::legacy_time_scan_scope).selected=="regional"&&
          app.field(F::legacy_time_precision).selected=="quick"&&
          control(F::legacy_frequency_choices).list_row_height>=33&&
          control(F::legacy_time_choices).list_row_height>=33,
          "World map lacks automatic reference controls");
    const auto map_tab=[&](C command) -> const ui::Control& {
        for(const auto& item:ui::console_screen())
            if(item.page==P::legacy_map&&item.command==command)return item;
        throw std::runtime_error("Missing World map subtab");
    };
    const auto visible=[&](F field){return app.control(control(field)).visible;};
    const auto command_visible=[&](C command){return app.control(map_tab(command)).visible;};
    const auto bitmap_visible=[&] {
        const auto item=std::ranges::find(ui::console_screen(),ui::Bitmap::legacy_map,&ui::Control::bitmap);
        return item!=ui::console_screen().end()&&app.control(*item).visible;
    };
    check(app.control(map_tab(C::legacy_map_reports)).label=="[Reports]"&&visible(F::legacy_map_list)&&
          visible(F::legacy_map_detail)&&!visible(F::legacy_time_review)&&
          !visible(F::legacy_frequency_review)&&visible(F::legacy_map_ft)&&
          command_visible(C::legacy_map_clear)&&visible(F::legacy_time_preset)&&
          visible(F::legacy_time_scan_status)&&command_visible(C::legacy_time_scan)&&
          command_visible(C::legacy_map_time)&&command_visible(C::legacy_map_frequency),
          "Reports should open by default while map filters and scan controls stay available");
    check(command_visible(C::legacy_map_gnss)&&!command_visible(C::legacy_gnss_park)&&!visible(F::legacy_gnss_write)&&
          !app.field(F::legacy_gnss_write).checked,"GNSS output must start disabled");
    app.activate(C::legacy_map_gnss);
    check(app.control(map_tab(C::legacy_map_gnss)).label=="[GNSS]"&&
          visible(F::legacy_gnss_status)&&control(F::legacy_gnss_status).read_only&&
          app.field(F::legacy_gnss_status).text.find("No receiver position")!=std::string::npos&&
          !visible(F::legacy_map_list)&&!visible(F::legacy_correction_text)&&
          visible(F::legacy_gnss_write)&&command_visible(C::legacy_gnss_apply)&&command_visible(C::legacy_gnss_park)&&
          !app.enabled(C::legacy_gnss_apply)&&command_visible(C::legacy_ft_cal_scan)&&bitmap_visible(),
          "GNSS panel did not distinguish an empty estimate from the configured station");
    app.toggle(F::legacy_gnss_write,true);
    check(app.field(F::legacy_gnss_write).checked&&
          app.field(F::legacy_gnss_status).text.find("Waiting")!=std::string::npos,
          "File opt-in did not wait for admitted live data");
    app.toggle(F::legacy_gnss_write,false);
    const auto time_rows_before=app.field(F::legacy_time_choices).records.size();
    const auto frequency_rows_before=app.field(F::legacy_frequency_choices).records.size();
    app.activate(C::legacy_map_time);
    check(app.control(map_tab(C::legacy_map_time)).label=="[Time]"&&visible(F::legacy_time_review)&&
          visible(F::legacy_time_choices)&&command_visible(C::legacy_copy_time)&&
          command_visible(C::legacy_hold_time)&&command_visible(C::legacy_sync_clock)&&
          !visible(F::legacy_frequency_review)&&!command_visible(C::legacy_copy_frequency)&&
          !visible(F::legacy_map_list)&&bitmap_visible()&&visible(F::legacy_map_ft)&&
          command_visible(C::legacy_time_scan)&&app.field(F::legacy_time_choices).records.size()==time_rows_before,
          "Time subtab must show time controls without disrupting shared map or scan state");
    app.activate(C::legacy_map_frequency);
    check(app.control(map_tab(C::legacy_map_frequency)).label=="[Frequency]"&&visible(F::legacy_frequency_review)&&
          visible(F::legacy_frequency_choices)&&command_visible(C::legacy_copy_frequency)&&
          command_visible(C::legacy_apply_calibration)&&command_visible(C::legacy_reset_calibration)&&
          !visible(F::legacy_time_review)&&!command_visible(C::legacy_copy_time)&&
          bitmap_visible()&&command_visible(C::legacy_time_scan)&&
          app.field(F::legacy_frequency_choices).records.size()==frequency_rows_before,
          "Frequency subtab must show frequency controls without disrupting scan state");
    app.activate(C::legacy_map_reports);
    check(visible(F::legacy_map_list)&&visible(F::legacy_map_detail)&&
          app.field(F::legacy_time_choices).records.size()==time_rows_before&&
          app.field(F::legacy_frequency_choices).records.size()==frequency_rows_before,
          "Switching World map subtabs lost hidden correction observations");
    for(auto field:{F::legacy_time_snapshot,F::legacy_frequency_snapshot}) {
        const auto& c=control(field);
        check(c.kind==ui::Kind::text&&c.read_only&&c.multiline&&c.scrollable&&c.copy_selection&&
              !app.control(c).visible,"Correction diagnostics must start hidden and support read-only copying");
    }
    app.activate(C::legacy_map_time);
    app.toggle(F::legacy_correction_text,true);
    check(visible(F::legacy_time_snapshot)&&!visible(F::legacy_frequency_snapshot)&&
          !visible(F::legacy_time_choices)&&
          !app.control(control(F::legacy_frequency_choices)).visible,
          "Select text should show a frozen list only in the active subtab");
    app.activate(C::legacy_map_frequency);
    check(!visible(F::legacy_time_snapshot)&&visible(F::legacy_frequency_snapshot)&&
          !visible(F::legacy_frequency_choices)&&!visible(F::legacy_time_choices),
          "Frozen frequency snapshot was not isolated to its subtab");
    app.activate(C::legacy_clear_received);
    check(!app.field(F::legacy_correction_text).checked&&app.field(F::legacy_time_snapshot).text.empty()&&
          app.field(F::legacy_frequency_snapshot).text.empty(),"Clear retained correction diagnostics");
    app.activate(C::legacy_map_frequency);
    app.toggle(F::legacy_correction_text,true);
    app.select_page(P::console);
    app.select_page(P::legacy_map);
    check(!app.field(F::legacy_correction_text).checked&&
          app.control(map_tab(C::legacy_map_frequency)).label=="[Frequency]"&&
          !visible(F::legacy_time_choices)&&visible(F::legacy_frequency_choices)&&
          !visible(F::legacy_map_list),
          "Reopening World map lost the selected subtab or retained a stale snapshot");
    app.select(F::legacy_time_precision,"quick-time");
    check(app.field(F::legacy_time_precision).selected=="quick-time","Quick + time selection ignored");
    app.select(F::legacy_time_precision,"fine");
    check(app.field(F::legacy_time_precision).selected=="fine","Time precision selection ignored");
    const auto& time_picker=app.field(F::legacy_time_preset);
    check(control(F::legacy_time_preset).kind==ui::Kind::choice&&time_picker.selected=="auto",
          "World map needs a current-dial time reference selector");
    check(time_picker.options.size()==time_count+1,"Frequencies and World map have different time references");
    const auto catalog=legacy::frequencies();
    for(std::size_t index=0;index<catalog.size();++index) {
        const auto& entry=catalog[index];
        if(entry.group!="Time")continue;
        const auto key=std::to_string(index+1);
        app.select(F::legacy_time_preset,key);
        check(app.field(F::legacy_time_preset).selected==key&&
              app.field(F::legacy_dial).text==std::to_string(entry.dial_hz)&&
              app.field(F::legacy_sideband).selected==entry.radio_mode&&
              app.field(F::legacy_profile).selected=="olivia8-250",
              "World map did not apply the matching Time row to the receiver");
    }
    const auto lf_time=std::ranges::find_if(time_picker.options,[](const auto& option) {
        return option.label.find("WWVB / MSF / JJY 60 kHz")!=std::string::npos;
    });
    check(lf_time!=time_picker.options.end(),"World map is missing the shared 60 kHz reference");
    const auto lf_id=lf_time->id;
    app.select(F::legacy_time_preset,lf_id);
    check(app.field(F::legacy_time_preset).selected==lf_id&&app.field(F::legacy_dial).text=="59000"&&
          app.field(F::legacy_sideband).selected=="USB"&&
          app.control(console_dial).state.text=="59000"&&
          app.control(control(F::transceiver_mode)).state.selected=="USB"&&
          app.field(F::legacy_profile).selected=="olivia8-250",
          "World map time reference failed to tune the receive path or changed the chat mode");
    app.edit(console_dial,"59001");
    check(app.field(F::legacy_time_preset).selected=="auto","Manual tuning left a stale time reference selected");
    check(control(F::legacy_time_review).read_only&&!app.enabled(C::legacy_hold_time)&&
          !app.enabled(C::legacy_sync_clock),"Clock controls admitted a missing fix");
    check(!app.page_visible(P::legacy_practice),"Practice visible outside Developer mode");
    app.select_page(P::legacy_practice);
    check(app.page()==P::legacy_map,"Hidden practice page was accessible");
    app.toggle(F::developer_mode,true);
    app.select_page(P::legacy_practice);
    check(app.page()==P::legacy_practice&&!app.enabled(C::legacy_transmit)&&
          !app.field(F::legacy_practice_audio).checked,"Practice opened a transmit or sidetone path");
    const auto& speeds=app.field(F::legacy_practice_wpm);
    check(speeds.selected=="auto"&&!speeds.options.empty()&&speeds.options.front().id=="auto"&&
          app.field(F::legacy_practice_status).text.find("Auto")!=std::string::npos,
          "Practice did not default to automatic timing");
    app.select(F::legacy_practice_wpm,"30");
    check(app.field(F::legacy_practice_status).text.find("40 ms")!=std::string::npos,
          "Fixed practice speed did not show its dot length");
    app.select(F::legacy_practice_wpm,"auto");
    const auto& controls=ui::console_screen();
    const auto plot=std::ranges::find(controls,ui::Bitmap::legacy_practice_waterfall,&ui::Control::bitmap);
    check(plot!=controls.end()&&app.control(*plot).visible&&plot->wheel_up==C::legacy_practice_wheel_newer&&
          plot->wheel_down==C::legacy_practice_wheel_older&&control(F::legacy_practice_decoded).read_only&&
          app.control(control(F::legacy_practice_scroll)).visible,
          "Practice lacks an independent waterfall, history or decoder readout");
    const auto key=std::ranges::find(controls,C::legacy_practice_key,&ui::Control::command);
    check(key!=controls.end()&&key->release==C::legacy_practice_release,"Straight key lacks a release gesture");
    app.press(*key,true);app.press(*key,true);
    check(app.field(F::legacy_practice_status).text.starts_with("Key down"),"Practice key did not engage");
    app.press(*key,false);app.activate(C::legacy_practice_clear);
    app.activate(C::legacy_practice_dot);app.activate(C::legacy_practice_dash);
    check(app.field(F::legacy_practice_marks).text==".-","Dot/dash input lost");
    app.press(*key,true);app.toggle(F::developer_mode,false);
    check(app.page()==P::console&&!app.page_visible(P::legacy_practice),"Practice remained visible after Developer mode was disabled");
    check(app.field(F::legacy_practice_status).text.starts_with("Key up")&&app.field(F::legacy_text).text=="CQ TEST"&&
          app.enabled(C::legacy_transmit),"Leaving practice left the key engaged or modified chat");
    check(!app.page_visible(P::legacy_suites),"Sim / Live leaked outside Developer mode");
    app.select_page(P::legacy_suites);
    check(app.page()==P::console,"Hidden test suite page was accessible");
    app.toggle(F::developer_mode,true);
    check(app.page_visible(P::legacy_suites),"Developer mode did not reveal Legacy Sim / Live");
    const auto& tabs=ui::pages();
    const auto sim_tab=std::ranges::find(tabs,P::legacy_suites,&ui::PageDefinition::id);
    check(sim_tab!=tabs.end()&&std::string_view(sim_tab->title)=="Sim / Live",
          "Legacy simulation tab has the wrong title");
    app.select_page(P::legacy_suites);
    const auto suite_control=[](F field)->const ui::Control& {
        for(const auto& c:ui::console_screen())if(c.page==P::legacy_suites&&c.field==field)return c;
        throw std::runtime_error("Missing Morse suite control");
    };
    check(app.page()==P::legacy_suites&&control(F::legacy_suite_status).read_only&&
          app.control(control(F::legacy_suite_status)).visible&&
          app.control(suite_control(F::legacy_practice_pitch)).visible&&
          app.control(suite_control(F::legacy_suite_mode)).visible&&
          app.control(suite_control(F::legacy_suite_preset)).visible&&
          !app.control(suite_control(F::legacy_practice_device)).visible&&
          app.control(control(F::transceiver_device)).visible&&
          app.control(suite_control(F::legacy_suite_spread)).visible&&
          app.control(suite_control(F::legacy_suite_received)).visible&&
          suite_control(F::legacy_suite_received).read_only,
          "Morse simulation controls or received text are missing");
    app.select(F::legacy_suite_mode,"live");
    check(app.control(suite_control(F::legacy_practice_device)).visible&&
          app.control(control(F::transceiver_device)).visible&&
          app.control(control(F::transceiver_device)).state.selected==app.field(F::legacy_device).selected&&
          app.control(suite_control(F::legacy_squelch)).visible&&
          !app.control(suite_control(F::legacy_suite_spread)).visible&&
          !app.control(suite_control(F::legacy_suite_preset)).visible&&
          !app.field(F::legacy_suite_power).enabled,"Live and simulation controls overlap");
    app.select(F::legacy_suite_mode,"simulation");
    const auto& log=suite_control(F::legacy_suite_log);
    const auto& repeat=suite_control(F::legacy_suite_test_to_fail);
    const auto save=std::ranges::find(controls,C::legacy_suite_save,&ui::Control::command);
    check(log.kind==ui::Kind::text&&log.read_only&&log.multiline&&log.scrollable&&
          log.appends_text&&log.byte_limit==ui::legacy_suite_log_byte_limit&&app.control(log).visible,
          "Morse suite log is not a bounded, selectable readout");
    check(repeat.kind==ui::Kind::toggle&&app.control(repeat).visible&&
          !app.field(F::legacy_suite_test_to_fail).checked,
          "Morse suite Test to Fail is missing or enabled by default");
    app.toggle(F::legacy_suite_test_to_fail,true);
    check(app.field(F::legacy_suite_test_to_fail).checked,"Morse suite Test to Fail did not toggle");
    app.toggle(F::legacy_suite_test_to_fail,false);
    check(!app.field(F::legacy_suite_test_to_fail).checked,"Morse suite Test to Fail did not reset");
    check(save!=controls.end()&&save->page==P::legacy_suites&&app.control(*save).visible&&
          !app.enabled(C::legacy_suite_save),"An empty Morse suite log can be saved");
    constexpr std::array commands{C::legacy_suite_5,C::legacy_suite_8,C::legacy_suite_10,
        C::legacy_suite_12,C::legacy_suite_15,C::legacy_suite_18,C::legacy_suite_20,C::legacy_suite_22,
        C::legacy_suite_25,C::legacy_suite_30,C::legacy_suite_35,C::legacy_suite_40,
        C::legacy_suite_45,C::legacy_suite_50,C::legacy_suite_60};
    const auto& rates=app.field(F::legacy_practice_wpm).options;
    check(rates.size()==commands.size()+1&&rates.front().id=="auto","Practice speed list changed");
    for(std::size_t i=0;i<commands.size();++i) {
        const auto action=std::ranges::find(controls,commands[i],&ui::Control::command);
        check(action!=controls.end()&&action->page==P::legacy_suites&&
              app.control(*action).visible&&app.enabled(commands[i])&&
              std::string_view(action->label).find(rates[i+1].id)!=std::string_view::npos,
              "A Morse suite rate is missing, hidden or mislabeled");
        for(const auto size:{ui::Rect{0,0,ui::legacy_min_width,ui::legacy_min_height},
                             ui::Rect{0,0,ui::legacy_default_width,ui::legacy_default_height},
                             ui::Rect{0,0,1920,1080}}) {
            const auto r=app.control_layout(*action,size.w,size.h).frame;
            check(r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=size.w&&r.y+r.h<=size.h,
                  "A Morse suite rate button lies outside the window");
        }
    }
    check(app.enabled(C::legacy_suite_all)&&!app.enabled(C::legacy_suite_stop),
          "Morse suite start or stop enabled in the wrong state");
    app.toggle(F::developer_mode,false);
    check(app.page()==P::console&&!app.page_visible(P::legacy_suites)&&
          !app.enabled(C::legacy_suite_all),"Disabling Developer mode left the suite available");
}
void progress_and_bounded_text() {
    legacy_ui::TextPresentation presentation;ui::FieldState transcript,draft;legacy::Snapshot snapshot;
    draft.text="abc next";presentation.submitted("abc",7);snapshot.transmission=7;
    snapshot.events={{1,false,"RX "},{2,true,"a"}};snapshot.sent_bytes=1;
    check(presentation.update(snapshot,transcript,draft)&&transcript.text=="RX a"&&draft.text=="bc next","Character progress waited for the full transmission");
    const auto revision=transcript.text_cursor_end_revision;
    check(!presentation.update(snapshot,transcript,draft)&&transcript.text_cursor_end_revision==revision,"Polling duplicated transcript text");
    presentation.edited("bc next typed");draft.text="bc next typed";
    snapshot.events.push_back({3,true,"bc"});snapshot.sent_bytes=3;
    presentation.update(snapshot,transcript,draft);
    check(transcript.text=="RX abc"&&draft.text==" next typed","TX progress erased newly typed text or failed to clear sent text");
    snapshot.events={{4,false," reply"}};presentation.update(snapshot,transcript,draft);
    check(transcript.text=="RX abc reply","Bounded session history broke ordered RX/TX transcript");
    presentation.submitted("\xc3\xa9",8);snapshot.transmission=8;draft.text="\xc3\xa9";
    snapshot.sent_bytes=1;snapshot.events={{5,true,std::string("\xc3",1)}};presentation.update(snapshot,transcript,draft);
    check(draft.text=="\xc3\xa9"&&transcript.text=="RX abc reply","Partial UTF-8 byte exposed an invalid native editor value");
    snapshot.sent_bytes=2;snapshot.events={{6,true,std::string("\xa9",1)}};presentation.update(snapshot,transcript,draft);
    check(draft.text.empty()&&transcript.text.ends_with("\xc3\xa9"),"Completed UTF-8 character did not update both text boxes");
    snapshot.events={{7,false,std::string(70000,'x')}};presentation.update(snapshot,transcript,draft);
    check(transcript.text.size()==legacy_ui::TextPresentation::transcript_limit,"Transcript retention is unbounded");
    presentation.submitted("abc",9);snapshot.transmission=9;draft.text="replacement";presentation.edited(draft.text);snapshot.sent_bytes=3;
    presentation.update(snapshot,transcript,draft);check(draft.text=="replacement","TX completion erased a replacement draft");
    snapshot.events={{8,false,std::string("\xe2",1)}};presentation.update(snapshot,transcript,draft);
    check(transcript.text.ends_with('_'),"A received non-ASCII byte was withheld for UTF-8 decoding");
    snapshot.events={{9,true,"CQ"}};presentation.update(snapshot,transcript,draft);
    check(transcript.text.ends_with("_CQ"),"Received bytes entered TX UTF-8 processing");
}
void clear_during_utf8_transmission() {
    legacy_ui::TextPresentation presentation;ui::FieldState transcript,draft;legacy::Snapshot snapshot;
    presentation.submitted("A\xe2\x82\xac" "B",7);draft.text="A\xe2\x82\xac" "B";
    snapshot.transmission=7;snapshot.sent_bytes=2;
    snapshot.events={{1,true,"A\xe2"}};presentation.update(snapshot,transcript,draft);
    check(transcript.text=="A"&&draft.text=="\xe2\x82\xac" "B","Incomplete TX fixture failed");
    presentation.clear_received(transcript);
    check(transcript.text.empty()&&transcript.spans.empty(),"Clear retained TX or its styling");
    snapshot.sent_bytes=3;snapshot.events={{2,true,"\x82"}};presentation.update(snapshot,transcript,draft);
    check(transcript.text.empty()&&draft.text=="\xe2\x82\xac" "B","Clear exposed a partial UTF-8 character");
    snapshot.sent_bytes=5;snapshot.events={{3,true,"\xac" "B"}};presentation.update(snapshot,transcript,draft);
    check(transcript.text=="B"&&draft.text.empty(),"TX did not resume after clearing a split UTF-8 character");
    presentation.set_shellcode_mode(true,transcript);presentation.set_shellcode_mode(false,transcript);
    presentation.update(snapshot,transcript,draft);
    check(transcript.text=="B","A cleared TX prefix reappeared");
}
void received_character_boundary() {
    legacy_ui::TextPresentation presentation;ui::FieldState transcript,draft;legacy::Snapshot snapshot;
    const std::string allowed="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789,.@ -_/=\n";
    std::string restricted,shellcode;
    for(unsigned byte=0;byte<256;++byte) {
        const auto character=static_cast<char>(byte);
        restricted+=allowed.find(character)!=std::string::npos?character:'_';
        shellcode+=(byte>=0x20&&byte<=0x7e)||byte=='\n'?character:'_';
        snapshot.events={{byte+1,false,std::string(1,character)}};
        check(presentation.update(snapshot,transcript,draft)&&transcript.text==restricted,
            "Legacy received byte escaped the restricted ASCII set or waited for another byte");
    }
    check(presentation.set_shellcode_mode(true,transcript)&&transcript.text==shellcode,
        "Legacy shellcode view did not restrict retained bytes to printable ASCII and LF");
    const std::string transmitted="local (;\\&) café\n";
    snapshot.events={{257,true,transmitted}};presentation.update(snapshot,transcript,draft);
    check(transcript.text==shellcode+transmitted,"RX restriction changed local transmitted echo");
    check(presentation.set_shellcode_mode(false,transcript)&&transcript.text==restricted+transmitted,
        "Disabling Legacy shellcode failed to withdraw received punctuation or changed TX echo");
    presentation.set_shellcode_mode(true,transcript);
    snapshot.events={{258,false,std::string(";\n\xc3\xa9",4)}};presentation.update(snapshot,transcript,draft);
    check(transcript.text==shellcode+transmitted+";\n__","Shellcode lost LF or admitted a forbidden control or Unicode byte");
    presentation.set_shellcode_mode(false,transcript);
    check(transcript.text==restricted+transmitted+"_\n__","Disabling the exception lost LF or retained received punctuation");
    // Both retained views obey the same bound, including a UTF-8 TX boundary.
    snapshot.events={{259,true,std::string("\xc3\xa9")+std::string(legacy_ui::TextPresentation::transcript_limit-1,'x')}};
    presentation.update(snapshot,transcript,draft);
    check(transcript.text==std::string(legacy_ui::TextPresentation::transcript_limit-1,'x'),
        "Legacy retention split a trusted TX UTF-8 character");
    presentation.set_shellcode_mode(true,transcript);
    check(transcript.text==std::string(legacy_ui::TextPresentation::transcript_limit-1,'x'),
        "Shellcode toggle resurrected expired received text");
}
void legacy_templates() {
    using F=ui::Field;using P=ui::Page;using C=ui::Command;
    Application app({.simulation=true});
    const auto& screen=ui::console_screen();
    const auto template_field=[&](F field)->const ui::Control& {
        const auto it=std::ranges::find_if(screen,[&](const auto& c){return c.page==P::legacy_templates&&c.field==field;});
        if(it==screen.end())throw std::runtime_error("Missing Legacy template field");
        return *it;
    };
    app.select(F::fast_mode,"legacy");
    app.toggle(F::developer_mode,false);
    check(app.page_visible(P::legacy_templates),"Templates must be available without Developer mode");
    app.select_page(P::legacy_templates);
    const auto& cq=template_field(F::legacy_template_cq);
    const auto& reply=template_field(F::legacy_template_73);
    const auto& draft=template_field(F::legacy_text);
    check(app.field(F::legacy_template_context).text.starts_with("Console")&&
          !app.enabled(C::legacy_use_cq)&&!app.enabled(C::legacy_use_73)&&
          app.submit_gesture(draft,true,false)&&!app.submit_gesture(draft,false,false),
          "Templates must preserve Console and wait for the operator's own callsign");
    for(const auto size:{ui::Rect{0,0,ui::legacy_min_width,ui::legacy_min_height},
                         ui::Rect{0,0,ui::legacy_default_width,ui::legacy_default_height},
                         ui::Rect{0,0,1920,1080}}) {
        const auto frame=[&](const ui::Control& c){return app.control_layout(c,size.w,size.h).frame;};
        const auto first=frame(cq),second=frame(reply),editor=frame(draft);
        check(first.w>=300&&first.y+first.h<=second.y&&second.y+second.h<editor.y&&
              editor.y+editor.h<=size.h&&editor.x+editor.w<=size.w,
              "Both template rows and editable draft must fit without scrolling");
    }
    check(cq.read_only&&reply.read_only&&app.control(cq).visible&&app.control(reply).visible&&
          !template_field(F::legacy_template_grid).read_only&&!template_field(F::legacy_template_other).read_only,
          "Template previews must be visible and read-only, with editable inputs");
    app.edit(template_field(F::legacy_callsign),"ab3pi");
    app.edit(template_field(F::legacy_template_grid),"em10");
    app.edit(template_field(F::legacy_template_other),"k4yyl");
    app.edit(F::legacy_text,"original draft");
    check(app.field(cq.field).text=="CQ AB3PI EM10"&&app.field(reply.field).text=="K4YYL AB3PI 73"&&
          app.field(F::legacy_text).text=="original draft","Template previews must normalize inputs without changing the draft");
    app.edit(cq,"forged preview");
    check(app.field(cq.field).text=="CQ AB3PI EM10","Template preview accepted an edit");
    for(const auto profile:{"ft4","ft8"}) {
        app.select(F::legacy_profile,profile);
        const auto& slot=template_field(F::legacy_ft_slot);
        const auto& console_slot=control(F::legacy_ft_slot);
        check(console_slot.page==P::console&&app.control(slot).enabled&&app.control(slot).visible,
              "FT slot unavailable on Templates from Console");
        app.select(slot,"odd");
        app.navigate(P::console);
        check(app.control(console_slot).enabled&&app.field(F::legacy_ft_slot).selected=="odd",
              "Console lost the FT slot chosen on Templates");
        app.select(console_slot,"even");
        app.navigate(P::legacy_templates);
        check(app.field(F::legacy_ft_slot).selected=="even","Templates lost Console FT slot");
        for(const auto& [command,expected]:std::array<std::pair<C,const char*>,2>{{
                {C::legacy_use_cq,"CQ AB3PI EM10"},{C::legacy_use_73,"K4YYL AB3PI 73"}}}) {
            app.edit(F::legacy_text,"manually edited");
            check(app.enabled(command),"Valid template cannot be used");
            app.activate(command);
            check(app.page()==P::legacy_templates&&app.field(F::legacy_text).text==expected&&
                  app.field(F::legacy_profile).selected==profile&&app.command_label(C::legacy_transmit)=="Transmit",
                  "Use must only replace the draft, preserving the page and modulation without transmitting");
            check(app.field(F::legacy_duration).text.find("Z even")!=std::string::npos,
                  "Template did not keep the requested period in its FT preview");
        }
        app.dispatch(C::legacy_transmit);
        const auto reserved=app.field(F::legacy_duration).text;
        app.navigate(P::console);
        app.select(console_slot,"odd");
        check(reserved.starts_with("Reserved ")&&reserved.ends_with("Z even")&&
              !app.control(console_slot).enabled&&app.field(F::legacy_duration).text==reserved&&
              app.field(F::legacy_ft_slot).selected=="even","Changing views or parity moved the reserved FT period");
        app.dispatch(C::legacy_transmit);
        check(app.control(console_slot).enabled&&app.field(F::legacy_text).text=="K4YYL AB3PI 73",
              "Console cancel lost the sign-off or left FT controls locked");
        app.navigate(P::legacy_templates);
    }
    app.edit(F::legacy_text,"editable after use");
    check(app.field(F::legacy_text).text=="editable after use","Template draft is not freely editable");
    app.edit(F::legacy_template_grid,"ZZ99");
    check(!app.enabled(C::legacy_use_cq)&&app.enabled(C::legacy_use_73),"Invalid grid must disable only CQ");
    app.activate(C::legacy_use_cq);
    check(app.field(F::legacy_text).text=="editable after use","Invalid grid replaced the draft");
    app.edit(F::legacy_template_grid,"EM10");
    app.edit(F::legacy_template_other,"");
    check(!app.enabled(C::legacy_use_73)&&app.enabled(C::legacy_use_cq)&&
          app.field(reply.field).text.find("OTHER_CALLSIGN")!=std::string::npos,
          "Missing other callsign must show a placeholder and disable reply");
    app.activate(C::legacy_use_73);
    check(app.field(F::legacy_text).text=="editable after use","Incomplete reply replaced the draft");
    app.edit(F::legacy_template_other,"???");
    check(!app.enabled(C::legacy_use_73),"Invalid other callsign enabled reply");
    app.edit(F::legacy_template_other,"K1ABC/PORTABLE");
    check(!app.enabled(C::legacy_use_73),"Template allowed a 73 that cannot be packed into one FT packet");
    app.select(F::legacy_profile,"morse");
    check(!app.field(F::legacy_ft_slot).enabled&&app.field(F::legacy_ft_slot).selected=="any",
          "Leaving FT modulation retained an active slot");
    check(app.enabled(C::legacy_use_73),"FT packet constraints leaked into Morse");
    app.navigate(P::console);
    app.dispatch(C::legacy_use_cq);
    check(app.field(F::legacy_text).text=="editable after use"&&!app.enabled(C::legacy_use_cq),
          "A hidden template button replaced a Console draft");
    app.select(F::fast_mode,"fast");
    check(!app.page_visible(P::legacy_templates),"Templates leaked into Fast Modem");
    app.select(F::fast_mode,"matrix");
    check(!app.page_visible(P::legacy_templates),"Templates leaked into Matrix Modem");
    app.close();
}
void distress_confirmation() {
    using F=ui::Field;using C=ui::Command;
    // No application start or audio polling. Even an accepted draft stays queued.
    Application app({.simulation=true});app.select(F::fast_mode,"legacy");
    const auto& draft=control(F::legacy_text);
    constexpr auto send=C::legacy_confirm_distress;
    constexpr std::array conditions{F::legacy_distress_danger,F::legacy_distress_help,F::legacy_distress_truth};
    const auto open=[&](const std::string& text,bool shortcut) {
        app.edit(F::legacy_text,text);
        if(shortcut)check(app.submit(draft,true,false),"Legacy did not consume Ctrl+Enter");
        else app.activate(C::legacy_transmit);
        const auto view=app.overlay();
        const auto layers=app.overlay_layers();
        check(view&&layers.show_overlay&&layers.enable_overlay&&!layers.show_background&&!layers.enable_background,
              "Distress confirmation did not take over the window");
        check(app.field(F::legacy_distress_preview).text==text&&!app.enabled(send)&&
              app.command_label(C::legacy_transmit)=="Transmit","Distress draft was changed or queued before review");
        for(auto field:conditions)check(!app.field(field).checked,"Reused a previous distress confirmation");
        return view;
    };
    const auto first=open("RELAY S.O.S. 123",false);
    const auto find=[&](F field,C command=C::none) {
        const auto it=std::ranges::find_if(first->controls,[&](const auto& c){return c.field==field&&c.command==command;});
        check(it!=first->controls.end(),"Missing distress dialog control");
        return *it;
    };
    const auto transmit=find(F::count,send),edit=find(F::count,C::dismiss_overlay);
    const auto& title=app.field(F::legacy_distress_title);
    check(title.text.find("SOS")!=std::string::npos&&title.text_tone==ui::TextTone::alert&&
          find(F::legacy_distress_preview).read_only&&app.control(edit).label=="Edit message"&&
          app.control(transmit).label=="Transmit now","Missing warning, preview or decision labels");
    for(const auto size:{ui::Rect{0,0,ui::legacy_min_width,ui::legacy_min_height},
                         ui::Rect{0,0,ui::legacy_default_width,ui::legacy_default_height}}) {
        std::vector<ui::Rect> frames;
        for(const auto& c:first->controls) {
            const auto r=app.control_layout(c,size.w,size.h,first->controls).frame;
            check(app.control(c).visible&&r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=size.w&&r.y+r.h<=size.h,
                  "Hidden or clipped distress dialog control");
            for(const auto& f:frames)check(r.x+r.w<=f.x||f.x+f.w<=r.x||r.y+r.h<=f.y||f.y+f.h<=r.y,
                  "Overlapping distress dialog controls");
            frames.push_back(r);
        }
    }
    app.edit(draft,"covered");app.edit(find(F::legacy_distress_preview),"read-only");
    app.submit(draft,true,false);app.activate(C::legacy_transmit);
    check(app.overlay()==first&&app.field(F::legacy_text).text=="RELAY S.O.S. 123","Covered input changed the review");
    for(unsigned mask=0;mask<8;++mask) {
        for(unsigned i=0;i<conditions.size();++i)app.toggle(find(conditions[i]),bool(mask&(1u<<i)));
        check(app.control(transmit).enabled==(mask==7),"Distress transmission requires exactly all three confirmations");
        check((app.control(transmit).contextual_help.find("all three")!=std::string::npos)==(mask!=7),
              "Distress tooltip does not match the remaining confirmations");
        if(mask!=7) {app.activate(transmit);app.activate(send);}
        check(app.overlay()==first,"Incomplete confirmation started transmission");
    }
    app.toggle(find(conditions.front()),false);
    check(!app.enabled(send),"Unchecking an attestation left transmission enabled");
    app.activate(edit);
    check(!app.overlay()&&app.field(F::legacy_text).text=="RELAY S.O.S. 123","Edit message lost the original draft");
    const auto again=open("mayday",true);
    app.toggle(find(conditions.front()),true);app.activate(edit);
    check(again!=first&&app.overlay()==again&&!app.field(conditions.front()).checked&&
          title.text.find("MAYDAY")!=std::string::npos,"Stale callbacks affected the new review");
    check(app.overlay_key({ui::Key::escape})&&!app.overlay()&&app.field(F::legacy_text).text=="mayday",
          "Escape did not restore the unmodified message");
    app.select(F::legacy_profile,"morse");
    open("EEE TTT EEE",false);
    check(title.text.find("Morse SOS")!=std::string::npos,"Morse mark sequence did not trigger review");
    for(auto f:conditions)app.toggle(f,true);
    app.edit(F::legacy_text,"new draft");app.activate(send);
    check(!app.overlay()&&!app.enabled(send)&&app.command_label(C::legacy_transmit)=="Transmit",
          "Reviewed draft authorized a different message");
    open("SOS",false);app.select(F::legacy_profile,"bpsk31");
    check(!app.overlay(),"Changing modulation kept the previous review");
    open("SOS",true);app.select(F::fast_mode,"fast");
    check(!app.overlay()&&!app.enabled(send),"Changing modems kept the distress review");
    app.select(F::fast_mode,"legacy");
    const auto final_view=open("SOS",false);
    for(auto f:conditions)app.toggle(f,true);
    app.activate(transmit);
    check(app.overlay()==final_view&&app.enabled(send),"Old Transmit now button authorized a new draft");
    app.dispatch(send,final_view->generation);app.dispatch(send,final_view->generation);
    check(!app.overlay()&&app.command_label(C::legacy_transmit)=="Cancel"&&!app.enabled(send),
          "A confirmed transmission was lost or could be repeated");
    app.activate(C::legacy_transmit);
    open("SOS",false);app.close();
    check(!app.overlay()&&!app.enabled(send),"Closing retained distress approval");
}
void send_shortcut_and_cancel() {
    using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});app.select(F::fast_mode,"legacy");
    const auto& draft=control(F::legacy_text);
    check(draft.submit==C::legacy_transmit,"Legacy draft lacks a send binding");
    check(!app.submit(draft,false,false)&&!app.submit(draft,false,true)&&!app.submit(draft,true,true),
        "Legacy consumed a plain or shifted newline as transmit");
    check(app.submit(draft,true,false)&&app.command_label(C::legacy_transmit)=="Transmit"&&!app.enabled(C::legacy_transmit),
        "Ctrl+Enter started an empty Legacy draft");
    const auto& transmit=control(C::legacy_transmit);
    check(app.control(transmit).contextual_help.find("Enter a message")!=std::string::npos,
        "Empty Legacy draft lacks a Transmit explanation");
    app.edit(F::legacy_text,"queued text");
    check(app.submit(draft,true,false)&&app.command_label(C::legacy_transmit)=="Cancel"&&app.enabled(C::legacy_transmit),
        "Ctrl+Enter did not queue a cancellable transmission");
    check(app.submit(draft,true,false)&&app.command_label(C::legacy_transmit)=="Cancel",
        "Repeated Ctrl+Enter cancelled the transmission");
    app.edit(F::legacy_text,"");
    check(app.enabled(C::legacy_transmit),"Clearing the draft disabled cancellation");
    check(app.control(transmit).contextual_help.find("Enter a message")==std::string::npos,
        "Cancel showed an empty draft warning");
    app.activate(C::legacy_transmit);
    check(app.command_label(C::legacy_transmit)=="Transmit"&&!app.enabled(C::legacy_transmit),"Button did not cancel queued transmission");
    app.edit(F::legacy_text,"retained draft");app.activate(C::legacy_transmit);app.activate(C::legacy_transmit);
    check(app.field(F::legacy_text).text=="retained draft"&&app.command_label(C::legacy_transmit)=="Transmit",
        "Cancelling queued transmission discarded the draft");
    app.select(F::fast_mode,"fast");app.submit(draft,true,false);app.select(F::fast_mode,"legacy");
    check(app.command_label(C::legacy_transmit)=="Transmit","Hidden Legacy shortcut queued audio");
    app.close();
}
void deferred_ownership() {
    unsigned requests=0;
    legacy_ui::Controller controller([&] {++requests;return false;});
    controller.poll();check(requests==0&&!controller.active(),"Hidden Legacy opened audio");
    controller.selected(true);controller.poll();
    for(auto command:{ui::Command::legacy_send_key,ui::Command::legacy_send_selected})
        check(!controller.enabled(command)&&!controller.transmit_disabled_reason(command).empty(),
              "Unavailable signing keys lack a Send explanation");
    check(controller.transmit_disabled_reason(ui::Command::legacy_clear_received).empty(),
          "A non-transmit command received a Transmit warning");
    check(requests==1&&!controller.active()&&controller.field(ui::Field::legacy_status).text.find("other modem")!=std::string::npos,
        "Legacy failed to defer auto RX while another modem retains audio");
    controller.edit(ui::Field::legacy_text,"unsent");controller.activate(ui::Command::legacy_transmit);controller.poll();
    check(requests==2&&controller.active()&&controller.field(ui::Field::legacy_text).text=="unsent","Waiting for ownership lost unsent text or started audio");
    controller.selected(false);controller.poll();
    check(!controller.active()&&requests==2&&controller.field(ui::Field::legacy_text).text=="unsent","Leaving Legacy retained queued audio work or discarded unsent text");
    controller.close();check(controller.ready_to_close(),"Idle Legacy did not close promptly");
}
void audio_settings() {
    using F=ui::Field;
    legacy_ui::Controller controller([] {return false;});
    check(control(F::transceiver_device).kind==ui::Kind::choice&&controller.field(F::legacy_device).selected=="default"&&
          controller.field(F::legacy_mono).selected=="left",
          "Legacy audio device is not a dropdown with the system default");
    controller.set_devices({{"first","First interface"},{"second","Second interface"}});
    controller.select(F::legacy_device,"second");
    check(controller.field(F::legacy_device).selected=="second","Legacy dropdown ignored selected device");
    controller.edit(F::legacy_device,"custom-interface");controller.set_devices({{"first","First interface"}});
    check(controller.field(F::legacy_device).selected=="custom-interface"&&controller.field(F::legacy_device).options.back().id=="custom-interface",
          "Legacy enumeration discarded selected custom device");
    controller.select(F::legacy_device,"unknown");
    check(controller.field(F::legacy_device).selected=="custom-interface","Legacy dropdown accepted an unknown device");
    check(controller.field(F::legacy_volume).selected=="100"&&controller.field(F::legacy_volume).options.size()==27,
          "Legacy volume default or choices changed");
    controller.select(F::legacy_volume,"0.01");
    check(controller.field(F::legacy_volume).selected=="0.01","Legacy volume selection ignored");
    controller.toggle(F::legacy_exclusive,true);
    check(controller.field(F::legacy_exclusive).checked==audio::exclusive_supported(),"Legacy exclusive override ignored its platform support");
    controller.selected(true);controller.edit(F::legacy_text,"pending TX");controller.transmit();
    for(const auto field:{F::legacy_device,F::legacy_volume,F::legacy_exclusive})
        check(!controller.field(field).enabled,"Legacy pending transmit did not lock audio settings");
    controller.select(F::legacy_volume,"100");controller.toggle(F::legacy_exclusive,false);
    check(controller.field(F::legacy_volume).selected=="0.01"&&controller.field(F::legacy_exclusive).checked==audio::exclusive_supported(),
          "Legacy pending transmit accepted stale audio settings callbacks");
    controller.close();
}
void waterfall() {
    legacy_ui::Waterfall plot;std::vector<float> samples(512);
    for(std::size_t i=0;i<samples.size();++i)samples[i]=static_cast<float>(.5*std::sin(2*3.141592653589793*1500*i/8000));
    const auto start=legacy_ui::Waterfall::Clock::time_point{};
    check(plot.update(samples,1,true,false,start)&&plot.history_size()==1,"Legacy audio did not update waterfall");
    const auto source=plot.source();
    const auto paint=[](const BitmapSource& source,BitmapRequest request) {
        BitmapImage result(request.width,request.height);source.paint(request,[&](unsigned x,unsigned y,PixelBlock b){result.blit(x,y,b);});return result;
    };
    const auto before=paint(source,full_bitmap_request(256,96));
    check(before.pixels()[96*3]>before.pixels()[30*3]+50,"Waterfall frequency axis does not place 1500 Hz at the expected bin");
    check(!plot.update(samples,1,true,false,start+std::chrono::seconds(1))&&plot.history_size()==1,"Status poll duplicated waterfall rows");
    for(std::uint64_t i=2;i<110;++i)plot.update(samples,i,true,true,start+std::chrono::milliseconds(i*100));
    check(plot.history_size()==109&&plot.title().find("TX")!=std::string::npos,"Waterfall history or direction is incorrect");
    for(std::size_t i=0;i<samples.size();++i)samples[i]=static_cast<float>(.5*std::sin(2*3.141592653589793*2500*i/8000));
    plot.update(samples,110,true,true,start+std::chrono::milliseconds(11000));
    const auto live=paint(plot.source(),full_bitmap_request(256,96));
    check(live.pixels()[160*3]>live.pixels()[(95*256+160)*3]+50,"Newest waterfall row is not at the top");
    for(std::uint64_t i=111;i<=legacy_ui::Waterfall::retained_rows+10;++i)
        plot.update(samples,i,true,true,start+std::chrono::milliseconds(i*100));
    check(plot.history_size()==legacy_ui::Waterfall::retained_rows&&plot.scroll(10)&&
          plot.pages_back()==10&&plot.can_scroll_back()&&plot.scroll(100)&&!plot.can_scroll_back()&&plot.live(),"Waterfall scrollback bound is incorrect");
    check(paint(source,full_bitmap_request(256,96)).pixels()==before.pixels(),"New PCM mutated a retained bitmap");
    for(const bool mono:{false,true}) {
        auto request=full_bitmap_request(177,91,mono,true);const auto full=paint(source,request);BitmapImage split(177,91);
        for(const auto damage:{PixelRect{0,0,70,91},PixelRect{70,0,107,91}}) {
            request.damage=damage;source.paint(request,[&](unsigned x,unsigned y,PixelBlock b){split.blit(x,y,b);});
        }
        check(full.pixels()==split.pixels(),"Waterfall damage painting differs from full rendering");
    }
}
void detached_history_warning() {
    using C=ui::Command;using F=ui::Field;
    // Feed the detached monitor directly without opening a physical device.
    legacy_ui::Controller controller([]{return false;});
    controller.selected(true);
    controller.activate(C::legacy_monitor);
    controller.selected(false);
    controller.bitmap(20,true);
    const auto observe=controller.observer();
    observe({},8000);
    const std::vector<float> samples(4096);
    observe(samples,8000);
    const auto wait=[&](const auto& ready) {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        do {
            controller.poll();
            if(ready())return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        } while(std::chrono::steady_clock::now()<deadline);
        return false;
    };
    check(wait([&]{return controller.field(F::legacy_history_scroll).scroll.maximum>=2;}),
          "Detached monitor did not publish audio history");
    controller.seek_history(2);
    observe(samples,1); // Unsupported input rate produces a real monitor warning.
    check(wait([&] {
        const auto caption=controller.bitmap_caption();
        return caption.find("History")!=std::string::npos&&
               caption.find("0.06 s back")!=std::string::npos&&
               caption.find("Input rate unavailable")!=std::string::npos;
    }),"Detached monitor warning obscured the history offset");
    controller.seek_history(0);
    check(controller.bitmap_caption().find("input rate unavailable")!=std::string::npos,
          "Live monitor lost its input warning");
    controller.close();
    check(wait([&]{return controller.ready_to_close();}),"Detached monitor did not close");
}
}
int main() {
    try {practice_arrows();practice_paddles();practice_proficiency();radio_and_keying();audio_settings();presentation_and_isolation();tunnel_navigation_isolation();matrix_to_tunnel_drains_active_owner();satellite_offset();shared_ft_controls();shared_distress_header();progress_and_bounded_text();clear_during_utf8_transmission();received_character_boundary();send_shortcut_and_cancel();legacy_templates();distress_confirmation();deferred_ownership();waterfall();detached_history_warning();std::cout<<"Legacy GUI checks passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
