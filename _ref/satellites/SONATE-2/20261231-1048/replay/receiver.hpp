#pragma once
#include "../combine/isolated.hpp"
#include <cstdlib>
#include <string_view>

// The two capture adapters share three offline experiments. No live radio.
struct ReplayReceiver {
    std::unique_ptr<sn::PageReceiver> continuous;
    std::unique_ptr<Isolated> isolated;
    ReplayReceiver() {
        const char* name=std::getenv("SONATE_REPLAY");
        const std::string_view mode=name?name:"blank";
        if(mode=="isolated")isolated=std::make_unique<Isolated>();
        else if(mode=="blank"||mode=="prior")
            continuous=std::make_unique<sn::PageReceiver>(Keys{},"0",
                mode=="prior"?local_strong().accepted():sn::Observations{});
        else throw std::runtime_error("Unknown SONATE replay mode");
    }
    std::optional<sn::Reception> consume(double utc,std::span<const float> audio,
                                          bool gap,sn::Input input) {
        auto r=continuous?continuous->consume(utc,audio,gap,input):isolated->consume(utc,audio,gap,input);
        if(r)report_message(*r);
        return r;
    }
    std::optional<sn::Reception> finish_pass() {
        auto r=continuous?continuous->finish_pass():isolated->finish_pass();
        if(r)report_message(*r);
        return r;
    }
};
