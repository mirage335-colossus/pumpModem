#include "../frequency_parse.hpp"
#include "launch_command.hpp"
#include "fhss_profile.hpp"
#include "datapump/tuning.hpp"
#include "datapump/clock_sync.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/fec_channel.hpp"
#include <algorithm>
#include <array>
#include <charconv>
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
double frequency(std::string_view text,std::string_view flag,double low,bool allow_zero=false,
                 double high=30000000) {
    const auto value=frequency_input::parse(text);
    if(!value)invalid(std::string(flag)+" requires a finite frequency in Hz, kHz, MHz, GHz, or THz.");
    if(*value<low||(!allow_zero&&*value<=0)||*value>high)
        invalid(std::string(flag)+" is outside its supported frequency range.");
    return *value;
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
void validate_arguments(std::span<const std::string> arguments) {
    if(arguments.empty())invalid("Enter a launch command or settings flags.");
    if(arguments.size()>maximum_arguments)invalid("Launch command has too many arguments.");
    std::size_t total=0;
    bool list_seen=false, next_is_list=false;
    for(const auto& argument:arguments) {
        if(argument.find('\0')!=std::string::npos)invalid("Launch command contains a null character.");
        std::string_view value=argument;
        const bool separate_list=next_is_list&&!value.starts_with("--");
        next_is_list=false;
        if(value=="--fhss-list"||value.starts_with("--fhss-list=")) {
            if(list_seen)invalid("Repeated Matrix link option: --fhss-list.");
            list_seen=true;
            next_is_list=value=="--fhss-list";
        }
        // Only the bounded list payload is outside the ordinary argument budget.
        if(separate_list||value.starts_with("--fhss-list=")) {
            const auto prefix=separate_list?0:std::string_view("--fhss-list=").size();
            if(value.size()-prefix>fhss::matrix_list_byte_limit)invalid("Matrix FHSS list exceeds 16384 bytes.");
            value=value.substr(0,prefix);
        }
        if(value.size()>maximum_command_size-total)invalid("Launch command is too long.");
        total+=value.size();
    }
}
std::vector<std::string> setting_tokens(std::string_view command) {
    auto arguments=tokenize(command,maximum_matrix_command_size);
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
    validate_arguments(arguments);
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
            flag=="--mfsk-message-words"||
            flag=="--fec-channel"||flag=="--fhss"||flag=="--fhss-dwell"||flag=="--fhss-list"||
            flag=="--fhss-lower"||flag=="--fhss-upper"||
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
        else if(flag=="--fhss-lower"||flag=="--fhss-upper") {
            const bool upper=flag=="--fhss-upper";
            auto& field=upper?result.fhss_upper:result.fhss_lower;
            if(field)invalid("Repeated Matrix link option: "+std::string(flag)+".");
            const auto offset=fhss::parse_offset(value,upper);
            field=offset?numeric(*offset):"Auto";
        }
        else if(flag=="--fec-channel") {
            if(result.fec_channel)invalid("Repeated Matrix link option: --fec-channel.");
            result.fec_channel=std::string(matrix::FecChannel::parse(value).text());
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
        } else if(flag=="--mfsk-message-words") {
            if(result.mfsk_message_words)invalid("Repeated Matrix link option: --mfsk-message-words.");
            if(value=="auto"||value=="0")result.mfsk_message_words=0;
            else {
                unsigned words=0;
                const auto parsed=std::from_chars(value.data(),value.data()+value.size(),words);
                if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||words<2||
                   words>matrix::Profile::mfsk_max_message_words)
                    invalid("--mfsk-message-words must be auto or an integer from 2 to "+
                        std::to_string(matrix::Profile::mfsk_max_message_words)+".");
                result.mfsk_message_words=words;
            }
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
    if(result.fhss_lower&&result.fhss_upper)(void)fhss::parse_range(*result.fhss_lower,*result.fhss_upper);
    return result;
}

MatrixLinkPatch parse_matrix_link(std::string_view command) {
    return parse_matrix_link_arguments(setting_tokens(command));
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
    if(settings.mfsk_message_words)add("--mfsk-message-words",*settings.mfsk_message_words?
        std::to_string(*settings.mfsk_message_words):"auto");
    if(settings.shift_hz)add("--shift",numeric(*settings.shift_hz));
    if(settings.doppler)add("--doppler",tuning::parse_doppler(*settings.doppler).canonical);
    if(settings.carrier)add("--carrier",settings.carrier->hz?numeric(*settings.carrier->hz):"auto");
    if(settings.fec_channel)add("--fec-channel",std::string(matrix::FecChannel::parse(*settings.fec_channel).text()));
    if(settings.fhss)add("--fhss",std::string(fhss::id(fhss::parse(*settings.fhss))));
    if(settings.fhss_dwell)add("--fhss-dwell",matrix_fhss_dwell(*settings.fhss_dwell));
    if(settings.fhss_list)add("--fhss-list",fhss::list_text(fhss::parse_matrix_list(*settings.fhss_list)));
    if(settings.fhss_lower)add("--fhss-lower",numeric(*fhss::parse_offset(*settings.fhss_lower,false)));
    if(settings.fhss_upper) {
        const auto offset=fhss::parse_offset(*settings.fhss_upper,true);
        add("--fhss-upper",offset?numeric(*offset):"Auto");
    }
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
