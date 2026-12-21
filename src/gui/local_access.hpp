#pragma once

#include <algorithm>
#include <cstdint>
#include <stop_token>
#include <string>
#include <string_view>

namespace datapump::gui::local_access {
// Start before the irreversible native offline boundary. The private child
// accepts only fixed clock operations and access to a verified IC-7100 A port
// over anonymous pipes. Failure leaves manual
// operation available, with a diagnostic from the request functions.
void start();
void shutdown() noexcept;
std::string radio_permission(std::string_view device,std::stop_token={});
void clock(bool check,std::int64_t utc_us,std::int64_t monotonic_us,std::stop_token={});

namespace detail {
inline bool ic7100_identity(std::string_view vendor,std::string_view product,std::string_view serial) {
    if(vendor!="10c4"||product!="ea60"||
       !((serial.starts_with("IC-7100 ")&&serial.ends_with(" A"))||
         (serial.starts_with("IC-7100_")&&serial.ends_with("_A"))))return false;
    serial.remove_prefix(8);serial.remove_suffix(2);
    return !serial.empty()&&serial.size()<=32&&std::all_of(serial.begin(),serial.end(),[](char c){return c>='0'&&c<='9';});
}
int usb_index(std::string_view device);
#if defined(DATAPUMP_LOCAL_ACCESS_TESTS)
// Compiled only into the isolated test executable. No privileged program runs.
enum class TestOperation { clock_check=1,clock_set=2,radio=3 };
using TestExecutor=std::string(*)(TestOperation,std::int64_t,std::int64_t,int);
void start_fixture(TestExecutor,bool inherited_no_new_privs=false);
#endif
}
}
