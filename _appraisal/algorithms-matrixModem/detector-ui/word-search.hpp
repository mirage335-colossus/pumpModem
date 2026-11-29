#pragma once

#include "blind-data-search.hpp"
#include "replay.hpp"

#include <memory>
#include <string>

namespace matrix_detector_mockup {

struct BlindPowerRow {
    std::array<float, 1024> capped{}, raw{};
};

// Consecutive task indices enumerate start, ordinal, then residual shift.
// Capped inputs are finite and lie in [0, 8]. Raw powers stay on the host.
struct BlindWordBatch {
    std::span<const BlindPowerRow> power;
    std::span<const BlindToneMap> maps;
    std::size_t start_count;
    int lowest_shift, highest_shift;
    std::shared_ptr<const BlindToneBank> map_bank{};
};

struct BlindWordMaximum {
    float capped{};
    std::array<std::uint32_t, 32> ties{};
};

struct BlindWordGpuIo {
    std::uint64_t row_bytes{}, map_bytes{}, result_bytes{};
    double upload_seconds{}, readback_seconds{}, refine_seconds{};
};

void score_blind_words_cpu(const BlindWordBatch&, std::size_t first, std::span<BlindWordMaximum>);
// Replace a conservative device candidate mask with exact host maxima and ties.
void refine_blind_word_maximum(const BlindWordBatch&, std::size_t task, BlindWordMaximum&);

class BlindWordGpu {
protected:
    BlindWordGpu() = default;
public:
    virtual ~BlindWordGpu() = default;
    virtual bool score(const BlindWordBatch&, std::size_t first, std::span<BlindWordMaximum>, std::string& error) = 0;
    virtual std::string device_name() const = 0;
    virtual std::optional<double> last_device_command_seconds() const { return {}; }
    virtual BlindWordGpuIo last_io() const { return {}; }
    virtual std::string memory_placement() const { return {}; }
};

std::unique_ptr<BlindWordGpu> make_blind_word_gpu(std::string& error);

// Lives outside receiver jobs so GPU resources are released before platform
// driver finalizers run at process exit.
class BlindWordRuntime {
public:
    BlindWordRuntime() = default;
    ~BlindWordRuntime();
    BlindWordRuntime(const BlindWordRuntime&) = delete;
    BlindWordRuntime& operator=(const BlindWordRuntime&) = delete;
};

class BlindWordSearch {
public:
    BlindWordSearch(BlindCompute, ProcessingTelemetry*);
    ~BlindWordSearch();
    BlindWordSearch(const BlindWordSearch&) = delete;
    BlindWordSearch& operator=(const BlindWordSearch&) = delete;

    const std::string& failure() const;
    bool score(const BlindWordBatch&, std::span<BlindWordMaximum>);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace matrix_detector_mockup
