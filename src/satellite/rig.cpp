#include "datapump/satellite/rig.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/satellite/uplink.hpp"
#if defined(__linux__)
#include "../gui/local_access.hpp"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string_view>
#include <thread>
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
#if defined(__linux__)
#include <sys/file.h>
#endif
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
    bool disconnected() const noexcept override { return lost_; }
    bool open(std::string& error) override { return open(error, {}); }
    bool open(std::string& error, std::stop_token stop) override {
        if (stop.stop_requested()) { error = "Radio connection cancelled"; return false; }
        if (virtual_radio::active()) {
            error = "Physical IC-7100 is unavailable during virtual radio operation";
            return false;
        }
        lost_=false;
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
        constexpr int flags = O_RDWR | O_NOCTTY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC;
        fd_ = ::open(device_.c_str(), flags);
#if defined(__linux__)
        if (fd_ < 0 && (errno == EACCES || errno == EPERM)) {
            error = gui::local_access::radio_permission(device_, stop);
            if (!error.empty()) return false;
            if (stop.stop_requested()) { error = "Radio connection cancelled"; return false; }
            fd_ = ::open(device_.c_str(), flags);
        }
#endif
        if (fd_ < 0) {
            error = errno == EBUSY ? "IC-7100 serial port in use · release the other controller" :
                "Cannot open serial port";
            return false;
        }
        if (fstat(fd_, &after) != 0 || !S_ISCHR(after.st_mode) || before.st_rdev != after.st_rdev ||
            before.st_dev != after.st_dev || before.st_ino != after.st_ino) {
            close(); error = "Serial device changed"; return false;
        }
#if defined(__linux__)
        // Serialize competing opens before either side changes termios or
        // flushes another session's replies. Also block later opens by CAT
        // clients that do not cooperate with advisory file locking.
        if (::flock(fd_, LOCK_EX | LOCK_NB) != 0 || ioctl(fd_, TIOCEXCL) != 0) {
            close(); error = "Cannot take exclusive IC-7100 control · check other controllers"; return false;
        }
#endif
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
            if (n <= 0) { if(n<0)note_error(); return false; }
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
            if (n < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                note_error();return false;
            }
        }
        return false;
#endif
    }
private:
    std::string device_;
    bool lost_=false;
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
        if(!ok) {
            const auto error=GetLastError();
            if(error==ERROR_DEVICE_NOT_CONNECTED||error==ERROR_INVALID_HANDLE)lost_=true;
        }
        CloseHandle(op.hEvent);
        return ok != FALSE;
    }
#elif !defined(__EMSCRIPTEN__)
    int fd_ = -1;
    void note_error() noexcept {
        if(errno==EIO||errno==ENODEV||errno==ENXIO||errno==EBADF)lost_=true;
    }
    bool wait(short events, Deadline end) {
        if (fd_ < 0) return false;
        for (;;) {
            int ms = remaining_ms(end);
            if (!ms) return false;
            pollfd p{fd_, events, 0};
            const int n = poll(&p, 1, ms);
            if (n < 0 && errno == EINTR) continue;
            if(n<0)note_error();
            if(n>0&&(p.revents&(POLLHUP|POLLNVAL)))lost_=true;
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
    return ic7100_power_group(hz);
}
bool valid_tone(unsigned tenths) {
    // The 50 CTCSS frequencies in the IC-7100 full manual, section 4.
    static constexpr unsigned tones[]{
        670,693,719,744,770,797,825,854,885,915,948,974,1000,1035,1072,1109,1148,
        1188,1230,1273,1318,1365,1413,1462,1514,1567,1598,1622,1655,1679,1713,
        1738,1773,1799,1835,1862,1899,1928,1966,1995,2035,2065,2107,2181,2257,
        2291,2336,2418,2503,2541
    };
    return std::ranges::binary_search(tones, tenths);
}
}

struct Rig::Impl {
    explicit Impl(std::unique_ptr<CivTransport> t) : transport(std::move(t)) {}
    explicit Impl(std::string device)
        : device_name(std::move(device)),
          transport(device_name == virtual_radio::device_id ? nullptr :
                    std::make_unique<Serial>(device_name)),
          virtual_endpoint(device_name == virtual_radio::device_id ? virtual_radio::endpoint() : nullptr) {}
    ~Impl() { if (transport) transport->close(); }
    std::string device_name;
    std::unique_ptr<CivTransport> transport;
    std::shared_ptr<virtual_radio::Endpoint> virtual_endpoint;
    RigPlan virtual_plan{};
    struct State {
        std::array<Bytes,2> frequency, mode;
        Bytes split;
        bool operator==(const State&) const = default;
    };
    State original, applied;
    RigProfile profile = RigProfile::data;
    unsigned tone_tenths_hz = 0;
    bool wide_rx = false;
    bool if_output = false;
    bool track_tx_power = false, manual_tx_verified = false;
    struct Power { Bytes frequency, original, applied; };
    std::optional<Power> power;
    // 1A 03 belongs to the selected mode/filter. The 1A 05 connector
    // settings persist independently of VFO changes. Borrow them only
    // while the corresponding profile is selected.
    struct Setting { Bytes query, original, applied; };
    using Settings = std::vector<Setting>;
    Settings audio, rx_tones, tx_tones;

    bool opened = false, configured = false, uncertain = false, cat_keyed = false, manual_session = false, key_failed = false;
    bool receive_only = false;
    bool operator_ptt = false;
    bool snapshot_lost=false;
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
    bool read_state(State& state, Deadline end, std::string& error, bool initial_vfo = false) {
        for (std::uint8_t vfo : {0, 1}) {
            auto& f = state.frequency[vfo];
            if (!get({0x25, vfo}, f, end, error)) return false;
            // A blank IC-7100 memory can return FF for both the selected
            // frequency and mode. VFO mode is the non-destructive 07 command.
            // Only the first open may leave memory mode. Never interpret a
            // malformed frequency or a mid-session operator change as blank.
            if (initial_vfo && vfo == 0 && f == Bytes{0xff}) {
                Bytes mode;
                if (!get({0x26, 0}, mode, end, error)) return false;
                if (mode != Bytes{0xff}) {
                    error = "Invalid CI-V dial readback";
                    return false;
                }
                if (!receiving(end, error)) return false;
                uncertain = true;
                if (!set({0x07}, end, error) || !read_state(state, end, error)) return false;
                uncertain = false;
                return true;
            }
            if (f.size() != 5 || f[4] > 4 ||
                !std::all_of(f.begin(), f.end(), [](auto b) { return b < 0xa0 && (b & 15) <= 9; }) ||
                (f[4] == 0 && f[3] == 0 && f[2] == 0 && f[1] < 0x10)) {
                error = "Invalid CI-V dial readback"; return false;
            }
        }
        if (!get({0x0f}, state.split, end, error)) return false;
        // 0F also reports simplex (10), DUP- (11) and DUP+ (12) on
        // repeater channels. Preserve the precise operator setting.
        if (state.split.size() != 1 || (state.split[0] > 1 &&
            (state.split[0] < 0x10 || state.split[0] > 0x12))) {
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
        // A populated memory returns valid frequency and mode data too.
        // Validate the readbacks first, then leave memory mode and snapshot
        // the VFOs. No memory-write command is sent. This is initial-only,
        // so a front-panel change during a lease is never silently undone.
        if (initial_vfo) {
            if (!receiving(end, error)) return false;
            uncertain = true;
            if (!set({0x07}, end, error) || !read_state(state, end, error)) return false;
            uncertain = false;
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
    bool return_rx(bool manual, Deadline end, std::string& error) {
        manual_tx_verified=false;
        if(!cat_keyed&&!manual&&!manual_session)return true;
        if(!opened) {error="Cannot verify RX after USB control loss";return false;}
        const bool wait_for_operator=manual||manual_session;
        // RX commands are idempotent. Never issue another TX request here.
        for(int n=0;(wait_for_operator||n<3)&&Clock::now()<end;++n) {
            const auto attempt=std::min(end,Clock::now()+std::chrono::milliseconds(260));
            Bytes status;
            if(get({0x1c,0},status,attempt,error)&&status==Bytes{0}) {
                cat_keyed=manual_session=false;error.clear();return true;
            }
            if(n==0||!wait_for_operator) {
                std::string ignored;
                set({0x1c,0,0},std::min(end,Clock::now()+std::chrono::milliseconds(180)),ignored);
            }
            if(wait_for_operator)
                std::this_thread::sleep_until(std::min(end,Clock::now()+std::chrono::milliseconds(50)));
        }
        Bytes status;
        if(Clock::now()<end&&get({0x1c,0},status,end,error)&&status==Bytes{0}) {
            cat_keyed=manual_session=false;error.clear();return true;
        }
        uncertain=true;
        error="RX could not be confirmed. Release external PTT and check the radio.";
        return false;
    }
    bool write_setting(const Setting& setting, const Bytes& target, Deadline end, std::string& error) {
        auto command = setting.query;
        command.insert(command.end(), target.begin(), target.end());
        Bytes value;
        if (!set(std::move(command), end, error) || !get(setting.query, value, end, error)) return false;
        if (value != target) { error = "IC-7100 audio, tone or filter readback mismatch"; return false; }
        return true;
    }
    bool settings_unchanged(const Settings& settings, Deadline end, std::string& error) {
        for (const auto& setting : settings) {
            Bytes value;
            if (!get(setting.query, value, end, error)) return false;
            if (value != setting.applied) {
                error = "IC-7100 audio, tone or IF filter changed outside Satellite"; return false;
            }
        }
        return true;
    }
    bool audio_unchanged(Deadline end, std::string& error) {
        return settings_unchanged(audio, end, error) && settings_unchanged(rx_tones, end, error);
    }
    bool verify_tx_frequency(Deadline end, std::string& error) {
        // Firmware 1.10 also exposes the actual TX frequency independently
        // of the two relative VFO registers (important on repeater memories).
        Bytes dial;
        if (!get({0x1c,3},dial,end,error)) return false;
        const bool split = applied.split == Bytes{1};
        if (dial != applied.frequency[split ? 1 : 0]) {
            error = split ? "IC-7100 TX frequency disagrees with the split uplink" :
                "IC-7100 TX frequency disagrees with the simplex dial";
            return false;
        }
        return true;
    }
    bool restore_settings(Settings& settings, Deadline end, std::string& error) {
        // Undo a tone enable before restoring a previously selected, mutually
        // exclusive tone function on this VFO.
        for (auto it = settings.rbegin(); it != settings.rend(); ++it) {
            const auto& setting = *it;
            if (setting.original != setting.applied &&
                !write_setting(setting, setting.original, end, error)) return false;
        }
        settings.clear();
        return true;
    }
    bool restore_audio(Deadline end, std::string& error) {
        return restore_settings(rx_tones, end, error) && restore_settings(audio, end, error);
    }
    bool configure_tones(Settings& settings, unsigned tenths, bool squelch, Deadline end, std::string& error) {
        // IC-7100 command tables 16 42/43/4B and 1B 00/01. These settings
        // address the selected VFO. Clear other tone functions first.
        Settings next;
        const int enable = !tenths ? -1 : squelch ? 0x43 : 0x42;
        for (const std::uint8_t id : {0x42, 0x43, 0x4b}) {
            Bytes value;
            if (!get({0x16,id}, value, end, error)) return false;
            if (value != Bytes{0} && value != Bytes{1}) {
                error = "Invalid IC-7100 FM tone function"; return false;
            }
            next.push_back({{0x16,id}, value, {std::uint8_t(id == enable)}});
        }
        if (tenths) {
            const Bytes query{0x1b, std::uint8_t(squelch ? 1 : 0)};
            Bytes value;
            if (!get(query, value, end, error)) return false;
            // The leading 00 is optional. Retain the radio's representation.
            unsigned original = 0;
            for (const auto b : value) {
                if ((b >> 4) > 9 || (b & 15) > 9) { error = "Invalid IC-7100 tone BCD"; return false; }
                original = 100 * original + 10 * (b >> 4) + (b & 15);
            }
            if ((value.size() != 2 && !(value.size() == 3 && value.front() == 0)) || !valid_tone(original)) {
                error = "Invalid IC-7100 tone frequency"; return false;
            }
            Bytes target = value;
            for (auto i = target.rbegin(); i != target.rend(); ++i) {
                *i = std::uint8_t((tenths / 10 % 10) * 16 + tenths % 10);
                tenths /= 100;
            }
            next.push_back({query, value, target});
            const auto enabled = std::ranges::find_if(next, [enable](const Setting& s) {
                return s.query[0] == 0x16 && s.query[1] == enable;
            });
            std::rotate(enabled, enabled+1, next.end());
        }
        if (!receiving(end, error)) return false;
        for (const auto& setting : next)
            if (setting.original != setting.applied &&
                !write_setting(setting, setting.applied, end, error)) return false;
        if (!settings_unchanged(next, end, error)) return false;
        settings = std::move(next);
        return true;
    }
    bool configure_audio(bool split, const RigPlan& plan, Deadline end, std::string& error) {
        // IC-7100 advanced manual 20-5 / 20-7. USB-D and speech use
        // distinct modulation inputs. Preserve the calibrated USB drive.
        const auto requested = plan.profile;
        const bool tunnel = requested == RigProfile::tunnel_fm_data;
        const bool matrix_fm_data = requested == RigProfile::matrix_fm_data;
        const bool satellite_fm_data = tunnel || matrix_fm_data;
        const bool if_output = requested == RigProfile::tunnel_if ||
            (tunnel && plan.tunnel_echo_if) || plan.legacy_if_hz > 0;
        const bool data = requested == RigProfile::data || console_data(requested) || satellite_fm_data;
        const bool time = requested == RigProfile::time_usb || requested == RigProfile::time_am;
        const bool playback = !plan.receive_only && (split || console_data(requested));
        const bool ssb = !if_output && ((data && (!tunnel || plan.wide_rx)) ||
            requested == RigProfile::ssb_voice || requested == RigProfile::time_usb);
        Settings next;
        if (ssb) next.push_back({{0x1a,0x03}, {}, {}}); // selected SSB FIL1 IF width
        if (requested != RigProfile::quiet) next.insert(next.end(), {
            {{0x1a,0x05,0,0x83}, {}, {0}},         // USB audio regardless of squelch
            {{0x1a,0x05,0,0x84}, {}, {std::uint8_t(if_output ? 1 : 0)}}, // Pre-demodulator IF only for an IF receiver
            {{0x1a,0x05,0,std::uint8_t(if_output ? 0x86 : 0x85)}, {}, {}}, // active ACC/USB output level
            {{0x21,0x01}, {}, {0}},                // disable RIT, preserve its stored offset
        });
        if (data || time) {
            // USB-D can inherit speech processing. Prevent suppression
            // of narrow or intermittent signals before USB capture.
            // NB and manual notch are unavailable in FM (advanced manual
            // 5-8 / 5-10). Do not query/write inactive SSB-only controls.
            if ((!tunnel || plan.wide_rx) && !if_output) next.push_back({{0x16,0x22}, {}, {0}});
            next.insert(next.end(), {
            {{0x16,0x40}, {}, {0}},                // noise reduction
            {{0x16,0x41}, {}, {0}}                 // automatic notch
            });
            if ((!tunnel || plan.wide_rx) && !if_output) next.push_back({{0x16,0x48}, {}, {0}});
        }
        // A slow AGC preserves the modulation envelope of time codes.
        // Borrow the speed selection only, leaving its time constants intact.
        if (time) next.push_back({{0x16,0x12}, {}, {3}});
        // The owner also verifies physical PTT while receiving. A live
        // VOX setting makes that check fail even on a USB-D survey, so
        // save and restore it alongside the other borrowed settings.
        next.push_back({{0x16,0x46}, {}, {0}});
        if (playback) {
            if (data) {
                next.push_back({{0x1a,0x05,0,0x91}, {}, {3}}); // DATA MOD = USB
                next.push_back({{0x1a,0x05,0,0x89}, {}, {}});  // USB MOD level
            } else next.push_back({{0x1a,0x05,0,0x90}, {}, {0}}); // DATA OFF MOD = MIC
        }
        for (auto& setting : next) {
            auto& value = setting.original;
            if (!get(setting.query, value, end, error)) return false;
            const auto id = setting.query.back();
            if (id == 0x03) {
                if (value.size() != 1 || value[0] > 0x40 || (value[0] & 15) > 9) {
                    error = "Invalid IC-7100 IF bandwidth"; return false;
                }
                // CI-V 1A 03 uses BCD. Compact Matrix FM-D is budgeted
                // at 2.2 kHz. Other wide Matrix searches need 3.6 kHz.
                setting.applied = {matrix_fm_data ? std::uint8_t{0x26} :
                    std::max<std::uint8_t>(value[0], plan.wide_rx ? 0x40 : 0x34)};
            } else if (id == 0x85 || id == 0x86 || id == 0x89) {
                if (value.size() != 2 || value[0] > 2 || (value[1] >> 4) > 9 ||
                    (value[1] & 15) > 9 || (value[0] == 2 && value[1] > 0x55)) {
                    error = "Invalid IC-7100 USB audio level"; return false;
                }
                // USB MOD zero is safe for RX. Preserve it. Both the arming
                // check and the last keying check require nonzero drive.
                // USB output levels are BCD values. Preserve a configured
                // level, and supply the normal default only when the level
                // is actually zero. USB MOD itself remains untouched here.
                setting.applied = id != 0x89 && value == Bytes{0,0} ? Bytes{1,0x28} : value;
            } else if (id == 0x12) {
                if (value.size()!=1 || value[0]<1 || value[0]>3) {
                    error = "Invalid IC-7100 AGC speed"; return false;
                }
            } else if (value.size() != 1 || value[0] > (id == 0x90 || id == 0x91 ? 3 : 1)) {
                error = "Invalid IC-7100 USB or receive filter setting"; return false;
            }
        }
        if (!receiving(end, error)) return false;
        uncertain = true;
        for (const auto& setting : next)
            if (setting.original != setting.applied &&
                !write_setting(setting, setting.applied, end, error)) return false;
        audio = std::move(next);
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
    // Power and FM tones are accessed on the selected band / VFO. Verify
    // both VFOs on each exchange and never exchange while keyed.
    bool exchange_vfos(bool to_tx, Deadline end, std::string& error) {
        if (!receiving(end, error)) return false;
        uncertain = true;
        if (!set({0x07, 0xb0}, end, error)) return false;
        State swapped;
        auto expected = applied;
        if (to_tx) {
            std::swap(expected.frequency[0], expected.frequency[1]);
            std::swap(expected.mode[0], expected.mode[1]);
        }
        if (!read_state(swapped, end, error) || swapped != expected) {
            if (error.empty()) error = "CI-V VFO exchange mismatch";
            return false;
        }
        return true;
    }
    enum class ToneAction { configure, verify, restore };
    bool other_tones(ToneAction action, unsigned tone, Deadline end, std::string& error) {
        if (action != ToneAction::configure && tx_tones.empty()) return true;
        if (!exchange_vfos(true, end, error)) return false;
        bool ok;
        if (action == ToneAction::configure)
            ok = configure_tones(tx_tones, tone, false, end, error);
        else {
            ok = settings_unchanged(tx_tones, end, error);
            if (ok && action == ToneAction::restore) ok = restore_settings(tx_tones, end, error);
        }
        if (!exchange_vfos(false, end, error)) return false;
        uncertain = !ok;
        return ok;
    }
    bool write_power(const Bytes& target, Deadline end, std::string& error) {
        Bytes command{0x14, 0x0a}, actual;
        command.insert(command.end(), target.begin(), target.end());
        if (!set(std::move(command), end, error) || !get({0x14, 0x0a}, actual, end, error))
            return false;
        if (actual != target) { error = "CI-V power readback mismatch"; return false; }
        return true;
    }
    // During split TX never exchange VFOs. Require the actual uplink, the
    // last verified RF POWER value and live PTT immediately before writing.
    // If PTT drops or readback fails, the affected register is uncertain.
    bool active_tx_power(const Bytes& target, Deadline end, std::string& error) {
        const auto keyed = [&] {
            Bytes status;
            if (!get({0x1c, 0}, status, end, error)) return false;
            if (status != Bytes{1}) { error = "Cannot verify radio is in TX"; return false; }
            return true;
        };
        Bytes value, vox;
        if (!get({0x16, 0x46}, vox, end, error)) return false;
        if (vox != Bytes{0}) { error = "Disable VOX before satellite playback"; return false; }
        if (!keyed() || !verify_tx_frequency(end, error) || !get({0x14, 0x0a}, value, end, error))
            return false;
        if (value != power->applied) { error = "Radio power changed outside Satellite"; return false; }
        if (!keyed()) return false;
        uncertain = true;
        if (!write_power(target, end, error) || !keyed()) return false;
        uncertain = false;
        return true;
    }
    bool other_power(Bytes& value, const Bytes* target, Deadline end, std::string& error) {
        if (!exchange_vfos(true, end, error)) return false;
        const auto finish = [&](bool success, bool known_power) {
            const auto previous_error = error;
            if (!exchange_vfos(false, end, error)) return false;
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
            if (!write_power(*target, end, error)) return finish(false, false);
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
        if (!audio_unchanged(end, error) || !other_tones(ToneAction::restore, 0, end, error) ||
            !restore_power(end, error) || !restore_audio(end, error)) return false;
        if (original == applied) return true;
        if (applied.split[0]==1 && !set({0x0f, 0}, end, error)) return false;
        for (std::uint8_t vfo : {0, 1}) {
            // Never touch the other VFO during a receive-only session.
            if (original.frequency[vfo] == applied.frequency[vfo] &&
                original.mode[vfo] == applied.mode[vfo]) continue;
            if (!set_vfo(0x25, vfo, original.frequency[vfo], end, error) ||
                !set_vfo(0x26, vfo, original.mode[vfo], end, error)) return false;
        }
        if (original.split[0] && !set({0x0f, original.split[0]}, end, error)) return false;
        State final;
        if (!read_state(final, end, error)) return false;
        if (final != original) { error = "Radio restoration readback mismatch"; return false; }
        return true;
    }
};

Rig::Rig(std::string device) : impl_(std::make_unique<Impl>(std::move(device))) {}
Rig::Rig(std::unique_ptr<CivTransport> transport) : impl_(std::make_unique<Impl>(std::move(transport))) {}
bool Rig::previous_state_lost() const noexcept { return impl_->snapshot_lost; }
Rig::~Rig() {
    try { release(); } catch (...) {} // Impl still closes the local transport.
}

std::optional<unsigned> Rig::usb_mod_level() const {
    const auto& r=*impl_;
    if(r.device_name==virtual_radio::device_id)
        return r.configured&&r.virtual_endpoint&&virtual_radio::endpoint()==r.virtual_endpoint?
            std::optional<unsigned>{100}:std::nullopt;
    if(!r.configured||!r.opened||r.uncertain)return {};
    for(const auto& setting:r.audio) {
        if(setting.query.size()!=4||setting.query.back()!=0x89||setting.applied.size()!=2)continue;
        const auto& value=setting.applied; // Validated BCD in the split setup.
        return value[0]*100u+(value[1]>>4)*10u+(value[1]&15);
    }
    return {};
}

std::optional<unsigned> Rig::rf_power_level() const {
    const auto& r=*impl_;
    if(r.device_name==virtual_radio::device_id)
        return r.configured&&r.virtual_endpoint&&virtual_radio::endpoint()==r.virtual_endpoint?
            std::optional<unsigned>{100}:std::nullopt;
    if(!r.configured||!r.opened||r.uncertain||!r.power)return {};
    const auto& value=r.power->applied;
    if(value.size()!=2)return {};
    return value[0]*100u+(value[1]>>4)*10u+(value[1]&15);
}

std::string Rig::transmit_state(bool& active,bool manual) {
    auto& r=*impl_;
    active=false;
    if(r.device_name==virtual_radio::device_id) {
        if(!r.virtual_endpoint||virtual_radio::endpoint()!=r.virtual_endpoint||!r.configured)
            return "Virtual radio session is unavailable";
        active=r.virtual_endpoint->keyed();
        return {};
    }
    if(virtual_radio::active())return "Physical IC-7100 is unavailable during virtual radio operation";
    if(!r.opened||!r.configured||r.uncertain)return "Radio TX session is unavailable";
    if(manual)r.manual_session=true;
    r.manual_tx_verified=false;
    std::string error;
    const auto end=Clock::now()+std::chrono::milliseconds(650);
    Bytes vox,status;
    if(!r.get({0x16,0x46},vox,end,error)||!r.get({0x1c,0},status,end,error))return error;
    if(vox!=Bytes{0})return "Disable VOX before satellite playback";
    if(status!=Bytes{0}&&status!=Bytes{1})return "Invalid IC-7100 TX state";
    active=status[0]==1;
    r.manual_tx_verified=manual&&active;
    return {};
}

std::string Rig::key_transmit(const std::function<bool()>& authorized) {
    auto& r=*impl_;
    if(r.device_name==virtual_radio::device_id) {
        if(!r.virtual_endpoint||virtual_radio::endpoint()!=r.virtual_endpoint||!r.configured)
            return "Virtual radio session is unavailable";
        if(r.receive_only)return "Receive-only radio session cannot transmit";
        if(r.operator_ptt)return "Operator-controlled split requires manual PTT";
        const bool data=r.profile==RigProfile::data||r.profile==RigProfile::tunnel_fm_data||
                        r.profile==RigProfile::matrix_fm_data||console_data(r.profile);
        if(!data)return "Virtual radio profile does not allow data transmission";
        if(authorized&&!authorized())return "Virtual transmission cancelled before keying";
        try { r.virtual_endpoint->key(true); }
        catch(const std::exception& error) {return error.what();}
        catch(...) {return "Virtual radio rejected the transmit request";}
        if(r.virtual_endpoint->keyed())return {};
        r.virtual_endpoint->key(false);
        return "Virtual radio did not confirm TX";
    }
    if(virtual_radio::active())return "Physical IC-7100 is unavailable during virtual radio operation";
    if(r.receive_only)return "Receive-only radio session cannot transmit";
    if(r.operator_ptt)return "Operator-controlled split requires manual PTT";
    const bool split=(r.profile==RigProfile::data||r.profile==RigProfile::tunnel_fm_data||
                      r.profile==RigProfile::matrix_fm_data)&&
        r.applied.split==Bytes{1}&&r.power;
    // Console IF reserves the second VFO for the verified original DATA
    // dial. Neither fixed-dial path authorizes satellite power control.
    const bool console=console_data(r.profile)&&!r.power&&
        (r.if_output?r.applied.split==Bytes{1}:
            (r.applied.split==Bytes{0}||r.applied.split==Bytes{0x10}));
    if((!split&&!console)||!r.opened||!r.configured||r.uncertain||r.cat_keyed||r.key_failed)
        return "No verified data transmission is ready for CI-V PTT";
    if(!usb_mod_level().value_or(0))return "IC-7100 USB MOD level is muted";
    std::string error;
    const auto end=Clock::now()+std::chrono::seconds(2);
    Bytes vox;
    if(!r.unchanged(end,error)||!r.receiving(end,error)||!r.audio_unchanged(end,error)||
       !r.verify_tx_frequency(end,error)||!r.get({0x16,0x46},vox,end,error))return error;
    if(vox!=Bytes{0})return "Disable VOX before satellite playback";
    Bytes power;
    if(split&&!r.other_power(power,nullptr,end,error))return error;
    if(authorized&&!authorized())return "Satellite transmission cancelled before PTT";
    // The write may key the transmitter even if its acknowledgement is lost.
    // Own cleanup before sending it and never repeat an uncertain TX request.
    r.cat_keyed=true;r.key_failed=true;
    if(r.set({0x1c,0,1},end,error)) {
        Bytes status;
        if(r.get({0x1c,0},status,end,error)&&status==Bytes{1}) {
            r.key_failed=false;return {};
        }
        if(error.empty())error="IC-7100 did not confirm TX";
    }
    const auto cause=error;
    std::string cleanup;
    r.return_rx(false,Clock::now()+std::chrono::seconds(1),cleanup);
    return cause+(cleanup.empty()?"":" · "+cleanup);
}

std::string Rig::key_virtual_operator(const std::function<bool()>& authorized) {
    auto& r=*impl_;
    if(r.device_name!=virtual_radio::device_id||!r.virtual_endpoint||
       virtual_radio::endpoint()!=r.virtual_endpoint||!r.configured)
        return "Virtual operator PTT is unavailable";
    const bool data=r.profile==RigProfile::data||console_data(r.profile);
    if(!data||r.receive_only)
        return "Virtual operator PTT requires a transmit-capable data plan";
    if(authorized&&!authorized())return "Virtual transmission cancelled before PTT";
    try {r.virtual_endpoint->key(true);}
    catch(const std::exception& error) {
        try {r.virtual_endpoint->key(false);} catch(...) {}
        return error.what();
    } catch(...) {
        try {r.virtual_endpoint->key(false);} catch(...) {}
        return "Virtual radio rejected the operator PTT request";
    }
    if(r.virtual_endpoint->keyed())return {};
    r.virtual_endpoint->key(false);
    return "Virtual radio did not confirm operator PTT";
}

std::string Rig::finish_transmit(bool manual) {
    std::string error;
    auto& r=*impl_;
    if(r.device_name==virtual_radio::device_id) {
        if(r.virtual_endpoint)r.virtual_endpoint->key(false);
        return {};
    }
    const bool external=manual||r.manual_session;
    if(!r.return_rx(manual,Clock::now()+std::chrono::seconds(external?2:1),error)&&!r.cat_keyed)
        r.manual_session=false;
    return error;
}

TransmitMeters Rig::transmit_meters(std::chrono::milliseconds budget,bool extended) {
    auto& r=*impl_;
    TransmitMeters result;
    if(r.device_name==virtual_radio::device_id)return result;
    if(virtual_radio::active())return result;
    if(!r.opened||!r.configured||r.uncertain||budget.count()<=0)return result;
    const auto end=Clock::now()+std::min(budget,std::chrono::milliseconds(100));
    const auto read=[&](std::uint8_t meter)->std::optional<unsigned> {
        if(Clock::now()>=end)return {};
        Bytes value;std::string ignored;
        if(!r.get({0x15,meter},value,end,ignored)||value.size()!=2||
           value[0]>2||(value[1]>>4)>9||(value[1]&15)>9)return {};
        const auto number=100u*value[0]+10u*(value[1]>>4)+(value[1]&15);
        return number<=255?std::optional<unsigned>{number}:std::nullopt;
    };
    try {
        result.forward=read(0x11);
        result.alc=read(0x13);
        // The 19,200 baud IC-7100 typically takes about 20 ms per query.
        // Leave room for the reply, with the same absolute deadline for all
        // four readings. Prefer Vd if only one more exchange is plausible.
        if(extended) {
            constexpr auto room=std::chrono::milliseconds(25);
            if(end-Clock::now()>=room)result.vd=read(0x15);
            if(end-Clock::now()>=room)result.swr=read(0x12);
        }
    } catch(...) {} // Diagnostics must not change the transmitter lifecycle.
    return result;
}

std::string Rig::release(bool restore) {
    auto& r = *impl_;
    if(r.device_name==virtual_radio::device_id) {
        if(r.virtual_endpoint)r.virtual_endpoint->key(false);
        r.configured=r.opened=false;
        r.power.reset();r.audio.clear();r.rx_tones.clear();r.tx_tones.clear();
        r.manual_session=r.key_failed=false;r.snapshot_lost=false;
        return {};
    }
    std::string error;
    if(!r.return_rx(false,Clock::now()+std::chrono::seconds(r.manual_session?2:1),error))restore=false;
    if (restore) {
        if (r.uncertain || (r.configured && !r.opened))
            error = "Radio state unknown, verify dials and split";
        else if (r.configured)
            r.restore(Clock::now() + std::chrono::seconds(r.tx_tones.empty() ? 2 : 4), error);
    }
    r.disconnect();
    r.configured = r.uncertain = false;
    r.power.reset();
    r.audio.clear();
    r.rx_tones.clear();
    r.tx_tones.clear();
    r.manual_session=false;
    r.key_failed=false;
    r.snapshot_lost=false;
    return error;
}

std::string Rig::check_receive() {
    auto& r = *impl_;
    if (virtual_radio::active() || !r.transport || r.opened || r.configured || r.uncertain)
        return "Check requires an idle physical IC-7100";
    std::string error;
    if (!r.transport->open(error)) return error.empty() ? "Cannot open serial port" : error;
    r.receiving(Clock::now() + std::chrono::seconds(2), error);
    r.disconnect();
    return error;
}

std::string Rig::tune(RigPlan plan, bool force_check, bool transmitting, std::stop_token open_stop) {
    const bool quiet = plan.profile == RigProfile::quiet;
    const bool tunnel = plan.profile == RigProfile::tunnel_fm_data;
    const bool matrix_fm_data = plan.profile == RigProfile::matrix_fm_data;
    const bool tunnel_if = plan.profile == RigProfile::tunnel_if;
    const bool tunnel_echo_if = plan.tunnel_echo_if;
    const bool legacy_if = plan.legacy_if_hz != 0;
    const bool console = console_profile(plan.profile);
    const bool simplex_data = console_data(plan.profile);
    const bool fm = tunnel || matrix_fm_data || tunnel_if || quiet ||
        plan.profile == RigProfile::fm_voice || plan.profile == RigProfile::console_fm;
    const bool am = plan.profile == RigProfile::console_am || plan.profile == RigProfile::time_am;
    const bool rx_data = plan.profile == RigProfile::time_usb;
    const bool data = tunnel || matrix_fm_data || plan.profile == RigProfile::data || simplex_data;
    if (plan.track_tx_power && (plan.profile != RigProfile::data || plan.receive_only ||
        plan.operator_ptt || !plan.tx_power_watts))
        return "Power tracking requires a controlled satellite DATA uplink";
    if (!data && !rx_data && !fm && !am && plan.profile != RigProfile::ssb_voice) return "Unknown IC-7100 profile";
    if (tunnel_if && (!plan.receive_only || plan.tx_dial_hz != 0 || plan.tx_power_watts))
        return "IC-7100 12 kHz IF is receive-only";
    if (tunnel_echo_if && (!tunnel || plan.receive_only || plan.operator_ptt || plan.wide_rx ||
        plan.tone_tenths_hz || plan.legacy_if_hz || !plan.tx_power_watts ||
        !std::isfinite(*plan.tx_power_watts) || *plan.tx_power_watts <= 0))
        return "Tunnel echo IF requires a powered, controlled FM-D split";
    if (!plan.valid_if_owner() || (legacy_if && ((plan.profile != RigProfile::data && !simplex_data) ||
        !civ_dial_hz(plan.legacy_if_hz))))
        return "IC-7100 IF requires a valid controlled DATA plan";
    if (matrix_fm_data && (plan.receive_only || !plan.wide_rx || plan.tone_tenths_hz != 670 ||
        plan.tx_lsb || plan.operator_ptt || !plan.tx_power_watts ||
        !std::isfinite(*plan.tx_power_watts) || *plan.tx_power_watts <= 0))
        return "Matrix FM satellite requires a split USB-D receive, FM-D transmit and access tone";
    if (plan.wide_rx && plan.profile != RigProfile::data && plan.profile != RigProfile::tunnel_fm_data &&
        plan.profile != RigProfile::matrix_fm_data)
        return "Wide RX requires satellite USB-D";
    if (console && (plan.tx_power_watts || plan.tone_tenths_hz ||
        (simplex_data ? plan.tx_lsb != (plan.profile == RigProfile::console_lsb) ||
                        (plan.receive_only ? plan.tx_dial_hz != 0 :
                         std::round(plan.rx_dial_hz) != std::round(plan.tx_dial_hz))
                      : !plan.receive_only || plan.tx_dial_hz != 0)))
        return "Invalid Console simplex plan";
    if (quiet) {
        plan.receive_only = true;
        if (!plan.tone_tenths_hz) plan.tone_tenths_hz = 2541;
    }
    if (plan.tone_tenths_hz && (!fm || !valid_tone(plan.tone_tenths_hz)))
        return "Invalid IC-7100 FM tone";
    if (!data && transmitting) return "Return to RX before retuning voice or parking";
    if (!civ_dial_hz(plan.rx_dial_hz) ||
        (!plan.receive_only && !civ_dial_hz(plan.tx_dial_hz)))
        return "Invalid radio dial frequency";
    std::optional<Bytes> wanted_power;
    if (!plan.receive_only && plan.tx_power_watts) {
        if (!std::isfinite(*plan.tx_power_watts) || *plan.tx_power_watts <= 0 ||
            *plan.tx_power_watts > ic7100_power_scale_watts(plan.tx_dial_hz))
            return "Invalid IC-7100 satellite output for this dial";
        const auto percent = ic7100_power_percent(plan.tx_dial_hz, *plan.tx_power_watts);
        if (percent < 1) return "Invalid IC-7100 RF POWER setting";
        const auto raw = (unsigned(percent) * 255 + 50) / 100;
        wanted_power = Bytes{std::uint8_t(raw / 100), std::uint8_t((raw / 10 % 10) * 16 + raw % 10)};
    }
    auto& r = *impl_;
    if(r.device_name==virtual_radio::device_id) {
        if(!r.virtual_endpoint||virtual_radio::endpoint()!=r.virtual_endpoint)
            return "Virtual radio endpoint changed or is unavailable";
        if(r.uncertain)return "Virtual radio session is unavailable";
        try { r.virtual_endpoint->tune(plan); }
        catch(const std::exception& error) {return error.what();}
        catch(...) {return "Virtual radio rejected the tuning plan";}
        r.virtual_plan=plan;
        r.profile=plan.profile;
        r.receive_only=plan.receive_only;
        r.operator_ptt=plan.operator_ptt;
        r.configured=r.opened=true;
        return {};
    }
    if(virtual_radio::active())return "Physical IC-7100 is unavailable during virtual radio operation";
    if (!r.transport) return "Serial transport is unavailable";
    // Once a write fails, automatic retries cannot assume which changes
    // reached the device. Require a new session and a fresh snapshot.
    if (r.uncertain) return "Check dials and split, then restart Satellite";
    std::string error;
    const bool reopening = !r.opened;
    if (reopening) {
        if (!r.transport->open(error, open_stop)) { r.disconnect(); return error.empty() ? "Cannot open serial port" : error; }
        if (open_stop.stop_requested()) { r.disconnect(); return "Radio connection cancelled"; }
        r.opened = true;
    }
    auto fail = [&]() {
        if(r.cat_keyed||r.manual_session) {
            const auto cause=error;
            std::string cleanup;
            r.return_rx(false,Clock::now()+std::chrono::seconds(1),cleanup);
            error=cause+(cleanup.empty()?"":" · "+cleanup);
        }
        // A lost read-only connection invalidates the old snapshot. Do not
        // restore it after reopening: the radio may have rebooted, and the
        // operator may have changed its settings. A write in progress leaves
        // uncertain set and must retain the existing fail-closed behavior.
        const bool fresh=plan.receive_only&&!transmitting&&r.configured&&
            !r.uncertain&&!r.cat_keyed&&!r.manual_session&&!r.key_failed&&
            r.transport->disconnected();
        r.disconnect();
        if(fresh) {
            r.snapshot_lost=true;
            r.configured=false;
            r.power.reset();
            r.audio.clear();
            r.rx_tones.clear();
            r.tx_tones.clear();
            error+=" · radio disconnected. Previous settings cannot be restored. Checking fresh state on reconnect";
        }
        return error;
    };
    const auto rx = frequency_bytes(std::llround(legacy_if ? plan.legacy_if_hz : plan.rx_dial_hz));
    const auto tx = plan.receive_only ? Bytes{} : frequency_bytes(std::llround(plan.tx_dial_hz));
    const std::uint8_t split = plan.receive_only || (console && !legacy_if) ? 0 : 1;
    const bool if_output = tunnel_if || legacy_if || (tunnel && tunnel_echo_if);
    const Bytes rx_mode{std::uint8_t(if_output ? 5 : plan.wide_rx ? 1 : fm ? 5 : am ? 2 : plan.profile == RigProfile::console_lsb ? 0 : 1),
                        std::uint8_t(!if_output && (data || rx_data)), 1};
    // FM-D FIL2 requests narrow deviation for the compact Matrix exciter.
    const Bytes tx_mode{std::uint8_t(fm ? 5 : plan.tx_lsb ? 0 : 1), std::uint8_t(data),
                        std::uint8_t(matrix_fm_data ? 2 : 1)};
    // A change of power group can recall a different radio mode.
    // Reassert and verify the mode on that transition. Doppler crossing
    // a decimal digit boundary in the same group needs only a dial update.
    const auto split_matches=[&](std::uint8_t value) {
        return value==split || (!split && value==0x10);
    };
    const bool setup = !r.configured || r.profile != plan.profile || r.receive_only != plan.receive_only ||
        r.operator_ptt != plan.operator_ptt ||
        r.tone_tenths_hz != plan.tone_tenths_hz || r.wide_rx != plan.wide_rx || r.if_output != if_output ||
        !split_matches(r.applied.split[0]) ||
        power_band(r.applied.frequency[0]) != power_band(rx) ||
        (split && (r.applied.mode[1] != tx_mode || power_band(r.applied.frequency[1]) != power_band(tx)));
    // FM split setup can require over 100 transactions at 19200 baud,
    // including changing and verifying the tone and power on the TX VFO.
    // Leave the ordinary Doppler tracking deadline unchanged.
    const bool fm_change = setup && ((fm && split) || !r.tx_tones.empty());
    const auto end = Clock::now() + std::chrono::seconds(fm_change ? 4 : 2);
    const bool change_rx = setup || r.applied.frequency[0] != rx;
    const bool change_tx = split && (setup || r.applied.frequency[1] != tx);
    const bool power_transition = r.power.has_value() != (!plan.receive_only && plan.tx_power_watts.has_value()) ||
        (r.power && !tx.empty() && power_band(r.power->frequency) != power_band(tx));
    const bool change_power = r.power && wanted_power && r.power->applied != *wanted_power;
    const bool tracking_change = r.track_tx_power != plan.track_tx_power;
    const bool verify_power = r.power && !transmitting && (force_check || reopening || tracking_change);
    const bool track_keyed = plan.track_tx_power && !tracking_change && !reopening && !r.key_failed &&
        (r.cat_keyed || (r.manual_session && r.manual_tx_verified));
    if (transmitting && (!r.configured || setup || power_transition || tracking_change ||
        (change_power && !track_keyed) || (console && change_rx)))
        return "Return to RX before changing satellite mode, band or power";
    const bool check_audio = setup || force_check || reopening || Clock::now() >= r.next_check;
    if (!r.configured) {
        // Take the VFO snapshot after leaving a channel. Command 07 has
        // no memory-write payload and retains the selected A/B VFO.
        if (!data || console || tunnel || matrix_fm_data) {
            if (!r.receiving(end, error)) return fail();
            r.uncertain = true;
            if (!r.set({0x07}, end, error)) return fail();
        }
        if (!r.read_state(r.original, end, error,
                          data && !console && !tunnel && !matrix_fm_data && reopening && !transmitting)) return fail();
        r.uncertain = false;
        r.applied = r.original;
    } else if (change_rx || change_tx || power_transition || change_power ||
               verify_power || check_audio) {
        // Check before the next write, including after a read fault. Never
        // adopt a front-panel change as the new session's initial state.
        if (!r.unchanged(end, error) || (check_audio && !r.audio_unchanged(end, error))) return fail();
    } else return {};
    // Fast Doppler retunes must not keep postponing USB and filter checks.
    if (check_audio) r.next_check = Clock::now() + std::chrono::seconds(5);
    if (!r.tx_tones.empty() && (setup || force_check || reopening) &&
        !r.other_tones(setup ? Impl::ToneAction::restore : Impl::ToneAction::verify, 0, end, error))
        return fail();
    if (power_transition && r.power) {
        if (!r.restore_power(end, error)) return fail();
    } else if (verify_power || change_power) {
        Bytes value;
        if (transmitting) {
            if (!r.active_tx_power(*wanted_power, end, error)) return fail();
        } else if (!r.other_power(value, change_power ? &*wanted_power : nullptr, end, error)) return fail();
        if (change_power) r.power->applied = *wanted_power;
    }
    r.track_tx_power = plan.track_tx_power;
    if (!change_rx && !change_tx && !power_transition && !change_power) {
        if (!transmitting && ((split && (force_check || reopening)) || (simplex_data && !plan.receive_only && force_check)) &&
            !r.verify_tx_frequency(end, error)) return fail();
        return {};
    }
    if (!transmitting && (!data || console || setup || r.power || plan.tx_power_watts) && !r.receiving(end, error))
        return fail();
    r.uncertain = true;
    if (setup) {
        // Use relative addressing without switching the operator's A/B
        // selection. Set the mode after changing bands.
        if (!r.restore_audio(end, error) || !r.set({0x0f, 0}, end, error) ||
            (r.applied.split[0]>=0x11 && !r.set({0x0f, 0x10}, end, error)) ||
            !r.set_vfo(0x25, 0, rx, end, error) || !r.set_vfo(0x26, 0, rx_mode, end, error)) return fail();
        if (split && (!r.set_vfo(0x25, 1, tx, end, error) ||
                      !r.set_vfo(0x26, 1, tx_mode, end, error) || !r.set({0x0f, 1}, end, error))) return fail();
        Impl::State actual;
        if (!r.read_state(actual, end, error)) return fail();
        if (!split_matches(actual.split[0]) || actual.frequency[0] != rx ||
            actual.mode[0] != rx_mode ||
            (split && (actual.frequency[1] != tx || actual.mode[1] != tx_mode)) ||
            (!split && (actual.frequency[1] != r.applied.frequency[1] || actual.mode[1] != r.applied.mode[1]))) {
            error = "CI-V setup readback mismatch"; return fail();
        }
        r.applied = std::move(actual);
        // A rejected query or muted drive can be detected with no audio
        // writes. In that case we still own an exactly verified dial state
        // and can immediately undo the retune. Never guess after a write.
        r.uncertain = false;
        if (!r.configure_audio(split, plan, end, error)) {
            std::string rollback;
            if (!r.uncertain && r.restore(Clock::now()+std::chrono::seconds(2), rollback)) {
                r.configured = false;
            } else {
                r.uncertain = true;
                error += " · check dials, split, USB audio and FIL1";
            }
            return fail();
        }
        if (fm) {
            // Matrix FM DATA receives in SSB on VFO A. Its access tone belongs
            // only on the FM-D uplink VFO B; do not issue FM tone commands
            // against the selected SSB receive VFO.
            if (!matrix_fm_data &&
                !r.configure_tones(r.rx_tones, quiet ? plan.tone_tenths_hz : 0, quiet, end, error))
                return fail();
            if (split && (!r.other_tones(Impl::ToneAction::configure, plan.tone_tenths_hz, end, error) ||
                          !r.audio_unchanged(end, error))) {
                r.uncertain = true;
                return fail();
            }
        }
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
        if (!r.other_power(before, wanted_power?&*wanted_power:nullptr, end, error)) return fail();
        r.power = Impl::Power{tx, std::move(before), *wanted_power};
    }
    r.configured = true;
    r.profile = plan.profile;
    r.receive_only = plan.receive_only;
    r.operator_ptt = plan.operator_ptt;
    r.tone_tenths_hz = plan.tone_tenths_hz;
    r.wide_rx = plan.wide_rx;
    r.if_output = if_output;
    r.uncertain = false;
    if (!transmitting && ((split && (setup || force_check || reopening)) || (simplex_data && !plan.receive_only && force_check)) &&
        !r.verify_tx_frequency(end, error)) {
        std::string rollback;
        if (r.restore(Clock::now()+std::chrono::seconds(r.tx_tones.empty() ? 2 : 4), rollback)) r.configured = false;
        else { r.uncertain = true; error += " · verify radio settings"; }
        return fail();
    }
    return {};
}
}
