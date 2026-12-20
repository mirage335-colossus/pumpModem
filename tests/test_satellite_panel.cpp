#include "../src/gui/application.hpp"
#include "fixture_keyfile.hpp"
#include <chrono>
#include <fstream>
#include <thread>
#include "../src/gui/matrix/satellite_panel.hpp"
#include "../src/gui/legacy/world_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace datapump;
using namespace datapump::gui;
using namespace datapump::satellite;
using namespace datapump::gui::matrix_ui;
using F=ui::Field;
using C=ui::Command;
using P=ui::Page;
namespace {
void check(bool ok,std::string message) {if(!ok)throw std::runtime_error(message);}
const ui::Control& control(F f,P page=P::matrix_satellite) {
    for(const auto& c:ui::console_screen())if(c.field==f&&c.page==page)return c;
    throw std::runtime_error("control not found");
}
void model() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    const auto el=builtin_elements().at(44909);
    Orbit orbit(el.line1,el.line2);
    const auto utc=orbit.epoch_utc()+360;
    panel.poll(utc,true,false,false);
    auto& rows=get(F::satellite_list).records;
    check(rows.size()==catalog().size(),"incomplete mode list");
    const auto p=orbit.at(utc,{});
    const auto rect=legacy_ui::map_viewport(800,400);
    const auto x=unsigned(std::lround(rect.x+(p->longitude_deg+180)*(rect.width-1)/360.));
    const auto y=unsigned(std::lround(rect.y+(90-p->latitude_deg)*(rect.height-1)/180.));
    panel.click(x,y,800,400,panel.revision(),false);
    panel.poll(utc,true,false,false);
    check(rows[0].cells[1].text.find("OFF")!=std::string::npos,"left click did not disable RS-44");
    panel.select(F::satellite_list,"mode-0");
    panel.poll(utc,true,false,false);
    panel.click(x,y,800,400,panel.revision(),true);
    panel.select(F::satellite_operation,"track");
    panel.poll(utc,true,false,false);
    check(panel.channel()==145965000.,"auto selection did not choose overhead RS-44");
    const auto location=satellite_site(x,y,800,400);
    const auto q=1-orbit.at(utc,*location)->range_rate_km_s/299792.458;
    auto& status=get(F::satellite_status).text;
    check(status.find("LSB TX "+std::to_string(std::llround(145965000/q+1550)))!=std::string::npos,
          "wrong inverting TX "+status);
    check(status.find("USB RX "+std::to_string(std::llround(435640000*q-1550)))!=std::string::npos,
          "wrong downlink "+status);
    panel.poll(utc+1,true,true,false);
    check(status.find("Automatic tuning paused")!=std::string::npos,"tuned before Matrix accepted the link");
    panel.commit_link(panel.channel());
    panel.poll(utc+2,true,true,false,18.75);
    check(status.find("site error alone may exceed search")!=std::string::npos,
          "regional risk not reported against the Matrix search");
    check(status.find("Enter the IC-7100")!=std::string::npos,"accepted link did not advance to USB setup");
    panel.select(F::satellite_power,"5");
    panel.poll(utc+3,true,true,false);
    check(status.find("Automatic tuning paused")!=std::string::npos,"changed budget used old approval");
    panel.commit_link({},"Rejected test budget");
    panel.poll(utc+4,true,true,false);
    check(status.find("Rejected test budget")!=std::string::npos&&panel.console_notice()=="Rejected test budget",
          "rejected plan not reported");
    panel.commit_link(panel.channel());
    panel.poll(utc+189,true,false,true);
    check(panel.channel()==145965000.,"changed during TX");
    panel.select(F::satellite_target,"mode-2");
    get(F::satellite_rx_lo).text="9750000000";get(F::satellite_tx_lo).text="2256000000";
    panel.activate(C::satellite_set_site);
    panel.poll(utc+86400*31,true,false,false);
    check(panel.channel()==2400100000.&&status.find("USB TX 1440")!=std::string::npos&&
          status.find("USB RX 739")!=std::string::npos,"QO-100 converter or protected center "+status);
    check(status.find("import a new Gpredict")!=std::string::npos,"missing stale warning");
    panel.select(F::satellite_operation,"scan");
    panel.poll(utc+86400*31,true,false,false);
    check(!panel.channel()&&status.find("passband search")!=std::string::npos,"survey used TX channel");
    panel.select(F::satellite_target,"auto");
    panel.poll(utc+86400*31+40,true,true,false);
    check(status.find("skips QO-100")!=std::string::npos,"unsupported automatic QO-100 IF");
    panel.stop();
}
void accelerated_map() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    constexpr double t=1800000000.;
    panel.select(F::satellite_speed,"1000");
    panel.poll(t,true,false,false);
    auto& status=get(F::satellite_status).text;
    check(status.find("08:00:00 UTC")!=std::string::npos,"wrong initial simulated clock "+status);
    panel.poll(t+.5,true,false,false);
    check(status.find("08:08:20 UTC")!=std::string::npos,"map clock missed 1000× step "+status);
    panel.select(F::satellite_speed,"1");
    panel.poll(t+.5,true,false,false);
    panel.poll(t+1.5,true,false,false);
    check(status.find("08:08:21 UTC")!=std::string::npos,"speed change lost clock "+status);
    panel.source_changed();
    get(F::matrix_source).selected="live";
    panel.poll(t+2,true,false,false);
    check(status.find("08:00:02 UTC")!=std::string::npos&&!get(F::satellite_speed).enabled,
          "simulated clock carried over to live");
}
void simulated_reception() {
    using namespace std::chrono_literals;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    constexpr double t=1800000000.;
    const auto el=builtin_elements().at(43700);
    const auto satellite=Orbit(el.line1,el.line2).at(t,{});
    panel.poll(t,true,false,false);
    get(F::satellite_latitude).text=std::to_string(satellite->latitude_deg);
    get(F::satellite_longitude).text=std::to_string(satellite->longitude_deg);
    panel.activate(C::satellite_set_site);
    panel.select(F::satellite_target,"mode-2");
    panel.select(F::satellite_operation,"listen");
    panel.poll(t,true,true,false); // Simulation takes precedence over a stale live request.
    const auto& rows=get(F::satellite_list).records;
    const auto deadline=std::chrono::steady_clock::now()+8s;
    double wall=t;
    while(std::chrono::steady_clock::now()<deadline&&rows[2].cells[0].tone!=ui::TextTone::positive) {
        std::this_thread::sleep_for(5ms);
        panel.poll(wall+=.1,true,true,false);
    }
    check(rows[2].cells[0].tone==ui::TextTone::positive&&
          rows[2].cells[2].text.find("Sim FT4")!=std::string::npos&&
          !panel.spectrum().empty()&&!panel.channel(),"no green FT4 evidence from simulated audio");
    panel.select(F::satellite_operation,"preview");
    panel.select(F::satellite_speed,"1000");
    panel.poll(wall,true,false,false);
    panel.poll(wall+1,true,false,false);
    check(rows[2].cells[0].text=="X"&&panel.spectrum().empty(),"simulation evidence did not expire");
}
const ui::Control& action(C command,P page=P::matrix_satellite) {
    for(const auto& c:ui::console_screen())if(c.command==command&&c.page==page)return c;
    throw std::runtime_error("action not found");
}
void private_file() {
    using namespace std::chrono_literals;
    const auto root=std::filesystem::temp_directory_path()/("dp-satellite-file-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(root),"temporary attachment directory");
    struct Cleanup {
        std::filesystem::path root;
        ~Cleanup(){std::error_code ec;std::filesystem::remove_all(root,ec);}
    } cleanup{root};
    const auto key=root/"test.key",note=root/"note.txt";
    check(create_keyring(key,{"Satellite test"},std::nullopt,fixture_keyfile::generation()).audio_used,"fixture key");
    std::ofstream(note)<<"Test file contents";
    Application app({.simulation=true,.page=P::matrix_satellite});
    app.start();app.tick();
    auto supply=[&](const auto& path) {
        auto requests=app.take_services();
        check(requests.size()==1&&requests.front().kind==ui::ServiceKind::open_file,"missing local file picker");
        app.complete_service({.id=requests.front().id,.value=path.string()});
    };
    app.select(control(F::matrix_security),"private");
    supply(key);
    const auto deadline=std::chrono::steady_clock::now()+8s;
    while(app.field(F::matrix_security).selected!="private"&&std::chrono::steady_clock::now()<deadline) {
        std::this_thread::sleep_for(10ms);app.tick();
    }
    const auto& attach=action(C::matrix_attach_file);
    check(app.control(attach).visible&&app.control(attach).enabled,"private file control not ready");
    app.activate(attach);
    const auto rejected=app.take_services();
    check(rejected.size()==1,"missing attachment request");
    app.select_page(P::console);
    app.complete_service({.id=rejected[0].id,.value="//example.invalid/share/note.txt"});
    check(app.field(F::matrix_status).text.find("Select a local")!=std::string::npos,
          "switching tabs bypassed the satellite attachment path check");
    app.select_page(P::matrix_satellite);
    app.edit(control(F::matrix_message_text),"Back to text");
    app.activate(attach);supply(note);
    check(app.field(F::matrix_editor_mode).selected=="file"&&
          app.control(control(F::matrix_message_text)).label.find("note.txt")!=std::string::npos,"file draft missing");
    app.activate(action(C::matrix_file_draft));
    check(app.field(F::matrix_editor_mode).selected=="text"&&app.field(F::matrix_message_text).text=="Back to text",
          "removing file discarded text");
    app.select_page(P::console);
    check(app.field(F::matrix_message_text).text=="Back to text","Console lost shared draft");
    app.select_page(P::matrix_satellite);
    app.close();
}
void application() {
    Application app({.simulation=true,.page=P::matrix_satellite,.simulation_only=true});
    app.start();app.tick();
    check(app.page()==P::matrix_satellite&&app.page_visible(P::matrix_satellite),"missing page");
    const auto bitmap=std::ranges::find(ui::console_screen(),ui::Bitmap::matrix_satellite_map,&ui::Control::bitmap);
    check(bitmap!=ui::console_screen().end()&&bitmap->secondary_pointer,"missing map pointer");
    const auto view=app.bitmap(*bitmap,800);
    check(view.revision!=0,"map did not initialize");
    app.bitmap_pointer(*bitmap,200,100,800,400,true,view.revision,false,false,true);
    const auto lat=app.field(F::satellite_latitude).text;
    check(!lat.empty(),"site not set");
    const auto lon=app.field(F::satellite_longitude).text;
    check(app.field(F::satellite_radius).selected=="5","first click radius");
    for(auto radius:{"10","25","50","100","250","500","5"}) {
        app.bitmap_pointer(*bitmap,201,101,800,400,true,app.bitmap(*bitmap,800).revision,false,false,true);
        check(app.field(F::satellite_radius).selected==radius&&app.field(F::satellite_latitude).text==lat&&
              app.field(F::satellite_longitude).text==lon,"nearby click changed center or skipped radius");
    }
    app.select(control(F::satellite_radius),"250");
    app.bitmap_pointer(*bitmap,300,110,800,400,true,view.revision,false,false,true);
    check(app.field(F::satellite_latitude).text==lat,"stale map changed station");
    const auto& map_button=action(C::satellite_full_map);
    check(app.control(map_button).visible&&app.control(map_button).enabled,"missing full map button");
    app.activate(map_button);
    auto overlay=app.overlay();
    check(overlay&&overlay->generation,"missing satellite map view");
    auto back=std::ranges::find(overlay->controls,C::dismiss_overlay,&ui::Control::command);
    check(back!=overlay->controls.end()&&app.control(*back).enabled,"no accessible Back button");
    auto map=std::ranges::find(overlay->controls,ui::Bitmap::matrix_satellite_map,&ui::Control::bitmap);
    check(map!=overlay->controls.end()&&map->secondary_pointer,"expanded map lost pointer controls");
    const auto revision=app.bitmap(*map,1200).revision;
    app.bitmap_pointer(*map,620,327,1200,640,true,revision,false,false,true);
    check(app.field(F::satellite_latitude).text!=lat&&app.overlay()==overlay,"expanded map did not set site");
    check(app.field(F::satellite_radius).selected=="5","new station did not reset radius");
    app.bitmap_pointer(*map,619,327,1200,640,true,app.bitmap(*map,1200).revision,false,false,true);
    check(app.field(F::satellite_radius).selected=="10","expanded map did not cycle radius");
    const auto after=app.field(F::satellite_latitude).text;
    app.bitmap_pointer(*map,460,430,1200,640,true,revision,false,false,true);
    check(app.field(F::satellite_latitude).text==after,"expanded map accepted stale click");
    app.activate(*back);
    check(!app.overlay(),"Back did not restore panel");
    app.activate(map_button);
    check(app.overlay_key({ui::Key::escape})&&!app.overlay(),"Escape did not restore panel");

    for(auto f:{F::matrix_message_text,F::matrix_signals,F::matrix_signal_detail,F::matrix_source,F::matrix_security})
        check(app.control(control(f)).visible,"missing inline transfer or setup control");
    auto waterfall=std::ranges::find_if(ui::console_screen(),[](const auto& c) {
        return c.page==P::matrix_satellite&&c.bitmap==ui::Bitmap::matrix_waterfall;
    });
    check(waterfall!=ui::console_screen().end()&&app.control(*waterfall).visible,"missing inline waterfall");
    const auto& survey=action(C::satellite_listen);
    check(app.control(survey).visible&&app.control(survey).enabled&&app.control(survey).label=="Listen only"&&
          app.control(control(F::satellite_speed)).enabled,"missing passive simulation controls");
    app.select(control(F::satellite_speed),"1000");
    // Accelerated maps can advance faster than the normal presentation
    // cadence. A new revision must be offered to the adapter on the same
    // poll, otherwise clicks on its still-displayed frame will be rejected.
    auto prior=app.bitmap(*bitmap,800).revision;
    unsigned changes=0;
    for(int i=0;i<9;++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(42));
        const bool present=app.tick();
        const auto current=app.bitmap(*bitmap,800).revision;
        if(current!=prior) {
            check(present,"new simulation map hidden behind presentation throttle");
            ++changes;prior=current;
        }
    }
    check(changes>0,"no playback frames received");
    app.activate(survey);
    check(app.field(F::satellite_operation).selected=="listen"&&
          app.field(F::satellite_status).text.find("1000×")!=std::string::npos&&
          app.control(survey).label=="Stop listening","passive simulation failed to start");
    app.activate(survey);
    check(app.field(F::satellite_operation).selected=="preview"&&
          app.control(survey).label=="Listen only","passive simulation failed to stop");
    app.select(control(F::satellite_speed),"10");
    for(auto cmd:{C::matrix_attach_file,C::matrix_save_file,C::matrix_run_operation,C::matrix_cancel})
        check(app.control(action(cmd)).visible,"missing inline transfer action");
    const auto& noise=action(C::matrix_transmit_noise);
    check(app.control(noise).visible&&!app.control(noise).enabled&&app.control(noise).label=="Transmit noise",
          "missing noise control or playback allowed in simulation");
    check(!app.enabled(C::matrix_attach_file),"file attachment bypassed private mode");
    check(app.control(control(F::satellite_status)).visible&&!app.control(control(F::satellite_import)).visible&&
          !app.control(control(F::satellite_directory)).visible,"wrong default subtab");
    app.edit(control(F::satellite_import),"hidden edit");
    check(app.field(F::satellite_import).text.empty(),"hidden import accepted edit");
    app.activate(action(C::satellite_show_gpredict));
    check(app.control(noise).visible&&!app.control(noise).enabled,"Gpredict changed noise availability");
    check(!app.control(control(F::satellite_status)).visible&&app.control(control(F::satellite_import)).visible&&
          app.control(control(F::satellite_directory)).visible,"Gpredict subtab not shown");
    for(auto cmd:{C::satellite_open,C::satellite_load,C::satellite_save})
        check(app.control(action(cmd)).visible,"missing Gpredict action");
    app.edit(control(F::satellite_import),"pending elements");
    app.edit(control(F::matrix_message_text),"Orbital test");
    app.activate(action(C::satellite_show_pass));
    check(app.control(control(F::satellite_status)).visible&&!app.control(control(F::satellite_import)).visible&&
          !app.control(action(C::satellite_load)).visible,"Pass subtab not restored");
    app.activate(action(C::satellite_show_gpredict));
    check(app.field(F::satellite_import).text=="pending elements"&&
          app.field(F::matrix_message_text).text=="Orbital test","switching subtabs discarded drafts");
    app.activate(action(C::satellite_show_pass));
    check(std::ranges::none_of(ui::console_screen(),[](const auto& c) {
        return c.page==P::matrix_satellite&&(c.field==F::matrix_message_bits||c.command==C::matrix_use_bits_draft);
    }),"binary editor exposed");
    app.select_page(P::console);
    app.edit(control(F::matrix_message_bits,P::console),"0101010101");
    check(app.field(F::matrix_editor_mode).selected=="bits","Console bit fixture not selected");
    app.select_page(P::matrix_satellite);
    check(!app.control(action(C::matrix_run_operation)).enabled,"raw bit draft can run from Satellite");
    app.edit(control(F::matrix_message_text),"Orbital test 2");
    check(app.field(F::matrix_message_text).text=="Orbital test 2"&&
          app.field(F::matrix_editor_mode).selected=="text","satellite draft inaccessible");
    auto& list=control(F::satellite_list);
    app.select(list,"mode-0");
    check(app.field(F::satellite_list).records.at(0).cells[1].text.find("OFF")!=std::string::npos,"list click ignored");
    const auto old=app.field(F::matrix_link_rf_shift).text;
    const auto old_loss=std::stod(app.field(F::matrix_link_loss).text);
    const auto old_power=app.field(F::matrix_radio_fsk).text;
    const auto old_unit=app.field(F::matrix_radio_fsk_unit).selected;
    const auto old_margin=app.field(F::matrix_link_reserve).text;
    for(auto f:{F::satellite_gain,F::satellite_power,F::satellite_margin})
        check(control(f).kind==ui::Kind::choice&&!app.field(f).options.empty(),"missing satellite dropdown");
    check(app.field(F::satellite_gain).selected=="0"&&app.field(F::satellite_power).selected=="40"&&
          app.field(F::satellite_margin).selected=="13","wrong satellite link defaults");
    const auto directory=app.field(F::satellite_directory).text;
    check(control(F::satellite_directory).read_only&&directory==display_prediction_directory()&&
          directory.ends_with("/satellites-predictions"),"predictions directory missing");
    app.edit(F::satellite_directory,"replace");
    check(app.field(F::satellite_directory).text==directory,"predictions directory edit affected path");
    app.edit(F::matrix_fec_channel,"01");
    app.select(control(F::satellite_target),"mode-0");
    app.select(control(F::satellite_operation),"track");
    const auto carrier=app.field(F::matrix_link_carrier).text;
    check(carrier!="Auto"&&std::stod(carrier)==145965000.,"no nominal channel: "+carrier+" "+app.field(F::satellite_status).text);
    check(app.field(F::matrix_link_spread).selected=="hf-best","wrong spread");
    check(std::stod(app.field(F::matrix_radio_fsk).text)==40&&app.field(F::matrix_radio_fsk_unit).selected=="w"&&
          std::stod(app.field(F::matrix_link_loss).text)==old_loss&&std::stod(app.field(F::matrix_link_reserve).text)==13,
          "satellite defaults not transferred to Matrix");
    app.select(control(F::satellite_gain),"3");
    app.select(control(F::satellite_gain),"6");
    app.select(control(F::satellite_margin),"9");
    app.select(control(F::satellite_power),"4");
    check(std::stod(app.field(F::matrix_link_loss).text)==old_loss-6&&
          std::stod(app.field(F::matrix_link_reserve).text)==9&&std::stod(app.field(F::matrix_radio_fsk).text)==4,
          "gain credited repeatedly or changed budget not applied");
    app.select(control(F::satellite_power),"2000");
    check(app.field(F::satellite_power).selected=="4","unknown TX power accepted");
    check(app.field(F::matrix_fec_channel).text=="01","FEC channel spelling changed");
    app.select_page(P::console);
    check(!app.control(control(F::matrix_link_rf_shift,P::console)).enabled,"shift not locked");
    for(auto f:{F::matrix_link_loss,F::matrix_radio_fsk,F::matrix_radio_fsk_unit,F::matrix_link_reserve})
        check(!app.control(control(f,P::console)).enabled,"satellite budget not locked");
    app.edit(F::matrix_link_carrier,"8125");
    check(app.field(F::matrix_link_carrier).text==carrier,"stale edit changed carrier");
    app.select_page(P::matrix_satellite);
    app.select(control(F::satellite_operation),"preview");
    check(app.field(F::matrix_link_rf_shift).text==old,"operator shift not restored");
    check(std::stod(app.field(F::matrix_link_loss).text)==old_loss&&app.field(F::matrix_radio_fsk).text==old_power&&
          app.field(F::matrix_radio_fsk_unit).selected==old_unit&&app.field(F::matrix_link_reserve).text==old_margin,
          "operator budget not restored");
    app.activate(action(C::satellite_show_gpredict));
    app.edit(control(F::satellite_import),"not an orbit");
    app.activate(C::satellite_load);
    check(!app.field(F::satellite_status).text.empty(),"no import diagnosis");
    app.activate(C::satellite_open);
    const auto requests=app.take_services();
    check(!requests.empty(),"missing file picker");
    app.complete_service({.id=requests.back().id,.value="//example.invalid/share/filename"});
    app.select(control(F::satellite_margin),"8");
    check(app.field(F::satellite_status).text.find("Select a local")!=std::string::npos,"remote picker path not rejected");
    app.close();
}
}
int main() {
    try {
        model();accelerated_map();simulated_reception();application();private_file();
        std::cout<<"Satellite panel checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
