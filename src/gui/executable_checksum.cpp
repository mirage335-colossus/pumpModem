#include "executable_checksum.hpp"

#ifdef __EMSCRIPTEN__
#include <algorithm>
#include <array>
#endif

#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
#include <openssl/evp.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <cstdint>
#include <mach-o/dyld.h>
#endif
#endif

namespace datapump::gui {
namespace {

#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
std::filesystem::path executable_path() {
#if defined(__linux__)
    // Open this link directly so an executable replaced on disk is still
    // identified by the file the process is actually running.
    return "/proc/self/exe";
#elif defined(_WIN32)
    std::vector<wchar_t> path(256);
    for (;;) {
        const auto length = ::GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!length) return {};
        if (length < path.size()) return std::wstring_view(path.data(), length);
        if (path.size() >= 32768) return {};
        path.resize(path.size() * 2);
    }
#elif defined(__APPLE__)
    std::vector<char> path(1024);
    auto size = static_cast<std::uint32_t>(path.size());
    if (_NSGetExecutablePath(path.data(), &size) != 0) {
        if (size <= path.size()) return {};
        path.resize(size);
        if (_NSGetExecutablePath(path.data(), &size) != 0) return {};
    }
    return path.data();
#endif
}

std::string compute_checksum() {
    try {
        const auto path = executable_path();
        if (path.empty()) return {};
        std::ifstream file(path, std::ios::binary);
        if (!file) return {};

        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        if (!context || EVP_DigestInit_ex(context.get(), EVP_sha256(), nullptr) != 1) return {};

        std::array<char, 64 * 1024> buffer;
        while (file) {
            file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            const auto count = static_cast<std::size_t>(file.gcount());
            if (count && EVP_DigestUpdate(context.get(), buffer.data(), count) != 1) return {};
        }
        if (file.bad() || !file.eof()) return {};

        std::array<unsigned char, 32> digest;
        unsigned length = 0;
        if (EVP_DigestFinal_ex(context.get(), digest.data(), &length) != 1 || length != digest.size()) return {};

        constexpr std::string_view hex = "0123456789abcdef";
        std::string result;
        result.reserve(2 * digest.size());
        for (const auto byte : digest) {
            result.push_back(hex[byte >> 4]);
            result.push_back(hex[byte & 15]);
        }
        return result;
    } catch (...) {
        return {};
    }
}
#elif defined(__EMSCRIPTEN__)
std::array<char, 64> wasm_checksum{};
#endif

} // namespace

std::string_view executable_sha256() {
#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
    static const auto checksum = compute_checksum();
    return checksum;
#elif defined(__EMSCRIPTEN__)
    if (wasm_checksum.front() != '\0') return {wasm_checksum.data(), wasm_checksum.size()};
    return {};
#else
    return {};
#endif
}

#ifdef __EMSCRIPTEN__
bool set_wasm_executable_sha256(std::string_view checksum) {
    if (wasm_checksum.front() != '\0' || checksum.size() != wasm_checksum.size() ||
        !std::ranges::all_of(checksum, [](char digit) {
            return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f');
        })) return false;
    std::ranges::copy(checksum, wasm_checksum.begin());
    return true;
}
#endif

} // namespace datapump::gui
