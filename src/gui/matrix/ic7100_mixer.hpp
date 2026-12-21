#pragma once

#include "ic7100_usb.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if defined(__linux__) && !defined(__EMSCRIPTEN__) && __has_include(<sound/asound.h>) && __has_include(<sound/tlv.h>)
#define DATAPUMP_IC7100_ALSA_MIXER 1
#include <sound/asound.h>
#include <sound/tlv.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#endif

namespace datapump::gui::matrix_ui {

// ALSA dB metadata is expressed in hundredths of a dB. A missing value
// denotes unsupported metadata or an invalid range. Negative infinity denotes
// an explicitly muted scale endpoint. Never infer dB from a raw range alone.
inline std::optional<double> ic7100_pcm_gain_db(long raw, long min, long max,
                                                 unsigned type, int db_min, unsigned value) {
    if (min >= max || raw < min || raw > max) return {};
    constexpr unsigned scale = 1, minmax = 4, minmax_mute = 5;
    constexpr unsigned scale_mute = 0x10000;
    constexpr int gain_mute = -9999999;
    if (type == scale) {
        if (value & ~0x1ffffu) return {};
        if ((value & scale_mute) && raw == min)
            return -std::numeric_limits<double>::infinity();
        const auto step = value & 0xffffu;
        if (!step || db_min == gain_mute) return {};
        return (double(db_min) + (double(raw) - double(min)) * step) / 100.;
    }
    if (type == minmax || type == minmax_mute) {
        if (type == minmax_mute && raw == min)
            return -std::numeric_limits<double>::infinity();
        const auto db_max = static_cast<int>(value);
        if (db_min == gain_mute || db_max < db_min) return {};
        return (double(db_min) + (double(db_max) - db_min) *
                ((double(raw) - double(min)) / (double(max) - double(min)))) / 100.;
    }
    return {};
}

struct Ic7100Playback {
    std::string description;
    // Unknown metadata does not imply silence. Reject an explicitly muted
    // channel because the radio's internal mono mix is not known.
    bool muted = false;
    bool operator==(const Ic7100Playback&) const = default;
};

// The description includes both channels, the switch and the actual dB
// metadata, so it can be used as part of a calibration key.
inline Ic7100Playback ic7100_pcm_description(long min, long max, unsigned type, int db_min,
                                           unsigned db_value, const std::vector<long>& raw,
                                           const std::vector<long>& switches) {
    if (raw.empty() || raw.size() > 2 || (switches.size() != 1 && switches.size() != raw.size()))
        return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    bool muted = false;
    out << "PCM ";
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const auto db = ic7100_pcm_gain_db(raw[i], min, max, type, db_min, db_value);
        if (!db) return {};
        const auto enabled = switches[switches.size() == 1 ? 0 : i];
        if (enabled != 0 && enabled != 1) return {};
        if (!enabled || std::isinf(*db)) muted = true;
        if (i) out << ", ";
        out << raw[i] << "/" << max << " (";
        if (std::isinf(*db)) out << "mute";
        else out << std::fixed << std::setprecision(2) << *db << " dB";
        out << ", " << (enabled ? "on" : "off") << ")";
    }
    return {out.str(), muted};
}

inline Ic7100Playback ic7100_playback(const Ic7100Usb& usb) {
#ifdef DATAPUMP_IC7100_ALSA_MIXER
    namespace fs = std::filesystem;
    if (!usb || usb.serial.empty() || ic7100_usb(usb.port, usb.serial) != usb) return {};
    constexpr std::string_view prefix = "hw:CARD=", suffix = ",DEV=0";
    const std::string_view pcm = usb.pcm;
    if (!pcm.starts_with(prefix) || !pcm.ends_with(suffix) ||
        pcm.size() <= prefix.size() + suffix.size()) return {};
    const auto id = pcm.substr(prefix.size(), pcm.size() - prefix.size() - suffix.size());
    if (id.size() > 15 || id.find_first_not_of(
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != id.npos) return {};
    try {
        int card = -1;
        for (const auto& entry : fs::directory_iterator("/sys/class/sound")) {
            const auto name = entry.path().filename().string();
            if (!name.starts_with("card") || name.size() == 4 ||
                name.find_first_not_of("0123456789", 4) != name.npos) continue;
            std::string candidate;
            std::getline(std::ifstream(entry.path() / "id"), candidate);
            if (candidate != id) continue;
            if (card >= 0 || name.size() > 7) return {};
            card = std::stoi(name.substr(4));
        }
        if (card < 0) return {};
        const auto path = "/dev/snd/controlC" + std::to_string(card);
        const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) return {};
        struct Close { int fd; ~Close() { ::close(fd); } } close{fd};
        struct stat st{};
        if (::fstat(fd, &st) || !S_ISCHR(st.st_mode)) return {};
        auto read_ioctl = [fd](unsigned long request, void* data) {
            for (int n = 0; n < 3; ++n) {
                if (::ioctl(fd, request, data) == 0) return true;
                if (errno != EINTR) break;
            }
            return false;
        };
        snd_ctl_card_info card_info{};
        if (!read_ioctl(SNDRV_CTL_IOCTL_CARD_INFO, &card_info) || card_info.card != card ||
            std::string_view(reinterpret_cast<const char*>(card_info.id),
                std::find(card_info.id, card_info.id + sizeof(card_info.id), 0) - card_info.id) != id) return {};
        auto control = [&](const char* name, snd_ctl_elem_type_t type,
                           snd_ctl_elem_info& info, snd_ctl_elem_value& data) {
            info.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
            if (std::strlen(name) >= sizeof(info.id.name)) return false;
            std::memcpy(info.id.name, name, std::strlen(name));
            if (!read_ioctl(SNDRV_CTL_IOCTL_ELEM_INFO, &info) || info.type != type ||
                !(info.access & SNDRV_CTL_ELEM_ACCESS_READ) ||
                (info.access & SNDRV_CTL_ELEM_ACCESS_INACTIVE) ||
                info.count < 1 || info.count > 2 || !info.id.numid ||
                info.id.iface != SNDRV_CTL_ELEM_IFACE_MIXER || info.id.device ||
                info.id.subdevice || info.id.index ||
                std::string_view(reinterpret_cast<const char*>(info.id.name),
                    std::find(info.id.name, info.id.name + sizeof(info.id.name), 0) - info.id.name) != name)
                return false;
            data.id = info.id;
            return read_ioctl(SNDRV_CTL_IOCTL_ELEM_READ, &data);
        };
        snd_ctl_elem_info volume{}, mute{};
        snd_ctl_elem_value values{}, switches{};
        if (!control("PCM Playback Volume", SNDRV_CTL_ELEM_TYPE_INTEGER, volume, values) ||
            !(volume.access & SNDRV_CTL_ELEM_ACCESS_TLV_READ) ||
            !control("PCM Playback Switch", SNDRV_CTL_ELEM_TYPE_BOOLEAN, mute, switches)) return {};
        struct Tlv { unsigned numid, length, words[4]; } tlv{};
        tlv.numid = volume.id.numid;
        tlv.length = sizeof(tlv.words);
        if (!read_ioctl(SNDRV_CTL_IOCTL_TLV_READ, &tlv) || tlv.length < 16 || tlv.words[1] != 8) return {};
        std::vector<long> raw, enabled;
        for (unsigned i = 0; i < volume.count; ++i) raw.push_back(values.value.integer.value[i]);
        for (unsigned i = 0; i < mute.count; ++i) enabled.push_back(switches.value.integer.value[i]);
        auto result = ic7100_pcm_description(volume.value.integer.min, volume.value.integer.max,
            tlv.words[0], static_cast<int>(tlv.words[2]), tlv.words[3], raw, enabled);
        // Recheck the physical pairing after the open and all reads. A
        // removed/replaced card must not validate an earlier calibration.
        return ic7100_usb(usb.port, usb.serial) == usb ? result : Ic7100Playback{};
    } catch (const std::exception&) { return {}; }
#else
    (void)usb;
    return {};
#endif
}
}
