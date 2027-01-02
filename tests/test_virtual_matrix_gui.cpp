#include "application.hpp"
#include "launch_command.hpp"
#include "matrix/ic7100_hardware.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/virtual_radio/archive.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "datapump/virtual_radio/flac.hpp"
#include "datapump/virtual_radio/station.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace datapump::gui;
using namespace std::chrono_literals;
namespace vr=datapump::virtual_radio;
namespace {
using F=ui::Field;
using C=ui::Command;
constexpr double peak=1798767358.; // RS-44, 2027-01-01 01:35:58 UTC
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
std::string_view last_event(std::string_view report,std::string_view marker) {
    const auto start=report.rfind(marker);
    if(start==report.npos)return {};
    report.remove_prefix(start);
    return report.substr(0,report.find('\n'));
}
struct Scoring {
    double seconds=0;
    unsigned gaps=0;
};
Scoring scoring(const Application& app) {
    const auto& text=app.field(F::matrix_processing).text;
    const auto start=text.find("\nScored ");
    check(start!=text.npos,"missing Matrix scoring status");
    std::istringstream line(text.substr(start));
    Scoring result;
    std::string scored,unit,separator;
    check(bool(line>>scored>>result.seconds>>unit>>separator>>result.gaps),"invalid scoring status");
    return result;
}
struct Library {
    const std::filesystem::path path=std::filesystem::read_symlink("/proc/self/exe").parent_path()/"datapump.dpvtr";
    bool created=false;
    void install() {
        check(!std::filesystem::exists(path),"refusing to overwrite existing archive");
        vr::Archive archive;
        std::vector<std::int16_t> pcm(vr::sample_rate*2);
        std::mt19937 random(44909);
        for(auto& sample:pcm)sample=std::int16_t(int(random()%10801)-5400);
        archive.append({{435500000,435000000,436000000},peak,12000,-12000,12000,
                         .095f,pcm.size()},pcm);
        created=true;
    }
    ~Library() {
        std::error_code ec;
        if(created)std::filesystem::remove(path,ec);
    }
};
int run(Launch launch) {
    using namespace datapump;
    const bool guest=vr::guest();
    const bool noisy=std::getenv("DATAPUMP_TEST_MATRIX_NOISE")!=nullptr;
    const bool automatic=std::getenv("DATAPUMP_TEST_MATRIX_AUTO")!=nullptr;
    const bool acoustic=std::getenv("DATAPUMP_TEST_MATRIX_ACOUSTIC")!=nullptr;
    std::atomic_uint physical=0;
    matrix_ui::SatelliteHardware hardware;
    hardware.discover=[&](auto,auto) {
        if(vr::active())return matrix_ui::virtual_ic7100_usb();
        ++physical;
        return matrix_ui::Ic7100Usb{};
    };
    Library library;
    Application app(launch,hardware);
    auto poll=[&](auto done,std::chrono::seconds limit) {
        const auto until=std::chrono::steady_clock::now()+limit;
        do {
            app.tick();
            if(done())return;
            std::this_thread::sleep_for(10ms);
        } while(std::chrono::steady_clock::now()<until);
        throw std::runtime_error("station did not reach the expected state");
    };
    try {
        const bool switch_usb=acoustic&&!guest&&!noisy;
        if(switch_usb) {
            // Matrix already borrows the console tuner. Change its endpoint
            // before the first poll, so no physical radio is ever opened.
            app.select(F::fast_mode,"matrix");
            app.select(F::transceiver_radio,"usb");
        } else if(!guest) {
            if(!acoustic)library.install();
            app.select(F::fast_mode,"legacy");
            app.select(F::transceiver_radio,"virtual-host");
            check(vr::active(),"no virtual host");
            vr::stop();
            vr::start_host(peak-(automatic?330.:52.));
        }
        app.start();
        if(acoustic) {
            if(switch_usb) {
                check(app.field(F::transceiver_radio).selected=="usb","missing initial USB route");
                app.select(F::transceiver_radio,"virtual-host");
                poll([]{return vr::active();},5s);
            } else app.select(F::fast_mode,"matrix");
            app.toggle(F::matrix_gpu,false);
            const auto dial=noisy?1'855'000u:vr::default_dial_hz;
            if(noisy)app.edit(F::transceiver_rf_shift,std::to_string(dial));
            const auto baseband=app.field(F::transceiver_baseband).selected;
            const auto oscillator=app.field(F::transceiver_shift).selected;
            const auto& controls=ui::console_screen();
            const auto preset=std::ranges::find(controls,F::matrix_link_preset,&ui::Control::field);
            check(preset!=controls.end()&&app.control(*preset).visible&&app.control(*preset).enabled,
                  "Acoustic preset unavailable on Matrix Console");
            const bool from_simulation=noisy&&!guest;
            if(from_simulation) {
                app.select(F::matrix_source,"simulation");
                app.select(*preset,"acoustic");
                app.edit(F::transceiver_rf_shift,"1856000");
                app.select(F::matrix_source,"live");
                check(launch_command::parse_matrix_rf_shift(app.field(F::matrix_link_rf_shift).text)==1'856'000,
                      "Restoring Acoustic overwrote an explicit dial edit");
                app.select(F::transceiver_shift,oscillator);
                app.edit(F::transceiver_rf_shift,std::to_string(dial));
                app.select(F::matrix_source,"simulation");
            }
            app.select(*preset,"acoustic");
            if(from_simulation) {
                poll([&]{return app.field(F::matrix_link_preset).selected=="select";},4s);
                check(launch_command::parse_matrix_rf_shift(app.field(F::matrix_link_rf_shift).text)==0,
                      "Acoustic simulation lost baseband operation");
                app.select(F::fast_mode,"screensaver");
                check(app.page()==ui::Page::screensaver,"could not leave the Matrix Console");
                app.select(F::fast_mode,"matrix");
                app.select(F::matrix_source,"live");
            }
            poll([&]{return app.field(F::matrix_link_status).text!="Applying…";},8s);
            check(app.field(F::matrix_link_status).text=="Accepted","Acoustic preset not accepted");
            check(launch_command::parse_matrix_rf_shift(app.field(F::matrix_link_rf_shift).text)==dial&&
                  app.field(F::legacy_dial).text==std::to_string(dial)&&
                  app.field(F::matrix_link_baseband).selected==baseband&&
                  app.field(F::matrix_link_shift_oscillator).selected==oscillator,
                  "Acoustic changed the virtual dial or oscillators");
            if(guest) {
                if(noisy)app.select(F::transceiver_added_noise,"30");
                const auto& rows=app.field(F::matrix_signals).records;
                const auto start=vr::utc_now();
                poll([&]{return std::ranges::any_of(rows,[](const auto& row){return row.activatable;})||
                                   vr::utc_now()>start+22.;},35s);
                const auto score=scoring(app);
                check(score.seconds>7.&&score.gaps==0,"Acoustic receiver did not score continuous audio");
                const auto found=std::ranges::find_if(rows,[](const auto& row){return row.activatable;});
                if(noisy)check(found==rows.end(),"noise closed an Acoustic message");
                else check(found!=rows.end()&&found->cells.back().text=="Possible text · test",
                           "guest missed the exact Acoustic message");
            } else {
                const auto send=std::ranges::find_if(controls,[](const auto& control) {
                    return control.page==ui::Page::console&&control.command==C::matrix_run_operation;
                });
                check(send!=controls.end()&&app.control(*send).visible&&!app.control(*send).enabled,
                      "Matrix Console should require a message");
                app.edit(F::matrix_message_text,"test");
                app.select(F::transceiver_radio,"virtual-guest");
                poll([]{return vr::guests()==1;},10s);
                const auto ready=vr::utc_now()+5.;
                poll([&]{return app.control(*send).enabled&&vr::utc_now()>=ready;},12s);
                app.activate(*send);
                poll([&]{return app.field(F::matrix_message_text).text.empty();},14s);
                poll([]{return !vr::guests();},40s);
            }
            app.close();
            poll([&]{return app.finished();},10s);
            check(!physical,"attempted hardware discovery for Acoustic");
            std::cerr<<(!guest?"Matrix virtual host played\n":noisy?
                        "Matrix virtual guest rejected\n":"Matrix virtual guest decoded\n")<<std::flush;
            return 0;
        }
        app.select(F::fast_mode,"satellite");
        check(app.page()==ui::Page::matrix_satellite,"no Matrix Satellite page");
        app.tick();
        check(app.field(F::satellite_operation).selected=="track","first poll cancelled Track Matrix");
        app.toggle(F::matrix_gpu,false);
        const auto modes=satellite::catalog();
        const auto index=std::ranges::find(modes,44909,&satellite::Mode::norad)-modes.begin();
        check(index!=std::ssize(modes),"RS-44 missing from catalog");
        app.select(F::satellite_target,"mode-"+std::to_string(index));
        if(automatic) {
            check(!noisy&&app.field(F::satellite_pass_use).selected=="auto"&&
                  app.field(F::satellite_shared_cn0).selected=="auto"&&
                  app.field(F::satellite_gain).selected=="auto","expected automatic vertical station");
        } else {
            // Shortest alone selects by local link budget. Agree on a public
            // waveform even though the two station locations differ.
            app.toggle(F::developer_mode,true);
            app.select(F::satellite_pass_use,"shortest");
            app.select(F::satellite_shared_cn0,"45");
            app.select(F::transceiver_gain,"18");
            check(app.field(F::satellite_gain).selected=="18"&&
                  app.field(F::satellite_pass_use).selected=="shortest"&&
                  app.field(F::satellite_shared_cn0).selected=="45","station link settings were not applied");
        }
        if(guest) {
            app.edit(F::satellite_latitude,"30.510399");
            app.edit(F::satellite_longitude,"-97.677470");
            app.activate(C::satellite_set_site);
            check(app.field(F::satellite_latitude).text=="30.5103990"&&
                  app.field(F::satellite_longitude).text=="-97.6774700","guest lost its separate site");
            if(noisy)app.select(F::transceiver_added_noise,"30");
            check(app.field(F::transceiver_added_noise).selected==(noisy?"30":"-60"),"unexpected guest noise");
        } else {
            app.edit(F::matrix_message_text,"t");
            poll([&]{return app.enabled(C::satellite_schedule);},12s);
            app.select(F::transceiver_radio,"virtual-guest");
            poll([]{return vr::guests()==1;},10s);
            const auto ready=std::chrono::steady_clock::now()+3s;
            poll([&]{return std::chrono::steady_clock::now()>=ready;},10s);
            app.activate(C::satellite_schedule);
            check(app.enabled(C::matrix_cancel),"no scheduled TX");
            app.select(F::transceiver_time_acceleration,"6");
        }
        const auto& records=app.field(F::matrix_signals).records;
        if(guest&&noisy) {
            // Initial tuning can introduce a gap. Require uninterrupted
            // scoring across actual DATA (-17 to +5) and five quiet slots.
            poll([]{return vr::utc_now()>peak-25.;},45s);
            const auto before=scoring(app);
            check(vr::utc_now()<peak-18.&&before.seconds>0,"guest not scoring before DATA");
            poll([]{return vr::utc_now()>peak+150.;},180s);
            const auto after=scoring(app);
            check(after.gaps==before.gaps&&after.seconds-before.seconds>=140.,
                  "receiver did not continuously score the noisy pass");
            check(std::ranges::none_of(records,[](const auto& row){return row.activatable;}),
                  "noise produced a copyable message");
            app.select(F::fast_mode,"screensaver");
            const auto observation=[&] {
                const auto report=vr::bug_report();
                const auto row=last_event(report,"Matrix-sat RX-observation CPU");
                return row.find(" sat=44909 samples=")!=row.npos&&
                       row.find(" input_gaps="+std::to_string(after.gaps)+" ")!=row.npos;
            };
            poll(observation,15s);
            const auto report=vr::bug_report();
            check(report.find("Matrix-sat RX-closed")==std::string::npos&&
                  report.find("Matrix-sat RX-failed")==std::string::npos,"invalid high-noise result");
        } else if(guest) {
            // Auxiliary beacon rows are independent of the DATA history.
            const auto message=[&](const auto& row) {
                return row.activatable&&row.cells.back().text==(automatic?
                    "Pass ended · complete · Possible text · t":"Possible text · t");
            };
            poll([&]{return std::ranges::any_of(records,message)||vr::utc_now()>peak+(automatic?790.:175.);},
                 automatic?660s:180s);
            const auto row=std::ranges::find_if(records,message);
            check(row!=records.end(),"native receiver did not close the exact word");
            app.select(F::matrix_signals,row->id);
            const auto& detail=app.field(F::matrix_signal_detail);
            if(automatic) {
                check(detail.text=="t"&&detail.display_text=="Pass ended · message complete",
                      "pass-end text did not have a qualified boundary");
                app.activate(C::matrix_toggle_signal_text);
                check(detail.text.find("No full 10-bit interval remained")!=std::string::npos,
                      "missing physical pass-end qualification");
            }
            check(detail.text.starts_with("Possible text\nBits: 1100001111\n"),"unexpected received bits");
            const auto report=vr::bug_report();
            const auto closure=last_event(report,"Matrix-sat RX-closed CPU n10=1 ");
            check(closure.find(" sat=44909 samples=")!=closure.npos&&
                  report.find("RF-window")==std::string::npos&&report.find("TX-played")==std::string::npos,
                  "missing or nonlocal guest evidence");
        } else {
            poll([&]{return app.field(F::matrix_message_text).text.empty()||
                          !app.enabled(C::matrix_cancel)||!vr::guests()||vr::utc_now()>peak+(automatic?420.:120.);},
                 automatic?420s:120s);
            check(app.field(F::matrix_message_text).text.empty(),"host did not complete playback");
            const auto report=vr::bug_report();
            const auto window=last_event(report,"sat=44909 RF=present range-noise");
            check(report.find("Matrix-sat scheduled unmeasured n10=1 sat=44909 headroom_dB=")!=std::string::npos&&
                  report.find("Matrix-sat TX-played CPU n10=1 sat=44909")!=std::string::npos&&
                  window.find(noisy?"floor_dBFS=-36":"floor_dBFS=-66")!=window.npos,
                  "missing host RF or playback evidence");
            app.select(F::fast_mode,"screensaver");
            poll([]{return !vr::guests();},automatic?660s:200s);
        }
        app.close();
        poll([&]{return app.finished();},10s);
        check(!physical,"physical radio discovery attempted");
    } catch(const std::exception& e) {
        std::cerr<<"Matrix virtual failure: "<<e.what()<<"\n"<<vr::bug_report()<<std::flush;
        throw;
    }
    std::cerr<<(!guest?"Matrix virtual host played\n":noisy?
                "Matrix virtual guest rejected\n":"Matrix virtual guest decoded\n")<<std::flush;
    return 0;
}
}
int main(int argc,char** argv) {
    const auto sink=std::filesystem::path(__FILE__).parent_path()/"fixtures/virtual-null.conf";
    if(!std::filesystem::is_regular_file(sink)||setenv("ALSA_CONFIG_PATH",sink.c_str(),1))return 1;
    if(!std::getenv("DATAPUMP_TEST_MATRIX_ACOUSTIC")&&!vr::flac_available())return 77;
    return gui_main(argc,argv,"virtual-test",run);
}
