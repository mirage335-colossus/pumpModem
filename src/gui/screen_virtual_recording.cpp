#include "ui_contract.hpp"

namespace datapump::gui::ui {
const std::vector<Control>& virtual_recording_screen() {
    static const std::vector<Control> controls=[] {
        const auto page=Page::virtual_recording;
        std::vector<Control> result;
        auto add=[&](Kind kind,Field field,Rect cell,const char* label,const char* help) -> Control& {
            auto& control=result.emplace_back();
            control.kind=kind;control.field=field;control.page=page;control.label=label;
            control.scope=ScreenScope::shared;
            control.purpose=kind==Kind::label?ControlPurpose::presentation:ControlPurpose::setup;
            control.page_cell=cell;
            control.help=help;
            return control;
        };
        auto& csv=add(Kind::text,Field::virtual_recording_csv,{0,0,1192,315},"Recording list",
            "CSV rows use frequency_hz,low_hz,high_hz. Enter integer Hz. Equal low and high values identify a preset. Other values identify the same-band range used to match a representative noise recording.");
        csv.multiline=true;csv.scrollable=true;csv.tab_navigation=true;csv.byte_limit=8192;
        auto& consent=add(Kind::toggle,Field::virtual_recording_consent,{0,330,380,32},
            "I consent to record from the physical IC-7100",
            "Explicitly begin supervised receive capture. Each CSV row records at most thirty seconds at native 48 kHz, mono, signed 16-bit PCM, then appends exact FLAC level 3 beside the executable. Recording stops on page change, radio change, a gap or identity change. The stored background RMS is the lower decile of 250 ms window RMS values, so continuously busy clips can overstate background noise.");
        consent.purpose=ControlPurpose::operation;
        auto& stop=add(Kind::action,Field::virtual_recording_stop,{392,330,170,32},"Stop recording",
            "Stop capture and join the recorder. Completed clips remain in datapump.dpvtr.");
        stop.purpose=ControlPurpose::operation;
        stop.command=Command::virtual_recording_stop;
        auto& status=add(Kind::text,Field::virtual_recording_status,{0,380,1192,92},"Recording status",
            "Shows eligibility, progress, storage or capture errors.");
        status.read_only=true;status.multiline=true;status.hide_label=true;
        return result;
    }();
    return controls;
}
}
