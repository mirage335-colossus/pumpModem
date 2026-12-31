#include "screen.hpp"
#include "datapump/legacy/practice.hpp"
#include <array>
namespace datapump::gui::legacy_ui {
using namespace ui;
namespace {
Control placed(Kind kind,Field field,const char* label,Slot slot,Page page=Page::console,
               const char* help="") {
    Control c{kind,field,Command::none,Bitmap::none,page,0,label};
    c.slot=slot;c.scope=ScreenScope::legacy;c.help=help;
    c.persistent=slot==Slot::clear||slot==Slot::ft_intensive||slot==Slot::gpu;
    c.purpose=(slot==Slot::legacy_transmit||slot==Slot::clear)?ControlPurpose::operation:
        kind==Kind::text||kind==Kind::list?ControlPurpose::content:ControlPurpose::setup;
    if(slot==Slot::legacy_profile||slot==Slot::legacy_carrier||slot==Slot::legacy_squelch||slot==Slot::legacy_volume||
       slot==Slot::gpu||slot==Slot::ft_intensive)
        c.purpose=ControlPurpose::operating_parameter;
    c.open_upward=slot==Slot::legacy_squelch||slot==Slot::legacy_volume||
                  (page==Page::legacy_map&&kind==Kind::choice);
    return c;
}
Control action(Command command,const char* label,Slot slot,Page page=Page::console,const char* help="") {
    auto c=placed(Kind::action,Field::count,label,slot,page,help);
    c.command=command;return c;
}
Control correction_snapshot(Field field,const char* label,Slot slot) {
    auto c=placed(Kind::text,field,label,slot,Page::legacy_map,
        "Drag to select, or select all and copy. Clear Select text to return to live checkmarks.");
    c.read_only=c.scrollable=c.multiline=c.copy_selection=true;
    c.font_size=12;
    return c;
}
Control ft_slot(Page page,Slot slot=Slot::none) {
    auto c=placed(Kind::choice,Field::legacy_ft_slot,"FT TX slot (UTC)",slot,page,
        "Choose Next available, Even or Odd for FT4/FT8 on Console, Templates or Satellite. "
        "Satellite can also tune to a recent decoded signal and select its opposite TX period. The draft stays unchanged.");
    c.purpose=ControlPurpose::operating_parameter;
    return c;
}
void add_operating_screen(std::vector<Control>& controls,Page page) {
    using F=Field;
    using C=Command;
    const auto source_count=controls.size();
    int notice_height=0;
    auto add=[&](Control c,Rect cell) {
        cell.y+=notice_height;
        c.page=page;c.slot=Slot::none;c.page_cell=cell;c.row=cell.y;
        c.persistent=false;c.unslotted_height=cell.h;
        controls.push_back(c);
    };
    auto setting=[&](Kind kind,F field,Rect cell,const char* label,const char* help) {
        auto c=placed(kind,field,label,Slot::none,page,help);
        c.purpose=ControlPurpose::operating_parameter;
        if(kind==Kind::text)c.byte_limit=field==F::legacy_sat_port?256:32;
        add(c,cell);
    };
    auto button=[&](C command,Rect cell,const char* label,const char* help) {
        auto c=action(command,label,Slot::none,page,help);
        c.purpose=ControlPurpose::operation;
        add(c,cell);
    };
    auto readout=[&](F field,Rect cell,const char* label,const char* help) {
        auto c=placed(Kind::text,field,label,Slot::none,page,help);
        c.purpose=ControlPurpose::presentation;
        c.multiline=c.read_only=c.scrollable=true;c.hide_label=field==F::legacy_sat_status;
        c.byte_limit=4096;
        add(c,cell);
    };
    // Use the same text policy, shortcuts, waterfall gestures and history
    // as Console. Only placement and the local radio context differ.
    auto shared=[&](Slot slot,Rect cell) {
        for(std::size_t i=0;i<source_count;++i)
            if(controls[i].page==Page::console&&controls[i].slot==slot)add(controls[i],cell);
    };
    auto operating_controls=[&](int row) {
        shared(Slot::legacy_profile,{0,row,244,28});
        shared(Slot::legacy_carrier,{244,row,147,28});
        shared(Slot::legacy_volume,{391,row,163,28});
        shared(Slot::legacy_squelch,{554,row,147,28});
        shared(Slot::legacy_live,{701,row,100,28});
        shared(Slot::legacy_read_labels,{801,row,175,28});
        shared(Slot::legacy_transmit,{976,row,204,28});
        const int plot=row+58;
        shared(Slot::legacy_waterfall,{0,plot,510,640-plot});
        shared(Slot::legacy_history_scroll,{510,plot,30,640-plot});
        if(page==Page::legacy_templates) {
            // Keep the draft in sight alongside Transmit even at minimum height.
            shared(Slot::legacy_text,{540,plot,640,76});
            shared(Slot::legacy_transcript,{540,plot+102,640,640-plot-102});
        } else {
            shared(Slot::legacy_transcript,{540,plot,640,78});
            shared(Slot::legacy_text,{540,578,640,62});
        }
        shared(Slot::legacy_console_status,{0,646,725,32});
        shared(Slot::legacy_signature,{725,646,160,32});
        shared(Slot::legacy_duration,{885,646,295,32});
    };
    if(page==Page::legacy_templates) {
        setting(Kind::text,F::legacy_callsign,{0,22,235,28},"My callsign",
            "Shared with Console and Web of trust. Enter your own callsign.");
        setting(Kind::text,F::legacy_template_grid,{235,22,221,28},"Grid (auto if blank)",
            "Four-character Maidenhead grid, e.g. EM10. Blank uses the applied satellite station when available.");
        setting(Kind::text,F::legacy_template_other,{456,22,256,28},"Other callsign",
            "Type the station you want to address. Received text is never copied here.");
        auto preview=[&](F field,int y,const char* label) {
            auto c=placed(Kind::text,field,label,Slot::none,page);
            c.read_only=c.hide_label=true;c.font_size=16;c.byte_limit=96;
            c.purpose=ControlPurpose::presentation;
            add(c,{130,y,582,32});
        };
        button(C::legacy_use_cq,{0,61,130,32},"Use CQ","Replace the draft with this CQ. Review it before transmitting.");
        preview(F::legacy_template_cq,61,"CQ preview");
        button(C::legacy_use_73,{0,101,130,32},"Use 73","Replace the draft with this sign-off. Review it before transmitting.");
        preview(F::legacy_template_73,101,"73 preview");
        readout(F::legacy_template_context,{718,22,462,111},"Operating context",
            "The radio follows the originating Console or Satellite view. Check tuning before transmitting.");
        add(ft_slot(page),{0,160,210,28});
        shared(Slot::legacy_ft_status,{210,160,970,28});
        operating_controls(214);
        return;
    }
    setting(Kind::choice,F::legacy_sat_operation,{0,22,245,28},"Operation",
        "Use the radio microphone, speaker and PTT for voice. Legacy data uses USB-D and the built-in USB audio interface. Beacon learns from direct CW passes. Maintain predictions listens across eligible LEO downlinks, beacons and passband signals; it is receive-only and follows the selected satellite or all LEO passes in Auto.");
    setting(Kind::choice,F::legacy_sat_target,{245,22,222,28},"Satellite",
        "Choose Auto to follow an eligible pass or choose a satellite to wait for that target.");
    setting(Kind::text,F::legacy_sat_offset,{467,22,160,28},"Offset (Hz)",
        "Clear for Auto or enter 0 for the nominal channel, then Apply. A signed offset moves the paired channel on a linear relay, "
        "or only RX for FM and beacons. QO-100 uses the chosen mode's channel. Scale clicks retain RX calibration and apply to one "
        "satellite and operation. Typed offsets carry across targets. Doppler tracking stays automatic.");
    button(C::legacy_sat_apply,{627,22,101,28},"Apply",
        "Apply the downlink offset and station settings. Reload local predictions.");
    setting(Kind::choice,F::legacy_sat_power,{728,22,128,28},"TX power",
        "Auto applies the shared VHF/UHF elevation power profile to linear relays with the Legacy 5° ramp. FM and digipeater uplinks use 50 W PEP. Percent options scale those automatic levels. Fixed watt options request the selected PEP; actual RF depends on radio calibration and the station antenna. QO-100 remains receive-only on the IC-7100 path. Legacy does not apply automatic courtesy.");
    button(C::legacy_sat_listen,{856,22,164,28},"Start tracking",
        "Follow the selected pass over USB. Tracking alone never keys the transmitter.");
    auto scope=placed(Kind::choice,F::legacy_sat_pass_scope,"Pass list",Slot::none,page,
        "All passes shows every satellite on the map above the elevation cutoff. Match radio limits the list to the selected operation and target. Neither changes tuning.");
    scope.purpose=ControlPurpose::presentation;
    add(scope,{1020,22,160,28});
    auto clock=placed(Kind::label,F::count,"Auto clock",Slot::none,page,satellite_clock_help);
    clock.purpose=ControlPurpose::presentation;clock.font_size=12;
    add(clock,{0,53,130,22});
    auto clock_status=placed(Kind::label,F::satellite_clock_status,"",Slot::none,page,satellite_clock_help);
    clock_status.purpose=ControlPurpose::presentation;clock_status.font_size=12;
    add(clock_status,{130,53,1050,22});
    // Move the map and operating area together to preserve their height.
    notice_height=25;

    auto map=placed(Kind::bitmap,F::count,"Live satellite map",Slot::none,page,
        "Click a satellite to track it. Right-click to set your station. Rings show geometric reach at the minimum elevation. "
        "The white diamond marks the station. Green locations are received reports and do not confirm which relay was used.");
    map.bitmap=Bitmap::legacy_sat_map;
    map.pointer_coordinates=map.secondary_pointer=map.wide_bitmap=map.hide_label=true;
    map.purpose=ControlPurpose::presentation;
    add(map,{0,53,644,249});
    auto timeline=placed(Kind::scrollbar,F::legacy_sat_history,"Map time",Slot::none,page,
        "Drag right to preview the next 24 hours. Release to follow the virtual clock, or play at 1× with a physical radio. The left edge returns to live time. The radio stays live.");
    timeline.purpose=ControlPurpose::presentation;timeline.horizontal_scrollbar=true;timeline.wheel_step=60;
    add(timeline,{0,303,644,17});
    auto tab=[&](C command,Rect cell,const char* label,const char* help) {
        auto c=action(command,label,Slot::none,page,help);
        c.purpose=ControlPurpose::presentation;
        add(c,cell);
    };
    tab(C::legacy_sat_satellites,{644,53,184,22},"Satellites","Show satellite selection.");
    tab(C::legacy_sat_passes,{828,53,164,22},"Passes","Preview the next 24 hours. Use Pass list to filter by operation and target.");
    tab(C::legacy_sat_setup,{992,53,188,22},"Setup","Show station settings and operating notes.");
    auto list=placed(Kind::list,F::legacy_sat_list,"Satellites · click to select",Slot::none,page,
        "Choose a satellite to follow. Elevation and RX dial (MHz) are live predictions. FT rates popularity. N/A means no applicable FT path. Start and RX Doppler are estimated uncertainties at rise and peak for the current or next pass in 24 h. Without a pass, Doppler is for now. Orbit and site contributions are in Hz. Hist. uses archived orbit comparisons. Beacon observations can refine the orbit.");
    list.list_row_height=40;list.scrollable=list.hide_label=true;
    add(list,{644,78,536,237});
    auto passes=placed(Kind::list,F::legacy_sat_passes,"Predicted passes",Slot::none,page,
        "Station time, peak, duration and wait. Estimated start and peak RX Doppler uncertainties include orbit and site radius, shown separately in Hz. Hist. uses archived orbit comparisons. FT rates popularity. /run shows public FT4 contacts per reported run (Dec 2026). N/A means no applicable FT path. A dash means no reliable crossing. Select a pass to preview its peak. The radio stays live.");
    passes.list_row_height=40;passes.scrollable=passes.hide_label=true;
    passes.purpose=ControlPurpose::presentation;
    add(passes,{644,78,536,237});
    // Station setup replaces the list, leaving the map and live controls
    // in place through pending edits, disconnection and reacquisition.
    setting(Kind::text,F::legacy_sat_latitude,{644,96,170,28},"Latitude °",
        "Station latitude in degrees north. Use negative values south of the equator.");
    controls.back().developer_only=true;
    setting(Kind::text,F::legacy_sat_longitude,{814,96,182,28},"East longitude °",
        "Station longitude in degrees east. Use negative values west of Greenwich.");
    controls.back().developer_only=true;
    setting(Kind::choice,F::legacy_sat_minimum,{996,96,184,28},"Min. elevation",
        "Track above this elevation. Trees and terrain can obstruct low passes.");
    setting(Kind::text,F::legacy_sat_port,{644,142,328,28},"IC-7100 USB port",
        "Leave blank for automatic detection or enter the local CI-V A port. The built-in sound card is paired by USB.");
    setting(Kind::choice,F::legacy_sat_trim_target,{644,188,176,28},"Trim for",
        "Choose the satellite mode to calibrate. Apply edits before switching. Values remain local to this Satellite panel.");
    setting(Kind::text,F::legacy_sat_rx_trim,{820,188,180,28},"RX trim Hz",
        "Auto uses the starting estimate. Enter a signed receive correction in Hz in the spacecraft frame. It leaves the uplink unchanged. Beacons use their own reference.");
    setting(Kind::text,F::legacy_sat_tx_trim,{1000,188,180,28},"TX trim Hz",
        "Signed uplink correction in Hz before Doppler for all linear modes. Use an independently measured local return. Zero leaves the automatic pairing unchanged.");
    setting(Kind::text,F::legacy_sat_qo_rx_lo,{644,234,126,28},"RX LO MHz",
        "QO-100 low-side downconverter oscillator in MHz. Leave blank until the receiver chain is configured.");
    setting(Kind::text,F::legacy_sat_qo_tx_lo,{770,234,126,28},"TX LO MHz",
        "QO-100 low-side upconverter oscillator in MHz. Leave blank for receive only.");
    setting(Kind::text,F::legacy_sat_qo_gain,{896,234,132,28},"TX net dB",
        "Blank follows the radio bar. Override with measured total exciter-to-uplink EIRP gain in dB, including converter, amplifier, feedline and antenna.");
    setting(Kind::choice,F::legacy_sat_qo_monitor,{1028,234,152,28},"QO monitoring",
        "Choose duplex only with an independent receiver monitoring your return below beacon strength. Reduce power immediately on LEILA. Operate attended.");
    readout(F::legacy_sat_detail,{644,280,536,42},"Station and operating notes",
        "Check the satellite operating schedule and listen before calling.");
    readout(F::legacy_sat_status,{0,322,590,68},"Pass and radio",
        "Live pass and radio state. Wait for confirmed tuning before using the microphone.");
    setting(Kind::choice,F::legacy_sat_orbit,{590,339,104,28},"Orbit",
        "Show LEO or GEO satellites on this Legacy map and in its pass list.");
    setting(Kind::choice,F::legacy_sat_projection,{694,339,157,28},"Map view",
        "Show the world, globe, local sky or a satellite footprint with the chosen compass bearing up. Drag the globe or sky to rotate.");
    button(C::legacy_sat_full_map,{851,339,156,28},"Full map","Expand the satellite map. Press Escape to return.");
    add(ft_slot(page),{1007,339,173,28});
    shared(Slot::legacy_ft_status,{590,369,590,22});
    operating_controls(417);
}
}
bool owns(Field field) {
    return field==Field::legacy_ten_mhz_reference||field==Field::legacy_ft_satellites||
        field==Field::legacy_gnss_write||field==Field::legacy_gnss_status||
        (field>=Field::legacy_profile&&field<=Field::legacy_mono)||
        (field>=Field::legacy_template_grid&&field<=Field::legacy_template_context)||
        (field>=Field::legacy_callsign&&field<=Field::legacy_sending_status)||
        (field>=Field::legacy_sat_operation&&field<=Field::legacy_ft_status)||field==Field::legacy_sat_gain||
        field==Field::legacy_sat_orbit||field==Field::legacy_sat_radius||
        field==Field::legacy_sat_trim_target||field==Field::legacy_sat_rx_trim||field==Field::legacy_sat_tx_trim||
        (field>=Field::legacy_sat_qo_rx_lo&&field<=Field::legacy_sat_qo_monitor);
}
bool owns(Command command) {
    return command==Command::legacy_transmit||command==Command::legacy_use_cq||command==Command::legacy_use_73||
        command==Command::legacy_gnss_apply||command==Command::legacy_gnss_park||
        (command>=Command::legacy_map_reports&&command<=Command::legacy_ft_cal_scan)||
        (command>=Command::legacy_open_keys&&command<=Command::legacy_sending_check)||
        (command>=Command::legacy_sat_apply&&command<=Command::legacy_sat_setup)||
        (command>=Command::legacy_scan_add&&command<=Command::legacy_scan_start);
}
OverlayDefinition practice_guide(bool reversed) {
    OverlayDefinition view;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    view.policy.services=OverlayServices::defer;
    constexpr int inset=28;
    auto add=[&](Kind kind,const char* label,OverlayPlacement placement,int font=14)->Control& {
        auto& c=view.controls.emplace_back(kind,Field::count);
        c.scope=ScreenScope::legacy;c.label=label;c.placement=placement;c.font_size=font;
        c.instance=static_cast<unsigned>(view.controls.size());
        c.purpose=kind==Kind::label?ControlPurpose::presentation:ControlPurpose::operation;
        return c;
    };
    auto line=[&](const char* text,int top,int font=14) {
        add(Kind::label,text,{.left=inset,.top=top,.right=inset,.height=24},font);
    };
    line("Morse practice · Keyer guide",20,22);
    line(reversed?"Right = dot, Left = dash. Swap paddles reverses the arrows and on-screen buttons.":
                  "Left = dot, Right = dash. Swap paddles reverses the arrows and on-screen buttons.",57);
    line("Classic (default)   Tap either paddle once for one dot or dash.",98);
    line("Single lever   Hold one paddle to repeat. If both are held, the first wins.",132);
    line("Iambic A   Hold either to repeat, or both to alternate. Release both to finish the mark.",166);
    line("Iambic B   Like A, but releasing both during a mark adds the opposite mark.",200);
    line("Ultimatic   Hold both to repeat the paddle pressed last.",234);
    line("Bug   Hold the dot paddle for automatic dots. Time dashes by holding the dash paddle.",268);
    line("Sideswiper   Key both paddles by hand. Hold and release each mark yourself.",302);
    line("Down = straight key. Hold for a mark, release for silence.",348);
    line("Up = inverted key. Hold for silence, release for a mark. Press Down to exit.",376);
    line("Click the waterfall after editing. Auto uses your straight-key speed or 15 WPM.",404);
    line(reversed?"Try Iambic A at 15 WPM. Hold Right, add Left, then release both during the dash for A (.-).":
                  "Try Iambic A at 15 WPM. Hold Left, add Right, then release both during the dash for A (.-).",430);
    line("Sending check · Choose 20 or 40 WPM, enter text or use Fill 5 min, then Start check.",465);
    line("Key the prompt for 5 min at target pace, including 1 clean minute. Errors cost speed.",490);
    line("Practice only. Extra no longer tests Morse. The ARRL code award tests copying by ear.",515);
    add(Kind::action,"Close · Esc",{.right=inset,.bottom=22,.width=144,.height=38,
        .anchor_right=true,.anchor_bottom=true}).command=Command::dismiss_overlay;
    return view;
}
OverlayDefinition distress_overlay(bool morse) {
    OverlayDefinition view;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    view.policy.services=OverlayServices::defer;
    // Expand the draft preview between the warning and the fixed decision area.
    constexpr int inset=28;
    auto add=[&](Kind kind,Field field,const char* label,OverlayPlacement placement,int font=14)->Control& {
        auto& c=view.controls.emplace_back(kind,field);
        c.scope=ScreenScope::legacy;c.label=label;c.placement=placement;c.font_size=font;
        c.instance=static_cast<unsigned>(view.controls.size());
        c.purpose=kind==Kind::label?ControlPurpose::presentation:ControlPurpose::operation;
        return c;
    };
    add(Kind::label,Field::legacy_distress_title,"",{.left=inset,.top=20,.right=inset,.height=34},22);
    auto line=[&](const char* text,int top) {
        add(Kind::label,Field::count,text,{.left=inset,.top=top,.right=inset,.height=21});
    };
    line("Deliberate false distress calls can lead to prison and jeopardize amateur radio privileges.",59);
    line("U.S. Coast Guard hoaxes have led to felony prosecutions (14 U.S.C. § 521(c)).",87);
    line("A willful U.S. radio hoax can also be a felony after a qualifying prior conviction",109);
    line("(47 U.S.C. §§ 325(a), 501 and 18 U.S.C. § 3559(a)(5)).",131);
    line("Other laws include Australia's Radiocommunications Act 1992 s 198,",159);
    line("France's CPCE art. L39-7, Germany's StGB § 145 and the UK's Wireless Telegraphy Act s 47.",181);
    auto& preview=add(Kind::text,Field::legacy_distress_preview,
        morse?"Morse draft · Type SOS without brackets. Dots and hyphens send punctuation.":"Message to transmit",
        {.left=inset,.top=239,.right=inset,.bottom=228},16);
    preview.multiline=true;preview.read_only=true;preview.tab_navigation=true;
    preview.byte_limit=32768;preview.purpose=ControlPurpose::content;
    add(Kind::label,Field::count,"Confirm all three conditions to send or relay this call.",
        {.left=inset,.right=inset,.bottom=186,.height=26,.anchor_bottom=true},16);
    auto condition=[&](Field field,const char* label,int bottom) {
        add(Kind::toggle,field,label,{.left=inset,.right=inset,.bottom=bottom,.height=30,.anchor_bottom=true});
    };
    condition(Field::legacy_distress_danger,"A person or craft is in grave and imminent danger.",150);
    condition(Field::legacy_distress_help,"Immediate assistance is needed.",114);
    condition(Field::legacy_distress_truth,"I am reporting a real emergency accurately to the best of my knowledge.",78);
    add(Kind::action,Field::count,"Edit message",
        {.left=inset,.bottom=22,.width=176,.height=38,.anchor_bottom=true}).command=Command::dismiss_overlay;
    add(Kind::action,Field::count,"Transmit now",
        {.right=inset,.bottom=22,.width=176,.height=38,.anchor_right=true,.anchor_bottom=true})
        .command=Command::legacy_confirm_distress;
    return view;
}
const std::vector<Control>& screen() {
    static const std::vector<Control> controls=[] {
    std::vector<Control> result{
        action(Command::legacy_clear_received,"Clear received",Slot::clear,Page::console,
            "Clear received and transmitted text, SOS alerts, waterfall history and map reports. Reject pending satellite Auto clock timing. Keep drafts and tuning."),
        placed(Kind::choice,Field::legacy_profile,"Modulation",Slot::legacy_profile,Page::console,
            "Olivia names use tones/bandwidth in Hz. Contestia names use bandwidth in Hz/tones. "
            "Contestia converts letters to uppercase and sends ASCII 32–90 and line breaks. Signed transport requires PSK or Olivia."),
        [] {auto c=placed(Kind::text,Field::legacy_carrier,"Carrier (Hz)",Slot::legacy_carrier);c.byte_limit=32;return c;}(),
        ft_slot(Page::console,Slot::legacy_ft_slot),
        placed(Kind::label,Field::legacy_rig_status,"",Slot::legacy_rig_status,Page::console,
            "Console leaves RF power under manual control. PO and ALC are raw meter peaks (0–255). "
            "A dash means no sample. Check actual output separately, even if PO reads zero."),
        placed(Kind::toggle,Field::legacy_historical_search,"FT4/FT8 Intensive",Slot::ft_intensive,Page::console,
            "Revisit retained audio for weaker and drifting FT signals. Shared with Matrix Satellite. Wider searches can increase false decodes."),
        placed(Kind::toggle,Field::legacy_ft_gpu,"GPU",Slot::gpu,Page::console,
            "Use a compatible GPU for Legacy FT4/FT8 searches, including history. Receiver status reports CPU fallback."),
        placed(Kind::label,Field::legacy_ft_status,"",Slot::legacy_ft_status,Page::console,
            "FT4 and FT8 receiver status, including acceleration availability."),
        action(Command::legacy_send_key,"Send my key",Slot::legacy_send_key,Page::console,
            "Transmit your signed public key."),
        action(Command::legacy_transmit,"Transmit",Slot::legacy_transmit),
        [] {auto c=placed(Kind::text,Field::legacy_callsign,"Amateur Radio Callsign",Slot::legacy_callsign,
            Page::console,"Required for Legacy key generation and signed transmissions.");c.byte_limit=32;return c;}(),
        placed(Kind::toggle,Field::legacy_signature,"Signature",Slot::legacy_signature,Page::console,
            "Sign PSK or Olivia text and expected completion UTC. Keep both clocks within 30 seconds. Contestia, Morse, FT8 and FT4 remain unsigned."),
        placed(Kind::toggle,Field::legacy_receive_keys,"Receive Signed Public Keys",Slot::legacy_receive_keys,Page::console,
            "Review signed announcements and accept keys endorsed by trusted signers. Received keys stay in memory unless automatic saving is enabled on Screensaver."),
        placed(Kind::toggle,Field::legacy_sos_notifications,"SOS Notifications",Slot::legacy_sos_notifications,Page::console,
            "Show possible Morse SOS calls from any carrier in received text with UTC time and flag the modem header. "
            "Turn off to limit notifications to the Legacy carrier. The waterfall still shows other calls. "
            "Clear received removes retained alerts. A pattern match can be a false alarm."),
        placed(Kind::toggle,Field::legacy_sos_search,"Morse SOS historical search",Slot::legacy_sos_search,Page::console,
            "Search recent and incoming audio for the Morse SOS rhythm. Combine weak repeats on the same carrier. "
            "White detections are unverified and remain visible with Block Unsigned. False alarms are possible. "
            "The signed dB value estimates SNR against noise and interference across the full audio band."),
        action(Command::legacy_hide_messages,"Hide Messages",Slot::legacy_hide_messages,Page::console,
            "Hide decoded text overlays while keeping the spectrum visible."),
        action(Command::legacy_block_unsigned,"Block Unsigned",Slot::legacy_block_unsigned,Page::console,
            "Hide messages without an accepted Legacy signature. Possible Morse SOS detections and the spectrum remain visible."),
        action(Command::legacy_monitor,"Open Monitor",Slot::legacy_monitor,Page::console,
            "Keep monitoring available while another modem is selected."),
        action(Command::legacy_send_selected,"Send selected keys",Slot::legacy_send_selected,Page::console,
            "Transmit signed copies of the public keys selected in Web of trust."),
        [] {auto c=placed(Kind::text,Field::legacy_transcript,"Received and transmitted text",Slot::legacy_transcript);
            c.multiline=true;c.read_only=true;c.styled_text=true;c.font_size=16;c.byte_limit=65536;
            c.help="Dim orange is sent text. Orange is unverified reception. Blue with a white outline is verified reception. Hover over verified text to identify its public key.";return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_labels,"Waterfall labels · snapshot",Slot::legacy_transcript);
            c.multiline=true;c.read_only=true;c.styled_text=true;c.font_size=16;c.byte_limit=512*1024;
            c.help="Snapshot of retained waterfall messages, including off-channel signals. Return to chat to see live traffic.";return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_verification,"Last signature check",Slot::legacy_verification,Page::console,
                "Last received signature check. The orange preview is unverified. Check the signer's public key in Web of trust.");
            c.hide_label=true;c.read_only=true;c.font_size=13;c.byte_limit=1024;return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_text,"Text to transmit",Slot::legacy_text);
            c.multiline=true;c.tab_navigation=true;c.follow_tail=true;c.font_size=16;c.byte_limit=32768;
            c.submit=Command::legacy_transmit;
            c.help="Ctrl+Enter transmits. Enter inserts a newline. Possible distress calls require confirmation. Editing keeps the draft.";return c;}(),
        [] {auto c=placed(Kind::bitmap,Field::count,"Waterfall",Slot::legacy_waterfall);c.bitmap=Bitmap::legacy_waterfall;
            c.pointer_coordinates=true;
            c.wheel_up=Command::legacy_wheel_newer;c.wheel_down=Command::legacy_wheel_older;
            c.help="Click a blue check or a white SOS signal-to-noise estimate to replay the message. Click the words to tune. Scroll to stop replay or choose Live to catch up immediately. Time, beacon and squelch labels are receive-only.";return c;}(),
        [] {auto c=placed(Kind::scrollbar,Field::legacy_history_scroll,"Waterfall history",Slot::legacy_history_scroll,
                Page::console,"Drag down for older audio. Return to the top to follow live audio.");
            c.hide_label=true;c.prominent_scrollbar=true;c.purpose=ControlPurpose::presentation;
            c.wheel_step=legacy_waterfall_wheel_rows;
            c.wheel_up=Command::legacy_wheel_newer;c.wheel_down=Command::legacy_wheel_older;return c;}(),
        action(Command::legacy_older,"Older",Slot::legacy_older),
        action(Command::legacy_newer,"Newer",Slot::legacy_newer),
        action(Command::legacy_live,"Live",Slot::legacy_live),
        action(Command::legacy_find_verified,"Verified",Slot::legacy_find_verified,Page::console,
            "Stop playback and hold the latest verified message on the waterfall."),
        action(Command::legacy_read_labels,"Read labels",Slot::legacy_read_labels,Page::console,
            "Read a snapshot of retained waterfall labels in the transcript area."),
        placed(Kind::label,Field::legacy_duration,"",Slot::legacy_duration,Page::console,
            "Approximate airtime. Signed drafts include estimated signature and error correction. FT slot waiting is additional."),
        [] {auto c=placed(Kind::text,Field::legacy_hovered_key,"Last hovered public key",Slot::legacy_hovered_key);
            c.help="Hover over a verified message for the public key filename. SOS identifies an unverified Morse pattern and has no key.";
            c.read_only=true;c.byte_limit=256;return c;}(),
        action(Command::legacy_quarantine_key,"Quarantine Public Key",Slot::legacy_quarantine_key,Page::console,
            "Revoke the displayed key and keys trusted exclusively through it. Only existing public files move to .quarantine. Private identities are protected."),
        placed(Kind::choice,Field::legacy_squelch,"Squelch",Slot::legacy_squelch),
        placed(Kind::choice,Field::legacy_volume,"TX volume",Slot::legacy_volume,Page::console,
            "100% preserves normal modem audio. Lower settings reduce drive and higher settings can clip. Use RF power to set output. Direct IC-7100 playback can temporarily raise a weak paired mixer level."),
        [] {auto c=placed(Kind::toggle,Field::legacy_exclusive,"Exclusive",Slot::legacy_exclusive);c.help=exclusive_audio_help;return c;}(),
        placed(Kind::label,Field::legacy_status,"",Slot::legacy_console_status),
        [] {auto c=placed(Kind::text,Field::legacy_keys_directory,"Legacy keys directory",Slot::legacy_keys_directory,
            Page::legacy_trust,"Choose the directory containing Legacy SQIsign keyfiles.");c.byte_limit=4096;return c;}(),
        action(Command::legacy_open_keys,"Open Keys Directory",Slot::legacy_open_keys,Page::legacy_trust),
        [] {auto c=placed(Kind::text,Field::legacy_callsign,"Amateur Radio Callsign",Slot::legacy_trust_callsign,
            Page::legacy_trust,"Required for Legacy key generation and signing.");c.byte_limit=32;return c;}(),
        placed(Kind::choice,Field::legacy_identity,"Local signing key",Slot::legacy_identity,Page::legacy_trust,
            "Choose the local private key to sign with."),
        [] {auto c=placed(Kind::text,Field::legacy_cipher,"Authentication cipher",Slot::legacy_cipher,Page::legacy_trust);
            c.read_only=true;return c;}(),
        action(Command::legacy_generate_keys,"Generate Legacy Keyfiles",Slot::legacy_generate_keys,Page::legacy_trust),
        placed(Kind::toggle,Field::legacy_filter,"Filter",Slot::legacy_filter,Page::legacy_trust),
        [] {auto c=placed(Kind::text,Field::legacy_filter_text,"Filename pattern",Slot::legacy_filter_text,
            Page::legacy_trust,"Match public key filenames with a glob such as party-*.");c.byte_limit=180;return c;}(),
        placed(Kind::toggle,Field::legacy_not_filter,"!NOT Filter",Slot::legacy_not_filter,Page::legacy_trust,
            "Quarantine public-only keys outside the current filter when enabled."),
        action(Command::legacy_check_all,"Check All",Slot::legacy_check_all,Page::legacy_trust),
        action(Command::legacy_uncheck_all,"Uncheck All",Slot::legacy_uncheck_all,Page::legacy_trust),
        action(Command::legacy_quarantine_all,"Quarantine All",Slot::legacy_quarantine_all,Page::legacy_trust,
            "Review and revoke the matching public-only keys. Only existing files move to .quarantine."),
        placed(Kind::list,Field::legacy_key_list,"Public keys",Slot::legacy_key_list,Page::legacy_trust,
            "Select public keys to endorse. Use the check buttons to change the selection."),
        [] {auto c=placed(Kind::text,Field::legacy_key_notice,"Received key / trust status",Slot::legacy_key_notice,Page::legacy_trust);
            c.read_only=true;c.multiline=true;c.byte_limit=4096;return c;}(),
        action(Command::legacy_approve_key,"Accept Received Key",Slot::legacy_approve_key,Page::legacy_trust),
        action(Command::legacy_reject_key,"Reject Received Key",Slot::legacy_reject_key,Page::legacy_trust),
        placed(Kind::label,Field::legacy_status,"",Slot::legacy_status,Page::legacy_trust),
        placed(Kind::label,Field::legacy_key_duration,"",Slot::legacy_key_duration,Page::legacy_trust,
            "Estimated airtime at the current chat modulation. Each public key has its own signature and framing."),
        placed(Kind::toggle,Field::legacy_map_ft,"FT8/FT4",Slot::legacy_map_ft,Page::legacy_map,
            "Show received FT8 and FT4 location reports."),
        placed(Kind::toggle,Field::legacy_map_psk,"PSK",Slot::legacy_map_psk,Page::legacy_map,
            "Show received PSK location reports."),
        placed(Kind::toggle,Field::legacy_map_olivia,"Olivia",Slot::legacy_map_olivia,Page::legacy_map,
            "Show received location reports from all Olivia modes."),
        placed(Kind::toggle,Field::legacy_map_contestia,"Contestia",Slot::legacy_map_contestia,Page::legacy_map,
            "Show received location reports from all Contestia modes."),
        placed(Kind::toggle,Field::legacy_map_morse,"Morse",Slot::legacy_map_morse,Page::legacy_map,
            "Show received Morse location reports."),
        action(Command::legacy_map_clear,"Clear map",Slot::legacy_map_clear,Page::legacy_map,
            "Clear the received location reports."),
        action(Command::legacy_map_reports,"Reports",Slot::legacy_map_reports,Page::legacy_map,
            "Show received locations and details for the selected marker."),
        action(Command::legacy_map_time,"Time",Slot::legacy_map_time,Page::legacy_map,
            "Review clock corrections. Switching panels leaves the radio and scan alone."),
        action(Command::legacy_map_frequency,"Frequency",Slot::legacy_map_frequency,Page::legacy_map,
            "Review frequency references and receive oscillator calibration."),
        action(Command::legacy_map_ft_time,"FT time",Slot::legacy_map_ft_time,Page::legacy_map,
            "Review timing corrections estimated from live FT8, FT4 and eligible satellite FT4 receptions."),
        action(Command::legacy_map_ft_frequency,"FT frequency",Slot::legacy_map_ft_frequency,Page::legacy_map,
            "Review frequency corrections estimated from live FT8, FT4 and eligible satellite FT4 receptions."),
        action(Command::legacy_map_gnss,"GNSS",Slot::legacy_map_gnss,Page::legacy_map,
            "Estimate your region from nearby FT grids or satellite visibility. FT slot timing uses your computer's date."),
        [] {auto c=placed(Kind::text,Field::legacy_gnss_status,"Community GNSS · approximate",Slot::legacy_gnss_status,Page::legacy_map,
            "Approximate position from received FT8/FT4 signal observations. No received message text is shown here.");
            c.read_only=true;c.multiline=true;c.scrollable=true;c.byte_limit=1024;return c;}(),
        placed(Kind::toggle,Field::legacy_gnss_write,"Write ~/GNSS-community",Slot::legacy_gnss_write,Page::legacy_map,
            "Replace the file in your home folder or Windows user profile with approximate coordinates, time and motion when available. Turning this off leaves the last file in place."),
        action(Command::legacy_gnss_park,"Record parked",Slot::legacy_gnss_park,Page::legacy_map,
            "Start a local FT receive scan while parked at an applied station. Remain parked until ready or timed out (30–180 s). Leave the scan running for experimental speed and course."),
        action(Command::legacy_gnss_apply,"Use on satellite maps",Slot::legacy_gnss_apply,Page::legacy_map,
            "Use the current approximate community GNSS estimate as your position for satellite maps and pass calculations."),
        placed(Kind::toggle,Field::legacy_ft_satellites,"Satellite FT4",Slot::legacy_ft_satellites,Page::legacy_map,
            "Preview FT4 targets and prioritize their passes during Scan FT8/FT4. Strong local grid evidence on two bands can override your station for this receive-only scan."),
        action(Command::legacy_ft_cal_scan,"Scan FT8/FT4",Slot::legacy_ft_cal_scan,Page::legacy_map,
            "Uses IC-7100 USB input. Checks other dials between slots and revisits active channels. Satellite FT4 prioritizes passes. Receive only."),
        placed(Kind::toggle,Field::legacy_ten_mhz_reference,"10 MHz ref",Slot::legacy_ten_mhz_reference,Page::legacy_map,
            "Use the strongest stable 10 MHz tone from a local GPSDO or atomic reference to improve RF shift calibration. IC-7100 retunes around 10 MHz can separate shift and baseband error. This tone supplies no time correction."),
        placed(Kind::toggle,Field::legacy_correction_text,"Select text",Slot::legacy_correction_text,Page::legacy_map,
            "Freeze both correction lists for copying. Reception continues. Uncheck to review live selections and apply corrections."),
        placed(Kind::choice,Field::legacy_time_preset,"Time signal",Slot::legacy_time_preset,Page::legacy_map,
            "Select a time reference to tune the radio for reception. Current dial keeps tuning and turns off broadcast time decoding."),
        [] {auto c=placed(Kind::text,Field::legacy_time_review,"Radio time correction (unauthenticated)",Slot::legacy_time_review,Page::legacy_map,
            "Positive advances the system clock. Audio phase is relative to capture start. Propagation and receiver delays remain unknown. Only hold verified live input.");
            c.multiline=true;c.read_only=true;return c;}(),
        [] {auto c=placed(Kind::list,Field::legacy_time_choices,"Corrections · click to include",Slot::legacy_time_choices,Page::legacy_map,
            "Rows show the original correction and local UTC reading. Lag is the audio timestamp to callback interval, already accounted for. Callback-only timing includes unknown buffering. Check the nearest cycle for phase estimates. Click a row to change selection.");
            c.list_row_height=36;c.scrollable=true;c.empty_text="No live corrections yet";return c;}(),
        correction_snapshot(Field::legacy_time_snapshot,"Time corrections · snapshot",Slot::legacy_time_choices),
        action(Command::legacy_copy_time,"Copy time list",Slot::legacy_copy_time,Page::legacy_map,
            "Copy all time corrections with their inclusion marks. Select text freezes the list for copying part of it."),
        action(Command::legacy_hold_time,"Hold latest time",Slot::legacy_hold_time,Page::legacy_map,
            "Freeze this observation for review. The estimate advances with elapsed time."),
        action(Command::legacy_sync_clock,"Sync system clock",Slot::legacy_sync_clock,Page::legacy_map,
            "Apply the reviewed correction to this computer. This requires system clock permission."),
        [] {auto c=placed(Kind::text,Field::legacy_frequency_review,"RX calibration · ppm",Slot::legacy_frequency_review,Page::legacy_map,
            "A qualified WWV modulation measurement sets the audio rate independently of RF. On Stop, two carriers may support a partial RF step. The RF-only range assumes path errors within ±0.5 Hz and can be exceeded.");
            c.multiline=true;c.read_only=true;return c;}(),
        [] {auto c=placed(Kind::list,Field::legacy_frequency_choices,"Frequency references · click to include",Slot::legacy_frequency_choices,Page::legacy_map,
            "Auto checks agreeing USB carriers and WWV audio scales. Click a row to take over. A carrier may be measurable before its time code. Use one radio and audio device.");
            c.list_row_height=36;c.scrollable=true;c.empty_text="No stable references yet";return c;}(),
        correction_snapshot(Field::legacy_frequency_snapshot,"Frequency references · snapshot",Slot::legacy_frequency_choices),
        action(Command::legacy_copy_frequency,"Copy frequencies",Slot::legacy_copy_frequency,Page::legacy_map,
            "Copy all frequency references with their inclusion marks. Select text freezes the list for copying part of it."),
        action(Command::legacy_apply_calibration,"Apply calibration",Slot::legacy_apply_calibration,Page::legacy_map,
            "Apply to Legacy RX and paired Matrix FSK RX until reset or exit. Audio only preserves RF. RF only preserves audio. Restarts capture."),
        action(Command::legacy_reset_calibration,"Reset calibration",Slot::legacy_reset_calibration,Page::legacy_map,
            "Clear prior accuracy and both receive corrections. Restarts capture."),
        placed(Kind::choice,Field::legacy_time_scan_scope,"Time scan",Slot::legacy_time_scan_scope,Page::legacy_map,
            "IC-7100 scans automatically. For ATS Mini V4, tune ALL band USB manually and confirm each dial. Choose Stop guide here to finish early. Regional favors nearby time services. All covers supported time dials. HF USB scans the WWV frequencies."),
        [] {auto c=placed(Kind::choice,Field::legacy_oscillator_prior,"Prior calibration",Slot::legacy_oscillator_prior,Page::legacy_map,
            "Declare radio-equivalent accuracy for 30 minutes. IC-7100 means Free-run baseband and IC-7100 RF. A declaration leaves receive corrections unchanged.");
            c.developer_only=true;return c;}(),
        placed(Kind::choice,Field::legacy_time_precision,"Precision target",Slot::legacy_time_precision,Page::legacy_map,
            "Quick seeks a frequency cross-check. Quick + time also needs a usable time cue, even fractional seconds. Standard and Fine survey all dials and seek dated agreement. Scans retry until ready or stopped."),
        [] {auto c=placed(Kind::text,Field::legacy_time_scan_status,"Scan progress",Slot::legacy_time_scan_status,Page::legacy_map,
            "Stop keeps suggestions from this scan. A new scan restarts automatic selection. Review the checked rows before applying corrections.");
            c.read_only=c.hide_label=true;return c;}(),
        action(Command::legacy_time_scan,"Scan time · IC-7100",Slot::legacy_time_scan,Page::legacy_map,
            "Receive only. ATS Mini V4 uses your audio input. Keep the BFO unchanged and confirm each USB dial once settled. To stop early choose Stop guide under Time scan."),
        [] {auto c=placed(Kind::bitmap,Field::count,"Received QTH locations",Slot::legacy_map,Page::legacy_map);
            c.bitmap=Bitmap::legacy_map;c.pointer_coordinates=c.wide_bitmap=c.hide_label=true;
            c.help="Click to expand. Select a dot to inspect its report. With Satellite FT4, bright rings show eligible passes and cyan highlights the receiver's current target.";return c;}(),
        placed(Kind::list,Field::legacy_map_list,"Received location reports",Slot::legacy_map_list,Page::legacy_map,
            "Select a report to highlight its location on the map."),
        [] {auto c=placed(Kind::text,Field::legacy_map_detail,"Selected report",Slot::legacy_map_detail,Page::legacy_map);
            c.read_only=true;c.multiline=true;c.byte_limit=4096;return c;}(),
        placed(Kind::choice,Field::legacy_frequency_group,"Show stations",Slot::legacy_frequency_group,Page::legacy_radio),
        placed(Kind::choice,Field::legacy_shift_oscillator,"Dial presets",Slot::legacy_shift_oscillator,Page::legacy_radio,
            "Choose a named frequency for RF shift. For a custom dial, edit RF shift directly in the transceiver row."),
        placed(Kind::list,Field::legacy_frequencies,"Calling and reference frequencies · select a row to load its settings",Slot::legacy_frequencies,
            Page::legacy_radio,"Dial and audio frequencies are distinct. Confirm local band plans and listen before transmitting."),
        [] {auto c=placed(Kind::list,Field::legacy_scan_list,"Scan list · receive only",Slot::legacy_scan_list,Page::legacy_radio,
            "Add individual frequencies or groups. The IC-7100 scans while this page is open. Satellite windows follow visible passes.");
            c.list_row_height=44;return c;}(),
        action(Command::legacy_scan_add,"Add / remove",Slot::legacy_scan_add,Page::legacy_radio),
        action(Command::legacy_scan_group,"Add group",Slot::legacy_scan_group,Page::legacy_radio),
        action(Command::legacy_scan_remove,"Remove",Slot::legacy_scan_remove,Page::legacy_radio),
        action(Command::legacy_scan_clear,"Clear list",Slot::legacy_scan_clear,Page::legacy_radio),
        action(Command::legacy_scan_start,"Start scan · IC-7100",Slot::legacy_scan_start,Page::legacy_radio,
            "Use the paired USB radio and sound card for reception only. Stop or leave this page to restore Console settings."),
        placed(Kind::label,Field::legacy_scan_status,"",Slot::legacy_scan_status,Page::legacy_radio),
        [] {auto c=placed(Kind::text,Field::legacy_transcript,"Received and transmitted text",Slot::legacy_rf_detail,Page::legacy_radio);
            c.multiline=true;c.read_only=true;c.styled_text=true;c.font_size=15;c.byte_limit=65536;return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_rf_detail,"Radio tuning · nominal dial and audio",Slot::legacy_rf_detail,Page::legacy_radio);
            c.multiline=true;c.read_only=true;c.byte_limit=2048;return c;}(),
        placed(Kind::choice,Field::legacy_practice_wpm,"Speed (WPM)",Slot::legacy_practice_wpm,Page::legacy_practice,
            "Auto learns straight-key timing. Dot and Dash buttons use 15 WPM until a speed is learned."),
        placed(Kind::choice,Field::legacy_practice_pitch,"Pitch (Hz)",Slot::legacy_practice_pitch,Page::legacy_practice),
        placed(Kind::choice,Field::legacy_practice_device,"Practice output · speakers or headphones only",Slot::legacy_practice_device,Page::legacy_practice,
            "Follow the manual Audio device or choose a separate local output. Verify the speakers before enabling sound."),
        placed(Kind::toggle,Field::legacy_practice_audio,"Local sidetone",Slot::legacy_practice_audio,Page::legacy_practice,
            "Check the output before enabling sound. Audio sent to a radio or picked up by its microphone could trigger VOX."),
        placed(Kind::choice,Field::legacy_practice_keyer,"Keyer",Slot::legacy_practice_keyer,Page::legacy_practice,
            "Classic sends single taps. Try Single lever for repeats or Iambic A to alternate by holding both arrows."),
        placed(Kind::toggle,Field::legacy_practice_reverse,"Swap paddles",Slot::legacy_practice_reverse,Page::legacy_practice,
            "Swap the left and right arrows and their matching buttons."),
        placed(Kind::label,Field::count,"Click waterfall for arrows · VOX off",
            Slot::legacy_practice_help,Page::legacy_practice),
        action(Command::legacy_practice_guide,"Keyer guide",Slot::legacy_practice_guide,Page::legacy_practice),
        [] {auto c=action(Command::legacy_practice_key,"Straight key · hold Space",Slot::legacy_practice_key,Page::legacy_practice);
            c.release=Command::legacy_practice_release;return c;}(),
        [] {auto c=action(Command::legacy_practice_dot,"Left · Dot",Slot::legacy_practice_dot,Page::legacy_practice);
            c.release=Command::legacy_practice_dot_release;return c;}(),
        [] {auto c=action(Command::legacy_practice_dash,"Right · Dash",Slot::legacy_practice_dash,Page::legacy_practice);
            c.release=Command::legacy_practice_dash_release;return c;}(),
        action(Command::legacy_practice_clear,"Clear practice",Slot::legacy_practice_clear,Page::legacy_practice),
        [] {auto c=placed(Kind::text,Field::legacy_practice_example,"Example text",Slot::legacy_practice_example,Page::legacy_practice,
                "Type a phrase and press Enter to play it locally. Enable Local sidetone to hear it. Click the waterfall to use the arrows for keying again.");
            c.byte_limit=legacy::MorsePractice::example_limit;c.submit=Command::legacy_practice_transmit;return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_practice_prompt,"Send from here · next character first",
                          Slot::legacy_practice_example,Page::legacy_practice);
            c.read_only=true;c.byte_limit=128;c.font_size=17;return c;}(),
        action(Command::legacy_practice_transmit,"Transmit",Slot::legacy_practice_transmit,Page::legacy_practice,
            "Send the example to the practice waterfall. To hear it, enable Local sidetone with speakers or headphones. Keep VOX off."),
        [] {auto c=placed(Kind::text,Field::legacy_practice_preview,"Morse code · / separates words",Slot::legacy_practice_preview,Page::legacy_practice,
                "One space separates letters. A slash marks a seven-dot word gap.");
            c.read_only=true;c.byte_limit=legacy::MorsePractice::example_limit*8;c.font_size=17;return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_practice_marks,"Current character",Slot::legacy_practice_marks,Page::legacy_practice);
            c.read_only=true;return c;}(),
        placed(Kind::label,Field::count,"Key 5 min with 1 clean minute · 20 WPM former Extra · 40 WPM ARRL pace · sending practice only",
               Slot::legacy_sending_help,Page::legacy_practice),
        placed(Kind::label,Field::legacy_sending_status,"",Slot::legacy_sending_status,Page::legacy_practice,
            "Net WPM credits correct characters and spacing over actual sending time. The result measures sending only."),
        action(Command::legacy_fill_practice,"Fill 5 min",Slot::legacy_fill_practice,Page::legacy_practice,
            "Append practice sentences to Example text with some extra time. Choose a fixed speed of at least 20 WPM first."),
        action(Command::legacy_sending_check,"Start check",Slot::legacy_sending_check,Page::legacy_practice,
            "Send the scrolling prompt with the practice keys. Your first mark starts the clock. Playback cannot count."),
        [] {auto c=placed(Kind::text,Field::legacy_practice_text,"From key timing",Slot::legacy_practice_text,Page::legacy_practice);
            c.read_only=true;c.multiline=true;c.follow_tail=true;c.font_size=18;c.byte_limit=4096;return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_practice_decoded,"Decoded from audio",Slot::legacy_practice_decoded,Page::legacy_practice,
                "The live signal browser listens to your generated tone even in silent practice. It may wait for more marks to estimate speed.");
            c.read_only=true;c.multiline=true;c.follow_tail=true;c.font_size=18;c.byte_limit=4096;return c;}(),
        [] {auto c=placed(Kind::bitmap,Field::count,"Practice waterfall · simulated audio cable",Slot::legacy_practice_waterfall,Page::legacy_practice,
                "The practice receiver hears the tone through a simulated audio cable. The red marker shows the pitch. Scroll down for older signals.");
            c.bitmap=Bitmap::legacy_practice_waterfall;
            c.wheel_up=Command::legacy_practice_wheel_newer;c.wheel_down=Command::legacy_practice_wheel_older;return c;}(),
        [] {auto c=placed(Kind::scrollbar,Field::legacy_practice_scroll,"Practice history",Slot::legacy_practice_scroll,Page::legacy_practice,
                "Drag down for earlier practice. Return to the top for live practice.");
            c.hide_label=true;c.prominent_scrollbar=true;c.purpose=ControlPurpose::presentation;
            c.wheel_step=legacy_waterfall_wheel_rows;
            c.wheel_up=Command::legacy_practice_wheel_newer;c.wheel_down=Command::legacy_practice_wheel_older;return c;}(),
        placed(Kind::label,Field::legacy_practice_status,"",Slot::legacy_practice_status,Page::legacy_practice)
    };
    auto suite=[](Kind kind,Field field,Command command,const char* label,Slot slot,const char* help="") {
        auto c=placed(kind,field,label,slot,Page::legacy_suites,help);
        c.command=command;c.panel=Slot::legacy_suite_frame;
        if(slot==Slot::legacy_suite_frame)c.instance=1;
        if(slot==Slot::legacy_suite_title)c.instance=2;
        if(slot==Slot::legacy_suite_help)c.instance=3;
        c.purpose=kind==Kind::action?ControlPurpose::operation:
            kind==Kind::choice||kind==Kind::toggle?ControlPurpose::setup:
            kind==Kind::text?ControlPurpose::content:ControlPurpose::presentation;
        return c;
    };
    result.push_back(suite(Kind::label,Field::count,Command::none,"",Slot::legacy_suite_frame));
    result.push_back(suite(Kind::label,Field::count,Command::none,"Morse code · receiver tests",Slot::legacy_suite_title));
    result.push_back(suite(Kind::label,Field::count,Command::none,
        "Live loopback also tests Console transmissions through the selected devices. Keep VOX off.",
        Slot::legacy_suite_help,"Simulation runs the Morse tests without devices and leaves Console in simplex. Live loopback captures input while playing Console text, signed keys or Morse tests."));
    result.push_back(suite(Kind::choice,Field::legacy_suite_mode,Command::none,"Mode",Slot::legacy_suite_mode));
    result.push_back(suite(Kind::choice,Field::legacy_practice_pitch,Command::none,"Pitch (Hz)",Slot::legacy_suite_pitch));
    result.push_back(suite(Kind::choice,Field::legacy_practice_device,Command::none,"Loopback output",Slot::legacy_suite_device,
        "Follow the manual Audio device or choose a separate speaker or cable output. Keep radio VOX off."));
    result.push_back(suite(Kind::choice,Field::legacy_squelch,Command::none,"Squelch",Slot::legacy_suite_squelch,
        "Sensitivity of the Live RX receiver shared with Console."));
    result.push_back(suite(Kind::choice,Field::legacy_suite_preset,Command::none,"Link budget",Slot::legacy_suite_preset,
        "Simulation only. Measured cable and speaker/microphone presets use equivalent PCM power."));
    result.push_back(suite(Kind::choice,Field::legacy_suite_power,Command::none,"TX power (W)",Slot::legacy_suite_power,
        "Equivalent transmit power for the simulated link."));
    result.push_back(suite(Kind::choice,Field::legacy_suite_loss,Command::none,"Path loss (dB)",Slot::legacy_suite_loss,
        "Simulated loss between transmitter and receiver."));
    result.push_back(suite(Kind::choice,Field::legacy_suite_noise,Command::none,"Noise (dBm/Hz)",Slot::legacy_suite_noise,
        "Simulated receiver noise density. Off disables added channel noise."));
    result.push_back(suite(Kind::choice,Field::legacy_suite_spread,Command::none,"Doppler / delay",Slot::legacy_suite_spread,
        "Apply Fast Modem's Doppler width (Hz) and differential delay (ms) to the selected audio path."));
    constexpr std::array<Slot,15> slots{
        Slot::legacy_suite_5,Slot::legacy_suite_8,Slot::legacy_suite_10,Slot::legacy_suite_12,Slot::legacy_suite_15,
        Slot::legacy_suite_18,Slot::legacy_suite_20,Slot::legacy_suite_22,Slot::legacy_suite_25,Slot::legacy_suite_30,
        Slot::legacy_suite_35,Slot::legacy_suite_40,Slot::legacy_suite_45,Slot::legacy_suite_50,Slot::legacy_suite_60};
    constexpr std::array<const char*,15> labels{
        "5 WPM","8 WPM","10 WPM","12 WPM","15 WPM","18 WPM","20 WPM","22 WPM",
        "25 WPM","30 WPM","35 WPM","40 WPM","45 WPM","50 WPM","60 WPM"};
    for(std::size_t i=0;i<slots.size();++i)
        result.push_back(suite(Kind::action,Field::count,static_cast<Command>(static_cast<int>(Command::legacy_suite_5)+i),
            labels[i],slots[i],"Start a new log and test A–Z at this speed using the selected path."));
    result.push_back(suite(Kind::action,Field::count,Command::legacy_suite_all,"Run all Morse tests",Slot::legacy_suite_all));
    result.push_back(suite(Kind::action,Field::count,Command::legacy_suite_stop,"Stop",Slot::legacy_suite_stop));
    auto status=suite(Kind::label,Field::legacy_suite_status,Command::none,"",Slot::legacy_suite_status);
    status.read_only=true;result.push_back(status);
    result.push_back(suite(Kind::toggle,Field::legacy_suite_test_to_fail,Command::none,"Test to Fail",
        Slot::legacy_suite_test_to_fail,"Repeat the selected speed or all speeds until Stop. Log failed cases only."));
    result.push_back(suite(Kind::action,Field::count,Command::legacy_suite_save,"Save log…",
        Slot::legacy_suite_save,"Save the current Morse test log for development and diagnosis."));
    auto received=suite(Kind::text,Field::legacy_suite_received,Command::none,"Decoded reception",Slot::legacy_suite_received,
        "Actual decoded Morse from the current test. Select and copy the received text.");
    received.read_only=true;received.font_size=16;received.byte_limit=4096;result.push_back(received);
    auto log=suite(Kind::text,Field::legacy_suite_log,Command::none,"Test log",Slot::legacy_suite_log);
    log.multiline=true;log.tab_navigation=true;log.scrollable=true;log.read_only=true;
    log.appends_text=true;log.byte_limit=legacy_suite_log_byte_limit;
    result.push_back(log);
    add_operating_screen(result,Page::legacy_satellite);
    add_operating_screen(result,Page::legacy_templates);
    return result;
    }();
    return controls;
}
}
