#include "datapump/satellite/rig.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace datapump::satellite {
namespace {
using Clock = std::chrono::steady_clock;
using Deadline = CivTransport::Deadline;
using Bytes = std::vector<std::uint8_t>;
bool decimal_suffix(std::string_view s) {
    return !s.empty() && s.size() <= 4 &&
        std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}
bool valid_device(std::string_view s) {
#ifdef _WIN32
    return s.starts_with("COM") && decimal_suffix(s.substr(3)) && s[3] != '0';
#elif defined(__APPLE__)
    for (auto prefix : {std::string_view("/dev/cu.usbmodem"), std::string_view("/dev/cu.usbserial"),
                        std::string_view("/dev/tty.usbmodem"), std::string_view("/dev/tty.usbserial")}) {
        if (!s.starts_with(prefix)) continue;
        auto suffix = s.substr(prefix.size());
        return !suffix.empty() && suffix.size() <= 48 && std::all_of(suffix.begin(), suffix.end(), [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '.' || c == '-';
        }) && suffix.find("..") == std::string_view::npos;
    }
    return false;
#else
    for (auto prefix : {std::string_view("/dev/ttyUSB"), std::string_view("/dev/ttyACM")})
        if (s.starts_with(prefix)) return decimal_suffix(s.substr(prefix.size()));
    return false;
#endif
}
int remaining_ms(Deadline end) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
    return ms <= 0 ? 0 : static_cast<int>(std::min<std::int64_t>(ms, 2000));
}
class Serial final : public CivTransport {
public:
    explicit Serial(std::string device) : device_(std::move(device)) {}
    ~Serial() override { close(); }
    bool open(std::string& error) override {
        if (!valid_device(device_)) { error = "Select a local USB serial device"; return false; }
#if defined(__EMSCRIPTEN__)
        error = "Serial control is unavailable in this build";
        return false;
#elif defined(_WIN32)
        if (handle_ != INVALID_HANDLE_VALUE) return true;
        const auto path = std::wstring(L"\\\\.\\") + std::wstring(device_.begin(), device_.end());
        handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OVERLAPPED, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) { error = "Cannot open serial port"; return false; }
        DCB dcb{}; dcb.DCBlength = sizeof(dcb);
        if (!GetCommState(handle_, &dcb)) { close(); error = "Cannot read serial settings"; return false; }
        dcb.BaudRate = CBR_19200; dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
        dcb.fBinary = TRUE; dcb.fParity = FALSE; dcb.fOutxCtsFlow = FALSE; dcb.fOutxDsrFlow = FALSE;
        dcb.fDtrControl = DTR_CONTROL_DISABLE; dcb.fDsrSensitivity = FALSE;
        dcb.fOutX = FALSE; dcb.fInX = FALSE; dcb.fRtsControl = RTS_CONTROL_DISABLE;
        dcb.fAbortOnError = FALSE;
        COMMTIMEOUTS timeouts{}; timeouts.ReadIntervalTimeout = MAXDWORD;
        timeouts.ReadTotalTimeoutConstant = 20; timeouts.WriteTotalTimeoutConstant = 100;
        if (!SetCommState(handle_, &dcb) || !SetCommTimeouts(handle_, &timeouts) ||
            !PurgeComm(handle_, PURGE_RXCLEAR | PURGE_TXCLEAR)) {
            close(); error = "Cannot configure serial port"; return false;
        }
        return true;
#else
        if (fd_ >= 0) return true;
        // Reject symlinks and non-device files even if their names match.
        struct stat before{}, after{};
        if (lstat(device_.c_str(), &before) != 0 || !S_ISCHR(before.st_mode)) {
            error = "Serial device is unavailable"; return false;
        }
        fd_ = ::open(device_.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_NOFOLLOW);
        if (fd_ < 0) { error = "Cannot open serial port"; return false; }
        if (fstat(fd_, &after) != 0 || !S_ISCHR(after.st_mode) || before.st_rdev != after.st_rdev) {
            close(); error = "Serial device changed"; return false;
        }
        termios t{};
        if (tcgetattr(fd_, &t) != 0) { close(); error = "Cannot read serial settings"; return false; }
        t.c_iflag = 0; t.c_oflag = 0; t.c_lflag = 0;
        t.c_cflag &= ~(CSIZE | PARENB | CSTOPB | HUPCL);
#ifdef CRTSCTS
        t.c_cflag &= ~CRTSCTS;
#endif
        t.c_cflag |= CS8 | CLOCAL | CREAD;
        t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
        if (cfsetispeed(&t, B19200) != 0 || cfsetospeed(&t, B19200) != 0 ||
            tcsetattr(fd_, TCSANOW, &t) != 0 || tcflush(fd_, TCIOFLUSH) != 0) {
            close(); error = "Cannot configure serial port"; return false;
        }
        // Explicitly leave modem control lines inactive. Some serial drivers
        // may change these lines during open before this call can run.
        int lines = TIOCM_DTR | TIOCM_RTS;
        if (ioctl(fd_, TIOCMBIC, &lines) != 0 && errno != ENOTTY) {
            close(); error = "Cannot disable serial control lines"; return false;
        }
        return true;
#endif
    }
    void close() noexcept override {
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
        if (handle_ != INVALID_HANDLE_VALUE) { CloseHandle(handle_); handle_ = INVALID_HANDLE_VALUE; }
#elif !defined(__EMSCRIPTEN__)
        if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
#endif
    }
    bool write(std::span<const std::uint8_t> data, Deadline end) override {
#if defined(__EMSCRIPTEN__)
        (void)data; (void)end; return false;
#elif defined(_WIN32)
        while (!data.empty()) {
            DWORD n = 0;
            if (!io(true, const_cast<std::uint8_t*>(data.data()), static_cast<DWORD>(data.size()), n, end) || !n) return false;
            data = data.subspan(n);
        }
        return true;
#else
        while (!data.empty()) {
            if (!wait(POLLOUT, end)) return false;
            const auto n = ::write(fd_, data.data(), data.size());
            if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
            if (n <= 0) return false;
            data = data.subspan(static_cast<std::size_t>(n));
        }
        return true;
#endif
    }
    bool read(std::uint8_t& byte, Deadline end) override {
#if defined(__EMSCRIPTEN__)
        (void)byte; (void)end; return false;
#elif defined(_WIN32)
        while (remaining_ms(end)) {
            DWORD n = 0;
            if (!io(false, &byte, 1, n, end)) return false;
            if (n == 1) return true;
        }
        return false;
#else
        while (wait(POLLIN, end)) {
            const auto n = ::read(fd_, &byte, 1);
            if (n == 1) return true;
            if (n < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) return false;
        }
        return false;
#endif
    }
private:
    std::string device_;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    bool io(bool writing, std::uint8_t* data, DWORD size, DWORD& count, Deadline end) {
        if (handle_ == INVALID_HANDLE_VALUE || !remaining_ms(end)) return false;
        OVERLAPPED op{}; op.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!op.hEvent) return false;
        BOOL ok = writing ? WriteFile(handle_, data, size, &count, &op) : ReadFile(handle_, data, size, &count, &op);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            const auto result = WaitForSingleObject(op.hEvent, static_cast<DWORD>(remaining_ms(end)));
            if (result == WAIT_OBJECT_0) ok = GetOverlappedResult(handle_, &op, &count, FALSE);
            else {
                CancelIoEx(handle_, &op);
                // Keep the overlapped record alive until cancellation completes.
                GetOverlappedResult(handle_, &op, &count, TRUE);
                ok = FALSE;
            }
        }
        CloseHandle(op.hEvent);
        return ok != FALSE;
    }
#elif !defined(__EMSCRIPTEN__)
    int fd_ = -1;
    bool wait(short events, Deadline end) {
        if (fd_ < 0) return false;
        for (;;) {
            int ms = remaining_ms(end);
            if (!ms) return false;
            pollfd p{fd_, events, 0};
            const int n = poll(&p, 1, ms);
            if (n < 0 && errno == EINTR) continue;
            return n > 0 && !(p.revents & (POLLERR | POLLHUP | POLLNVAL)) && (p.revents & events);
        }
    }
#endif
};

Bytes frequency_bytes(std::int64_t frequency) {
    Bytes result;
    for (int i = 0; i < 5; ++i) {
        const auto low = frequency % 10; frequency /= 10;
        const auto high = frequency % 10; frequency /= 10;
        result.push_back(static_cast<std::uint8_t>(high * 16 + low));
    }
    return result;
}
bool valid_frequency(double f) {
    // The IC-7100 CI-V frequency field has nine decimal digits in this range.
    return std::isfinite(f) && f >= 1000 && f <= 499999999.;
}
}

struct Rig::Impl {
    explicit Impl(std::unique_ptr<CivTransport> t) : transport(std::move(t)) {}
    ~Impl() { if (transport) transport->close(); }
    std::unique_ptr<CivTransport> transport;
    bool opened = false, configured = false, receive_only = false, tx_lsb = true;
    std::int64_t last_rx = 0, last_tx = 0;
    Deadline next_check{};

    void reset() {
        if (transport) transport->close();
        opened = configured = false;
    }
    // CI-V echo and transceive broadcasts can precede the addressed reply.
    // Only accept frames from radio 0x88 to controller 0xE0.
    bool exchange(std::span<const std::uint8_t> command, std::span<const std::uint8_t> prefix,
                  Bytes* payload, Deadline end, std::string& error) {
        Bytes frame{0xfe, 0xfe, 0x88, 0xe0};
        frame.insert(frame.end(), command.begin(), command.end());
        frame.push_back(0xfd);
        if (!transport->write(frame, end)) { error = "CI-V write timed out or failed"; return false; }
        Bytes received;
        int sync = 0;
        for (int count = 0; count < 4096; ++count) {
            std::uint8_t b = 0;
            if (!transport->read(b, end)) { error = "CI-V reply timed out or disconnected"; return false; }
            if (sync < 2) {
                sync = b == 0xfe ? sync + 1 : 0;
                if (sync == 2) received.clear();
                continue;
            }
            if (received.empty() && b == 0xfe) continue; // extra preamble
            if (b != 0xfd) {
                if (received.size() >= 64) { sync = 0; received.clear(); }
                else received.push_back(b);
                continue;
            }
            sync = 0;
            if (received.size() < 3 || received[0] != 0xe0 || received[1] != 0x88) continue;
            if (received[2] == 0xfa) {
                error = "Radio rejected CI-V command (25/26 require compatible firmware)";
                return false;
            }
            if (!payload && received.size() == 3 && received[2] == 0xfb) return true;
            if (payload && received.size() >= 2 + prefix.size() &&
                std::equal(prefix.begin(), prefix.end(), received.begin() + 2)) {
                payload->assign(received.begin() + 2 + prefix.size(), received.end());
                return true;
            }
        }
        error = "Too much unrelated CI-V traffic";
        return false;
    }
    bool set(Bytes command, Deadline end, std::string& error) {
        return exchange(command, {}, nullptr, end, error);
    }
    bool get(Bytes command, Bytes& payload, Deadline end, std::string& error) {
        return exchange(command, command, &payload, end, error);
    }
    bool frequency(int vfo, std::int64_t hz, Deadline end, std::string& error) {
        Bytes cmd{0x25, static_cast<std::uint8_t>(vfo)};
        const auto bcd = frequency_bytes(hz);
        cmd.insert(cmd.end(), bcd.begin(), bcd.end());
        return set(std::move(cmd), end, error);
    }
    bool verify_frequency(int vfo, std::int64_t hz, Deadline end, std::string& error) {
        Bytes reply;
        if (!get({0x25, static_cast<std::uint8_t>(vfo)}, reply, end, error)) return false;
        if (reply != frequency_bytes(hz)) { error = "CI-V frequency readback mismatch"; return false; }
        return true;
    }
    bool verify_mode(int vfo, int mode, Deadline end, std::string& error) {
        Bytes reply;
        if (!get({0x26, static_cast<std::uint8_t>(vfo)}, reply, end, error)) return false;
        if (reply.size() < 3 || reply[0] != mode || reply[1] != 0 || reply[2] < 1 || reply[2] > 3) {
            error = "CI-V mode readback mismatch"; return false;
        }
        return true;
    }
};

Rig::Rig(std::string device) : Rig(std::make_unique<Serial>(std::move(device))) {}
Rig::Rig(std::unique_ptr<CivTransport> transport) : impl_(std::make_unique<Impl>(std::move(transport))) {}
Rig::~Rig() = default;

std::string Rig::tune(RigPlan plan, bool force_check) {
    if (!valid_frequency(plan.rx_dial_hz) || (!plan.receive_only && !valid_frequency(plan.tx_dial_hz)))
        return "Invalid radio dial frequency";
    auto& r = *impl_;
    if (!r.transport) return "Serial transport is unavailable";
    std::string error;
    if (!r.opened) {
        if (!r.transport->open(error)) { r.reset(); return error.empty() ? "Cannot open serial port" : error; }
        r.opened = true;
    }
    const auto end = Clock::now() + std::chrono::milliseconds(2000);
    auto fail = [&]() { r.reset(); return error; };
    const auto rx = static_cast<std::int64_t>(std::llround(plan.rx_dial_hz));
    const auto tx = plan.receive_only ? 0 : static_cast<std::int64_t>(std::llround(plan.tx_dial_hz));
    const bool setup = !r.configured || r.receive_only != plan.receive_only ||
        (!plan.receive_only && r.tx_lsb != plan.tx_lsb);
    if (setup) {
        // Select VFO A with split off. CI-V 25/26 address selected and
        // unselected VFOs directly, without switching VFOs during tracking.
        if (!r.set({0x0f, 0x00}, end, error) || !r.set({0x07, 0x00}, end, error) ||
            !r.set({0x26, 0x00, 0x01}, end, error) || !r.frequency(0, rx, end, error)) return fail();
        if (!plan.receive_only &&
            (!r.set({0x26, 0x01, static_cast<std::uint8_t>(plan.tx_lsb ? 0 : 1)}, end, error) ||
             !r.frequency(1, tx, end, error) || !r.set({0x0f, 0x01}, end, error))) return fail();
    } else {
        if (rx != r.last_rx && !r.frequency(0, rx, end, error)) return fail();
        if (!plan.receive_only && tx != r.last_tx && !r.frequency(1, tx, end, error)) return fail();
    }
    // Verify changed dials immediately. Periodic checks also read unchanged
    // dials, so manual retuning and a lost controller cannot go unnoticed.
    const bool check_all = setup || force_check || Clock::now() >= r.next_check;
    if ((check_all || rx != r.last_rx) && !r.verify_frequency(0, rx, end, error)) return fail();
    if (!plan.receive_only && (check_all || tx != r.last_tx) && !r.verify_frequency(1, tx, end, error)) return fail();
    if (check_all) {
        Bytes split;
        if (!r.get({0x0f}, split, end, error)) return fail();
        if (split.size() != 1 || split[0] != (plan.receive_only ? 0 : 1)) {
            error = "CI-V split readback mismatch"; return fail();
        }
        if (!r.verify_mode(0, 1, end, error) ||
            (!plan.receive_only && !r.verify_mode(1, plan.tx_lsb ? 0 : 1, end, error))) return fail();
        r.next_check = Clock::now() + std::chrono::seconds(5);
    }
    r.configured = true;
    r.receive_only = plan.receive_only;
    r.tx_lsb = plan.tx_lsb;
    r.last_rx = rx; r.last_tx = tx;
    return {};
}
}
