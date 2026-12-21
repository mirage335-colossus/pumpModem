#include "../src/gui/matrix/ic7100_usb.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
namespace {
namespace fs=std::filesystem;
using datapump::gui::matrix_ui::ic7100_usb;
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
struct Fixture {
    fs::path sys=fs::temp_directory_path()/("dp-ic7100-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture() {
        if(!fs::create_directory(sys))throw std::runtime_error("cannot create fixture");
        fs::create_directories(sys/"class/tty");
        fs::create_directories(sys/"class/sound");
    }
    ~Fixture() {std::error_code ec;fs::remove_all(sys,ec);}
    fs::path tty(std::string hub,std::string port,std::string serial) {
        const auto usb=sys/"devices"/hub/port;
        const auto path=usb/"interface"/port/"tty"/port;
        fs::create_directories(path);
        fs::create_directory_symlink(path,sys/"class/tty"/port);
        std::ofstream(usb/"idVendor")<<"10c4\n";
        std::ofstream(usb/"idProduct")<<"ea60\n";
        std::ofstream(usb/"serial")<<serial<<'\n';
        std::ofstream(usb/"devnum")<<"12\n";
        return usb;
    }
    fs::path codec(std::string hub,std::string n,std::string id) {
        const auto usb=sys/"devices"/hub/("pcm"+n);
        const auto card=usb/"interface"/"sound"/("card"+n);
        fs::create_directories(card);
        fs::create_directory_symlink(card,sys/"class/sound"/("card"+n));
        std::ofstream(usb/"idVendor")<<"08bb\n";
        std::ofstream(usb/"idProduct")<<"2901\n";
        std::ofstream(usb/"devnum")<<"13\n";
        std::ofstream(card/"id")<<id<<'\n';
        for(const auto direction:{"c","p"}) {
            const auto pcm=card/("pcmC"+n+"D0"+direction);
            fs::create_directories(pcm);
            std::ofstream(pcm/"dev")<<"116:9\n";
        }
        return card;
    }
};
void run() {
    Fixture f;
    const auto auto_pair=[&]{return ic7100_usb({}, {},f.sys);};
    f.tty("hub1","ttyUSB2","IC-7100 12345678 B");
    f.codec("hub0","0","CODEC");
    check(!auto_pair(),"paired interface B");
    f.tty("hub1","ttyUSB1","IC-7100 12345678 A");
    check(!auto_pair(),"paired another hub's codec");
    const auto card=f.codec("hub1","2","CODEC_1");
    const auto first=auto_pair();
    check(first&&first.port=="/dev/ttyUSB1"&&first.pcm=="hw:CARD=CODEC_1,DEV=0","wrong paired USB endpoints");
    check(!ic7100_usb("/dev/ttyUSB2",{},f.sys),"explicit B port accepted");
    fs::remove(f.sys/"class/tty/ttyUSB1");
    f.tty("hub1","ttyUSB0","IC-7100_12345678_A");
    const auto next=ic7100_usb({},first.serial,f.sys);
    check(next.port=="/dev/ttyUSB0"&&next.pcm==first.pcm,"reconnect did not follow USB A serial");
    // The operator originally selected USB1. A second radio can claim it
    // after the first reappears at USB0.
    f.tty("hub2","ttyUSB1","IC-7100 87654321 A");
    f.codec("hub2","5","CODEC_5");
    const auto followed=ic7100_usb(first.port,first.serial,f.sys);
    check(followed.port==next.port&&followed.serial==first.serial&&followed.pcm==first.pcm,
          "explicit initial port prevented following the original radio");
    const auto selected=ic7100_usb(first.port,{},f.sys);
    check(selected.port==first.port&&selected.pcm=="hw:CARD=CODEC_5,DEV=0",
          "initial explicit selection ignored the requested port");
    const auto absent=ic7100_usb(first.port,"IC-7100_11111111_A",f.sys);
    check(!absent&&absent.error.find("clear USB port")!=std::string::npos,
          "missing remembered radio fell back to the requested port or omitted replacement instructions");
    const auto omitted=ic7100_usb({},"IC-7100_11111111_A",f.sys);
    check(!omitted&&omitted.error.find("enter its A port")!=std::string::npos,
          "missing automatic radio fell back or omitted replacement instructions");
    std::ofstream(card.parent_path().parent_path().parent_path()/"devnum")<<"19\n";
    check(auto_pair()!=next,"same-index reconnect kept stale stream");
    f.tty("hub0","ttyUSB3","IC-7100 87654321 A");
    check(!auto_pair(),"ambiguous automatic radio selection");
    check(ic7100_usb({},first.serial,f.sys).port==next.port,"second radio stole an existing selection");
    check(ic7100_usb("/dev/ttyUSB3",{},f.sys).pcm=="hw:CARD=CODEC,DEV=0","explicit station lost matching codec");
    f.tty("hub3","ttyUSB4",first.serial);
    check(!ic7100_usb(first.port,first.serial,f.sys),
          "duplicate remembered serial selected an ambiguous radio");
    fs::remove(f.sys/"class/tty/ttyUSB4");
    const auto target=[&]{return ic7100_usb(next.port,{},f.sys);};
    fs::remove(card/"pcmC2D0p/dev");
    check(!target(),"one-way codec accepted");
    std::ofstream(card/"pcmC2D0p/dev")<<"116:10\n";
    std::ofstream(card/"id")<<"CODEC,DEV=1\n";
    check(!target(),"ALSA arguments accepted as an ID");
    std::ofstream(card/"id")<<"CODEC_1\n";
    f.codec("hub1","4","CODEC_2");
    check(!target(),"ambiguous sibling codec accepted");
}
}
#endif

int main() {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    try {run();}catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"IC-7100 USB pairing and reconnect passed\n";
#endif
}
