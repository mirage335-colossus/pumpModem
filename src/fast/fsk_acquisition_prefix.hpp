#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::fast::detail {
class FskTimingBank;
class SsbWorkPool;

struct FskAcquisitionWindow {
    std::uint64_t first_input_tick=0;
    const FskTimingBank* bank=nullptr;
};
struct FskAcquisitionPrefixWorkspace {
    bool qualified=false;
    std::string reason;
    std::size_t retained_bytes=0,common_bytes=0,per_lane_bytes=0,active_lanes=0,peak_bytes=0;
    std::size_t query_count=0,unique_queries=0,unique_raw_windows=0;
    std::size_t frequency_count=0,endpoint_count=0,correlation_count=0;
};
struct FskAcquisitionPrefixResult {
    bool complete=false;
    std::string reason;
    // Original caller query order, then every bank tone in ascending order.
    // Errors enclose the SAME stored-Gram projector at exact trigonometric
    // coefficients; they do not establish a channel or noise model.
    std::vector<double> energies,absolute_energy_errors;
    // Original ascending-double mean_power(window)*window.size() arithmetic,
    // reused for identical (absolute start,count) windows across all CFOs.
    std::vector<double> raw_energies,raw_energy_errors;
    FskAcquisitionPrefixWorkspace work;
    std::size_t workspace_bytes=0;
    std::uint64_t frequency_sample_products=0,edge_sample_products=0,raw_sample_products=0;
};

// Metadata-only immutable preparation. Banks must remain alive and immutable
// through measurement. Input is borrowed only by measure(); no receiver state,
// worker pool, thread stack or borrowed bank/input allocation is owned here.
// Every supplied window and tone is retained; no hypothesis or gate is chosen.
class FskAcquisitionPrefix {
public:
    explicit FskAcquisitionPrefix(std::span<const FskAcquisitionWindow>,std::stop_token stop={});
    ~FskAcquisitionPrefix();
    FskAcquisitionPrefix(FskAcquisitionPrefix&&) noexcept;
    FskAcquisitionPrefix& operator=(FskAcquisitionPrefix&&) noexcept;
    FskAcquisitionPrefix(const FskAcquisitionPrefix&)=delete;
    FskAcquisitionPrefix& operator=(const FskAcquisitionPrefix&)=delete;

    // Conservative metadata-construction peak before any allocation. Invalid
    // dimensions/overflow throw Error. The caller admits its CFO block first.
    static std::size_t metadata_bound(std::size_t query_count,std::size_t tones,std::size_t bins);
    FskAcquisitionPrefixWorkspace workspace_bound(unsigned total_lanes) const;
    std::uint64_t first_input_tick() const noexcept;
    std::uint64_t past_last_input_tick() const noexcept;
    FskAcquisitionPrefixResult measure(std::span<const float> input,std::uint64_t input_first_tick,
        std::stop_token stop={},SsbWorkPool* workers=nullptr) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace datapump::fast::detail
