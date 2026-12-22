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
                "Matrix Modem can share processing between the CPU and compatible GPUs. Fast Modem and Legacy Modem use the CPU. Device failures appear in receiver diagnostics."),
            shared(Kind::toggle,Field::developer_mode,Command::none,"Developer mode",Slot::developer_mode,
                "Show advanced controls and inspection tabs. Hiding them keeps their current settings, including command-line overrides."),
            shared(Kind::toggle,Field::shellcode_mode,Command::none,"Shellcode mode",Slot::shellcode_mode,
                "Allow printable English ASCII in received text. Newlines are allowed in both modes; other controls and non-ASCII bytes remain underscores. Turning Developer mode off resets this exception.")
        };
        const auto& fast=fast_ui::screen();result.insert(result.end(),fast.begin(),fast.end());
        const auto& legacy=legacy_ui::screen();result.insert(result.end(),legacy.begin(),legacy.end());
        const auto& matrix=matrix_ui::screen();result.insert(result.end(),matrix.begin(),matrix.end());
        return result;
    }();
    return controls;
}
}
