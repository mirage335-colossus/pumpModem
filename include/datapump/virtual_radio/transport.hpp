#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <stop_token>

namespace datapump::virtual_radio {

// A private, full-duplex byte stream between a host and one guest process.
// Each call transfers one complete buffer or returns false on EOF/cancellation.
// Buffers are deliberately bounded to keep a stalled peer from causing an
// unbounded allocation in the transport.
class Channel final {
public:
    static constexpr std::size_t max_transfer = 1024 * 1024;

    // Starts this executable with --virtual-guest. The child receives only
    // the two pipe descriptors 3 (host to guest) and 4 (guest to host).
    static std::unique_ptr<Channel> launch(bool default_monitor=false);

    // Accepts the inherited pipe pair in a process started with the arguments
    // above. Throws when arguments or descriptor types do not match.
    static std::unique_ptr<Channel> accept_guest();

    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    ~Channel();

    bool read(std::span<std::byte> output, std::stop_token stop = {});
    bool write(std::span<const std::byte> input, std::stop_token stop = {});

private:
    Channel(int reader, int writer, int child_pid, int child_pidfd = -1) noexcept;
    int reader_ = -1;
    int writer_ = -1;
    int child_pid_ = -1;
    int child_pidfd_ = -1;
};

} // namespace datapump::virtual_radio
