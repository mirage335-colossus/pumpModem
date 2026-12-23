#include "datapump/legacy/frequencies.hpp"
#include <array>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

using namespace datapump::legacy;
namespace {
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
}
int main() {
    try {
        const auto list=frequencies();
        constexpr std::array<std::string_view,8> groups={"PSK31","Olivia","Contestia","Time","LowFER","WSPR","FT8","FT4"};
        std::array<unsigned,groups.size()> counts{};
        constexpr std::array<std::uint64_t,16> wspr_dials={
            136000,474200,1836600,3568600,7038600,10138700,14095600,18104600,
            21094600,24924600,28124600,50293000,70091000,144489000,432300000,1296500000};
        constexpr std::array<std::uint64_t,25> ft8_dials={
            1840000,3567000,3573000,5357000,7056000,7074000,10131000,10136000,14074000,14090000,
            18095000,18100000,21074000,21091000,24911000,24915000,28074000,28091000,50313000,
            50323000,70154000,144174000,222174000,432174000,1296174000};
        constexpr std::array<std::uint64_t,14> ft4_dials={
            1843000,3568000,3575000,3576000,5357000,7047500,10140000,14080000,18104000,
            21140000,24919000,28180000,50318000,144170000};
        std::array<bool,wspr_dials.size()> wspr_seen{};
        std::array<bool,ft8_dials.size()> ft8_seen{};
        std::array<bool,ft4_dials.size()> ft4_seen{};
        struct SatelliteDial {int norad;std::uint64_t dial_hz;};
        constexpr SatelliteDial satellites[]={
            {44909,435612000},{43803,145857000},{39444,145952000},{44881,145917000},
            {43700,10489540000ULL},{7530,29448000},{7530,145948000},{24278,435848000}};
        std::size_t satellite_count=0;
        std::set<std::string_view> labels;
        bool wwv=false,wwvb=false,dcf=false,low=false,psk20=false,olivia20=false;
        bool bpc=false,bpm=false,rbu=false,rtz=false,rwm=false,als=false,chu=false,below=false,mikes=false;
        constexpr std::array<std::uint64_t,10> usb_time_rf={
            40000,50000,60000,66667,68500,77500,100000,162000,225000,25000000
        };
        std::array<bool,usb_time_rf.size()> rf_seen{};
        for(const auto& f:list) {
            require(!f.label.empty()&&!f.note.empty()&&labels.insert(f.label).second,"Missing or duplicate label");
            std::size_t group=0;
            while(group<groups.size()&&groups[group]!=f.group)++group;
            require(group<groups.size(),"Unknown group");
            ++counts[group];
            if(f.satellite_norad) {
                ++satellite_count;
                const Frequency* first=nullptr;
                for(const auto& candidate:list)
                    if(candidate.satellite_norad==f.satellite_norad&&candidate.profile==f.profile) {
                        first=&candidate;
                        break;
                    }
                require(f.profile&&first&&satellite_frequency(f.satellite_norad,*f.profile)==first,
                        "Satellite lookup must return the first matching profile");
                require(f.receive_only==(f.satellite_norad==7530||f.satellite_norad==24278),
                        "Satellite receive-only flag changed");
                if(f.satellite_norad==7530||f.satellite_norad==24278)
                    require(f.note.find("RX-only")!=f.note.npos,
                            "Unconfirmed satellite search must be marked receive only");
            } else require(!f.receive_only,"Unexpected receive-only satellite flag");
            if(f.satellite_norad==43700)
                require(f.dial_hz==10489540000ULL&&f.note.find("independent full-duplex")!=f.note.npos,
                        "QO-100 must retain its full microwave reference");
            else require(f.dial_hz>0&&f.dial_hz<=1300000000,"Outside reference range");
            if(f.group=="Time")
                require(f.time_preset!=TimePreset::automatic&&f.time_preset!=TimePreset::ambiguous_dcf,
                        "Every time preset must select a specific receiver");
            if(f.group=="Time"&&f.radio_mode=="USB") {
                require(f.audio_hz==1000,"Time signals require a 1000 Hz USB beat");
                for(std::size_t i=0;i<usb_time_rf.size();++i)
                    rf_seen[i]|=f.dial_hz+f.audio_hz==usb_time_rf[i];
            }
            if(f.dial_hz<30000) {
                below=true;
                require(f.group=="Time"&&f.note.find("below IC-7100")!=f.note.npos,
                        "Out-of-range reference must be labelled");
            }
            require(f.radio_mode=="USB"||f.radio_mode=="AM","Unexpected radio mode");
            require(f.audio_hz>0&&f.audio_hz<3900,"Invalid audio frequency");
            if(group<3) {
                require(f.profile.has_value(),"Missing chat profile");
                require(group==0?*f.profile==Mode::bpsk31:group==1?is_olivia(*f.profile):is_contestia(*f.profile),
                        "Profile does not match group");
                validate({*f.profile,static_cast<double>(f.audio_hz)});
                require(f.radio_mode=="USB"&&f.audio_hz==1500,"Unexpected chat tuning convention");
            } else if(group>=5) {
                require(f.radio_mode=="USB"&&f.audio_hz==1500,"Digital dial must use 1500 Hz USB audio");
                if(group==5) {
                    require(!f.profile,"WSPR must remain a receive-only reference");
                    for(std::size_t i=0;i<wspr_dials.size();++i)wspr_seen[i]|=f.dial_hz==wspr_dials[i];
                } else if(group==6) {
                    require(f.profile==Mode::ft8,"FT8 dial must select FT8");
                    validate({*f.profile,static_cast<double>(f.audio_hz)});
                    for(std::size_t i=0;i<ft8_dials.size();++i)ft8_seen[i]|=f.dial_hz==ft8_dials[i];
                } else {
                    require(f.profile==Mode::ft4,"FT4 dial must select FT4");
                    validate({*f.profile,static_cast<double>(f.audio_hz)});
                    for(std::size_t i=0;i<ft4_dials.size();++i)ft4_seen[i]|=f.dial_hz==ft4_dials[i];
                }
            } else require(!f.profile,"Non-chat entry cannot select a chat profile");
            wwv|=f.group=="Time"&&f.dial_hz==10000000&&f.radio_mode=="AM"&&f.audio_hz==100;
            chu|=f.group=="Time"&&f.label.starts_with("CHU");
            bpc|=f.group=="Time"&&f.dial_hz+f.audio_hz==68500;
            bpm|=f.group=="Time"&&f.label=="BPM 10 MHz";
            rbu|=f.group=="Time"&&f.dial_hz+f.audio_hz==66667;
            rtz|=f.group=="Time"&&f.dial_hz+f.audio_hz==50000;
            rwm|=f.group=="Time"&&f.dial_hz+f.audio_hz==9996000;
            als|=f.group=="Time"&&f.dial_hz+f.audio_hz==162000;
            if(f.group=="Time"&&f.label.starts_with("MIKES ")) {
                require(f.time_preset==TimePreset::mikes&&f.audio_hz==1000&&
                        ((f.dial_hz==24999000&&f.radio_mode=="USB")||(f.dial_hz==25000000&&f.radio_mode=="AM")),
                        "MIKES must tune 25 MHz with 1000 Hz audio");
                mikes=true;
            }
            wwvb|=f.group=="Time"&&f.dial_hz+f.audio_hz==60000&&f.radio_mode=="USB";
            dcf|=f.group=="Time"&&f.dial_hz+f.audio_hz==77500;
            low|=f.group=="LowFER"&&f.dial_hz+f.audio_hz==185300;
            psk20|=f.group=="PSK31"&&f.dial_hz==14070000;
            olivia20|=f.group=="Olivia"&&f.dial_hz==14071500&&f.profile==Mode::olivia8_250;
        }
        for(bool seen:rf_seen)require(seen,"Missing time carrier or incorrect USB dial");
        for(bool seen:wspr_seen)require(seen,"Missing WSPR dial");
        for(bool seen:ft8_seen)require(seen,"Missing FT8 dial");
        for(bool seen:ft4_seen)require(seen,"Missing FT4 dial");
        require(satellite_count==2*std::size(satellites),"Unexpected number of satellite presets");
        for(const auto& sat:satellites)for(auto mode:{Mode::ft4,Mode::ft8}) {
            unsigned matches=0;
            for(const auto& f:list)
                if(f.satellite_norad==sat.norad&&f.profile==mode&&f.dial_hz==sat.dial_hz) {
                    ++matches;
                    require(f.group==(mode==Mode::ft4?"FT4":"FT8")&&f.audio_hz==1500&&f.radio_mode=="USB",
                            "Satellite FT mode or nominal dial changed");
                }
            require(matches==1,
                    "Satellite FT mode or nominal dial changed");
        }
        require(!satellite_frequency(0,Mode::ft8)&&!satellite_frequency(-1,Mode::ft4)&&
                !satellite_frequency(99999,Mode::ft8)&&!satellite_frequency(44909,Mode::bpsk31),
                "No fallback to terrestrial, unlisted satellite or unsupported profile");
        require(counts[0]>=10&&counts[1]>=10&&counts[2]>=3&&counts[3]>=10&&counts[4]>=1,"Incomplete groups");
        require(wwv&&!chu&&wwvb&&dcf&&low&&psk20&&olivia20&&bpc&&bpm&&rbu&&rtz&&rwm&&als&&below&&mikes,
                "Missing or retired reference frequency");
        std::cout<<"Legacy frequency reference checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
