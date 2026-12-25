// Offline numeric converter for update-satellite-predictions.sh. The script
// owns staging and publication. No input can supply a path or an output label.
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbital_files.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void write_file(const char* path, const std::string& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) throw std::runtime_error("Cannot stage orbital data");
}
}

int main(int argc, char** argv) try {
    using namespace datapump::satellite;
    if (argc != 3) throw std::invalid_argument("Expected TLE and KVN staging paths");
    std::string input(max_orbit_bytes + 1, '\0');
    std::cin.read(input.data(), static_cast<std::streamsize>(input.size()));
    if (std::cin.bad() || !std::cin.eof()) throw std::runtime_error("Unreadable or oversized orbital input");
    input.resize(static_cast<std::size_t>(std::cin.gcount()));
    const auto records = is_gp_kvn(input) ? parse_gp_kvn(input) : parse_tle_file(input);
    const auto pair = orbital_files(records, true);
    write_file(argv[1], pair.tle);
    write_file(argv[2], pair.kvn);
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Satellite update: " << e.what() << '\n';
    return 1;
}
