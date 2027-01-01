#include <sys/ioctl.h>
#include <memory>
#include "fixture_satellite_radio.hpp"

#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <poll.h>
#include <pty.h>
#include <span>
#include <sstream>
#include <string>
#include <unistd.h>

namespace {
using Bytes = datapump::satellite::fixture::FakeRadio::Bytes;
volatile std::sig_atomic_t stopping = 0;
void stop_handler(int) { stopping = 1; }

double host_utc() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
std::string hex(std::span<const std::uint8_t> bytes) {
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i) out << ' ';
        out << std::setw(2) << unsigned(bytes[i]);
    }
    return out.str();
}
std::uint64_t frequency(const Bytes& bytes) {
    if (bytes.size() != 5) throw std::runtime_error("invalid fixture frequency width");
    std::uint64_t value = 0, scale = 1;
    for (auto b : bytes) {
        if ((b & 15) > 9 || (b >> 4) > 9) throw std::runtime_error("invalid frequency BCD");
        value += ((b & 15) + 10 * (b >> 4)) * scale;
        scale *= 100;
    }
    return value;
}
bool denied(const Bytes& c) {
    // This adapter never forwards a PTT write, including an unkey write.
    // CI-V's frequency-for-TX read (1c 03) and inactive VFO registers are
    // still required by the ordinary controller's snapshot/readback.
    return (c.size() > 2 && c[0] == 0x1c && c[1] == 0) ||
           (c.size() >= 3 && c[0] == 0x16 && c[1] == 0x46 && c[2] != 0);
}
bool valid_command(const Bytes& c) {
    if (c == Bytes{0x1c,0} || c == Bytes{0x1c,3} || c == Bytes{0x21,1} ||
        c == Bytes{0x1a,3} || c == Bytes{0x0f} || c == Bytes{7} || c == Bytes{7,0xb0}) return true;
    if (c.size() == 2 && c[0] == 0x15 &&
        (c[1] == 0x11 || c[1] == 0x12 || c[1] == 0x13 || c[1] == 0x15)) return true;
    if ((c.size() == 2 || c.size() == 3) && c[0] == 0x16 &&
        (c[1] == 0x46 || c[1] == 0x42 || c[1] == 0x43 || c[1] == 0x4b ||
         c[1] == 0x12 || c[1] == 0x22 || c[1] == 0x40 || c[1] == 0x41 || c[1] == 0x48)) return true;
    if ((c.size() == 2 || c.size() == 5) && c[0] == 0x1b && c[1] <= 1) return true;
    if (c.size() == 3 && c[0] == 0x1a && c[1] == 3 &&
        (c[2] == 0x40 || c[2] == 0x34 || c[2] == 0x26)) return true;
    if (c.size() == 4 && c[0] == 0x1a && c[1] == 5) return true;
    if (c.size() == 5 && c[0] == 0x1a && c[1] == 5 && c[2] == 0 &&
        c[3] == 0x84 && c[4] <= 1) return true;
    if (c.size() == 2 && c[0] == 0x0f) return true;
    if ((c.size() == 2 || c.size() == 4) && c[0] == 0x14 && c[1] == 0x0a) return true;
    if (c.size() >= 2 && c[1] <= 1 && c[0] == 0x25 && (c.size() == 2 || c.size() == 7)) return true;
    if (c.size() >= 2 && c[1] <= 1 && c[0] == 0x26 &&
        (c.size() == 2 || c.size() == 3 || c.size() == 5)) return true;
    return false;
}
bool write_all(int fd, std::span<const std::uint8_t> bytes) {
    std::size_t done = 0;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (!stopping && done < bytes.size()) {
        const auto n = ::write(fd, bytes.data() + done, bytes.size() - done);
        if (n > 0) done += std::size_t(n);
        else if (n < 0 && errno == EINTR) continue;
        else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && std::chrono::steady_clock::now() < end) {
            pollfd ready{fd,POLLOUT,0};
            ::poll(&ready,1,20);
        } else return false;
    }
    return done == bytes.size();
}
struct Descriptor {
    int fd = -1;
    ~Descriptor() { if (fd >= 0) ::close(fd); }
};
}

int main() {
    try {
        std::signal(SIGTERM,stop_handler);
        std::signal(SIGINT,stop_handler);
        std::signal(SIGPIPE,SIG_IGN);
        std::ofstream log("civ.log",std::ios::app), dial("dial.tsv",std::ios::app);
        if (!log || !dial) throw std::runtime_error("cannot create adapter logs");
        log << std::fixed << std::setprecision(9);
        dial << std::fixed << std::setprecision(9);
        Descriptor master, slave;
        char name[256]{};
        if (::openpty(&master.fd,&slave.fd,name,nullptr,nullptr) != 0)
            throw std::runtime_error(std::string("openpty failed ") + std::strerror(errno));
        const auto flags = ::fcntl(master.fd,F_GETFL,0);
        if (flags < 0 || ::fcntl(master.fd,F_SETFL,flags | O_NONBLOCK) != 0)
            throw std::runtime_error("cannot configure fresh PTY master");
        std::ofstream path("slave.txt",std::ios::trunc);
        if (!(path << name << '\n') || !(path.flush())) throw std::runtime_error("cannot save fresh slave path");
        std::cout << name << std::endl;
        log << host_utc() << " START slave=" << name << " receive_only=1 real_host_utc=1\n" << std::flush;
        auto radio = std::make_shared<datapump::satellite::fixture::FakeRadio>();
        datapump::satellite::fixture::LocalRadio transport(radio);
        std::string error;
        if (!transport.open(error)) throw std::runtime_error(error);
        Bytes frame;
        unsigned rejected_tx = 0;
        auto transact = [&](const Bytes& packet) {
            if (packet.size() < 6 || packet[0] != 0xfe || packet[1] != 0xfe ||
                packet[2] != 0x88 || packet[3] != 0xe0 || packet.back() != 0xfd) {
                log << host_utc() << " INVALID_FRAME " << hex(packet) << '\n' << std::flush;
                return;
            }
            const Bytes command(packet.begin()+4,packet.end()-1);
            log << host_utc() << " RX " << hex(command) << '\n' << std::flush;
            Bytes response{0xfe,0xfe,0xe0,0x88,0xfa,0xfd};
            if (denied(command)) {
                ++rejected_tx;
                log << host_utc() << " REJECT_TX " << hex(command) << '\n' << std::flush;
                std::cerr << "Receive-only adapter rejected TX/keying command " << hex(command) << '\n';
            } else if (!valid_command(command)) {
                log << host_utc() << " UNSUPPORTED " << hex(command) << '\n' << std::flush;
            } else {
                const auto before = frequency(radio->frequency[0]);
                const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                try {
                    if (!transport.write(packet,until)) throw std::runtime_error("fixture rejected frame");
                    response.clear();
                    std::uint8_t byte = 0;
                    while (transport.read(byte,until)) response.push_back(byte);
                    if (radio->keyed || radio->key_entered) throw std::runtime_error("receive-only invariant failed");
                    const auto after = frequency(radio->frequency[0]);
                    if (after != before) dial << host_utc() << '\t' << after << '\n' << std::flush;
                    // Keep the production fixture's diagnostic command storage bounded.
                    radio->commands.clear();
                    if ((command[0] == 0x25 && command.size() > 2) || command == Bytes{7,0xb0} ||
                        command[0] == 0x26 || command[0] == 0x1a) {
                        log << host_utc() << " STATE rx_hz=" << after << " other_hz=" << frequency(radio->frequency[1])
                            << " mode=" << hex(radio->mode[0]) << " usb_if_output=" << unsigned(radio->if_output)
                            << " filter_width=" << unsigned(radio->filter_width) << " split=" << unsigned(radio->split)
                            << " keyed=" << unsigned(radio->keyed) << '\n' << std::flush;
                    }
                } catch (const std::exception& e) {
                    transport.close();
                    response = {0xfe,0xfe,0xe0,0x88,0xfa,0xfd};
                    log << host_utc() << " FIXTURE_ERROR " << e.what() << '\n' << std::flush;
                    if (radio->keyed || radio->key_entered) throw;
                }
            }
            log << host_utc() << " TX " << hex(response) << '\n' << std::flush;
            if (!write_all(master.fd,response)) log << host_utc() << " REPLY_NOT_DELIVERED\n" << std::flush;
        };
        while (!stopping) {
            if (::ioctl(slave.fd,TIOCNXCL) != 0) throw std::runtime_error("fixture tty reset failed");
            pollfd ready{master.fd,POLLIN,0};
            const int polled = ::poll(&ready,1,20);
            if (polled < 0) { if (errno == EINTR) continue; throw std::runtime_error("PTY poll failed"); }
            if (!polled) continue;
            std::uint8_t input[512];
            const auto n = ::read(master.fd,input,sizeof(input));
            if (n < 0) {
                if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
                if (errno == EIO) { ::poll(nullptr,0,20); continue; } // Slave has not been opened yet.
                throw std::runtime_error(std::string("PTY read failed ") + std::strerror(errno));
            }
            if (!n) { ::poll(nullptr,0,20); continue; }
            for (ssize_t i = 0; i < n; ++i) {
                const auto byte = input[i];
                if (frame.empty()) { if (byte == 0xfe) frame.push_back(byte); continue; }
                if (frame.size() == 1 && byte != 0xfe) { frame.clear(); continue; }
                frame.push_back(byte);
                if (frame.size() > 128) { log << host_utc() << " FRAME_LIMIT\n" << std::flush; frame.clear(); }
                else if (byte == 0xfd) { transact(frame); frame.clear(); }
            }
        }
        transport.close();
        log << host_utc() << " STOP rejected_tx=" << rejected_tx << " keyed=" << unsigned(radio->keyed) << '\n' << std::flush;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Receive-only CI-V adapter failed " << e.what() << '\n';
        return 1;
    }
}
