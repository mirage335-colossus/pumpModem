#include "datapump/virtual_radio/archive.hpp"
#include "datapump/virtual_radio/flac.hpp"

#include <array>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#if defined(__linux__)
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace datapump::virtual_radio;

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class F> void rejects(F&& f, const char* message) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error(message);
}

void run_archive_checks() {
    const auto entries = parse_csv("frequency_hz,low_hz,high_hz\n14074000,14074000,14074000\n14074000,14070000,14080000\n");
    require(entries.size() == 2, "CSV row count");
    require(parse_csv("frequency_hz,low_hz,high_hz\n10489750000,10489750000,10489750000\n")
        .front().frequency_hz==10'489'750'000LL,"original satellite RF truncated to a CI-V dial");
    require(entries[0].frequency_hz == 14'074'000 && entries[0].low_hz == entries[0].high_hz,
            "preset row parse");
    require(entries[1].low_hz == 14'070'000 && entries[1].high_hz == 14'080'000,
            "noise range parse");
    rejects([] { (void)parse_csv("frequency_hz,low_hz,high_hz\n14074000,3\n"); }, "short row accepted");
    rejects([] { (void)parse_csv("frequency_hz,low_hz,high_hz\n14074000,5,4\n"); }, "reversed range accepted");

    Archive archive;
    require(archive.clips().empty(), "fresh adjacent archive unexpectedly contained clips");
    std::vector<std::int16_t> samples(48'127);
    samples[0] = INT16_MIN;
    samples[1] = INT16_MAX;
    for (std::size_t i=2; i<samples.size(); ++i)
        samples[i] = static_cast<std::int16_t>((i * 7919U) & 0xffffU);
    Clip clip;
    clip.entry = {14'074'000,14'074'000,14'074'000};
    clip.utc = 1'700'000'000.25;
    clip.if_hz = 12'000;
    clip.low_offset_hz = -2'400;
    clip.high_offset_hz = 2'400;
    clip.noise_rms = 37.5F / 32768;
    std::stop_source cancelled;
    cancelled.request_stop();
    rejects([&] { archive.append(clip,samples,cancelled.get_token()); }, "cancelled capture committed");
    require(archive.clips().empty(),"cancelled recording appended a row");
    archive.append(clip, samples);
    require(archive.clips().size() == 1 && archive.clips()[0].samples == samples.size(), "append metadata");
    require(archive.read(0, 0, samples.size()) == samples, "full exact round trip");
    require(archive.read(0, 47'990, 30) == std::vector<std::int16_t>(samples.begin()+47'990,samples.begin()+48'020),
            "indexed read across FLAC block boundary");
    rejects([&] { (void)archive.read(1,0,1); }, "invalid clip index accepted");

#if defined(__linux__)
    const auto directory=std::filesystem::canonical("/proc/self/exe").parent_path();
    const auto executable=std::filesystem::canonical("/proc/self/exe");
    auto spawn_append=[&]() {
        const auto pid=::fork();
        if(pid<0) throw std::runtime_error("cannot fork competing archive writer");
        if(pid==0) { ::execl(executable.c_str(),executable.c_str(),"--append-worker",static_cast<char*>(nullptr)); _exit(127); }
        return pid;
    };
    const auto first=spawn_append();
    const auto second=spawn_append();
    int first_status{},second_status{};
    if(::waitpid(first,&first_status,0)!=first || ::waitpid(second,&second_status,0)!=second ||
       !WIFEXITED(first_status) || WEXITSTATUS(first_status)!=0 ||
       !WIFEXITED(second_status) || WEXITSTATUS(second_status)!=0)
        throw std::runtime_error("competing DPVTR append failed");
    Archive after_writers;
    require(after_writers.clips().size()==3,"competing writers lost an append");

    const auto path=directory/"datapump.dpvtr";
    const auto backup=directory/"archive-test-backup";
    std::filesystem::copy_file(path,backup);
    {
        std::ofstream bad(path,std::ios::binary|std::ios::trunc);
        bad << "corrupt archive";
    }
    rejects([] { Archive invalid; (void)invalid; },"malformed existing archive accepted");
    std::filesystem::copy_file(backup,path,std::filesystem::copy_options::overwrite_existing);
    std::filesystem::remove(path);
    std::filesystem::create_symlink("/etc/passwd",path);
    rejects([] { Archive invalid; (void)invalid; },"symlink DPVTR accepted");
    std::array<std::int16_t,1> one_sample{321};
    Clip extra;
    extra.entry={14'074'000,14'074'000,14'074'000};
    extra.utc=1'700'000'002;
    extra.if_hz=12'000;
    extra.low_offset_hz=-100;
    extra.high_offset_hz=100;
    extra.noise_rms=1;
    rejects([&] { after_writers.append(extra,one_sample); },"append followed a replacement symlink");
    std::filesystem::remove(path);
    std::filesystem::copy_file(backup,path);
    std::filesystem::remove(backup);
#endif
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--archive-child") {
            run_archive_checks();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--append-worker") {
            Archive archive;
            std::array<std::int16_t,64> samples{};
            samples[0]=123;
            Clip clip;
            clip.entry={14'074'000,14'074'000,14'074'000};
            clip.utc=1'700'000'001;
            clip.if_hz=12'000;
            clip.low_offset_hz=-100;
            clip.high_offset_hz=100;
            clip.noise_rms=1;
            archive.append(clip,samples);
            return 0;
        }
        const auto csv = parse_csv("frequency_hz,low_hz,high_hz\n14074000,14074000,14074000\n");
        require(csv.size() == 1, "simple CSV parse");
#if defined(__linux__)
        if (!flac_available()) {
            std::cerr << "virtual archive test skipped: libFLAC unavailable\n";
            return 77;
        }
        std::array<char, 64> pattern{};
        const std::string base = "/tmp/datapump-archive-test-XXXXXX";
        std::copy(base.begin(),base.end(),pattern.begin());
        auto* dir = ::mkdtemp(pattern.data());
        if (!dir) throw std::runtime_error("cannot create private test executable directory");
        struct Cleanup {
            const char* path;
            ~Cleanup() { std::error_code ec; std::filesystem::remove_all(path, ec); }
        } cleanup{dir};
        const auto original = std::filesystem::canonical(argv[0]);
        const auto child = std::filesystem::path(dir) / "test_virtual_archive";
        std::filesystem::copy_file(original,child);
        const pid_t pid = ::fork();
        if (pid < 0) throw std::runtime_error("cannot fork isolated archive test");
        if (pid == 0) {
            ::execl(child.c_str(),child.c_str(),"--archive-child",static_cast<char*>(nullptr));
            _exit(127);
        }
        int status{};
        if (::waitpid(pid,&status,0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
            throw std::runtime_error("isolated archive round-trip failed");
        std::cout << "virtual archive CSV and exact indexed FLAC round trip passed\n";
        return 0;
#else
        std::cerr << "virtual archive executable-relative test unsupported on this platform\n";
        return 77;
#endif
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
