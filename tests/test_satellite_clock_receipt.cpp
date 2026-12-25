#include "../src/gui/satellite_clock_receipt.hpp"

#include <chrono>
#include <cmath>
#include <fstream>
#include <future>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using Receipt=datapump::gui::SatelliteClockReceipt;
namespace fs=std::filesystem;
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
template<class F> bool refused(F action) {
    try {action();}catch(const std::exception&) {return true;}
    return false;
}
struct Temp {
    fs::path dir=fs::temp_directory_path()/("datapump-clock-receipt-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp(){check(fs::create_directory(dir),"fixture directory unavailable");}
    ~Temp(){std::error_code ec;fs::remove_all(dir,ec);}
};
void put(const fs::path& path,const std::string& value) {
    std::ofstream out(path,std::ios::binary);
    out<<value;out.close();
    check(bool(out),"fixture write failed");
}
}

int main() {
    Temp temp;
    const auto root=temp.dir/"predictions";
    constexpr double utc=1700000000.125;
    int applied=0;
    auto apply=[&]{++applied;};
    check(!Receipt::last(root)&&!fs::exists(root),"a read created a receipt directory");
    for(int delta:{-4321,-999,0,999,4321,std::numeric_limits<int>::min(),std::numeric_limits<int>::max()})
        check(refused([&]{Receipt::apply(root,utc,delta,apply);}),"invalid delta accepted");
    for(double when:{-1.,253402300800.,std::numeric_limits<double>::quiet_NaN(),
                     std::numeric_limits<double>::infinity()})
        check(refused([&]{Receipt::apply(root,when,1000,apply);}),"invalid time accepted");
    check(!applied&&!fs::exists(root),"invalid input touched clock or disk");
    {
        Temp race;
        const auto file=race.dir/"2023-11-14-22_13_21_125-clock.txt";
        check(!Receipt::apply(race.dir,utc,1000,[&]{put(file,"existing");})&&fs::file_size(file)==8,
              "Receipt collision after a successful step must not request another clock change");
    }
    bool attempted=false;
    check(refused([&]{
        Receipt::apply(root,utc,1250,[&] {
            attempted=true;
            throw std::runtime_error("simulated clock permission failure");
        });
    })&&attempted&&!fs::exists(root),"permission failure left a clock receipt");
    fs::create_directory(root);
    put(root/"2023-11-14-22_13-TLE.tle","unrelated");
    check(!Receipt::last(root),"non-receipt file affected clock state");
    Receipt::apply(root,utc,-4320,[&] {
        check(!Receipt::last(root),"unapplied clock change became visible");
        auto second=std::async(std::launch::async,[&] {
            return refused([&]{Receipt::apply(root,utc+.1,1000,[]{});});
        });
        check(second.get(),"two concurrent instances entered the setter");
        apply();
    });
    constexpr double corrected=1699999995.805;
    check(applied==1&&Receipt::last(root)==corrected,"signed adjustment UTC lost");
    const auto first=root/"2023-11-14-22_13_15_805-clock.txt";
    std::ifstream in(first,std::ios::binary);
    const std::string body{std::istreambuf_iterator<char>{in},std::istreambuf_iterator<char>{}};
    in.close();
    check(body=="1699999995805 -4320\n","receipt must contain just two numbers");
    check(std::distance(fs::directory_iterator(root),fs::directory_iterator{})==2,
          "unexpected file or persistent lock");
    for(double when:{corrected-500.,corrected+10.,corrected+86399.999})
        check(refused([&]{Receipt::apply(root,when,4320,apply);}),"rolling daily limit lost");
    check(applied==1,"rate-limited calls reached the clock control");
    Receipt::apply(root,corrected+86400.,4320,apply);
    check(applied==2&&Receipt::last(root)==utc+86400.,"daily update blocked");
    const auto last=root/"2023-11-15-22_13_20_125-clock.txt";
    constexpr auto record="1700086400125 +4320\n";
    check(fs::is_regular_file(last),"positive adjustment filename incorrect");
    for(const auto& invalid:{std::string(""),std::string("1700086400125 +4321\n"),
                             std::string("1700086400124 +4320\n"),std::string(record)+"extra",
                             std::string(4096,'1')}) {
        put(last,invalid);
        check(refused([&]{Receipt::apply(root,utc+172800.,1234,apply);}),
              "invalid latest receipt bypassed the guard");
    }
    check(applied==2,"a malformed receipt allowed a clock change");
#ifndef _WIN32
    fs::remove(last);
    fs::create_symlink(first,last);
    check(refused([&]{Receipt::apply(root,utc+172800.,1234,apply);}),"followed linked receipt");
    fs::create_directory_symlink(root,temp.dir/"linked");
    check(refused([&]{Receipt::apply(temp.dir/"linked",utc+172800.,1234,apply);}),
          "followed linked directory");
    check(applied==2,"symlink paths reached the setter");
#endif
}
