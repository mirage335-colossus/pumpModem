#include "datapump/satellite/rig.hpp"
#include "datapump/satellite/uplink.hpp"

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
int power_band(const Bytes& frequency) {
    std::int64_t hz = 0, scale = 1;
    for (const auto byte : frequency) {
        hz += ((byte & 15) + 10 * (byte >> 4)) * scale;
        scale *= 100;
    }
    return hz < 30000000 ? 0 : hz < 60000000 ? 1 : hz < 100000000 ? 2 : hz < 200000000 ? 3 : 4;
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
    struct State {
        std::array<Bytes,2> frequency, mode;
        Bytes split;
        bool operator==(const State&) const = default;
    };
    State original, applied;
    struct Power { Bytes frequency, original, applied; };
    std::optional<Power> power;

    bool opened = false, configured = false, uncertain = false;
    Deadline next_check{};

    void disconnect() {
        if (transport) transport->close();
        opened = false;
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
    bool set_vfo(std::uint8_t command, std::uint8_t vfo, const Bytes& value,
                 Deadline end, std::string& error) {
        Bytes cmd{command, vfo};
        cmd.insert(cmd.end(), value.begin(), value.end());
        return set(std::move(cmd), end, error);
    }
    // Firmware 1.10 supplement, commands 25/26. Never replay an arbitrary
    // payload as a command. VFO numbers are relative to the selected VFO.
    bool read_state(State& state, Deadline end, std::string& error) {
        for (std::uint8_t vfo : {0, 1}) {
            auto& f = state.frequency[vfo];
            if (!get({0x25, vfo}, f, end, error)) return false;
            if (f.size() != 5 || f[4] > 4 ||
                !std::all_of(f.begin(), f.end(), [](auto b) { return b < 0xa0 && (b & 15) <= 9; }) ||
                (f[4] == 0 && f[3] == 0 && f[2] == 0 && f[1] < 0x10)) {
                error = "Invalid CI-V dial readback"; return false;
            }
        }
        if (!get({0x0f}, state.split, end, error)) return false;
        if (state.split.size() != 1 || state.split[0] > 1) {
            error = "Unsupported CI-V split state"; return false;
        }
        for (std::uint8_t vfo : {0, 1}) {
            auto& mode = state.mode[vfo];
            if (!get({0x26, vfo}, mode, end, error)) return false;
            if (mode.size() != 3 || (mode[0] > 8 && mode[0] != 0x17) || mode[1] > 1 ||
                mode[2] < 1 || mode[2] > 3) {
                error = "Invalid CI-V mode, DATA or filter readback"; return false;
            }
        }
        return true;
    }
    bool receiving(Deadline end, std::string& error) {
        Bytes status;
        // Query only, never send a TX or RX state byte.
        if (!get({0x1c, 0x00}, status, end, error)) return false;
        if (status != Bytes{0}) { error = "Cannot verify radio is in RX"; return false; }
        return true;
    }
    bool unchanged(Deadline end, std::string& error) {
        State current;
        if (!read_state(current, end, error)) return false;
        if (current != applied) {
            error = "Radio controls changed outside Satellite"; return false;
        }
        return true;
    }
    // The RF power memory belongs to the selected band. Exchange the two
    // VFO contents while in RX to access the split transmitter's band, then
    // exchange back and verify the complete saved dial/mode state.
    bool other_power(Bytes& value, const Bytes* target, Deadline end, std::string& error) {
        if (!receiving(end, error)) return false;
        uncertain = true;
        if (!set({0x07, 0xb0}, end, error)) return false;
        State swapped;
        auto expected = applied;
        std::swap(expected.frequency[0], expected.frequency[1]);
        std::swap(expected.mode[0], expected.mode[1]);
        if (!read_state(swapped, end, error) || swapped != expected) {
            if (error.empty()) error = "CI-V power VFO exchange mismatch";
            return false;
        }
        const auto finish = [&](bool success, bool known_power) {
            const auto previous_error = error;
            if (!receiving(end, error) || !set({0x07, 0xb0}, end, error)) return false;
            State returned;
            if (!read_state(returned, end, error) || returned != applied) {
                if (error.empty()) error = "CI-V power VFO return mismatch";
                return false;
            }
            uncertain = !known_power;
            if (!success) error = previous_error;
            return success;
        };
        if (!get({0x14, 0x0a}, value, end, error)) return finish(false, false);
        if (value.size() != 2 || value[0] > 2 || (value[1] >> 4) > 9 ||
            (value[1] & 15) > 9 || (value[0] == 2 && value[1] > 0x55)) {
            error = "Invalid CI-V power readback";
            return finish(false, false);
        }
        bool matched = true;
        if (power && value != power->applied) {
            error = "Radio power changed outside Satellite";
            matched = false;
        }
        if (matched && target && value != *target) {
            if (!receiving(end, error)) return false;
            Bytes command{0x14, 0x0a};
            command.insert(command.end(), target->begin(), target->end());
            Bytes actual;
            if (!set(std::move(command), end, error) || !get({0x14, 0x0a}, actual, end, error))
                return finish(false, false);
            if (actual != *target) { error = "CI-V power readback mismatch"; return finish(false, false); }
        }
        return finish(matched, true);
    }
    bool restore_power(Deadline end, std::string& error) {
        if (!power) return true;
        Bytes value;
        if (!other_power(value, &power->original, end, error)) return false;
        power.reset();
        return true;
    }
    bool restore(Deadline end, std::string& error) {
        if (!unchanged(end, error) || !receiving(end, error)) return false;
        if (!restore_power(end, error)) return false;
        if (original == applied) return true;
        if (applied.split[0] && !set({0x0f, 0}, end, error)) return false;
        for (std::uint8_t vfo : {0, 1}) {
            // Never touch the other VFO during a receive-only session.
            if (original.frequency[vfo] == applied.frequency[vfo] &&
                original.mode[vfo] == applied.mode[vfo]) continue;
            if (!set_vfo(0x25, vfo, original.frequency[vfo], end, error) ||
                !set_vfo(0x26, vfo, original.mode[vfo], end, error)) return false;
        }
        if (original.split[0] && !set({0x0f, 1}, end, error)) return false;
        State final;
        if (!read_state(final, end, error)) return false;
        if (final != original) { error = "Radio restoration readback mismatch"; return false; }
        return true;
    }
};

Rig::Rig(std::string device) : Rig(std::make_unique<Serial>(std::move(device))) {}
Rig::Rig(std::unique_ptr<CivTransport> transport) : impl_(std::make_unique<Impl>(std::move(transport))) {}
Rig::~Rig() {
    try { release(); } catch (...) {} // Impl still closes the local transport.
}

std::string Rig::release(bool restore) {
    auto& r = *impl_;
    std::string error;
    if (restore) {
        if (r.uncertain || (r.configured && !r.opened))
            error = "Radio state unknown, verify dials and split";
        else if (r.configured)
            r.restore(Clock::now() + std::chrono::seconds(2), error);
    }
    r.disconnect();
    r.configured = r.uncertain = false;
    r.power.reset();
    return error;
}

std::string Rig::tune(RigPlan plan, bool force_check, bool transmitting) {
    if (!valid_frequency(plan.rx_dial_hz) || (!plan.receive_only && !valid_frequency(plan.tx_dial_hz)))
        return "Invalid radio dial frequency";
    std::optional<Bytes> wanted_power;
    if (!plan.receive_only && plan.tx_power_watts) {
        if (!std::isfinite(*plan.tx_power_watts) || *plan.tx_power_watts <= 0 || *plan.tx_power_watts > 4.)
            return "Invalid IC-7100 satellite power ceiling";
        const auto percent = ic7100_power_percent(plan.tx_dial_hz, *plan.tx_power_watts);
        if (percent < 1) return "IC-7100 requested power is below one percent of this band";
        const auto raw = (unsigned(percent) * 255 + 50) / 100;
        wanted_power = Bytes{std::uint8_t(raw / 100), std::uint8_t((raw / 10 % 10) * 16 + raw % 10)};
    }
    auto& r = *impl_;
    if (!r.transport) return "Serial transport is unavailable";
    // Once a write fails, automatic retries cannot assume which changes
    // reached the device. Require a new session and a fresh snapshot.
    if (r.uncertain) return "Check dials and split, then restart Satellite";
    std::string error;
    const bool reopening = !r.opened;
    if (reopening) {
        if (!r.transport->open(error)) { r.disconnect(); return error.empty() ? "Cannot open serial port" : error; }
        r.opened = true;
    }
    const auto end = Clock::now() + std::chrono::seconds(2);
    auto fail = [&]() { r.disconnect(); return error; };
    const auto rx = frequency_bytes(std::llround(plan.rx_dial_hz));
    const auto tx = plan.receive_only ? Bytes{} : frequency_bytes(std::llround(plan.tx_dial_hz));
    const std::uint8_t split = plan.receive_only ? 0 : 1;
    const std::uint8_t tx_mode = plan.tx_lsb ? 0 : 1;
    // CI-V may recall a different band mode. The high packed BCD digit
    // distinguishes this catalog's HF, VHF and UHF dials. Reassert and
    // read back the mode after a band change, retaining the initial snapshot.
    const bool setup = !r.configured || r.applied.split[0] != split ||
        r.applied.frequency[0].back() != rx.back() ||
        (split && (r.applied.mode[1][0] != tx_mode || r.applied.frequency[1].back() != tx.back()));
    const bool change_rx = setup || r.applied.frequency[0] != rx;
    const bool change_tx = split && (setup || r.applied.frequency[1] != tx);
    const bool power_transition = r.power.has_value() != (!plan.receive_only && plan.tx_power_watts.has_value()) ||
        (r.power && !tx.empty() && power_band(r.power->frequency) != power_band(tx));
    const bool change_power = r.power && wanted_power && r.power->applied != *wanted_power;
    const bool verify_power = r.power && !transmitting && (force_check || reopening);
    if (transmitting && (!r.configured || setup || power_transition || change_power))
        return "Return to RX before changing satellite mode, band or power";
    if (!r.configured) {
        if (!r.read_state(r.original, end, error)) return fail();
        r.applied = r.original;
    } else if (change_rx || change_tx || power_transition || change_power || verify_power || reopening || force_check || Clock::now() >= r.next_check) {
        // Check before the next write, including after a read fault. Never
        // adopt a front-panel change as the new session's initial state.
        if (!r.unchanged(end, error)) return fail();
    } else return {};
    r.next_check = Clock::now() + std::chrono::seconds(5);
    if (power_transition && r.power) {
        if (!r.restore_power(end, error)) return fail();
    } else if (verify_power || change_power) {
        Bytes value;
        if (!r.other_power(value, change_power ? &*wanted_power : nullptr, end, error)) return fail();
        if (change_power) r.power->applied = *wanted_power;
    }
    if (!change_rx && !change_tx && !power_transition && !change_power) return {};
    if (!transmitting && (setup || r.power || plan.tx_power_watts) && !r.receiving(end, error)) return fail();
    r.uncertain = true;
    if (setup) {
        // Use relative addressing without switching the operator's A/B
        // selection. Set the mode after changing bands.
        if (!r.set({0x0f, 0}, end, error) ||
            !r.set_vfo(0x25, 0, rx, end, error) || !r.set({0x26, 0, 1}, end, error)) return fail();
        if (split && (!r.set_vfo(0x25, 1, tx, end, error) ||
                      !r.set({0x26, 1, tx_mode}, end, error) || !r.set({0x0f, 1}, end, error))) return fail();
        Impl::State actual;
        if (!r.read_state(actual, end, error)) return fail();
        if (actual.split[0] != split || actual.frequency[0] != rx ||
            actual.mode[0][0] != 1 || actual.mode[0][1] ||
            (split && (actual.frequency[1] != tx || actual.mode[1][0] != tx_mode || actual.mode[1][1])) ||
            (!split && (actual.frequency[1] != r.applied.frequency[1] || actual.mode[1] != r.applied.mode[1]))) {
            error = "CI-V setup readback mismatch"; return fail();
        }
        r.applied = std::move(actual);
    } else {
        for (std::uint8_t vfo : {0, 1}) {
            if (!(vfo ? change_tx : change_rx)) continue;
            const auto& target = vfo ? tx : rx;
            Bytes actual;
            if (!r.set_vfo(0x25, vfo, target, end, error) ||
                !r.get({0x25, vfo}, actual, end, error)) return fail();
            if (actual != target) { error = "CI-V frequency readback mismatch"; return fail(); }
            r.applied.frequency[vfo] = target;
        }
    }
    if (!plan.receive_only && plan.tx_power_watts && !r.power) {
        Bytes before;
        if (!r.other_power(before, &*wanted_power, end, error)) return fail();
        r.power = Impl::Power{tx, std::move(before), *wanted_power};
    }
    r.configured = true;
    r.uncertain = false;
    return {};
}
}
