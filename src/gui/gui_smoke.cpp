#include "gui_smoke.hpp"
#include "application.hpp"
#include "datapump/types.hpp"
#include <set>
#include <tuple>
namespace datapump::gui {
void check_smoke_controls(Application& app) {
    using F=ui::Field;
    const auto require=[](bool condition,const char* message){if(!condition)throw Error(message);};
    const auto previous=app.field(F::fast_mode).selected;
    app.select(F::fast_mode,"matrix");
    app.select(F::fast_mode,"robust");
    require(app.field(F::fast_mode).selected=="matrix","Invalid modem selection was accepted");
    require(app.field(F::matrix_message_text).enabled&&app.field(F::matrix_message_bits).enabled,
            "Matrix composer controls unavailable");
    app.edit(F::matrix_message_text,"t");
    app.select(F::matrix_qr_brightness,"normal");
    require(app.field(F::matrix_message_text).text=="t"&&app.field(F::matrix_message_bits).text=="0101111111",
            "Matrix editor did not preserve the draft across display changes");
    app.edit(F::matrix_message_bits,"001");
    require(app.field(F::matrix_message_bits).text=="001","Raw bit editor lost leading zeroes");
    app.select(F::fast_mode,previous);
    std::set<std::tuple<ui::Page,int,int,unsigned>> identities;
    for(const auto& control:ui::console_screen()) {
        const auto kind=control.kind==ui::Kind::action?1:control.kind==ui::Kind::bitmap?2:0;
        if(kind==0&&control.field==F::count)continue;
        const auto binding=kind==1?static_cast<int>(control.command):kind==2?static_cast<int>(control.bitmap):static_cast<int>(control.field);
        require(identities.emplace(control.page,kind,binding,control.instance).second,"Duplicate screen binding identity");
    }
}
}
