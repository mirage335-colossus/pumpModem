#include "../src/gui/virtual_pass.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
using namespace datapump::gui;

void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
int main() try {
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    constexpr double now=1800000000.;
    const auto future=orbit.at(now+600.,{});
    check(future.has_value(),"missing deterministic fixture position");
    const Site site{future->latitude_deg,future->longitude_deg,0};
    const std::vector<PassTarget> targets{{44909,orbit,site,{},5,true}};
    const auto first=next_enabled_pass_start(targets,now,7200);
    check(first&&*first>now,"enabled target produced no future pass rise");
    const std::vector<PassTarget> subset{{44909,orbit,site,{},5,false},
                                         {44909,orbit,site,{},5,true}};
    const auto selected=next_enabled_pass_start(subset,now,7200);
    check(selected&&std::abs(*selected-*first)<1e-3,
          "disabled target changed the next enabled subset's pass");
    const auto later_position=orbit.at(now+1800.,{});
    check(later_position.has_value(),"missing second fixture position");
    PassTarget later{44909,orbit,{later_position->latitude_deg,later_position->longitude_deg,0},{},5,true};
    const auto second=next_enabled_pass_start(std::span(&later,1),now,7200);
    check(second&&*second>*first+100,"second rise is not distinct");
    std::vector<PassTarget> candidates{later,targets.front()};
    check(next_enabled_pass_start(candidates,now,7200)==first,"search stopped at first listed satellite");
    candidates.back().enabled=false;
    check(next_enabled_pass_start(candidates,now,7200)==second,"disabled earlier rise was selected");
    std::vector<PassTarget> below_horizon{later};
    below_horizon.front().minimum_elevation_deg=-5;
    const auto low=next_enabled_pass_start(below_horizon,now,7200);
    check(low&&*low<*second,"Legacy negative elevation cutoff was ignored");
    const auto repeated=next_enabled_pass_start(targets,*first);
    check(repeated&&*repeated>*first+1.,"immediate repeat selected the same crossing");
    const auto active_start=next_enabled_pass_start(targets,*first+1,7*86400.);
    check(active_start&&*active_start>*first+1,
          "automatic selection during an active pass did not advance to another rise");
    const auto geo_elements=builtin_elements().at(43700);
    const Orbit geo(geo_elements.line1,geo_elements.line2);
    const std::vector<PassTarget> continuous{{43700,geo,{0,26,0},{},5,true}};
    check(!next_enabled_pass_start(continuous,now,86400),"continuous GEO acquired a fictitious rise");
    const std::vector<PassTarget> no_enabled_modes;
    check(!next_enabled_pass_start(no_enabled_modes,now,7200),
          "Matrix tab with no enabled satellite selected a pass");
    auto disabled=targets;
    disabled.front().enabled=false;
    check(!next_enabled_pass_start(disabled,now,7200),"disabled satellite was selected");
    check(!next_enabled_pass_start(targets,now,-1),"invalid horizon was accepted");
    std::cout<<"virtual pass selection checks passed\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
