#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "datapump/virtual_radio/transport.hpp"

#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

#if defined(__linux__)
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#if defined(__GLIBC_PREREQ) && defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
#if __GLIBC_PREREQ(2, 34)
#define DATAPUMP_VIRTUAL_CLOSEFROM 1
#endif
#endif
#endif

namespace datapump::virtual_radio {

#if defined(__linux__)
namespace {
using Clock = std::chrono::steady_clock;
constexpr auto poll_interval = std::chrono::milliseconds(50);

int safe_pipe(int fds[2]) {
    if (::pipe2(fds, O_CLOEXEC) != 0)
        throw std::runtime_error("cannot create virtual station pipes");
    for (int& fd : std::span<int, 2>(fds, 2)) {
        if (fd >= 5) continue;
        const int replacement = ::fcntl(fd, F_DUPFD_CLOEXEC, 5);
        if (replacement < 0) {
            ::close(fds[0]); ::close(fds[1]);
            throw std::runtime_error("cannot protect virtual station pipes");
        }
        ::close(fd);
        fd = replacement;
    }
    for (const int fd : std::span<int, 2>(fds, 2)) {
        const int flags = ::fcntl(fd, F_GETFL);
        if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            ::close(fds[0]); ::close(fds[1]);
            throw std::runtime_error("cannot configure virtual station pipes");
        }
    }
    return 0;
}

std::string executable_path() {
    std::array<char, 8192> path{};
    const ssize_t n = ::readlink("/proc/self/exe", path.data(), path.size());
    if (n <= 0 || static_cast<std::size_t>(n) >= path.size())
        throw std::runtime_error("cannot locate the Data Pump executable");
    return std::string(path.data(), static_cast<std::size_t>(n));
}

bool valid_pipe(int fd, bool read_end, ino_t& inode) noexcept {
    struct stat st{};
    if (::fstat(fd, &st) != 0 || !S_ISFIFO(st.st_mode)) return false;
    std::array<char, 64> target{};
    auto length = ::readlink(read_end ? "/proc/self/fd/3" : "/proc/self/fd/4",
                             target.data(), target.size());
    if (length <= 0 || !std::string_view(target.data(), length).starts_with("pipe:[")) return false;
    inode = st.st_ino;
    const int flags = ::fcntl(fd, F_GETFL);
    if (flags < 0) return false;
    return (flags & O_ACCMODE) == (read_end ? O_RDONLY : O_WRONLY);
}

bool wait_fd(int fd, short events, std::stop_token stop) noexcept {
    while (!stop.stop_requested()) {
        pollfd pfd{fd, events, 0};
        const int ready = ::poll(&pfd, 1, static_cast<int>(poll_interval.count()));
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0 || (pfd.revents & (POLLERR | POLLNVAL))) return false;
        if (!ready) continue;
        if (events == POLLIN && (pfd.revents & (POLLIN | POLLHUP))) return true;
        if (events == POLLOUT && (pfd.revents & POLLOUT)) return true;
        if (pfd.revents & POLLHUP) return false;
    }
    return false;
}

class ScopedSigpipeBlock {
public:
    ScopedSigpipeBlock() noexcept {
        sigset_t set{};
        ::sigemptyset(&set); ::sigaddset(&set, SIGPIPE);
        valid_ = ::pthread_sigmask(SIG_BLOCK, &set, &old_) == 0;
        if (valid_) {
            sigset_t pending{};
            if (::sigpending(&pending) == 0) had_pending_ = ::sigismember(&pending, SIGPIPE) == 1;
        }
    }
    ~ScopedSigpipeBlock() {
        if (!valid_) return;
        if (!had_pending_) {
            sigset_t pending{};
            if (::sigpending(&pending) == 0 && ::sigismember(&pending, SIGPIPE) == 1) {
                timespec zero{};
                sigset_t pipe_only{};
                ::sigemptyset(&pipe_only); ::sigaddset(&pipe_only, SIGPIPE);
                while (::sigtimedwait(&pipe_only, nullptr, &zero) < 0 && errno == EINTR) {}
            }
        }
        (void)::pthread_sigmask(SIG_SETMASK, &old_, nullptr);
    }
    explicit operator bool() const noexcept { return valid_; }
private:
    sigset_t old_{};
    bool valid_ = false;
    bool had_pending_ = false;
};

void close_fd(int& fd) noexcept {
    if (fd >= 0) ::close(fd);
    fd = -1;
}
}
#endif

Channel::Channel(int reader, int writer, int child_pid, int child_pidfd) noexcept
    : reader_(reader), writer_(writer), child_pid_(child_pid), child_pidfd_(child_pidfd) {}

std::unique_ptr<Channel> Channel::launch(bool default_monitor) {
#if !defined(__linux__) || !defined(DATAPUMP_VIRTUAL_CLOSEFROM)
    throw std::runtime_error("safe virtual guest launch is unavailable on this platform");
#else
    // A stable process handle is required so shutdown cannot signal a reused
    // numeric PID if the embedding application has a SIGCHLD reaper.
    const int pidfd_probe = static_cast<int>(::syscall(SYS_pidfd_open, ::getpid(), 0));
    if (pidfd_probe < 0)
        throw std::runtime_error("safe virtual guest process control is unavailable");
    ::close(pidfd_probe);
    int host_to_guest[2]{-1, -1}, guest_to_host[2]{-1, -1};
    safe_pipe(host_to_guest);
    try { safe_pipe(guest_to_host); }
    catch (...) { ::close(host_to_guest[0]); ::close(host_to_guest[1]); throw; }

    posix_spawn_file_actions_t actions{};
    int error = ::posix_spawn_file_actions_init(&actions);
    if (error) {
        ::close(host_to_guest[0]); ::close(host_to_guest[1]);
        ::close(guest_to_host[0]); ::close(guest_to_host[1]);
        throw std::runtime_error("cannot prepare virtual guest launch");
    }
    auto add = [&](int result) { if (!error && result) error = result; };
    // Fixed descriptors are private anonymous pipes. stdout/stderr remain
    // ordinary UI diagnostics, and all other inherited descriptors are closed.
    add(::posix_spawn_file_actions_adddup2(&actions, host_to_guest[0], 3));
    add(::posix_spawn_file_actions_adddup2(&actions, guest_to_host[1], 4));
    add(::posix_spawn_file_actions_addclosefrom_np(&actions, 5));
    std::string exe;
    try { exe = executable_path(); }
    catch (...) {
        ::posix_spawn_file_actions_destroy(&actions);
        ::close(host_to_guest[0]); ::close(host_to_guest[1]);
        ::close(guest_to_host[0]); ::close(guest_to_host[1]);
        throw;
    }
    std::array<char*, 4> argv{exe.data(), const_cast<char*>("--virtual-guest"),
        default_monitor?const_cast<char*>("--default-monitor"):nullptr, nullptr};
    pid_t pid = -1;
    if (!error) error = ::posix_spawn(&pid, "/proc/self/exe", &actions, nullptr, argv.data(), environ);
    ::posix_spawn_file_actions_destroy(&actions);
    ::close(host_to_guest[0]); ::close(guest_to_host[1]);
    if (error) {
        ::close(host_to_guest[1]); ::close(guest_to_host[0]);
        throw std::runtime_error("cannot start virtual guest process");
    }
    const int pidfd = static_cast<int>(::syscall(SYS_pidfd_open, pid, 0));
    if (pidfd < 0) {
        // Without a stable process handle, close the pipes and let the child
        // observe EOF. Avoid signaling by PID in case another reaper wins.
        ::close(guest_to_host[0]); ::close(host_to_guest[1]);
        int status = 0;
        const auto deadline = Clock::now() + std::chrono::milliseconds(600);
        while (Clock::now() < deadline) {
            if (::waitpid(pid, &status, WNOHANG) == pid || errno == ECHILD) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        throw std::runtime_error("cannot safely track virtual guest process");
    }
    return std::unique_ptr<Channel>(new Channel(guest_to_host[0], host_to_guest[1], pid, pidfd));
#endif
}

std::unique_ptr<Channel> Channel::accept_guest() {
#if !defined(__linux__)
    throw std::runtime_error("virtual guest pipes are unavailable on this platform");
#else
    ino_t in{}, out{};
    if (!valid_pipe(3, true, in) || !valid_pipe(4, false, out) || in == out)
        throw std::runtime_error("virtual guest requires inherited private pipe descriptors");
    const int in_flags = ::fcntl(3, F_GETFL), out_flags = ::fcntl(4, F_GETFL);
    if (in_flags < 0 || out_flags < 0 || !(in_flags & O_NONBLOCK) || !(out_flags & O_NONBLOCK))
        throw std::runtime_error("virtual guest pipe mode is invalid");
    const int reader = ::fcntl(3, F_DUPFD_CLOEXEC, 5);
    const int writer = ::fcntl(4, F_DUPFD_CLOEXEC, 5);
    if (reader < 0 || writer < 0) {
        if (reader >= 0) ::close(reader);
        if (writer >= 0) ::close(writer);
        throw std::runtime_error("cannot claim virtual guest pipes");
    }
    ::close(3); ::close(4);
    return std::unique_ptr<Channel>(new Channel(reader, writer, -1));
#endif
}

Channel::~Channel() {
#if defined(__linux__)
    close_fd(reader_);
    close_fd(writer_);
#if defined(DATAPUMP_VIRTUAL_CLOSEFROM)
    if (child_pid_ < 0) return;
    int status = 0;
    const auto grace = Clock::now() + std::chrono::milliseconds(300);
    while (Clock::now() < grace) {
        const pid_t result = ::waitpid(child_pid_, &status, WNOHANG);
        if (result == child_pid_ || (result < 0 && errno == ECHILD)) {
            child_pid_ = -1; close_fd(child_pidfd_); return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    (void)::syscall(SYS_pidfd_send_signal, child_pidfd_, SIGTERM, nullptr, 0);
    const auto term_grace = Clock::now() + std::chrono::milliseconds(300);
    while (Clock::now() < term_grace) {
        const pid_t result = ::waitpid(child_pid_, &status, WNOHANG);
        if (result == child_pid_ || (result < 0 && errno == ECHILD)) {
            child_pid_ = -1; close_fd(child_pidfd_); return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    (void)::syscall(SYS_pidfd_send_signal, child_pidfd_, SIGKILL, nullptr, 0);
    while (::waitpid(child_pid_, &status, 0) < 0 && errno == EINTR) {}
    child_pid_ = -1;
    close_fd(child_pidfd_);
#endif
#endif
}

bool Channel::read(std::span<std::byte> output, std::stop_token stop) {
    if (output.size() > max_transfer) throw std::length_error("virtual pipe read exceeds transfer bound");
    if (reader_ < 0 || stop.stop_requested()) return false;
#if !defined(__linux__)
    (void)output; return false;
#else
    std::size_t done = 0;
    while (done < output.size()) {
        if (!wait_fd(reader_, POLLIN, stop)) return false;
        const ssize_t n = ::read(reader_, output.data() + done, output.size() - done);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) return false;
        done += static_cast<std::size_t>(n);
    }
    return true;
#endif
}

bool Channel::write(std::span<const std::byte> input, std::stop_token stop) {
    if (input.size() > max_transfer) throw std::length_error("virtual pipe write exceeds transfer bound");
    if (writer_ < 0 || stop.stop_requested()) return false;
#if !defined(__linux__)
    (void)input; return false;
#else
    ScopedSigpipeBlock blocked;
    if (!blocked) return false;
    std::size_t done = 0;
    while (done < input.size()) {
        if (!wait_fd(writer_, POLLOUT, stop)) return false;
        const ssize_t n = ::write(writer_, input.data() + done, input.size() - done);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) return false;
        done += static_cast<std::size_t>(n);
    }
    return true;
#endif
}

} // namespace datapump::virtual_radio
