#include "screen.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace datapump::gui::tunnel_ui {
using namespace ui;

namespace {
constexpr int design_width=1200,design_height=748;
constexpr auto regular_page=Page::tunnel_satellite;
constexpr auto live_page=Page::tunnel_live;

struct Screen {
    std::vector<Control> controls;
    std::vector<Rect> cells;
};

Control make(Kind kind,Field field,Command command,Bitmap bitmap,Page page,
             const char* label,const char* help="") {
    Control c{kind,field,command,bitmap,page,0,label};
    c.scope=ScreenScope::shared;
    c.slot=Slot::none;
    c.help=help;
    c.purpose=kind==Kind::action?ControlPurpose::operation:
        kind==Kind::bitmap||kind==Kind::list?ControlPurpose::presentation:
        kind==Kind::text?ControlPurpose::content:ControlPurpose::operating_parameter;
    return c;
}
Control setting(Kind kind,Field field,Page page,const char* label,const char* help="") {
    return make(kind,field,Command::none,Bitmap::none,page,label,help);
}
Control action(Command command,Page page,const char* label,const char* help="") {
    return make(Kind::action,Field::count,command,Bitmap::none,page,label,help);
}
Control plot(Bitmap bitmap,Field field,Page page,const char* label,const char* help) {
    auto c=make(Kind::bitmap,field,Command::none,bitmap,page,label,help);
    c.hide_label=true;
    return c;
}
Control readout(Field field,Page page,const char* label) {
    auto c=setting(Kind::text,field,page,label);
    c.read_only=true;c.multiline=true;c.scrollable=true;c.byte_limit=8192;
    return c;
}

const Screen& definitions() {
    static const Screen data=[] {
        Screen out;
        constexpr auto rate_help="Auto listens for both 100× and 50× for existing relays. SONATE-2 Auto schedules eligible unsigned text in 96-character analog fields. Active fields carry 12.5 bit/s for Sensitive, 25 bit/s for paired profiles and 50 bit/s for Rapid. Paired profiles and Rapid include quiet slots. Explicit dividers retain their selected mode. Auto and 5× or slower use historical sideband search. Manual 1–3× uses FM-D. All uplinks use FM-D.";
        constexpr auto packet_help="Defaults to the local Legacy station identity when available. Edit the AX.25 source separately from the message. Optional SSID from -0 to -15.";
        constexpr auto target_help="Auto schedules the next usable pass among enabled relays. A specific target overrides the Auto schedule list. Passive tracking can listen to all supported relays in Auto.";
        constexpr auto send_help="Check the displayed times, relay and activation. The forecast uses the declared station settings. Orbit error, fading or a busy relay can prevent reception. Transmit arms one pass. Cancel disarms. Transmission complete means local playback finished. Only an operator reply can confirm receipt.";
        constexpr auto noise_help="Select a specific relay for a live noise test.";
        auto relay_list=[](Page page) {
            auto c=setting(Kind::list,Field::tunnel_relays,page,"Auto schedule · click to toggle",
                "Choose relays for automatic scheduling this session. A specific target overrides this list. Both ISS services start off.");
            c.list_row_height=26;c.scrollable=true;c.purpose=ControlPurpose::operating_parameter;
            return c;
        };
        auto outlook=[](Page page) {
            auto c=readout(Field::tunnel_outlook,page,"Pass outlook");
            c.hide_label=true;
            c.help="Next 24 hours at Self. Check peak time, estimated uplink and downlink margins, and how much of the draft can get through. Other can exclude a broadcast without changing its timing. Scroll for more. Only Transmit approves the displayed TX window.";
            return c;
        };
        auto add=[&](Control c,Rect cell) {
            c.row=static_cast<unsigned>(cell.y);
            c.unslotted_height=cell.h;
            out.controls.push_back(c);
            out.cells.push_back(cell);
        };
        auto field=[&](Kind k,Field f,Page p,Rect r,const char* label,const char* help="") {
            add(setting(k,f,p,label,help),r);
        };
        auto button=[&](Command cmd,Page p,Rect r,const char* label,const char* help="") {
            add(action(cmd,p,label,help),r);
        };
        auto clock_status=[&](Page page,Rect cell) {
            auto clock=readout(Field::tunnel_clock_status,page,"Auto clock");
            clock.developer_only=page==live_page;
            clock.help="Enable Auto clock on Screensaver to collect terrestrial time signals between passes. Clear received rejects a pending clock update.";
            add(clock,cell);
        };

        // Satellite: generous row gaps leave room for labels above each control.
        field(Kind::text,Field::tunnel_channel,regular_page,{0,24,282,28},"Channel",
              "Editable group channel: 0 (default), 1–10, Suggest, or one to five lowercase letters or digits. It separates key derivation; it is not a private address.");
        button(Command::tunnel_suggest_channel,regular_page,{290,24,132,28},"Suggest");
        field(Kind::choice,Field::tunnel_key,regular_page,{430,24,184,28},"Key entry");
        field(Kind::text,Field::tunnel_key_path,regular_page,{622,24,204,28},"Keyfile path");
        out.controls.back().read_only=true;
        button(Command::tunnel_open_key,regular_page,{834,24,132,28},"Open keyfile…");
        button(Command::tunnel_generate_key,regular_page,{974,24,134,28},"Generate key…");

        field(Kind::choice,Field::tunnel_target,regular_page,{0,88,272,28},"Target / tracking",target_help);
        field(Kind::choice,Field::tunnel_divider,regular_page,{280,88,150,28},"Rate divider",rate_help);
        field(Kind::choice,Field::tunnel_power,regular_page,{438,88,128,28},"TX power",
              "Auto requests 50 W PEP throughout the pass. Percentages scale that request before radio limits. Verify output and station attenuation below the first hardware step.");
        field(Kind::choice,Field::tunnel_downlink_loss,regular_page,{574,88,300,28},"Downlink loss",
              "Outdoor downlink loss including antenna and polarization effects. The planner uses the larger of this estimate and the predicted path loss. A fixed-duration simulation uses this estimate alone. Predicted SONATE-2 simulations calculate loss from geometry.");
        field(Kind::choice,Field::tunnel_margin,regular_page,{882,88,138,28},"Margin",
              "Planning reserve, 6 dB by default. Use Indoor loss for building attenuation. Changing the reserve leaves simulated signal strength and the Auto pass minimum unchanged.");
        field(Kind::choice,Field::tunnel_indoor,regular_page,{1028,88,164,28},"Indoor loss",
              "Extra attenuation at the receiver in both planning and simulation. Avoid counting the same loss here and in Margin.");

        field(Kind::text,Field::tunnel_callsign,regular_page,{0,152,220,28},"Packet callsign",packet_help);
        field(Kind::choice,Field::tunnel_pass_use,regular_page,{228,152,228,28},"Pass use",
              "Auto schedules complete exchanges across at least half of Self's local pass, including replies and planned quiet slots. Other can rule out a pass but cannot move or shorten the plan. Page requires a complete page without the half-pass minimum. A percentage limits the span. Each continuation needs fresh approval.");
        field(Kind::choice,Field::tunnel_source,regular_page,{464,152,238,28},"Source",
              "Simulation uses a virtual receiving station. Live uses the paired IC-7100. Verify the active service and authorization before sending.");
        field(Kind::choice,Field::tunnel_spread,regular_page,{710,152,216,28},"Sim. spread");
        field(Kind::toggle,Field::tunnel_simulated_rx,regular_page,{934,152,258,28},"Show simulated RX",
              "Show or hide decoded simulation results in the inbox, including the latest successful simulation. A failed decode creates no message.");
        field(Kind::choice,Field::tunnel_sonate_profile,regular_page,{0,204,256,28},"SONATE profile",
              "Physical Auto tries Rapid (4 bytes at 38 dB-Hz), Balanced (2 bytes at 32 dB-Hz), then Sensitive (1 byte at 24 dB-Hz), using link reserve and expected distinct positions. Virtual Auto keeps its established choice. Rapid and Balanced use two active fields then one quiet field. Thresholds are after margin. Passive Auto listens for all three formats. Rapid always searches raw IF with carrier and paired sideband tracking, then retries unverified data with stored waveform history. A manually pinned profile must match at both ends. All fields remain 96 characters.");
        field(Kind::choice,Field::tunnel_reply_yield,regular_page,{264,204,132,28},"Usable replies",
              "Your assumed fraction of scheduled satellite replies that are usable at the ground station. Auto uses it to screen uplink opportunities, independently of downlink margin. Correlated reply gaps are shown separately.");
        field(Kind::toggle,Field::tunnel_multipass,regular_page,{751,188,120,24},"Next pass",
              "Allow the same sealed page to continue on a later pass. Each pass needs a fresh operator approval.");
        field(Kind::toggle,Field::tunnel_record_pass,regular_page,{879,188,139,24},"Record pass",
              "Opt in to a bounded, UTC-indexed receive recording for this SONATE pass. Status and saved path are reported after the pass.");
        field(Kind::toggle,Field::tunnel_monitor_echo,regular_page,{1026,188,166,24},"Decode echoes",
              "Decode the scheduled SONATE-2 return with the Wide IF receiver on the same radio. RX follows downlink Doppler with 12 kHz IF output. Wide IF searches for remaining frequency error. TX follows uplink Doppler independently in FM-D. IF inverted follows RX scan. This is opt-in and never schedules another transmission.");
        clock_status(regular_page,{710,152,482,36});

        button(Command::tunnel_full_map,regular_page,{0,234,316,26},"Full Map and Coordinates",
               "Set the uplink and optional downlink by preset, map or coordinates. Escape returns to Satellite.");
        button(Command::tunnel_replay_pass,regular_page,{324,234,178,26},"Replay pass…",
               "Choose Source → Simulation, then open a saved SONATE-2 capture.tsv with capture.f32le beside it. Uses the selected channel, key and profile. The receiver tracks the carrier in raw IF. USB audio uses recorded Doppler corrections when present. Replay never opens a radio or sends a reply.");
        auto map=plot(Bitmap::tunnel_map,Field::tunnel_map,regular_page,"Tunnel map",
            "Open Full Map and Coordinates to place either station.");
        map.wide_bitmap=true;
        add(map,{0,262,502,201});
        auto history=setting(Kind::scrollbar,Field::tunnel_history,regular_page,"Map time");
        history.horizontal_scrollbar=true;history.wheel_step=60;
        history.purpose=ControlPurpose::presentation;
        history.help="Preview the next 24 hours. The left edge follows the current station clock. The radio stays live.";
        add(history,{0,465,502,18});
        add(plot(Bitmap::tunnel_waterfall,Field::tunnel_waterfall,regular_page,"Receiver waterfall",
                 "Auto and 5× or slower show the tracked carrier and upper FM sideband. Historical search combines the phase and energy of repeated tones. At 1–3× the view shows demodulated FM audio."),
            {0,491,502,209});
        auto message=setting(Kind::text,Field::tunnel_message,regular_page,"Message");
        message.multiline=true;message.scrollable=true;message.tab_navigation=true;
        message.submit=Command::tunnel_transmit;message.byte_limit=65536;
        add(message,{520,236,418,126});
        add(relay_list(regular_page),{944,236,248,126});
        auto attachment=setting(Kind::text,Field::tunnel_attachment,regular_page,"Attachment");
        attachment.read_only=true;add(attachment,{520,382,474,28});
        button(Command::tunnel_attach_file,regular_page,{1002,382,190,28},"Attach file…");
        button(Command::tunnel_use_text,regular_page,{520,428,110,28},"Use text");
        button(Command::tunnel_listen,regular_page,{638,428,112,28},"Restart RX");
        button(Command::tunnel_transmit,regular_page,{758,428,120,28},"Transmit",send_help);
        button(Command::tunnel_transmit_noise,regular_page,{886,428,156,28},"Transmit noise",noise_help);
        button(Command::tunnel_cancel,regular_page,{1050,428,142,28},"Cancel");
        auto status=readout(Field::tunnel_status,regular_page,"Status");
        status.hide_label=true;add(status,{520,460,672,36});
        add(outlook(regular_page),{520,500,672,36});
        auto rate=readout(Field::tunnel_rate,regular_page,"Rate and security");
        rate.hide_label=true;add(rate,{520,540,672,38});
        auto received=setting(Kind::list,Field::tunnel_received,regular_page,"Received messages");
        received.activate_record=Command::copy_received_text;
        received.help="Double-click a signature-verified message to copy its text. Unsigned messages are read-only.";
        received.list_row_height=36;received.follow_tail=true;received.reveal_selection=true;
        received.empty_text="No received messages";
        add(received,{520,604,352,36});
        auto files=setting(Kind::list,Field::tunnel_files,regular_page,"Received files");
        files.list_row_height=30;files.empty_text="No received files";files.reveal_selection=true;
        add(files,{520,666,352,33});
        button(Command::tunnel_save,regular_page,{520,704,148,28},"Save selected…");
        field(Kind::choice,Field::tunnel_sim_pass,regular_page,{676,720,196,28},"Simulated pass",
              "Predicted pass assumes a 10° tree line. Clear horizon uses 5°. SONATE-2 geometry assumes a 500 mW spacecraft output and modeled ground verticals. Check relay activation separately. Tumble adds 5°/s rotation. Fixed durations use the manual loss.");
        field(Kind::choice,Field::tunnel_blocked_edges,regular_page,{888,714,146,28},"Blocked each end",
              "Extra simulated loss at each horizon. Auto favors 50× when the clear interval is too short for 100× and both meet reserve. Simulation also removes those replies.");
        field(Kind::choice,Field::tunnel_volume,regular_page,{1046,714,146,28},"TX Volume",
              "Live audio drive only. Simulation assumes nominal uplink AFSK deviation. TX power controls the modeled SONATE-2 uplink.");
        add(plot(Bitmap::tunnel_cpu,Field::tunnel_cpu_plot,regular_page,"CPU utilization",
                 "Receiver CPU assignment and utilization."),{888,584,146,108});
        add(plot(Bitmap::tunnel_gpu,Field::tunnel_gpu_plot,regular_page,"GPU utilization",
                 "Receiver GPU assignment and utilization."),{1046,584,146,108});

        // Developer Live / Test retains monitoring while a selected draft is sent.
        auto dev=[&](Control c,Rect r) {c.developer_only=true;add(c,r);};
        auto live_field=[&](Kind k,Field f,Rect r,const char* label,const char* help="") {
            dev(setting(k,f,live_page,label,help),r);
        };
        auto live_action=[&](Command c,Rect r,const char* label,const char* help="") {
            dev(action(c,live_page,label,help),r);
        };
        live_field(Kind::choice,Field::tunnel_target,{0,24,260,28},"Target",target_help);
        live_field(Kind::choice,Field::tunnel_divider,{268,24,154,28},"Rate divider",rate_help);
        live_field(Kind::toggle,Field::tunnel_test_to_fail,{430,24,156,28},"Test to fail",
                   "Repeat the selected tests until Stop tests. Only failed trials are logged.");
        live_field(Kind::toggle,Field::tunnel_monitor_echo,{594,24,198,28},"Decode live echoes",
                   "Opt in to decoding delayed simplex returns during an ordinary scheduled pass or Developer test. Receive decoding never schedules a transmission.");
        live_field(Kind::text,Field::tunnel_callsign,{800,24,194,28},"Packet callsign",packet_help);
        live_field(Kind::toggle,Field::tunnel_simulated_rx,{594,24,198,28},"Show simulated RX");
        live_action(Command::tunnel_listen,{1002,24,190,28},"Restart RX");
        live_action(Command::tunnel_suite_sonate2,{0,88,162,30},"Test SONATE-2",
                    "Test the standard divider grid. For a scheduled 96-character page select Simulation, SONATE-2 and Auto, then Transmit.");
        live_action(Command::tunnel_suite_iss,{340,88,162,30},"Test ISS");
        live_action(Command::tunnel_suite_all,{510,88,162,30},"Test all targets");
        live_action(Command::tunnel_suite_stop,{680,88,126,30},"Stop tests");
        live_field(Kind::choice,Field::tunnel_spread,{814,88,176,30},"Spread");
        live_field(Kind::choice,Field::tunnel_source,{998,88,194,30},"Source");
        clock_status(live_page,{0,144,1192,28});
        auto live_message=setting(Kind::text,Field::tunnel_message,live_page,"Message draft");
        live_message.multiline=true;live_message.scrollable=true;live_message.tab_navigation=true;
        live_message.submit=Command::tunnel_transmit;live_message.byte_limit=65536;
        dev(live_message,{0,196,426,88});
        dev(relay_list(live_page),{432,196,248,88});
        live_action(Command::tunnel_transmit,{0,292,130,28},"Transmit",send_help);
        live_action(Command::tunnel_transmit_noise,{138,292,160,28},"Transmit noise",noise_help);
        live_action(Command::tunnel_cancel,{306,292,112,28},"Cancel");
        auto live_status=readout(Field::tunnel_status,live_page,"Live status");
        live_status.hide_label=true;dev(live_status,{0,326,680,42});
        auto live_rate=readout(Field::tunnel_rate,live_page,"Rate and security");
        live_rate.hide_label=true;dev(live_rate,{0,372,680,42});
        auto results=readout(Field::tunnel_suite_results,live_page,"Test suite results");
        results.byte_limit=fast_suite_log_byte_limit;
        dev(outlook(live_page),{0,418,680,44});
        dev(results,{0,486,680,182});
        dev(plot(Bitmap::tunnel_waterfall,Field::tunnel_waterfall,live_page,"Test waterfall",
                 "Auto and 5× or slower show the upper sideband after Doppler tracking. At 1–3× the view shows demodulated FM audio."),{694,180,498,294});
        dev(plot(Bitmap::tunnel_cpu,Field::tunnel_cpu_plot,live_page,"CPU utilization",
                 "Test receiver CPU assignment and utilization."),{694,488,242,180});
        dev(plot(Bitmap::tunnel_gpu,Field::tunnel_gpu_plot,live_page,"GPU utilization",
                 "Test receiver GPU assignment and utilization."),{950,488,242,180});
        return out;
    }();
    return data;
}
}

Rect bounds(const Control& c,Rect page) {
    const auto& data=definitions();
    auto it=std::find_if(data.controls.begin(),data.controls.end(),[&](const auto& item){return &item==&c;});
    if(it==data.controls.end())it=std::find_if(data.controls.begin(),data.controls.end(),[&](const auto& item) {
        return item.page==c.page&&item.kind==c.kind&&item.field==c.field&&
               item.command==c.command&&item.bitmap==c.bitmap&&item.label==c.label;
    });
    if(it==data.controls.end())return {};
    const auto cell=data.cells[static_cast<std::size_t>(it-data.controls.begin())];
    const int gw=std::max(0,page.w-16),gh=std::max(design_height,page.h);
    const auto x=[&](int v){return static_cast<int>(std::int64_t(v)*gw/design_width);};
    const auto y=[&](int v){return static_cast<int>(std::int64_t(v)*gh/design_height);};
    const int h=cell.h<=30?cell.h:y(cell.y+cell.h)-y(cell.y);
    return {page.x+8+x(cell.x),page.y+y(cell.y),
            std::max(0,x(cell.x+cell.w)-x(cell.x)-8),h};
}

bool owns(Field f) {return (f>=Field::tunnel_channel&&f<=Field::tunnel_matches&&f!=Field::retired_tunnel_converter)||
    f==Field::tunnel_radius||f==Field::tunnel_relays||f==Field::tunnel_outlook||
    f==Field::tunnel_map_projection||f==Field::tunnel_map_rotation||f==Field::tunnel_history||
    f==Field::tunnel_sonate_profile||f==Field::tunnel_reply_yield||
    f==Field::tunnel_multipass||f==Field::tunnel_record_pass;}
bool owns(Command c) {
    return (c>=Command::tunnel_suggest_channel&&c<=Command::tunnel_suite_stop)||c==Command::tunnel_replay_pass;
}
const std::vector<Control>& screen() {return definitions().controls;}
}
