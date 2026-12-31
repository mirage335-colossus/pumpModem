#include "../src/gui/matrix/ic7100_mixer.hpp"

#include <cmath>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <cstdarg>

#ifdef DATAPUMP_IC7100_ALSA_MIXER
namespace lease_fixture {
bool active=false,fail_write=false,fail_readback=false;
unsigned reads=0,writes=0;
int last_fd=-1;
std::array<long,2> values{105,105};
}
// The lease keeps a duplicated file descriptor. Exercise its actual ioctl
// lifetime on a private pipe, without opening an audio or control device.
extern "C" int ioctl(int fd,unsigned long request,...) noexcept {
    using namespace lease_fixture;
    if(!active){errno=EBADF;return -1;}
    if(::fcntl(fd,F_GETFD)<0)return -1;
    va_list arguments;va_start(arguments,request);
    auto* data=va_arg(arguments,snd_ctl_elem_value*);
    va_end(arguments);
    last_fd=fd;
    if(request==SNDRV_CTL_IOCTL_ELEM_READ) {
        ++reads;
        if(fail_readback&&writes==1){fail_readback=false;errno=EIO;return -1;}
        std::copy(values.begin(),values.end(),data->value.integer.value);
        return 0;
    }
    if(request==SNDRV_CTL_IOCTL_ELEM_WRITE) {
        ++writes;
        if(fail_write){fail_write=false;errno=EIO;return -1;}
        std::copy_n(data->value.integer.value,values.size(),values.begin());
        return 0;
    }
    errno=EINVAL;return -1;
}
#endif

namespace {
using namespace datapump::gui::matrix_ui;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
#ifdef DATAPUMP_IC7100_ALSA_MIXER
void lease_restoration() {
    int pipe_fds[2];
    check(::pipe(pipe_fds)==0,"Cannot create private lease fixture");
    struct Close {int a,b;~Close(){::close(a);::close(b);lease_fixture::active=false;}} close{pipe_fds[0],pipe_fds[1]};
    auto reset=[] {
        using namespace lease_fixture;
        active=true;fail_write=fail_readback=false;reads=writes=0;last_fd=-1;values={105,105};
    };
    snd_ctl_elem_value original{},wanted{};
    original.value.integer.value[0]=original.value.integer.value[1]=105;
    wanted.value.integer.value[0]=wanted.value.integer.value[1]=116;
    reset();
    int owned=-1;
    {
        Ic7100PcmLease lease;
        const auto opened=::fcntl(pipe_fds[0],F_DUPFD_CLOEXEC,0);
        check(opened>=0,"Cannot open a private lease control");
        const bool applied=lease.apply(opened,original,wanted,2);
        ::close(opened);
        check(applied&&lease_fixture::values==std::array<long,2>{116,116},"Native PCM lease could not apply the fallback");
        // Initial preparation uses the caller's open control. Restoration
        // must still work after that handle closes, using the owned copy.
        check(lease.restore()&&lease_fixture::values==std::array<long,2>{105,105},"Lease failed to restore both PCM channels");
        owned=lease_fixture::last_fd;
        check(owned!=opened&&lease.restore(),"Lease failed to own its duplicated control or release idempotently");
        check(::fcntl(owned,F_GETFD)<0&&errno==EBADF,"Restored lease retained its descriptor");
    }
    reset();
    {
        Ic7100PcmLease lease;
        check(lease.apply(pipe_fds[0],original,wanted,2),"Lease operator-edit setup");
        lease_fixture::values={112,113};
    }
    check(lease_fixture::values==std::array<long,2>{112,113}&&lease_fixture::writes==1,
          "Destruction overwrote a later operator mixer edit");
    reset();lease_fixture::fail_readback=true;
    {
        Ic7100PcmLease lease;
        check(!lease.apply(pipe_fds[0],original,wanted,2)&&lease_fixture::values==std::array<long,2>{105,105},
              "Failed prepare readback did not roll back the PCM change");
    }
    reset();lease_fixture::values={104,105};
    {
        Ic7100PcmLease lease;
        check(!lease.apply(pipe_fds[0],original,wanted,2)&&!lease_fixture::writes,
              "Preparation overwrote an operator edit since preflight");
    }
    reset();
    {
        Ic7100PcmLease lease;
        check(lease.apply(pipe_fds[0],original,wanted,2),"Failed-restore fixture preparation");
        lease_fixture::fail_write=true;
        check(!lease.restore()&&lease_fixture::values==std::array<long,2>{116,116},"Restore failure was reported successful");
    }
}
#endif
}

int main() {
    try {
#ifdef DATAPUMP_IC7100_ALSA_MIXER
        lease_restoration();
#endif
        const auto db=ic7100_pcm_gain_db(105,0,128,1,-12800,100);
        check(db && *db==-23., "ALSA dB scale conversion");
        const auto low=ic7100_pcm_gain_db(0,0,128,1,-12800,0x10000u|100u);
        check(low && std::isinf(*low) && *low<0, "muted scale endpoint");
        const auto middle=ic7100_pcm_gain_db(64,0,128,4,-12800,0);
        check(middle && *middle==-64., "min/max conversion");
        const auto muted=ic7100_pcm_gain_db(0,0,128,5,-12800,0);
        check(muted && std::isinf(*muted), "muted min/max endpoint");
        check(!ic7100_pcm_gain_db(105,0,128,2,-12800,100) &&
              !ic7100_pcm_gain_db(105,0,128,3,-12800,100) &&
              !ic7100_pcm_gain_db(129,0,128,1,-12800,100) &&
              !ic7100_pcm_gain_db(1,1,1,1,-12800,100) &&
              !ic7100_pcm_gain_db(1,0,128,1,-12800,0), "unsupported metadata accepted");
        for(unsigned format:{1,4,5}) {
            const auto step=format==1?100u:0u;
            check(ic7100_pcm_target(0,128,format,-12800,step,{105,105},{1,1},-12)==116,
                  "paired codec did not select the measured playback setting");
            for(const auto& raw:std::vector<std::vector<long>>{{105},{118,118},{128,128},{104,105},{0,0},{97,97}})
                check(!ic7100_pcm_target(0,128,format,-12800,step,raw,{1},-12),
                      "unrecognized, attenuated deliberately, or already stronger playback changed");
            check(!ic7100_pcm_target(0,128,format,-12800,step,{105,105},{1,0},-12)&&
                  !ic7100_pcm_target(0,127,format,-12800,step,{105,105},{1},-12)&&
                  !ic7100_pcm_target(0,128,format,-12800,step,{116,116},{1,1},-12),
                  "mute or unknown codec range changed");
            for(long raw:{116,119,120})
                check(ic7100_pcm_target(0,128,format,-12800,step,{raw,raw},{1,1},-8,true)==120,
                      "recognized −12 through −8 dB pair must be eligible for UHF reference");
            check(!ic7100_pcm_target(0,128,format,-12800,step,{121,121},{1,1},-8,true)&&
                  !ic7100_pcm_target(0,128,format,-12800,step,{105,105},{1,0},-8,true),
                  "stronger operator setting or mismatched pair must not be changed");
        }
        check(!ic7100_weak_drive_profile({})&&!ic7100_weak_drive_profile(0)&&ic7100_weak_drive_profile(44)&&
              !ic7100_weak_drive_profile(45),"USB drive guard");
        for(double gain:{.0001,.5,.95,1.})
            check(ic7100_satellite_drive_allowed(true,gain),
                  "software attenuation also removed the prepared mixer reference");
        for(double gain:{-1.,0.,1.05,1.75,std::numeric_limits<double>::quiet_NaN()})
            check(!ic7100_satellite_drive_allowed(true,gain),"mute or boost requested mixer change");
        check(!ic7100_satellite_drive_allowed(false,.5)&&!ic7100_satellite_drive_allowed(true,.5,true),
              "manual or calibrated playback requested mixer change");
        Ic7100PcmLease inert;
        check(inert.restore()&&inert.restore(),"empty mixer release");
        const auto ready=ic7100_pcm_description(0,128,1,-12800,100,{105,105},{1});
        const auto at_minus12=ic7100_pcm_description(0,128,1,-12800,100,{116,116},{1});
        const auto at_minus9=ic7100_pcm_description(0,128,1,-12800,100,{119,119},{1});
        const auto at_minus8=ic7100_pcm_description(0,128,1,-12800,100,{120,120},{1});
        const auto higher=ic7100_pcm_description(0,128,1,-12800,100,{121,121},{1});
        const Ic7100Usb paired{"/dev/ttyUSB99","hw:CARD=TEST,DEV=0","paired","generation-1",{}};
        check(ic7100_playback_matches(paired,at_minus12,paired,at_minus12)&&
              ic7100_playback_matches(paired,higher,paired,higher),
              "Unchanged native levels failed final read-only preflight");
        auto replacement=paired;replacement.generation="generation-2";
        auto mute=at_minus12;mute.muted=true;
        check(!ic7100_playback_matches(paired,at_minus12,replacement,at_minus12)&&
              !ic7100_playback_matches(paired,at_minus12,{},at_minus12)&&
              !ic7100_playback_matches(paired,at_minus12,paired,mute)&&
              !ic7100_playback_matches(paired,at_minus12,paired,higher)&&
              !ic7100_playback_matches(paired,at_minus12,paired,{}),
              "Final unchanged-drive preflight accepted mute, edit, lost metadata or a replaced codec");
        check(ic7100_playback_matches(paired,{},paired,{})&&
              !ic7100_playback_matches(paired,{},replacement,{})&&
              !ic7100_playback_matches({}, {}, {}, {}),
              "Unavailable metadata must retain fresh pairing without inventing a drive observation");
        const Ic7100BorrowedDrive loan{paired,ready,44};
        check(!loan.prepare(paired.pcm,1.,true)&&!loan.prepare(paired.pcm,1.25),
              "calibrated or boosted borrowed playback changed its codec");
        bool stale=false;
        try { (void)loan.prepare("different endpoint",1.); } catch(const std::runtime_error&) { stale=true; }
        check(stale,"stale borrowed endpoint accepted");
        check(ic7100_drive_reference(ready,at_minus12,Ic7100DriveTarget::fallback_minus_12_db)==
                  "borrowed -12 dB reference"&&
              ic7100_drive_reference(at_minus8,at_minus8,Ic7100DriveTarget::linear_minus_8_db)==
                  "unchanged playback · already at -8 dB reference"&&
              ic7100_drive_reference(higher,higher,Ic7100DriveTarget::none).find("borrowed")==std::string::npos,
              "Reference provenance claimed an unchanged operator level was borrowed");
        check(ready.weak_drive&&ready.strong_drive&&at_minus12.strong_drive&&at_minus9.strong_drive&&
              at_minus8.strong_drive&&!higher.strong_drive,"paired PCM reference recognition boundaries");
        check(ic7100_drive_target(ready,44,true,true)==Ic7100DriveTarget::linear_minus_8_db&&
              ic7100_drive_target(at_minus12,44,true,true)==Ic7100DriveTarget::linear_minus_8_db&&
              ic7100_drive_target(at_minus9,44,true,true)==Ic7100DriveTarget::linear_minus_8_db&&
              ic7100_drive_target(at_minus8,44,true,true)==Ic7100DriveTarget::linear_minus_8_db,
              "USB MOD 44 linear Auto cases choose −8 dB target");
        check(ic7100_drive_target(ready,44,true,true)==
                  Ic7100DriveTarget::linear_minus_8_db&&
              ic7100_drive_target_db(Ic7100DriveTarget::linear_minus_8_db)==-8,
              "SO-131 eligible playback did not select its measured −8 dB reference");
        check(ic7100_drive_target(ready,43,true,true)==Ic7100DriveTarget::fallback_minus_12_db&&
              ic7100_drive_target(ready,45,true,true)==Ic7100DriveTarget::none&&
              ic7100_drive_target(ready,44,true,false)==Ic7100DriveTarget::fallback_minus_12_db&&
              ic7100_drive_target(at_minus9,44,true,false)==Ic7100DriveTarget::none&&
              ic7100_drive_target(higher,44,true,true)==Ic7100DriveTarget::none&&
              ic7100_drive_target(ready,44,false,true)==Ic7100DriveTarget::none,
              "fallback and stronger-target exclusions");
        check(!higher.weak_drive&&ic7100_prepare_drive({},inert,higher,44,true)==higher&&
              ic7100_prepare_drive({},inert,ready,45,true)==ready&&
              ic7100_prepare_drive({},inert,ready,44,false)==ready,
              "already sufficient playback must not need write access");
        check(ready.weak_drive && !ready.muted && ready.description==
              "PCM 105/128 (-23.00 dB, on), 105/128 (-23.00 dB, on)", "stereo description");
        const auto changed=ic7100_pcm_description(0,128,1,-12800,100,{105,104},{1,0});
        check(changed.muted && changed.description=="PCM 105/128 (-23.00 dB, on), 104/128 (-24.00 dB, off)",
              "channel or switch change lost");
        check(ic7100_pcm_description(0,128,5,-12800,0,{0},{1}).muted,"silent channel accepted");
        check(ic7100_pcm_description(0,128,1,-12800,100,{105},{2}).description.empty() &&
              ic7100_pcm_description(0,128,1,-12800,100,{105,105},{}).description.empty() &&
              ic7100_playback({}).description.empty(), "invalid mixer accepted");
        Ic7100TransmitSnapshot report{.station="AO-73 · paired output",.opening_watts=20.30,.rf_power=148,.usb_mod=44,
            .playback=at_minus8,.keyed=true,.reference="borrowed -8 dB reference",
            .meters="Raw peaks · PO 0/255 (n=1) · ALC 38/255 (n=1) · uncalibrated"};
        const auto summary=ic7100_transmit_summary(report);
        report.prepare_reference(false);
        report.prepare_reference(true);
        check(ic7100_transmit_summary(report)==summary,
              "Post-key setup or a status read replaced the observed borrowed reference");
        check(summary.find("Last TX · AO-73 · paired output")!=summary.npos&&
              summary.find("opening RF setting 20.30 W nominal")!=summary.npos&&
              summary.find("RF POWER 148/255")!=summary.npos&&summary.find("USB MOD 44/255")!=summary.npos&&
              summary.find("PCM 120/128 (-8.00 dB, on)")!=summary.npos&&
              summary.find("PO 0/255 (n=1)")!=summary.npos&&summary.find("RF watts unmeasured")!=summary.npos,
              "TX evidence lost its setting, observed zero or lack of RF calibration");
        report.rf_power.reset();report.usb_mod.reset();report.meters.clear();
        const auto missing=ic7100_transmit_summary(report);
        check(missing.find("RF POWER unavailable")!=missing.npos&&missing.find("USB MOD unavailable")!=missing.npos&&
              missing.find("PO unavailable")!=missing.npos&&missing.find("PO 0/255")==missing.npos,
              "Missing meter observations were retained as zero");
        report.keyed=false;
        report.prepare_reference(false);
        check(report.reference.find("existing codec level at or above -12 dB")!=std::string::npos&&
              report.reference.find("borrowed")==std::string::npos,
              "A recognized existing codec level was misreported as borrowed or unavailable");
        check(ic7100_transmit_summary(report).find("no keyed playback observed")!=std::string::npos,
              "Cancelled preflight claimed a keyed transmission");
        std::cout << "IC-7100 mixer conversion tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
