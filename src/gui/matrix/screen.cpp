#include "screen.hpp"
#include <stdexcept>
#include <algorithm>
#include "../fhss_profile.hpp"
#include "datapump/matrix/fec_channel.hpp"
#include "datapump/matrix/message.hpp"

namespace datapump::gui::matrix_ui {
using namespace ui;

namespace {
constexpr auto noise_help="Send continuous random Matrix DATA with a temporary key until Stop noise or Cancel. "
                          "Helper and Aux only send the callsign with the public Amateur key, even in private mode.";
Control control(Kind kind, Field field, Command command, Bitmap bitmap,
                Page page, unsigned row, const char* label, const char* help = "") {
    Control result{kind, field, command, bitmap, page, row, label};
    result.scope = ScreenScope::matrix;
    result.help = help;
    if(kind==Kind::bitmap)result.unslotted_height=420;
    result.purpose = kind == Kind::action ? ControlPurpose::operation :
        kind == Kind::bitmap || kind == Kind::list ? ControlPurpose::presentation :
        ControlPurpose::operating_parameter;
    return result;
}

Control matrix_page(Kind kind, Field field, Command command, Page page,
                    unsigned row, const char* label, const char* help = "") {
    return control(kind, field, command, Bitmap::none, page, row, label, help);
}
Control simulation_diagnostic(Kind kind, Field field, unsigned row, const char* label, const char* help) {
    auto value=matrix_page(kind,field,Command::none,Page::matrix_simulation,row,label,help);
    value.developer_only=true;
    return value;
}
Control search_observation_control(Page page,unsigned row) {
    auto result=control(Kind::bitmap,Field::count,Command::none,Bitmap::matrix_search_observation,page,row,
                        "Raw acquisition aperture",
                        "Unconfirmed receiver search observation during acquisition.");
    result.unslotted_height=128;
    return result;
}
Control readout(Field field, const char* label, Page page, unsigned row) {
    auto value=matrix_page(Kind::text, field, Command::none, page, row, label);
    value.multiline=true;
    value.read_only=true;
    value.unslotted_height=108;
    value.purpose=ControlPurpose::presentation;
    return value;
}
Control radio_readout(Page page,unsigned row) {
    auto value=readout(Field::matrix_radio_readout,"PEP and radio drive estimate",page,row);
    value.unslotted_height=184;
    return value;
}
Control console_control(Kind kind,Field field,Command command,unsigned row,const char* label,
                        unsigned stretch=1,const char* help="") {
    auto value=matrix_page(kind,field,command,Page::console,row,label,help);
    value.stretch=stretch;
    return value;
}
Control console_plot(Bitmap bitmap,Slot slot,const char* label,const char* help) {
    auto value=control(Kind::bitmap,Field::count,Command::none,bitmap,Page::console,3,label,help);
    value.slot=slot;
    value.wheel_up=Command::matrix_previous;
    value.wheel_down=Command::matrix_next;
    value.ctrl_wheel_up=Command::matrix_zoom_in;
    value.ctrl_wheel_down=Command::matrix_zoom_out;
    return value;
}
Control console_readout(Field field,Slot slot,const char* label) {
    auto value=readout(field,label,Page::console,3);
    value.slot=slot;
    value.scrollable=true;
    return value;
}
Control console_message_editor(Field field,const char* label) {
    auto value=matrix_page(Kind::text,field,Command::none,Page::console,3,label);
    value.slot=field==Field::matrix_message_text?Slot::matrix_message_editor:Slot::matrix_message_bits;
    value.multiline=true;
    value.scrollable=true;
    value.tab_navigation=true;
    value.purpose=ControlPurpose::content;
    value.byte_limit=field==Field::matrix_message_text?datapump::matrix::private_text_limit:2048;
    if(field==Field::matrix_message_text)
        value.help="Editing selects the text draft. Public mode allows up to 64 bytes. Private mode supports longer text and a separate file draft.";
    return value;
}
Control console_signals() {
    auto value=matrix_page(Kind::list,Field::matrix_signals,Command::none,Page::console,3,"Received signals");
    value.slot=Slot::matrix_signals;
    value.help="Double-click a completed text message to copy its text. DATA shows elapsed time from first to last word, excluding closing quiet. @ marks the start of an Auxiliary observation in the capture.";
    value.activate_record=Command::copy_received_text;
    value.scrollable=true;
    value.follow_tail=true;
    value.reveal_selection=true;
    value.list_row_height=32;
    value.empty_text="No received signals yet";
    return value;
}
Control console_header_action(Command command,Slot slot,const char* label,const char* help,unsigned instance=0) {
    auto value=matrix_page(Kind::action,Field::count,command,Page::console,3,label,help);
    value.slot=slot;
    value.instance=instance;
    value.font_size=12;
    return value;
}
Control console_bottom_control(Kind kind,Field field,Command command,Slot slot,const char* label,
                               const char* help="") {
    auto value=matrix_page(kind,field,command,Page::console,3,label,help);
    value.slot=slot;
    value.open_upward=kind==Kind::choice;
    return value;
}
Control suite_panel_control(Slot panel,Kind kind,Slot slot,Command command,const char* label,const char* help="") {
    auto value=matrix_page(kind,Field::count,command,Page::matrix_test_suite,0,label,help);
    value.slot=slot;
    value.panel=panel;
    if(kind==Kind::label) {
        value.purpose=ControlPurpose::presentation;
        value.instance=static_cast<unsigned>(slot);
    }
    return value;
}
Control false_suite_action(Slot slot,Command command,const char* label,
                           const char* help="Run the background-noise and wrong-key cases for this preset.") {
    auto value=suite_panel_control(Slot::matrix_false_suite_frame,Kind::action,slot,command,label,help);
    value.font_size=12;
    return value;
}
Control suite_action(Slot slot,Command command,const char* label,const char* help="") {
    auto value=matrix_page(Kind::action,Field::count,command,Page::matrix_test_suite,0,label,help);
    value.slot=slot;
    return value;
}
Control suite_choice(Slot slot,Field field,const char* label,const char* help) {
    auto value=matrix_page(Kind::choice,field,Command::none,Page::matrix_test_suite,0,label,help);
    value.slot=slot;
    value.open_upward=true;
    return value;
}
Control suite_overlap(Slot slot,Field field,const char* label) {
    return suite_choice(slot,field,label,
        "Set wrong-key power relative to the intended signal. Skip omits the run. No overlap tests the intended signal alone. False Admissions ignores these settings.");
}
Control suite_carrier(Slot slot,Field field,const char* label) {
    return suite_choice(slot,field,label,
        "Helper power includes DATA. Aux only keeps DATA and sends the beacon without pilots. "
        "None keeps DATA alone. False Admissions ignores this setting.");
}
Control suite_activity(Slot slot,Bitmap bitmap,const char* label,const char* help) {
    auto value=control(Kind::bitmap,Field::count,Command::none,bitmap,Page::matrix_test_suite,0,label,help);
    value.slot=slot;
    value.unslotted_height=unslotted_height;
    value.hide_label=true;
    value.bitmap_caption=BitmapCaption::overlay_error;
    return value;
}
}
bool satellite_field(Field field) {
    return field==Field::satellite_tx_status||(field>=Field::satellite_operation&&field<=Field::satellite_orbit)||
           field==Field::satellite_rx_trim||field==Field::satellite_tx_trim||field==Field::satellite_trim_target||
           field==Field::satellite_peer_gain||field==Field::satellite_calibration_status||
           field==Field::satellite_shared_cn0||field==Field::satellite_indoor_loss||field==Field::satellite_relay_gaps||
           field==Field::satellite_pass_use||field==Field::satellite_tx_plan||field==Field::satellite_queued_message;
}
bool owns(Field field) {
    return satellite_field(field)||field==Field::matrix_mfsk_message_words||
           field==Field::matrix_record_pass||field==Field::matrix_record_tx||field==Field::matrix_recording_status||
           (field>=Field::matrix_source&&field<=Field::matrix_processing)||
           (field>=Field::matrix_decision&&field<=Field::matrix_operation_status)||field==Field::matrix_volume||
           field==Field::matrix_suite_status||field==Field::matrix_suite_results||field==Field::matrix_suite_test_to_fail||
           field==Field::matrix_suite_ssb_filter||
           (field>=Field::matrix_suite_overlap_1&&field<=Field::matrix_suite_overlap_3)||
           (field>=Field::matrix_suite_fhss_4&&field<=Field::matrix_suite_loss_6)||
           (field>=Field::matrix_suite_carrier_1&&field<=Field::matrix_suite_loss_7)||
           (field>=Field::matrix_suite_interference_8&&field<=Field::matrix_suite_interference_family)||
           field==Field::matrix_qr_brightness||field==Field::matrix_link_tuned_rf_error||
           field==Field::matrix_link_if_frequency||field==Field::matrix_link_if_oscillator||
           field==Field::matrix_link_capture||field==Field::matrix_preamble_repeats||
           field==Field::matrix_header_status||field==Field::matrix_link_preset||field==Field::matrix_link_doppler||
           field==Field::matrix_fec_channel||
           (field>=Field::matrix_carrier_power&&field<=Field::matrix_carrier_status)||
           (field>=Field::matrix_fhss&&field<=Field::matrix_fhss_status)||
           (field>=Field::matrix_clock_accuracy&&field<=Field::matrix_audio_error);
}
bool owns(Command command) {
    return command==Command::satellite_apply_tx||command==Command::satellite_pick_tx||command==Command::satellite_pick_rx||command==Command::satellite_apply_rx||command==Command::satellite_follow||
           command==Command::satellite_listen||command==Command::satellite_schedule||command==Command::satellite_show_pass||command==Command::satellite_show_model||
           command==Command::satellite_show_calibration||command==Command::satellite_reset_calibration||
           (command>=Command::satellite_set_site&&command<=Command::satellite_save)||
           (command >= Command::matrix_start && command <= Command::matrix_next)||
           (command >= Command::matrix_delete_signal && command <= Command::matrix_use_bits_draft)||
           command==Command::matrix_attach_file||command==Command::matrix_save_file||command==Command::matrix_file_draft||
           command==Command::matrix_toggle_signal_text||command==Command::matrix_previous_text_page||command==Command::matrix_next_text_page||
           command==Command::matrix_load_link_command||
           command==Command::matrix_run_operation||
           command==Command::matrix_transmit_noise||command==Command::matrix_replay_pass||
           command==Command::matrix_fhss_apply||command==Command::matrix_run_clock_suite||
           command==Command::matrix_zoom_in||command==Command::matrix_zoom_out||
           command==Command::matrix_run_suite||command==Command::matrix_cancel_suite||
           command==Command::matrix_run_hf_suite||command==Command::matrix_run_all_suites||
           command==Command::matrix_run_hf_mediocre_suite||command==Command::matrix_run_hf_crystal_suite||
           (command>=Command::matrix_run_hf_all_suites&&command<=Command::matrix_run_eme_ocxo_suite)||
           (command>=Command::matrix_run_acoustic_suite&&command<=Command::matrix_run_vhf_uhf_all_suites)||
           (command>=Command::matrix_run_false_hf&&command<=Command::matrix_run_false_all_suites);
}

std::array<Control,2> satellite_view_choices() {
    auto choice=[](Field f,const char* label,const char* help) {
        Control c{Kind::choice,f};
        c.label=label;c.help=help;c.scope=ScreenScope::matrix;
        c.hide_label=true;c.font_size=12;c.purpose=ControlPurpose::presentation;
        return c;
    };
    return {
        choice(Field::satellite_projection,"Map view",
            "Show the world, globe, local sky or a satellite footprint with the chosen compass bearing up. Click a satellite to toggle it."),
        choice(Field::satellite_rotation,"Rotation",
            "Rotate the globe or sky in steps or by dragging. Sky bearings are from Self.")
    };
}

// Reserve room for the selection brackets even on the narrowest Matrix page.
// Keep the boundaries fixed when changing the active pane.
Rect satellite_tab_cell(Command command,bool developer) {
    switch(command) {
    case Command::satellite_show_pass:return {734,373,developer?166:466,28};
    case Command::satellite_show_model:return {900,373,150,28};
    case Command::satellite_show_calibration:return {1050,373,150,28};
    default:return {};
    }
}

namespace {
void add_satellite_screen(std::vector<Control>& controls) {
    using F=Field;
    using C=Command;
    constexpr auto page=Page::matrix_satellite;
    // The three top columns hold the map, the mode list and the station.
    // The lower-right tabs share one rectangle without moving the modem.
    auto add=[&](Control c,Rect r) {
        c.page=page;c.slot=Slot::none;c.page_cell=r;c.row=r.y;
        c.persistent=false;c.unslotted_height=r.h;
        controls.push_back(c);
    };
    auto setting=[&](Kind kind,F f,Rect r,const char* label,const char* help="") {
        auto c=matrix_page(kind,f,C::none,page,0,label,help);
        if(kind==Kind::text)c.byte_limit=32;
        add(c,r);
    };
    auto button=[&](C command,Rect r,const char* label,const char* help) {
        auto c=matrix_page(Kind::action,F::count,command,page,0,label,help);
        c.developer_only=satellite_developer_action(command);
        add(c,r);
    };
    auto tab=[&](C command,const char* label,const char* help) {
        button(command,satellite_tab_cell(command,true),label,help);
        controls.back().font_size=12;
    };
    // Copy the Console declaration, including the same limits, shortcuts,
    // selection and scroll behavior. Only placement and page differ.
    auto shared=[&](F f,C cmd,Rect cell) {
        const auto it=std::ranges::find_if(controls,[&](const auto& c) {
            return c.page==Page::console&&c.field==f&&c.command==cmd;
        });
        if(it==controls.end())throw std::logic_error("Missing Matrix transfer control");
        auto copy=*it;
        if(cmd==C::matrix_run_operation)
            copy.help="Switch to Track Matrix and send once on a fitting pass, now or later. Auto PTT keys the IC-7100 for a live message. Supervise the radio. Cancel disarms. Run simulation uses the virtual radio only.";
        if(f==F::matrix_key)copy.label="Key entry";
        if(f==F::matrix_source)copy.label="Matrix audio";
        if(f==F::matrix_fec_channel)copy.label="FEC channels";
        if(f==F::matrix_source||f==F::matrix_security||f==F::matrix_key||
           f==F::matrix_fec_channel||cmd==C::matrix_run_operation)copy.font_size=12;
        if(f==F::matrix_signal_detail)copy.label="Received text / details";
        add(copy,cell);
    };
    auto action=[&](C cmd,int x,int y,int width) {shared(F::count,cmd,{x,y,width,28});};
    auto input=[&](F field,int x,int width) {shared(field,C::none,{x,373,width,28});};

    setting(Kind::choice,F::satellite_operation,{0,22,146,28},"Operation",
        "Track Matrix protects Auto reception and scheduled TX, scanning enabled LEOs in spare time. Maintain orbits dedicates live USB reception to prediction updates. Listen only surveys FT4/FT8. Search sweeps the bands. Beacon follows a direct reference.");
    setting(Kind::choice,F::satellite_target,{146,22,225,28},"Target",
        "Auto rotates through enabled LEO modes. Select a GEO target explicitly for an attended contact in current coverage.");
    setting(Kind::text,F::satellite_serial,{371,22,224,28},"USB port",
        "On Linux, leave blank for one IC-7100 or enter its A port such as /dev/ttyUSB0. On Windows, enter e.g. COM4 and select radio audio. Disable RTS/DTR keying. Select Apply radio.");
    setting(Kind::choice,F::satellite_power,{595,22,105,28},"TX power",
        "Auto follows uplink elevation on linear LEO passes. FM Auto uses 50 W. Auto percentages scale PEP before hardware limits. Fixed watts are station PEP. Verify actual output, attenuation below 1% and antenna gain. GEO uses fixed power.");
    setting(Kind::choice,F::satellite_margin,{700,22,97,28},"Margin",
        "Required additional link margin for Matrix planning while tracking.");
    setting(Kind::choice,F::satellite_noise,{797,22,113,28},"RX noise",
        "Ground receive noise scenario for planning and synthetic audio. No change to radio hardware or gain.");
    setting(Kind::choice,F::satellite_health,{910,22,146,28},"Spacecraft",
        "Simulation only. Reference keeps basic service and eclipse limits. Variable adds loading, fades and drift. SO-50 models vertical antennas, rotation and interruptions. Stressed halves its nominal 250 mW and tests slower rotation. None predicts actual availability.");
    auto clocks=matrix_page(Kind::label,F::satellite_utc,C::none,page,0,"",
        "Station time now and at the last completed simulation step. See Pass and radio for the UTC offset or fallback.");
    clocks.purpose=ControlPurpose::presentation;clocks.font_size=12;
    add(clocks,{0,52,443,22});
    auto orbit=matrix_page(Kind::choice,F::satellite_orbit,C::none,page,0,"Orbit",
        "LEO only uses moving passes. GEO only requires an explicit target and a current path. For QO-100, monitor your downlink in full duplex and keep it below beacon level. No unattended operation.");
    orbit.hide_label=true;
    add(orbit,{445,51,97,24});
    auto bands=matrix_page(Kind::choice,F::satellite_bands,C::none,page,0,"Frequency range",
        "Filters nominal satellite RF pairs for planning and coverage. HF/VHF/UHF includes general coverage below 1 GHz. Doppler, SSB offsets and converter dials follow the radio’s actual response. Passive listening is independent.");
    bands.hide_label=true;bands.font_size=12;
    add(bands,{544,51,160,24});
    auto filter=matrix_page(Kind::choice,F::satellite_map_filter,C::none,page,0,"Satellites on map",
        "Show linear SSB transponders or include receive-only targets. Listening and target selection stay unchanged.");
    filter.hide_label=true;filter.font_size=12;
    add(filter,{706,51,117,24});
    auto callers=matrix_page(Kind::choice,F::satellite_ft4_callers,C::none,page,0,"Simulated FT4 callers",
        "Simulation only. The 4 W option fixes simulated remote station EIRP for LEO FT4. Other choices model mixed, reference, recording-based or strong callers. No effect on live reception or Matrix link planning.");
    callers.hide_label=true;callers.font_size=12;
    add(callers,{825,51,124,24});
    button(C::satellite_full_map,{0,76,380,25},"Full Map and Coordinates",
        "Set either station by map, preset or coordinates and choose radii. Back or Escape returns here.");
    button(C::satellite_schedule,{380,76,165,25},"Schedule TX",
        "In Live Track Matrix, reserve a LEO broadcast with at least 30 seconds to prepare. Other can rule out a pass without moving its broadcast. Stay on Satellite and supervise. Cancel disarms. For an attended GEO contact use Transmit now.");
    auto clock=matrix_page(Kind::label,F::count,C::none,page,0,"Auto clock",satellite_clock_help);
    clock.purpose=ControlPurpose::presentation;clock.font_size=12;
    add(clock,{0,102,130,22});
    auto clock_status=matrix_page(Kind::label,F::satellite_clock_status,C::none,page,0,"",satellite_clock_help);
    clock_status.purpose=ControlPurpose::presentation;clock_status.font_size=12;
    add(clock_status,{130,102,415,22});
    auto map=control(Kind::bitmap,F::count,C::none,Bitmap::matrix_satellite_map,page,0,
        "Future tracks, Matrix FSK range and QO-100 footprint",
        "LEO rings show nominal Matrix FSK range for two stations like yours. QO-100 shows the geometric footprint above 5° elevation when GEO is selected. The violet RX circle is a separate scheduling target. Click to toggle a satellite. Open Full Map and Coordinates to place either station.");
    map.pointer_coordinates=map.wide_bitmap=map.hide_label=true;
    add(map,{0,125,545,151});
    auto history=matrix_page(Kind::scrollbar,F::satellite_history,C::none,page,0,"Map time",
        "Drag to preview the next 24 hours or revisit history. Release to follow the virtual clock, or play at 1× with a physical radio. Follow receiver returns to the receiver clock.");
    history.purpose=ControlPurpose::presentation;history.horizontal_scrollbar=true;
    history.wheel_step=60;
    add(history,{0,278,545,22});
    auto [projection,rotate]=satellite_view_choices();
    add(projection,{0,302,144,22});
    add(rotate,{144,302,143,22});
    button(C::satellite_follow,{287,302,178,22},"Follow receiver",
        "Return to the current live or processed simulation time.");
    auto list=matrix_page(Kind::list,F::satellite_list,C::none,page,0,"Click to enable or disable a mode",
        "FT rates popularity from public activity (Dec 2026). N/A means no applicable FT path. R is the optimistic outer FSK reach in km for equal stations. Reception can fail inside the ring, especially near zenith with vertical antennas. The GEO map shows visibility above 5° even without an equipped station. No FSK fit means no reference link with these settings. X none, yellow + power or partial CW, green + FT4/8 or matched CW ID in 24 h. High counts to a local peak. Orb ~ estimates raw RX Doppler sensitivity from element age, archived comparisons where supported and recent local disagreement. Fit compares raw and corrected predictions. 10b runs through the last DATA word, including any acquisition repeats. Five quiet slots follow off air. Negative dB estimates the downlink sensitivity shortfall.");
    list.scrollable=true;list.list_row_height=34;list.hide_label=true;
    add(list,{545,76,408,248});
    setting(Kind::text,F::satellite_offset,{953,76,247,28},"Uplink Δ Hz",
        "Auto selects a rendezvous frequency for each satellite. Enter an offset in Hz from the uplink passband center, or 0 for the center. Tuning changes physical placement only. Keep the signal inside the other station's search range.");
    setting(Kind::text,F::satellite_rx_lo,{953,123,123,28},"QO RX LO Hz",
        "Actual low-side downconverter LO in Hz. A 9.75 GHz LNB gives about 740 MHz IF. Check that your receiver or second converter covers it.");
    setting(Kind::text,F::satellite_tx_lo,{1076,123,124,28},"QO TX LO Hz",
        "Actual low-side upconverter LO in Hz. The radio supplies IF to the converter. Set the measured converter and antenna gain in Pass and radio.");
    setting(Kind::choice,F::satellite_trim_target,{814,426,386,28},"Satellite calibration",
        "Choose a satellite to inspect its optional manual frequency corrections.");
    setting(Kind::text,F::satellite_rx_trim,{814,473,193,28},"RX Hz",
        "Auto uses the satellite's learned or initial correction. Enter a measured correction and Apply radio to override it.");
    setting(Kind::text,F::satellite_tx_trim,{1007,473,193,28},"TX Hz",
        "Optional signed uplink correction. Apply radio to use it. This does not change the receive correction.");
    button(C::satellite_reset_calibration,{814,520,193,28},"Reset to Auto",
        "Restore automatic receive correction and zero transmit correction for the selected satellite.");
    auto calibration=readout(F::satellite_calibration_status,"Calibration",page,0);
    calibration.scrollable=true;calibration.hide_label=true;
    add(calibration,{814,567,386,116});
    setting(Kind::choice,F::satellite_peer_gain,{953,123,247,28},"Peer RX gain",
        "LEO broadcast estimate and Other check. Same follows the local antenna setting. Auto models a 0 dBi vertical with 3 dB installation loss and up to 12 dB more near zenith. Numeric values are known net gains in dBi, including 0. Local listening, TX and the equal-station map keep the local setting.");
    setting(Kind::choice,F::satellite_speed,{953,217,247,28},"Sim speed",
        "Target speed of the satellite clock. Listening advances only as fast as the receiver can process the audio.");
    setting(Kind::choice,F::satellite_ptt,{953,264,247,28},"PTT",
        "Live IC-7100 only. Auto keys for messages, including future passes. Noise needs manual PTT. Manual waits for you on every transmission. CI-V also keys for noise. Supervise the radio. Leaving Satellite stops controlled TX.");
    setting(Kind::choice,F::satellite_courtesy,{953,170,247,28},"Average power courtesy",
        "Auto (Avoid Fragile) skips possible AO-7 uplink overlaps and uses 20% average power only when targeting FO-29. Auto uses 20% for possible AO-7, AO-73 or FO-29 overlaps. FM stays at full envelope.");
    controls.back().developer_only=true;
    button(C::satellite_set_site,{953,297,123,28},"Apply radio",
        "Apply USB port, converter and offset. Apply + PEP also confirms the entered full-scale reference at this verified radio power.");
    button(C::satellite_listen,{1076,297,124,28},"Listen only",
        "Listen for FT4, FT8 and spectrum activity on a diagnostic downlink. Simulation uses generated audio. Stop returns to Map only.");
    auto plan=matrix_page(Kind::label,F::satellite_tx_plan,C::none,page,0,"",
        "Planned start and duration in station time. Simulation follows its own clock. Pass and radio shows the LEO coverage estimate. The planner tries half of each 5° footprint, then smaller areas or a Self return. Other can skip the resulting pass but cannot choose a fallback.");
    plan.purpose=ControlPurpose::presentation;plan.font_size=12;
    add(plan,{0,326,953,22});
    shared(F::matrix_operation_status,C::none,{953,326,247,22});

    input(F::matrix_source,0,123);
    input(F::matrix_security,123,147);
    input(F::matrix_key,270,157);
    input(F::matrix_fec_channel,427,104);
    action(C::matrix_run_operation,531,373,124);
    action(C::matrix_cancel,655,373,79);
    tab(C::satellite_show_pass,"Pass and radio","Show pass, tuning and link settings.");
    tab(C::satellite_show_model,"Relay model","Compare simulated relay gain, receiver noise, shared power and loading.");
    tab(C::satellite_show_calibration,"Calibration",
        "Optional manual frequency calibration. Automatic acquisition is used by default.");

    constexpr Rect message_area{0,426,309,94};
    add(console_message_editor(F::matrix_message_text,"Send text"),message_area);
    auto queued=readout(F::satellite_queued_message,"Scheduled message",page,0);
    queued.scrollable=true;
    queued.help="Read-only copy of the queued message or file details. Cancel to edit before transmission.";
    add(queued,message_area);
    add(console_signals(),{309,426,226,94});
    shared(F::matrix_signal_detail,C::none,{535,426,279,94});
    action(C::matrix_use_text_draft,0,527,98);
    action(C::matrix_attach_file,98,527,110);
    action(C::matrix_file_draft,208,527,108);
    action(C::matrix_save_file,316,527,99);
    action(C::matrix_delete_signal,415,527,138);
    action(C::matrix_toggle_signal_text,553,527,55);
    action(C::matrix_previous_text_page,608,527,31);
    action(C::matrix_next_text_page,639,527,31);
    action(C::matrix_transmit_noise,674,527,140);
    add(console_plot(Bitmap::matrix_waterfall,Slot::none,"Detector waterfall",
        "Survey rows show receiver audio. A horizontal line separates retunes. Matrix history supports wheel scrolling and Ctrl+wheel zoom."),{0,580,814,76});
    shared(F::matrix_console_status,C::none,{0,661,1200,25});
    // Keep the full clickable row inside the minimum-height Satellite page.
    setting(Kind::toggle,F::matrix_record_pass,{0,690,140,24},"Record pass",
        "Record the current or next public Satellite receive session once. Uncheck to finish while reception continues. Saves up to 30 minutes of raw audio (346 MB), UTC, tuning and numeric outcomes in a private directory.");
    setting(Kind::toggle,F::matrix_record_tx,{140,690,125,24},"Log TX",
        "Save timing, power settings and raw meter replies for the first leg of the next public scheduled transmission. No audio, message, key or device identifiers. See Pass and radio for the result. Independent of Record pass.");
    auto recording=readout(F::matrix_recording_status,"Recording",page,0);
    recording.hide_label=true;recording.unslotted_height=22;recording.font_size=12;
    add(recording,{405,690,795,24});
    button(C::matrix_replay_pass,{265,690,140,24},"Replay pass",
        "Open capture.tsv from a saved public Matrix satellite recording and decode its audio offline. "
        "The recording supplies sample timing and public waveform geometry. Receiver decisions are recomputed. "
        "Choose Live receive to return to the station after replay.");

    auto status=readout(F::satellite_status,"Pass and radio",page,0);
    status.scrollable=true;status.hide_label=true;
    add(status,{814,411,386,219});
    setting(Kind::choice,F::satellite_relay_gain,{814,426,193,28},"Relay gain model",
        "Simulation only. Numeric choices change gain at fixed radio drive. Idle noise is nominal amplified passband noise relative to reference shared output before loading. These options are conditional across spacecraft, unmeasured and unguaranteed.");
    setting(Kind::choice,F::satellite_relay_noise,{1007,426,193,28},"Satellite RX noise",
        "Simulation only. Scale effective spacecraft receiver noise temperature. This also changes forwarded passband noise.");
    setting(Kind::choice,F::satellite_relay_output,{814,473,193,28},"Shared RF available",
        "Simulation only. Scale the RF output available from the selected spacecraft health scenario. Individual carriers share this physical limit.");
    setting(Kind::choice,F::satellite_relay_load,{1007,473,193,28},"Other users' demand",
        "Simulation only. Auto uses the traffic and health scenario. A percentage fixes the other users' requested output relative to the design total before compression.");
    setting(Kind::choice,F::satellite_ft_uplink,{814,520,193,28},"FT caller uplink",
        "Simulation only. Compare the usual mixture with full Doppler compensation, a fixed ground frequency or a new setting every 30 seconds. The receiver must infer the caller’s behavior from audio.");
    setting(Kind::choice,F::satellite_orbit_scenario,{1007,520,193,28},"Simulated orbit",
        "Simulate an earlier or later LEO pass as the elements age. These stress cases use the TLE’s mean motion derivative for scale. The receiver still has to learn from audio. No live changes.");
    // Operational choices stay available below either Pass and radio or Relay model.
    setting(Kind::choice,F::satellite_qo_reference,{814,655,160,28},"QO reference",
        "Model only assumes combined ±100 Hz and 0.5 Hz/s. Verified choices require measured end-to-end bounds including the LNB and upconverter. Monitor your own downlink in live operation. Unverified leaves the Matrix link unqualified.");
    setting(Kind::choice,F::satellite_qo_tx_gain,{974,655,113,28},"QO TX net dB",
        "Same uses the radio bar gain or 0 dB for Auto. The LEO vertical model is off. Override with measured total microwave EIRP gain relative to radio PEP, including converter, amplifier, feeder and antenna. Verify actual output before transmitting.");
    setting(Kind::choice,F::satellite_qo_rx_gain,{1087,655,113,28},"QO RX dBi",
        "Same uses the radio bar gain or 0 dBi for Auto. The LEO vertical model is off. Override with net receiving antenna gain in dBi after feeder losses for QO-100 planning and simulated reception.");
    setting(Kind::choice,F::satellite_shared_cn0,{814,655,104,28},"Shared C/N₀",
        "Match C/N₀, Margin, Pass use and satellite at both stations. Auto uses public word durations for extended passes and the broadcast estimate for Shortest. The physical link must still support the selected profile.");
    controls.back().developer_only=true;
    setting(Kind::choice,F::satellite_indoor_loss,{918,655,92,28},"Indoor loss",
        "Additional downlink loss in dB for the LEO broadcast estimate and any Other check. Allow for walls or obstructions. Keep Margin for remaining uncertainty. Avoid counting the same loss in Peer RX gain. Local listening and map rings are unchanged.");
    setting(Kind::choice,F::satellite_relay_gaps,{1010,655,85,28},"Relay gaps",
        "Match this choice at both stations. Auto uses the TO-108 cycle, a 10 s RS-44 design gap and a 1 s AO-73 design gap. Off removes the planning reserve while simulation retains physical effects. A selected gap retains the TO-108 cycle.");
    controls.back().developer_only=true;
    setting(Kind::choice,F::satellite_pass_use,{1095,655,105,28},"Pass use",
        "Auto targets half a typical LEO pass for scheduled DATA and searches the satellite’s matching word durations on RX. Match satellite, gaps, C/N₀ and Margin at both ends. Relay gaps Off makes Auto use Shortest. A number sets a minimum per 10-bit word on TX and RX.");
    controls.back().developer_only=true;
    for(auto& c:std::span(controls).last(4))c.font_size=12;
    auto relay=readout(F::satellite_relay_status,"Relay model",page,0);
    relay.scrollable=true;relay.hide_label=true;
    add(relay,{814,557,386,73});
}
}

const std::vector<Control>& screen() {
    static const auto controls=[] {
        std::vector<Control> result{
        [] {auto c=matrix_page(Kind::text,Field::matrix_radio_fsk,Command::none,Page::console,0,"TX power",
                    "Declared transmitter FSK power in the selected unit. The link estimate uses this power before the declared path loss.");
            c.slot=Slot::matrix_link_power;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_radio_fsk_unit,Command::none,Page::console,0,"Unit");
            c.slot=Slot::matrix_link_power_unit;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_link_loss,Command::none,Page::console,0,"Loss (dB)",
                    "Declared path loss from the transmitter to the receiver.");
            c.slot=Slot::matrix_link_loss;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_link_noise,Command::none,Page::console,0,"Noise (dBm/Hz)",
                    "Enter noise density at the same receiver input as the signal after path loss. Include site and receiver noise. "
                    "For total noise measured in dBm over a noise bandwidth of B Hz, subtract 10 log10(B).");
            c.slot=Slot::matrix_link_noise;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_link_reserve,Command::none,Page::console,0,"Margin (dB)",
                    "Requested margin above the current provisional receiver requirement. A calculation is not a delivery guarantee.");
            c.slot=Slot::matrix_link_margin;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_link_carrier,Command::none,Page::console,0,"Carrier frequency",
                    "Auto uses the configured audio center plus the RF shift. An explicit frequency is the absolute carrier, including the RF shift. Enter Hz or a frequency with units.");
            c.slot=Slot::matrix_link_carrier;c.byte_limit=64;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_fhss,Command::none,Page::console,0,"FHSS",
                    "Below 800 MHz Fake: EU and Fake: FCC use the same RF channels. "
                    "For Fake: List, enter at least two RF shifts on Matrix FHSS and choose Apply list. "
                    "These schedules illustrate hopping without retuning hardware.");
            c.slot=Slot::matrix_fhss;c.open_upward=true;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_fhss_dwell,Command::none,Page::console,0,"FHSS dwell",
                    "Auto uses 0.4 s at 800 MHz and above. Below 800 MHz it prefers a dwell that splits DATA and reaches Observer/RX above 1×. Otherwise it minimizes average word duration. DATA words can share a dwell or span several dwells.");
            c.slot=Slot::matrix_fhss_dwell;c.open_upward=true;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_link_environment,Command::none,Page::console,1,"Baseband env.",
                    "Selects the baseband clock's operating conditions. Auto models ordinary indoor operation. An independent RF reference uses the same conditions unless an RF environment is selected separately.");
            c.slot=Slot::matrix_link_environment;c.developer_only=true;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_link_rf_environment,Command::none,Page::console,1,"RF env.",
                    "Selects separate operating conditions for an independent RF reference. A shared RF reference follows the baseband clock and its environment.");
            c.slot=Slot::matrix_link_rf_environment;c.developer_only=true;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_link_spread,Command::none,Page::console,1,"Doppler / delay",
                    "Uses the Fast Modem spread declarations. Auto chooses an FSK rate and spacing that fit the declared Doppler and delay.");
            c.slot=Slot::matrix_link_spread;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_link_doppler,Command::none,Page::console,1,"Fixed Doppler",
                    "Calculates a fixed adjustment for the external RF shift oscillator. Positive velocity means receding and lowers the frequency magnitude. "
                    "Inactive at zero RF shift and for Sub9. The link estimate shows the adjusted oscillator setting.");
            c.slot=Slot::matrix_link_doppler;c.byte_limit=128;return c;}(),
        [] {auto c=matrix_page(Kind::label,Field::matrix_link_status,Command::none,Page::console,0,"",
                    "Matrix applies valid link settings automatically. The Matrix Modem tab shows the detailed estimate.");
            c.slot=Slot::matrix_link_status;c.font_size=12;c.purpose=ControlPurpose::presentation;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_clock_accuracy,Command::none,Page::console,2,"Clock sync",
                    "Station clock-error bound for the public arrival search. Enter ns/us/ms/s or select a preset. "
                    "Default resets all four timing settings. PC clock synchronization is independent of oscillator accuracy.");
            c.slot=Slot::matrix_clock_accuracy;c.byte_limit=128;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_clock_region,Command::none,Page::console,2,"Region",
                    "Total remaining propagation-delay search width centered on Offset. Both station clock-error bounds are added outside this region. "
                    "Enter ns/us/ms/s or select a preset. Default resets all four timing settings.");
            c.slot=Slot::matrix_clock_region;c.byte_limit=128;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_clock_offset,Command::none,Page::console,2,"Offset",
                    "Approximate fixed one-way path delay, or total Earth–Moon–Earth path delay. This does not set the PC clock. "
                    "Enter ns/us/ms/s or select a preset. Default resets all four timing settings.");
            c.slot=Slot::matrix_clock_offset;c.byte_limit=128;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_audio_error,Command::none,Page::console,2,"Audio error",
                    "Audio lag per station, zero to 60 seconds. Default allows 70 ms when timing is active. "
                    "Enter ns/us/ms/s or select a preset. Selecting Default resets all four timing settings.");
            c.slot=Slot::matrix_audio_error;c.byte_limit=128;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_link_command,Command::none,Page::console,0,"Link command",
                    "Copy the current command line, or paste a Matrix link command and select Load.");
            c.slot=Slot::matrix_link_command;c.multiline=true;c.scrollable=true;c.tab_navigation=true;
            c.byte_limit=fhss::matrix_command_byte_limit;c.font_size=12;c.developer_only=true;return c;}(),
        [] {auto c=console_header_action(Command::matrix_load_link_command,Slot::matrix_load_link_command,"Load",
                                        "Load a Matrix link configuration from the command box.");
            c.developer_only=true;return c;}(),
        [] {auto c=control(Kind::bitmap,Field::count,Command::none,Bitmap::matrix_qr,Page::console,0,"Message QR code",
                           "Optical preview of the outgoing message text. Click to expand.");
            c.slot=Slot::matrix_qr;c.hide_label=true;c.bitmap_caption=BitmapCaption::overlay_error;
            c.click=Command::toggle_qr_expanded;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_qr_brightness,Command::none,Page::console,0,
                              "QR brightness","Choose Normal for scanning, or reduce or turn off the optical preview.");
            c.slot=Slot::matrix_qr_brightness;c.persistent=true;c.hide_label=true;c.font_size=12;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_link_preset,Command::none,Page::console,0,
                              "Select preset","Load an operating preset into the Console link settings.");
            c.slot=Slot::matrix_link_preset;c.persistent=true;c.hide_label=true;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_security,Command::none,Page::console,2,"Security",
                    "Public Amateur uses a publicly known waveform key. Select Private keyfile to open a validated Data Pump keyfile.");
            c.slot=Slot::matrix_security;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_key,Command::none,Page::console,2,"Encryption key entry",
                    "Select the loaded key entry that addresses the Matrix waveform.");
            c.slot=Slot::matrix_key_entry;return c;}(),
        console_header_action(Command::open_keyfile,Slot::matrix_open_keyfile,"Open keyfile…",
                              "Open and validate a Data Pump keyfile.",1),
        console_header_action(Command::generate_keyfile,Slot::matrix_generate_keyfile,"Generate keyfile…",
                              "Generate a Data Pump keyfile at a new path and load its entries.",1),
        [] {auto c=matrix_page(Kind::text,Field::matrix_fec_channel,Command::none,Page::console,2,"FEC Channels",
                    "Select 0–10 or choose Suggest for a random number from 10000 to 99999. "
                    "Enter 1–5 lowercase letters (a–z) or 1–5 digits (0–9). Keep letters and digits separate. "
                    "Match the FEC channel at both stations. On satellites also match the spacecraft and Console or scheduled operation. On terrestrial links match the nominal frequency.\n\n"
                    "Beware this is not Spread-Spectrum, SNR will degrade far more rapidly with overlapping frequency use "
                    "due to competing FSK tones directly reducing quiet vs active tone energy and being indistinguishable "
                    "before error correction.");
            c.slot=Slot::matrix_fec_channel;c.byte_limit=datapump::matrix::FecChannel::max_length;return c;}(),
        [] {auto c=matrix_page(Kind::label,Field::matrix_key_status,Command::none,Page::console,2,"",
                    "Current keyfile, key generation status or keyfile error. The observer estimate appears above this line.");
            c.slot=Slot::matrix_key_status;c.font_size=12;c.purpose=ControlPurpose::presentation;return c;}(),
        [] {auto c=matrix_page(Kind::label,Field::matrix_observer_ratio,Command::none,Page::console,2,"",
                    "Modeled time to detect DATA activity divided by one mean scheduled 10-bit word. "
                    "A same-site observer knows onset, grid and noise, but no keyed tones or phases. "
                    "The chosen tone search or radiometer targets 90% detection and ≤1% false alarms across the bank at one "
                    "preselected time. The link plan also compares 100 possible onset/grid alignments. "
                    "Above 1× assumes continued DATA. Earlier detection is possible. "
                    "This does not measure decoder latency or the probability of remaining undetected. "
                    "Both key modes use the same estimate. "
                    "An observer using the public key can also run the Matrix decoder.");
            c.slot=Slot::matrix_observer_ratio;c.font_size=12;c.purpose=ControlPurpose::presentation;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_carrier_power,Command::none,Page::console,2,"Helper Carrier Power",
                    "Select the combined output power budget. The FSK power is reserved first and Helper uses the remaining budget.");
            c.slot=Slot::matrix_carrier_power;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_carrier_ratio,Command::none,Page::console,2,"Helper Carrier Ratio Limit",
                    "Cap the remaining Helper Carrier power relative to the FSK transmission power.");
            c.slot=Slot::matrix_carrier_ratio;return c;}(),
        [] {auto c=matrix_page(Kind::text,Field::matrix_carrier_callsign,Command::none,Page::console,2,"Helper Carrier Callsign",
                    "Enter up to 16 printable ASCII characters. Blank is allowed. The auxiliary repeats this record throughout transmission.");
            c.slot=Slot::matrix_carrier_callsign;c.byte_limit=16;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_aux_only,Command::none,Page::console,2,"Aux only",
                    "Suppress Helper pilots. The auxiliary power is additive to FSK, relative in dB or absolute in watts.");
            c.slot=Slot::matrix_aux_only;return c;}(),
        [] {auto c=matrix_page(Kind::label,Field::matrix_carrier_status,Command::none,Page::console,2,"",
                    "Effective Helper Carrier power and configuration status.");
            c.slot=Slot::matrix_carrier_status;c.font_size=12;c.purpose=ControlPurpose::presentation;return c;}(),
        console_header_action(Command::acknowledge_key_failure,Slot::matrix_resume_key,"Resume key",
                              "Acknowledge the keyfile failure and resume using the previously loaded key.",1),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_source,Command::none,Page::console,2,"Operation",
                        "Live audio pauses reception to transmit. Live duplex audio keeps receiving while sending. Use simultaneous input and output with enough isolation to avoid receiving your own signal.");
            c.slot=Slot::matrix_operation;return c;}(),
        [] {auto c=matrix_page(Kind::action,Field::count,Command::matrix_run_operation,Page::console,2,"Transmit");
            c.slot=Slot::matrix_run_operation;return c;}(),
        [] {auto c=matrix_page(Kind::action,Field::count,Command::matrix_cancel,Page::console,2,"Cancel");
            c.help="Cancel the active operation or skip the remaining TX quiet wait once its countdown ends.";
            c.slot=Slot::matrix_cancel;return c;}(),
        [] {auto c=matrix_page(Kind::action,Field::count,Command::matrix_transmit_noise,Page::console,2,"Transmit noise",noise_help);
            c.slot=Slot::matrix_transmit_noise;return c;}(),
        [] {auto c=matrix_page(Kind::choice,Field::matrix_preamble_repeats,Command::none,Page::console,2,
                    "Lead-in repeats","Auto adds the acquisition phrase when the link needs external tuning. Select Off or a repeat count to override it.");
            c.slot=Slot::matrix_preamble_repeats;c.developer_only=true;return c;}(),
        [] {auto c=matrix_page(Kind::label,Field::matrix_operation_status,Command::none,Page::console,2,"",
                    "Estimated durations and progress for transmit, simulation, and replay.");
            c.slot=Slot::matrix_operation_status;c.font_size=12;c.purpose=ControlPurpose::presentation;return c;}(),
        [] {auto value=matrix_page(Kind::choice,Field::matrix_workspace,Command::none,Page::console,2,
                    "DSP workspace","Share of available memory for the next receive session, simulation or test suite. Auto uses 75%. Browser builds use bounded WebAssembly heap headroom.");
            value.slot=Slot::matrix_workspace;value.developer_only=true;return value;}(),
        [] {auto value=matrix_page(Kind::toggle,Field::satellite_ft_intensive,Command::none,Page::console,0,"FT4/FT8 Intensive",
                    "Search retained audio and revisit adjacent satellite windows in Listen only. Shared with Legacy Modem. Matrix uses CPU for FT4/FT8 and reserves GPU capacity for Matrix FSK.");
            value.slot=Slot::ft_intensive;value.persistent=true;return value;}(),
        [] {auto value=matrix_page(Kind::toggle,Field::matrix_gpu,Command::none,Page::console,0,"GPU",
                    "Off assigns Matrix processing to CPU only. On enables continuously rebalanced CPU and GPU assignments, subject to the Compute choice. Satellite FT4/FT8 stays on CPU.");
            value.slot=Slot::gpu;value.persistent=true;return value;}(),
        [] {auto value=matrix_page(Kind::action,Field::count,Command::matrix_clear_received,Page::console,0,
                    "Clear received","Clear received messages, plots, queued receiver work and both modems' map spots. Reject pending satellite Auto clock timing. Keep outgoing drafts and scheduled transmissions.");
            value.slot=Slot::clear;value.persistent=true;return value;}(),
        console_message_editor(Field::matrix_message_text,"Message text"),
        console_header_action(Command::matrix_file_draft,Slot::matrix_file_draft,"Use file",
                              "Select the attached file for transmission, or remove it when selected."),
        console_header_action(Command::matrix_attach_file,Slot::matrix_attach_file,"Attach file…",
                              "Attaching a file requires a loaded private encryption key. Remove the current file before attaching another."),
        console_header_action(Command::matrix_use_text_draft,Slot::matrix_use_text_draft,"Use text",
                              "Select the saved text for transmission. A + marks the selected draft."),
        [] {auto value=console_message_editor(Field::matrix_message_bits,"Transmit bits");
            value.help="Edit these bits to send them directly in 10-bit words. An incomplete last word is padded with zeros. Spaces and line breaks can group bits.";
            return value;}(),
        console_header_action(Command::matrix_use_bits_draft,Slot::matrix_use_bits_draft,"Use bits",
                              "Select the saved raw bits for transmission. A + marks the selected draft."),
        console_signals(),
        console_header_action(Command::matrix_save_file,Slot::matrix_save_file,"Save file…",
                              "Restore the original file after its XZ check passes. Choose a new local destination."),
        console_header_action(Command::matrix_delete_signal,Slot::matrix_delete_signal,"Delete message",
                              "Delete the selected received message, including a provisional message."),
        [] {auto value=console_readout(Field::matrix_signal_detail,Slot::matrix_signal_detail,"Signal details");
            value.help="Text shows the possible message on its own. Info returns to receiver details and available exact bits.";
            return value;}(),
        console_header_action(Command::matrix_toggle_signal_text,Slot::matrix_toggle_signal_text,"Text",
                              "Switch between the received text and receiver details."),
        console_header_action(Command::matrix_previous_text_page,Slot::matrix_previous_text_page,"<",
                              "Show the previous page of the selected message text."),
        console_header_action(Command::matrix_next_text_page,Slot::matrix_next_text_page,">",
                              "Show the next page of the selected message text."),
        [] {auto value=console_plot(Bitmap::matrix_scope,Slot::matrix_scope,"Observed IQ trace",
                    "Captured I/Q or narrowband tone measurements. Long-hold excerpts are shown side by side when the elapsed-time scale is too wide. Ctrl+wheel zooms in or out. Live follow and normal zoom resume after three seconds.");
            value.hide_label=true;value.wide_bitmap=true;return value;}(),
        [] {auto value=matrix_page(Kind::choice,Field::matrix_scope_view,Command::none,Page::console,3,
                    "Scope view","Auto shows decoded tones within the receive window and captured I/Q while waiting for tones. The tone scope mixes observed samples to twice the profile's tone spacing and opens automatically during transmission.");
            value.slot=Slot::matrix_scope_view;value.font_size=12;return value;}(),
        console_plot(Bitmap::matrix_waterfall,Slot::matrix_waterfall,"Detector waterfall",
                     "Blue-to-white intensity for received FFT or detector evidence. Amber brackets mark tones beside their power bins."),
        [] {auto value=matrix_page(Kind::scrollbar,Field::matrix_history_scroll,Command::none,Page::console,3,
                    "Waterfall history","Click the down arrow to follow now. Scrolling to the bottom or leaving the scrollbar idle for three seconds also resumes follow.");
            value.slot=Slot::matrix_history_scroll;value.purpose=ControlPurpose::presentation;
            value.click=Command::matrix_follow;
            value.wheel_up=Command::matrix_previous;value.wheel_down=Command::matrix_next;return value;}(),
        console_readout(Field::matrix_decision,Slot::matrix_decision,"Receiver decision"),
        console_plot(Bitmap::matrix_detector_phase,Slot::matrix_phase,"Phase by tone",
                     "Raw or corrected detector phase for the selected receipt and track."),
        console_readout(Field::matrix_results,Slot::matrix_results,"Received words and closure"),
        console_bottom_control(Kind::choice,Field::matrix_view,Command::none,Slot::matrix_view,"Waterfall plane"),
        console_bottom_control(Kind::choice,Field::matrix_track,Command::none,Slot::matrix_track,"Track"),
        console_bottom_control(Kind::choice,Field::matrix_phase,Command::none,Slot::matrix_phase_reference,"Phase reference"),
        console_bottom_control(Kind::action,Field::count,Command::matrix_follow,Slot::matrix_follow,"Follow"),
        console_bottom_control(Kind::action,Field::count,Command::matrix_previous,Slot::matrix_previous,"Previous row"),
        console_bottom_control(Kind::action,Field::count,Command::matrix_next,Slot::matrix_next,"Next row"),
        console_bottom_control(Kind::choice,Field::matrix_playback,Command::none,Slot::matrix_playback,"Replay speed",
                               "The 3 s and 30 s choices fit the entire simulation replay into that duration."),
        console_bottom_control(Kind::action,Field::count,Command::matrix_replay,Slot::matrix_replay,"Replay",
                               "Replay the most recent simulation at the selected speed."),
        console_bottom_control(Kind::choice,Field::matrix_quiet_slots,Command::none,Slot::matrix_quiet_slots,"Quiet slots",
                               "Choose one or two scored quiet slots before a message is finalized. The first quiet slot is shown as a preview."),
        [] {auto c=matrix_page(Kind::text,Field::matrix_mfsk_message_words,Command::none,Page::console,3,
                    "MFSK span (words)","Auto accepts any length. For a faster blind search, agree on a span of 2–1024 ten-bit words. Fill the first span. Longer messages repeat it and pack the remainder. Requires fixed RF, Auto waveform and no lead-in repeats. Listening for continuation can take another span.");
            c.slot=Slot::matrix_mfsk_message_words;c.byte_limit=4;return c;}(),
        console_bottom_control(Kind::label,Field::matrix_console_status,Command::none,Slot::matrix_status,""),
        console_bottom_control(Kind::choice,Field::matrix_volume,Command::none,Slot::matrix_volume,"TX Volume",
            "Output gain for the next Live transmission. 100% preserves the existing Matrix audio level. Above 100% can clip. Independent of declared link power and Simulation."),
        [] {auto c=matrix_page(Kind::bitmap,Field::count,Command::none,Page::console,3,"CPU activity",
                    "CPU work completed over ten seconds. C counts live rolling projection cells. J counts receiver and simulation render jobs. The trace shows Data Pump's CPU utilization.");
            c.bitmap=Bitmap::matrix_cpu_activity;c.slot=Slot::matrix_cpu_activity;c.hide_label=true;
            c.bitmap_caption=BitmapCaption::overlay_error;return c;}(),
        [] {auto c=matrix_page(Kind::bitmap,Field::count,Command::none,Page::console,3,"GPU activity",
                    "GPU work completed over ten seconds. C counts live rolling projection cells. J counts receiver and simulation render jobs. The trace shows adapter utilization. Matrix Processing shows stage totals.");
            c.bitmap=Bitmap::matrix_gpu_activity;c.slot=Slot::matrix_gpu_activity;c.hide_label=true;
            c.bitmap_caption=BitmapCaption::overlay_error;return c;}(),
        [] {
            auto control=readout(Field::matrix_link_plan,"Link estimate and selected settings",Page::matrix_setup,0);
            control.unslotted_height=140;
            control.scrollable=true;
            control.help="Receive work is a model relative to one-copy 62.5 Hz rate / 62.5 Hz spacing UTC acquisition.";
            return control;
        }(),
        matrix_page(Kind::choice, Field::matrix_profile, Command::none, Page::matrix_setup, 3,
                    "Waveform profile", "Auto fits the declared link, favors lower receiver work, then compares airtime among similarly demanding choices. The Console footer shows the active symbol rate and tone spacing in Hz. Match the accepted waveform at both ends."),
        matrix_page(Kind::choice, Field::matrix_position_pool, Command::none, Page::matrix_setup, 3,
                    "Frequency position pool", "Standard uses the selected waveform's tone grid. HF guarded reserves 128 positions from 1475 through 2268.75 Hz before nominal shift and requires the 6.25 Hz rate / 6.25 Hz spacing waveform."),
        matrix_page(Kind::choice, Field::matrix_compute, Command::none, Page::matrix_setup, 4,
                    "Compute", "Default (fastest) compares CPU and GPU routes. GPU only sends eligible projection and scoring to the GPU. The CPU still checks results against its reference. A running simulation keeps the mode it started with."),
        matrix_page(Kind::text, Field::matrix_link_if_frequency, Command::none, Page::matrix_setup, 5,
                    "Radio IF (Hz)", "Off for a single RF reference. For a separate IF radio, enter its tuned frequency. The converter uses the Shift osc. declaration at RF shift minus radio IF."),
        matrix_page(Kind::choice, Field::matrix_link_if_oscillator, Command::none, Page::matrix_setup, 5,
                    "IF radio oscillator", "The named oscillator contributes its frequency error and slew at the radio IF. RF env. applies to both stages."),
        matrix_page(Kind::text, Field::matrix_link_tuned_rf_error, Command::none, Page::matrix_setup, 5,
                    "Tuned RX error (±Hz)", "Auto searches the declared RF envelope. Enter a measured residual limit only if external tuning keeps the signal within it throughout reception. Match the waveform at both stations."),
        matrix_page(Kind::choice, Field::matrix_link_capture, Command::none, Page::matrix_setup, 5,
                    "Receive IF", "Auto tries ordinary reception first. The wide IF requires a radio and audio input that pass the full band shown in the link estimate. A coarse-tuned link needs an external tuner in Live audio. Match the mode at both stations."),
        matrix_page(Kind::choice, Field::matrix_simulation_model, Command::none, Page::matrix_simulation, 0,
                    "Simulation model", "Declared applies the link's oscillator and spread settings. Radio restart silences the middle quarter of the first word and resumes at the opposite RF offset. A shared reference keeps its offset and resets output phase. Stationary control retains static offsets and spread. Manual uses the values below."),
        matrix_page(Kind::choice, Field::matrix_channel, Command::none, Page::matrix_simulation, 0,
                    "Manual channel", "Changing this field selects Manual. Flat forces zero excess delay and Doppler width."),
        simulation_diagnostic(Kind::choice,Field::matrix_start_mode,0,
                              "Search mode","Blind uses capture UTC and searches both directions for clock mismatch. Aligned is a diagnostic with known timing and zero arrival, carrier, drift, and clock errors."),
        simulation_diagnostic(Kind::choice,Field::matrix_search_kind,0,
                              "Acquisition","Automatic uses the accepted link's search. Coarse, Fine phase and Carrier trajectories are simulation diagnostics. Fine needs one-cell tones and a blind arrival window. Trajectory scoring requires extended holds and uses the selected compute mode."),
        matrix_page(Kind::text, Field::matrix_shift, Command::none, Page::matrix_setup, 6, "Nominal shift (Hz)",
                    "Small audio-grid translation included in terrestrial Matrix addressing. Satellite addresses are independent of tuning. RF shift is declared separately for oscillator calculations."),
        [] {auto value=matrix_page(Kind::text,Field::matrix_link_carrier_slew,Command::none,Page::matrix_setup,6,
                    "Slew override (Hz/s)","Enter a measured maximum for the relative TX/RX carrier, including relevant warm-up and environmental changes. Select an environment on Console to clear the override. Use daily to reproduce the historical periodic stress.");
            value.developer_only=true;value.byte_limit=40;return value;}(),
        matrix_page(Kind::choice, Field::matrix_copies, Command::none, Page::matrix_setup, 7,
                    "Copies per word", "Ordinary copies add airtime and energy. Extended holds split the same airtime and energy across visits. Select one, two or four visits manually. Auto can choose more."),
        matrix_page(Kind::choice, Field::matrix_hold, Command::none, Page::matrix_setup, 7,
                    "Cells per tone visit", "More cells in a visit lower the symbol rate. The tone spacing stays fixed."),
        matrix_page(Kind::choice, Field::matrix_hopping, Command::none, Page::matrix_setup, 7,
                    "Experimental two-tone mode", "Experimental in-band 0.4 s two-tone hopping requires the 6.25 Hz rate / 6.25 Hz spacing waveform, one cell per tone, and the standard position pool. Matrix FHSS uses the separate RF Shift list."),
        matrix_page(Kind::text, Field::matrix_epoch, Command::none, Page::matrix_setup, 9,
                    "Address epoch", "Use the same address epoch at both stations. Scheduled UTC sets the waveform address for each transmission."),
        matrix_page(Kind::text, Field::matrix_en0, Command::none, Page::matrix_simulation, 1,
                    "Block E/N0 (dB)", "Received energy per ten-bit word divided by receiver noise spectral density. The accepted link sets the starting value. Edits set the simulation and TX preview noise reference."),
        matrix_page(Kind::text, Field::matrix_seed, Command::none, Page::matrix_simulation, 1,
                    "Channel seed", "Nonnegative integer for repeatable propagation and oscillator effects. Every simulation draws fresh background noise."),
        simulation_diagnostic(Kind::text,Field::matrix_carrier_radius,1,
                              "Carrier radius (Hz)","Ordinary search covers up to 31.25 Hz. Guarded MFSK covers up to 500 Hz within its planned audio band. Fine phase acquire uses coarse-bin residuals."),
        simulation_diagnostic(Kind::text,Field::matrix_start_window,1,
                              "Start search window (ms)","Fine blind acquisition searches local start offsets through this window, up to 20000 ms. Independent of simulated arrival offset."),
        simulation_diagnostic(Kind::text,Field::matrix_clock_trial,4,
                              "Receiver ±clock trial (ppm)","Optional discrete affine receiver trials, independent of the simulated clock error."),
        simulation_diagnostic(Kind::text,Field::matrix_drift_trial,4,
                              "Receiver ±drift trial (Hz/s)","Optional discrete affine receiver trials, independent of the simulated drift."),
        [] {
            auto value=readout(Field::matrix_simulation_applied,"Applied simulation model",Page::matrix_simulation,4);
            value.stretch=3;
            value.unslotted_height=34;
            value.scrollable=true;
            return value;
        }(),
        simulation_diagnostic(Kind::choice,Field::matrix_covariance_mode,5,
                              "Diffuse covariance model","Optional receiver-side two-ray covariance model, independent of the simulated channel effects."),
        simulation_diagnostic(Kind::text,Field::matrix_covariance_width,5,
                              "Covariance Doppler width (Hz)","Used when Diffuse covariance model is On. Supported range is 0–100 Hz."),
        simulation_diagnostic(Kind::text,Field::matrix_covariance_delay,5,
                              "Covariance delay (ms)","Used when Diffuse covariance model is On. Supported range is 0–500 ms."),
        matrix_page(Kind::text, Field::matrix_cover_ratio, Command::none, Page::matrix_simulation, 5,
                    "Cover power ratio (linear)", "Simulation-only integrated shaped-cover power relative to unit DATA FSK power. 0 is exact Off; range is 0–16."),
        matrix_page(Kind::text, Field::matrix_arrival, Command::none, Page::matrix_simulation, 1,
                    "Arrival offset (s)"),
        matrix_page(Kind::text, Field::matrix_carrier, Command::none, Page::matrix_simulation, 2,
                    "Manual carrier error (Hz)", "Changing this value selects Manual."),
        matrix_page(Kind::text, Field::matrix_drift, Command::none, Page::matrix_simulation, 2,
                    "Manual drift (Hz/s)", "Changing this value selects Manual."),
        matrix_page(Kind::text, Field::matrix_clock, Command::none, Page::matrix_simulation, 2,
                    "Manual clock error (ppm)", "Changing this value selects Manual."),
        matrix_page(Kind::text, Field::matrix_spread, Command::none, Page::matrix_simulation, 3,
                    "Manual Doppler width (Hz)", "Changing this value selects Manual."),
        simulation_diagnostic(Kind::text,Field::matrix_energy_aperture,3,"Energy aperture ±bins",
                              "Receiver-side wider per-tone energy aperture in the waveform's analysis bins. These bins can be closer together than the available tones. Independent of injected Doppler width."),
        matrix_page(Kind::text, Field::matrix_delay, Command::none, Page::matrix_simulation, 3,
                    "Manual excess delay (ms)", "Changing this value selects Manual."),
        matrix_page(Kind::choice,Field::matrix_helper_live_assist,Command::none,Page::matrix_setup,10,
                    "Live receiver Helper assistance",
                    "Off by default. On adds a measured Helper carrier hypothesis to live receive processing; it does not supply timing, ordinal, payload, or authentication. Requires HF guarded pool and zero nominal shift."),
        matrix_page(Kind::label,Field::matrix_status,Command::none,Page::matrix_setup,11,""),
        readout(Field::matrix_processing, "Receiver processing", Page::matrix_processing, 0),
        {.kind=Kind::bitmap,.bitmap=Bitmap::cpu_utilization,.page=Page::matrix_processing,.row=3,
            .label="Current CPU utilization",.stretch=5,.scope=ScreenScope::matrix,.unslotted_height=86},
        {.kind=Kind::bitmap,.bitmap=Bitmap::ram_usage,.page=Page::matrix_processing,.row=3,
            .label="Current RAM usage",.stretch=3,.scope=ScreenScope::matrix,.unslotted_height=86},
        {.kind=Kind::bitmap,.bitmap=Bitmap::gpu_utilization,.page=Page::matrix_processing,.row=3,
            .label="Current GPU utilization",.stretch=4,.scope=ScreenScope::matrix,.unslotted_height=86},
        {.kind=Kind::bitmap,.bitmap=Bitmap::vram_usage,.page=Page::matrix_processing,.row=3,
            .label="Current VRAM usage",.stretch=4,.scope=ScreenScope::matrix,.unslotted_height=86},
        search_observation_control(Page::matrix_processing,5),
        matrix_page(Kind::action,Field::count,Command::matrix_preview,Page::matrix_simulation,8,
                    "Generate emitted TX waterfall preview",
                    "Renders the first word of the active Console draft as an expected transmitter composite with its stated AWGN reference."),
        {.kind=Kind::bitmap,.bitmap=Bitmap::matrix_tx_preview,.page=Page::matrix_simulation,.row=9,
         .label="Expected emitted composite · TX preview only",.slot=Slot::matrix_tx_preview,
         .help="Source-side preview at an example UTC address, with an explicit noise reference.",
         .scope=ScreenScope::matrix,.purpose=ControlPurpose::presentation},
        matrix_page(Kind::label, Field::matrix_status, Command::none, Page::matrix_simulation, 8, ""),
        matrix_page(Kind::choice,Field::matrix_helper_tx,Command::none,Page::matrix_simulation,6,
                    "Transmit experimental Helper", "Off by default. Adds the explicitly configured Helper waveform in the simulated source only; no source truth is passed to the receiver. Requires HF guarded pool, zero nominal shift, and hopping Off."),
        matrix_page(Kind::choice,Field::matrix_helper_sim_assist,Command::none,Page::matrix_simulation,6,
                    "Receiver Helper assistance", "Independent of simulated Helper transmission. Adds only a measured carrier hypothesis and Helper processing work. Requires HF guarded pool and zero nominal shift."),
        matrix_page(Kind::text,Field::matrix_helper_lead,Command::none,Page::matrix_simulation,6,"Helper lead (s)"),
        matrix_page(Kind::text,Field::matrix_helper_tail,Command::none,Page::matrix_simulation,6,"Helper tail (s)"),
        matrix_page(Kind::text,Field::matrix_helper_high_db,Command::none,Page::matrix_simulation,7,"High pilot / DATA (dB)"),
        matrix_page(Kind::choice,Field::matrix_helper_aux_mode,Command::none,Page::matrix_simulation,7,"Auxiliary tone"),
        matrix_page(Kind::text,Field::matrix_helper_aux_db,Command::none,Page::matrix_simulation,7,"Auxiliary / DATA (dB)"),
        suite_panel_control(Slot::matrix_clock_suite_frame,Kind::label,Slot::matrix_clock_suite_frame,Command::none,""),
        suite_panel_control(Slot::matrix_clock_suite_frame,Kind::label,Slot::matrix_clock_suite_title,Command::none,
            "Clock sync stress"),
        [] {auto value=suite_panel_control(Slot::matrix_clock_suite_frame,Kind::label,Slot::matrix_clock_suite_settings,Command::none,
            "10ms sync · 10ms region · 0ms offset · 70ms audio");
            value.font_size=11;return value;}(),
        suite_panel_control(Slot::matrix_clock_suite_frame,Kind::action,Slot::matrix_clock_suite_run,
            Command::matrix_run_clock_suite,"HF Mediocre - All Spreads (clock sync)",
            "Run all HF Mediocre spreads with 10 ms Clock sync, 10 ms Region, 0 ms Offset and 70 ms Audio error."),
        suite_panel_control(Slot::matrix_sub9_suite_frame,Kind::label,Slot::matrix_sub9_suite_frame,Command::none,""),
        [] {auto value=suite_panel_control(Slot::matrix_sub9_suite_frame,Kind::label,Slot::matrix_sub9_suite_title,Command::none,
            "Sub-9kHz · Directional electric + magnetic antenna","Directional combined electrical and magnetic receiving antenna.");
            value.font_size=12;return value;}(),
        suite_panel_control(Slot::matrix_sub9_suite_frame,Kind::action,Slot::matrix_sub9_suite_all,Command::matrix_run_sub9_all_suites,
            "Sub9kHz - All Test Suites","Queue both Sub9 oscillator suites."),
        [] {auto value=suite_panel_control(Slot::matrix_sub9_suite_frame,Kind::label,Slot::matrix_sub9_suite_settings,Command::none,
            "50 mW · 109 dB loss · −89 dBm/Hz · 8125 Hz · 3 dB reserve · 0 Hz shift · Shared baseband · Auto",
            "50 mW TX, 109 dB loss, −89 dBm/Hz noise, 8125 Hz carrier, 3 dB reserve, 0 Hz shift, shared baseband and Auto waveform.");
            value.font_size=11;return value;}(),
        suite_panel_control(Slot::matrix_sub9_suite_frame,Kind::action,Slot::matrix_sub9_suite_tcxo,Command::matrix_run_sub9_tcxo_suite,
            "Sub9kHz GPSDO TCXO - All Spreads","Run None, Sub9 Best and Sub9 Moderate using the GPSDO TCXO (no oven) declaration."),
        suite_panel_control(Slot::matrix_sub9_suite_frame,Kind::action,Slot::matrix_sub9_suite_ocxo,Command::matrix_run_sub9_ocxo_suite,
            "Sub9kHz GPSDO OCXO - All Spreads","Run None, Sub9 Best and Sub9 Moderate using the GPSDO OCXO declaration."),
        suite_panel_control(Slot::matrix_hf_suite_frame,Kind::label,Slot::matrix_hf_suite_frame,Command::none,""),
        suite_panel_control(Slot::matrix_hf_suite_frame,Kind::label,Slot::matrix_hf_suite_title,Command::none,"HF Test Suites"),
        suite_panel_control(Slot::matrix_hf_suite_frame,Kind::action,Slot::matrix_hf_suite_all,Command::matrix_run_hf_all_suites,
            "HF - All Test Suites","Queue the four HF oscillator suites."),
        suite_panel_control(Slot::matrix_hf_suite_frame,Kind::label,Slot::matrix_hf_suite_settings,Command::none,
            "1 mW TX · −174 dBm/Hz noise · 3 dB reserve · 30 MHz shift · Auto waveform · Up to 210 dB path loss"),
        suite_panel_control(Slot::matrix_hf_suite_frame,Kind::action,Slot::matrix_hf_suite_ic7100,Command::matrix_run_hf_suite,"HF IC-7100 All Spreads",
            "Run each declared spread at its highest accepted loss using a free-running crystal baseband and IC-7100 RF oscillator."),
        suite_panel_control(Slot::matrix_hf_suite_frame,Kind::action,Slot::matrix_hf_suite_gpsdo,Command::matrix_run_suite,"HF GPSDO - All Spreads",
            "Run each declared spread at its highest accepted loss using the GPSDO XO model and its shared RF reference."),
        suite_panel_control(Slot::matrix_hf_suite_frame,Kind::action,Slot::matrix_hf_suite_mediocre,Command::matrix_run_hf_mediocre_suite,"HF Mediocre - All Spreads",
            "Run each declared spread at its highest accepted loss using a free-running crystal baseband and CB / SSB, ATS Mini V4 RF model (±20 ppm per radio)."),
        suite_panel_control(Slot::matrix_hf_suite_frame,Kind::action,Slot::matrix_hf_suite_crystal,Command::matrix_run_hf_crystal_suite,"HF Free-Running Crystal - All Spreads",
            "Run each declared spread at its highest accepted loss using independent free-running crystal baseband and RF oscillators."),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::label,Slot::matrix_eme_suite_frame,Command::none,""),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::label,Slot::matrix_eme_suite_title,Command::none,
            "Earth–Moon–Earth Test Suites"),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::action,Slot::matrix_eme_suite_all,
            Command::matrix_run_eme_all_suites,"EME - All Test Suites",
            "Run all five focused EME reference, wide IF, and late-entry cases."),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::label,Slot::matrix_eme_suite_settings,Command::none,
            "25 m TX dish · 3 m RX dish · 1.5 kW · 186 dB loss · −178 dBm/Hz noise · 5.8 GHz shift · 3 dB reserve · Auto waveform"),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::action,Slot::matrix_eme_suite_ocxo,
            Command::matrix_run_eme_ocxo_suite,"EME GPSDO OCXO - Focused",
            "Run the EME focused spread using the GPSDO OCXO reference at the stated link settings."),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::action,Slot::matrix_eme_suite_xo,
            Command::matrix_run_eme_xo_suite,"EME GPSDO hobbyist XO - Focused",
            "Run the EME focused spread using the GPSDO hobbyist XO reference at the stated link settings."),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::action,Slot::matrix_eme_suite_ic7100_if,
            Command::matrix_run_eme_ic7100_if_suite,"EME Wide IF",
            "Apply the IC-7100-class tolerance to the entire microwave shift and receive through a custom wide IF."),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::action,Slot::matrix_eme_suite_cb_lead_in,
            Command::matrix_run_eme_cb_lead_in_suite,"EME Mediocre Lead-in",
            "Scan across the full 5.8 GHz CB SSB or ATS Mini V4-class offset during the end of the lead-in, then decode its quiet slot and the separate payload."),
        suite_panel_control(Slot::matrix_eme_suite_frame,Kind::action,Slot::matrix_eme_suite_ic_lead_in,
            Command::matrix_run_eme_ic_lead_in_suite,"EME IC-7100 Lead-in",
            "Enter late in the lead-in with an IC-7100-class reference applied at 5.8 GHz and a custom wide IF."),
        suite_panel_control(Slot::matrix_acoustic_suite_frame,Kind::label,Slot::matrix_acoustic_suite_frame,Command::none,""),
        suite_panel_control(Slot::matrix_acoustic_suite_frame,Kind::label,Slot::matrix_acoustic_suite_title,Command::none,
            "Acoustic Test Suites"),
        suite_panel_control(Slot::matrix_acoustic_suite_frame,Kind::action,Slot::matrix_acoustic_suite_all,
            Command::matrix_run_acoustic_all_suites,"Acoustic - All Test Suites",
            "Run every Acoustic suite at the stated sensitivity ceiling."),
        suite_panel_control(Slot::matrix_acoustic_suite_frame,Kind::label,Slot::matrix_acoustic_suite_settings,Command::none,
            "1 W TX · 4.21 dB loss · −73.5 dBm/Hz noise · 0 Hz shift · Free-running crystals · Verified lock · Auto waveform · 96 dB sensitivity ceiling"),
        suite_panel_control(Slot::matrix_acoustic_suite_frame,Kind::action,Slot::matrix_acoustic_suite_spreads,
            Command::matrix_run_acoustic_suite,"Acoustic - All Spreads",
            "Run Acoustic Worst and None spread cases. Each case tests sensitivity through 96 dB extra margin using the 1 W, 4.21 dB loss and −73.5 dBm/Hz noise settings."),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::label,Slot::matrix_vhf_uhf_suite_frame,Command::none,""),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::label,Slot::matrix_vhf_uhf_suite_title,Command::none,
            "VHF and UHF Test Suites"),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::action,Slot::matrix_vhf_uhf_suite_all,
            Command::matrix_run_vhf_uhf_all_suites,"VHF and UHF All Test Suites",
            "Queue all five VHF and UHF oscillator suites."),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::label,Slot::matrix_vhf_uhf_suite_settings,Command::none,
            "40 W TX · −174 dBm/Hz noise · 3 dB reserve · 144/450 MHz shift · Auto waveform · Up to 250 dB path loss"),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::action,Slot::matrix_vhf_suite_cb,
            Command::matrix_run_vhf_cb_suite,"VHF Mediocre All-Spreads",
            "Test each declared spread at 144 MHz with a free-running crystal baseband and a CB / SSB, ATS Mini V4 class RF oscillator."),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::action,Slot::matrix_vhf_suite_ic,
            Command::matrix_run_vhf_ic_suite,"VHF IC-7100 All-Spreads",
            "Test each declared spread at 144 MHz with a free-running crystal baseband and an IC-7100-class RF oscillator."),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::action,Slot::matrix_vhf_suite_gpsdo,
            Command::matrix_run_vhf_gpsdo_suite,"VHF GPSDO All-Spreads",
            "Test each declared spread at 144 MHz with the GPSDO XO model and its shared RF reference."),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::action,Slot::matrix_uhf_suite_ic,
            Command::matrix_run_uhf_ic_suite,"UHF IC-7100 All-Spreads",
            "Test each declared spread at 450 MHz with a free-running crystal baseband and an IC-7100-class RF oscillator."),
        suite_panel_control(Slot::matrix_vhf_uhf_suite_frame,Kind::action,Slot::matrix_uhf_suite_gpsdo,
            Command::matrix_run_uhf_gpsdo_suite,"UHF GPSDO All-Spreads",
            "Test each declared spread at 450 MHz with the GPSDO XO model and its shared RF reference."),
        suite_panel_control(Slot::matrix_false_suite_frame,Kind::label,Slot::matrix_false_suite_frame,Command::none,""),
        suite_panel_control(Slot::matrix_false_suite_frame,Kind::label,Slot::matrix_false_suite_title,Command::none,
            "False Admissions"),
        suite_panel_control(Slot::matrix_false_suite_frame,Kind::label,Slot::matrix_false_suite_settings,Command::none,
            "Spread None · Noise and wrong-key transmissions · Each case covers 20 minutes or 5 DATA intervals, whichever is longer"),
        false_suite_action(Slot::matrix_false_suite_all,Command::matrix_run_false_all_suites,"False Admissions All Test Suites",
            "Queue the background-noise and wrong-key cases for every preset in this group."),
        false_suite_action(Slot::matrix_false_suite_hf,Command::matrix_run_false_hf,"HF IC-7100"),
        false_suite_action(Slot::matrix_false_suite_hf_gpsdo,Command::matrix_run_false_hf_gpsdo,"HF GPSDO"),
        false_suite_action(Slot::matrix_false_suite_hf_mediocre,Command::matrix_run_false_hf_mediocre,"HF Mediocre"),
        false_suite_action(Slot::matrix_false_suite_hf_crystal,Command::matrix_run_false_hf_crystal,"HF Free-Running Crystal"),
        false_suite_action(Slot::matrix_false_suite_sub9_tcxo,Command::matrix_run_false_sub9_tcxo,"Sub9kHz GPSDO TCXO"),
        false_suite_action(Slot::matrix_false_suite_sub9_ocxo,Command::matrix_run_false_sub9_ocxo,"Sub9kHz GPSDO OCXO"),
        false_suite_action(Slot::matrix_false_suite_eme_ocxo,Command::matrix_run_false_eme_ocxo,"EME GPSDO OCXO"),
        false_suite_action(Slot::matrix_false_suite_eme_xo,Command::matrix_run_false_eme_xo,"EME GPSDO hobbyist XO"),
        false_suite_action(Slot::matrix_false_suite_eme_wide_if,Command::matrix_run_false_eme_wide_if,"EME Wide IF"),
        false_suite_action(Slot::matrix_false_suite_eme_cb_lead_in,Command::matrix_run_false_eme_cb_lead_in,"EME Mediocre Lead-in"),
        false_suite_action(Slot::matrix_false_suite_eme_ic_lead_in,Command::matrix_run_false_eme_ic_lead_in,"EME IC-7100 Lead-in"),
        false_suite_action(Slot::matrix_false_suite_acoustic,Command::matrix_run_false_acoustic,"Acoustic"),
        false_suite_action(Slot::matrix_false_suite_vhf_cb,Command::matrix_run_false_vhf_cb,"VHF Mediocre",
            "Run both cases with the VHF Mediocre oscillator model at 144 MHz."),
        false_suite_action(Slot::matrix_false_suite_vhf_ic,Command::matrix_run_false_vhf_ic,"VHF IC-7100"),
        false_suite_action(Slot::matrix_false_suite_vhf_gpsdo,Command::matrix_run_false_vhf_gpsdo,"VHF GPSDO"),
        false_suite_action(Slot::matrix_false_suite_uhf_ic,Command::matrix_run_false_uhf_ic,"UHF IC-7100"),
        false_suite_action(Slot::matrix_false_suite_uhf_gpsdo,Command::matrix_run_false_uhf_gpsdo,"UHF GPSDO"),
        suite_action(Slot::matrix_suite_run_all,Command::matrix_run_all_suites,"All Test Suites",
                     "Run the HF, Sub-9kHz, Earth–Moon–Earth, Acoustic, VHF and UHF spread suites. False Admissions runs separately."),
        suite_action(Slot::matrix_suite_cancel,Command::matrix_cancel_suite,"Cancel"),
        suite_overlap(Slot::matrix_suite_overlap_1,Field::matrix_suite_overlap_1,"Run 1 wrong-key overlap"),
        suite_overlap(Slot::matrix_suite_overlap_2,Field::matrix_suite_overlap_2,"Run 2 wrong-key overlap"),
        suite_overlap(Slot::matrix_suite_overlap_3,Field::matrix_suite_overlap_3,"Run 3 wrong-key overlap"),
        suite_choice(Slot::matrix_suite_ssb_filter,Field::matrix_suite_ssb_filter,"SSB filter",
            "Approximate RX selectivity around the tuned IF without replanning. Sharp and Soft use 2.4 kHz measurements "
            "extended to model 3.0 kHz. "
            "Includes Wide IF and False Admissions. Acoustic and Sub9 bypass it."),
        suite_panel_control(Slot::none,Kind::label,Slot::matrix_suite_overlap_note,Command::none,
                            "Overlap and carrier levels are relative to DATA · Only the SSB filter also applies to False Admissions"),
        suite_carrier(Slot::matrix_suite_carrier_1,Field::matrix_suite_carrier_1,"Run 1 carrier"),
        suite_carrier(Slot::matrix_suite_carrier_2,Field::matrix_suite_carrier_2,"Run 2 carrier"),
        suite_carrier(Slot::matrix_suite_carrier_3,Field::matrix_suite_carrier_3,"Run 3 carrier"),
        suite_choice(Slot::matrix_suite_fhss_4,Field::matrix_suite_fhss_4,"Run 4 FHSS",
                   "Skip omits this run. Fake: List uses the last list applied on Matrix FHSS. False Admissions ignores this setting."),
        suite_choice(Slot::matrix_suite_dwell_4,Field::matrix_suite_dwell_4,"Run 4 FHSS dwell",
                   "Select the dwell duration for run 4. False Admissions ignores this setting."),
        suite_choice(Slot::matrix_suite_loss_4,Field::matrix_suite_loss_4,"Run 4 FHSS loss",
                   "Each transmitted dwell has this chance of obstruction. Half the time the signal is lost, otherwise the noise floor rises 90 dB. False Admissions ignores this setting."),
        suite_carrier(Slot::matrix_suite_carrier_4,Field::matrix_suite_carrier_4,"Run 4 carrier"),
        suite_choice(Slot::matrix_suite_fhss_5,Field::matrix_suite_fhss_5,"Run 5 FHSS",
                   "Skip omits this run. Fake: List uses the last list applied on Matrix FHSS. False Admissions ignores this setting."),
        suite_choice(Slot::matrix_suite_dwell_5,Field::matrix_suite_dwell_5,"Run 5 FHSS dwell",
                   "Select the dwell duration for run 5. False Admissions ignores this setting."),
        suite_choice(Slot::matrix_suite_loss_5,Field::matrix_suite_loss_5,"Run 5 FHSS loss",
                   "Each transmitted dwell has this chance of obstruction. Half the time the signal is lost, otherwise the noise floor rises 90 dB. False Admissions ignores this setting."),
        suite_carrier(Slot::matrix_suite_carrier_5,Field::matrix_suite_carrier_5,"Run 5 carrier"),
        suite_choice(Slot::matrix_suite_fhss_6,Field::matrix_suite_fhss_6,"Run 6 FHSS",
                   "Skip omits this run. Fake: List uses the last list applied on Matrix FHSS. False Admissions ignores this setting."),
        suite_choice(Slot::matrix_suite_dwell_6,Field::matrix_suite_dwell_6,"Run 6 FHSS dwell",
                   "Select the dwell duration for run 6. False Admissions ignores this setting."),
        suite_choice(Slot::matrix_suite_loss_6,Field::matrix_suite_loss_6,"Run 6 FHSS loss",
                   "Each transmitted dwell has this chance of obstruction. Half the time the signal is lost, otherwise the noise floor rises 90 dB. False Admissions ignores this setting."),
        suite_carrier(Slot::matrix_suite_carrier_6,Field::matrix_suite_carrier_6,"Run 6 carrier"),
        suite_choice(Slot::matrix_suite_fhss_7,Field::matrix_suite_fhss_7,"Run 7 FHSS",
                   "Skip omits this run. Fake: List uses the last list applied on Matrix FHSS. False Admissions ignores this setting."),
        suite_choice(Slot::matrix_suite_dwell_7,Field::matrix_suite_dwell_7,"Run 7 FHSS dwell",
                   "Select the dwell duration for run 7. False Admissions ignores this setting."),
        suite_choice(Slot::matrix_suite_loss_7,Field::matrix_suite_loss_7,"Run 7 FHSS loss",
                   "Each transmitted dwell has this chance of obstruction. Half the time the signal is lost, otherwise the noise floor rises 90 dB. False Admissions ignores this setting."),
        suite_carrier(Slot::matrix_suite_carrier_7,Field::matrix_suite_carrier_7,"Run 7 carrier"),
        suite_choice(Slot::matrix_suite_interference_8,Field::matrix_suite_interference_8,
                   "Run 8 carriers · dB vs DATA",
                   "Randomized steady carrier interference. Strength is aggregate power relative to nominal wanted DATA power at the receiver input."),
        suite_choice(Slot::matrix_suite_interference_9,Field::matrix_suite_interference_9,
                   "Run 9 level · dB vs DATA",
                   "Interference strength is aggregate power relative to nominal wanted DATA power at the receiver input."),
        suite_choice(Slot::matrix_suite_interference_family,Field::matrix_suite_interference_family,
                   "Run 9 family",
                   "Choose the Run 9 interference family. Run 8 remains steady carriers; this selection is independent of Run 9 strength."),
        [] {
            auto value=matrix_page(Kind::text,Field::matrix_fhss_list,Command::none,Page::matrix_fhss,0,
                "RF Shift frequency list",
                "Enter 2–512 unique nonnegative RF Shift frequencies. Bare numbers are Hz. "
                "Use Hz, kHz, MHz, GHz or THz, separated by commas, semicolons or newlines. "
                "A # starts a comment through the end of the line. Hops are illustrated frequency shifts and do not retune hardware.");
            value.slot=Slot::matrix_fhss_list;
            value.multiline=true;value.scrollable=true;value.tab_navigation=true;
            value.byte_limit=fhss::matrix_list_byte_limit;
            value.purpose=ControlPurpose::setup;
            return value;
        }(),
        [] {
            auto value=readout(Field::matrix_fhss_status,"Schedule and validation",Page::matrix_fhss,0);
            value.slot=Slot::matrix_fhss_status;value.scrollable=true;
            return value;
        }(),
        [] {
            auto value=matrix_page(Kind::action,Field::count,Command::matrix_fhss_apply,Page::matrix_fhss,0,
                "Apply list","Validate and apply the RF Shift frequency list. Configure the same list and dwell at the peer.");
            value.slot=Slot::matrix_fhss_apply;
            return value;
        }(),
        [] {
            auto value=matrix_page(Kind::toggle,Field::matrix_suite_test_to_fail,Command::none,Page::matrix_test_suite,
                                   0,"Test to Fail",
                                   "Repeat the selected test suite until cancelled and log only failures.");
            value.slot=Slot::matrix_suite_test_to_fail;
            return value;
        }(),
        [] {
            auto value=matrix_page(Kind::label,Field::matrix_suite_status,Command::none,Page::matrix_test_suite,0,"");
            value.slot=Slot::matrix_suite_status;
            return value;
        }(),
        suite_activity(Slot::matrix_suite_cpu_activity,Bitmap::matrix_suite_cpu_activity,"CPU activity",
            "Suite CPU assignments completed over ten seconds. The trace shows Data Pump's CPU utilization."),
        suite_activity(Slot::matrix_suite_gpu_activity,Bitmap::matrix_suite_gpu_activity,"GPU activity",
            "Suite GPU assignments completed over ten seconds. The trace shows mean utilization across reporting adapters."),
        [] {
            auto value=readout(Field::matrix_suite_results,"Test suite results",Page::matrix_test_suite,0);
            value.slot=Slot::matrix_suite_results;
            value.scrollable=true;
            return value;
        }(),
        matrix_page(Kind::choice,Field::matrix_radio_mode,Command::none,Page::matrix_transmission,0,
                     "Radio calibration","Off retains the previous 0.7 normalized amplitude transmit path. Calibrated mode is live-only and estimates output PEP/drive; it does not set hardware gain. Live Helper requires Calibrated mode."),
        matrix_page(Kind::choice,Field::matrix_helper_live_tx,Command::none,Page::matrix_transmission,0,
                    "Live Helper transmit","Off by default. On adds the configured experimental Helper composite to calibrated live transmission; requires guarded HF pool, zero shift, and Radio calibration On."),
        matrix_page(Kind::text,Field::matrix_radio_fsk,Command::none,Page::matrix_transmission,1,"FSK power"),
        matrix_page(Kind::choice,Field::matrix_radio_fsk_unit,Command::none,Page::matrix_transmission,1,"FSK unit"),
        matrix_page(Kind::text,Field::matrix_radio_cover,Command::none,Page::matrix_transmission,2,"Integrated cover power"),
        matrix_page(Kind::choice,Field::matrix_radio_cover_unit,Command::none,Page::matrix_transmission,2,"Cover unit"),
        matrix_page(Kind::text,Field::matrix_radio_reference,Command::none,Page::matrix_transmission,3,"Calibrated radio PEP reference"),
        matrix_page(Kind::choice,Field::matrix_radio_reference_unit,Command::none,Page::matrix_transmission,3,"Reference unit"),
        matrix_page(Kind::action,Field::count,Command::matrix_transmit,Page::matrix_transmission,4,"Transmit"),
        matrix_page(Kind::action,Field::count,Command::matrix_transmit_noise,Page::matrix_transmission,4,"Transmit noise",noise_help),
        radio_readout(Page::matrix_transmission,5),
        matrix_page(Kind::text,Field::matrix_helper_stray_limit,Command::none,Page::matrix_transmission,6,
                    "Protected-band stray limit (dB relative to DATA)",
                    "Maximum modeled out-of-band Helper stray relative to DATA, including the native model's 50 Hz protected-band skirts. The native radio model enforces this bound; requested components are never silently changed."),
        matrix_page(Kind::text,Field::matrix_helper_lead,Command::none,Page::matrix_transmission,7,"Shared Helper lead (s)"),
        matrix_page(Kind::text,Field::matrix_helper_tail,Command::none,Page::matrix_transmission,7,"Shared Helper tail (s)"),
        matrix_page(Kind::text,Field::matrix_helper_high_db,Command::none,Page::matrix_transmission,8,"Shared high pilot / DATA (dB)"),
        matrix_page(Kind::choice,Field::matrix_helper_aux_mode,Command::none,Page::matrix_transmission,8,"Shared Auxiliary tone"),
        matrix_page(Kind::text,Field::matrix_helper_aux_db,Command::none,Page::matrix_transmission,9,"Shared Auxiliary / DATA (dB)")
        };
        add_satellite_screen(result);
        return result;
    }();
    return controls;
}
}

namespace datapump::gui::ui {
const std::vector<Control>& matrix_screen() {
    return matrix_ui::screen();
}
}
