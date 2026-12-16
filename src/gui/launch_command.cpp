#include "../frequency_parse.hpp"
#include "launch_command.hpp"
#include "fhss_profile.hpp"
#include "datapump/tuning.hpp"
#include "datapump/clock_sync.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/wrong_key_admission.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace datapump::gui::launch_command {
namespace {
constexpr std::size_t maximum_command_size=8192,maximum_arguments=128;
constexpr std::size_t maximum_matrix_command_size=fhss::matrix_command_byte_limit;
bool space(char value) {return std::isspace(static_cast<unsigned char>(value))!=0;}
[[noreturn]] void invalid(std::string message) {throw std::invalid_argument(std::move(message));}
std::vector<std::string> tokenize(std::string_view command,std::size_t limit) {
    if(command.size()>limit)invalid("Launch command is too long.");
    std::vector<std::string> arguments;
    std::string token;char quote=0;bool started=false;
    for(std::size_t i=0;i<command.size();++i) {
        const auto ch=command[i];
        if(ch=='\0')invalid("Launch command contains a null character.");
        if(ch=='\\'&&i+1<command.size()&&quote!='\'') {
            const auto next=command[i+1];
            // Preserve Windows path separators. Escapes only quote delimiters
            // or whitespace; a pasted line continuation performs no expansion.
            if(next=='"'||(!quote&&(next=='\''||space(next)))) {
                ++i;
                if(next=='\r'&&i+1<command.size()&&command[i+1]=='\n'){++i;continue;}
                if(next=='\n')continue;
                token+=next;started=true;continue;
            }
        }
        if(quote) {
#ifdef _WIN32
            // PowerShell single-quoted literals escape an apostrophe by doubling it.
            if(quote=='\''&&ch=='\''&&i+1<command.size()&&command[i+1]=='\'') {
                token+='\'';++i;started=true;continue;
            }
#endif
            if(ch==quote)quote=0;else token+=ch;
            started=true;
        } else if(ch=='\''||ch=='"') {quote=ch;started=true;}
        else if(space(ch)) {
            if(started){arguments.push_back(std::move(token));token.clear();started=false;}
        } else {token+=ch;started=true;}
        if(arguments.size()>maximum_arguments)invalid("Launch command has too many arguments.");
    }
    if(quote)invalid("Launch command has an unclosed quote.");
    if(started)arguments.push_back(std::move(token));
    return arguments;
}
double number(std::string_view text,std::string_view flag,double low,double high,bool positive=false) {
    const auto original=text;
    if(!text.empty()&&text.front()=='+') {
        text.remove_prefix(1);
        if(!text.empty()&&(text.front()=='+'||text.front()=='-'))
            invalid(std::string(flag)+" requires a finite number; got '"+std::string(original)+"'.");
    }
    double value=0;
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value,std::chars_format::general);
    if(text.empty()||parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(value))
        invalid(std::string(flag)+" requires a finite number; got '"+std::string(original)+"'.");
    if(value<low||value>high||(positive&&value<=0))
        invalid(std::string(flag)+" is outside its supported range.");
    return value==0?0:value;
}
double helper_power(std::string_view input) {
    std::string text(input);
    std::erase_if(text,[](unsigned char ch){return std::isspace(ch)!=0;});
    double scale=1;
    for(const auto& [unit,factor]:std::array<std::pair<std::string_view,double>,6>{{{"kW",1000},{"mW",.001},{"uW",.000001},{"µW",.000001},{"μW",.000001},{"W",1}}})
        if(text.ends_with(unit)){text.resize(text.size()-unit.size());scale=factor;break;}
    const auto value=number(text,"--helper-power",0,std::numeric_limits<double>::max())*scale;
    if(!std::isfinite(value))invalid("--helper-power requires finite nonnegative watts.");
    return value;
}
double helper_ratio(std::string_view text) {
    if(text.ends_with("dB"))text.remove_suffix(2);
    while(!text.empty()&&space(text.back()))text.remove_suffix(1);
    const auto value=number(text,"--helper-ratio-limit",10,90);
    if(value!=10&&value!=20&&value!=40&&value!=60&&value!=80&&value!=90)
        invalid("--helper-ratio-limit must be 10, 20, 40, 60, 80, or 90 dB.");
    return value;
}
void helper_callsign(std::string_view text) {
    if(text.size()>16||std::any_of(text.begin(),text.end(),[](unsigned char ch){return ch<32||ch>126;}))
        invalid("Helper carrier callsign must contain at most 16 printable ASCII characters.");
}
std::string matrix_aux_only(std::string_view text) {
    if(text=="Off"||text=="+3dB"||text=="-3dB"||text=="-20dB"||
       text=="40W"||text=="4W"||text=="100mW"||text=="2mW")return std::string(text);
    invalid("--aux-only must be Off, +3dB, -3dB, -20dB, 40W, 4W, 100mW, or 2mW.");
}
unsigned workspace(std::string_view text) {
    if(text=="auto")return 0;
    if(!text.empty()&&text.back()=='%')text.remove_suffix(1);
    if(text=="25")return 25;
    if(text=="50")return 50;
    if(text=="75")return 75;
    invalid("--dsp-workspace must be auto, 25%, 50%, or 75%.");
}
std::uint64_t unsigned_integer(std::string_view text,std::string_view flag) {
    std::uint64_t value=0;
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    if(text.empty()||parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size())
        invalid(std::string(flag)+" requires an unsigned integer.");
    return value;
}
double frequency(std::string_view text,std::string_view flag,double low,bool allow_zero=false,
                 double high=30000000) {
    const auto value=frequency_input::parse(text);
    if(!value)invalid(std::string(flag)+" requires a finite frequency in Hz, kHz, MHz, GHz, or THz.");
    if(*value<low||(!allow_zero&&*value<=0)||*value>high)
        invalid(std::string(flag)+" is outside its supported frequency range.");
    return *value;
}
std::uint32_t checked_audio_sample_rate(double value) {
    if(value<65||value>192000||value!=std::trunc(value)||static_cast<std::uint32_t>(value)%5)
        invalid("Audio sample rate must be a whole multiple of 5 Hz from 65 Hz through 192 kHz.");
    return static_cast<std::uint32_t>(value);
}
std::string numeric(double value) {
    if(!std::isfinite(value))invalid("Cannot format a non-finite launch setting.");
    if(value==0)value=0;
    std::array<char,64> buffer{};
    const auto result=std::to_chars(buffer.data(),buffer.data()+buffer.size(),value,std::chars_format::general);
    if(result.ec!=std::errc{})invalid("Cannot format a launch setting.");
    return {buffer.data(),result.ptr};
}
std::string quoted_argument(std::string_view value) {
    const auto safe=[](unsigned char ch) {
        return (ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||
            std::string_view("-_./:=+,%").find(static_cast<char>(ch))!=std::string_view::npos;
    };
    if(!value.empty()&&std::all_of(value.begin(),value.end(),safe))return std::string(value);
    std::string result="'";
    for(const auto ch:value) {
        if(ch=='\'') {
#ifdef _WIN32
            result+="''"; // PowerShell
#else
            result+="'\\''"; // POSIX shell: close, escaped apostrophe, reopen
#endif
        } else result+=ch;
    }
    return result+"'";
}
void validate_arguments(std::span<const std::string> arguments,bool matrix=false) {
    if(arguments.empty())invalid("Enter a launch command or settings flags.");
    if(arguments.size()>maximum_arguments)invalid("Launch command has too many arguments.");
    std::size_t total=0;
    bool list_seen=false, next_is_list=false;
    for(const auto& argument:arguments) {
        if(argument.find('\0')!=std::string::npos)invalid("Launch command contains a null character.");
        std::string_view value=argument;
        const bool separate_list=next_is_list&&!value.starts_with("--");
        next_is_list=false;
        if(matrix&&(value=="--fhss-list"||value.starts_with("--fhss-list="))) {
            if(list_seen)invalid("Repeated Matrix link option: --fhss-list.");
            list_seen=true;
            next_is_list=value=="--fhss-list";
        }
        // Only the bounded list payload is outside the ordinary argument budget.
        if(separate_list||(matrix&&value.starts_with("--fhss-list="))) {
            const auto prefix=separate_list?0:std::string_view("--fhss-list=").size();
            if(value.size()-prefix>fhss::matrix_list_byte_limit)invalid("Matrix FHSS list exceeds 16384 bytes.");
            value=value.substr(0,prefix);
        }
        if(value.size()>maximum_command_size-total)invalid("Launch command is too long.");
        total+=value.size();
    }
}
std::vector<std::string> setting_tokens(std::string_view command,bool matrix=false) {
    auto arguments=tokenize(command,matrix?maximum_matrix_command_size:maximum_command_size);
    // The executable token is optional and never executed or inspected.
    if(!arguments.empty()&&arguments.front().empty())invalid("Launch command has an empty executable name.");
    if(!arguments.empty()&&!std::string_view(arguments.front()).starts_with("--"))arguments.erase(arguments.begin());
    return arguments;
}
std::string format_arguments(std::span<const std::string> arguments) {
#ifdef _WIN32
    std::string result=".\\datapump-gui.exe";
#else
    std::string result="./datapump-gui";
#endif
    for(const auto& argument:arguments){result+=' ';result+=quoted_argument(argument);}
    return result;
}
constexpr std::array<std::pair<std::string_view,std::string_view>,4> matrix_power_units{{
    {"dbm","dBm"},{"mw","mW"},{"uw","uW"},{"w","W"}
}};
constexpr double maximum_matrix_rf_shift_hz=300.e9;
MatrixPower matrix_power(std::string_view value) {
    constexpr auto largest=std::numeric_limits<double>::max();
    for(const auto& [id,label]:matrix_power_units) {
        if(!value.ends_with(label)&&!value.ends_with(id))continue;
        value.remove_suffix(label.size());
        while(!value.empty()&&space(value.back()))value.remove_suffix(1);
        const auto dbm=id=="dbm";
        return {number(value,"--tx-power",dbm?-largest:0,largest,!dbm),std::string(id)};
    }
    invalid("--tx-power requires a value ending in W, mW, uW, or dBm.");
}
void validate_matrix_carrier_motion(const MatrixCarrierMotion& motion) {
    const auto modes=static_cast<unsigned>(motion.experimental_daily)+
        motion.slew_hz_per_second.has_value()+(motion.environment!="auto");
    if(modes>1)invalid("Select one Matrix carrier motion declaration.");
    if((motion.baseband_environment||motion.rf_environment)&&
       (motion.experimental_daily||motion.slew_hz_per_second||motion.environment=="offset-only"))
        invalid("Separate Matrix oscillator environments require an environmental slew preset for the link.");
    if(motion.baseband_environment=="offset-only"||motion.rf_environment=="offset-only")
        invalid("Matrix offset-only motion applies to the whole link.");
}
std::string matrix_fhss_dwell(std::string_view value) {
    for(const auto choice:{"auto","0.4","1","2","4","10","20","40"})
        if(value==choice)return choice;
    invalid("--fhss-dwell must be auto, 0.4, 1, 2, 4, 10, 20 or 40 seconds.");
}
}

std::string format_number(double value) { return numeric(value); }

void validate_key_selection(const Patch& settings) {
    if(settings.keyset=="none"||settings.tx_key=="none")
        invalid("Robust Modem requires a key. Use --keyset amateur or --keyfile PATH. Remove any --tx-key none option.");
    if(settings.keyset&&settings.keyset!="amateur")invalid("--keyset must be amateur.");
    if(settings.tx_key&&settings.tx_key!="named")invalid("--tx-key must be named.");
    if(settings.keyset&&settings.keyfile)invalid("--keyset conflicts with --keyfile.");
}

std::uint32_t parse_audio_sample_rate(std::string_view value) {
    if(value=="auto")return 0;
    return checked_audio_sample_rate(frequency_input::parse(value).value_or(0));
}

std::uint64_t parse_calendar_epoch(std::string_view value) {
    constexpr std::string_view usage="Use auto, UTC seconds from 6 through 4294967289, YYYY-MM-DD HH:MM:SS, or YYYY-MM-DDTHH:MM:SSZ.";
    if(value=="none")return 0;
    const auto check_range=[&](std::uint64_t seconds) {
        if(seconds&&(seconds<6||seconds>4294967289ULL))
            invalid("Calendar epoch is outside its supported range. "+std::string(usage));
        return seconds;
    };
    if(!value.empty()&&std::all_of(value.begin(),value.end(),[](unsigned char ch){return ch>='0'&&ch<='9';})) {
        std::uint64_t seconds=0;
        const auto parsed=std::from_chars(value.data(),value.data()+value.size(),seconds);
        if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size())
            invalid("Calendar epoch is outside its supported range. "+std::string(usage));
        return check_range(seconds);
    }

    const bool spaced=value.size()==19&&value[10]==' ';
    const bool iso=value.size()==20&&value[10]=='T'&&value[19]=='Z';
    const bool delimiters=(spaced||iso)&&value[4]=='-'&&value[7]=='-'&&value[13]==':'&&value[16]==':';
    const auto digits=[](std::string_view text,int& out) {
        if(text.empty()||!std::all_of(text.begin(),text.end(),[](unsigned char ch){return ch>='0'&&ch<='9';}))return false;
        const auto parsed=std::from_chars(text.data(),text.data()+text.size(),out);
        return parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size();
    };
    int year=0,month=0,day=0,hour=0,minute=0,second=0;
    if(!delimiters||!digits(value.substr(0,4),year)||!digits(value.substr(5,2),month)||
       !digits(value.substr(8,2),day)||!digits(value.substr(11,2),hour)||
       !digits(value.substr(14,2),minute)||!digits(value.substr(17,2),second))
        invalid("Calendar epoch is invalid. "+std::string(usage));
    const std::chrono::year_month_day date{std::chrono::year{year},std::chrono::month{static_cast<unsigned>(month)},
                                           std::chrono::day{static_cast<unsigned>(day)}};
    if(!date.ok()||hour>23||minute>59||second>59)
        invalid("Calendar epoch must be a real UTC date and time (seconds 00–59). "+std::string(usage));
    const auto duration=std::chrono::sys_days{date}.time_since_epoch()+std::chrono::hours{hour}+
                        std::chrono::minutes{minute}+std::chrono::seconds{second};
    const auto seconds=std::chrono::duration_cast<std::chrono::seconds>(duration).count();
    if(seconds<0)invalid("Calendar epoch is outside its supported range. "+std::string(usage));
    return check_range(static_cast<std::uint64_t>(seconds));
}

Patch parse_arguments(std::span<const std::string> arguments) {
    validate_arguments(arguments);
    Patch result;
    bool lf_zero_reference=false;
    std::optional<std::string> explicit_reference;
    std::optional<double> carrier_alias;
    for(std::size_t i=0;i<arguments.size();++i) {
        const std::string_view argument=arguments[i];
        const auto equal=argument.find('=');
        const auto flag=argument.substr(0,equal);
        const bool known=flag=="--tx-dbm"||flag=="--path-loss-db"||flag=="--noise-dbm-hz"||
            flag=="--oscillator"||flag=="--target-snr"||
            flag=="--rate"||flag=="--bw"||flag=="--audio-sample-rate"||flag=="--carrier"||flag=="--dsp-workspace"||
            flag=="--spread-preset"||flag=="--selective-perturbation"||flag=="--rf-oscillator"||flag=="--shift"||flag=="--rf-shift"||flag=="--rf-carrier"||flag=="--search-margin"||
            flag=="--reference"||flag=="--sideband"||flag=="--lf-reference"||
            flag=="--clock-sync"||flag=="--audio-error"||flag=="--dsss-factor"||flag=="--dsss-version"||flag=="--dsss-mode"||flag=="--search-arithmetic"||flag=="--receiver-strategy"||flag=="--receiver-cpu-budget"||flag=="--doppler"||flag=="--fhss"||flag=="--fhss-list"||flag=="--fhss-list-file"||flag=="--live-duplex"||flag=="--gpu"||flag=="--hardware-channel-test"||
            flag=="--keyfile"||flag=="--keyset"||flag=="--key-name"||flag=="--tx-key"||
            flag=="--symbol-burst"||flag=="--symbol-burst-random"||flag=="--data-cadence"||
            flag=="--helper-power"||flag=="--helper-ratio-limit"||flag=="--helper-callsign"||
            flag=="--calendar-epoch"||flag=="--calendar-ordinal"||flag=="--live-noise-dbfs-hz"||
            flag=="--minimum-carrier-spacing"||flag=="--fec"||flag=="--wrong-key-admission";
        if(!known)invalid("Unknown launch option: "+std::string(flag));
        std::string_view value;
        if(equal!=std::string_view::npos)value=argument.substr(equal+1);
        else {
            if(i+1==arguments.size()||std::string_view(arguments[i+1]).starts_with("--"))
                invalid("Missing value for "+std::string(flag)+".");
            value=arguments[++i];
        }
        if(value.empty()&&flag!="--helper-callsign")invalid("Missing value for "+std::string(flag)+".");
        if(flag=="--tx-dbm")result.tx_dbm=number(value,flag,-200,100);
        else if(flag=="--helper-power")result.helper_power_w=helper_power(value);
        else if(flag=="--helper-ratio-limit")result.helper_ratio_limit_db=helper_ratio(value);
        else if(flag=="--helper-callsign")result.helper_callsign=value;
        else if(flag=="--path-loss-db")result.path_loss_db=number(value,flag,0,500);
        else if(flag=="--noise-dbm-hz")result.noise_dbm_hz=number(value,flag,-250,0);
        else if(flag=="--target-snr")result.target_db_hz=number(value,flag,-200,200);
        else if(flag=="--rate"||flag=="--bw")result.rate_hz=frequency(value,flag,tuning::minimum_bandwidth_hz);
        else if(flag=="--audio-sample-rate")result.audio_sample_rate_hz=parse_audio_sample_rate(value);
        else if(flag=="--carrier")result.carrier_hz=frequency(value,flag,0,false,std::numeric_limits<double>::max());
        else if(flag=="--dsp-workspace")result.workspace_percent=workspace(value);
        else if(flag=="--calendar-epoch") {
            result.auto_calendar=value=="auto";
            if(result.auto_calendar)result.calendar_epoch.reset();
            else result.calendar_epoch=parse_calendar_epoch(value);
        }
        else if(flag=="--calendar-ordinal")result.calendar_ordinal=unsigned_integer(value,flag);
        else if(flag=="--live-noise-dbfs-hz") {
            result.auto_live_noise=value=="auto";
            result.clear_live_noise=value=="unspecified";
            result.live_noise_dbfs_hz.reset();
            if(!result.clear_live_noise&&!result.auto_live_noise)result.live_noise_dbfs_hz=number(value,flag,-250,0);
        }
        else if(flag=="--minimum-carrier-spacing") {
            const auto spacing=number(value,flag,0,265);
            if(!tuning::valid_robust_minimum_carrier_spacing(spacing))
                invalid("--minimum-carrier-spacing must be 0, 3.5, 6.25, 18.75, 31.25, 62.50, 125, or 265 Hz.");
            result.minimum_carrier_spacing_hz=spacing;
        }
        else if(flag=="--fec") {
            if(value!="off"&&value!="rs20"&&value!="rs60")invalid("--fec must be off, rs20 or rs60.");
            result.fec=value;
        }
        else if(flag=="--wrong-key-admission") {
            (void)triad::v3::parse_wrong_key_admission(value);
            result.wrong_key_admission=value;
        }
        else if(flag=="--clock-sync")result.clock_sync=clock_sync::format(clock_sync::parse(value));
        else if(flag=="--keyfile")result.keyfile=value;
        else if(flag=="--keyset") {
            result.keyset=value;
            validate_key_selection(result);
        }
        else if(flag=="--key-name")result.key_name=value;
        else if(flag=="--tx-key") {
            result.tx_key=value;
            validate_key_selection(result);
        }
        else if(flag=="--audio-error") {
            result.audio_timing_error_seconds=clock_sync::parse_audio_error(value);
            result.audio_timing_default=clock_sync::is_default(value);
        }
        else if(flag=="--dsss-mode") {
            if(value!="off"&&value!="interleave")invalid("--dsss-mode must be off or interleave.");
            result.dsss_mode=value;
        }
        else if(flag=="--dsss-factor") {
            const auto factor=number(value,flag,1,1000);
            if(factor!=1&&factor!=10&&factor!=100&&factor!=1000)
                invalid("--dsss-factor must be 1 (off), 10, 100, or 1000.");
            result.dsss_factor=static_cast<unsigned>(factor);
        }
        else if(flag=="--dsss-version")result.dsss_version=tuning::outer_dsss_version_id(tuning::parse_outer_dsss_version(value));
        else if(flag=="--doppler")result.doppler=tuning::parse_doppler(value).canonical;
        else if(flag=="--search-arithmetic")result.search_arithmetic=tuning::search_arithmetic_id(tuning::parse_search_arithmetic(value));
        else if(flag=="--receiver-strategy")result.receiver_strategy=tuning::receiver_strategy_id(tuning::parse_receiver_strategy(value));
        else if(flag=="--receiver-cpu-budget") {
            result.receiver_cpu_budget=number(value,flag,0,std::numeric_limits<double>::max());
            tuning::validate_receiver_cpu_budget(*result.receiver_cpu_budget);
        }
        else if(flag=="--symbol-burst")result.symbol_burst=modem::parse_symbol_burst_wait(value);
        else if(flag=="--symbol-burst-random")result.symbol_burst_random=modem::parse_symbol_burst_random(value);
        else if(flag=="--data-cadence") {
            if(value=="default")value="scheduled-bridge";
            if(value!="scheduled"&&value!="scheduled-fill"&&value!="scheduled-bridge"&&value!="continuous")
                invalid("--data-cadence must be scheduled, scheduled-fill, scheduled-bridge, or continuous.");
            result.data_cadence=value;
        }
        else if(flag=="--live-duplex") {
            if(value!="yes"&&value!="no")invalid("--live-duplex must be yes or no.");
            result.full_duplex=value=="yes";
        }
        else if(flag=="--gpu") {
            if(value!="yes"&&value!="no")invalid("--gpu must be yes or no.");
            result.gpu=value=="yes";
        }
        else if(flag=="--hardware-channel-test") {
            if(value!="yes"&&value!="no")invalid("--hardware-channel-test must be yes or no.");
            // Accept legacy imports. Synthetic channel effects are selected
            // by the channel controls and applied during simulation.
        }
        else if(flag=="--fhss-list")result.fhss_list=fhss::list_text(fhss::parse_list(value));
        else if(flag=="--fhss-list-file")result.fhss_list_file=value;
        else if(flag=="--fhss") {
            result.fhss=fhss::id(fhss::parse(value));
        }
        else if(flag=="--oscillator") {
            const auto preset=tuning::parse_oscillator_preset(value);
            if(!preset.baseband_supported)invalid("This oscillator is an RF Shift example; its audio-clock accuracy is not specified.");
            result.oscillator=std::string(preset.id);
        }
        else if(flag=="--spread-preset")result.spread_preset=std::string(tuning::parse_fast_spread_preset(value).id);
        else if(flag=="--selective-perturbation") {
            bool valid=value=="off";
            for(const auto* kind:{"slow","fast","each"})for(const auto* depth:{"1","5","10","25","65"})
                if(value==std::string(kind)+"-"+depth)valid=true;
            if(!valid)invalid("--selective-perturbation must be off, or slow/fast/each with depth 1, 5, 10, 25 or 65.");
            result.selective_perturbation=value;
        }
        else if(flag=="--rf-oscillator")result.rf_oscillator=std::string(tuning::parse_oscillator_preset(value).id);
        else if(flag=="--shift"||flag=="--rf-shift")result.rf_shift_hz=frequency(value,flag,0,true,std::numeric_limits<double>::max());
        else if(flag=="--rf-carrier")carrier_alias=frequency(value,flag,0,false,std::numeric_limits<double>::max());
        else if(flag=="--search-margin") {
            if(value.ends_with("x"))value.remove_suffix(1);
            result.search_margin=number(value,flag,1,std::numeric_limits<double>::max());
        }
        else if(flag=="--reference") {
            if(value!="independent"&&value!="shared-radio")invalid("--reference must be independent or shared-radio.");
            result.reference=value;explicit_reference=std::string(value);
        }
        else if(flag=="--lf-reference") {
            if(frequency(value,flag,0,true)!=0)invalid("--lf-reference only accepts 0 Hz, indicating shared-radio clocks.");
            result.reference="shared-radio";lf_zero_reference=true;
        }
        else if(flag=="--sideband") {
            if(value!="upper")invalid("Only upper sideband is supported; Carrier minus Shift is the real stream frequency.");
        }
    }
    if(carrier_alias) {
        if(result.carrier_hz&&*result.carrier_hz!=*carrier_alias)
            invalid("--carrier and --rf-carrier must specify the same absolute frequency.");
        result.carrier_hz=carrier_alias;
    }
    if(result.fhss_list&&result.fhss_list_file)invalid("Use only one of --fhss-list and --fhss-list-file.");
    // Omitted Doppler preserves the destination value. Validate a complete
    // triplet here; the controller validates every partial patch against the
    // retained settings before applying it.
    if(result.carrier_hz&&result.rf_shift_hz&&result.doppler) {
        const auto carrier=tuning::doppler_carrier_hz(*result.carrier_hz,
            tuning::parse_doppler(result.doppler.value_or("0.000000c")));
        const auto stream=static_cast<long double>(carrier)-*result.rf_shift_hz;
        if(!std::isfinite(stream)||stream<=0||stream>30000000)
            invalid("Doppler-adjusted Carrier minus Shift must be positive and at most 30 MHz for the real USB stream.");
    }
    if(lf_zero_reference&&explicit_reference=="independent")invalid("--lf-reference 0 conflicts with independent reference.");
    if(result.reference=="shared-radio" && result.rf_shift_hz && *result.rf_shift_hz>0 && result.rf_oscillator &&
       !tuning::parse_oscillator_preset(*result.rf_oscillator).baseband_supported)
        invalid("An RF-only oscillator cannot describe the shared audio clock.");
    validate_key_selection(result);
    if(result.helper_callsign)helper_callsign(*result.helper_callsign);
    if(result.dsss_mode=="interleave"&&(result.dsss_factor==1||result.dsss_version=="legacy"))
        invalid("Interleave mode requires a spreading factor above one and the interleave construction.");
    return result;
}
Patch parse(std::string_view command) {
    return parse_arguments(setting_tokens(command));
}
std::string format(const Patch& settings) {
    std::vector<std::string> arguments;
    const auto add=[&](std::string flag,std::string value) {
        arguments.push_back(std::move(flag));arguments.push_back(std::move(value));
    };
    if(settings.tx_dbm)add("--tx-dbm",numeric(*settings.tx_dbm));
    if(settings.helper_power_w)add("--helper-power",numeric(*settings.helper_power_w));
    if(settings.helper_ratio_limit_db)add("--helper-ratio-limit",numeric(*settings.helper_ratio_limit_db));
    if(settings.helper_callsign)arguments.push_back("--helper-callsign="+*settings.helper_callsign);
    if(settings.path_loss_db)add("--path-loss-db",numeric(*settings.path_loss_db));
    if(settings.noise_dbm_hz)add("--noise-dbm-hz",numeric(*settings.noise_dbm_hz));
    if(settings.oscillator)add("--oscillator",std::string(tuning::parse_oscillator_preset(*settings.oscillator).id));
    if(settings.rf_oscillator)add("--rf-oscillator",std::string(tuning::parse_oscillator_preset(*settings.rf_oscillator).id));
    if(settings.spread_preset)add("--spread-preset",std::string(tuning::parse_fast_spread_preset(*settings.spread_preset).id));
    if(settings.selective_perturbation)add("--selective-perturbation",*settings.selective_perturbation);
    if(settings.rf_shift_hz)add("--shift",numeric(*settings.rf_shift_hz));
    if(settings.search_margin)add("--search-margin",numeric(*settings.search_margin));
    if(settings.reference)add("--reference",*settings.reference);
    if(settings.target_db_hz)add("--target-snr",numeric(*settings.target_db_hz));
    if(settings.rate_hz)add("--rate",numeric(*settings.rate_hz));
    if(settings.audio_sample_rate_hz) {
        const auto rate=*settings.audio_sample_rate_hz;
        add("--audio-sample-rate",rate?std::to_string(checked_audio_sample_rate(rate)):"auto");
    }
    if(settings.carrier_hz)add("--carrier",numeric(*settings.carrier_hz));
    if(settings.doppler)add("--doppler",tuning::parse_doppler(*settings.doppler).canonical);
    if(settings.workspace_percent)add("--dsp-workspace",*settings.workspace_percent?std::to_string(*settings.workspace_percent)+"%":"auto");
    if(settings.auto_calendar)add("--calendar-epoch","auto");
    else if(settings.calendar_epoch)add("--calendar-epoch",*settings.calendar_epoch?std::to_string(*settings.calendar_epoch):"none");
    if(settings.calendar_ordinal)add("--calendar-ordinal",std::to_string(*settings.calendar_ordinal));
    if(settings.live_noise_dbfs_hz)add("--live-noise-dbfs-hz",numeric(*settings.live_noise_dbfs_hz));
    else if(settings.auto_live_noise)add("--live-noise-dbfs-hz","auto");
    else if(settings.clear_live_noise)add("--live-noise-dbfs-hz","unspecified");
    if(settings.fec)add("--fec",*settings.fec);
    if(settings.wrong_key_admission)add("--wrong-key-admission",*settings.wrong_key_admission);
    if(settings.clock_sync)add("--clock-sync",clock_sync::format(clock_sync::parse(*settings.clock_sync)));
    if(settings.audio_timing_default)add("--audio-error","default");
    else if(settings.audio_timing_error_seconds)add("--audio-error",clock_sync::duration_text(*settings.audio_timing_error_seconds));
    if(settings.dsss_mode)add("--dsss-mode",*settings.dsss_mode);
    if(settings.dsss_factor)add("--dsss-factor",std::to_string(*settings.dsss_factor));
    if(settings.minimum_carrier_spacing_hz) {
        if(!tuning::valid_robust_minimum_carrier_spacing(*settings.minimum_carrier_spacing_hz))
            invalid("Minimum carrier spacing must be 0, 3.5, 6.25, 18.75, 31.25, 62.50, 125, or 265 Hz.");
        add("--minimum-carrier-spacing",numeric(*settings.minimum_carrier_spacing_hz));
    }
    if(settings.dsss_version)add("--dsss-version",std::string(tuning::outer_dsss_version_id(tuning::parse_outer_dsss_version(*settings.dsss_version))));
    if(settings.search_arithmetic)add("--search-arithmetic",std::string(tuning::search_arithmetic_id(tuning::parse_search_arithmetic(*settings.search_arithmetic))));
    if(settings.receiver_strategy)add("--receiver-strategy",std::string(tuning::receiver_strategy_id(tuning::parse_receiver_strategy(*settings.receiver_strategy))));
    if(settings.receiver_cpu_budget) {
        tuning::validate_receiver_cpu_budget(*settings.receiver_cpu_budget);
        add("--receiver-cpu-budget",numeric(*settings.receiver_cpu_budget));
    }
    if(settings.full_duplex)add("--live-duplex",*settings.full_duplex?"yes":"no");
    if(settings.gpu)add("--gpu",*settings.gpu?"yes":"no");
    if(settings.fhss)add("--fhss",std::string(fhss::id(fhss::parse(*settings.fhss))));
    if(settings.symbol_burst)add("--symbol-burst",*settings.symbol_burst?std::to_string(*settings.symbol_burst):"off");
    if(settings.symbol_burst_random)add("--symbol-burst-random",std::to_string(*settings.symbol_burst_random));
    if(settings.data_cadence)
        add("--data-cadence",*settings.data_cadence=="default"?"scheduled-bridge":*settings.data_cadence);
    if(settings.fhss_list)add("--fhss-list",fhss::list_text(fhss::parse_list(*settings.fhss_list)));
    if(settings.fhss_list_file)arguments.push_back("--fhss-list-file="+*settings.fhss_list_file);
    // Equal syntax preserves a filename or key name beginning with '--'.
    if(settings.keyfile)arguments.push_back("--keyfile="+*settings.keyfile);
    if(settings.keyset)add("--keyset",*settings.keyset);
    if(settings.key_name)arguments.push_back("--key-name="+*settings.key_name);
    if(settings.tx_key)add("--tx-key",*settings.tx_key);
    // Validate programmatic exports as strictly as pasted text before returning
    // any command. File references are quoted for the host shell below.
    (void)parse_arguments(arguments);
    return format_arguments(arguments);
}

MatrixCarrier parse_matrix_carrier(std::string_view text) {
    while(!text.empty()&&space(text.front()))text.remove_prefix(1);
    while(!text.empty()&&space(text.back()))text.remove_suffix(1);
    if(text=="auto"||text=="Auto")return {};
    return {frequency(text,"--carrier",0,true,std::numeric_limits<double>::max())};
}

double parse_matrix_rf_shift(std::string_view text) {
    constexpr auto limit=maximum_matrix_rf_shift_hz;
    if(text.find(',')==std::string_view::npos)return frequency(text,"--shift",-limit,true,limit);

    while(!text.empty()&&space(text.front()))text.remove_prefix(1);
    const auto first_digit=std::size_t{text.front()=='+'||text.front()=='-'};
    const auto end=text.find_first_not_of("0123456789,",first_digit);
    const auto integer=text.substr(first_digit,end==std::string_view::npos?end:end-first_digit);
    const auto first_group=integer.find(',');
    const auto invalid_grouping=[] {invalid("--shift requires comma groups of three digits in the integer part.");};
    if(first_group==0||first_group>3||
       (end!=std::string_view::npos&&text.find(',',end)!=std::string_view::npos))invalid_grouping();
    for(auto comma=first_group;comma!=std::string_view::npos;) {
        const auto start=comma+1;
        comma=integer.find(',',start);
        const auto group_end=comma==std::string_view::npos?integer.size():comma;
        if(group_end-start!=3)invalid_grouping();
    }
    std::string ungrouped(text);
    std::erase(ungrouped,',');
    return frequency(ungrouped,"--shift",-limit,true,limit);
}

std::string format_matrix_rf_shift(double hz) {
    if(!std::isfinite(hz)||std::abs(hz)>maximum_matrix_rf_shift_hz)
        invalid("--shift is outside its supported frequency range.");
    // Shift the decimal point in the round-trippable Hz spelling. Dividing
    // the double by 1000 first can round a fractional-Hz value a second time.
    std::array<char,384> buffer{};
    const auto printed=std::to_chars(buffer.data(),buffer.data()+buffer.size(),std::abs(hz),std::chars_format::fixed);
    if(printed.ec!=std::errc{})invalid("Cannot format the Matrix RF shift.");
    std::string digits(buffer.data(),printed.ptr);
    const auto point=digits.find('.');
    auto integer_digits=point==std::string::npos?digits.size():point;
    if(point!=std::string::npos)digits.erase(point,1);
    if(integer_digits<=3) {
        digits.insert(0,4-integer_digits,'0');
        integer_digits=4;
    }
    const auto khz_digits=integer_digits-3;
    digits.insert(khz_digits,1,'.');
    while(digits.back()=='0')digits.pop_back();
    if(digits.back()=='.')digits.pop_back();
    for(auto comma=khz_digits;comma>3;) {
        comma-=3;
        digits.insert(comma,1,',');
    }
    if(hz<0)digits.insert(0,1,'-');
    return digits+" kHz";
}

MatrixLinkPatch parse_matrix_link_arguments(std::span<const std::string> arguments) {
    validate_arguments(arguments,true);
    MatrixLinkPatch result;
    bool whole_motion_seen=false;
    const auto motion=[&]() -> MatrixCarrierMotion& {
        if(!result.carrier_motion)result.carrier_motion.emplace();
        return *result.carrier_motion;
    };
    const auto whole_motion=[&]() -> MatrixCarrierMotion& {
        if(whole_motion_seen)invalid("Select one Matrix carrier motion declaration.");
        whole_motion_seen=true;
        return motion();
    };
    constexpr auto largest=std::numeric_limits<double>::max();
    for(std::size_t i=0;i<arguments.size();++i) {
        const std::string_view argument=arguments[i];
        const auto equal=argument.find('=');
        const auto flag=argument.substr(0,equal);
        if(flag=="--experimental-daily-carrier") {
            if(equal!=std::string_view::npos)invalid("--experimental-daily-carrier takes no value.");
            whole_motion().experimental_daily=true;
            continue;
        }
        const bool known=flag=="--modem"||flag=="--tx-power"||flag=="--path-loss-db"||
            flag=="--helper-power"||flag=="--helper-ratio-limit"||flag=="--helper-callsign"||
            flag=="--aux-only"||
            flag=="--noise-dbm-hz"||flag=="--extra-margin-db"||flag=="--oscillator"||
            flag=="--rf-oscillator"||flag=="--spread-preset"||flag=="--shift"||flag=="--waveform"||flag=="--carrier"||flag=="--doppler"||
            flag=="--cdma-channel"||flag=="--fhss"||flag=="--fhss-dwell"||flag=="--fhss-list"||
            flag=="--carrier-slew-hz-per-second"||flag=="--oscillator-environment"||
            flag=="--baseband-oscillator-environment"||flag=="--rf-oscillator-environment"||
            flag=="--rx-tuning-error-hz"||flag=="--if-frequency"||flag=="--if-oscillator"||flag=="--receive-if"||
            flag=="--clock-sync"||flag=="--audio-error";
        if(!known)invalid("Unknown Matrix link option: "+std::string(flag));
        std::string_view value;
        if(equal!=std::string_view::npos)value=argument.substr(equal+1);
        else if(i+1<arguments.size()&&!std::string_view(arguments[i+1]).starts_with("--"))value=arguments[++i];
        else invalid("Missing value for "+std::string(flag)+".");
        if(value.empty()&&flag!="--helper-callsign")invalid("Missing value for "+std::string(flag)+".");
        if(flag=="--modem") {
            if(value!="matrix")invalid("Matrix link commands require --modem matrix.");
        } else if(flag=="--tx-power")result.transmit_power=matrix_power(value);
        else if(flag=="--helper-power") {
            if(result.helper_power_w)invalid("Repeated Matrix link option: --helper-power.");
            result.helper_power_w=helper_power(value);
        } else if(flag=="--helper-ratio-limit") {
            if(result.helper_ratio_limit_db)invalid("Repeated Matrix link option: --helper-ratio-limit.");
            result.helper_ratio_limit_db=helper_ratio(value);
        } else if(flag=="--helper-callsign") {
            if(result.helper_callsign)invalid("Repeated Matrix link option: --helper-callsign.");
            helper_callsign(value);result.helper_callsign=value;
        } else if(flag=="--aux-only") {
            if(result.aux_only)invalid("Repeated Matrix link option: --aux-only.");
            result.aux_only=matrix_aux_only(value);
        }
        else if(flag=="--path-loss-db")result.path_loss_db=number(value,flag,0,largest);
        else if(flag=="--noise-dbm-hz")result.noise_dbm_hz=number(value,flag,-largest,largest);
        else if(flag=="--extra-margin-db")result.reserve_db=number(value,flag,0,largest);
        else if(flag=="--shift")result.shift_hz=parse_matrix_rf_shift(value);
        else if(flag=="--doppler")result.doppler=tuning::parse_doppler(value).canonical;
        else if(flag=="--carrier")result.carrier=parse_matrix_carrier(value);
        else if(flag=="--clock-sync") {
            if(result.clock_sync)invalid("Repeated Matrix link option: --clock-sync.");
            result.clock_sync=clock_sync::format(clock_sync::parse(value));
        } else if(flag=="--audio-error") {
            if(result.audio_error)invalid("Repeated Matrix link option: --audio-error.");
            const auto seconds=clock_sync::parse_audio_error(value);
            result.audio_error=clock_sync::is_default(value)?"default":clock_sync::duration_text(seconds);
        }
        else if(flag=="--fhss") {
            if(result.fhss)invalid("Repeated Matrix link option: --fhss.");
            result.fhss=fhss::id(fhss::parse(value));
        } else if(flag=="--fhss-dwell") {
            if(result.fhss_dwell)invalid("Repeated Matrix link option: --fhss-dwell.");
            result.fhss_dwell=matrix_fhss_dwell(value);
        }
        else if(flag=="--fhss-list")result.fhss_list=fhss::list_text(fhss::parse_matrix_list(value));
        else if(flag=="--cdma-channel") {
            if(result.cdma_channel)invalid("Repeated Matrix link option: --cdma-channel.");
            const auto channel=unsigned_integer(value,flag);
            if(channel>matrix::max_cdma_channel)invalid("--cdma-channel must be an integer from 0 through 10.");
            result.cdma_channel=static_cast<unsigned>(channel);
        }
        else if(flag=="--rx-tuning-error-hz")
            result.receive_tuned_rf_error_hz=value=="auto"?0.:number(value,flag,0,3500.);
        else if(flag=="--if-frequency")
            result.if_frequency_hz=value=="off"?0.:frequency(value,flag,0,true,300.e9);
        else if(flag=="--if-oscillator")result.if_oscillator=tuning::parse_oscillator_preset(value).id;
        else if(flag=="--receive-if") {
            if(value!="auto"&&value!="ordinary"&&value!="wide-eme"&&value!="wide-eme-coarse")
                invalid("Matrix receive IF must be auto, ordinary, wide-eme or wide-eme-coarse.");
            result.wide_eme_capture=value=="wide-eme"||value=="wide-eme-coarse";
            if(value=="wide-eme-coarse")result.wide_eme_coarse=true;
            if(value=="ordinary")result.ordinary_eme_capture=true;
        }
        else if(flag=="--carrier-slew-hz-per-second"||flag=="--oscillator-environment") {
            auto& declaration=whole_motion();
            if(flag=="--oscillator-environment")
                declaration.environment=matrix::oscillator_environment_id(matrix::parse_oscillator_environment(value));
            else if(value=="unknown")declaration.environment="offset-only";
            else declaration.slew_hz_per_second=
                number(value,flag,0,matrix::maximum_declared_carrier_slew_hz_per_second);
        }
        else if(flag=="--baseband-oscillator-environment"||flag=="--rf-oscillator-environment") {
            auto& declaration=motion();
            auto& environment=flag=="--baseband-oscillator-environment"?
                declaration.baseband_environment:declaration.rf_environment;
            if(environment)invalid("Repeated Matrix link option: "+std::string(flag)+".");
            environment=matrix::oscillator_environment_id(matrix::parse_oscillator_environment(value));
        }
        else if(flag=="--spread-preset")result.spread=value=="off"?"none":std::string(tuning::parse_fast_spread_preset(value).id);
        else if(flag=="--waveform") {
            if(value!="auto") (void)matrix::parse_waveform(value);
            result.waveform=value;
        }
        else if(flag=="--oscillator") {
            if(value=="off")result.baseband_oscillator="off";
            else {
                const auto preset=tuning::parse_oscillator_preset(value);
                if(!preset.baseband_supported)invalid("This oscillator preset cannot declare the Matrix baseband clock.");
                result.baseband_oscillator=preset.id;
            }
        } else if(value=="off"||value=="baseband-clock")result.shift_oscillator=value;
        else result.shift_oscillator=tuning::parse_oscillator_preset(value).id;
    }
    if(result.carrier_motion)validate_matrix_carrier_motion(*result.carrier_motion);
    return result;
}

MatrixLinkPatch parse_matrix_link(std::string_view command) {
    return parse_matrix_link_arguments(setting_tokens(command,true));
}

std::string format_matrix_link(const MatrixLinkPatch& settings) {
    std::vector<std::string> arguments{"--modem","matrix"};
    const auto add=[&](std::string flag,std::string value) {
        arguments.push_back(std::move(flag));arguments.push_back(std::move(value));
    };
    if(settings.transmit_power) {
        const auto& power=*settings.transmit_power;
        const auto unit=std::ranges::find_if(matrix_power_units,[&](const auto& entry){return entry.first==power.unit;});
        if(unit==matrix_power_units.end())invalid("Matrix power unit must be w, mw, uw, or dbm.");
        add("--tx-power",numeric(power.value)+std::string(unit->second));
    }
    if(settings.helper_power_w)add("--helper-power",numeric(*settings.helper_power_w));
    if(settings.helper_ratio_limit_db)add("--helper-ratio-limit",numeric(*settings.helper_ratio_limit_db));
    if(settings.helper_callsign)arguments.push_back("--helper-callsign="+*settings.helper_callsign);
    if(settings.aux_only)add("--aux-only",matrix_aux_only(*settings.aux_only));
    if(settings.path_loss_db)add("--path-loss-db",numeric(*settings.path_loss_db));
    if(settings.noise_dbm_hz)add("--noise-dbm-hz",numeric(*settings.noise_dbm_hz));
    if(settings.reserve_db)add("--extra-margin-db",numeric(*settings.reserve_db));
    if(settings.baseband_oscillator)add("--oscillator",*settings.baseband_oscillator);
    if(settings.shift_oscillator)add("--rf-oscillator",*settings.shift_oscillator);
    if(settings.spread)add("--spread-preset",*settings.spread);
    if(settings.waveform)add("--waveform",*settings.waveform);
    if(settings.shift_hz)add("--shift",numeric(*settings.shift_hz));
    if(settings.doppler)add("--doppler",tuning::parse_doppler(*settings.doppler).canonical);
    if(settings.carrier)add("--carrier",settings.carrier->hz?numeric(*settings.carrier->hz):"auto");
    if(settings.cdma_channel)add("--cdma-channel",std::to_string(*settings.cdma_channel));
    if(settings.fhss)add("--fhss",std::string(fhss::id(fhss::parse(*settings.fhss))));
    if(settings.fhss_dwell)add("--fhss-dwell",matrix_fhss_dwell(*settings.fhss_dwell));
    if(settings.fhss_list)add("--fhss-list",fhss::list_text(fhss::parse_matrix_list(*settings.fhss_list)));
    if(settings.clock_sync)add("--clock-sync",clock_sync::format(clock_sync::parse(*settings.clock_sync)));
    if(settings.audio_error) {
        const auto seconds=clock_sync::parse_audio_error(*settings.audio_error);
        add("--audio-error",clock_sync::is_default(*settings.audio_error)?"default":clock_sync::duration_text(seconds));
    }
    if(settings.receive_tuned_rf_error_hz)add("--rx-tuning-error-hz",
        *settings.receive_tuned_rf_error_hz==0.?"auto":numeric(*settings.receive_tuned_rf_error_hz));
    if(settings.if_frequency_hz)add("--if-frequency",*settings.if_frequency_hz==0.?"off":numeric(*settings.if_frequency_hz));
    if(settings.if_oscillator)add("--if-oscillator",*settings.if_oscillator);
    if(settings.ordinary_eme_capture.value_or(false))add("--receive-if","ordinary");
    else if(settings.wide_eme_capture)
        add("--receive-if",!*settings.wide_eme_capture?"auto":
            settings.wide_eme_coarse.value_or(false)?"wide-eme-coarse":"wide-eme");
    if(settings.carrier_motion) {
        const auto& motion=*settings.carrier_motion;
        validate_matrix_carrier_motion(motion);
        if(motion.experimental_daily)
            arguments.push_back("--experimental-daily-carrier");
        else if(motion.slew_hz_per_second)add("--carrier-slew-hz-per-second",numeric(*motion.slew_hz_per_second));
        else add("--oscillator-environment",motion.environment);
        if(motion.baseband_environment)add("--baseband-oscillator-environment",*motion.baseband_environment);
        if(motion.rf_environment)add("--rf-oscillator-environment",*motion.rf_environment);
    }
    (void)parse_matrix_link_arguments(arguments);
    return format_arguments(arguments);
}
}
