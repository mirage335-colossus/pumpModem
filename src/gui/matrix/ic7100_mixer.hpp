#pragma once

#include "ic7100_usb.hpp"
#include "datapump/satellite/uplink.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <stdexcept>
#include <utility>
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

// This target is only for the IC-7100 codec with a documented 1 dB step.
// Do not infer a safe setting from an arbitrary mixer range.
inline std::optional<long> ic7100_pcm_target(long min,long max,unsigned type,int db_min,
                                            unsigned step,const std::vector<long>& raw,
                                            const std::vector<long>& switches,int target_db,
                                            bool allow_at_target=false) {
    const bool scale=type==1&&(step==100||step==0x10064);
    const bool range=(type==4||type==5)&&step==0;
    if(min!=0||max!=128||db_min!=-12800||(!scale&&!range)||target_db>0||target_db< -30||
       raw.size()!=2||raw[0]!=raw[1]||raw[0]<98||
       (allow_at_target?raw[0]>128+target_db:raw[0]>=128+target_db)||
       switches.empty()||switches.size()>2||
       !std::all_of(switches.begin(),switches.end(),[](long v){return v==1;}))return {};
    return 128+target_db;
}

struct Ic7100PlaybackChannel {
    std::optional<long> raw,maximum;
    std::optional<double> gain_db;
    std::optional<bool> enabled;
    bool operator==(const Ic7100PlaybackChannel&) const = default;
};
struct Ic7100Playback {
    std::string description;
    // Unknown metadata does not imply silence. Reject an explicitly muted
    // channel because the radio's internal mono mix is not known.
    bool muted = false;
    bool weak_drive = false;
    // The measured UHF and SO-131 references recognize a paired IC-7100
    // codec setting through −8 dB, including a setting already at −8 dB.
    bool strong_drive = false;
    // Numeric provenance for two physical PCM channels. Missing metadata stays
    // missing and does not imply silence or a zero-gain setting.
    std::array<Ic7100PlaybackChannel,2> channels{};
    bool operator==(const Ic7100Playback&) const = default;
};
inline bool ic7100_playback_matches(const Ic7100Usb& expected,const Ic7100Playback& original,
        const Ic7100Usb& current,const Ic7100Playback& actual) {
    // Missing dB metadata remains unavailable. A fresh paired USB identity
    // is still required, while a known mute or any playback edit invalidates
    // the original preflight observation.
    return expected&&current==expected&&!original.muted&&!actual.muted&&actual==original;
}

// The elevation curve sets RF POWER. The codec reference belongs to the
// modulation and the paired output path, independent of satellite, elevation,
// schedule and payload. Apply intentional digital attenuation only once.
// An explicit boost or a calibrated amplitude must keep its original chain.
inline bool ic7100_satellite_drive_allowed(bool automatic,double playback_gain,bool calibrated=false) {
    return automatic&&!calibrated&&playback_gain>0.&&playback_gain<=1.;
}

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
    std::array<Ic7100PlaybackChannel,2> channels{};
    for(std::size_t i=0;i<raw.size();++i) {
        channels[i].raw=raw[i];
        channels[i].maximum=max;
        if(const auto db=ic7100_pcm_gain_db(raw[i],min,max,type,db_min,db_value);db&&std::isfinite(*db))
            channels[i].gain_db=*db;
        channels[i].enabled=switches[switches.size()==1?0:i]!=0;
    }
    return {out.str(), muted,
            ic7100_pcm_target(min,max,type,db_min,db_value,raw,switches,-12).has_value(),
            ic7100_pcm_target(min,max,type,db_min,db_value,raw,switches,-8,true).has_value(),channels};
}

// Borrow only the paired codec's PCM playback control. Keep its original fd
// so that reuse of a card number can never redirect the restoration.
class Ic7100PcmLease {
public:
    Ic7100PcmLease()=default;
    Ic7100PcmLease(const Ic7100PcmLease&)=delete;
    Ic7100PcmLease& operator=(const Ic7100PcmLease&)=delete;
    ~Ic7100PcmLease(){restore();}
    bool restore() noexcept {
#ifdef DATAPUMP_IC7100_ALSA_MIXER
        if(fd_<0)return true;
        const int fd=std::exchange(fd_,-1);
        auto check=applied_;
        bool ok=::ioctl(fd,SNDRV_CTL_IOCTL_ELEM_READ,&check)==0;
        // Leave a subsequent physical or mixer adjustment alone.
        if(ok&&equal(check,applied_)) {
            ok=::ioctl(fd,SNDRV_CTL_IOCTL_ELEM_WRITE,&original_)==0&&
               ::ioctl(fd,SNDRV_CTL_IOCTL_ELEM_READ,&check)==0&&equal(check,original_);
        }
        ::close(fd);
        return ok;
#else
        return true;
#endif
    }
#ifdef DATAPUMP_IC7100_ALSA_MIXER
    bool apply(int fd,const snd_ctl_elem_value& original,const snd_ctl_elem_value& wanted,unsigned count) {
        if(fd_<0&&count>=1&&count<=2) {
            count_=count;
            auto check=original;
            if(::ioctl(fd,SNDRV_CTL_IOCTL_ELEM_READ,&check)||!equal(check,original))return false;
            fd_=::fcntl(fd,F_DUPFD_CLOEXEC,0);
            if(fd_<0)return false;
            original_=original;applied_=wanted;
            auto write=wanted;
            if(!::ioctl(fd,SNDRV_CTL_IOCTL_ELEM_WRITE,&write)&&
               !::ioctl(fd,SNDRV_CTL_IOCTL_ELEM_READ,&check)&&equal(check,wanted))return true;
            restore();
        }
        return false;
    }
private:
    int fd_=-1;
    unsigned count_=0;
    snd_ctl_elem_value original_{},applied_{};
    bool equal(const snd_ctl_elem_value& a,const snd_ctl_elem_value& b) const {
        for(unsigned i=0;i<count_;++i)
            if(a.value.integer.value[i]!=b.value.integer.value[i])return false;
        return true;
    }
#endif
};

inline Ic7100Playback ic7100_pcm_access(const Ic7100Usb& usb,Ic7100PcmLease* lease,int target_db,
                                       const Ic7100Playback* expected=nullptr) {
    if (usb.port == virtual_ic7100_port) {
        if (!virtual_radio::active() || virtual_ic7100_usb() != usb) return {};
        if (lease || expected || target_db != 0) return {};
        return {"Virtual simplex audio · no physical mixer",false,false,false};
    }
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
        const int fd = ::open(path.c_str(), (lease?O_RDWR:O_RDONLY) | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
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
        if(lease) {
            // Do not replace an operator adjustment between preflight and
            // opening this control. apply() also re-reads it before writing.
            if(!expected||ic7100_pcm_description(volume.value.integer.min,volume.value.integer.max,
                tlv.words[0],static_cast<int>(tlv.words[2]),tlv.words[3],raw,enabled)!=*expected)return {};
            const auto target=ic7100_pcm_target(volume.value.integer.min,volume.value.integer.max,
                tlv.words[0],static_cast<int>(tlv.words[2]),tlv.words[3],raw,enabled,target_db);
            if(target) {
                auto wanted=values;
                wanted.value.integer.value[0]=wanted.value.integer.value[1]=*target;
                if(!(volume.access&SNDRV_CTL_ELEM_ACCESS_WRITE)||ic7100_usb(usb.port,usb.serial)!=usb||
                   !lease->apply(fd,values,wanted,volume.count))return {};
                raw[0]=raw[1]=*target;
            }
        }
        auto result = ic7100_pcm_description(volume.value.integer.min, volume.value.integer.max,
            tlv.words[0], static_cast<int>(tlv.words[2]), tlv.words[3], raw, enabled);
        // Recheck the physical pairing after the open and all reads. A
        // removed/replaced card must not validate an earlier calibration.
        return ic7100_usb(usb.port, usb.serial) == usb ? result : Ic7100Playback{};
    } catch (const std::exception&) { return {}; }
#else
    (void)usb;(void)lease;(void)target_db;(void)expected;
    return {};
#endif
}
inline Ic7100Playback ic7100_playback(const Ic7100Usb& usb) {
    if (usb.port == virtual_ic7100_port) {
        if (!virtual_radio::active() || virtual_ic7100_usb() != usb) return {};
        return {"Virtual simplex audio · host and guest mix",false,false,false};
    }
    return ic7100_pcm_access(usb,nullptr,0);
}
inline bool ic7100_playback_current(const Ic7100Usb& expected,const Ic7100Playback& original) {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    const auto current=ic7100_usb(expected.port,expected.serial);
    if(current!=expected)return false;
    const auto actual=ic7100_playback(expected);
    return ic7100_playback_matches(expected,original,current,actual)&&
        ic7100_usb(expected.port,expected.serial)==expected;
#else
    (void)expected;(void)original;
    return false;
#endif
}

// At USB MOD 44 the station used −8 dB throughout a linear Auto ramp,
// including reduced RF settings. FM-D uses −12 dB for deviation. Preserve
// the low-MOD fallback, mute, unknown scales and higher operator levels.
// Neither setting measures RF power.
inline bool ic7100_weak_drive_profile(std::optional<unsigned> usb_mod) {
    return usb_mod&&*usb_mod>0&&*usb_mod<=44;
}
inline bool ic7100_strong_drive_profile(std::optional<unsigned> usb_mod) {
    return usb_mod&&*usb_mod==44;
}
enum class Ic7100DriveTarget { none, fallback_minus_12_db, linear_minus_8_db };
inline int ic7100_drive_target_db(Ic7100DriveTarget target) {
    return target==Ic7100DriveTarget::fallback_minus_12_db?-12:
        target==Ic7100DriveTarget::linear_minus_8_db?-8:0;
}
inline std::string ic7100_drive_reference(const Ic7100Playback& original,
        const Ic7100Playback& actual,Ic7100DriveTarget target) {
    if(target==Ic7100DriveTarget::none)
        return "unchanged playback · automatic reference unavailable for this USB MOD";
    const auto level=std::to_string(ic7100_drive_target_db(target))+" dB reference";
    return actual==original?"unchanged playback · already at "+level:"borrowed "+level;
}
inline Ic7100DriveTarget ic7100_drive_target(const Ic7100Playback& current,
        std::optional<unsigned> usb_mod,bool native_mixer,bool strong_eligible) {
    if(!native_mixer||current.muted||current.description.empty())return Ic7100DriveTarget::none;
    if(strong_eligible&&ic7100_strong_drive_profile(usb_mod)&&current.strong_drive)
        return Ic7100DriveTarget::linear_minus_8_db;
    return current.weak_drive&&ic7100_weak_drive_profile(usb_mod)?
        Ic7100DriveTarget::fallback_minus_12_db:Ic7100DriveTarget::none;
}
inline Ic7100Playback ic7100_prepare_drive(const Ic7100Usb& usb,Ic7100PcmLease& lease,
        Ic7100Playback current,std::optional<unsigned> usb_mod,bool native_mixer,
        bool strong_eligible=false) {
    if(current.muted)throw std::runtime_error("IC-7100 USB playback is muted");
    const auto target=ic7100_drive_target(current,usb_mod,native_mixer,strong_eligible);
    if(target==Ic7100DriveTarget::none)return current;
    const int target_db=ic7100_drive_target_db(target);
    auto set=ic7100_pcm_access(usb,&lease,target_db,&current);
    if(set.description.empty()||set.muted||ic7100_playback(usb)!=set) {
        if(!lease.restore())throw std::runtime_error("Check IC-7100 PCM level. Mixer restoration failed.");
        throw std::runtime_error("Cannot verify paired IC-7100 playback level");
    }
    return set;
}

// Fast or Matrix can borrow Legacy's satellite split with operator PTT.
// Copy the pairing, never the panel or its radio owner, into the audio job.
// The capability grants playback adjustment only, with no access to PTT.
struct Ic7100BorrowedDrive {
    Ic7100Usb device;
    Ic7100Playback playback;
    std::optional<unsigned> usb_mod;
    std::shared_ptr<Ic7100PcmLease> prepare(std::string_view pcm,double gain,bool calibrated=false) const {
        if(!ic7100_satellite_drive_allowed(true,gain,calibrated))return {};
        if(!device||device.port==virtual_ic7100_port||device.pcm!=pcm||!usb_mod.value_or(0)||
           !ic7100_playback_current(device,playback))
            throw std::runtime_error("Check the paired satellite USB device, playback and USB MOD before transmitting");
        auto lease=std::make_shared<Ic7100PcmLease>();
        const auto prepared=ic7100_prepare_drive(device,*lease,playback,usb_mod,true,true);
        if(!ic7100_playback_current(device,prepared))
            throw std::runtime_error("Satellite USB playback changed before audio start");
        return lease;
    }
};

struct Ic7100TransmitSnapshot {
    std::string station;
    double opening_watts=0;
    std::optional<unsigned> rf_power,usb_mod;
    Ic7100Playback playback;
    bool keyed=false;
    std::string reference,meters;
    // Observation time after the keying gate returned, not an RF measurement.
    std::optional<double> keyed_utc;
    void prepare_reference(bool adjust) {
        if(keyed)return;
        reference=adjust?"automatic reference pending":
            playback.strong_drive&&!playback.weak_drive?
            "unchanged playback · existing codec level at or above -12 dB":
            "unchanged playback · automatic reference unavailable for this setup";
    }
};
inline std::string ic7100_transmit_summary(const Ic7100TransmitSnapshot& tx) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<(tx.keyed?"Last TX":"TX preflight · no keyed playback observed");
    if(!tx.station.empty())out<<" · "<<tx.station;
    if(std::isfinite(tx.opening_watts)&&tx.opening_watts>0)
        out<<" · opening RF setting "<<std::fixed<<std::setprecision(2)<<tx.opening_watts<<" W nominal";
    out<<"\nRF POWER ";
    if(tx.rf_power)out<<*tx.rf_power<<"/255";else out<<"unavailable";
    out<<" · USB MOD ";
    if(tx.usb_mod)out<<*tx.usb_mod<<"/255";else out<<"unavailable";
    out<<" · settings at "<<(tx.keyed?"keying":"preflight");
    out<<"\nTX USB playback · "<<(tx.playback.description.empty()?"level unavailable":tx.playback.description);
    if(!tx.reference.empty())out<<" · "<<tx.reference;
    if(tx.keyed)out<<'\n'<<(tx.meters.empty()?"PO unavailable · ALC unavailable · SWR unavailable · Vd unavailable":tx.meters);
    out<<" · RF watts unmeasured";
    return out.str();
}
}
