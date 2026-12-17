// Build-time discovery, performed with the production worker's socket filter.
#include "datapump/host/sandbox.hpp"

#include <cuda_runtime_api.h>
#include <cstdio>

int main() {
    datapump::host::install_no_socket_boundary();
    int count = 0;
    auto status = cudaGetDeviceCount(&count);
    if (status != cudaSuccess || count == 0) {
        std::fprintf(stderr, "CUDA worker discovery: %s, %d devices\n",
                     cudaGetErrorString(status), count);
        return 2;
    }
    cudaDeviceProp properties{};
    int runtime = 0;
    status = cudaGetDeviceProperties(&properties, 0);
    if (status != cudaSuccess || cudaRuntimeGetVersion(&runtime) != cudaSuccess) {
        std::fprintf(stderr, "CUDA worker discovery could not read device metadata\n");
        return 2;
    }
    std::printf("%d%d\n%s\n%d\n", properties.major, properties.minor, properties.name, runtime);
    return 0;
}
