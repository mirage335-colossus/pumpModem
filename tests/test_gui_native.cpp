#include "../src/gui/application.hpp"
#include "../src/gui/state.hpp"
#include "../src/gui/utf8_policy.hpp"
#include "../src/gui/matrix/message_history.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/received_text.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <source_location>
#include <string>
#include <vector>

using namespace datapump;
namespace {
using F=gui::ui::Field;
using C=gui::ui::Command;

void check(bool value,std::source_location location=std::source_location::current()) {
    if (!value) throw Error("Native GUI policy test failed at line "+std::to_string(location.line()));
}

void supported_modem_launch_and_selection() {
    gui::Application desktop({});
    check(desktop.field(F::fast_mode).selected=="screensaver"&&desktop.page()==gui::ui::Page::screensaver);
    const auto& choices=desktop.field(F::fast_mode).options;
    check(choices.size()==9&&choices.front().id=="screensaver"&&choices[2].id=="tunnel"&&
          choices[3].id=="matrix"&&choices[4].id=="satellite"&&choices[4].label=="Satellite Matrix"&&
          choices[5].id=="legacy"&&choices[6].id=="legacy-satellite"&&choices.back().id=="predictions");
    for (const auto* id:{"screensaver","fast","tunnel","matrix","satellite","legacy","legacy-satellite","legacy-monitor","predictions"})
        check(std::count_if(choices.begin(),choices.end(),[&](const auto& item) {
            return item.id==id && item.enabled;
        })==1);
    desktop.select(F::fast_mode,"legacy-monitor");
    check(desktop.detached_monitor()&&desktop.page()==gui::ui::Page::console&&
          desktop.page_visible(gui::ui::Page::legacy_satellite));
    desktop.select(F::fast_mode,"screensaver");
    check(!desktop.detached_monitor()&&desktop.page()==gui::ui::Page::screensaver);
    desktop.select(F::fast_mode,"fast");
    // The monitor is an action. An explicit selection during its brief
    // confirmation always wins, including choosing the same modem again.
    desktop.edit(F::fast_text,"keep this draft");
    desktop.toggle(F::developer_mode,true);
    desktop.select(F::fast_mode,"legacy-monitor");
    check(desktop.detached_monitor()&&desktop.field(F::fast_mode).selected=="legacy-monitor"&&
          desktop.page_visible(gui::ui::Page::fast_modem));
    const auto first=desktop.detached_monitor()->open_request;
    desktop.select(F::fast_mode,"legacy-monitor");
    check(desktop.detached_monitor()&&desktop.detached_monitor()->open_request>first);
    desktop.select(F::fast_mode,"fast");
    check(desktop.field(F::fast_mode).selected=="fast"&&desktop.field(F::fast_text).text=="keep this draft");
    desktop.select(F::fast_mode,"legacy-monitor");
    desktop.select(F::fast_mode,"matrix");
    check(desktop.field(F::fast_mode).selected=="matrix"&&desktop.detached_monitor());
    desktop.close_detached_monitor();
    check(!desktop.detached_monitor()&&desktop.field(F::fast_mode).selected=="matrix");
    desktop.select(F::fast_mode,"satellite");
    check(desktop.field(F::fast_mode).selected=="matrix"&&desktop.page()==gui::ui::Page::matrix_satellite);
    desktop.select_page(gui::ui::Page::console);
    desktop.select(F::fast_mode,"satellite");
    check(desktop.page()==gui::ui::Page::matrix_satellite);
    desktop.select(F::fast_mode,"fast");
    desktop.select(F::fast_mode,"satellite");
    check(desktop.field(F::fast_mode).selected=="matrix"&&desktop.page()==gui::ui::Page::matrix_satellite);
    desktop.select_page(gui::ui::Page::console);
    gui::Application simulated({.simulation=true});
    check(simulated.field(F::fast_mode).selected=="matrix" &&
          simulated.field(F::matrix_source).selected=="simulation");
    gui::Application lab({.simulation_only=true});
    check(!lab.simulation_startup().ready);
    lab.start();
    check(lab.field(F::fast_mode).selected=="matrix" && lab.simulation_startup().ready);
    const auto& modes=lab.field(F::fast_mode).options;
    const auto legacy=std::find_if(modes.begin(),modes.end(),[](const auto& item) {
        return item.id=="legacy";
    });
    check(legacy!=modes.end()&&!legacy->enabled);
    const auto monitor=std::find_if(modes.begin(),modes.end(),[](const auto& item) {
        return item.id=="legacy-monitor";
    });
    check(monitor!=modes.end()&&!monitor->enabled);
    lab.select(F::fast_mode,"satellite");
    check(lab.field(F::fast_mode).selected=="matrix"&&lab.page()==gui::ui::Page::matrix_satellite);
    lab.select(F::fast_mode,"legacy-monitor");
    check(!lab.detached_monitor()&&lab.field(F::fast_mode).selected=="matrix");
    lab.select(F::fast_mode,"legacy");
    check(lab.field(F::fast_mode).selected=="matrix");
    for (const auto* mode:{"live","duplex"}) {
        lab.select(F::matrix_source,mode);
        check(lab.field(F::matrix_source).selected=="simulation");
    }
    check(!lab.enabled(C::matrix_transmit_noise));
    lab.select(F::fast_mode,"fast");
    check(lab.field(F::fast_mode).selected=="fast" &&
          lab.field(F::fast_simulation).selected=="simulation" &&
          !lab.field(F::fast_simulation).enabled && !lab.enabled(C::fast_listen));
    for (const auto* mode:{"live","loopback"}) {
        lab.select(F::fast_simulation,mode);
        check(lab.field(F::fast_simulation).selected=="simulation");
    }
    // An unavailable saved identifier cannot reroute operations or discard a draft.
    lab.edit(F::fast_text,"retained fast draft");
    for (const auto* invalid:{"robust","unavailable","","1"}) {
        lab.select(F::fast_mode,invalid);
        check(lab.field(F::fast_mode).selected=="fast" &&
              lab.field(F::fast_text).text=="retained fast draft");
    }
    lab.select(F::fast_mode,"matrix");
    check(lab.field(F::fast_mode).selected=="matrix");
    lab.close();
    simulated.close();
    desktop.close();
}

void automatic_file_saving_control() {
    using P=gui::ui::Page;
    gui::Application app({});
    const auto& controls=gui::ui::console_screen();
    const auto found=std::find_if(controls.begin(),controls.end(),[](const auto& control) {
        return control.field==F::automatic_file_saving;
    });
    check(found!=controls.end());
    check(app.field(F::automatic_file_saving).checked&&app.control(*found).visible&&
          app.control(*found).enabled&&!app.field(F::developer_mode).checked);
    for(const int width:{880,1040,1244,1456,1700,1920}) {
        const auto frame=app.control_layout(*found,width,760).frame;
        check(frame.x>=gui::ui::margin&&frame.y<app.page_bounds(width,760).y&&frame.w>0&&frame.h>0);
        const auto developer=std::find_if(controls.begin(),controls.end(),[](const auto& control) {
            return control.field==F::developer_mode;
        });
        const auto dev=app.control_layout(*developer,width,760).frame;
        check(frame.y==dev.y&&frame.x>=dev.x+dev.w&&frame.w>=510);
        const auto selector=std::find_if(controls.begin(),controls.end(),[](const auto& control) {
            return control.field==F::fast_mode;
        });
        const auto mode=app.control_layout(*selector,width,760).frame;
        check((frame.x>=mode.x+mode.w||frame.y>=mode.y+mode.h)&&frame.x+frame.w<=width-gui::ui::margin);
        for(const auto& c:controls)if(c.page==P::screensaver&&app.control(c).visible) {
            const auto other=app.control_layout(c,width,760).frame;
            check(frame.y+frame.h<=other.y||other.y+other.h<=frame.y||
                  frame.x+frame.w<=other.x||other.x+other.w<=frame.x);
        }
    }
    // Check the policy that actually reached the Legacy writer, separately
    // from the stored preference shown on Screensaver.
    const auto check_policy=[](gui::Application& session,bool enabled) {
        session.select(F::fast_mode,"legacy");
        check(!session.field(F::legacy_receive_keys).checked);
        session.toggle(F::legacy_receive_keys,true);
        check(session.field(F::legacy_key_notice).text.find(enabled?"saved automatically":"stay in memory")
              !=std::string::npos);
        session.toggle(F::legacy_receive_keys,false);
    };
    app.toggle(F::automatic_file_saving,false);
    app.select(F::fast_mode,"fast");
    check(app.page()==P::console&&!app.control(*found).visible);
    app.toggle(F::automatic_file_saving,true); // Hidden controls are inert.
    check_policy(app,false);
    app.select(F::fast_mode,"screensaver");
    check(app.control(*found).visible&&!app.field(F::automatic_file_saving).checked);
    app.toggle(F::automatic_file_saving,true);
    app.select(F::fast_mode,"unavailable");
    check(app.page()==P::screensaver);
    check_policy(app,true);
    app.select(F::fast_mode,"screensaver");
    check(app.control(*found).visible&&app.field(F::automatic_file_saving).checked);
    app.toggle(F::automatic_file_saving,false);
    check_policy(app,false);
    gui::Application fresh({});
    check(fresh.field(F::automatic_file_saving).checked&&fresh.control(*found).visible);
    check_policy(fresh,true);
    gui::Application direct({.page=P::matrix_satellite});
    check_policy(direct,false);
    direct.select(F::fast_mode,"screensaver");
    check_policy(direct,true);
    app.close();fresh.close();direct.close();
}

void matrix_gpu_preference() {
    const auto& controls=gui::ui::console_screen();
    const auto gpu=std::find_if(controls.begin(),controls.end(),[](const auto& control) {
        return control.field==F::gpu;
    });
    const auto developer=std::find_if(controls.begin(),controls.end(),[](const auto& control) {
        return control.field==F::developer_mode;
    });
    const auto matrix_gpu=std::find_if(controls.begin(),controls.end(),[](const auto& control) {
        return control.field==F::matrix_gpu;
    });
    const auto legacy_gpu=std::find_if(controls.begin(),controls.end(),[](const auto& control) {
        return control.field==F::legacy_ft_gpu;
    });
    check(legacy_gpu!=controls.end());
    check(gpu!=controls.end()&&developer!=controls.end()&&gpu<developer);
    check(gpu->persistent&&gpu->scope==gui::ui::ScreenScope::shared);
    check(matrix_gpu!=controls.end()&&matrix_gpu->persistent&&
          matrix_gpu->scope==gui::ui::ScreenScope::matrix&&matrix_gpu->slot==gpu->slot);
    gui::Application app({.simulation=true});
    check(app.field(F::fast_mode).selected=="matrix" && app.control(*matrix_gpu).visible&&
          !app.control(*gpu).visible);
    for (bool enabled:{false,true}) {
        app.toggle(*matrix_gpu,enabled);
        check(app.field(F::matrix_gpu).checked==enabled &&
              app.control(*matrix_gpu).state.checked==enabled &&
              app.field(F::matrix_compute).enabled==enabled);
        app.toggle(F::gpu,!enabled);
        check(app.field(F::matrix_gpu).checked==enabled);
        for (const auto* modem:{"fast","legacy"}) {
            app.select(F::fast_mode,modem);
            const auto view=app.control(*gpu);
            const bool legacy=std::string_view(modem)=="legacy";
            check(view.visible==!legacy&&!view.enabled&&!view.state.checked&&app.control(*legacy_gpu).visible==legacy&&
                  !app.control(*matrix_gpu).visible);
            app.toggle(*gpu,!enabled);
            app.toggle(*matrix_gpu,!enabled);
            app.select(F::fast_mode,"matrix");
            check(!app.control(*gpu).visible&&app.control(*matrix_gpu).enabled &&
                  app.control(*matrix_gpu).state.checked==enabled &&
                  app.field(F::matrix_gpu).checked==enabled);
        }
    }
    app.close();
}

void modem_drafts_and_hidden_actions() {
    gui::Application app({.simulation=true});
    // Exercise the actual control path, including its per-modem byte limit.
    // A rejected native paste must leave the current draft intact.
    const auto check_editor=[&](F field,const std::string& draft) {
        const auto& controls=gui::ui::console_screen();
        const auto editor=std::find_if(controls.begin(),controls.end(),[&](const auto& item) {
            return item.field==field&&item.kind==gui::ui::Kind::text;
        });
        check(editor!=controls.end()&&app.control(*editor).enabled);
        app.edit(*editor,draft);
        check(app.field(field).text==draft);
        app.edit(*editor,"\xc3\x28");
        check(app.field(field).text==draft);
        app.edit(*editor,std::string("bad\0paste",9));
        check(app.field(field).text==draft);
        app.edit(*editor,std::string(editor->byte_limit+1,'x'));
        check(app.field(field).text==draft);
    };
    check_editor(F::matrix_message_text,"t");
    check(app.field(F::matrix_message_bits).text=="1100001111");
    app.edit(F::matrix_message_bits,"000101");
    const auto raw=app.field(F::matrix_message_bits).text;
    check(raw=="000101" && app.command_label(C::matrix_use_bits_draft)=="Use bits  +");
    app.activate(C::matrix_use_text_draft);
    check(app.field(F::matrix_message_text).text=="t" &&
          app.field(F::matrix_message_bits).text=="1100001111" &&
          app.command_label(C::matrix_use_text_draft)=="Use text  +");
    app.activate(C::matrix_use_bits_draft);
    check(app.field(F::matrix_message_bits).text==raw);
    check(app.field(F::matrix_security).selected=="amateur" &&
          !app.enabled(C::matrix_attach_file));
    app.activate(C::matrix_attach_file);
    check(app.take_services().empty() && app.field(F::matrix_message_bits).text==raw);
    app.toggle(F::developer_mode,true);
    app.toggle(F::shellcode_mode,true);
    check(!app.field(F::shellcode_mode).checked&&!app.field(F::shellcode_mode).enabled);
    app.select(F::fast_mode,"fast");
    check_editor(F::fast_text,"fast draft");
    app.dispatch(C::matrix_use_text_draft);
    check(app.field(F::fast_text).text=="fast draft");
    app.select(F::fast_mode,"legacy");
    check_editor(F::legacy_text,"legacy draft");
    app.dispatch(C::fast_choose_file);
    check(app.take_services().empty());
    app.select(F::fast_mode,"matrix");
    check(app.field(F::matrix_message_text).text=="t" &&
          app.field(F::matrix_message_bits).text==raw);
    app.select(F::fast_mode,"fast");
    check(app.field(F::fast_text).text=="fast draft");
    app.select(F::fast_mode,"legacy");
    check(app.field(F::legacy_text).text=="legacy draft");
    app.close();
}

Crypto private_fixture_key() {
    std::array<std::uint8_t,64> serpent{},aes{};
    for (std::size_t i=0;i<serpent.size();++i) {
        serpent[i]=static_cast<std::uint8_t>(i+17);
        aes[i]=static_cast<std::uint8_t>(231-i);
    }
    return Crypto::from_independent_roots(serpent,aes);
}

struct History {
    gui::matrix_ui::MessageHistory history;
    gui::ui::FieldState signals,detail;
    matrix::Receipt receipt;
    History() {receipt.address_mode=matrix::AddressMode::utc;}
    void receive(matrix::Decision decision,std::optional<std::uint16_t> payload={}) {
        receipt.decision=decision;
        receipt.payload=payload;
        receipt.first_sample=receipt.ordinal*matrix::cell_samples;
        history.accept(receipt,signals,detail,1);
        ++receipt.ordinal;
    }
};

void matrix_received_content_boundary() {
    const std::string allowed="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789,.@ -_/=\n";
    Bytes bytes;
    std::string restricted,expanded,row;
    for (unsigned byte=0;byte<256;++byte) {
        const char character=static_cast<char>(byte);
        bytes.push_back(static_cast<std::uint8_t>(byte));
        restricted+=allowed.find(character)!=std::string::npos?character:'_';
        expanded+=(byte>=0x20&&byte<=0x7e)||byte=='\n'?character:'_';
        row+=allowed.find(character)!=std::string::npos?(character=='\n'?' ':character):'_';
    }
    check(received_text(bytes)==restricted && received_text(bytes,true)==expanded &&
          received_row_text(bytes)==row);
    const auto key=private_fixture_key();
    History state;
    state.history.set_capture_key(key);
    const auto words=matrix::encode_private_message(matrix::PrivateMessage{.text=bytes},key);
    for (auto word:words) {
        state.receive(matrix::Decision::data,word);
        check(!state.history.has_text()&&!state.history.selected_file()&&
              !state.signals.records.back().activatable&&state.history.clipboard_text(state.signals.selected).empty());
        for (const auto& record:state.signals.records)
            for (const auto& cell:record.cells)check(cell.text.find('\n')==std::string::npos);
    }
    state.receive(matrix::Decision::complete);
    check(state.history.has_text() && state.detail.display_text=="Possible text" &&
          state.detail.text==restricted && !state.history.selected_file());
    const auto original_id=state.signals.selected;
    check(state.signals.records.back().activatable&&state.history.clipboard_text(original_id)==restricted);
    check(state.signals.records.back().cells.back().text=="Possible text · "+row.substr(0,64));
    state.history.set_shellcode(true,state.signals,state.detail);
    check(state.detail.text==expanded);
    state.history.toggle_text(state.signals,state.detail);
    check(state.detail.display_text.empty() && state.detail.text.starts_with("Possible text · "));
    check(state.history.clipboard_text(original_id)==expanded);
    state.history.set_shellcode(false,state.signals,state.detail);
    state.history.toggle_text(state.signals,state.detail);
    check(state.detail.text==restricted && state.detail.display_text=="Possible text" &&
          state.signals.selected==original_id);
    state.history.select("nonexistent",state.signals,state.detail);
    check(state.detail.text==restricted && state.signals.selected==original_id);
    // Permission changes re-filter the original retained bytes.
    state.history.set_shellcode(true,state.signals,state.detail);
    check(state.detail.text==expanded);
    state.history.set_shellcode(false,state.signals,state.detail);
    check(state.detail.text==restricted&&state.history.clipboard_text(original_id)==restricted);
}

void matrix_incomplete_and_bounded_history() {
    History state;
    state.receive(matrix::Decision::data,0x30f); // Compact text t.
    check(state.signals.records.size()==1 && !state.history.has_text());
    state.receive(matrix::Decision::quiet);
    check(!state.signals.records.back().activatable&&state.history.clipboard_text(state.signals.selected).empty());
    state.history.gap(state.signals,state.detail);
    state.receive(matrix::Decision::complete);
    check(!state.history.has_text()&&!state.history.selected_file() &&
          state.detail.text.find("incomplete")!=std::string::npos);
    // A subsequent success must leave the interrupted row incomplete.
    state.receive(matrix::Decision::data,0x30f);
    state.receive(matrix::Decision::complete);
    check(state.signals.records.size()==2 && state.history.has_text() &&
          state.detail.text.find("t")!=std::string::npos);
    const auto complete_id=state.signals.selected;
    state.history.select(state.signals.records.front().id,state.signals,state.detail);
    check(!state.history.has_text() && state.detail.text.find("incomplete")!=std::string::npos);
    check(state.history.clipboard_text(state.signals.selected).empty()&&
          state.history.clipboard_text(complete_id)=="t");
    state.history.select(complete_id,state.signals,state.detail);
    check(state.history.has_text());
    state.receive(matrix::Decision::data,0x30f);
    state.history.clear(state.signals,state.detail);
    check(state.history.clipboard_text(complete_id).empty());
    state.receive(matrix::Decision::data,0x30f);
    state.receive(matrix::Decision::complete);
    check(state.signals.records.empty() && state.detail.text.empty() && !state.history.has_text());
    for (std::size_t i=0;i<gui::matrix_ui::MessageHistory::maximum_records+5;++i) {
        state.receive(matrix::Decision::data,0x30f);
        state.receive(matrix::Decision::complete);
    }
    check(state.signals.records.size()==gui::matrix_ui::MessageHistory::maximum_records);
    const auto first=state.signals.records.front().id;
    const auto last=state.signals.records.back().id;
    state.history.select(first,state.signals,state.detail);
    state.history.erase_selected(state.signals,state.detail);
    check(state.signals.records.size()==gui::matrix_ui::MessageHistory::maximum_records-1&&
          state.history.clipboard_text(first).empty());
    state.history.select(last,state.signals,state.detail);
    check(state.history.has_text() && state.signals.selected==last);
    state.history.reset_history(state.signals,state.detail);
    check(state.signals.records.empty() && state.signals.selected.empty() &&
          state.detail.text.empty() && !state.history.has_text());
    state.receive(matrix::Decision::data,0x30f);
    state.receipt.satellite_pass_end=true;
    state.receive(matrix::Decision::complete);
    state.history.select(state.signals.records.back().id,state.signals,state.detail);
    check(state.history.has_text()&&!state.signals.records.back().activatable&&
          state.history.clipboard_text(state.signals.selected).empty());
}

void editor_and_key_utilities() {
    // A simulation may use the noise-only channel with no draft. Check the
    // real Transmit action without starting a device or an audio session.
    gui::Application app({});
    app.select(F::fast_mode,"matrix");
    check(app.field(F::matrix_source).selected=="live");
    const auto edit_bits=[&](std::string text) {
        app.edit(F::matrix_message_bits,std::move(text));
        return app.field(F::matrix_message_bits).display_text;
    };
    check(edit_bits("0")=="10 bits incl. 9 pad");
    check(app.enabled(C::matrix_run_operation));
    check(edit_bits("000101")=="10 bits incl. 4 pad");
    check(edit_bits("\t00 01\r\n0\f1\v")=="10 bits incl. 4 pad");
    const auto limit=matrix::message_raw_bit_limit();
    check(edit_bits(std::string(limit,'0'))==std::to_string(limit)+" bits");
    check(edit_bits(std::string(limit+1,'0'))=="Maximum "+std::to_string(limit)+" bits");
    for (const std::string& bad:{std::string("0102"),std::string("0b101"),std::string("0,1"),
                                std::string("01x"),std::string("0\0" "1",3),std::string("0\xc2\xa0" "1")})
        check(edit_bits(bad)=="Use 0 or 1");
    for (const auto* empty:{""," \t\r\n"}) {
        check(edit_bits(empty).empty());
        check(!app.enabled(C::matrix_run_operation));
    }
    app.close();
    check(gui::valid_clipboard_text(Bytes{'h','i','\n',0xc3,0xa9,0xf0,0x9f,0x8c,0x8d}));
    for (const auto& bad:{Bytes{0},Bytes{0xc0,0x80},Bytes{0xed,0xa0,0x80},
                         Bytes{0xf4,0x90,0x80,0x80},Bytes{0xe2,0x82},Bytes{0x80}})
        check(!gui::valid_clipboard_text(bad));
    check(gui::valid_clipboard_text({}));
    check(gui::display_label("name\n\tlabel")=="name  label");
    check(gui::key_entry_names(" Home, Portable , Caf\xc3\xa9 ")==
          std::vector<std::string>({"Home","Portable","Caf\xc3\xa9"}));
    const std::vector<std::string> names{"A|B","None","_Home","Home","A&B","AB","Path/Back\\slash"};
    check(gui::key_choice_labels(names)==std::vector<std::string>({
        "1. A|B","2. None","3. _Home","4. Home","5. A&B","6. AB","7. Path/Back\\slash"}));
    check(gui::key_choice_labels({}).empty());
    for (const auto* invalid:{"", " ", ",Home", "Home,", "Home,,Portable"}) {
        bool rejected=false;
        try {(void)gui::key_entry_names(invalid);} catch (const Error&) {rejected=true;}
        check(rejected);
    }
    bool empty=false;
    try {(void)gui::folder_uri({});} catch (const Error&) {empty=true;}
    check(empty);
#ifdef _WIN32
    check(gui::folder_uri(std::filesystem::path(u8"C:/Key folders/Caf\u00e9 #?%$`'\""))==
          "file:///C:/Key%20folders/Caf%C3%A9%20%23%3F%25%24%60%27%22");
    check(gui::folder_uri(std::filesystem::path(u8"//server/share/Key folders"))=="file://server/share/Key%20folders");
#else
    check(gui::folder_uri(std::filesystem::path(u8"/tmp/Key folders/Caf\u00e9 #?%$`'\""))==
          "file:///tmp/Key%20folders/Caf%C3%A9%20%23%3F%25%24%60%27%22");
#endif
    check(gui::folder_uri(std::filesystem::current_path()/"folder"/".."/"keys")==
          gui::folder_uri(std::filesystem::current_path()/"keys"));
}
}
int main() {
    try {
        editor_and_key_utilities();
        supported_modem_launch_and_selection();
        automatic_file_saving_control();
        matrix_gpu_preference();
        modem_drafts_and_hidden_actions();
        matrix_received_content_boundary();
        matrix_incomplete_and_bounded_history();
        std::cout<<"Native GUI policies for Matrix, Fast and Legacy passed\n";
    } catch (const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
