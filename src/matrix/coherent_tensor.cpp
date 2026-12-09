#include "coherent_tensor.hpp"

#include "datapump/execution.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <exception>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

#if defined(DATAPUMP_MATRIX_CUDA)
#include <cuda_fp16.h>
#include <cuda_runtime_api.h>
#include <cublas_v2.h>
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
#include "coherent_cuda_epilogue.hpp"
#endif
#endif

namespace datapump::matrix::detail {
namespace {

constexpr std::size_t minimum_tensor_batch = 8;
constexpr std::size_t maximum_tensor_trials = 128;

#if defined(DATAPUMP_MATRIX_CUDA)
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
// The pair-sum C matrix is half the width of the original all-window matrix,
// so let the existing 8 MiB C budget admit the larger natural trial batch.
constexpr std::size_t trial_batch_limit = 128;
#else
constexpr std::size_t trial_batch_limit = 32;
#endif
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
using WindowGroup = TensorWindow;
#else
struct WindowGroup {
    unsigned rung{};
    unsigned begin{};
    unsigned exposure{};
    unsigned window{};
    float inverse_exposure{};
};
#endif

#if !defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
CoherentMaximum reduce_grouped_words(const float* real, const float* imag,
                                     std::span<const WindowGroup> shape,
                                     std::size_t column_stride, unsigned count) {
    const auto rung_count = std::bit_width(count - 1U);
    std::array<std::array<double, words>, 7> powers{};
    std::array<unsigned, 7> groups{};
    for (std::size_t column = 0; column < shape.size(); ++column) {
        const auto& group = shape[column];
        ++groups[group.rung];
        const auto weight = 1. / group.exposure;
        for (unsigned word = 0; word < words; ++word) {
            const auto index = column * column_stride + word;
            const auto re = real[index], im = imag[index];
            powers[group.rung][word] += (double(re) * re + double(im) * im) * weight;
        }
    }

    CoherentMaximum best;
    double best_score = -std::numeric_limits<double>::infinity();
    for (unsigned rung = 0, window = 2; rung < rung_count; ++rung, window *= 2) {
        const auto& power = powers[rung];
        const auto maximum = std::max_element(power.begin(), power.end());
        const auto word = unsigned(maximum - power.begin());
        double mean = 0;
        for (const auto value : power) mean += value;
        mean /= words;
        double variance = 0;
        for (const auto value : power) {
            const auto difference = value - mean;
            variance += difference * difference;
        }
        const auto deviation = std::sqrt(variance / words);
        if (!(deviation > 0)) continue;
        const auto standardized = (*maximum - mean) / deviation;
        const auto support = (*maximum - groups[rung]) / std::sqrt(double(groups[rung]));
        const auto score = std::min(standardized, 2.25 * support);
        if (score > best_score) {
            best_score = score;
            best = {float(score), word, std::min(window, count)};
        }
    }
    return best;
}
#endif

void cuda_check(cudaError_t status, const char* operation) {
    if (status != cudaSuccess)
        throw std::runtime_error(std::string(operation) + ": " + cudaGetErrorString(status));
}

void cublas_check(cublasStatus_t status, const char* operation) {
    if (status != CUBLAS_STATUS_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (cuBLAS status " +
                                 std::to_string(static_cast<int>(status)) + ")");
}

class ScopedCudaDevice {
public:
    explicit ScopedCudaDevice(int device) {
        if (device < 0) return;
        int current = -1;
        cuda_check(cudaGetDevice(&current), "get current Matrix Tensor device");
        if (current == device) return;
        cuda_check(cudaSetDevice(device), "select Matrix Tensor device");
        previous_ = current;
    }

    ~ScopedCudaDevice() { if (previous_ >= 0) (void)cudaSetDevice(previous_); }
    ScopedCudaDevice(const ScopedCudaDevice&) = delete;
    ScopedCudaDevice& operator=(const ScopedCudaDevice&) = delete;

private:
    int previous_ = -1;
};

template<class T> class DeviceBuffer {
public:
    DeviceBuffer() = default;
    ~DeviceBuffer() { if (data_) (void)cudaFree(data_); }
    DeviceBuffer(const DeviceBuffer&) = delete;
    DeviceBuffer& operator=(const DeviceBuffer&) = delete;
    void resize(std::size_t count) {
        if (count == capacity_) return;
        if (data_) cuda_check(cudaFree(data_), "cudaFree resized Matrix Tensor buffer");
        data_ = nullptr;
        capacity_ = 0;
        if (count) {
            cuda_check(cudaMalloc(reinterpret_cast<void**>(&data_), count * sizeof(T)), "cudaMalloc");
            capacity_ = count;
        }
    }
    T* get() const { return data_; }
private:
    T* data_{};
    std::size_t capacity_{};
};

class BlasHandle {
public:
    ~BlasHandle() { if (value_) (void)cublasDestroy(value_); }
    void initialize() {
        if (value_) return;
        cublas_check(cublasCreate(&value_), "cublasCreate");
        cublas_check(cublasSetMathMode(value_, CUBLAS_TENSOR_OP_MATH), "enable Tensor Core math");
    }
    cublasHandle_t get() const { return value_; }
private:
    cublasHandle_t value_{};
};

void gemm(cublasHandle_t handle, int m, int n, int k,
          const __half* a, const __half* b, float* c, float alpha, float beta) {
    cublas_check(cublasGemmEx(handle, CUBLAS_OP_N, CUBLAS_OP_N, m, n, k,
        &alpha, a, CUDA_R_16F, m, b, CUDA_R_16F, k, &beta, c, CUDA_R_32F, m,
        CUBLAS_COMPUTE_32F, CUBLAS_GEMM_DEFAULT_TENSOR_OP), "FP16 Tensor Core GEMM");
}
#endif

} // namespace

struct TensorCoherentDevice::Impl {
#if defined(DATAPUMP_MATRIX_CUDA)
    int device_id = -1;
    cudaDeviceProp properties{};
    bool initialized = false;
    BlasHandle blas;
    DeviceBuffer<__half> d_a;
    DeviceBuffer<__half> d_b;
    DeviceBuffer<float> d_c;
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
    DeviceBuffer<TensorWindow> d_windows;
    DeviceBuffer<CoherentMaximum> d_maxima;
    DeviceBuffer<float> d_real, d_imag, d_gain, d_arrival_phase, d_residual_phase;
    DeviceBuffer<std::uint16_t> d_positions;
#endif

    void initialize() {
        if (initialized) return;
        cuda_check(cudaGetDevice(&device_id), "cudaGetDevice");
        cuda_check(cudaGetDeviceProperties(&properties, device_id), "cudaGetDeviceProperties");
        if (properties.major < 7)
            throw std::runtime_error("Matrix Tensor coherent backend requires FP16 Tensor Core hardware.");
        blas.initialize();
        initialized = true;
    }

    void require_current_device() const {
        int current = -1;
        cuda_check(cudaGetDevice(&current), "cudaGetDevice");
        if (current != device_id)
            throw std::runtime_error("Matrix Tensor workspace was reused with a different CUDA device.");
    }
#endif
};

TensorCoherentDevice::TensorCoherentDevice() = default;
TensorCoherentDevice::TensorCoherentDevice(int device_index) : device_index_(device_index) {}
TensorCoherentDevice::~TensorCoherentDevice() = default;
TensorCoherentDevice::TensorCoherentDevice(TensorCoherentDevice&&) noexcept = default;
TensorCoherentDevice& TensorCoherentDevice::operator=(TensorCoherentDevice&&) noexcept = default;

void TensorCoherentDevice::Deleter::operator()(Impl* workspace) const noexcept {
#if defined(DATAPUMP_MATRIX_CUDA)
    if (!workspace) return;
    const auto device = workspace->device_id;
    int previous = -1;
    const bool known = cudaGetDevice(&previous) == cudaSuccess;
    const bool restore = device >= 0 && device != previous && cudaSetDevice(device) == cudaSuccess && known;
#endif
    delete workspace;
#if defined(DATAPUMP_MATRIX_CUDA)
    if (restore) (void)cudaSetDevice(previous);
#endif
}

bool score_coherent_tensor(TensorCoherentDevice& workspace, const CoherentGather& gathered,
                           std::span<const Tone> tones,
                           std::size_t tone_samples, std::span<const PhaseTrial> trials,
                           std::span<CoherentMaximum> output, std::string& device,
                           std::string& error, std::stop_token stop) {
    device.clear();
    error.clear();
    const auto count = tones.size();
    if (count < 2 || count > coherent_gather_tone_limit || count > 128 ||
        tone_samples == 0 || tone_samples % cell_samples != 0 ||
        trials.empty() || output.size() != trials.size() || trials.size() < minimum_tensor_batch ||
        trials.size() > maximum_tensor_trials ||
        gathered.real.size() != count * words || gathered.imag.size() != count * words ||
        gathered.gains.size() != count * words) {
        error = "Matrix Tensor coherent trial batch is outside its bounded geometry.";
        return false;
    }
    for (const auto& tone : tones) {
        if (std::any_of(tone.position.begin(), tone.position.end(),
                        [](std::uint16_t position) { return position >= grid_positions; })) {
            error = "Matrix Tensor coherent tone position is outside the configured grid.";
            return false;
        }
    }
    for (const auto& trial : trials) {
        if (!std::isfinite(trial.residual_hz) || !std::isfinite(trial.arrival_samples) ||
            trial.tones_per_hop != 0) {
            error = "Matrix Tensor coherent backend requires finite, nonhopping fine trials.";
            return false;
        }
    }
    for (std::size_t i = 0; i < trials.size(); ++i) {
        const auto count_for_arrival = std::count_if(trials.begin(), trials.end(), [&](const auto& trial) {
            return trial.arrival_samples == trials[i].arrival_samples;
        });
        if (std::size_t(count_for_arrival) < minimum_tensor_batch) {
            error = "Matrix Tensor coherent arrival group is below the eight-trial dispatch minimum.";
            return false;
        }
    }
    if (stop.stop_requested()) {
        error = "Matrix Tensor coherent batch cancelled.";
        return false;
    }

#if !defined(DATAPUMP_MATRIX_CUDA)
    (void)workspace;
    error = "Matrix Tensor coherent CUDA backend was not built.";
    return false;
#else
    try {
        const ScopedCudaDevice selected(workspace.device_index_);
        if (!workspace.impl_) workspace.impl_.reset(new TensorCoherentDevice::Impl);
        auto& gpu = *workspace.impl_;
        gpu.initialize();
        gpu.require_current_device();

        std::vector<WindowGroup> shape;
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
        // GEMM forms only disjoint adjacent tone-pair sums. The CUDA epilogue
        // streams these leaves through a binary-carry tree to recover every
        // dyadic rung, including the short trailing exposure.
        for (unsigned begin = 0; begin < count; begin += 2) {
            const auto exposure = unsigned(std::min<std::size_t>(2, count - begin));
            shape.push_back({0, begin, exposure, 2, 1.f / exposure});
        }
#else
        const auto rung_count = unsigned(std::bit_width(unsigned(count - 1)));
        for (unsigned rung = 0, window = 2; rung < rung_count; ++rung, window *= 2) {
            for (unsigned begin = 0; begin < count; begin += window) {
                const auto exposure = unsigned(std::min<std::size_t>(window, count - begin));
                shape.push_back({rung, begin, exposure, window, 1.f / exposure});
            }
        }
#endif
        if (shape.empty()) {
            error = "Matrix Tensor coherent geometry has no scored windows.";
            return false;
        }
        const auto columns_per_trial = shape.size();
        const auto output_budget = std::size_t(8) * 1024 * 1024;
        const auto output_batch_limit = std::max<std::size_t>(1,
            output_budget / (words * columns_per_trial * 2 * sizeof(float)));
        const auto batch_limit = std::min(trial_batch_limit, output_batch_limit);
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
        gpu.d_windows.resize(shape.size());
        cuda_check(cudaMemcpy(gpu.d_windows.get(), shape.data(), shape.size() * sizeof(WindowGroup),
                             cudaMemcpyHostToDevice), "upload coherent window descriptors");
        const auto upload_gather = [&](auto& target, auto source, const char* label) {
            target.resize(source.size());
            cuda_check(cudaMemcpy(target.get(), source.data(), source.size_bytes(),
                                  cudaMemcpyHostToDevice), label);
        };
        upload_gather(gpu.d_real, std::span(gathered.real), "upload coherent real gather");
        upload_gather(gpu.d_imag, std::span(gathered.imag), "upload coherent imaginary gather");
        upload_gather(gpu.d_gain, std::span(gathered.gains), "upload coherent clip gains");
        std::vector<std::uint16_t> positions(count * words);
        for (std::size_t tone = 0; tone < count; ++tone)
            std::copy(tones[tone].position.begin(), tones[tone].position.end(),
                      positions.begin() + tone * words);
        upload_gather(gpu.d_positions, std::span(positions), "upload coherent positions");
        gpu.d_arrival_phase.resize(2 * grid_positions);
        gpu.d_residual_phase.resize(2 * count * batch_limit);
#endif

        // A is [word, tone] and B is [tone, residual trial]. Arrival phase and
        // bounded gather gain are absorbed once into A for each arrival group;
        // the common coarse carrier rotation is immaterial to word power.
        std::vector<std::size_t> pending(trials.size());
        std::vector<bool> done(trials.size());
#if !defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
        std::vector<__half> host_a(2 * words * 2 * count);
        std::vector<__half> host_b(2 * count * batch_limit * columns_per_trial);
        std::vector<float> host_c(2 * words * batch_limit * columns_per_trial);
#else
        std::vector<CoherentMaximum> host_maxima(batch_limit);
#endif
        gpu.d_a.resize(2 * words * 2 * count);
        gpu.d_b.resize(2 * count * batch_limit * columns_per_trial);
        gpu.d_c.resize(2 * words * batch_limit * columns_per_trial);
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
        gpu.d_maxima.resize(batch_limit);
#endif
        for (std::size_t seed = 0; seed < trials.size(); ++seed) {
            if (done[seed]) continue;
            const auto arrival = trials[seed].arrival_samples;
            std::size_t group_size = 0;
            for (std::size_t i = seed; i < trials.size(); ++i)
                if (!done[i] && trials[i].arrival_samples == arrival) pending[group_size++] = i;
            std::array<Sample, grid_positions> arrival_phase{};
            for (unsigned position = 0; position < grid_positions; ++position) {
                const auto angle = 2. * std::numbers::pi * position * spacing_hz *
                                   arrival / sample_rate;
                arrival_phase[position] = Sample{float(std::cos(angle)), float(std::sin(angle))};
            }
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
            cuda_check(cudaMemcpy(gpu.d_arrival_phase.get(), arrival_phase.data(), sizeof(arrival_phase),
                                  cudaMemcpyHostToDevice), "upload coherent arrival phases");
            cuda_check(pack_tensor_a(gpu.d_real.get(), gpu.d_imag.get(), gpu.d_gain.get(),
                                     gpu.d_positions.get(), gpu.d_arrival_phase.get(), unsigned(count),
                                     gpu.d_a.get()), "pack stacked coherent A");
#else
            for (std::size_t tone = 0; tone < count; ++tone) {
                for (std::size_t word = 0; word < words; ++word) {
                    const auto source = tone * words + word;
                    const auto position = tones[tone].position[word];
                    const auto phase_real = arrival_phase[position].real();
                    const auto phase_imag = arrival_phase[position].imag();
                    const auto gain = gathered.gains[source];
                    const auto real = (gathered.real[source] * phase_real - gathered.imag[source] * phase_imag) * gain;
                    const auto imag = (gathered.real[source] * phase_imag + gathered.imag[source] * phase_real) * gain;
                    const auto matrix_rows = 2 * words;
                    host_a[word + matrix_rows * tone] = __float2half_rn(real);
                    host_a[words + word + matrix_rows * tone] = __float2half_rn(imag);
                    host_a[word + matrix_rows * (count + tone)] = __float2half_rn(-imag);
                    host_a[words + word + matrix_rows * (count + tone)] = __float2half_rn(real);
                }
            }
            cuda_check(cudaMemcpy(gpu.d_a.get(), host_a.data(), host_a.size() * sizeof(__half), cudaMemcpyHostToDevice), "upload stacked coherent A");
#endif
            std::vector<Sample> residual_phase(group_size * count);
            for (std::size_t j = 0; j < group_size; ++j) {
                const auto& trial = trials[pending[j]];
                const auto angle = -2. * std::numbers::pi * trial.residual_hz * tone_samples / sample_rate;
                const std::complex<double> step{std::cos(angle), std::sin(angle)};
                std::complex<double> phase{1., 0.};
                for (std::size_t tone = 0; tone < count; ++tone) {
                    residual_phase[j * count + tone] = static_cast<Sample>(phase);
                    phase *= step;
                }
            }
            for (std::size_t first = 0; first < group_size; first += batch_limit) {
                if (stop.stop_requested()) {
                    error = "Matrix Tensor coherent batch cancelled.";
                    return false;
                }
                const auto batch = std::min(batch_limit, group_size - first);
                const auto columns = batch * columns_per_trial;
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
                cuda_check(cudaMemcpy(gpu.d_residual_phase.get(), residual_phase.data() + first * count,
                                      batch * count * sizeof(Sample), cudaMemcpyHostToDevice),
                           "upload coherent residual phases");
                cuda_check(pack_tensor_b(gpu.d_residual_phase.get(), gpu.d_windows.get(),
                                         unsigned(columns_per_trial), unsigned(batch), unsigned(count),
                                         gpu.d_b.get()), "pack stacked coherent B");
#else
                std::fill_n(host_b.begin(), 2 * count * columns, __float2half_rn(0.f));
                for (std::size_t j = 0; j < batch; ++j) {
                    for (std::size_t group_index = 0; group_index < columns_per_trial; ++group_index) {
                        const auto& group = shape[group_index];
                        const auto column = j * columns_per_trial + group_index;
                        for (unsigned tone = group.begin; tone < group.begin + group.exposure; ++tone) {
                            const auto phase = residual_phase[(first + j) * count + tone];
                            host_b[tone + 2 * count * column] = __float2half_rn(phase.real());
                            host_b[count + tone + 2 * count * column] = __float2half_rn(phase.imag());
                        }
                    }
                }
                const auto b_bytes = 2 * count * columns * sizeof(__half);
                cuda_check(cudaMemcpy(gpu.d_b.get(), host_b.data(), b_bytes, cudaMemcpyHostToDevice), "upload stacked coherent B");
#endif
                // A=[Ar,-Ai; Ai,Ar], B=[Br;Bi], so one real GEMM yields
                // the two complex components in the top and bottom rows.
                gemm(gpu.blas.get(), 2 * words, int(columns), 2 * int(count),
                     gpu.d_a.get(), gpu.d_b.get(), gpu.d_c.get(), 1.f, 0.f);
#if defined(DATAPUMP_MATRIX_CUDA_EPILOGUE)
                cuda_check(score_tensor_windows(gpu.d_c.get(), gpu.d_windows.get(), columns_per_trial,
                             unsigned(batch), unsigned(count), gpu.d_maxima.get()),
                           "score coherent window epilogue");
                cuda_check(cudaMemcpy(host_maxima.data(), gpu.d_maxima.get(),
                                      batch * sizeof(CoherentMaximum), cudaMemcpyDeviceToHost),
                           "download coherent maxima");
                for (std::size_t j = 0; j < batch; ++j) {
                    const auto index = pending[first + j];
                    output[index] = host_maxima[j];
                    done[index] = true;
                }
#else
                cuda_check(cudaMemcpy(host_c.data(), gpu.d_c.get(), 2 * words * columns * sizeof(float), cudaMemcpyDeviceToHost), "download stacked coherent C");
                for (std::size_t j = 0; j < batch; ++j) {
                    const auto index = pending[first + j];
                    output[index] = reduce_grouped_words(
                        host_c.data() + 2 * words * j * columns_per_trial,
                        host_c.data() + 2 * words * j * columns_per_trial + words,
                        shape, 2 * words, unsigned(count));
                    done[index] = true;
                }
#endif
            }
        }
        device = gpu.properties.name;
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
#endif
}

struct TensorCoherentPool::Impl {
#if defined(DATAPUMP_MATRIX_CUDA)
    static constexpr unsigned device_limit = 4;
    static constexpr unsigned route_count = 1u << device_limit;
    static constexpr std::size_t maximum_arrivals = maximum_tensor_trials / minimum_tensor_batch;

    struct Adapter {
        TensorCoherentDevice workspace;
        std::array<std::uint8_t, 16> uuid{};
        std::array<int, 3> pci{};
        bool available = false;
        bool reported = false;
    };
    struct Shape {
        std::size_t tones{}, tone_samples{};
        std::array<std::uint8_t, maximum_arrivals> group_sizes{};
        bool operator==(const Shape&) const = default;
    };
    struct Estimate {
        Shape shape;
        std::array<double, route_count> seconds{};
        std::array<std::size_t, route_count> measured_at{};
        std::size_t touched{}, visits{};
    };

    void discover() {
        if (enumerated) return;
        enumerated = true;
        int count = 0, preferred = -1;
        cuda_check(cudaGetDeviceCount(&count), "enumerate Matrix Tensor devices");
        if (!count) return;
        cuda_check(cudaGetDevice(&preferred), "get preferred Matrix Tensor device");
        const auto add = [&](int index) {
            cudaDeviceProp props{};
            if (cudaGetDeviceProperties(&props, index) != cudaSuccess || props.major < 7) return;
            std::array<std::uint8_t, 16> uuid{};
            std::copy_n(props.uuid.bytes, uuid.size(), uuid.begin());
            if (std::ranges::all_of(uuid, [](auto byte) { return byte == 0; })) return;
            const std::array pci{props.pciDomainID, props.pciBusID, props.pciDeviceID};
            // CUDA instances on one physical GPU can expose different UUIDs.
            // An available PCI address also prevents double-counting them.
            constexpr std::array<int, 3> unknown_pci{};
            if (std::ranges::any_of(std::span(adapters).first(size), [&](const auto& adapter) {
                    return adapter.uuid == uuid || (pci != unknown_pci && adapter.pci == pci);
                })) return;
            adapters[size++] = {TensorCoherentDevice(index), uuid, pci, true};
        };
        if (preferred >= 0 && preferred < count) add(preferred);
        for (int index = 0; index < count && size < device_limit; ++index)
            if (index != preferred) add(index);
    }

    Estimate& estimate(const Shape& shape) {
        auto found = std::ranges::find(estimates, shape, &Estimate::shape);
        if (found == estimates.end()) {
            found = std::ranges::min_element(estimates, {}, &Estimate::touched);
            *found = Estimate{.shape = shape};
        }
        found->touched = ++clock;
        return *found;
    }

    unsigned selection(const Estimate& profile, std::span<unsigned> devices, unsigned max_active,
                       bool under_pressure) const {
        std::array<unsigned, device_limit * 2 - 1> routes{};
        for (std::size_t i = 0; i < devices.size(); ++i) routes[i] = 1u << devices[i];
        std::size_t route_size = devices.size();
        if (max_active > 1) {
            // Only consider prefixes of the measured solo ranking. This keeps
            // exploration bounded as the number of devices grows.
            std::ranges::stable_sort(devices, [&](unsigned a, unsigned b) {
                return profile.seconds[1u << a] < profile.seconds[1u << b];
            });
            auto mask = 1u << devices.front();
            for (unsigned i = 1; i < max_active; ++i) {
                mask |= 1u << devices[i];
                routes[route_size++] = mask;
            }
        }
        const auto refresh = under_pressure ? 64u : 32u;
        unsigned best = routes.front();
        for (const auto route : std::span(routes).first(route_size)) {
            if (!profile.seconds[route] || profile.visits - profile.measured_at[route] >= refresh) return route;
            if (profile.seconds[route] < profile.seconds[best]) best = route;
        }
        return best;
    }

    bool enumerated = false;
    std::string discovery_error;
    unsigned size = 0;
    std::size_t clock = 0;
    std::array<Adapter, device_limit> adapters;
    std::array<Estimate, 16> estimates{};
#endif
};

TensorCoherentPool::TensorCoherentPool() = default;
TensorCoherentPool::~TensorCoherentPool() = default;

unsigned TensorCoherentPool::coordinator_limit(unsigned budget) {
#if defined(DATAPUMP_MATRIX_CUDA)
    if (!budget) return 0;
    try {
        if (!impl_) impl_ = std::make_unique<Impl>();
        impl_->discover();
        return std::min(budget, unsigned(std::ranges::count(impl_->adapters, true, &Impl::Adapter::available)));
    } catch (const std::exception& exception) {
        if (impl_) impl_->discovery_error = exception.what();
        return 0;
    }
#else
    (void)budget;
    return 0;
#endif
}

bool TensorCoherentPool::score(const CoherentGather& gathered, std::span<const Tone> tones,
                               std::size_t tone_samples, std::span<const PhaseTrial> trials,
                               std::span<CoherentMaximum> output, std::string& device,
                               std::string& error, std::stop_token stop, unsigned coordinators,
                               std::vector<TensorCoherentAssignment>& assignments, bool under_pressure) {
    assignments.clear();
    device.clear();
    error.clear();
#if defined(DATAPUMP_MATRIX_CUDA)
    if (trials.size() < minimum_tensor_batch || trials.size() > maximum_tensor_trials ||
        trials.size() != output.size()) {
        error = "Matrix Tensor coherent trial batch is outside its bounded geometry.";
        return false;
    }
    try {
        const auto started = execution::Clock::now();
        if (!impl_) impl_ = std::make_unique<Impl>();
        auto& state = *impl_;
        if (coordinators) state.discover();
        std::array<unsigned, Impl::device_limit> eligible{};
        std::size_t device_count = 0;
        for (unsigned i = 0; i < state.size; ++i)
            if (state.adapters[i].available) eligible[device_count++] = i;
        if (!device_count || !coordinators) {
            error = state.discovery_error.empty() ? "Matrix Tensor coherent CUDA has no admitted device coordinator." :
                                                    state.discovery_error;
            return false;
        }

        struct Arrival {
            double samples;
            std::vector<std::size_t> indices;
        };
        std::vector<Arrival> arrivals;
        for (std::size_t i = 0; i < trials.size(); ++i) {
            auto group = std::ranges::find(arrivals, trials[i].arrival_samples, &Arrival::samples);
            if (group == arrivals.end()) arrivals.push_back({trials[i].arrival_samples, {i}});
            else group->indices.push_back(i);
        }
        if (std::ranges::any_of(arrivals, [](const auto& group) { return group.indices.size() < minimum_tensor_batch; })) {
            error = "Matrix Tensor coherent arrival group is below the eight-trial dispatch minimum.";
            return false;
        }
        std::ranges::stable_sort(arrivals, std::greater{}, [](const auto& group) { return group.indices.size(); });
        Impl::Shape shape{.tones = tones.size(), .tone_samples = tone_samples};
        for (std::size_t i = 0; i < arrivals.size(); ++i)
            shape.group_sizes[i] = static_cast<std::uint8_t>(arrivals[i].indices.size());
        auto& profile = state.estimate(shape);
        const auto maximum = unsigned(std::min({std::size_t(coordinators), device_count, arrivals.size()}));
        const auto devices = std::span(eligible).first(device_count);
        const auto route = state.selection(profile, devices, maximum, under_pressure);

        struct Shard {
            unsigned device = 0;
            std::vector<std::size_t> indices;
            std::vector<PhaseTrial> trials;
            std::vector<CoherentMaximum> maxima;
            std::string name, error;
            double seconds = 0.;
            bool complete = false;
        };
        std::array<Shard, Impl::device_limit> shards;
        auto active = std::span(shards).first(std::popcount(route));
        std::size_t lane = 0;
        for (const auto index : devices)
            if (route & (1u << index)) active[lane++].device = index;
        const auto predicted_seconds = [&](const Shard& shard, std::size_t extra) {
            const auto measured = profile.seconds[1u << shard.device];
            return (measured > 0. ? measured : 1.) * double(shard.indices.size() + extra);
        };
        if (active.size() > 1) {
            for (std::size_t i = 0; i < arrivals.size(); ++i) {
                const auto& group = arrivals[i].indices;
                auto& shard = i < active.size() ? active[i] : *std::ranges::min_element(active, {},
                    [&](const auto& candidate) { return predicted_seconds(candidate, group.size()); });
                shard.indices.insert(shard.indices.end(), group.begin(), group.end());
                for (const auto index : group) shard.trials.push_back(trials[index]);
            }
        }

        const auto execute = [&](Shard& shard) {
            const auto begin = execution::Clock::now();
            shard.error.clear();
            shard.name.clear();
            const auto slice = active.size() == 1 ? trials : std::span<const PhaseTrial>(shard.trials);
            try {
                shard.maxima.resize(slice.size());
                shard.complete = score_coherent_tensor(state.adapters[shard.device].workspace, gathered, tones,
                    tone_samples, slice, shard.maxima, shard.name, shard.error, stop);
            } catch (...) {
                shard.complete = false;
            }
            shard.seconds = std::chrono::duration<double>(execution::Clock::now() - begin).count();
        };
        std::array<execution::Task, Impl::device_limit - 1> helpers;
        for (std::size_t i = 1; i < active.size(); ++i)
            helpers[i - 1] = execution::Task([&, i] { execute(active[i]); });
        execute(active.front());
        for (std::size_t i = 1; i < active.size(); ++i) helpers[i - 1].join();
        if (stop.stop_requested()) {
            error = "Matrix Tensor coherent batch cancelled.";
            return false;
        }

        const bool comparable = std::ranges::all_of(active, &Shard::complete);
        for (const auto& shard : active)
            if (!shard.complete) state.adapters[shard.device].available = false;
        for (auto& shard : active) {
            if (shard.complete) continue;
            for (const auto candidate : devices) {
                if (!state.adapters[candidate].available || stop.stop_requested()) continue;
                shard.device = candidate;
                execute(shard);
                if (shard.complete) break;
                if (!stop.stop_requested()) state.adapters[candidate].available = false;
            }
            if (!shard.complete) {
                error = shard.error.empty() ? "Matrix Tensor coherent score could not complete every arrival group." :
                                             std::move(shard.error);
                return false;
            }
        }

        if (stop.stop_requested()) {
            error = "Matrix Tensor coherent batch cancelled.";
            return false;
        }
        std::vector<TensorCoherentAssignment> receipt;
        for (const auto& shard : active) {
            const auto& adapter = state.adapters[shard.device];
            receipt.push_back({adapter.uuid, shard.name, shard.maxima.size(), shard.seconds, !adapter.reported});
        }
        device = receipt.front().name;
        assignments = std::move(receipt);
        for (const auto& shard : active) state.adapters[shard.device].reported = true;
        if (active.size() == 1) {
            std::ranges::copy(active.front().maxima, output.begin());
        } else {
            for (const auto& shard : active)
                for (std::size_t i = 0; i < shard.indices.size(); ++i) output[shard.indices[i]] = shard.maxima[i];
        }
        if (comparable) {
            const auto elapsed = std::chrono::duration<double>(execution::Clock::now() - started).count();
            auto& prior = profile.seconds[route];
            prior = prior > 0. ? .75 * prior + .25 * elapsed : elapsed;
            profile.measured_at[route] = ++profile.visits;
        }
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
#else
    (void)gathered;
    (void)tones;
    (void)tone_samples;
    (void)trials;
    (void)output;
    (void)stop;
    (void)coordinators;
    (void)under_pressure;
    error = "Matrix Tensor coherent CUDA backend was not built.";
    return false;
#endif
}

} // namespace datapump::matrix::detail
