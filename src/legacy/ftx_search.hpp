#pragma once

#include <ft8/decode.h>
#include <cstdint>
#include <memory>
#include <string>

namespace datapump::legacy::detail {
// One DSP owner shares the same small search workspace across both protocols.
// Switching the scorer never touches the rolling PCM or the decode history.
class FtxSearch {
public:
    explicit FtxSearch(bool gpu=false);
    ~FtxSearch();
    void gpu_enabled(bool);
    int find(const ftx_waterfall_t&,int limit,ftx_candidate_t* heap,int threshold,int first,int last);
    std::string status="CPU";
    std::uint64_t gpu_windows=0;
private:
    struct Device;
    std::unique_ptr<Device> device_;
    bool enabled_=false,failed_=false;
};
}
