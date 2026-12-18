#pragma once
#include <bitset>
#include <string>

namespace datapump::legacy {
// One per tracked tone. The LowFER front end supplies its carrier gate,
// including gaps, at each 128 ms hop. Recreate on loss of continuity.
class OperaDecoder {
public:
    // Nonempty only when a complete Opera-32 callsign passes both checks.
    std::string observe(double seconds,bool keyed);
private:
    std::bitset<239> symbols_;
    unsigned count_=0,run_=0;
    double edge_=0,previous_=0;
    bool started_=false,keyed_=false;
};
}
