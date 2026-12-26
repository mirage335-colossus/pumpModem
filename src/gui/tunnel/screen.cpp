#include "screen.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace datapump::gui::tunnel_ui {
using namespace ui;

namespace {
constexpr int design_width=1200,design_height=724;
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
        constexpr auto rate_help="Auto listens for both 100× and 50×. On the first usable pass it prefers 100× when the message fits, then 50×. Auto and 5× or slower use historical sideband search. Manual 1–3× uses FM-D. All uplinks use FM-D.";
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
        auto maintenance=[&](Page page,int y) {
            auto place=[&](Control c,Rect cell) {c.developer_only=page==live_page;add(c,cell);};
            place(setting(Kind::choice,Field::tunnel_acquisition,page,"RX scan",
                "Use narrow USB-D or the IC-7100 wide IF output centered at 12 kHz. Select inverted IF if the receiver reverses the spectrum."),
                {0,y,176,28});
            place(setting(Kind::toggle,Field::tunnel_probes,page,"Active probes",
                "Choose a specific active relay and fixed power. Verify authorization, set your callsign, arm probes and start Listen. After three quiet monitored passes on this relay without a received Tunnel message, and when passive RF is insufficient, a quiet minute can allow up to 12 short APRS packets across the pass for Doppler measurements. Probes pause for outside activity and in-progress Tunnel reception. Stop listening to disarm."),
                {184,y,170,28});
            place(setting(Kind::toggle,Field::tunnel_prior_quiet,page,"Confirm 3 quiet passes",
                "Check only if you have already monitored three quiet passes on this relay without a Satellite Tunnel message. This one-use confirmation skips the initial three-pass monitored wait and is consumed when Listen starts. Check again for a later run. A recent or in-progress Tunnel reception still blocks probes. The checkbox is cleared if probes are turned off or the relay changes, and is disabled while a job is running."),
                {184,y+31,170,20});
            place(setting(Kind::choice,Field::tunnel_vlf,page,"VLF converter",
                "Leave Off for direct reception. For VLF time signals below the radio's tuning range, choose the offset of an external VLF-only upconverter. Other bands use direct reception."),
                {362,y,166,28});
            auto clock=readout(Field::tunnel_clock_status,page,"Auto clock");
            clock.help="Enable Auto clock on Screensaver to collect terrestrial time signals between passes. Clear received rejects a pending clock update.";
            place(clock,{536,y,656,44});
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

        field(Kind::choice,Field::tunnel_target,regular_page,{0,88,272,28},"Target / tracking",
              "Auto follows supported visible Tunnel targets. Targets include ISS 145, ISS 437, SONATE-2 and AO-129. No ground digipeater has been verified for this list. Unsupported rate dividers are disabled for each satellite.");
        field(Kind::choice,Field::tunnel_divider,regular_page,{280,88,150,28},"Rate divider",rate_help);
        field(Kind::choice,Field::tunnel_power,regular_page,{438,88,128,28},"TX power");
        field(Kind::choice,Field::tunnel_downlink_loss,regular_page,{574,88,146,28},"Downlink loss");
        button(Command::tunnel_full_map,regular_page,{728,88,136,28},"Full map","Expand the map. Escape returns to Satellite.");
        field(Kind::choice,Field::tunnel_margin,regular_page,{872,88,144,28},"Margin");
        field(Kind::choice,Field::tunnel_indoor,regular_page,{1024,88,168,28},"Indoor loss");

        field(Kind::text,Field::tunnel_callsign,regular_page,{0,152,166,28},"Station callsign",
              "Required AX.25 source for each send, including test packets. Use uppercase letters and digits with an optional SSID from -0 to -15.");
        field(Kind::choice,Field::tunnel_pass_use,regular_page,{170,152,152,28},"Pass use",
              "Auto uses a read-only page for unsigned text up to 16 bytes at 5× and slower. Extra 50× and 100× replies protect against blocked portions of a pass.");
        field(Kind::choice,Field::tunnel_source,regular_page,{326,152,150,28},"Source",
              "Simulation uses a virtual receiving station. Live uses the paired IC-7100. Verify the active service and authorization before sending.");
        field(Kind::choice,Field::tunnel_spread,regular_page,{480,152,138,28},"Sim. spread");
        field(Kind::toggle,Field::tunnel_simulated_rx,regular_page,{622,152,161,28},"Show simulated RX",
              "Also display the simulated remote receiver's decoded text and files in the inbox. Off by default.");
        auto coordinate=[&](Field f,int x,const char* label) {
            auto c=setting(Kind::text,f,regular_page,label);
            c.developer_only=true;c.byte_limit=32;
            add(c,{x,152,102,28});
        };
        coordinate(Field::tunnel_latitude,786,"TX lat");
        coordinate(Field::tunnel_longitude,888,"TX lon");
        coordinate(Field::tunnel_rx_latitude,990,"RX lat");
        coordinate(Field::tunnel_rx_longitude,1092,"RX lon");
        maintenance(regular_page,202);

        button(Command::tunnel_pick_up,regular_page,{0,258,166,28},"Uplink site","Click the map to place your station.");
        button(Command::tunnel_pick_down,regular_page,{166,258,170,28},"Downlink site","Click the map to place the intended receiving station.");
        button(Command::tunnel_clear_down,regular_page,{336,258,166,28},"Clear downlink","Plan for local coverage only.");
        auto map=plot(Bitmap::tunnel_map,Field::tunnel_map,regular_page,"Tunnel map",
            "Choose Uplink site or Downlink site, then click the map. Right-click places your station directly.");
        map.pointer_coordinates=true;map.secondary_pointer=true;map.wide_bitmap=true;
        add(map,{0,290,502,142});
        add(plot(Bitmap::tunnel_waterfall,Field::tunnel_waterfall,regular_page,"Receiver waterfall",
                 "Auto and 5× or slower show the tracked carrier and upper FM sideband. Historical search combines the phase and energy of repeated tones. At 1–3× the view shows demodulated FM audio."),
            {0,440,502,228});
        auto message=setting(Kind::text,Field::tunnel_message,regular_page,"Message");
        message.multiline=true;message.scrollable=true;message.tab_navigation=true;
        message.submit=Command::tunnel_transmit;message.byte_limit=65536;
        add(message,{520,268,672,70});
        auto attachment=setting(Kind::text,Field::tunnel_attachment,regular_page,"Attachment");
        attachment.read_only=true;add(attachment,{520,358,474,28});
        button(Command::tunnel_attach_file,regular_page,{1002,358,190,28},"Attach file…");
        button(Command::tunnel_use_text,regular_page,{520,404,110,28},"Use text");
        button(Command::tunnel_listen,regular_page,{638,404,112,28},"Listen/stop");
        button(Command::tunnel_transmit,regular_page,{758,404,120,28},"Transmit");
        button(Command::tunnel_transmit_noise,regular_page,{886,404,156,28},"Transmit noise");
        button(Command::tunnel_cancel,regular_page,{1050,404,142,28},"Cancel");
        auto status=readout(Field::tunnel_status,regular_page,"Status");
        status.hide_label=true;add(status,{520,466,672,42});
        auto rate=readout(Field::tunnel_rate,regular_page,"Rate and security");
        rate.hide_label=true;add(rate,{520,512,672,42});
        auto received=setting(Kind::list,Field::tunnel_received,regular_page,"Received messages");
        received.list_row_height=36;received.follow_tail=true;received.reveal_selection=true;
        received.empty_text="No received messages";
        add(received,{520,580,352,36});
        auto files=setting(Kind::list,Field::tunnel_files,regular_page,"Received files");
        files.list_row_height=30;files.empty_text="No received files";files.reveal_selection=true;
        add(files,{520,642,352,33});
        button(Command::tunnel_save,regular_page,{520,680,148,28},"Save selected…");
        field(Kind::choice,Field::tunnel_sim_pass,regular_page,{676,696,196,28},"Simulated pass",
              "Predicted pass uses common coverage above a 10° tree line. Choose a fixed duration to reproduce a test.");
        field(Kind::choice,Field::tunnel_blocked_edges,regular_page,{888,690,146,28},"Blocked each end",
              "Extra simulated loss at each horizon. Auto favors 50× when the clear interval is too short for 100× and both meet reserve. Simulation also removes those replies.");
        field(Kind::choice,Field::tunnel_volume,regular_page,{1046,690,146,28},"TX Volume");
        add(plot(Bitmap::tunnel_cpu,Field::tunnel_cpu_plot,regular_page,"CPU utilization",
                 "Receiver CPU assignment and utilization."),{888,560,146,108});
        add(plot(Bitmap::tunnel_gpu,Field::tunnel_gpu_plot,regular_page,"GPU utilization",
                 "Receiver GPU assignment and utilization."),{1046,560,146,108});

        // Developer Live / Test retains monitoring while a selected draft is sent.
        auto dev=[&](Control c,Rect r) {c.developer_only=true;add(c,r);};
        auto live_field=[&](Kind k,Field f,Rect r,const char* label,const char* help="") {
            dev(setting(k,f,live_page,label,help),r);
        };
        auto live_action=[&](Command c,Rect r,const char* label,const char* help="") {
            dev(action(c,live_page,label,help),r);
        };
        live_field(Kind::choice,Field::tunnel_target,{0,24,260,28},"Target");
        live_field(Kind::choice,Field::tunnel_divider,{268,24,154,28},"Rate divider",rate_help);
        live_field(Kind::toggle,Field::tunnel_test_to_fail,{430,24,156,28},"Test to fail");
        live_field(Kind::toggle,Field::tunnel_monitor_echo,{594,24,198,28},"Decode live echoes",
                   "Developer testing keeps receive enabled through the final delayed simplex echo. Ordinary TX blanks its local echo window. Reception never triggers a transmission.");
        live_field(Kind::text,Field::tunnel_callsign,{800,24,194,28},"Station callsign");
        live_field(Kind::toggle,Field::tunnel_simulated_rx,{594,24,198,28},"Show simulated RX");
        live_action(Command::tunnel_listen,{1002,24,190,28},"Listen/stop");
        live_action(Command::tunnel_suite_sonate2,{0,88,162,30},"Test SONATE-2",
                    "Run each supported rate divider and at least ten downlink-loss points across shortest, 10%, 25%, 50% and 75% pass use.");
        live_action(Command::tunnel_suite_ao129,{170,88,162,30},"Test AO-129");
        live_action(Command::tunnel_suite_iss,{340,88,162,30},"Test ISS");
        live_action(Command::tunnel_suite_all,{510,88,162,30},"Test all targets");
        live_action(Command::tunnel_suite_stop,{680,88,126,30},"Stop tests");
        live_field(Kind::choice,Field::tunnel_spread,{814,88,176,30},"Spread");
        live_field(Kind::choice,Field::tunnel_source,{998,88,194,30},"Source");
        maintenance(live_page,142);
        auto live_message=setting(Kind::text,Field::tunnel_message,live_page,"Message draft");
        live_message.multiline=true;live_message.scrollable=true;live_message.tab_navigation=true;
        live_message.submit=Command::tunnel_transmit;live_message.byte_limit=65536;
        dev(live_message,{0,208,680,76});
        live_action(Command::tunnel_transmit,{0,292,130,28},"Transmit");
        live_action(Command::tunnel_transmit_noise,{138,292,160,28},"Transmit noise");
        live_action(Command::tunnel_cancel,{306,292,112,28},"Cancel");
        auto live_status=readout(Field::tunnel_status,live_page,"Live status");
        live_status.hide_label=true;dev(live_status,{0,326,680,42});
        auto live_rate=readout(Field::tunnel_rate,live_page,"Rate and security");
        live_rate.hide_label=true;dev(live_rate,{0,372,680,42});
        auto results=readout(Field::tunnel_suite_results,live_page,"Test suite results");
        results.byte_limit=fast_suite_log_byte_limit;
        dev(results,{0,440,680,228});
        dev(plot(Bitmap::tunnel_waterfall,Field::tunnel_waterfall,live_page,"Test waterfall",
                 "Auto and 5× or slower show the upper sideband after Doppler tracking. At 1–3× the view shows demodulated FM audio."),{694,194,498,280});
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

bool owns(Field f) {return f>=Field::tunnel_channel&&f<=Field::tunnel_monitor_echo;}
bool owns(Command c) {return c>=Command::tunnel_suggest_channel&&c<=Command::tunnel_suite_stop;}
const std::vector<Control>& screen() {return definitions().controls;}
}
