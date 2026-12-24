#include "ui_contract.hpp"
#include "fast/screen.hpp"
#include "legacy/screen.hpp"
#include "matrix/screen.hpp"
namespace datapump::gui::ui {
namespace {
Control shared(Kind kind,Field field,Command command,const char* label,Slot slot,const char* help="") {
    Control control{kind,field,command,Bitmap::none,Page::console,0,label};
    control.slot=slot;control.scope=ScreenScope::shared;control.persistent=true;control.help=help;
    control.purpose=slot==Slot::header?ControlPurpose::auxiliary:
        slot==Slot::fast_mode?ControlPurpose::operating_parameter:ControlPurpose::setup;
    if(slot==Slot::header)control.font_size=22;
    if(slot==Slot::shellcode_mode)control.developer_only=true;
    return control;
}
Control transceiver(Kind kind,Field field,Slot slot,const char* label,const char* help) {
    auto control=shared(kind,field,Command::none,label,slot,help);
    if(field==Field::transceiver_mode||field==Field::transceiver_rf_shift||
       field==Field::transceiver_baseband||field==Field::transceiver_shift||field==Field::transceiver_gain)
        control.purpose=ControlPurpose::operating_parameter;
    control.font_size=10;
    if(field==Field::transceiver_channels||field==Field::transceiver_fhss_lower||
       field==Field::transceiver_fhss_upper)control.developer_only=true;
    if(kind==Kind::text)control.byte_limit=32;
    return control;
}
}
const char* window_title() {return "Data Pump";}
const std::vector<PageDefinition>& pages() {
    static const std::vector<PageDefinition> definitions{
        {Page::console,"console","Console",false,86},
        {Page::fast_modem,"fast-modem","Modem details",false,142,true},
        {Page::fast_simulation,"fast-simulation","Sim / live",false,108,true},
        {Page::matrix_satellite,"matrix-satellite","Satellite",false,96},
        {Page::matrix_setup,"matrix-setup","Matrix Modem",false,138,true},
        {Page::matrix_simulation,"matrix-simulation","Matrix Simulation",false,156,true},
        {Page::matrix_processing,"matrix-processing","Matrix Processing",false,164,true},
        {Page::matrix_transmission,"matrix-transmission","Matrix Transmission",false,178,true},
        {Page::matrix_fhss,"matrix-fhss","Matrix FHSS",false,118},
        {Page::matrix_test_suite,"matrix-test-suite","Test Suites",false,112,true,true},
        {.id=Page::legacy_satellite,.name="legacy-satellite",.title="Satellite",
         .tab_width=96,.scrollable=true},
        {.id=Page::legacy_templates,.name="legacy-templates",.title="Templates",
         .tab_width=108,.scrollable=true},
        {Page::legacy_trust,"legacy-trust","Web of trust",false,125},
        {Page::legacy_map,"legacy-map","World map",false,108},
        {Page::legacy_radio,"legacy-radio","Frequencies",false,124},
        {.id=Page::legacy_practice,.name="legacy-practice",.title="Morse practice",
         .tab_width=142,.developer_only=true},
        {.id=Page::legacy_suites,.name="legacy-suites",.title="Sim / Live",
         .tab_width=112,.developer_only=true},
        {Page::screensaver,"screensaver","Screensaver",false,112}
    };
    return definitions;
}
const std::vector<Control>& console_screen() {
    static const std::vector<Control> controls=[] {
        std::vector<Control> result{
            shared(Kind::label,Field::count,Command::none,"DATA PUMP",Slot::header),
            shared(Kind::choice,Field::fast_mode,Command::none,"",Slot::fast_mode,
                "Choose Screensaver for map-only viewing, a modem for its console, Satellite Radiotellegraphy for Legacy satellite operation, or Legacy Monitor for a separate window."),
            [] {auto c=shared(Kind::label,Field::matrix_header_status,Command::none,"",Slot::matrix_header_status,
                "Legacy SOS distress notifications and Matrix operation status.");
                c.purpose=ControlPurpose::presentation;return c;}(),
            shared(Kind::toggle,Field::gpu,Command::none,"GPU",Slot::gpu,
                "Fast Modem uses the CPU. Legacy FT reception and Matrix FSK have separate GPU controls."),
            shared(Kind::toggle,Field::developer_mode,Command::none,"Developer mode",Slot::developer_mode,
                "Show advanced controls and inspection tabs. Hiding them keeps their current settings, including command-line overrides."),
            shared(Kind::toggle,Field::shellcode_mode,Command::none,"Shellcode mode",Slot::shellcode_mode,
                "Allow printable English ASCII in received text. Newlines are allowed in both modes; other controls and non-ASCII bytes remain underscores. Turning Developer mode off resets this exception."),
            transceiver(Kind::text,Field::transceiver_tuning,Slot::transceiver_tuning,"Satellite Tuning",
                "Choose Auto or force a modem to control tuning. On a linear satellite, enter an offset in Hz from the nominal downlink center and press Enter. Positive offsets move the needle right."),
            [] {auto c=shared(Kind::action,Field::count,Command::matrix_cancel,"Cancel Matrix TX",Slot::clear,
                "Cancel the scheduled or active Matrix transmission while monitoring it from another modem.");
                c.instance=1;c.purpose=ControlPurpose::operation;return c;}(),
            transceiver(Kind::choice,Field::transceiver_radio,Slot::transceiver_radio,"Radio control",
                "Choose how Data Pump controls the transceiver. This setting is shared across modems."),
            transceiver(Kind::choice,Field::transceiver_mode,Slot::transceiver_mode,"Radio mode",
                "Choose the radio mode for manual tuning. Satellite tracking can supply its own mode."),
            transceiver(Kind::choice,Field::transceiver_device,Slot::transceiver_device,"Audio device",
                "Select the audio device for modem input, output and monitoring."),
            transceiver(Kind::choice,Field::transceiver_channels,Slot::transceiver_channels,"Channels",
                "Select the audio channels for the shared device. The paired IC-7100 uses left-channel RX and stereo TX."),
            transceiver(Kind::text,Field::transceiver_rf_shift,Slot::transceiver_rf_shift,"RF shift (Hz)",
                "Set the radio frequency shift in hertz for manual operation."),
            transceiver(Kind::choice,Field::transceiver_baseband,Slot::transceiver_baseband,"Baseband osc.",
                "Allow for both stations' audio clock errors. IC-7100 uses Free-run even with an IC-7100 class calibration."),
            transceiver(Kind::choice,Field::transceiver_shift,Slot::transceiver_shift,"Shift osc.",
                "Allow for both stations' RF errors. Use a wider model for a less stable peer. Direct control limits precision to supported radio classes."),
            transceiver(Kind::choice,Field::transceiver_gain,Slot::transceiver_gain,"Gain (dBi)",
                "Antenna gain toward the satellite minus feedline loss. Shared by Legacy and Matrix for satellite power and Matrix receive estimates. Peer and QO-100 gains follow this value unless overridden."),
            transceiver(Kind::text,Field::transceiver_fhss_lower,Slot::transceiver_fhss_lower,"FHSS Lower",
                "Lower hopping offset in Hz from RF shift. Satellite hopping is disabled."),
            transceiver(Kind::text,Field::transceiver_fhss_upper,Slot::transceiver_fhss_upper,"FHSS Upper",
                "Upper offset in Hz from RF shift. Auto adds the configured hop span. Use 0 for a negative lower offset. Satellite hopping is disabled."),
            [] {auto scale=shared(Kind::bitmap,Field::count,Command::none,"Satellite tuning",Slot::transceiver_scale,
                "Scroll in 100 Hz steps without snapping. Click FT to recall search. Amber shows the modeled USB passband (300–2700 Hz) inside the FT decoder range (0–3900 Hz). Radio filters vary. Green shows Matrix carrier search inside the full FSK tone range. Dim green is a forecast. Hover for frequencies or type a downlink offset in Satellite Tuning. Beacons are receive only.");
                scale.bitmap=Bitmap::satellite_tuning_bar;
                scale.bitmap_caption=BitmapCaption::compact;
                scale.pointer_coordinates=scale.bitmap_wheel=scale.hide_label=scale.wide_bitmap=true;
                scale.purpose=ControlPurpose::operating_parameter;return scale;}()
        };
        const auto& fast=fast_ui::screen();result.insert(result.end(),fast.begin(),fast.end());
        const auto& legacy=legacy_ui::screen();result.insert(result.end(),legacy.begin(),legacy.end());
        const auto& matrix=matrix_ui::screen();result.insert(result.end(),matrix.begin(),matrix.end());
        // Read-only orbit visualization shares the satellite map widgets with
        // Legacy, but has no radio, audio, or transmit controls.
        auto viewer=[](Kind kind,Field field,Bitmap bitmap,const char* label,const char* help) {
            Control c{kind,field,Command::none,bitmap,Page::screensaver,0,label};
            c.scope=ScreenScope::shared;c.help=help;c.purpose=ControlPurpose::presentation;
            c.persistent=kind==Kind::choice;
            return c;
        };
        auto map=viewer(Kind::bitmap,Field::count,Bitmap::legacy_sat_map,"Satellite map",
            "Select a satellite for visualization. Drag the globe to rotate it. The map shows predicted positions and coverage.");
        map.pointer_coordinates=map.wide_bitmap=map.hide_label=true;
        result.push_back(map);
        auto timeline=viewer(Kind::scrollbar,Field::legacy_sat_history,Bitmap::none,"Map time",
            "Preview the next 24 hours. Return to the left edge to follow the current time.");
        timeline.horizontal_scrollbar=true;timeline.wheel_step=60;result.push_back(timeline);
        auto passes=viewer(Kind::list,Field::legacy_sat_passes,Bitmap::none,"Predicted passes · next 24 hours",
            "Select a pass to preview its peak on the map.");
        passes.list_row_height=40;passes.scrollable=true;result.push_back(passes);
        result.push_back(viewer(Kind::choice,Field::satellite_orbit,Bitmap::none,"Orbit",
            "Show low Earth orbit or geostationary satellites on the map and in the pass list."));
        result.push_back(viewer(Kind::choice,Field::legacy_sat_projection,Bitmap::none,"Map view",
            "Switch between the world map and the rotatable globe."));
        result.push_back(viewer(Kind::choice,Field::legacy_sat_exaggeration,Bitmap::none,"Altitude",
            "Exaggerate satellite altitude on the globe."));
        result.push_back(viewer(Kind::choice,Field::legacy_sat_rotation,Bitmap::none,"Rotation",
            "Rotate the globe or drag it directly."));
        return result;
    }();
    return controls;
}
}
