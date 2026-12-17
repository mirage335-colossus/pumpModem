#include "../src/gui/desktop_layout.hpp"
#include "../src/gui/control_layout.hpp"
#include "../src/gui/chrome_layout.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump::gui::ui;
namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
bool contains(Rect outer, Rect inner) {
    return inner.x >= outer.x && inner.y >= outer.y &&
        inner.x + inner.w <= outer.x + outer.w && inner.y + inner.h <= outer.y + outer.h;
}
bool contains_desktop_slot(Rect window,Slot slot,Rect rect) {
    const bool toolbar=slot>=Slot::matrix_suite_run_all&&slot<=Slot::matrix_suite_gpu_activity;
    if(!toolbar&&slot!=Slot::matrix_suite_results)return contains(window,rect);
    // At the end of the scroll range the complete toolbar and results
    // must fit together, with the scrollbar outside their right edge.
    auto viewport=matrix_page_rect(window.w,window.h);
    const auto results=DesktopLayout(window.w,window.h)[Slot::matrix_suite_results];
    viewport.y=std::max(viewport.y,results.y+results.h+margin-viewport.h);
    viewport.w-=page_scrollbar_width;
    return contains(viewport,rect);
}
void established_default() {
    const DesktopLayout layout;
    check(DesktopLayout::default_width == 1244 && DesktopLayout::default_height == 976 &&
          DesktopLayout::min_width == 1194 && DesktopLayout::min_height == 920,
          "desktop default or minimum size changed");
    check(layout[Slot::tabs] == Rect{16, 227, 1212, 591}, "tabs must follow the compact shared setup rows");
    check(layout[Slot::page] == Rect{16, 259, 1212, 559}, "page viewport must start below every persistent header control");
    check(layout[Slot::message] == Rect{16, 285, 858, 69}, "compact message composition size changed");
    check(layout[Slot::paste_previous] == Rect{634, 263, 240, 20}, "previous-message button moved");
    check(layout[Slot::binary] == Rect{888, 285, 220, 69}, "binary editor moved");
    check(layout[Slot::qr] == Rect{1122, 285, 106, 106}, "QR preview must span the editor and action rows");
    check(layout[Slot::transmit_scope] == Rect{16, 413, 1212, 121}, "generation scope size changed");
    check(layout[Slot::profile_reference] == Rect{948, 682, 280, 136}, "profile reference must share the plot row at the right edge");
    check(layout[Slot::signals] == Rect{16, 557, 946, 102}, "received signals size changed");
    check(layout[Slot::files] == Rect{976, 557, 252, 66}, "received files size changed");
    check(layout[Slot::waterfall] == Rect{16, 682, 220, 136}, "compact header must leave a usable plot height");
    check(layout[Slot::device] == Rect{16, 841, 212, 27}, "persistent modem controls moved");
    check(layout[Slot::bandwidth] == Rect{238, 841, 133, 27} &&
          layout[Slot::carrier] == Rect{381, 841, 156, 27} &&
          layout[Slot::rf_shift] == Rect{547, 841, 141, 27}, "Rate, Carrier and Shift editors lost their reserved widths");
    check(layout[Slot::snr] == Rect{16, 884, 350, 27} &&
          layout[Slot::fec] == Rect{376, 884, 240, 27}, "single target and error correction lost their persistent row");
    check(layout[Slot::doppler]==Rect{698,841,220,27}&&layout[Slot::dsp_workspace]==Rect{928,841,300,27},
        "Doppler or advanced controls lost their separate usable row widths");
    check(layout[Slot::status] == Rect{16, 945, 940, 24}, "persistent status must reserve the volume controls");
}
void maximized_geometry() {
    const DesktopLayout layout(1920,1080);
    check(layout[Slot::page].y+layout[Slot::page].h==1080-158&&layout[Slot::waterfall].h>=180&&
          layout[Slot::simulation_oscillator].w>=300 &&
          layout[Slot::rf_oscillator].x>layout[Slot::simulation_oscillator].x &&
          layout[Slot::spread_preset].x>layout[Slot::rf_oscillator].x,
          "A maximized 1080-pixel desktop must retain ordered controls and usable plots");

    // A 1040-pixel client area at 125% scaling is 832 logical pixels high.
    constexpr Rect scaled{0,0,1536,832};
    for(const bool scope:{false,true}) {
        const DesktopLayout compact(scaled.w,scaled.h,scope);
        Control spectrum{Kind::bitmap};spectrum.slot=Slot::waterfall;spectrum.footer_height=24;
        const auto plot=control_layout(spectrum,{},scaled.w,scaled.h,{&spectrum,1},scope);
        const auto signals=compact[Slot::signals],waterfall=compact[Slot::waterfall];
        check(plot.widget.h>=40&&contains(compact[Slot::page],plot.widget)&&
              signals.y+signals.h<=waterfall.y-23,
              "A scaled maximized console must keep the plot and history visible in both scope states");
        if(scope)check(compact[Slot::transmit_scope].h>=2*transmit_scope_row_height,
              "A scaled maximized console must keep the generation scope scrollable");
        const auto raw=compact[Slot::compression_signals];
        check(raw.h>=54&&contains(compact[Slot::page],raw)&&
              raw.y+raw.h<compact[Slot::copy_raw_signal].y,
              "A scaled maximized Compression page must retain a full history row above its actions");
    }
}

void legacy_compact_geometry() {
    check(legacy_default_width==1040&&legacy_default_height==760&&
          legacy_min_width==880&&legacy_min_height==600,
          "Legacy window defaults or minimum size changed");
    for(const auto size:{Rect{0,0,legacy_min_width,legacy_min_height},
                         Rect{0,0,legacy_default_width,legacy_default_height},
                         Rect{0,0,1920,1080}}) {
        const DesktopLayout layout(size.w,size.h);
        const auto transcript=layout[Slot::legacy_transcript];
        const auto draft=layout[Slot::legacy_text];
        const auto waterfall=layout[Slot::legacy_waterfall];
        const auto device=layout[Slot::legacy_device];
        const auto squelch=layout[Slot::legacy_squelch];
        const auto volume=layout[Slot::legacy_volume];
        check(transcript.x==margin&&draft.x==margin&&transcript.w==draft.w&&
              transcript.y==112&&draft.y==transcript.y+transcript.h+24&&
              draft.h>=78&&draft.h<=150&&draft.y+draft.h==size.h-104,
              "Legacy text panes must share a compact left column with a clear title gap");
        check(waterfall.x==transcript.x+transcript.w+18&&waterfall.y==112&&
              waterfall.x+waterfall.w==size.w-margin&&waterfall.y+waterfall.h==size.h-104&&
              waterfall.h>=size.h-216,
              "Legacy waterfall must use the right column and grow with the window");
        check(device.x==margin&&device.y==size.h-80&&device.x+device.w+18==squelch.x&&
              squelch.x+squelch.w==size.w-margin&&waterfall.y+waterfall.h<device.y-label_height&&
              device.y+device.h<volume.y-label_height,
              "Legacy audio device and squelch must stay reachable below the waterfall");
        for(const auto slot:{Slot::legacy_profile,Slot::legacy_carrier,Slot::legacy_mono,
                             Slot::legacy_transmit,Slot::legacy_transcript,Slot::legacy_text,
                             Slot::legacy_waterfall,Slot::legacy_device,Slot::legacy_squelch,
                             Slot::legacy_status,Slot::legacy_volume,Slot::legacy_exclusive})
            check(contains(size,layout[slot])&&layout[slot].w>0&&layout[slot].h>0,
                  "Legacy control falls outside its compact, default, or maximized window");
    }
}
void fast_responsive_geometry() {
    check(fast_default_height==800&&fast_min_height==720,
        "Fast sizing defaults must remain compact while retaining the regular modem dimensions");
    Control mode{Kind::choice};mode.page=Page::fast_simulation;mode.row=0;mode.stretch=3;
    const std::array controls{mode};
    const Rect fast_viewport=fast_page_rect(default_width,fast_min_height);
    const auto actual=control_layout(controls.front(),{},default_width,fast_min_height,controls,
        true,false,fast_viewport).frame;
    const auto fallback=control_layout(controls.front(),{},default_width,fast_min_height,controls).frame;
    check(actual.y==110&&fallback.y==283,
        "Fast row controls must use the actual page viewport while legacy callers retain regular geometry");
    for(const int width:{min_width,default_width,1600})
    for(const int height:{fast_min_height,760,fast_default_height,839,840,878,879,919,920,default_height}) {
        const DesktopLayout layout(width,height);
        const auto history=layout[Slot::fast_history];
        const auto plot=layout[Slot::fast_waveform];
        check(history.h>=fast_signal_row_height+2&&
              (height<fast_default_height||history.h>=110)&&
              history.y+history.h<=plot.y&&plot.y+plot.h<=layout[Slot::fast_snr].y&&
              layout[Slot::fast_status].y+layout[Slot::fast_status].h<=height-104,
            "Compact Fast Console lists, plots, and status must fit without crossing adjacent sections");
        const auto security=layout[Slot::fast_encryption],key=layout[Slot::fast_key];
        const auto open=layout[Slot::fast_open_key],generate=layout[Slot::fast_generate_key];
        const auto tape_time=layout[Slot::fast_epoch],mark_tape=layout[Slot::fast_mark_tape],composer=layout[Slot::fast_text];
        const auto cancel=layout[Slot::fast_cancel],qr=layout[Slot::fast_qr];
        check(tape_time.w>=180&&tape_time.h>=24&&tape_time.x>=cancel.x+cancel.w+10&&
              tape_time.x+tape_time.w<mark_tape.x&&mark_tape.x+mark_tape.w+12<=qr.x&&
              mark_tape.y==tape_time.y&&mark_tape.h==tape_time.h&&tape_time.label_above().y>=composer.y+composer.h&&
              tape_time.y+tape_time.h<security.label_above().y,
            "Fast Console tape time and mark must fit among the composer, source actions, QR and security row");
        const auto receive_time=layout[Slot::fast_receive_time],paste=layout[Slot::fast_paste_signal];
        check(receive_time.w>=140&&receive_time.h==action_height&&receive_time.y==paste.y&&
              receive_time.x>=paste.x+paste.w+12&&receive_time.x+receive_time.w<=history.x+history.w&&
              receive_time.y>=qr.y+qr.h&&receive_time.y+receive_time.h<plot.label_above().y,
            "Fast Receive time must fit beside the Signals actions clear of the QR and plots");
        const Control list{Kind::list,Field::fast_history,Command::none,Bitmap::none,Page::console,0,"Signals"};
        const auto history_label=control_content_layout(list,{},history).label;
        check(security.x==margin&&security.w>=270&&key.w>=500&&open.w>=140&&generate.w>=140&&
              security.y==key.y&&key.y==open.y&&open.y==generate.y&&
              security.x+security.w+12==key.x&&key.x+key.w+12==open.x&&
              open.x+open.w+12==generate.x&&generate.x+generate.w==width-margin&&
              layout[Slot::fast_qr].y+layout[Slot::fast_qr].h+7<=generate.y&&
              generate.y+generate.h+3<=history_label.y,
            "Fast security and key actions must fit above Signals and Files without clipping");
        if(height<920) {
            const auto text=layout[Slot::fast_text],choose=layout[Slot::fast_source_action];
            const auto copy=layout[Slot::fast_copy_signal],plot_label=plot.label_above();
            check(text.h>=64&&choose.y>=text.y+text.h+8&&
                  choose.y+choose.h+5<=security.y-label_height&&
                  history.y+history.h+4<=copy.y&&copy.y+copy.h+6<=plot_label.y,
                "Compact Fast Console composer, QR, source/key actions, list actions, or plot labels overlap");
        }
        const auto viewport=fast_page_rect(width,height);
        const auto page_bottom=viewport.y+viewport.h;
        Control ordinary_action{Kind::action};ordinary_action.page=Page::fast_simulation;ordinary_action.row=3;
        const auto ordinary=control_layout(ordinary_action,{},width,height,{&ordinary_action,1},true,false,viewport).frame;
        Control suite_frame{Kind::label};suite_frame.slot=suite_frame.panel=Slot::fast_suite_frame;
        const auto suite=control_layout(suite_frame,{},width,height,{&suite_frame,1},true,false,viewport);
        const auto suite_title=layout[Slot::fast_suite_title],suite_status=layout[Slot::fast_suite_status];
        const auto suite_noise=layout[Slot::fast_suite_noise];
        const auto suite_spreads=layout[Slot::fast_suite_spreads],suite_expected=layout[Slot::fast_suite_expected];
        const auto suite_channels=layout[Slot::fast_suite_channels],suite_log=layout[Slot::fast_suite_log];
        check(suite.border&&!suite.has_label&&contains(viewport,suite.frame)&&ordinary.y+ordinary.h<suite.frame.y,
              "Fast test suite must have a separate frame below the ordinary action");
        for(const auto part:{suite_title,suite_status,suite_noise,suite_spreads,suite_expected,suite_channels,suite_log,suite_log.label_above()})
            check(contains(suite.frame,part),"Fast test suite control escaped the frame");
        check(suite_status.x+suite_status.w<suite_noise.x&&suite_status.y==suite_noise.y&&
              suite_noise.y+suite_noise.h<suite_spreads.y,
            "The suite noise toggle overlapped the status or scope buttons");
        check(suite_spreads.y==suite_expected.y&&suite_spreads.x+suite_spreads.w<suite_expected.x&&
              suite_expected.y+suite_expected.h<suite_channels.y&&suite_channels.y+suite_channels.h<suite_log.label_above().y&&
              suite_spreads.w>=290&&suite_expected.w>=510&&suite_channels.w>=730&&suite_log.h>=148,
              "Fast test suite buttons must reserve full live-mode labels and leave a usable log viewport");
        const auto detail=layout[Slot::fast_detail];
        check(detail.h>=160&&detail.y+detail.h<=page_bottom&&
              layout[Slot::fast_auth].y+layout[Slot::fast_auth].h<=detail.y,
            "Fast developer details must remain inside the actual page viewport at compact heights");
        check(layout[Slot::fast_waterfall].h>=100&&layout[Slot::fast_constellation_plot].h>=100,
            "Compact Fast plots must retain a visible minimum height");
        const auto status=layout[Slot::fast_status],device=layout[Slot::fast_device];
        Rect previous{};
        for(const auto slot:{Slot::fast_baseband_oscillator,Slot::fast_shift_oscillator,Slot::fast_spread,
                            Slot::fast_selective,Slot::fast_margin,Slot::fast_shift_hz}) {
            const auto assumption=layout[slot];
            check(assumption.w>=120&&assumption.h==field_height&&!persistent_slot(slot)&&
                  assumption.y-label_height>=status.y+status.h+4&&
                  assumption.y+assumption.h+7<=device.y-label_height&&
                  contains(viewport,assumption)&&contains(viewport,assumption.label_above()),
                "Fast receiver assumptions must fit on Console between full-width status and persistent device controls");
            if(previous.w)check(assumption.x==previous.x+previous.w+8&&assumption.y==previous.y,
                "Fast receiver assumptions must share one ordered six-column row");
            else check(assumption.x==margin,"Fast receiver assumptions must start at the shared margin");
            previous=assumption;
        }
        check(previous.x+previous.w==width-margin,
            "Fast receiver assumptions must use the available Console width");
        check(layout[Slot::fast_spread].w>=230&&layout[Slot::fast_baseband_oscillator].w>=220&&
              layout[Slot::fast_shift_oscillator].w>=220,
            "Fast oscillator and spread columns must have room for the default labels and units");
        check(page_bottom+4==device.y-label_height,
            "Fast page clipping must leave a clear gap above persistent audio labels");
    }
    check(DesktopLayout(default_width,default_height)[Slot::fast_detail]==Rect{16,580,1212,160},
        "Fast developer geometry at the established regular height changed");
}
void document_widths() {
    for(const auto viewport:{480,1000,1400}) {
        const auto full=document_content_width(viewport);
        check(full+2*document_side_padding==viewport,"Document content lost its shared horizontal margins");
        check(document_content_width(viewport,17)+17==full,"Native scrollbar reservation changed shared document margins");
    }
    check(document_content_width(100)==document_min_content_width&&document_content_width(240,30)==document_min_content_width,
        "Small native viewports ignored the shared minimum document content width");
}
void supported_sizes() {
    for (const auto size : {Rect{0, 0, min_width, min_height}, Rect{0, 0, min_width, default_height},
                            Rect{0, 0, min_width, 1200}, Rect{0, 0, 1920, min_height},
                            Rect{0, 0, default_width, default_height},
                            Rect{0, 0, 1387, 1097}, Rect{0, 0, 1920, 1080}, Rect{0, 0, 1920, 1128}}) {
        const DesktopLayout layout(size.w, size.h);
        const auto fast_qr=layout[Slot::fast_qr],fast_brightness=layout[Slot::fast_qr_brightness];
        check(fast_brightness.x==fast_qr.x&&fast_brightness.w==fast_qr.w&&
              fast_brightness.y+fast_brightness.h<fast_qr.y&&fast_qr.w==fast_qr.h&&
              fast_qr.y+fast_qr.h<layout[Slot::fast_generate_key].y,
              "Fast QR brightness must fit above its preview without overlapping key controls");
        const auto fast_key=layout[Slot::fast_key],fast_history=layout[Slot::fast_history],fast_files=layout[Slot::fast_files];
        check(fast_history.y==fast_key.y+fast_key.h+35&&fast_files.y==fast_history.y&&
              fast_history.y-label_height>fast_key.y+fast_key.h,
              "Fast history and file lists must reclaim the filename row while retaining clear labels");
        for(const auto audio_slots:{std::array{Slot::volume,Slot::exclusive,Slot::status},
                                    std::array{Slot::fast_volume,Slot::fast_exclusive,Slot::fast_diagnostics},
                                    std::array{Slot::legacy_volume,Slot::legacy_exclusive,Slot::legacy_status}}) {
            const auto volume=layout[audio_slots[0]],exclusive=layout[audio_slots[1]],status=layout[audio_slots[2]];
            check(volume.y==size.h-31&&exclusive.y==volume.y&&volume.h==field_height&&exclusive.h==volume.h&&
                  volume.w>=132&&exclusive.w>=116&&volume.x+volume.w+12==exclusive.x&&
                  exclusive.x+exclusive.w==size.w-margin&&status.x+status.w+12==volume.x,
                  "Every modem must keep its volume and Exclusive controls adjacent at the lower right, clear of status");
            Control choice{Kind::choice};choice.slot=audio_slots[0];choice.label="TX volume";choice.open_upward=true;
            const auto native=control_layout(choice,{},size.w,size.h,std::span<const Control>{&choice,1});
            check(native.has_label&&native.label.y==volume.y-label_height&&native.widget==volume&&native.popup_upward,
                  "TX volume must retain its native label and upward dropdown geometry");
        }
        check(layout[Slot::fast_diagnostics].w>=552&&
              layout[Slot::fast_expected_snr].y+field_height<layout[Slot::fast_volume].y-label_height,
              "Audio volume labels overlap the preceding modem controls or waterfall");
        for (std::size_t index = 1; index < static_cast<std::size_t>(Slot::count); ++index) {
            const auto slot = static_cast<Slot>(index);
            // Checked separately in matrix_console_geometry with Developer mode on and off.
            if(slot==Slot::matrix_link_environment||slot==Slot::matrix_link_rf_environment||
               slot==Slot::matrix_link_command||slot==Slot::matrix_load_link_command||
               slot==Slot::matrix_preamble_repeats||slot==Slot::matrix_workspace)continue;
            const auto rect = layout[slot];
            check(rect.w > 0 && rect.h > 0 && contains_desktop_slot(size,slot,rect),
                  "desktop slot falls outside supported window or scrollable suite content");
            if (persistent_slot(slot)) {
                const auto page = layout[Slot::page];
                check(rect.y + rect.h <= page.y || rect.y >= page.y + page.h,
                      "persistent control overlaps a page");
            }
        }
        const auto simulation=layout[Slot::simulation];
        auto previous_helper=layout[Slot::helper_power];
        check(previous_helper.y-label_height>layout[Slot::simulation_oscillator].y+field_height,
              "Helper row must follow clock and oscillator controls with clear labels");
        for(const auto slot:{Slot::helper_power,Slot::helper_ratio_limit,Slot::helper_callsign}) {
            const auto helper=layout[slot];
            check(persistent_slot(slot)&&helper.y==previous_helper.y&&helper.w>=(slot==Slot::helper_callsign?190:250)&&helper.h==field_height&&
                  helper.y+helper.h<layout[Slot::tabs].y,
                  "Helper controls must be readable on their own persistent row");
            if(slot!=Slot::helper_power)check(helper.x>=previous_helper.x+previous_helper.w+10,
                "Helper controls overlap");
            previous_helper=helper;
        }
        const auto helper_action=layout[Slot::transmit_helper],helper_callsign=layout[Slot::helper_callsign];
        check(persistent_slot(Slot::transmit_helper)&&helper_action.y==helper_callsign.y&&
              helper_action.h==field_height&&helper_action.w==61&&
              helper_action.x==helper_callsign.x+helper_callsign.w+8&&helper_action.x+helper_action.w==size.w-margin,
              "Helper action must fit beside Callsign in the persistent helper row on every page");
        auto previous_input=simulation;
        for(const auto slot:{Slot::link_power,Slot::link_loss,Slot::link_noise}) {
            const auto input=layout[slot];
            check(persistent_slot(slot)&&input.x>=previous_input.x+previous_input.w+10&&
                  input.y==simulation.y&&input.h==field_height&&input.w>=150,
                  "Both Simulation modes must provide readable, separate editable link inputs");
            previous_input=input;
        }
        const auto clock=layout[Slot::clock_accuracy],audio_error=layout[Slot::audio_error];
        check(previous_input.x+previous_input.w+10==clock.x&&
              audio_error.x+audio_error.w==size.w-margin,
              "Shared link and clock inputs must fit across their reserved portions of one row");
        const auto oscillator=layout[Slot::simulation_oscillator];
        check(oscillator.x==margin&&oscillator.w>=300&&oscillator.h==field_height&&
              oscillator.y-label_height>layout[Slot::audio_error].y+field_height,
              "Oscillators must remain readable on their own row beneath clock assumptions");
        auto prior_clock=oscillator;
        for(const auto slot:{Slot::rf_oscillator,Slot::spread_preset,Slot::selective_perturbation,Slot::search_margin}) {
            const auto current=layout[slot];
            check(persistent_slot(slot)&&current.y==oscillator.y&&current.h==field_height&&
                  current.y+current.h<layout[Slot::tabs].y&&current.x==prior_clock.x+prior_clock.w+10,
                  "Oscillators, spread, perturbation and margin must share one ordered row");
            prior_clock=current;
        }
        check(layout[Slot::rf_oscillator].w>=300&&layout[Slot::spread_preset].w>=200&&
              layout[Slot::search_margin].w>=90&&prior_clock.x+prior_clock.w==size.w-margin,
              "Models, spread, perturbation and margin must fit the minimum window width");
        // Every top-bar control may be visible together during simulation.
        // Include native labels above inputs so a new row cannot obscure them.
        std::vector<Rect> occupied_header;
        for(const auto slot:{Slot::gpu,Slot::simulation,Slot::link_power,Slot::link_loss,Slot::link_noise,
                             Slot::clock_accuracy,Slot::clock_region,Slot::clock_offset,Slot::audio_error,
                             Slot::simulation_oscillator,Slot::rf_oscillator,Slot::spread_preset,Slot::selective_perturbation,Slot::search_margin,
                             Slot::helper_power,Slot::helper_ratio_limit,Slot::helper_callsign}) {
            auto rect=layout[slot];
            if(slot==Slot::simulation||slot==Slot::link_power||slot==Slot::link_loss||slot==Slot::link_noise||
               slot==Slot::simulation_oscillator||slot==Slot::rf_oscillator||slot==Slot::spread_preset||slot==Slot::selective_perturbation||
               slot==Slot::helper_power||slot==Slot::helper_ratio_limit||slot==Slot::helper_callsign||
               slot==Slot::search_margin||slot==Slot::clock_accuracy||slot==Slot::clock_region||slot==Slot::clock_offset||slot==Slot::audio_error) {rect.y-=label_height;rect.h+=label_height;}
            for(const auto prior:occupied_header)
                check(rect.x+rect.w<=prior.x||prior.x+prior.w<=rect.x||rect.y+rect.h<=prior.y||prior.y+prior.h<=rect.y,
                      "Persistent link inputs, their labels and computation estimates must never overlap");
            occupied_header.push_back(rect);
        }
        const auto key_action=layout[Slot::key_actions],key=layout[Slot::key];
        const auto burst=layout[Slot::symbol_burst],random=layout[Slot::symbol_burst_random];
        const auto wrong_key=layout[Slot::wrong_key_admission];
        check(layout[Slot::grid].x+layout[Slot::grid].w<key_action.x&&
              key_action.x+key_action.w<layout[Slot::dsss_version].x&&
              layout[Slot::dsss_version].x+layout[Slot::dsss_version].w<layout[Slot::dsss_factor].x&&
              layout[Slot::dsss_factor].x+layout[Slot::dsss_factor].w<layout[Slot::fhss].x&&
              layout[Slot::fhss].x+layout[Slot::fhss].w+8==burst.x&&
              burst.x+burst.w+8==random.x&&random.x+random.w+8==wrong_key.x&&
              wrong_key.x+wrong_key.w+8==key.x&&key.x+key.w==size.w-margin&&
              burst.y==key.y&&random.y==key.y&&wrong_key.y==key.y&&burst.w>=90&&random.w>=76&&
              wrong_key.w>=184&&key.w>=159&&layout[Slot::fhss].w==size.w-1079&&layout[Slot::dsss_version].w>=130&&
              persistent_slot(Slot::symbol_burst)&&persistent_slot(Slot::symbol_burst_random)&&
              persistent_slot(Slot::wrong_key_admission)&&
              key_action.y==key.y&&key.y+key.h<=simulation.y-label_height,
              "Persistent Burst dropdowns must follow FHSS and fit before the key without obscuring the link row");
        const auto repeatable=layout[Slot::repeatable],mode=layout[Slot::mode],gpu=layout[Slot::gpu];
        check(layout[Slot::fast_mode].x+layout[Slot::fast_mode].w+8==repeatable.x&&
              repeatable.x+repeatable.w+8==mode.x&&mode.x+mode.w+10==gpu.x&&
              gpu.w==64&&gpu.x+gpu.w==layout[Slot::developer_mode].x&&
              layout[Slot::fast_airtime].x+layout[Slot::fast_airtime].w+10==gpu.x&&
              repeatable.y==layout[Slot::fast_mode].y&&mode.w>=178&&
              repeatable.y+repeatable.h<burst.y-label_height,
              "GPU and existing mode controls must fit the top header without covering setup labels");
        const auto message = layout[Slot::message], binary = layout[Slot::binary], qr = layout[Slot::qr];
        check(message.y == binary.y && binary.y == qr.y &&
              message.h == binary.h && qr.h >= 87 && qr.w == qr.h &&
              qr.h > message.h && qr.y + qr.h <= layout[Slot::transmit].y + layout[Slot::transmit].h,
              "composition row is misaligned");
        check(binary.x == message.x + message.w + 14 && qr.x == binary.x + binary.w + 14 &&
              qr.x + qr.w == size.w - margin, "composition gaps changed");
        auto previous_action=layout[Slot::attach_file];
        for(const auto slot:{Slot::use_text,Slot::send_key,Slot::transmit,Slot::transmit_noise,Slot::cancel,Slot::airtime}) {
            const auto action=layout[slot];
            check(action.y==previous_action.y&&action.h==previous_action.h&&
                  action.x>=previous_action.x+previous_action.w+9&&action.x+action.w<=qr.x-14,
                  "Larger QR overlaps compose actions or airtime");
            previous_action=action;
        }
        check(layout[Slot::airtime].w>=218&&qr.y+qr.h<=layout[Slot::transmit_scope_caption].y,
              "Larger QR clips the airtime or overlaps the generation scope heading");
        check(layout[Slot::qr_brightness].w>=78&&layout[Slot::binary_label].w>=192&&
              layout[Slot::binary_label].x+layout[Slot::binary_label].w+14==layout[Slot::qr_brightness].x,
              "Compact QR brightness choice clips its value or overlaps the binary heading");
        const auto message_label = layout[Slot::message_label], previous_message = layout[Slot::paste_previous];
        check(message_label.w >= 300 && message_label.x == message.x &&
              message_label.x + message_label.w + 8 == previous_message.x &&
              previous_message.x + previous_message.w == message.x + message.w &&
              message_label.y == previous_message.y && previous_message.y + previous_message.h <= message.y,
              "previous-message action overlaps the heading or editor");
        const auto signals = layout[Slot::signals], files = layout[Slot::files], save = layout[Slot::save_file];
        const auto scope=layout[Slot::transmit_scope],scope_caption=layout[Slot::transmit_scope_caption];
        check(contains(layout[Slot::page],scope)&&scope.h>=transmit_scope_rows*transmit_scope_row_height+19&&
              layout[Slot::transmit].y+layout[Slot::transmit].h<=scope_caption.y&&
              scope_caption.y+scope_caption.h<=scope.y&&scope.y+scope.h<=layout[Slot::signal_label].y&&
              signals.h>=54+24+6&&message.h>=50,
              "Generation rows, scrollbar, caption or pending reception no longer fit at supported sizes");
        const auto scope_format=layout[Slot::transmit_scope_format];
        check(scope_format.w>=136&&scope_caption.x+scope_caption.w<scope_format.x&&scope_caption.y==scope_format.y&&
              scope_format.y+scope_format.h<=scope.y&&contains(layout[Slot::page],scope_format),
              "Scope display choice overlaps the capture caption or diagnostic rows");
        check(signals.y == files.y && files.x == signals.x + signals.w + 14 &&
              files.x == save.x && files.w == save.w && save.y == files.y + files.h + 7 &&
              save.y + save.h == signals.y + signals.h, "signals and files row is misaligned");
        const auto waterfall = layout[Slot::waterfall], waveform = layout[Slot::waveform];
        const auto constellation = layout[Slot::constellation], pattern_scores = layout[Slot::pattern_scores];
        check(waterfall.y == waveform.y && waveform.y == constellation.y && constellation.y == pattern_scores.y &&
              waterfall.h == waveform.h && waveform.h == constellation.h && constellation.h == pattern_scores.h &&
              waveform.x == waterfall.x + waterfall.w + 12 &&
              constellation.x == waveform.x + waveform.w + 12 &&
              pattern_scores.x == constellation.x + constellation.w + 12 &&
              constellation.w >= 130 && pattern_scores.w >= 130,
              "plot row is misaligned");
        const auto reference=layout[Slot::profile_reference];
        check(reference.x==pattern_scores.x+pattern_scores.w+12&&reference.w==280&&
              reference.x+reference.w==size.w-margin&&reference.y==pattern_scores.y&&reference.h==pattern_scores.h&&
              signals.x==margin&&signals.x==waterfall.x&&contains(layout[Slot::page],reference),
              "Profile reference must fit beside pattern evidence at the same height without narrowing received history");
        check(waterfall.h>=64&&waterfall.y>=signals.y+signals.h+23&&
              waterfall.y+waterfall.h<=layout[Slot::page].y+layout[Slot::page].h,
              "Generation scope displaced plots outside the Console page");
        check(contains(signals, layout[Slot::copy_signal]) && contains(signals, layout[Slot::paste_signal]) &&
              contains(signals,layout[Slot::recovery_actions])&&
              layout[Slot::paste_signal].x+layout[Slot::paste_signal].w<layout[Slot::recovery_actions].x&&
              layout[Slot::copy_signal].x+layout[Slot::copy_signal].w<layout[Slot::paste_signal].x &&
              contains(waterfall, layout[Slot::clear_waterfall]) && contains(waterfall,layout[Slot::replay_simulation]) &&
              layout[Slot::clear_waterfall].x+layout[Slot::clear_waterfall].w<layout[Slot::replay_simulation].x,
              "list or plot footer escapes its block or overlaps");
        for (const auto slot : {Slot::zoom_in, Slot::zoom_out, Slot::reset_zoom})
            check(contains(waveform, layout[slot]), "waveform action escapes its block");
        const auto page=layout[Slot::page];
        for(const auto slot:{Slot::compression_explanation,Slot::short_bits_label,Slot::short_bits,Slot::short_bits_detail,
                Slot::compression_codes,Slot::short_use_text,Slot::short_send_key,Slot::short_transmit,Slot::short_transmit_noise,
                Slot::short_cancel,Slot::short_airtime,Slot::compression_signals,Slot::copy_raw_signal,
                Slot::paste_raw_signal,Slot::raw_recovery_actions,Slot::received_raw_bits})
            check(!persistent_slot(slot)&&contains(page,layout[slot]),"Compression page control escaped its viewport");
        const auto short_bits=layout[Slot::short_bits],codes=layout[Slot::compression_codes];
        check(short_bits.w>=489&&short_bits.h>=72&&short_bits.y+short_bits.h<layout[Slot::short_bits_detail].y&&
              short_bits.x+short_bits.w<codes.x&&codes.w>=489&&codes.h>=160&&
              layout[Slot::short_bits_detail].x+layout[Slot::short_bits_detail].w<codes.x,
              "Exact-bit editor overlaps the lowercase compression reference");
        const auto raw_signals=layout[Slot::compression_signals],raw_copy=layout[Slot::copy_raw_signal];
        const auto raw_paste=layout[Slot::paste_raw_signal],raw_detail=layout[Slot::received_raw_bits];
        check(raw_signals.h>=54&&raw_signals.y+raw_signals.h<raw_copy.y&&
              raw_copy.y==raw_paste.y&&raw_copy.x+raw_copy.w<raw_paste.x&&
              raw_copy.y+raw_copy.h<raw_detail.y&&raw_detail.h>=48,
              "Compact exact-bit history must retain one complete row and keep its actions reachable");
        auto previous = layout[Slot::device];
        const auto control_gap = layout[Slot::bandwidth].x - previous.x - previous.w;
        check(control_gap == 10, "Modem row lost its shared control spacing");
        for (const auto slot : {Slot::bandwidth, Slot::carrier, Slot::rf_shift, Slot::doppler, Slot::dsp_workspace}) {
            const auto current = layout[slot];
            check(current.x == previous.x + previous.w + control_gap && current.y == previous.y &&
                  current.h == previous.h, "modem control row is misaligned");
            previous = current;
        }
        check(previous.x + previous.w == size.w - margin, "modem controls do not fill the row");
        previous = layout[Slot::snr];
        check(previous.x == margin && previous.y - label_height >= layout[Slot::device].y + field_height,
              "Transmit target labels overlap the modem controls");
        const auto current = layout[Slot::fec];
        check(persistent_slot(Slot::fec) && current.x == previous.x + previous.w + control_gap &&
              current.y == previous.y && current.h == previous.h,
              "Target and error correction do not share a persistent row");
        previous = current;
        check(previous.x + previous.w <= size.w - margin && previous.y + previous.h < layout[Slot::mono].y,
              "Target controls overlap audio routing or escape the row");
        check(layout[Slot::bandwidth].w>=82 && layout[Slot::carrier].w>=135 && layout[Slot::rf_shift].w>=120 &&
              persistent_slot(Slot::carrier) && persistent_slot(Slot::rf_shift), "Rate, Carrier or Shift is unusable at the minimum window size");
        check(layout[Slot::device].w>=112 && layout[Slot::snr].w>=320 &&
              layout[Slot::fec].w>=148 && layout[Slot::fec].w<=260 &&
              layout[Slot::dsp_workspace].w>=121 && layout[Slot::doppler].w>=220,
              "A modem control is too narrow for its full native label");
        const auto mono=layout[Slot::mono],duplex=layout[Slot::live_duplex],diagnostics=layout[Slot::diagnostics],device=layout[Slot::device];
        check(persistent_slot(Slot::mono)&&mono.x==device.x&&mono.y>device.y+device.h&&
              mono.w>=150&&mono.h>=22&&mono.x+mono.w<diagnostics.x&&mono.y==diagnostics.y&&
              diagnostics.w>=552&&diagnostics.x+diagnostics.w+12==layout[Slot::volume].x&&
              mono.y+mono.h<layout[Slot::status].y,
              "Audio-channel choice must fit below its device without overlapping diagnostics or status");
        check(persistent_slot(Slot::live_duplex)&&duplex.w>=100&&duplex.h==mono.h&&duplex.y==mono.y&&
            mono.x+mono.w+8<=duplex.x&&duplex.x+duplex.w+10<=diagnostics.x,
            "Live/Duplex must fit beside audio routing without obscuring diagnostics or status");
    }
}
void hidden_scope_reclaims_space() {
    for(const auto size:{Rect{0,0,min_width,min_height},Rect{0,0,default_width,default_height},
                         Rect{0,0,1387,1089},Rect{0,0,1920,1128}}) {
        const DesktopLayout visible(size.w,size.h,true),hidden(size.w,size.h,false);
        const auto page=hidden[Slot::page];
        for(std::size_t index=1;index<static_cast<std::size_t>(Slot::count);++index) {
            const auto slot=static_cast<Slot>(index);
            if(slot==Slot::matrix_link_environment||slot==Slot::matrix_link_rf_environment||
               slot==Slot::matrix_link_command||slot==Slot::matrix_load_link_command||
               slot==Slot::matrix_preamble_repeats||slot==Slot::matrix_workspace)continue;
            const auto rect=hidden[slot];
            const bool collapsed=slot==Slot::transmit_scope||slot==Slot::transmit_scope_caption;
            check(rect.w>0&&(collapsed?rect.h==0:rect.h>0)&&contains_desktop_slot(size,slot,rect),
                  "Hiding the scope left reserved height, invalid geometry or an offscreen control");
            if(persistent_slot(slot)||slot==Slot::tabs||slot==Slot::page||
               (slot>=Slot::compression_explanation&&slot<=Slot::received_raw_bits))
                check(rect==visible[slot],"Console scope visibility moved another page or persistent controls");
        }
        for(const auto slot:{Slot::message,Slot::binary,Slot::qr,Slot::transmit,Slot::transmit_noise,Slot::transmit_helper,Slot::cancel,Slot::transmit_scope_format})
            check(hidden[slot]==visible[slot],"Scope reflow moved composition or its always-available display choice");
        const auto signals=hidden[Slot::signals],files=hidden[Slot::files],save=hidden[Slot::save_file];
        const auto format=hidden[Slot::transmit_scope_format];
        check(format.y+format.h<=hidden[Slot::signal_label].y&&
              signals.y==visible[Slot::signals].y-visible[Slot::transmit_scope].h&&
              signals.h-visible[Slot::signals].h==2*54,
              "Hidden preview space did not move reception upward and expose two more signal rows");
        check(signals.y==files.y&&files.x==save.x&&files.w==save.w&&
              files.y+files.h+7==save.y&&save.y+save.h==signals.y+signals.h&&
              contains(signals,hidden[Slot::copy_signal])&&contains(signals,hidden[Slot::paste_signal]),
              "Expanded reception history detached its file list or action footers");
        for(const auto slot:{Slot::waterfall,Slot::waveform,Slot::constellation,Slot::pattern_scores,Slot::profile_reference}) {
            const auto plot=hidden[slot],old=visible[slot];
            check(contains(page,plot)&&plot.x==old.x&&plot.w==old.w&&
                  plot.y>=signals.y+signals.h+23&&plot.y+plot.h==old.y+old.h&&
                  plot.h>old.h&&plot.h-old.h+signals.h-visible[Slot::signals].h==visible[Slot::transmit_scope].h,
                  "Plots did not consume the remaining hidden scope space within the Console viewport");
        }
        check(contains(hidden[Slot::waterfall],hidden[Slot::clear_waterfall]),
              "Resized waterfall lost its native action footer");
        for(const auto slot:{Slot::zoom_in,Slot::zoom_out,Slot::reset_zoom})
            check(contains(hidden[Slot::waveform],hidden[slot]),"Resized waveform lost a zoom control");
        std::array<Control,4> controls{Control{Kind::list},Control{Kind::choice},Control{Kind::list},Control{Kind::bitmap}};
        controls[0].slot=Slot::transmit_scope;controls[1].slot=Slot::transmit_scope_format;
        controls[2].slot=Slot::signals;controls[2].footer_height=24;
        controls[3].slot=Slot::waterfall;controls[3].footer_height=24;
        for(const auto& c:controls) {
            const auto geometry=control_layout(c,{},size.w,size.h,controls,false);
            check(geometry.frame==hidden[c.slot]&&contains(geometry.frame,geometry.widget),
                  "Shared control placement ignored collapsed scope geometry");
        }
    }
}
void force_transmit_reflows_heading() {
    for(const auto size:{Rect{0,0,min_width,min_height},Rect{0,0,default_width,default_height},Rect{0,0,1920,1128}})
        for(const bool scope:{false,true}) {
            const DesktopLayout ordinary(size.w,size.h,scope);
            const DesktopLayout locked(size.w,size.h,scope,true);
            const auto heading=locked[Slot::message_label],previous=locked[Slot::paste_previous],force=locked[Slot::force_transmit];
            const auto editor=locked[Slot::message];
            check(heading.w>=200&&heading.x+heading.w+8==previous.x&&
                  previous.x+previous.w+8==force.x&&force.x+force.w==editor.x+editor.w&&
                  heading.y==previous.y&&previous.y==force.y&&force.y+force.h<=editor.y&&force.w>=166,
                  "Force action must fit beside previous-message paste without covering the heading or editor");
            for(std::size_t index=1;index<static_cast<std::size_t>(Slot::count);++index) {
                const auto slot=static_cast<Slot>(index);
                if(slot!=Slot::message_label&&slot!=Slot::paste_previous)
                    check(locked[slot]==ordinary[slot],"Showing the override shifted unrelated GUI controls");
            }
            Control declaration{Kind::action};declaration.slot=Slot::force_transmit;
            check(control_layout(declaration,{},size.w,size.h,{},scope,true).frame==force,
                  "Force visibility did not reach the shared control geometry");
        }
}
void compact_link_header() {
    for(const auto size:{Rect{0,0,min_width,min_height},Rect{0,0,default_width,default_height},
                         Rect{0,0,1387,1089},Rect{0,0,1920,1128}})for(const bool scope:{false,true}) {
        const DesktopLayout layout(size.w,size.h,scope);
        const auto page=layout[Slot::page];
        check(layout[Slot::helper_power].y+layout[Slot::helper_power].h<layout[Slot::tabs].y,
              "The compact header must leave room for helper controls");
        check(page_rect(size.w,size.h)==page&&tabs_rect(size.w,size.h).y==layout[Slot::tabs].y,
              "Shared page and tab helpers must use compact header geometry");
        const std::vector<PageDefinition> pages{{Page::console,"console","Console"},{Page::planner,"planner","Link planner"}};
        const auto tabs=tab_layout(size.w,size.h,pages);
        check(tabs.front().frame.y==layout[Slot::tabs].y,"Tab frames must align with the compact viewport");
        std::array<Control,2> controls{Control{Kind::text},Control{Kind::text}};
        controls[0].slot=Slot::message;controls[1].slot=Slot::link_power;
        for(const auto& control:controls)
            check(control_layout(control,{},size.w,size.h,controls,scope).frame==layout[control.slot],
                  "Native control geometry must match the compact viewport");
    }
}
void adapter_helpers() {
    const Rect rect{10, 20, 100, 80};
    check(rect.label_above() == Rect{10, 4, 100, 16}, "native field label geometry changed");
    check(rect.without_footer() == Rect{10, 20, 100, 56}, "compact action footer reservation changed");
    check(rect.without_footer(100).h == 0, "footer reservation produced negative content height");
    check(!persistent_slot(Slot::none) && !persistent_slot(Slot::message) && !persistent_slot(Slot::paste_previous) &&
          !persistent_slot(Slot::tabs) && persistent_slot(Slot::callsign) &&
          persistent_slot(Slot::key_actions) && persistent_slot(Slot::status),
          "page membership changed");
    const std::vector<PageDefinition> pages{{Page::flow,"first","First",true,180},{Page::console,"second","Second",false,75}};
    const auto tabs=tab_layout(default_width,default_height,pages);
    check(tabs.size()==2&&tabs[0].page==Page::flow&&tabs[1].page==Page::console&&
          tabs[0].frame.w==180&&tabs[1].frame.w==75&&tabs[1].frame.x==tabs[0].frame.x+180&&
          tabs[0].frame.y==tabs[1].frame.y,
          "Native tab placement lost shared declaration order or widths");
}
void relative_controls() {
    std::vector<Control> controls(3,Control{Kind::text});
    for(std::size_t index=0;index<controls.size();++index)controls[index].instance=static_cast<unsigned>(index);
    FieldState state;state.options={{"preset","Preset"}};
    controls[0].stretch=0;
    auto layout=control_layout(controls[0],state,default_width,default_height,controls);
    check(layout.frame.w==0&&layout.widget.w==0&&layout.suggestions.w==0,
        "Zero stretch produced a negative editor or suggestion width");
    for(auto& control:controls)control.stretch=0;
    for(const auto& control:controls) {
        layout=control_layout(control,state,default_width,default_height,controls);
        check(layout.frame.w==0&&layout.frame.x==24,"All-zero row did not remain empty");
    }
    const auto available=DesktopLayout(default_width,default_height)[Slot::page].w-16;
    for(auto& control:controls)control.stretch=std::numeric_limits<unsigned>::max();
    for(std::size_t index=0;index<controls.size();++index) {
        layout=control_layout(controls[index],state,default_width,default_height,controls);
        check(layout.frame.x==24+available*static_cast<int>(index)/3&&layout.frame.w==available/3-8,
            "Large relative stretch weights overflowed their shared allocation");
    }
    for(const auto kind:{Kind::text,Kind::bitmap})for(const auto caption:{BitmapCaption::footer,BitmapCaption::overlay_error}) {
        controls[0].kind=kind;controls[0].bitmap_caption=caption;controls[0].stretch=0;controls[0].footer_height=100;
        layout=control_layout(controls[0],state,default_width,default_height,controls);
        for(const auto rect:{layout.widget,layout.suggestions,layout.caption})
            check(rect.w>=0&&rect.h>=0,"Exhausted control allocation produced a negative native rectangle");
        check(contains(layout.frame,layout.widget)&&(!layout.has_caption||contains(layout.frame,layout.caption)),
            "Zero-sized native content escaped its shared frame");
    }
}
void declaration_identity() {
    // Ordinary labels have no field/action binding. Their declaration addresses
    // still distinguish positions, as do repeated instances of the same action.
    std::vector<Control> labels(3,Control{Kind::label});
    labels[0].label="First";labels[1].label="Second";labels[2].label="Third";
    const auto require_ordered=[](const std::vector<Control>& controls) {
        auto previous=control_layout(controls.front(),{},default_width,default_height,controls).frame;
        for(std::size_t index=1;index<controls.size();++index) {
            const auto next=control_layout(controls[index],{},default_width,default_height,controls).frame;
            check(previous.x+previous.w<next.x&&previous.y==next.y,
                "Identically bound ordinary controls lost their declaration order");
            previous=next;
        }
    };
    require_ordered(labels);
    std::vector<Control> actions(3,Control{Kind::action});
    for(auto& action:actions)action.command=Command::clear_received;
    require_ordered(actions);

    // Copies are used by shared callers as well. Their binding identity must
    // distinguish page/persistent scope, menu membership and explicit instance.
    std::vector<Control> scoped(3,Control{Kind::text,Field::callsign});
    scoped[1].persistent=true;scoped[2].instance=1;
    require_ordered(scoped);
    for(const auto& declaration:scoped) {
        const auto copy=declaration;
        check(control_layout(copy,{},default_width,default_height,scoped).frame==
              control_layout(declaration,{},default_width,default_height,scoped).frame,
              "Copied binding matched a different persistent scope or instance");
    }
    std::vector<Control> menu{
        {Kind::action,Field::count,Command::clear_received},
        {Kind::action,Field::count,Command::clear_received},
        {Kind::action,Field::count,Command::clear_received}
    };
    menu[0].menu=Menu::keyfile;menu[2].menu=Menu::keyfile;menu[2].persistent=true;
    require_ordered(menu);
    for(const auto& declaration:menu) {
        const auto copy=declaration;
        check(control_layout(copy,{},default_width,default_height,menu).frame==
              control_layout(declaration,{},default_width,default_height,menu).frame,
              "Copied action confused a menu, ordinary action or persistent menu");
    }
    auto other_page=scoped[1];other_page.page=Page::flow;scoped.push_back(other_page);
    const auto copy=scoped.back();
    check(control_layout(copy,{},default_width,default_height,scoped).frame.x==24,
        "Copied binding borrowed another page's row allocation");
}
void expanded_bitmaps() {
    Control bitmap{Kind::bitmap};bitmap.bitmap_caption=BitmapCaption::overlay_error;bitmap.surface=1;
    for(const auto bounds:{Rect{0,0,default_width,default_height},Rect{0,0,min_width,min_height},
                          Rect{0,0,1920,1128},Rect{0,0,1080,1920},Rect{0,0,0,0}}) {
        const auto layout=control_layout(bitmap,{},bounds.w,bounds.h,{});
        check(layout.frame==bounds&&layout.widget==bounds,"Expanded bitmap did not fill the available viewport");
        check(layout.caption_overlay&&contains(bounds,layout.caption)&&!layout.has_label,
              "Expanded error caption escaped the viewport or reserved an ordinary desktop label");
    }
}
void matrix_console_geometry() {
    constexpr Rect work{0,24,1280,876};
    check(fit_window_height({10,24,1244,840},work,matrix_min_height)==Rect{10,24,1244,840}&&
          fit_window_height({10,80,1244,840},work,matrix_min_height)==Rect{10,60,1244,840}&&
          fit_window_height({10,24,1244,976},work,matrix_min_height)==Rect{10,24,1244,876}&&
          fit_window_height({10,24,1244,976},{0,24,1280,720},matrix_min_height)==Rect{10,24,1244,800},
          "Fitting a restored Matrix window must honor its minimum and preserve heights that fit");
    for(const auto size:{Rect{0,0,900,720},Rect{0,0,min_width,matrix_min_height},
                         Rect{0,0,default_width,matrix_default_height},
                         Rect{0,0,min_width,min_height},Rect{0,0,default_width,default_height},
                         Rect{0,0,1920,1080}}) {
        const DesktopLayout layout(size.w,size.h);
        // The suite page scrolls. Its content keeps a usable results area
        // even when the viewport ends above the toolbar or results.
        const auto suite_viewport=matrix_page_rect(size.w,size.h);
        const auto suite_results=layout[Slot::matrix_suite_results];
        const auto suite_toolbar=layout[Slot::matrix_suite_run_all];
        const auto suite_overlap=layout[Slot::matrix_suite_overlap_3];
        constexpr std::array suite_filters{Slot::matrix_suite_overlap_1,Slot::matrix_suite_overlap_2,
            Slot::matrix_suite_overlap_3,Slot::matrix_suite_ssb_filter};
        int filter_right=0;
        for(const auto slot:suite_filters) {
            const auto rect=layout[slot];
            check(rect.w>=(size.w>=min_width?250:200)&&rect.h>0&&rect.y==suite_overlap.y&&
                  rect.x>=filter_right&&rect.x+rect.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width,
                  "Matrix suite overlap and SSB filter controls must fit the scrollable viewport");
            filter_right=rect.x+rect.w;
        }
        constexpr std::array fhss_rows{
            std::array{Slot::matrix_suite_fhss_4,Slot::matrix_suite_dwell_4,Slot::matrix_suite_loss_4,Slot::matrix_suite_carrier_4},
            std::array{Slot::matrix_suite_fhss_5,Slot::matrix_suite_dwell_5,Slot::matrix_suite_loss_5,Slot::matrix_suite_carrier_5},
            std::array{Slot::matrix_suite_fhss_6,Slot::matrix_suite_dwell_6,Slot::matrix_suite_loss_6,Slot::matrix_suite_carrier_6},
            std::array{Slot::matrix_suite_fhss_7,Slot::matrix_suite_dwell_7,Slot::matrix_suite_loss_7,Slot::matrix_suite_carrier_7}};
        int previous_bottom=suite_overlap.y+suite_overlap.h;
        constexpr std::array carriers{Slot::matrix_suite_carrier_1,Slot::matrix_suite_carrier_2,Slot::matrix_suite_carrier_3};
        int carrier_right=0;
        for(const auto slot:carriers) {
            const auto rect=layout[slot];
            check(rect.w>=250&&rect.h>0&&rect.y-label_height>=previous_bottom&&rect.x>=carrier_right&&
                  rect.x+rect.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width,
                  "Matrix suite carrier controls must fit the scrollable viewport");
            carrier_right=rect.x+rect.w;
        }
        previous_bottom=layout[carriers.front()].y+layout[carriers.front()].h;
        for(const auto& row:fhss_rows) {
            int previous_right=0;
            for(const auto slot:row) {
                const auto rect=layout[slot];
                check(rect.w>=(size.w>=min_width?250:200)&&rect.h>0&&rect.y-label_height>=previous_bottom&&
                      rect.x>=previous_right&&rect.x+rect.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width,
                      "Matrix suite FHSS controls must fit the scrollable viewport with room for labels");
                previous_right=rect.x+rect.w;
            }
            previous_bottom=layout[row.front()].y+layout[row.front()].h;
        }
        check(suite_toolbar.y>previous_bottom&&suite_results.y>suite_toolbar.y+suite_toolbar.h&&
              suite_results.h>=160&&suite_results.x+suite_results.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width&&
              (size.h>=920||suite_results.y+suite_results.h>suite_viewport.y+suite_viewport.h),
              "Matrix suite results and toolbar must remain reachable by scrolling");
        const auto power=layout[Slot::matrix_link_power],unit=layout[Slot::matrix_link_power_unit];
        const auto loss=layout[Slot::matrix_link_loss],noise=layout[Slot::matrix_link_noise];
        const auto margin_control=layout[Slot::matrix_link_margin];
        const auto baseband=layout[Slot::matrix_link_baseband],shift=layout[Slot::matrix_link_shift_oscillator];
        const auto clock=layout[Slot::matrix_clock_accuracy],region=layout[Slot::matrix_clock_region];
        const auto offset=layout[Slot::matrix_clock_offset],audio=layout[Slot::matrix_audio_error];
        const auto spread=layout[Slot::matrix_link_spread],rf_shift=layout[Slot::matrix_link_rf_shift];
        const auto link_status=layout[Slot::matrix_link_status],qr=layout[Slot::matrix_qr];
        const auto carrier=layout[Slot::matrix_link_carrier],fhss=layout[Slot::matrix_fhss];
        const auto dwell=layout[Slot::matrix_fhss_dwell];
        const auto list=layout[Slot::matrix_fhss_list],schedule=layout[Slot::matrix_fhss_status];
        const auto apply=layout[Slot::matrix_fhss_apply];
        check(carrier.y==fhss.y&&fhss.y==dwell.y&&dwell.y+dwell.h==link_status.y+link_status.h&&
              carrier.x+carrier.w<fhss.x&&fhss.x+fhss.w<dwell.x&&dwell.x+dwell.w<link_status.x&&
              fhss.w>0&&dwell.w>0,
              "Matrix FHSS selectors must follow the carrier and precede link status");
        check(list.y==schedule.y&&list.x+list.w<schedule.x&&list.y+list.h<apply.y&&
              apply.x==list.x&&apply.y+apply.h<=size.h-margin&&schedule.y+schedule.h<=size.h-margin&&
              list.h>0&&schedule.h>0,
              "Matrix FHSS list, schedule and Apply action must fit without overlap");
        const auto brightness=layout[Slot::matrix_qr_brightness],operation=layout[Slot::matrix_operation];
        const auto security=layout[Slot::matrix_security],key=layout[Slot::matrix_key_entry];
        const auto open=layout[Slot::matrix_open_keyfile],generate=layout[Slot::matrix_generate_keyfile];
        const auto fec_channel=layout[Slot::matrix_fec_channel],observer=layout[Slot::matrix_observer_ratio];
        const auto key_status=layout[Slot::matrix_key_status],resume=layout[Slot::matrix_resume_key];
        const auto carrier_power=layout[Slot::matrix_carrier_power],carrier_ratio=layout[Slot::matrix_carrier_ratio];
        const auto carrier_call=layout[Slot::matrix_carrier_callsign];
        const auto aux_only=layout[Slot::matrix_aux_only],carrier_status=layout[Slot::matrix_carrier_status];
        check(carrier_power.y==carrier_ratio.y&&carrier_ratio.y==carrier_call.y&&
              carrier_call.y==aux_only.y&&aux_only.y==carrier_status.y&&
              carrier_power.x+carrier_power.w<carrier_ratio.x&&carrier_ratio.x+carrier_ratio.w<carrier_call.x&&
              carrier_call.x+carrier_call.w<aux_only.x&&
              aux_only.x+aux_only.w<carrier_status.x&&carrier_status.w>0&&
              carrier_power.y-label_height>=qr.y+qr.h&&carrier_power.y-label_height>=security.y+security.h,
              "Matrix carrier controls must share a row below the QR and key controls");
        const auto action=layout[Slot::matrix_run_operation];
        const auto cancel=layout[Slot::matrix_cancel],message=layout[Slot::matrix_message_editor];
        const auto transmit_noise=layout[Slot::matrix_transmit_noise];
        const auto modem=layout[Slot::fast_mode],header_status=layout[Slot::matrix_header_status];
        const auto preset=layout[Slot::matrix_link_preset];
        const auto operation_status=layout[Slot::matrix_operation_status];
        const auto signal_list=layout[Slot::matrix_signals],scope=layout[Slot::matrix_scope];
        const auto attach=layout[Slot::matrix_attach_file],use_text=layout[Slot::matrix_use_text_draft];
        const auto file_draft=layout[Slot::matrix_file_draft];
        const auto save=layout[Slot::matrix_save_file],remove=layout[Slot::matrix_delete_signal];
        const auto bits=layout[Slot::matrix_message_bits],use_bits=layout[Slot::matrix_use_bits_draft];
        const auto detail=layout[Slot::matrix_signal_detail];
        const auto previous_page=layout[Slot::matrix_previous_text_page],next_page=layout[Slot::matrix_next_text_page];
        check(attach.w>=96&&attach.h==compact_action_height&&attach.y==use_text.y&&
              file_draft.x>=message.x+100&&file_draft.y==attach.y&&file_draft.x+file_draft.w<attach.x&&
              attach.x+attach.w<use_text.x&&use_text.w>=90&&use_bits.w>=90&&
              use_text.x+use_text.w==message.x+message.w&&use_text.y+use_text.h==message.y&&
              bits.x+bits.w==use_bits.x+use_bits.w&&use_bits.y+use_bits.h==bits.y&&
              save.w>=96&&save.h==compact_action_height&&save.y==remove.y&&
              save.x>=signal_list.x+140&&save.x+save.w<remove.x&&
              remove.x+remove.w==signal_list.x+signal_list.w&&remove.y+remove.h==signal_list.y&&
              detail.y==signal_list.y&&detail.x>=signal_list.x+signal_list.w,
              "Matrix attachment actions must fit the existing editor and received-message headers");
        const auto toggle_text=layout[Slot::matrix_toggle_signal_text];
        check(toggle_text.x-detail.x>=140&&toggle_text.w>=48&&toggle_text.x+toggle_text.w<previous_page.x&&
              toggle_text.y==previous_page.y&&toggle_text.y+toggle_text.h==detail.y&&
              previous_page.w>=24&&next_page.w>=24&&
              previous_page.x+previous_page.w<next_page.x&&next_page.x+next_page.w==detail.x+detail.w&&
              previous_page.y==next_page.y&&previous_page.y+previous_page.h==detail.y&&
              next_page.y+next_page.h==detail.y,
              "Matrix text paging buttons must fit beside the details title");
        const auto waterfall=layout[Slot::matrix_waterfall],status=layout[Slot::matrix_status];
        const auto cpu=layout[Slot::matrix_cpu_activity],gpu=layout[Slot::matrix_gpu_activity];
        const auto volume=layout[Slot::matrix_volume];
        check(header_status.y==modem.y&&header_status.h==modem.h&&modem.x+modem.w<header_status.x&&
              header_status.x+header_status.w<layout[Slot::gpu].x&&
              (size.w<min_width||header_status.w>=236),
              "Matrix session status must fit between the modem and GPU controls");
        check(power.y==unit.y&&unit.y==loss.y&&loss.y==noise.y&&noise.y==margin_control.y&&
              power.x+power.w<unit.x&&unit.x+unit.w<loss.x&&loss.x+loss.w<noise.x&&
              noise.x+noise.w<margin_control.x&&margin_control.x+margin_control.w<link_status.x&&
              link_status.y>=power.y-label_height&&link_status.x+link_status.w<qr.x,
              "Matrix link assumptions must share the first compact Console row");
        check(baseband.y==shift.y&&shift.y==spread.y&&spread.y==rf_shift.y&&
              power.y+power.h<=baseband.y-label_height&&baseband.y+baseband.h<=security.y-label_height&&
              baseband.x+baseband.w<shift.x&&shift.x+shift.w<spread.x&&
              spread.x+spread.w<rf_shift.x&&rf_shift.x+rf_shift.w<qr.x,
              "Matrix oscillator and spread controls must share the second row above the key controls");
        check(rf_shift.y+rf_shift.h<=clock.y-label_height&&clock.y==region.y&&region.y==offset.y&&
              offset.y==audio.y&&clock.x+clock.w<region.x&&region.x+region.w<offset.x&&
              offset.x+offset.w<audio.x&&audio.x+audio.w<qr.x&&
              audio.y+audio.h<=security.y-label_height&&clock.w>=100&&audio.w>=100,
              "Matrix timing editors must share their own row clear of the QR and security controls");
        check(layout[Slot::matrix_link_environment]==Rect{}&&layout[Slot::matrix_link_rf_environment]==Rect{},
              "Matrix must reclaim the oscillator environment slots outside Developer mode");

        const DesktopLayout developer(size.w,size.h,true,false,true);
        const auto command=developer[Slot::matrix_link_command],load=developer[Slot::matrix_load_link_command];
        for(const auto* console:{&layout,&developer}) {
            const auto status=(*console)[Slot::matrix_link_status],last=(*console)[Slot::matrix_fhss_dwell];
            const auto side=(*console)[console==&layout?Slot::matrix_qr:Slot::matrix_link_command];
            check(status.w>=17*8&&status.h>=2*18&&status.y>=last.y-label_height&&
                  status.y+status.h==last.y+last.h&&last.x+last.w<status.x&&status.x+status.w<side.x,
                  "Matrix FEC channel warning must fit two lines between FHSS dwell and the side panel");
        }
        const auto dev_baseband=developer[Slot::matrix_link_baseband],dev_shift=developer[Slot::matrix_link_shift_oscillator];
        const auto baseband_env=developer[Slot::matrix_link_environment],rf_env=developer[Slot::matrix_link_rf_environment];
        const auto dev_spread=developer[Slot::matrix_link_spread],dev_rf_shift=developer[Slot::matrix_link_rf_shift];
        check(dev_baseband.y==baseband.y&&baseband_env.y==baseband.y&&dev_shift.y==baseband.y&&
              rf_env.y==baseband.y&&dev_spread.y==baseband.y&&dev_rf_shift.y==baseband.y&&
              dev_baseband.x+dev_baseband.w<baseband_env.x&&baseband_env.x+baseband_env.w<dev_shift.x&&
              dev_shift.x+dev_shift.w<rf_env.x&&rf_env.x+rf_env.w<dev_spread.x&&
              dev_spread.x+dev_spread.w<dev_rf_shift.x&&dev_rf_shift.x+dev_rf_shift.w<command.x&&
              baseband_env.w>=80&&rf_env.w>=80&&baseband.w>=dev_baseband.w&&shift.w>=dev_shift.w,
              "Matrix Developer oscillator environments must fit beside their corresponding references");
        check(developer[Slot::matrix_security]==security&&developer[Slot::matrix_waterfall]==waterfall,
              "Matrix Developer oscillator environments must fit without moving the key controls or plots");
        check(command.y==power.y&&command.y+command.h==audio.y+audio.h&&command.w>=150&&
              load.x>=command.x&&load.x+load.w==command.x+command.w&&load.y+load.h==command.y,
              "Matrix Developer mode must fit the command editor beside all three link rows");
        check(qr.w==qr.h&&qr.w>=110&&qr.y>=fast_page_top&&qr.x+qr.w==size.w-24&&
              qr.y+qr.h<=operation.y-label_height&&preset.y==brightness.y&&preset.h==brightness.h&&
              brightness.x+brightness.w<preset.x&&preset.x+preset.w==size.w-24&&
              preset.y+preset.h<=qr.y&&developer[Slot::matrix_link_preset]==preset&&
              layout[Slot::matrix_link_command]==Rect{}&&developer[Slot::matrix_qr]==Rect{}&&
              developer[Slot::matrix_qr_brightness]==Rect{},
              "Matrix QR brightness and preset must share the tab row above the larger square QR");
        check(security.y==key.y&&key.y==open.y&&open.y==generate.y&&generate.y==fec_channel.y&&fec_channel.y==resume.y&&
              observer.x==key_status.x&&observer.y+observer.h==key_status.y&&
              observer.y>=fec_channel.y-8&&key_status.y+key_status.h==fec_channel.y+fec_channel.h&&
              (size.w<min_width||observer.w>=176)&&
              security.x+security.w<key.x&&key.x+key.w<open.x&&open.x+open.w<generate.x&&
              generate.x+generate.w<fec_channel.x&&fec_channel.w>=96&&fec_channel.x+fec_channel.w<key_status.x&&
              key_status.x+key_status.w<resume.x&&observer.w<=key_status.w&&
              (size.w<min_width||key_status.w>=190)&&resume.x+resume.w<qr.x&&
              resume.y+resume.h<=operation.y-label_height,
              "Matrix Security and keyfile controls must share a Console row beside the QR");
        const auto lead_in=developer[Slot::matrix_preamble_repeats],workspace=developer[Slot::matrix_workspace];
        const auto dev_status=developer[Slot::matrix_operation_status];
        check(cancel.w>=160&&developer[Slot::matrix_cancel]==cancel&&
              transmit_noise.w>=112&&developer[Slot::matrix_transmit_noise]==transmit_noise,
              "Matrix Cancel and noise actions must fit in both Console layouts");
        check(operation.y==action.y&&action.y==cancel.y&&cancel.y==operation_status.y&&
              operation.x+operation.w<action.x&&action.x+action.w<cancel.x&&
              cancel.x+cancel.w<transmit_noise.x&&transmit_noise.x+transmit_noise.w<operation_status.x&&
              transmit_noise.y==cancel.y&&dev_status.x==operation_status.x&&
              layout[Slot::matrix_preamble_repeats]==Rect{}&&layout[Slot::matrix_workspace]==Rect{}&&
              lead_in.y==operation.y&&workspace.y==operation.y&&dev_status.x+dev_status.w<lead_in.x&&
              lead_in.x+lead_in.w<workspace.x&&workspace.x+workspace.w==size.w-24&&
              operation_status.w>=(size.w>=min_width?400:300)&&
              operation_status.x+operation_status.w==size.w-24&&
              operation.y<message.y&&message.y<signal_list.y&&signal_list.y<scope.y&&scope.y<waterfall.y,
              "Matrix operations, editor, received history and plots must remain in order");
        check(waterfall.h>=(size.h>=min_height?200:150)&&status.w>=300&&status.y==cpu.y&&cpu.y==gpu.y&&gpu.y==volume.y&&
              status.x+status.w<cpu.x&&cpu.x+cpu.w<gpu.x&&gpu.x+gpu.w<volume.x&&
              volume.w==96&&volume.x+volume.w==size.w-24&&volume.y+volume.h==size.h-16,
              "Matrix waterfall and bottom diagnostics must remain visible at supported sizes");
        const auto sub9=layout[Slot::matrix_sub9_suite_frame],stress=layout[Slot::matrix_clock_suite_frame];
        const auto hf=layout[Slot::matrix_hf_suite_frame];
        const auto stress_title=layout[Slot::matrix_clock_suite_title],settings=layout[Slot::matrix_clock_suite_settings];
        const auto run=layout[Slot::matrix_clock_suite_run];
        check(stress.x==margin&&stress.y==fast_page_top+6&&stress.y==sub9.y&&stress.x+stress.w<sub9.x&&
              contains(stress,stress_title)&&contains(stress,settings)&&contains(stress,run)&&
              contains(sub9,layout[Slot::matrix_sub9_suite_title])&&
              contains(sub9,layout[Slot::matrix_sub9_suite_settings])&&
              contains(sub9,layout[Slot::matrix_sub9_suite_all])&&
              contains(sub9,layout[Slot::matrix_sub9_suite_tcxo])&&
              contains(sub9,layout[Slot::matrix_sub9_suite_ocxo])&&
              stress_title.y+stress_title.h<=settings.y+2&&settings.y+settings.h<=run.y&&
              run.w>=250,"Clock sync stress must occupy the top left with Sub9 on its right");
        check(hf.x==stress.x&&hf.x+hf.w==sub9.x+sub9.w&&
              hf.y>std::max(stress.y+stress.h,sub9.y+sub9.h)&&hf.y+hf.h<layout[Slot::matrix_eme_suite_frame].y&&
              contains(hf,layout[Slot::matrix_hf_suite_ic7100])&&contains(hf,layout[Slot::matrix_hf_suite_crystal]),
              "The full-width HF group must fit between the top row and EME");
    }
}
}
int main() {
    try {
        established_default();maximized_geometry();legacy_compact_geometry();fast_responsive_geometry();
        document_widths();
        supported_sizes();
        hidden_scope_reclaims_space();
        force_transmit_reflows_heading();
        compact_link_header();
        adapter_helpers();
        relative_controls();
        declaration_identity();
        expanded_bitmaps();
        matrix_console_geometry();
        std::cout << "shared desktop layout passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
