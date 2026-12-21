#include "../src/gui/local_access.hpp"
#include "datapump/types.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
#include <unistd.h>
#endif

namespace {
using namespace datapump::gui::local_access;
using namespace std::chrono_literals;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
std::string execute(detail::TestOperation op,std::int64_t target,std::int64_t reference,int index) {
    static unsigned refusals=0;
    switch(op) {
    case detail::TestOperation::clock_check:return target||reference||index?"unexpected clock-check arguments":"";
    case detail::TestOperation::clock_set:
        return target==1'800'000'000'000'000LL&&reference>0&&!index?"":"unexpected clock-set arguments";
    case detail::TestOperation::radio:
        if(index==3)return {};
        if(index==8) {std::this_thread::sleep_for(70ms);return {};}
        if(index==9)_exit(3);
        return "fixture has no such IC-7100 "+std::to_string(++refusals);
    }
    return "unknown fixture operation";
}
void rejects_clock(bool check,std::int64_t target,std::int64_t reference) {
    bool invalid=false;
    try {clock(check,target,reference);}catch(const datapump::Error& e) {
        invalid=std::string_view(e.what()).find("Invalid local permission request")!=std::string_view::npos;
    }
    require(invalid,"invalid numeric request reached the privileged operation");
}
void broker() {
    // The fixture executor has no device, sudo, setfacl or clock side effects.
    detail::start_fixture(execute);
    const auto first=radio_permission("/dev/ttyUSB3");
    require(first.empty(),("valid radio request was lost: "+first).c_str());
    require(radio_permission("/dev/ttyUSB2")=="fixture has no such IC-7100 1"&&
            radio_permission("/dev/ttyUSB2")=="fixture has no such IC-7100 1",
            "operation error was lost or repeated privilege requests escaped cooldown");
    require(radio_permission("/dev/ttyUSB3;touch /tmp/x").find("port only")!=std::string::npos,
            "an arbitrary path reached the broker");
    clock(true,0,0);
    const auto now=std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    clock(false,1'800'000'000'000'000LL,now);
    rejects_clock(true,1,0);
    rejects_clock(false,1'800'000'000'000'000LL,now+60'000'000LL);
    rejects_clock(false,1'800'000'000'000'000LL,now-3'601'000'000LL);
    rejects_clock(false,-1,now);
    std::stop_source stopped;stopped.request_stop();
    require(radio_permission("/dev/ttyUSB3",stopped.get_token()).find("cancelled")!=std::string::npos,
            "pre-cancelled operation was sent");
    std::stop_source cancel;
    std::string cancelled;
    std::jthread work([&]{cancelled=radio_permission("/dev/ttyUSB8",cancel.get_token());});
    std::this_thread::sleep_for(10ms);cancel.request_stop();work.join();
    require(cancelled.find("cancelled")!=std::string::npos,"in-flight cancellation was lost");
    require(radio_permission("/dev/ttyUSB3").empty(),"cancel-response race poisoned the next operation");
    std::atomic<unsigned> success=0;
    std::jthread a([&]{if(radio_permission("/dev/ttyUSB3").empty())++success;});
    std::jthread b([&]{try {clock(true,0,0);++success;}catch(...){}});
    a.join();b.join();
    require(success==2,"concurrent callers mixed private responses");
    require(!radio_permission("/dev/ttyUSB9").empty(),"dead broker reported success");
    require(!radio_permission("/dev/ttyUSB3").empty(),"closed broker endpoint was reused");
    shutdown();
    detail::start_fixture(execute,true);
    require(radio_permission("/dev/ttyUSB3").find("no_new_privs")!=std::string::npos,
            "inherited privilege restriction was hidden");
    shutdown();
}
#endif
void identity() {
    require(detail::ic7100_identity("10c4","ea60","IC-7100 12345678 A"),"raw USB serial identity rejected");
    require(detail::ic7100_identity("10c4","ea60","IC-7100_12345678_A"),"normalized USB serial identity rejected");
    for(auto serial:{"IC-7100 12345678 B","IC-7100  A","IC-7100 ../1 A","IC-7300 12345678 A",
                     "IC-7100 12345678_A","IC-7100 12345678 A\n"})
        require(!detail::ic7100_identity("10c4","ea60",serial),"unrelated USB interface accepted");
    require(!detail::ic7100_identity("0000","ea60","IC-7100 12345678 A")&&
            !detail::ic7100_identity("10c4","0000","IC-7100 12345678 A"),"USB vendor/product ignored");
    require(detail::usb_index("/dev/ttyUSB0")==0&&detail::usb_index("/dev/ttyUSB9999")==9999,
            "bounded USB index rejected");
    for(auto device:{"/dev/ttyACM0","/dev/serial/by-id/radio","/dev/ttyUSB-1","/dev/ttyUSB+1",
                     "/dev/ttyUSB00","/dev/ttyUSB10000","/dev/ttyUSB1/../../etc/passwd","/dev/ttyUSB1\n"})
        require(detail::usb_index(device)<0,"noncanonical serial path accepted");
}
}
int main() {
    try {
        identity();
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        broker();
#endif
        std::cout<<"Fixed local permission protocol, cancellation and IC-7100 identity checks passed\n";
        return 0;
    }catch(const std::exception& e) {
        std::cerr<<"Local access fixture failed: "<<e.what()<<'\n';
        return 1;
    }
}
