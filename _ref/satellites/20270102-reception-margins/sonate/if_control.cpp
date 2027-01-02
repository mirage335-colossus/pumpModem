// Recording-only impairment for the 23:43 Wide IF echo recording.
// The input map and all schedule gaps remain unchanged. No receiver decisions here.
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

int main(int argc, char **argv) try {
    static_assert(std::endian::native == std::endian::little && sizeof(float) == 4);
    constexpr size_t count = 10220832;
    if (argc != 4 || std::filesystem::exists(argv[2]))
        throw std::runtime_error("use if_control INPUT NEW_OUTPUT DB_OR_noise");
    std::vector<float> x(count);
    std::ifstream in(argv[1], std::ios::binary);
    if (!in.read(reinterpret_cast<char *>(x.data()), count*4) || in.peek() != EOF)
        throw std::runtime_error("input size");
    double sum = 0;
    for (auto v : x) sum += double(v)*v;
    const bool empty = std::string(argv[3]) == "noise";
    const double db = empty ? 0. : std::stod(argv[3]);
    if (!(db >= 0 && db <= 30 && sum > 0 && std::isfinite(sum)))
        throw std::runtime_error("power out of range");
    const float scale = float(std::sqrt(sum/count)*std::pow(10.,db/20.));
    std::mt19937 generator(7343);
    std::normal_distribution<float> gaussian;
    for (auto& v : x) v = (empty ? 0.f : v) + scale*gaussian(generator);
    std::ofstream out(argv[2], std::ios::binary);
    if (!out.write(reinterpret_cast<const char *>(x.data()), count*4).flush())
        throw std::runtime_error("output failed");
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
