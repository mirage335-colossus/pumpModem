#include "screen.hpp"
namespace datapump::gui::legacy_ui {
using namespace ui;
namespace {
Control placed(Kind kind,Field field,const char* label,Slot slot,Page page=Page::console,
               const char* help="") {
    Control c{kind,field,Command::none,Bitmap::none,page,0,label};
    c.slot=slot;c.scope=ScreenScope::legacy;c.help=help;
    c.purpose=slot==Slot::legacy_transmit?ControlPurpose::operation:
        kind==Kind::text||kind==Kind::list?ControlPurpose::content:ControlPurpose::setup;
    if(slot==Slot::legacy_profile||slot==Slot::legacy_carrier||slot==Slot::legacy_squelch||slot==Slot::legacy_volume)
        c.purpose=ControlPurpose::operating_parameter;
    c.open_upward=slot==Slot::legacy_device||slot==Slot::legacy_squelch||slot==Slot::legacy_volume;
    return c;
}
Control action(Command command,const char* label,Slot slot,Page page=Page::console,const char* help="") {
    auto c=placed(Kind::action,Field::count,label,slot,page,help);
    c.command=command;return c;
}
}
bool owns(Field field) {
    return (field>=Field::legacy_profile&&field<=Field::legacy_mono)||
        (field>=Field::legacy_callsign&&field<=Field::legacy_map_contestia);
}
bool owns(Command command) {
    return command==Command::legacy_transmit||
        (command>=Command::legacy_open_keys&&command<=Command::legacy_map_clear);
}
const std::vector<Control>& screen() {
    static const std::vector<Control> controls{
        placed(Kind::choice,Field::legacy_profile,"Modulation",Slot::legacy_profile,Page::console,
            "Olivia names use tones/bandwidth in Hz. Contestia names use bandwidth in Hz/tones. "
            "Contestia converts letters to uppercase and sends ASCII 32–90 and line breaks. Signed transport requires PSK or Olivia."),
        [] {auto c=placed(Kind::text,Field::legacy_carrier,"Carrier (Hz)",Slot::legacy_carrier);c.byte_limit=32;return c;}(),
        placed(Kind::choice,Field::legacy_mono,"Audio channels",Slot::legacy_mono,Page::console,
            "Choose the output channel. Mono devices use their sole channel."),
        action(Command::legacy_send_key,"Transmit Signed Public Key",Slot::legacy_send_key),
        action(Command::legacy_transmit,"Transmit",Slot::legacy_transmit),
        [] {auto c=placed(Kind::text,Field::legacy_callsign,"Amateur Radio Callsign",Slot::legacy_callsign,
            Page::console,"Required for Legacy key generation and signed transmissions.");c.byte_limit=32;return c;}(),
        placed(Kind::toggle,Field::legacy_signature,"Signature",Slot::legacy_signature,Page::console,
            "Sign PSK or Olivia text with the selected Legacy private key. Contestia, Morse, FT8 and FT4 remain unsigned."),
        placed(Kind::toggle,Field::legacy_receive_keys,"Receive Signed Public Keys",Slot::legacy_receive_keys,Page::console,
            "Allow verified Legacy key announcements and endorsements to be considered for import."),
        placed(Kind::toggle,Field::legacy_historical_search,"FT8 / FT4 historical search",Slot::legacy_historical_search,Page::console,
            "Re-examine retained observations for weaker standard signals. Deep searches can increase false decodes."),
        action(Command::legacy_hide_messages,"Hide Messages",Slot::legacy_hide_messages,Page::console,
            "Hide decoded text overlays while keeping the spectrum visible."),
        action(Command::legacy_block_unsigned,"Block Unsigned",Slot::legacy_block_unsigned,Page::console,
            "Hide messages without an accepted Legacy signature. The spectrum remains visible."),
        action(Command::legacy_monitor,"Open Legacy Monitor Window",Slot::legacy_monitor,Page::console,
            "Keep monitoring available while another modem is selected."),
        action(Command::legacy_send_selected,"Transmit Signed Selected Public Keys",Slot::legacy_send_selected),
        [] {auto c=placed(Kind::text,Field::legacy_transcript,"Received and transmitted text",Slot::legacy_transcript);
            c.multiline=true;c.read_only=true;c.styled_text=true;c.font_size=16;c.byte_limit=65536;
            c.help="The labelled signature or key data stays visible. Only the verified copy is blue with a white outline. Hover over it to identify its public key.";return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_text,"Text to transmit",Slot::legacy_text);
            c.multiline=true;c.tab_navigation=true;c.follow_tail=true;c.font_size=16;c.byte_limit=32768;
            c.submit=Command::legacy_transmit;
            c.help="Ctrl+Enter transmits. Enter inserts a newline. Cancellation keeps the draft.";return c;}(),
        [] {auto c=placed(Kind::bitmap,Field::count,"Waterfall",Slot::legacy_waterfall);c.bitmap=Bitmap::legacy_waterfall;
            c.pointer_coordinates=true;
            c.help="Live audio from 0 to 4 kHz. Click the red carrier marker or a decoded message to tune.";return c;}(),
        [] {auto c=placed(Kind::text,Field::legacy_hovered_key,"Last hovered public key",Slot::legacy_hovered_key);
            c.read_only=true;c.byte_limit=256;return c;}(),
        action(Command::legacy_quarantine_key,"Quarantine Public Key",Slot::legacy_quarantine_key,Page::console,
            "Move the displayed public key and keys trusted exclusively through it into .quarantine. Keys with private counterparts are protected."),
        placed(Kind::choice,Field::legacy_device,"Audio device",Slot::legacy_device),
        placed(Kind::choice,Field::legacy_squelch,"Squelch",Slot::legacy_squelch),
        [] {auto c=placed(Kind::choice,Field::legacy_volume,"TX volume",Slot::legacy_volume);c.help=transmit_volume_help;return c;}(),
        [] {auto c=placed(Kind::toggle,Field::legacy_exclusive,"Exclusive",Slot::legacy_exclusive);c.help=exclusive_audio_help;return c;}(),
        placed(Kind::label,Field::legacy_status,"",Slot::legacy_status),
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
            "Review and confirm the matching public-only keys before moving them to .quarantine."),
        placed(Kind::list,Field::legacy_key_list,"Public keyfiles",Slot::legacy_key_list,Page::legacy_trust,
            "Select public keys to endorse. Use the check buttons to change the selection."),
        [] {auto c=placed(Kind::text,Field::legacy_key_notice,"Received key / trust status",Slot::legacy_key_notice,Page::legacy_trust);
            c.read_only=true;c.multiline=true;c.byte_limit=4096;return c;}(),
        action(Command::legacy_approve_key,"Accept Received Key",Slot::legacy_approve_key,Page::legacy_trust),
        action(Command::legacy_reject_key,"Reject Received Key",Slot::legacy_reject_key,Page::legacy_trust),
        placed(Kind::label,Field::legacy_status,"",Slot::legacy_status,Page::legacy_trust),
        placed(Kind::toggle,Field::legacy_map_ft,"FT8 / FT4",Slot::legacy_map_ft,Page::legacy_map,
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
        [] {auto c=placed(Kind::bitmap,Field::count,"Received QTH locations",Slot::legacy_map,Page::legacy_map);
            c.bitmap=Bitmap::legacy_map;c.pointer_coordinates=true;c.wide_bitmap=true;
            c.help="Select a location marker to inspect its received report. Locations are self-reported.";return c;}(),
        placed(Kind::list,Field::legacy_map_list,"Received location reports",Slot::legacy_map_list,Page::legacy_map,
            "Select a report to highlight its location on the map."),
        [] {auto c=placed(Kind::text,Field::legacy_map_detail,"Selected report",Slot::legacy_map_detail,Page::legacy_map);
            c.read_only=true;c.multiline=true;c.byte_limit=4096;return c;}()
    };
    return controls;
}
}
