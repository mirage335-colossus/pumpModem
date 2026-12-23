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
       field==Field::transceiver_baseband||field==Field::transceiver_shift)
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
        {Page::legacy_trust,"legacy-trust","Web of trust",false,125},
        {Page::legacy_map,"legacy-map","World map",false,108},
        {Page::legacy_radio,"legacy-radio","Frequencies",false,124},
        {.id=Page::legacy_practice,.name="legacy-practice",.title="Morse practice",
         .tab_width=142,.developer_only=true},
        {.id=Page::legacy_suites,.name="legacy-suites",.title="Sim / Live",
         .tab_width=112,.developer_only=true}
    };
    return definitions;
}
const std::vector<Control>& console_screen() {
    static const std::vector<Control> controls=[] {
        std::vector<Control> result{
            shared(Kind::label,Field::count,Command::none,"DATA PUMP",Slot::header),
            shared(Kind::choice,Field::fast_mode,Command::none,"",Slot::fast_mode,
                "Choose a modem, open Matrix Satellite directly, or open Legacy Monitor in a separate window while keeping this modem active."),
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
                "Choose the baseband oscillator accuracy used to estimate timing and frequency uncertainty."),
            transceiver(Kind::choice,Field::transceiver_shift,Slot::transceiver_shift,"Shift osc.",
                "Choose the shift oscillator accuracy used to estimate RF frequency uncertainty."),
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
        return result;
    }();
    return controls;
}
}
