#include "application.hpp"
#include "controller.hpp"
#include "fast/controller.hpp"
#include "fast/presentation.hpp"
#include "fast/plots.hpp"
#include "fast/screen.hpp"
#include "datapump/execution.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/types.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/amateur_key.hpp"
#include "datapump/fast/attachment.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/tuning.hpp"
#include "fixture_keyfile.hpp"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <optional>
#include <random>
#include <sstream>
#include <thread>
using namespace datapump;
using namespace datapump::gui;
namespace {
void check(bool value,const char* message) {if(!value)throw Error(message);}
std::string fast_signal_log_label(const ui::Record& row) {
    if(row.cells.empty())return {};
    auto label=row.cells.front().text;
    if(row.cells.size()>1)label+=" · "+row.cells[1].text;
    return label;
}
void load_fast_amateur_signer(fast_ui::Controller& controller,const std::filesystem::path& path) {
    auto signer=fast::AmateurKey::generate();signer.save_signing(path);
    controller.select(ui::Field::fast_encryption,"amateur_auth");
    controller.activate(ui::Command::fast_open_key);const auto requests=controller.take_services();
    check(requests.size()==1,"Fast AMATEUR signer service unavailable");
    controller.complete_service({requests.front().id,false,path.string(),{}});
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!controller.enabled(ui::Command::fast_transmit)&&std::chrono::steady_clock::now()<deadline) {
        controller.poll();std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(controller.enabled(ui::Command::fast_transmit),"Fast AMATEUR signing key did not load");
}
std::size_t qam_catalog_count(const ui::FieldState& field) {
    return std::count_if(field.options.begin(),field.options.end(),[](const auto& option) {
        return !option.id.empty()&&std::all_of(option.id.begin(),option.id.end(),[](unsigned char c){return std::isdigit(c);});
    });
}
std::size_t fsk_catalog_count(const ui::FieldState& field) {
    return std::count_if(field.options.begin(),field.options.end(),[](const auto& option) {
        return option.id.ends_with("-FSK");
    });
}
constexpr auto wide_binary_fsk="2-125spacing_15.625rate-FSK";
void check_auto_snr(const ui::FieldState& snr,std::string_view id,std::string_view reference) {
    const auto label="Auto: Tested "+std::string(id)+"dB SNR "+std::string(reference)+"kHz bw";
    check(snr.selected==id&&snr.options.size()>1&&snr.options[1].id==id&&
        snr.options[1].label==label&&snr.options[1].enabled,
        "Fast Expected did not select the channel's Tested option");
}
void select_clean_tested(auto& gui,std::string_view id) {
    using F=ui::Field;
    gui.select(F::fast_sim_spread,"none");
    gui.select(F::fast_expected_snr,std::string(id));
}
bool cable_tested_single_carrier_available() {
    const auto crystal=tuning::parse_oscillator_preset("crystal");
    fast::ChannelAssumptions assumptions;
    assumptions.baseband_ppm=crystal.clock_error_ppm;
    assumptions.baseband_phase_rad_sqrt_s=crystal.phase_noise_degrees_per_sqrt_second*std::numbers::pi/180.;
    try {
        (void)fast::resolve_snr_preset(fast::Channel::wire,70.,assumptions,fast::OfdmPolicy::disabled);
        return true;
    } catch(const Error&) {
        return false;
    }
}
void policy_spread_recovery() {
    using F=ui::Field;using C=ui::Command;
    for(const auto* channel:{"wire","fm"}) {
        fast_ui::Controller controller([] {return false;});
        controller.select(F::fast_profile,channel);
        const bool wire=std::string_view(channel)=="wire";
        if(wire) {
            const auto& channels=controller.field(F::fast_profile).options;
            const auto entry=std::ranges::find(channels,std::string_view("wire"),&ui::Option::id);
            check(entry!=channels.end()&&entry->label=="Audio cable","Cable channel label still described an obsolete modulation default");
        }
        const auto tested=wire?"70":"62";
        const auto reference=wire?"17.45":"2.4";
        select_clean_tested(controller,tested);
        controller.edit(F::fast_text,"Spread recovery");
        const auto disabled=[&] {
            const auto& options=controller.field(F::fast_ofdm).options;
            const auto it=std::find_if(options.begin(),options.end(),[](const auto& option){return option.id=="disabled";});
            check(it!=options.end(),"Fast OFDM policy omitted Force Disable");
            return it->enabled;
        };
        if(wire)check(disabled()==cable_tested_single_carrier_available(),
            "Clean single-carrier admission differed from the channel resolver");
        const auto initial_detail=controller.field(F::fast_detail).text;
        controller.select(F::fast_sim_spread,"sub9-best");
        check_auto_snr(controller.field(F::fast_expected_snr),tested,reference);
        if(wire) {
            const auto& spread=controller.field(F::fast_sim_spread);
            check(spread.options.size()==1&&spread.options.front().id=="none"&&spread.options.front().enabled&&
                  spread.selected=="none"&&controller.field(F::fast_detail).text==initial_detail&&
                  controller.enabled(C::fast_transmit),
                "Audio Cable offered or accepted a nonzero spread");
            controller.select(F::fast_profile,"acoustic");
            controller.select(F::fast_sim_spread,"acoustic-worst");
            controller.select(F::fast_profile,"wire");
            check(spread.options.size()==1&&spread.selected=="none"&&controller.enabled(C::fast_transmit),
                "An acoustic spread leaked into Audio Cable");
            controller.select(F::fast_profile,"acoustic");
            check(spread.options.size()>1&&spread.selected=="acoustic-worst",
                "Selecting Audio Cable erased the retained acoustic spread");
            controller.close();continue;
        }
        const auto& spread=controller.field(F::fast_sim_spread);
        check(spread.options.size()==2&&spread.options[0].id=="none"&&spread.options[0].enabled&&
            spread.options[1].id=="hf-best"&&spread.options[1].label=="HF best 0.1Hz 0.5ms"&&
            spread.options[1].enabled&&spread.selected=="none"&&
            controller.field(F::fast_detail).text==initial_detail&&controller.enabled(C::fast_transmit),
            "FM did not offer exactly None and HF Best or accepted an unrelated spread");
        controller.select(F::fast_sim_spread,"hf-best");
        check(spread.selected=="hf-best"&&controller.enabled(C::fast_transmit),
            "HF Best did not resolve a usable FM waveform");
        check_auto_snr(controller.field(F::fast_expected_snr),"62","2.4");
        controller.select(F::fast_profile,"ssb");
        controller.select(F::fast_sim_spread,"aurora-worst");
        controller.select(F::fast_profile,"fm");
        check(spread.selected=="hf-best"&&controller.enabled(C::fast_transmit),
            "Switching channels erased FM's retained spread or imported the SSB spread");
        controller.select(F::fast_profile,"ssb");
        check(spread.selected=="aurora-worst","Switching to FM erased the SSB spread");
        controller.select(F::fast_profile,"fm");
        controller.select(F::fast_expected_snr,"62");
        controller.select(F::fast_sim_spread,"none");
        check(spread.selected=="none"&&controller.enabled(C::fast_transmit)&&
              controller.field(F::fast_detail).text==initial_detail,
            "Returning to None did not restore the clean FM Tested preset");
        controller.close();
    }

    fast_ui::Controller retained_policy([] {return false;});
    retained_policy.select(F::fast_profile,"acoustic");
    select_clean_tested(retained_policy,"25");
    retained_policy.edit(F::fast_text,"Retained policy");
    retained_policy.select(F::fast_ofdm,"disabled");
    check(retained_policy.field(F::fast_ofdm).selected=="disabled"&&retained_policy.enabled(C::fast_transmit),
        "The acoustic default did not admit Force Disable for the channel switch");
    retained_policy.select(F::fast_profile,"wire");
    retained_policy.select(F::fast_expected_snr,"70");
    const auto wire_single_carrier=cable_tested_single_carrier_available();
    check(retained_policy.field(F::fast_profile).selected=="wire"&&
          retained_policy.field(F::fast_ofdm).selected=="disabled"&&
          retained_policy.enabled(C::fast_listen)==wire_single_carrier&&
          retained_policy.enabled(C::fast_transmit)==wire_single_carrier,
        "Switching to cable with Force Disable did not reflect receiver admission");
    retained_policy.select(F::fast_ofdm,"auto");
    retained_policy.select(F::fast_expected_snr,"70");
    constexpr auto apsk_id="cable-apsk24";
    constexpr auto tested_apsk_id="configured-cable-apsk";
    check_auto_snr(retained_policy.field(F::fast_expected_snr),"70","17.45");
    check(retained_policy.field(F::fast_ofdm).selected=="auto"&&retained_policy.enabled(C::fast_transmit),
        "Returning to OFDM Auto did not recover the cable draft");
    check(retained_policy.field(F::fast_constellation).selected==tested_apsk_id&&
          retained_policy.field(F::fast_coding).selected=="six-sevenths"&&
          retained_policy.field(F::fast_detail).text.find("255 source cycles + 8 parity cycles")!=std::string::npos&&
          retained_policy.field(F::fast_detail).text.find("Single carrier · 24-bit APSK")!=std::string::npos,
        "Tested cable did not expose its 24-bit APSK waveform and long burst reserve");
    retained_policy.select(F::fast_expected_snr,"manual");
    check(retained_policy.field(F::fast_expected_snr).selected=="manual"&&
          retained_policy.field(F::fast_constellation).selected==tested_apsk_id&&
          retained_policy.field(F::fast_detail).text.find("70 dB expected SNR")!=std::string::npos&&
          retained_policy.enabled(C::fast_transmit),
        "Manual selection did not retain the active APSK waveform's required SNR declaration");
    retained_policy.select(F::fast_constellation,"1048576");
    check(retained_policy.field(F::fast_constellation).selected=="1048576"&&
          retained_policy.field(F::fast_detail).text.find("255 source cycles + 3 parity cycles")!=std::string::npos,
        "Selecting manual 20-bit cable did not restore its ordinary burst reserve");
    retained_policy.select(F::fast_constellation,"4194304");
    check(retained_policy.field(F::fast_constellation).selected=="4194304"&&
          retained_policy.field(F::fast_detail).text.find("255 source cycles + 4 parity cycles")!=std::string::npos,
        "Selecting manual 22-bit cable did not restore its long burst reserve");
    const auto apsk_option_enabled=[&]() -> std::optional<bool> {
        const auto& options=retained_policy.field(F::fast_constellation).options;
        const auto it=std::find_if(options.begin(),options.end(),[&](const auto& option) {
            return option.id==apsk_id;
        });
        if(it==options.end())return {};
        return it->enabled;
    };
    check(!apsk_option_enabled().has_value(),"Cable APSK was offered outside Developer mode");
    retained_policy.set_developer_mode(true);
    check(apsk_option_enabled()==true,"Cable APSK was not available with its 70 dB reference");
    retained_policy.select(F::fast_constellation,apsk_id);
    check(retained_policy.field(F::fast_constellation).selected==apsk_id&&
          retained_policy.field(F::fast_expected_snr).selected=="manual"&&
          retained_policy.field(F::fast_coding).selected=="five-sixths"&&
          !retained_policy.field(F::fast_coding).enabled&&
          retained_policy.field(F::fast_depth).selected=="16"&&
          !retained_policy.field(F::fast_symbol_rate).enabled&&
          retained_policy.field(F::fast_detail).text.find("Single carrier · 24-bit APSK")!=std::string::npos&&
          retained_policy.field(F::fast_detail).text.find("70 dB expected SNR")!=std::string::npos&&
          retained_policy.enabled(C::fast_transmit),
        "Selecting cable APSK did not preserve the fixed waveform and reference level");
    retained_policy.select(F::fast_ofdm,"disabled");
    retained_policy.select(F::fast_ofdm,"auto");
    check(retained_policy.field(F::fast_constellation).selected==apsk_id&&retained_policy.enabled(C::fast_transmit),
        "Changing the OFDM policy replaced the fixed APSK carrier");
    retained_policy.select(F::fast_constellation,"4194304");
    check(retained_policy.field(F::fast_coding).selected=="eight-ninths"&&
          retained_policy.field(F::fast_coding).enabled&&
          retained_policy.field(F::fast_detail).text.find("255 source cycles + 4 parity cycles")!=std::string::npos,
        "Switching APSK to manual QAM did not restore the normal cable geometry");
    retained_policy.select(F::fast_expected_snr,"70");
    check(retained_policy.field(F::fast_constellation).selected==tested_apsk_id&&
          retained_policy.field(F::fast_detail).text.find("Auto preset")!=std::string::npos,
        "Selecting Tested did not replace manual QAM with automatic 24-bit APSK");
    struct LowerCableApsk {const char* expected;const char* modulation;const char* coding;const char* rate;};
    for(const auto& choice:std::array{LowerCableApsk{"generous:40","13-bit APSK","five-sixths","5/6"},
                                     LowerCableApsk{"generous:50","16-bit APSK","six-sevenths","6/7"},
                                     LowerCableApsk{"generous:60","18-bit APSK","eight-ninths","8/9"},
                                     LowerCableApsk{"generous-baseline","19-bit APSK","six-sevenths","6/7"}}) {
        retained_policy.select(F::fast_expected_snr,choice.expected);
        const auto& constellation=retained_policy.field(F::fast_constellation);
        const auto current=std::ranges::find(constellation.options,constellation.selected,&ui::Option::id);
        const auto& coding=retained_policy.field(F::fast_coding);
        check(current!=constellation.options.end()&&!current->enabled&&
              current->label==std::string(choice.modulation)+" · LDPC "+choice.rate&&
              coding.selected==choice.coding&&!coding.enabled&&
              retained_policy.field(F::fast_detail).text.find(choice.modulation)!=std::string::npos&&
              apsk_option_enabled()==false&&retained_policy.enabled(C::fast_transmit),
            "The Generous cable controls did not show their resolved fixed APSK waveform");
        const auto selected=constellation.selected;
        retained_policy.select(F::fast_expected_snr,"manual");
        check(constellation.selected==selected&&coding.selected==choice.coding&&!coding.enabled&&
              retained_policy.field(F::fast_detail).text.find("dB expected SNR")!=std::string::npos&&
              retained_policy.enabled(C::fast_transmit),
            "Selecting Manual did not preserve the Generous APSK configuration and its SNR declaration");
    }
    retained_policy.select(F::fast_expected_snr,"70");
    retained_policy.select(F::fast_constellation,apsk_id);
    retained_policy.select(F::fast_profile,"acoustic");
    check(!apsk_option_enabled().has_value()&&retained_policy.field(F::fast_constellation).selected!=apsk_id,
        "Changing to the acoustic profile retained a cable-only APSK option or waveform");
    retained_policy.close();
}
void manual_qam_ofdm_policy() {
    using F=ui::Field;using C=ui::Command;
    fast_ui::Controller controller([] {return false;});
    controller.select(F::fast_profile,"fm");
    select_clean_tested(controller,"62");
    controller.edit(F::fast_text,"fox");
    const auto details_match_policy=[&](std::string_view clean_details,std::string_view order) {
        return controller.field(F::fast_detail).text.find(clean_details.find(" · OFDM · ")!=std::string::npos?
            " · OFDM · "+std::string(order)+"-QAM · ":" · Single carrier · "+std::string(order)+"-QAM · ")!=
            std::string::npos;
    };
    const auto clean_detail=controller.field(F::fast_detail).text;
    check_auto_snr(controller.field(F::fast_expected_snr),"62","2.4");

    controller.select(F::fast_constellation,"4");
    const auto& detail=controller.field(F::fast_detail);
    check(controller.field(F::fast_constellation).selected=="4"&&
          controller.field(F::fast_expected_snr).selected=="62"&&
          detail.text.find("Manual waveform")!=std::string::npos&&
          details_match_policy(clean_detail,"4")&&controller.enabled(C::fast_transmit),
        "Explicit FM 4-QAM did not select an admitted waveform");

    controller.select(F::fast_ofdm,"disabled");
    check(controller.field(F::fast_ofdm).selected=="disabled"&&
          controller.field(F::fast_constellation).selected=="4"&&
          detail.text.find("Single carrier")!=std::string::npos&&controller.enabled(C::fast_transmit),
        "Disabling OFDM changed the explicit QAM order or left OFDM active");

    controller.select(F::fast_ofdm,"auto");
    check(controller.field(F::fast_ofdm).selected=="auto"&&
          controller.field(F::fast_constellation).selected=="4"&&
          details_match_policy(clean_detail,"4")&&controller.enabled(C::fast_transmit),
        "Returning to Auto did not restore the manual FM 4-QAM waveform");

    controller.select(F::fast_ofdm,"disabled");
    controller.select(F::fast_constellation,"16");
    controller.select(F::fast_coding,"half");
    check(controller.field(F::fast_constellation).selected=="16"&&
          controller.field(F::fast_coding).selected=="half"&&
          detail.text.find("Single carrier")!=std::string::npos&&controller.enabled(C::fast_transmit),
        "Force Disable prevented changing the FM constellation or coding");
    controller.select(F::fast_ofdm,"auto");
    check(controller.field(F::fast_ofdm).selected=="auto"&&
          controller.field(F::fast_constellation).selected=="16"&&
          controller.field(F::fast_coding).selected=="half"&&
          details_match_policy(clean_detail,"16")&&controller.enabled(C::fast_transmit),
        "Returning to Auto discarded the constellation or coding edited while OFDM was disabled");

    controller.select(F::fast_constellation,"4");
    controller.select(F::fast_ofdm,"disabled");
    controller.select(F::fast_sim_spread,"sub9-best");
    check(controller.field(F::fast_sim_spread).selected=="none"&&controller.enabled(C::fast_transmit),
        "Selecting an unavailable spread changed the manual FM waveform");
    controller.select(F::fast_ofdm,"auto");
    check(controller.field(F::fast_ofdm).selected=="auto"&&
          controller.field(F::fast_constellation).selected=="4"&&details_match_policy(clean_detail,"4")&&
          controller.enabled(C::fast_transmit),"Unavailable spread prevented restoring OFDM Auto for manual FM QAM");
    controller.close();
}
void blocked_manual_qam_ofdm_policy() {
    using F=ui::Field;using C=ui::Command;
    fast_ui::Controller controller([] {return false;});
    select_clean_tested(controller,"22");
    controller.edit(F::fast_text,"fox");
    controller.select(F::fast_sim_spread,"hf-moderate");
    controller.select(F::fast_constellation,"4");
    const auto& detail=controller.field(F::fast_detail);
    check(controller.field(F::fast_expected_snr).selected=="22"&&
          detail.text.find("Manual waveform")!=std::string::npos&&
          detail.text.find(" · OFDM · 4-QAM · ")!=std::string::npos&&controller.enabled(C::fast_transmit),
        "HF Moderate did not retain the explicitly selected moving 4-QAM waveform");

    controller.select(F::fast_ofdm,"disabled");
    check(controller.field(F::fast_ofdm).selected=="disabled"&&
          controller.field(F::fast_constellation).selected=="4"&&!controller.enabled(C::fast_transmit),
        "Force Disable admitted an unqualified HF Moderate single-carrier QAM waveform");
    check(std::ranges::any_of(controller.field(F::fast_coding).options,[](const auto& option) {
        return option.id=="two-thirds"&&option.enabled;
    }),"The blocked manual QAM draft omitted the coding option used in this regression");
    controller.select(F::fast_coding,"two-thirds");
    check(controller.field(F::fast_ofdm).selected=="disabled"&&!controller.enabled(C::fast_transmit),
        "Editing coding re-enabled the retained OFDM waveform under Force Disable");

    controller.select(F::fast_ofdm,"auto");
    check(controller.field(F::fast_ofdm).selected=="auto"&&
          controller.field(F::fast_constellation).selected=="4"&&
          detail.text.find(" · OFDM · 4-QAM · ")!=std::string::npos&&controller.enabled(C::fast_transmit),
        "Returning to Auto did not recover the admitted HF Moderate QAM waveform");
    controller.close();
}
void fsk_constellation_ofdm_policy() {
    using F=ui::Field;using C=ui::Command;
    fast_ui::Controller controller([] {return false;});
    select_clean_tested(controller,"22");
    controller.edit(F::fast_text,"fox");
    controller.select(F::fast_sim_spread,"aurora-worst");

    const auto check_wide_choice=[&] {
        const auto& options=controller.field(F::fast_constellation).options;
        const auto wide=std::ranges::find(options,wide_binary_fsk,&ui::Option::id);
        check(wide!=options.end()&&wide->enabled&&
              wide->label=="2-FSK · 125.00 Hz spacing · 15.625 symbols/s"&&
              std::ranges::none_of(options,[](const auto& option) {
                  return option.id=="2-125spacing_15.625rate-32bank-FSK";
              })&&
              std::ranges::count_if(options,[](const auto& option) {
                  return option.label.starts_with("2-FSK · 125.00 Hz spacing")||
                      option.label.find("parallel groups")!=std::string::npos;
              })==1,
            "Wide 2-FSK was not a single enabled constellation choice independent of OFDM");
    };
    const auto check_resolved_geometry=[&](bool parallel) {
        const auto& detail=controller.field(F::fast_detail).text;
        check(controller.field(F::fast_profile).selected=="acoustic-short"&&
              controller.field(F::fast_constellation).selected==wide_binary_fsk&&
              controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
              detail.find("125.00 Hz tone spacing")!=std::string::npos&&
              (detail.find("parallel groups")!=std::string::npos)==parallel,
            parallel?"Auto did not resolve parallel transmission for the selected wide 2-FSK constellation":
                "Force Disable did not resolve single-group transmission for the selected wide 2-FSK constellation");
        check_wide_choice();
    };
    check(controller.field(F::fast_expected_snr).selected=="22"&&
          controller.field(F::fast_ofdm).selected=="auto", "Aurora Worst did not start at its Short Auto settings");
    check_resolved_geometry(true);
    const auto waveform_estimates=[&] {
        const auto& diagnostics=controller.field(F::fast_diagnostics).text;
        const auto bandwidth=diagnostics.find(" · BW ");
        check(diagnostics.starts_with("Steady ")&&bandwidth!=std::string::npos,
            "Wide 2-FSK did not report its resolved steady rate and bandwidth");
        return std::pair{diagnostics.substr(0,diagnostics.find(" · Shannon")),diagnostics.substr(bandwidth)};
    };
    const auto parallel_estimates=waveform_estimates();

    controller.select(F::fast_ofdm,"disabled");
    check(controller.field(F::fast_ofdm).selected=="disabled","Force Disable did not apply to the same channel");
    check_wide_choice();
    controller.select(F::fast_constellation,wide_binary_fsk);
    check_resolved_geometry(false);
    const auto single_estimates=waveform_estimates();
    check(single_estimates.first!=parallel_estimates.first&&single_estimates.second!=parallel_estimates.second,
        "Forcing one FSK group retained the parallel rate and bandwidth estimates");

    controller.select(F::fast_ofdm,"auto");
    check(controller.field(F::fast_ofdm).selected=="auto"&&
          waveform_estimates()==parallel_estimates,
        "Returning to Auto did not restore the parallel estimates on the same channel");
    check_resolved_geometry(true);
    controller.select(F::fast_ofdm,"disabled");
    check_resolved_geometry(false);
    controller.select(F::fast_ofdm,"auto");
    check_resolved_geometry(true);
    check(waveform_estimates()==parallel_estimates,"A second policy round trip changed the parallel estimates");

    controller.select(F::fast_sim_spread,"ft8-disturbed");
    check(controller.field(F::fast_sim_spread).selected=="ft8-disturbed",
        "The alternate spread was not applied to the selected constellation");
    check_resolved_geometry(true);
    controller.close();
}
void acoustic_hf_moderate() {
    using F=ui::Field;using C=ui::Command;
    struct Case {const char* profile;const char* snr;const char* shift_oscillator;};
    constexpr std::array cases{Case{"acoustic-short","22","ic-7100"},Case{"acoustic","25","crystal"}};
    for(const auto& item:cases) {
        unsigned acquisitions=0;
        fast_ui::Controller controller([&] {++acquisitions;return false;});
        controller.set_developer_mode(true);
        controller.select(F::fast_profile,item.profile);
        select_clean_tested(controller,item.snr);
        controller.select(F::fast_sim_baseband_oscillator,"crystal");
        controller.select(F::fast_sim_shift_oscillator,item.shift_oscillator);
        controller.select(F::fast_sim_selective,"off");
        controller.edit(F::fast_sim_margin,"1");
        controller.edit(F::fast_sim_shift_hz,"0");
        controller.edit(F::fast_text,"HF Moderate acoustic draft");
        const auto clean_airtime=controller.field(F::fast_airtime).text;
        const auto clean_rate=controller.field(F::fast_diagnostics).text;
        check(controller.field(F::fast_simulation).selected=="live"&&
              controller.field(F::fast_ofdm).selected=="auto"&&controller.enabled(C::fast_transmit)&&
              controller.field(F::fast_detail).text.find(" · OFDM · ")!=std::string::npos,
            "The matching clean acoustic configuration did not start in OFDM Auto");

        controller.select(F::fast_sim_spread,"hf-moderate");
        const auto& snr=controller.field(F::fast_expected_snr);
        const auto choice=std::ranges::find(snr.options,std::string_view(item.snr),[](const auto& option) {
            return std::string_view(option.id);
        });
        const bool short_profile=std::string_view(item.profile)=="acoustic-short";
        constexpr auto binary="2-62.5spacing_31.25rate-FSK";
        constexpr auto parallel=wide_binary_fsk;
        const auto diagnostic=std::string(item.profile)+" HF Moderate did not select the qualified waveform at its Expected SNR: "+
            controller.field(F::fast_status).text;
        check(controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
              snr.selected==item.snr&&choice!=snr.options.end()&&choice->enabled&&
              choice->label.find("unsupported")==std::string::npos&&
              controller.field(F::fast_constellation).selected==parallel&&
              controller.field(F::fast_detail).text.find("32 parallel groups")!=std::string::npos,
            diagnostic.c_str());
        check(controller.field(F::fast_airtime).text.starts_with("Transmit ≈ ")&&
              controller.field(F::fast_airtime).text!=clean_airtime&&
              controller.field(F::fast_diagnostics).text.starts_with("Steady ")&&
              controller.field(F::fast_diagnostics).text!=clean_rate,
            "HF Moderate displayed the previous OFDM airtime or rate");

        controller.select(F::fast_sim_spread,"hf-worst");
        check(controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
              controller.field(F::fast_expected_snr).selected==item.snr&&
              controller.field(F::fast_constellation).selected==parallel,
            "Acoustic HF Worst did not select its admitted FSK fallback");
        controller.select(F::fast_sim_spread,"aurora-worst");
        check(controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
              controller.field(F::fast_expected_snr).selected==item.snr&&
              controller.field(F::fast_constellation).selected==parallel,
            "Acoustic Aurora Worst did not prefer parallel FSK");
        if(short_profile) {
            controller.select(F::fast_ofdm,"disabled");
            check(controller.field(F::fast_constellation).selected==binary&&
                  controller.field(F::fast_expected_snr).selected==item.snr,
                "Force Disable did not select the admitted single-group Aurora fallback");
            controller.select(F::fast_ofdm,"auto");
        }
        controller.edit(F::fast_sim_margin,"1.2");
        check(controller.enabled(C::fast_transmit)&&controller.field(F::fast_constellation).selected==parallel,
            "Acoustic Aurora Worst lost its supported 1.20x margin");
        controller.edit(F::fast_sim_margin,"1.21");
        check(!controller.enabled(C::fast_transmit)&&!controller.enabled(C::fast_listen)&&
              controller.field(F::fast_expected_snr).enabled&&controller.field(F::fast_expected_snr).selected==item.snr&&
              !controller.field(F::fast_airtime).text.starts_with("Transmit ≈ ")&&
              !controller.field(F::fast_diagnostics).text.starts_with("Steady ")&&
              controller.field(F::fast_detail).text.find("Steady modem payload:")==std::string::npos,
            "A rejected acoustic declaration displayed estimates for the previously admitted waveform");
        controller.edit(F::fast_sim_margin,"1");
        controller.select(F::fast_expected_snr,"generous:10");
        const auto& selected_constellation=controller.field(F::fast_constellation);
        const auto active_option=std::ranges::find(selected_constellation.options,selected_constellation.selected,&ui::Option::id);
        check(controller.enabled(C::fast_transmit)&&selected_constellation.selected==parallel&&
              active_option!=selected_constellation.options.end()&&active_option->enabled,
            "Acoustic Aurora Worst Generous disabled its active FSK alphabet in the constellation menu");
        controller.select(F::fast_expected_snr,item.snr);
        controller.select(F::fast_sim_spread,"none");
        check(controller.enabled(C::fast_transmit)&&acquisitions==0&&
              controller.field(F::fast_expected_snr).selected==item.snr&&
              controller.field(F::fast_detail).text.find(" · OFDM · ")!=std::string::npos&&
              controller.field(F::fast_airtime).text==clean_airtime&&controller.field(F::fast_diagnostics).text==clean_rate,
            "Clearing a rejected acoustic declaration did not restore the original OFDM metrics");
        controller.select(F::fast_sim_spread,"aurora-best");
        check(controller.enabled(C::fast_transmit)&&
              controller.field(F::fast_constellation).selected==parallel,
            "Acoustic Aurora Best did not select the room-qualified FSK bank");
        controller.select(F::fast_constellation,std::string(parallel));
        check(controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
              controller.field(F::fast_constellation).selected==parallel,
            "Acoustic Aurora Best could not choose the parallel FSK fallback");
        if(short_profile) {
            controller.select(F::fast_expected_snr,item.snr);
            controller.select(F::fast_sim_spread,"hf-midlatitude-moderate");
            check(controller.enabled(C::fast_transmit)&&controller.field(F::fast_constellation).selected=="4"&&
                  controller.field(F::fast_detail).text.find("85.3 ms equalizer memory · 170.7 ms blocks")!=std::string::npos,
                "Short HF Typical Auto did not select the larger 4-QAM delay aperture");
            controller.select(F::fast_ofdm,"disabled");
            check(controller.enabled(C::fast_transmit)&&controller.field(F::fast_constellation).selected=="4"&&
                  controller.field(F::fast_detail).text.find("125.00 symbols/s · 1500 Hz carrier")!=std::string::npos,
                "Short HF Typical lost the lower-band 4-QAM waveform when OFDM was disabled");
            controller.select(F::fast_ofdm,"auto");
            check(controller.enabled(C::fast_transmit)&&
                  controller.field(F::fast_detail).text.find("85.3 ms equalizer memory · 170.7 ms blocks")!=std::string::npos,
                "Short HF Typical did not restore its larger delay aperture on returning to OFDM Auto");
            controller.select(F::fast_sim_spread,"ft8-disturbed");
            const auto& hf_detail=controller.field(F::fast_detail).text;
            check(controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
                  controller.field(F::fast_expected_snr).selected==item.snr&&
                  controller.field(F::fast_constellation).selected==parallel&&
                  hf_detail.find("32 parallel groups")!=std::string::npos&&
                  controller.field(F::fast_diagnostics).text.find("36.2 bit/s")!=std::string::npos,
                "Short HF Common Tested did not select the faster 32-pair FSK bank");
            controller.select(F::fast_ofdm,"disabled");
            check(controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
                  controller.field(F::fast_expected_snr).selected==item.snr&&
                  controller.field(F::fast_constellation).selected=="4"&&
                  hf_detail.find("125.00 symbols/s · 1500 Hz carrier")!=std::string::npos&&
                  hf_detail.find(" · OFDM · ")==std::string::npos,
                "Short HF Common Tested lost its tracked 4-QAM preset with OFDM disabled");
            controller.select(F::fast_ofdm,"auto");
            controller.select(F::fast_sim_spread,"eme-focused");
            check(controller.enabled(C::fast_transmit)&&controller.field(F::fast_constellation).selected==parallel,
                "Short EME Focused Auto did not select its acoustic-room fallback");
            controller.select(F::fast_constellation,"4");
            check(controller.enabled(C::fast_transmit)&&
                  controller.field(F::fast_detail).text.find(" · OFDM · 4-QAM · ")!=std::string::npos,
                "Short EME Focused lost explicit coherent selection");
        }
        controller.close();
    }
}
void rate_and_spectrum_presentation() {
    auto profile=fast::resolve_snr_preset(fast::Channel::wire,70).profile;
    const auto payload=fast_ui::expected_modem_bitrate(profile,false);
    check(payload>0&&payload<fast::gross_bitrate(profile)*fast::code_rate_value(profile.code_rate),
        "Displayed expected rate omitted outer parity, integrity or modem framing");
    const auto systematic=(fast::capacity_information_bytes(profile)&~std::size_t{1})-
        2*fast::capacity_parity_symbols(profile)-(profile.burst_parity_cycles?32:0);
    const auto public_slots=systematic-32-1;
    const auto private_slots=((systematic-32)/16)*16-1;
    check(std::abs(fast_ui::expected_modem_bitrate(profile,true)/payload-
          static_cast<double>(private_slots)/static_cast<double>(public_slots))<1e-12,
        "Displayed private payload bitrate did not use the fixed ciphertext area and framing");
    for(const auto channel:{fast::Channel::ssb,fast::Channel::fm,fast::Channel::acoustic_short}) {
        const auto snr=fast::default_expected_snr(channel);
        const auto candidate=fast::resolve_snr_preset(channel,snr).profile;
        const auto rate=fast_ui::expected_modem_bitrate(candidate,false);
        check(rate>0&&fast_ui::expected_modem_rate_label(rate).find("0.00 kbit/s")==std::string::npos,
            "A radio or short-acoustic profile displayed a zero or rounded-away expected rate");
    }
    auto slow_fsk=fast::profile(fast::Channel::acoustic_short);
    fast::apply_fsk_mode(slow_fsk,"2-62.5spacing_31.25rate-FSK");
    const auto slow_fsk_rate=fast_ui::expected_modem_bitrate(slow_fsk,false);
    check(slow_fsk_rate>0&&fast_ui::expected_modem_rate_label(slow_fsk_rate).find("bit/s")!=std::string::npos,
        "A low-rate FSK mode was rounded to 0.00 kbit/s instead of showing its payload bit rate");
    using Clock=fast::Telemetry::Clock;
    const auto now=Clock::now();
    auto d=std::make_shared<fast::Diagnostics>();
    d->sample_rate=48000;d->samples=48000;d->waveform_count=1024;d->captured_at=now;
    d->spectrum_valid=true;d->spectrum_db.fill(-60);
    fast::Snapshot simultaneous;simultaneous.loopback_test=simultaneous.transmitting=simultaneous.active=true;
    simultaneous.diagnostics=d;
    check(fast_ui::fresh_input(*d,now)&&!fast_ui::loopback_signal_snr(simultaneous,now),
        "Unacquired noise spectrum fabricated a signal SNR");
    d->acquired=true;d->last_loopback_snr=fast::LoopbackSnrEstimate{-3,-42,17500,40000};
    check(fast_ui::loopback_signal_snr(simultaneous,now).has_value(),
        "Captured RX telemetry could not expose SNR while a loopback snapshot also reports transmission");
    simultaneous.capture_gain_adjustments=1;
    check(!fast_ui::loopback_signal_snr(simultaneous,now),
        "Loopback SNR compared signal and pre-test noise after a hardware gain change");
    simultaneous.capture_gain_adjustments=0;
    simultaneous.capture_gain_startup_status="Started at maximum capture volume";
    check(!fast_ui::loopback_signal_snr(simultaneous,now),
        "Loopback SNR assumed the other channel stayed fixed when startup matched the first channel's gain");
    simultaneous.capture_gain_startup_status={};
    check(!fast_ui::loopback_signal_snr(simultaneous,now+std::chrono::seconds(3)),
        "Stalled capture displayed a current loopback SNR");
    d->transmitting=true;
    check(!fast_ui::loopback_signal_snr(simultaneous,now),"TX spectrum was labeled receiver SNR");
    d->transmitting=false;simultaneous.active=false;
    check(fast_ui::loopback_signal_snr(simultaneous,now+std::chrono::seconds(3)).has_value(),
        "Completed loopback lost its retained signal estimate");
    simultaneous.cancelled=true;
    check(!fast_ui::loopback_signal_snr(simultaneous,now),"Cancelled test retained a signal estimate");
    Application app({});
    check(app.field(ui::Field::fast_mode).selected=="fast"&&
          app.field(ui::Field::fast_profile).selected=="acoustic-short"&&
          app.field(ui::Field::fast_sim_spread).selected=="acoustic-worst"&&
          app.field(ui::Field::fast_expected_snr).selected=="generous:10",
        "Ordinary launch did not default to Fast Short Acoustic Worst at Generous 10 dB");
    app.close();
    unsigned attempts=0;
    fast_ui::Controller invalid([&] {++attempts;return true;});
    invalid.edit(ui::Field::fast_device,"");invalid.set_selected(true);
    for(unsigned i=0;i<10;++i)invalid.poll();
    check(attempts==1&&!invalid.active(),"Invalid audio configuration retried on every continuous-listen poll");
    invalid.close();
}
void damaged_reception_presentation() {
    fast::Snapshot s;s.revision=1;s.active=true;s.listening=true;
    s.failed_cycles=1;s.checksum_groups=2;s.verified_bytes=4096;
    check(fast_ui::transfer_stage(s)=="RECEIVING / MISSING DATA",
        "Recoverable cycle damage was presented as a stopped receiver");
    auto label=fast_ui::integrity_label(s);
    check(label.find("2 checksum-verified groups")!=std::string::npos&&
        label.find("1 damaged cycle")!=std::string::npos&&
        label.find("decoding continues; awaiting physical end")!=std::string::npos,
        "Missing-data presentation lost verified progress or physical-end gating");
    ++s.checksum_groups;
    check(fast_ui::integrity_label(s).find("3 checksum-verified groups")!=std::string::npos,
        "Later verified data did not advance damaged-reception presentation");
    s.decoding_stopped=true;
    check(fast_ui::transfer_stage(s)=="RECEIVING / DECODING STOPPED"&&
        fast_ui::integrity_label(s).find("decoding stopped; awaiting physical end")!=std::string::npos,
        "Fatal stop was confused with recoverable coding damage");
    s.decoding_stopped=false;s.active=false;s.listening=false;s.physical_complete=true;
    check(fast_ui::transfer_stage(s)=="INCOMPLETE"&&
        fast_ui::integrity_label(s).find("received bytes available")==std::string::npos,
        "A file with missing data was presented as complete");
    fast::Snapshot finishing;finishing.physical_complete=finishing.complete=finishing.active=true;
    check(fast_ui::transfer_stage(finishing)=="RECEIVED · checksum verified, unauthenticated",
        "A physically completed result was still presented as pending during worker cleanup");
    finishing.simulated=true;
    check(fast_ui::transfer_stage(finishing)=="SIMULATED · checksum verified, unauthenticated",
        "A completed simulation was presented as a live reception");
    fast::Snapshot replay;replay.simulated=replay.transmitting=replay.active=true;replay.failed_cycles=1;
    check(fast_ui::transfer_stage(replay)=="SIMULATING / MISSING DATA",
        "Simulation transmission state hid receiver damage");
    fast::Snapshot loopback;loopback.loopback_test=loopback.transmitting=loopback.active=true;
    loopback.noise=true;
    check(fast_ui::transfer_stage(loopback)=="LOOPBACK TEST / CAPTURING AND CHECKING",
        "Loopback test was presented as ordinary transmit or receive traffic");
    loopback.complete=loopback.physical_complete=true;loopback.authenticated=true;
    check(fast_ui::transfer_stage(loopback)=="LOOPBACK TEST · authenticated"&&
          fast_ui::integrity_label(loopback).find("LOOPBACK TEST · ")==0&&
          fast_ui::integrity_label(loopback).find("test validated")!=std::string::npos,
        "Completed loopback results revealed the local noise source");
    s.cancelled=true;
    check(fast_ui::transfer_stage(s)=="CANCELLED · no completion implied",
        "Damaged reception hid the explicit cancellation state");
}
const ui::Control& control(ui::Field field);
void fast_channel_defaults() {
    using F=ui::Field;using C=ui::Command;
    fast_ui::Controller controller([] {return false;});
    controller.edit(F::fast_text,"Check channel defaults");
    for(const auto* channel:{"acoustic-short","ssb","fm","acoustic","wire"}) {
        controller.select(F::fast_profile,channel);
        const std::string_view name=channel;
        const bool ssb=name=="ssb",fm=name=="fm",radio=ssb||fm,wire=name=="wire";
        const auto expected_id=radio?"generous:30":wire?"generous:50":"generous:10";
        const auto spread_id=radio?"hf-best":wire?"none":"acoustic-worst";
        const auto expected_label=radio?"Auto: Generous -00%bw 30dB SNR 2.4kHz bw":
            wire?"Auto: Generous -00%bw 50dB SNR 17.45kHz bw":"Auto: Generous -20%bw 10dB SNR 17.5kHz bw";
        const auto& expected=controller.field(F::fast_expected_snr);
        const auto row=std::ranges::find(expected.options,expected_id,&ui::Option::id);
        check(controller.field(F::fast_sim_spread).selected==spread_id&&expected.selected==expected_id&&
              row!=expected.options.end()&&row->enabled&&row->label==expected_label,
            "A Fast channel did not select its admitted default spread and Expected choice");
        check(controller.field(F::fast_detail).text.find(name=="acoustic-short"?
                  "20% Generous reserve, rounded up":"40% Generous reserve, rounded up")!=std::string::npos,
            "Fast Modem details omitted the scheduled preamble reserve");
        check(controller.field(F::fast_sim_baseband_oscillator).selected=="crystal"&&
              controller.field(F::fast_sim_shift_oscillator).selected==(radio?"ic-7100":"crystal")&&
              controller.field(F::fast_sim_margin).text=="1"&&
              controller.field(F::fast_sim_shift_hz).text==(ssb?"54000000":fm?"450000000":"0")&&
              controller.enabled(C::fast_transmit),
            "A Fast channel has incorrect oscillator defaults or its default declarations blocked transmission");
        check((controller.field(F::fast_diagnostics).text.find(ssb?"RF tuning allowance ±54 Hz":
                  fm?"RF tuning allowance ±450 Hz":"RF tuning allowance")!=std::string::npos)==radio,
            "The radio preset did not report the pre-tune RF allowance separately from audio");
    }
    controller.select(F::fast_profile,"ssb");
    controller.set_developer_mode(true);
    controller.edit(F::fast_sim_shift_hz,"54000001");
    check(controller.field(F::fast_sim_shift_oscillator).selected=="ic-7100",
        "SSB did not retain the IC-7100 oscillator above 54 MHz");
    controller.select(F::fast_profile,"acoustic-short");
    controller.select(F::fast_profile,"ssb");
    controller.edit(F::fast_sim_shift_hz,"53000000");
    check(controller.field(F::fast_sim_shift_oscillator).selected=="ic-7100",
        "SSB did not retain the IC-7100 oscillator below 54 MHz after a profile switch");
    controller.select(F::fast_sim_shift_oscillator,"cb-ssb");
    controller.edit(F::fast_sim_margin,"2");
    controller.edit(F::fast_sim_shift_hz,"145000000");
    controller.select(F::fast_simulation,"loopback");
    controller.select(F::fast_simulation,"live");
    controller.select(F::fast_profile,"fm");
    check(controller.field(F::fast_sim_shift_oscillator).selected=="ic-7100"&&
          controller.field(F::fast_sim_margin).text=="1"&&
          controller.field(F::fast_sim_shift_hz).text=="450000000",
        "An editable SSB declaration changed the separate FM defaults");
    controller.select(F::fast_profile,"ssb");
    check(controller.field(F::fast_sim_shift_oscillator).selected=="cb-ssb"&&
          controller.field(F::fast_sim_margin).text=="2"&&
          controller.field(F::fast_sim_shift_hz).text=="145000000",
        "Reopening SSB erased the deliberate local oscillator overrides");
    controller.close();
}
void fast_suite_controls() {
    using F=ui::Field;using C=ui::Command;
    const auto estimated_seconds=[](std::string_view label) {
        constexpr std::string_view separator=" · ≈ ", suffix=" audio";
        const auto marker=label.find(separator);
        check(marker!=std::string_view::npos&&label.ends_with(suffix),
              "Fast suite action did not show an audio time estimate");
        const auto start=marker+separator.size();
        std::istringstream time(std::string(label.substr(start,label.size()-suffix.size()-start)));
        std::uint64_t total=0,amount=0;
        char unit='\0';
        while(time>>amount>>unit) {
            switch(unit) {
            case 'd':total+=amount*86400;break;
            case 'h':total+=amount*3600;break;
            case 'm':total+=amount*60;break;
            case 's':total+=amount;break;
            default:throw Error("Fast suite estimate contains an unknown time unit");
            }
        }
        check(total>0,"Fast suite estimate is not positive");
        return total;
    };
    const auto& editor=control(F::fast_suite_log);
    check(editor.page==ui::Page::fast_simulation&&editor.panel==ui::Slot::fast_suite_frame&&
          editor.kind==ui::Kind::text&&editor.multiline&&editor.scrollable&&!editor.read_only,
          "Fast test suite log is not an editable, scrollable multiline field in its Sim / live panel");
    const auto& noise=control(F::fast_suite_noise);
    check(noise.kind==ui::Kind::toggle&&noise.page==editor.page&&noise.panel==editor.panel,
        "The Expected noise checkbox is missing from the test suite panel");
    for(const auto command:{C::fast_suite_spreads,C::fast_suite_expected,C::fast_suite_channels}) {
        const auto& controls=ui::console_screen();
        check(std::ranges::any_of(controls,[&](const auto& item) {
            return item.page==editor.page&&item.panel==editor.panel&&item.kind==ui::Kind::action&&item.command==command;
        }),"Fast test suite panel omitted a requested scope action");
    }
    const auto wait=[](fast_ui::Controller& controller,const auto& ready,const char* failure) {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        while(!ready()) {
            controller.poll();
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(failure)+". "+controller.field(F::fast_suite_log).text);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
    const auto suite_estimate=[&](fast_ui::Controller& controller,C command) {
        auto label=controller.command_label(command);
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        while(label.find("Estimating…")!=std::string::npos&&std::chrono::steady_clock::now()<deadline) {
            controller.poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            label=controller.command_label(command);
        }
        check(label.find("Estimating…")==std::string::npos,
              "Fast suite estimate did not finish asynchronously");
        return label;
    };
    const auto count_lines=[](std::string_view log,std::string_view prefix) {
        std::size_t count=0;
        for(std::size_t start=0;start<log.size();) {
            if(log.substr(start).starts_with(prefix))++count;
            const auto end=log.find('\n',start);
            if(end==std::string_view::npos)break;
            start=end+1;
        }
        return count;
    };

    unsigned audio_requests=0;
    fast_ui::Controller simulation([&] {++audio_requests;return false;},true);
    simulation.set_developer_mode(true);
    simulation.select(F::fast_profile,"wire");
    simulation.select(F::fast_sim_baseband_oscillator,"off");
    simulation.select(F::fast_sim_shift_oscillator,"off");
    simulation.edit(F::fast_sim_noise,"off");
    simulation.select(F::fast_expected_snr,"generous-baseline");
    check(simulation.field(F::fast_expected_snr).selected=="generous-baseline"&&
          simulation.field(F::fast_suite_noise).enabled&&!simulation.field(F::fast_suite_noise).checked,
        "The suite noise must be available in Simulation and start off");
    for(const auto command:{C::fast_suite_spreads,C::fast_suite_expected,C::fast_suite_channels})
        check(simulation.command_label(command).ends_with(" · select source"),
              "Fast suite action offered an estimate without a source");
    simulation.edit(F::fast_text,"fox");
    simulation.set_selected(true);
    check(simulation.enabled(C::fast_suite_spreads)&&simulation.enabled(C::fast_suite_expected)&&
          simulation.enabled(C::fast_suite_channels)&&simulation.command_label(C::fast_suite_spreads).starts_with("Simulate"),
          "Fast simulation did not offer mode-aware suite actions");
    const auto spread_count=simulation.field(F::fast_sim_spread).options.size();
    const auto expected=simulation.field(F::fast_expected_snr).selected;
    const auto waveform=simulation.field(F::fast_detail).text;
    const auto first_label=simulation.command_label(C::fast_suite_channels);
    check(first_label.find("Estimating…")!=std::string::npos,
          "Fast suite estimate was calculated synchronously instead of being queued");
    const auto spread_seconds=estimated_seconds(suite_estimate(simulation,C::fast_suite_spreads));
    const auto expected_seconds=estimated_seconds(suite_estimate(simulation,C::fast_suite_expected));
    const auto channel_seconds=estimated_seconds(suite_estimate(simulation,C::fast_suite_channels));
    check(spread_seconds<expected_seconds&&expected_seconds<channel_seconds,
          "Fast suite estimates did not increase with the runnable scope");
    const auto& airtime=simulation.field(F::fast_airtime).text;
    constexpr std::string_view ordinary_prefix="Transmit ≈ ";
    check(airtime.starts_with(ordinary_prefix),"Fast ordinary action did not show an audio time estimate");
    const auto ordinary_seconds=std::stod(airtime.substr(ordinary_prefix.size()));
    check(std::abs(static_cast<double>(spread_seconds)-ordinary_seconds)<2.,
          "The Wire suite estimate did not match the single runnable spread");
    check(simulation.field(F::fast_profile).selected=="wire"&&simulation.field(F::fast_sim_spread).selected=="none"&&
          simulation.field(F::fast_expected_snr).selected==expected&&simulation.field(F::fast_detail).text==waveform&&
          simulation.field(F::fast_history).records.empty()&&audio_requests==0,
          "Estimating the Fast suite affected the active draft or tried to acquire audio");
    std::mt19937 random(42);
    std::string long_text(fast::text_byte_limit,' ');
    for(auto& letter:long_text)letter=static_cast<char>(' '+random()%95);
    simulation.edit(F::fast_text,long_text);
    const auto long_text_label=simulation.command_label(C::fast_suite_channels);
    check(long_text_label.find("Estimating…")!=std::string::npos,
          "Changing the source did not invalidate and queue a fresh suite estimate");
    simulation.poll();
    simulation.edit(F::fast_text,"fox");
    check(simulation.command_label(C::fast_suite_channels).find("Estimating…")!=std::string::npos,
          "A source edit during estimation did not invalidate the in-flight result");
    check(estimated_seconds(suite_estimate(simulation,C::fast_suite_channels))==channel_seconds,
          "A stale suite estimate was published for the previous source");
    simulation.edit(F::fast_text,long_text);
    check(estimated_seconds(suite_estimate(simulation,C::fast_suite_channels))>channel_seconds,
          "Fast suite estimate did not update when the selected source grew");
    simulation.edit(F::fast_text,"fox");
    const auto path=std::filesystem::temp_directory_path()/("fast-suite-estimate-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct RemoveEstimateSource {std::filesystem::path path;~RemoveEstimateSource(){
        std::error_code error;std::filesystem::remove(path,error);
    }} cleanup{path};
    {std::ofstream output(path,std::ios::binary);output<<"attachment";}
    simulation.activate(C::fast_choose_file);
    const auto file_requests=simulation.take_services();
    check(file_requests.size()==1,"Fast suite estimate fixture could not open the file picker");
    simulation.complete_service({file_requests.front().id,false,path.string(),{}});
    check(suite_estimate(simulation,C::fast_suite_channels).ends_with(" · no runnable cases"),
          "Fast suite estimated a public attachment that cannot be sent");
    simulation.set_shellcode_mode(true);
    check(suite_estimate(simulation,C::fast_suite_spreads).find(" · ≤ ")!=std::string::npos,
          "Fast suite did not show an upper audio bound for the permitted attachment");
    simulation.set_shellcode_mode(false);
    simulation.activate(C::fast_use_text);
    check(estimated_seconds(suite_estimate(simulation,C::fast_suite_channels))==channel_seconds,
          "Fast suite did not restore the selected text estimate when switching source type");
    simulation.edit(F::fast_text,fast::attachment::prefix("attachment.bin")+"data");
    check(suite_estimate(simulation,C::fast_suite_channels).ends_with(" · no runnable cases"),
          "Fast suite estimated text containing a disallowed public attachment");
    simulation.edit(F::fast_text,"fox");
    const auto log=[&]() -> const std::string& {return simulation.field(F::fast_suite_log).text;};
    simulation.edit(F::fast_suite_log,"Operator note\n");
    simulation.toggle(F::fast_suite_noise,true);
    simulation.activate(C::fast_suite_spreads);
    check(simulation.enabled(C::fast_cancel)&&!simulation.enabled(C::fast_suite_expected)&&
          !simulation.field(F::fast_suite_noise).enabled,
          "The Fast suite did not lock its starting settings or allow cancellation");
    wait(simulation,[&] {return log().find("Executable SHA-256")!=std::string::npos;},
         "Fast test suite did not log its executable identity");
    simulation.edit(F::fast_suite_log,"Edited operator note\n"+log());
    wait(simulation,[&] {return log().find("Suite finished")!=std::string::npos;},
         "Fast Wire simulation suite did not finish");
    check(log().starts_with("Edited operator note\nOperator note\n"),"Suite output replaced edits to the log");
    const auto checksum_label=log().find("Executable SHA-256");
    const auto checksum=log().find_first_not_of(" :\t",checksum_label+std::string_view("Executable SHA-256").size());
    check(checksum!=std::string::npos&&checksum+64<=log().size()&&
          std::ranges::all_of(std::string_view(log()).substr(checksum,64),[](unsigned char c){return std::isxdigit(c)!=0;})&&
          (checksum+64==log().size()||std::isxdigit(static_cast<unsigned char>(log()[checksum+64]))==0),
          "Suite log did not contain a complete hexadecimal executable checksum");
    check(spread_count==1&&count_lines(log(),"Case ")==1&&count_lines(log(),"SKIPPED")==0&&
          log().find("None 0Hz 0ms")!=std::string::npos,
          "The Audio Cable suite did not run only the None spread");
    const auto& rows=simulation.field(F::fast_history).records;
    check(rows.size()==1&&rows.front().cells.size()==2&&rows.front().cells.front().text.find("SIMULATED")!=std::string::npos&&
          rows.front().cells[1].text=="Received text: fox"&&log().find(fast_signal_log_label(rows.front()))!=std::string::npos,
          "The suite did not log the ordinary simulated Signals result");
    check(log().find("Waveform epoch: ")!=std::string::npos&&log().find("Channel seed: ")!=std::string::npos&&
          log().find("Receiver: acquired · Physical completion: yes · LDPC failed: ")!=std::string::npos,
          "The simulated suite did not report the replay epoch and receiver outcome");
    check(log().find("Input gain")==std::string::npos&&log().find("Exclusive input gain")==std::string::npos,
          "The simulated suite presented hardware gain findings");
    check(log().find("Suite flat noise: cryptographically random · 70 dB over 17450 Hz")!=std::string::npos&&
          log().find("Added noise: ")!=std::string::npos&&simulation.field(F::fast_suite_noise).checked&&
          simulation.field(F::fast_suite_noise).enabled,
        "The suite did not use the named Generous SNR or retain its test-only noise setting");
    check(simulation.field(F::fast_sim_spread).selected=="none"&&simulation.field(F::fast_expected_snr).selected==expected&&
          simulation.field(F::fast_profile).selected=="wire"&&simulation.field(F::fast_detail).text==waveform&&
          simulation.field(F::fast_text).text=="fox"&&audio_requests==0&&!simulation.enabled(C::fast_cancel),
          "The simulation suite changed the starting controls or requested an audio device");

    simulation.select(F::fast_expected_snr,"generous:40");
    simulation.select(F::fast_sim_link_preset,"audio-cable");
    simulation.edit(F::fast_suite_log,{});
    check(simulation.enabled(C::fast_suite_spreads)&&simulation.field(F::fast_suite_noise).checked,
          "Selecting the cable budget blocked the single-spread suite or dropped its independent noise setting");
    simulation.activate(C::fast_suite_spreads);
    wait(simulation,[&] {return log().find("Suite finished")!=std::string::npos;},
         "Fast cable preset simulation suite did not finish");
    check(log().find("1 succeeded")!=std::string::npos&&
          log().find("Link budget: Audio cable · Headphones 95%, Mic 19%")!=std::string::npos&&
          log().find(" · Transmit power: "+simulation.field(F::fast_sim_tx_power).text+" W · Path loss: "+
                     simulation.field(F::fast_sim_path_loss).text+" dB · Noise: "+
                     simulation.field(F::fast_sim_noise).text+" dBm/Hz · Noise spectrum: Audio cable")!=std::string::npos&&
          log().find("Suite flat noise: cryptographically random · 40 dB over 17450 Hz")!=std::string::npos&&
          log().find("Added noise: ")!=std::string::npos&&
          simulation.field(F::fast_sim_link_preset).selected=="audio-cable"&&audio_requests==0,
          "The suite lost the measured budget, its resolved spectrum, or its separate Expected SNR noise");
    simulation.select(F::fast_sim_link_preset,"manual");
    check(simulation.field(F::fast_sim_noise).text=="off", "The cable preset replaced the Manual noise draft");

    // A shared invalid simulation value blocks playback while still exercising
    // the real menu and preflight for every combination of the largest scope.
    const auto channels=simulation.field(F::fast_profile).options;
    check(!channels.empty(),"The Fast channel profile menu is empty");
    std::vector<std::string> saved_margins;
    std::size_t matrix_size=0;
    for(const auto& channel:channels) {
        simulation.select(F::fast_profile,channel.id);
        const auto margin="1."+std::to_string(saved_margins.size()+1);
        simulation.edit(F::fast_sim_margin,margin);
        if(channel.id=="ssb") {
            simulation.select(F::fast_sim_shift_oscillator,"cb-ssb");
            simulation.edit(F::fast_sim_shift_hz,"145000000");
        }
        saved_margins.push_back(margin);
        matrix_size+=simulation.field(F::fast_sim_spread).options.size()*simulation.field(F::fast_expected_snr).options.size();
    }
    simulation.select(F::fast_profile,channels.front().id);
    simulation.select(F::fast_expected_snr,"manual");
    simulation.edit(F::fast_sim_noise,"invalid shared noise");
    const auto initial_spread=simulation.field(F::fast_sim_spread).selected;
    const auto manual_waveform=simulation.field(F::fast_detail).text;
    simulation.edit(F::fast_suite_log,{});
    check(simulation.enabled(C::fast_suite_channels)&&!simulation.enabled(C::fast_transmit),
          "Fast suites could not report a blocked shared simulation setting");
    check(suite_estimate(simulation,C::fast_suite_spreads).ends_with(" · no runnable cases")&&
          suite_estimate(simulation,C::fast_suite_channels).ends_with(" · no runnable cases"),
          "Fast suite estimates included cases blocked by the simulation draft");
    simulation.activate(C::fast_suite_channels);
    wait(simulation,[&] {return log().find("Suite finished")!=std::string::npos;},
         "The preflight-only all-channel suite did not finish");
    check(count_lines(log(),"Case ")==matrix_size&&count_lines(log(),"SKIPPED")==matrix_size&&
          log().find("Noise density")!=std::string::npos&&simulation.field(F::fast_history).records.size()==2&&audio_requests==0,
          "All-channel preflight did not enumerate and skip the complete channel, spread and Expected matrix");
    check(simulation.field(F::fast_profile).selected==channels.front().id&&
          simulation.field(F::fast_sim_spread).selected==initial_spread&&
          simulation.field(F::fast_expected_snr).selected=="manual"&&simulation.field(F::fast_detail).text==manual_waveform,
          "The all-channel suite lost its starting Manual waveform");
    for(std::size_t i=0;i<channels.size();++i) {
        check(log().find(channels[i].label)!=std::string::npos,"The suite omitted a native channel profile");
        simulation.select(F::fast_profile,channels[i].id);
        check(simulation.field(F::fast_sim_margin).text==saved_margins[i]&&
              simulation.field(F::fast_sim_noise).text=="invalid shared noise",
              "The all-channel suite overwrote an independent declaration or shared simulation draft");
        if(channels[i].id=="ssb") {
            check(simulation.field(F::fast_sim_shift_hz).text=="145000000"&&
                  simulation.field(F::fast_sim_shift_oscillator).selected=="cb-ssb",
                "The all-channel suite lost an explicit SSB oscillator override");
        }
        if(channels[i].id=="ssb"||channels[i].id=="fm")
            for(const auto& spread:simulation.field(F::fast_sim_spread).options)
                for(const auto& expected_profile:simulation.field(F::fast_expected_snr).options)
                    check(log().find(" · "+channels[i].label+" · "+spread.label+" · "+expected_profile.label+"\n")!=
                          std::string::npos,"The suite omitted a radio spread or Expected combination");
    }
    simulation.select(F::fast_profile,"wire");
    simulation.select(F::fast_expected_snr,"generous:0");
    simulation.select(F::fast_sim_link_preset,"speakers-mic");
    simulation.edit(F::fast_suite_log,{});
    simulation.activate(C::fast_suite_spreads);
    wait(simulation,[&] {return log().find("Suite finished")!=std::string::npos;},
         "Fast speaker and microphone preset simulation suite did not finish");
    check(count_lines(log(),"Case ")==1&&count_lines(log(),"SKIPPED")==0&&
          log().find("Link budget: Speakers / mic · 95% output, 32% input")!=std::string::npos&&
          log().find(" · Transmit power: "+simulation.field(F::fast_sim_tx_power).text+" W · Path loss: "+
                     simulation.field(F::fast_sim_path_loss).text+" dB · Noise: "+
                     simulation.field(F::fast_sim_noise).text+" dBm/Hz · Noise spectrum: Speakers and microphone")!=std::string::npos&&
          log().find("Suite flat noise: cryptographically random · 0 dB over 17450 Hz")!=std::string::npos&&
          log().find("Channel seed: ")!=std::string::npos&&log().find("Added noise: ")!=std::string::npos&&
          simulation.field(F::fast_sim_link_preset).selected=="speakers-mic"&&audio_requests==0,
          "The suite did not exercise the measured room budget with independent Expected SNR noise");
    simulation.edit(F::fast_text,"close while estimate is pending");
    check(simulation.command_label(C::fast_suite_channels).find("Estimating…")!=std::string::npos,
          "Fast controller close fixture did not queue an estimate");
    simulation.poll();
    simulation.close();
    wait(simulation,[&] {return simulation.ready_to_close();},
         "Closing the Fast controller did not reap its suite estimate worker");

    // Delay audio ownership to cancel an actual queued loopback without a device.
    fast_ui::Controller cancelled([&] {++audio_requests;return false;});
    cancelled.select(F::fast_profile,"wire");
    cancelled.select(F::fast_simulation,"loopback");
    std::ofstream(path,std::ios::trunc).close();
    cancelled.set_shellcode_mode(true);
    cancelled.select(F::fast_source,"file");
    cancelled.edit(F::fast_file,path.string());
    check(suite_estimate(cancelled,C::fast_suite_channels).ends_with(" · no runnable cases"),
          "Fast suite estimated a loopback that preflight would reject for an empty file");
    cancelled.set_shellcode_mode(false);
    cancelled.select(F::fast_source,"text");
    cancelled.edit(F::fast_text,"fox");
    const auto acquire_before_estimate=audio_requests;
    const auto loopback_label=suite_estimate(cancelled,C::fast_suite_expected);
    check(loopback_label.starts_with("Run loopback test"),"Fast suite did not display its loopback action");
    (void)estimated_seconds(loopback_label);
    check(audio_requests==acquire_before_estimate,"Estimating the Fast loopback suite requested audio");
    cancelled.set_selected(true);
    const auto acquire_before_start=audio_requests;
    cancelled.activate(C::fast_suite_expected);
    wait(cancelled,[&] {return audio_requests>acquire_before_start&&cancelled.enabled(C::fast_cancel);},
         "The matched Expected loopback suite did not queue its ordinary audio operation");
    cancelled.activate(C::fast_cancel);
    wait(cancelled,[&] {return cancelled.field(F::fast_suite_log).text.find("Suite cancelled")!=std::string::npos;},
         "Cancelling a queued Fast suite did not end the suite");
    check(cancelled.field(F::fast_sim_spread).selected=="none"&&
          cancelled.field(F::fast_expected_snr).selected=="generous:50"&&cancelled.field(F::fast_history).records.empty()&&
          cancelled.enabled(C::fast_suite_expected)&&!cancelled.enabled(C::fast_cancel),
          "Cancelled Fast loopback suite started playback, retained suite settings, or stayed active");
    // Leave the same unavailable audio acquisition pending through the normal
    // start deadline. The suite must record the real loopback failure and finish.
    cancelled.edit(F::fast_suite_log,{});
    cancelled.activate(C::fast_suite_spreads);
    wait(cancelled,[&] {return cancelled.field(F::fast_suite_log).text.find("Suite finished")!=std::string::npos;},
         "The Fast suite did not advance after an ordinary loopback start failure");
    const auto& failed_log=cancelled.field(F::fast_suite_log).text;
    check(failed_log.find("Loopback test incomplete")!=std::string::npos&&
          failed_log.find("Timed out waiting for the audio device")!=std::string::npos&&
          failed_log.find("Waveform epoch: ")==std::string::npos&&failed_log.find("Receiver: ")==std::string::npos&&
          cancelled.field(F::fast_history).records.empty()&&!cancelled.enabled(C::fast_cancel),
          "The suite lost the ordinary loopback error or fabricated a received record");
    cancelled.close();
}
void fast_parallel_simulation_suite() {
    using F=ui::Field;using C=ui::Command;
    unsigned audio_requests=0;
    fast_ui::Controller simulation([&] {++audio_requests;return false;},true);
    simulation.set_developer_mode(true);
    simulation.select(F::fast_profile,"fm");
    simulation.select(F::fast_expected_snr,"generous:30");
    simulation.select(F::fast_sim_baseband_oscillator,"off");
    simulation.select(F::fast_sim_shift_oscillator,"off");
    simulation.edit(F::fast_sim_noise,"off");
    simulation.edit(F::fast_text,"fox");
    simulation.set_selected(true);
    const auto spread=simulation.field(F::fast_sim_spread).selected;
    const auto spreads=simulation.field(F::fast_sim_spread).options;
    const auto& expected=simulation.field(F::fast_expected_snr);
    const auto expected_option=std::ranges::find(expected.options,expected.selected,&ui::Option::id);
    check(spreads.size()==2&&expected_option!=expected.options.end()&&expected.selected=="generous:30",
          "The parallel Fast suite fixture could not select the two FM cases");
    const auto expected_label=expected_option->label;
    const auto& channels=simulation.field(F::fast_profile).options;
    const auto fm=std::ranges::find(channels,std::string_view("fm"),&ui::Option::id);
    check(fm!=channels.end(),"The parallel Fast suite fixture could not find the FM label");
    const auto channel_label=fm->label;
    const auto log=[&]() -> const std::string& {return simulation.field(F::fast_suite_log).text;};
    const auto running=[&] {
        const std::string_view status=simulation.field(F::fast_suite_status).text;
        constexpr std::string_view prefix="Simulating suite · ";
        const auto end=status.find(" running");
        if(!status.starts_with(prefix)||end<=prefix.size()||end==std::string_view::npos)return 0U;
        unsigned count=0;
        const auto value=std::from_chars(status.data()+prefix.size(),status.data()+end,count);
        return value.ec==std::errc{}&&value.ptr==status.data()+end?count:0U;
    };
    unsigned active_workers=1;
#ifndef DATAPUMP_EXECUTION_FIBERS
    try {
        const auto resources=execution::host_resources();
        if(resources.hardware_threads>=2&&resources.available_memory_bytes.value_or(0)>=512ULL*1024*1024)
            active_workers=2;
    } catch(const Error&) {
        // The controller can use a serial fallback when resources are unknown.
    }
#endif
    const auto wait=[&](const auto& ready,const char* failure) {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(45);
        while(!ready()) {
            simulation.poll();execution::pump();
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(failure)+". "+simulation.field(F::fast_suite_status).text+"\n"+log());
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
    const auto blocks=[&](std::string_view footer) {
        std::vector<std::string> titles;
        std::size_t outcomes=0;
        std::istringstream lines(log());
        for(std::string line;std::getline(lines,line);) {
            const std::string_view row=line;
            if(row.starts_with(footer))break;
            if(row.starts_with("Case ")) {
                check(titles.size()==outcomes,"Two case blocks interleaved in the Fast suite log");
                check(row.starts_with("Case "+std::to_string(titles.size()+1)+" · "),
                      "Fast suite result blocks were duplicated or out of menu order");
                titles.push_back(std::move(line));
            } else if(row.starts_with("COMPLETE · ")||row.starts_with("FAILED · ")||
                      row.starts_with("CANCELLED · ")||row.starts_with("SKIPPED · ")) {
                ++outcomes;
                check(outcomes==titles.size(),"A Fast suite outcome did not belong to its case block");
            }
        }
        check(outcomes==titles.size(),"A Fast suite case block had no terminal outcome");
        return titles;
    };

    simulation.edit(F::fast_suite_log,"Operator note\n");
    simulation.activate(C::fast_suite_expected);
    wait([&] {return running()>=active_workers;},
         "The Expected suite did not start the permitted simultaneous simulations");
    simulation.edit(F::fast_suite_log,"Edited note\n"+log());
    simulation.activate(C::fast_cancel);
    wait([&] {return !simulation.active()&&log().find("Suite cancelled")!=std::string::npos;},
         "Cancelling the Expected suite did not drain all simulations");
    check(blocks("Suite cancelled").size()>=active_workers&&
          log().starts_with("Edited note\nOperator note\n")&&
          simulation.enabled(C::fast_suite_spreads)&&!simulation.enabled(C::fast_cancel),
          "Cancelling concurrent cases lost their ordered outcomes, a log edit, or restart controls");

    simulation.activate(C::fast_clear_received);
    simulation.edit(F::fast_suite_log,"Next run\n");
    simulation.activate(C::fast_suite_spreads);
    wait([&] {return !simulation.active()&&log().find("Suite finished")!=std::string::npos;},
         "The two-spread suite did not finish after cancellation");
    const auto titles=blocks("Suite finished");
    check(titles.size()==spreads.size()&&log().starts_with("Next run\n")&&
          log().find("2 attempted · 2 succeeded · 0 failed · 0 skipped")!=std::string::npos,
          "The restarted Fast suite did not receive both FM cases exactly");
    for(std::size_t i=0;i<titles.size();++i)
        check(titles[i]=="Case "+std::to_string(i+1)+" · "+channel_label+" · "+spreads[i].label+" · "+expected_label,
              "The completed Fast suite did not preserve spread menu order and labels");
    const auto& received=simulation.field(F::fast_history).records;
    check(received.size()==2&&std::ranges::all_of(received,[&](const auto& record) {
        return record.cells.size()==2&&record.cells[1].text=="Received text: fox"&&
            log().find("Signals: "+fast_signal_log_label(record))!=std::string::npos;
    }),"Parallel simulation lost a Signal Browser result");
    check(simulation.field(F::fast_sim_spread).selected==spread&&
          simulation.field(F::fast_expected_snr).selected=="generous:30"&&
          simulation.field(F::fast_text).text=="fox"&&audio_requests==0,
          "Parallel simulation changed the starting controls or requested live audio");

    simulation.activate(C::fast_suite_expected);
    wait([&] {return running()>=active_workers;},"The close test did not start its software simulations");
    simulation.close();
    wait([&] {return simulation.ready_to_close();},"Closing Fast did not drain the active simulations");
    check(audio_requests==0,"Closing a simulated suite requested live audio");
}

void fast_simulation_controls() {
    using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});
    app.select(F::fast_mode,"fast");
    check(!app.control(control(F::fast_sim_selective)).visible&&
          !app.control(control(F::fast_sim_margin)).visible&&!app.control(control(F::fast_sim_shift_hz)).visible&&
          app.control(control(F::fast_sim_spread)).visible&&app.control(control(F::fast_mark_tape)).visible&&
          !app.control(control(F::fast_mark_tape)).enabled&&!app.field(F::fast_mark_tape).checked,
        "Ordinary Short acoustic presented a Developer control or omitted an ordinary one");
    app.edit(F::fast_sim_margin,"3");
    app.edit(F::fast_sim_shift_hz,"54000000");
    app.toggle(F::fast_mark_tape,true);
    check(app.field(F::fast_sim_margin).text=="1"&&app.field(F::fast_sim_shift_hz).text=="0"&&
          !app.field(F::fast_mark_tape).checked,"A hidden or disabled Fast control accepted an edit");
    for(const auto* channel:{"acoustic","wire","ssb","fm"}) {
        app.select(F::fast_profile,channel);
        const std::string_view id=channel;
        check(!app.control(control(F::fast_sim_margin)).visible&&
              app.control(control(F::fast_sim_shift_hz)).visible==(id=="ssb"||id=="fm")&&
              app.control(control(F::fast_sim_spread)).visible==(id!="wire"),
            "Fast channel switch used the wrong ordinary declaration visibility");
    }
    app.select(F::fast_profile,"wire");
    auto tabs=app.tab_layout(ui::default_width,ui::default_height);
    check(std::none_of(tabs.begin(),tabs.end(),[](const auto& tab){return tab.page==ui::Page::fast_simulation&&tab.visible;}),
          "Fast simulation tab must be hidden outside Developer mode");
    app.toggle(F::developer_mode,true);
    check(app.control(control(F::fast_sim_selective)).visible&&app.control(control(F::fast_sim_margin)).visible&&
          app.control(control(F::fast_sim_shift_hz)).visible&&!app.control(control(F::fast_sim_spread)).visible&&
          app.control(control(F::fast_mark_tape)).enabled,
        "Developer mode did not expose the cable diagnostics while keeping Doppler hidden");
    app.select(F::fast_profile,"acoustic-short");
    select_clean_tested(app,"22");
    tabs=app.tab_layout(ui::default_width,ui::default_height);
    check(std::any_of(tabs.begin(),tabs.end(),[](const auto& tab){return tab.page==ui::Page::fast_simulation&&tab.visible;}),
          "Fast Sim / live tab is hidden in Developer mode");
    const auto sim_definition=std::find_if(ui::pages().begin(),ui::pages().end(),[](const auto& item){return item.id==ui::Page::fast_simulation;});
    check(sim_definition!=ui::pages().end()&&std::string_view(sim_definition->title)=="Sim / live",
          "Fast simulation tab title was not shortened");
    app.select_page(ui::Page::fast_simulation);
    const auto& mode=control(F::fast_simulation);
    check(app.control(mode).visible&&app.field(F::fast_simulation).selected=="live",
          "Fast page did not default to live audio with a visible mode selector");
    const auto& link_preset=control(F::fast_sim_link_preset);
    const auto& noise_spectrum=control(F::fast_sim_noise_spectrum);
    check(link_preset.page==ui::Page::fast_simulation&&noise_spectrum.page==ui::Page::fast_simulation&&
          link_preset.kind==ui::Kind::choice&&noise_spectrum.kind==ui::Kind::choice&&
          app.control(link_preset).visible&&app.control(noise_spectrum).visible,
          "Fast Sim / live is missing the link budget or noise spectrum dropdown");
    app.toggle(control(F::fast_suite_noise),true);
    check(!app.field(F::fast_suite_noise).enabled&&!app.field(F::fast_suite_noise).checked,
        "The Expected noise checkbox allowed injection in Live communications");
    app.select(F::fast_sim_spread,"none");
    app.select(F::fast_sim_shift_oscillator,"ic-7100");
    app.select(F::fast_sim_selective,"slow-5");
    check(app.field(F::fast_simulation).selected=="live"&&
          std::string_view(control(F::fast_sim_selective).help).find("Select None for Live audio")!=std::string_view::npos&&
          app.field(F::fast_detail).text.find("Pre-data training: at least 40 s")!=std::string::npos&&
          app.field(F::fast_status).text.find("selective amplitude modulation")!=std::string::npos&&
          !app.enabled(C::fast_transmit),
          "Live selective-AM declaration omitted the training minimum or bypassed service admission");
    app.select(F::fast_simulation,"simulation");
    check(app.field(F::fast_status).text.find("selective amplitude modulation")==std::string::npos,
          "Explicit Simulation did not admit selective-AM as a diagnostic");
    app.select(F::fast_simulation,"live");
    check(app.field(F::fast_status).text.find("selective amplitude modulation")!=std::string::npos,
          "Switching back to Live reused the simulation's receiver declaration");
    app.select(F::fast_sim_selective,"off");
    for(const auto field:{F::fast_sim_link_preset,F::fast_sim_tx_power,F::fast_sim_path_loss,F::fast_sim_noise,F::fast_sim_noise_spectrum})
        check(!app.field(field).enabled,"Simulation-only link budget remained editable in live mode");
    const std::array declarations{F::fast_sim_baseband_oscillator,F::fast_sim_shift_oscillator,F::fast_sim_spread,
        F::fast_sim_selective,F::fast_sim_margin,F::fast_sim_shift_hz};
    for(const auto field:declarations)
        check(app.field(field).enabled&&control(field).page==ui::Page::console,
            "Live receiver declaration was disabled or declared on the testing page");
    const auto& spreads=app.field(F::fast_sim_spread).options;
    const auto find_spread=[&](std::string_view id) {
        return std::find_if(spreads.begin(),spreads.end(),[&](const auto& option){return option.id==id;});
    };
    const auto typical=find_spread("hf-midlatitude-moderate");
    const auto common=find_spread("ft8-disturbed");
    const auto moderate=find_spread("hf-moderate");
    const auto worst=find_spread("hf-worst");
    const auto worst_model=tuning::parse_spread_preset("hf-worst");
    check(typical!=spreads.end()&&common!=spreads.end()&&moderate!=spreads.end()&&worst!=spreads.end()&&
          common==typical+1&&moderate==common+1&&typical->label=="HF typical 0.5Hz 1ms"&&
          common->label=="HF common 1Hz 2ms"&&worst->label=="HF worst 30Hz 7ms"&&
          worst_model.delay_ms==7.&&worst_model.doppler_hz==30.&&
          std::count_if(app.field(F::fast_sim_spread).options.begin(),app.field(F::fast_sim_spread).options.end(),
              [](const auto& option){return option.id=="hf-worst";})==1&&
          find_spread("hf-highlatitude-moderate")==spreads.end(),
          "Fast channel choices must include the reviewed HF worst case with its declared Doppler and delay");
    const auto& selective=app.field(F::fast_sim_selective).options;
    const auto has_selective=[&](std::string_view id) {
        return std::any_of(selective.begin(),selective.end(),[&](const auto& option){return option.id==id;});
    };
    check(has_selective("off")&&!has_selective("ft8")&&has_selective("each-65"),
          "Fast selective-amplitude choices must retain None and percentage controls without a diffuse-fading entry");
    app.select(mode,"simulation");
    check(app.field(F::fast_sim_noise).text=="-174"&&app.field(F::fast_sim_tx_power).enabled&&
          app.field(F::fast_sim_link_preset).selected=="manual"&&app.field(F::fast_sim_noise_spectrum).selected=="flat",
          "Simulation did not expose its independent channel assumptions and normal noise default");
    check(app.field(F::fast_sim_tx_power).options.size()>=2&&app.field(F::fast_sim_path_loss).options.size()>=2&&
          app.field(F::fast_sim_noise).options.size()>=2&&app.field(F::fast_sim_margin).options.size()>=2&&
          app.field(F::fast_sim_shift_hz).options.size()>=3&&
          std::any_of(app.field(F::fast_sim_baseband_oscillator).options.begin(),app.field(F::fast_sim_baseband_oscillator).options.end(),
              [](const auto& option){return option.id=="off";})&&
          std::any_of(app.field(F::fast_sim_shift_oscillator).options.begin(),app.field(F::fast_sim_shift_oscillator).options.end(),
              [](const auto& option){return option.id=="off";}),
          "Simulation text controls lack their shared preset dropdowns");
    app.preset(control(F::fast_sim_path_loss),"180");
    check(app.field(F::fast_sim_path_loss).text=="180","Path-loss dropdown did not update the editable value");
    app.edit(control(F::fast_sim_tx_power),"75");
    app.edit(control(F::fast_sim_noise),"-155");
    app.select(noise_spectrum,"audio-cable");
    const auto select_measured_budget=[&](const char* id,const auto& measured) {
        app.select(link_preset,id);
        check(app.field(F::fast_sim_link_preset).selected==id&&
              app.field(F::fast_sim_noise_spectrum).selected==id&&
              std::stod(app.field(F::fast_sim_tx_power).text)==measured.transmit_watts&&
              std::stod(app.field(F::fast_sim_path_loss).text)==measured.path_loss_db&&
              std::stod(app.field(F::fast_sim_noise).text)==measured.noise_dbm_hz,
              "The measured link preset did not display its power, loss, density and spectrum");
    };
    select_measured_budget("audio-cable",fast::audio_cable_calibration());
    select_measured_budget("speakers-mic",fast::speakers_microphone_calibration());
    select_measured_budget("audio-cable",fast::audio_cable_calibration());
    select_measured_budget("speakers-mic",fast::speakers_microphone_calibration());
    for(const auto field:{F::fast_sim_tx_power,F::fast_sim_path_loss,F::fast_sim_noise,F::fast_sim_noise_spectrum})
        check(!app.field(field).enabled&&app.field(field).disabled_text.empty(),
              "The measured settings were editable or their values were hidden");
    app.select(mode,"loopback");
    check(!app.field(F::fast_sim_link_preset).enabled&&!app.field(F::fast_sim_noise_spectrum).enabled&&
          app.field(F::fast_sim_link_preset).selected=="speakers-mic",
          "Live loopback applied or erased the measured Simulation selection");
    app.select(mode,"simulation");
    check(app.field(F::fast_sim_link_preset).selected=="speakers-mic"&&app.field(F::fast_sim_link_preset).enabled,
          "Returning to Simulation lost the measured link preset");
    app.select(link_preset,"manual");
    check(app.field(F::fast_sim_tx_power).text=="75"&&app.field(F::fast_sim_path_loss).text=="180"&&
          app.field(F::fast_sim_noise).text=="-155"&&app.field(F::fast_sim_noise_spectrum).selected=="audio-cable"&&
          app.field(F::fast_sim_noise_spectrum).enabled,
          "Re-selecting Manual did not restore its independent numeric and spectrum settings");
    app.select(noise_spectrum,"speakers-mic");
    check(app.field(F::fast_sim_noise_spectrum).selected=="speakers-mic"&&
          app.field(F::fast_sim_link_preset).selected=="manual"&&app.field(F::fast_sim_tx_power).text=="75",
          "Selecting the room noise spectrum in Manual replaced the independent link budget");
    app.edit(control(F::fast_sim_tx_power),"40");
    app.edit(control(F::fast_sim_noise),"-174");
    app.select(noise_spectrum,"flat");
    app.preset(control(F::fast_sim_path_loss),"130");
    app.select_page(ui::Page::console);
    for(const auto field:declarations)
        check(app.control(control(field)).visible&&app.field(field).enabled,
            "Receiver declaration was missing from the Console during Simulation");
    app.preset(control(F::fast_sim_shift_hz),"5800000000");
    check(app.field(F::fast_sim_shift_hz).text=="5800000000","RF Shift frequency preset was not applied");
    const auto old_rate=app.field(F::fast_diagnostics).text;
    app.edit(control(F::fast_sim_shift_hz),"14000000");
    check(app.field(F::fast_sim_shift_hz).text=="14000000"&&app.field(F::fast_diagnostics).text==old_rate,
          "An RF shift within the selected preset's bounds changed its audio carrier/passband");
    const auto old_constellation=app.field(F::fast_constellation).selected;
    const auto old_coding=app.field(F::fast_coding).selected;
    const auto old_symbol_rate=app.field(F::fast_symbol_rate).selected;
    app.select_page(ui::Page::fast_simulation);
    app.select(mode,"live");
    const auto live_switch_ok=app.field(F::fast_sim_shift_hz).text=="14000000"&&
          !app.field(F::fast_sim_tx_power).enabled&&app.field(F::fast_diagnostics).text==old_rate&&
          app.field(F::fast_constellation).selected==old_constellation&&app.field(F::fast_coding).selected==old_coding&&
          app.field(F::fast_symbol_rate).selected==old_symbol_rate&&!app.enabled(C::fast_transmit)&&
          app.field(F::fast_status).text.find("coherent receiver")!=std::string::npos;
    const auto live_switch_diagnostic="Switching to live changed the declaration, applied the link budget, or failed to block the unsupported RF tuple; shift="+
          app.field(F::fast_sim_shift_hz).text+", tx_enabled="+std::to_string(app.field(F::fast_sim_tx_power).enabled)+
          ", old_rate=["+old_rate+"], diagnostics=["+app.field(F::fast_diagnostics).text+
          "], status=["+app.field(F::fast_status).text+"]";
    check(live_switch_ok,live_switch_diagnostic.c_str());
    app.select(F::fast_mode,"robust");app.select(F::fast_mode,"fast");
    check(app.field(F::fast_simulation).selected=="live"&&app.field(F::fast_sim_shift_hz).text=="14000000",
          "Switching modem modes did not preserve Fast simulation choices independently");
    app.close();

    unsigned acquisitions=0;fast_ui::Controller controller([&] {++acquisitions;return true;});
    select_clean_tested(controller,"22");
    controller.select(F::fast_simulation,"simulation");controller.set_selected(true);controller.poll();
    controller.activate(C::fast_listen);
    check(acquisitions==0&&!controller.enabled(C::fast_listen),
          "Simulation mode attempted live audio acquisition or exposed hardware listening");
    controller.edit(F::fast_text,"Simulation source");
    const auto waveform=controller.field(F::fast_constellation).selected;
    for(const auto* effect:{"slow-65","fast-65","each-65"}) {
        controller.select(F::fast_sim_selective,effect);
        check(controller.enabled(C::fast_transmit)&&controller.field(F::fast_sim_spread).selected=="none"&&
              controller.field(F::fast_constellation).selected==waveform&&acquisitions==0&&
              controller.field(F::fast_detail).text.find("Pre-data training: at least 40 s")!=std::string::npos,
              "A diagnostic selective-AM choice changed spread or waveform, triggered hardware, or missed the 40-second training minimum");
    }
    controller.select(F::fast_sim_selective,"off");
    check(controller.field(F::fast_detail).text.find("Pre-data training: at least 3 s")!=std::string::npos,
          "Turning off selective-AM did not restore the short-acoustic training minimum");
    controller.edit(F::fast_text,"Repair an invalid simulation draft");
    controller.edit(F::fast_sim_noise,"invalid");
    controller.select(F::fast_simulation,"live");controller.select(F::fast_simulation,"simulation");controller.poll();
    check(controller.field(F::fast_simulation).selected=="simulation"&&controller.field(F::fast_sim_noise).enabled&&
          !controller.enabled(C::fast_transmit)&&acquisitions==0,
          "Invalid simulation draft prevented re-entering its editor or started hardware capture");
    controller.edit(F::fast_sim_noise,"-174");
    check(controller.enabled(C::fast_transmit),"Correcting the simulation draft did not restore its start action");
    controller.close();

    acquisitions=0;fast_ui::Controller loopback([&] {++acquisitions;return false;});
    loopback.select(F::fast_simulation,"simulation");
    loopback.edit(F::fast_sim_path_loss,"unfinished draft");
    loopback.select(F::fast_simulation,"loopback");loopback.set_selected(true);loopback.poll();
    check(!loopback.enabled(C::fast_listen)&&!loopback.enabled(C::fast_transmit)&&acquisitions==1&&loopback.active()&&
          loopback.field(F::fast_volume).enabled&&
          loopback.command_label(C::fast_transmit)=="Run loopback test"&&
          loopback.field(F::fast_detail).text.find("selected Console text")!=std::string::npos&&
          loopback.field(F::fast_detail).text.find("source-derived audio and elapsed-time limits up to 1200 s")!=std::string::npos&&
          loopback.field(F::fast_detail).text.find("75 s audio")==std::string::npos,
          "Loopback mode did not request monitoring independently of an empty test source");
    for(const auto field:{F::fast_sim_tx_power,F::fast_sim_path_loss,F::fast_sim_noise})
        check(!loopback.field(field).enabled&&loopback.field(field).disabled_text=="Simulation only",
              "Live loopback presented a synthetic link-budget field as active");
    check(loopback.field(F::fast_sim_shift_hz).enabled&&loopback.field(F::fast_sim_spread).enabled,
          "Live loopback disabled oscillator or spread settings along with the link budget");
    loopback.select(F::fast_volume,"30");
    check(loopback.field(F::fast_volume).selected=="30","Live loopback did not accept the selected output volume");
    const auto history_size=loopback.field(F::fast_history).records.size();
    const auto history_selection=loopback.field(F::fast_history).selected;
    loopback.activate(C::fast_transmit);
    check(acquisitions==1,"Loopback accepted an empty Console source");
    loopback.edit(F::fast_text,"fox");
    check(loopback.enabled(C::fast_transmit),"A retained Simulation link-budget draft blocked live loopback");
    loopback.activate(C::fast_transmit);
    check(acquisitions==2&&loopback.active()&&
          loopback.field(F::fast_status).text.find("Waiting for the audio device")!=std::string::npos&&
          loopback.field(F::fast_history).records.size()==history_size&&
          loopback.field(F::fast_history).selected==history_selection&&!loopback.enabled(C::fast_save),
          "Loopback did not acquire audio for the selected text or pending start changed received history");
    loopback.activate(C::fast_cancel);
    check(loopback.field(F::fast_sim_status).text.find("cancelled before audio")!=std::string::npos&&
          loopback.enabled(C::fast_listen)&&!loopback.enabled(C::fast_cancel),
          "Cancelling a queued loopback test did not retain its outcome or allow monitoring");
    loopback.edit(F::fast_text,"Console text draft stays here");
    loopback.select(F::fast_source,"file");loopback.edit(F::fast_file,"unopened-source.bin");
    check(!loopback.enabled(C::fast_transmit)&&
          loopback.field(F::fast_detail).text.find("selected Console file")!=std::string::npos,
          "AMATEUR zeros did not block the selected unauthenticated Console file");
    const auto key_path=std::filesystem::temp_directory_path()/
        ("datapump-fast-loopback-signer-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
    struct RemoveSigner {std::filesystem::path path;~RemoveSigner(){std::error_code error;std::filesystem::remove(path,error);}} remove_signer{key_path};
    load_fast_amateur_signer(loopback,key_path);
    check(loopback.enabled(C::fast_transmit)&&
          loopback.field(F::fast_detail).text.find("selected Console file")!=std::string::npos,
          "Selected Console file was not presented as the authenticated loopback source");
    loopback.activate(C::fast_transmit);
    check(loopback.field(F::fast_text).text=="Console text draft stays here"&&
          loopback.field(F::fast_file).text=="unopened-source.bin"&&
          loopback.field(F::fast_history).records.size()==history_size&&
          loopback.field(F::fast_history).selected==history_selection&&!loopback.enabled(C::fast_save),
          "Loopback test consumed a Console draft or altered received history/file selection");
    loopback.activate(C::fast_cancel);
    loopback.select(F::fast_simulation,"simulation");
    check(loopback.field(F::fast_sim_path_loss).enabled&&loopback.field(F::fast_sim_path_loss).text=="unfinished draft"&&
          !loopback.enabled(C::fast_transmit),
          "Live loopback discarded the Simulation draft or bypassed Simulation validation");
    loopback.select(F::fast_simulation,"live");
    check(loopback.field(F::fast_volume).enabled&&loopback.field(F::fast_volume).display_text.empty()&&
          loopback.field(F::fast_volume).selected=="30",
          "Live audio lost its configured TX volume after loopback");
    loopback.set_selected(false);
    const auto stopped_acquisitions=acquisitions;
    loopback.poll();
    check(!loopback.active()&&acquisitions==stopped_acquisitions,"Hidden Fast mode tried to acquire audio");
    loopback.close();

    fast_ui::FastPlots plots;
    check(plots.title(ui::Bitmap::fast_waveform,true).find("LOOPBACK TEST · ")==0&&
          plots.title(ui::Bitmap::fast_waveform).find("LOOPBACK TEST")==std::string::npos,
          "Loopback plot titles were not distinct or changed ordinary plot labels");
}
void fast_fsk_catalog_ui() {
    using F=ui::Field;
    fast_ui::Controller controller([] {return false;});
    select_clean_tested(controller,"22");
    check(std::string_view(control(F::fast_constellation).label)=="Modulation / QAM"&&
          std::string_view(control(F::fast_constellation).help).find("FSK choices set tone count, spacing and symbol rate")!=std::string_view::npos,
        "Fast UI did not label and explain the shared QAM/FSK selector");
    const std::array expected{
        std::pair{"4-31.25spacing_31.25rate-FSK",4U},
        std::pair{"2-62.5spacing_31.25rate-FSK",2U},
    };
    for(const auto& [id,tones]:expected) {
        const auto& modulation=controller.field(F::fast_constellation);
        const auto option=std::find_if(modulation.options.begin(),modulation.options.end(),[&](const auto& item) {
            return item.id==id;
        });
        check(option!=modulation.options.end()&&option->label.find(std::to_string(tones)+"-FSK")!=std::string::npos&&
              option->label.find("31.25 symbols/s")!=std::string::npos,
            "Fast Modulation / QAM control omitted an explicit fixed FSK catalog choice");
        controller.select(F::fast_constellation,id);
        if(controller.field(F::fast_constellation).selected==id) {
            check(controller.field(F::fast_detail).text.find(std::to_string(tones)+"-FSK")!=std::string::npos,
                "An admitted FSK mode did not resolve to a family-aware waveform detail");
            const auto& rate_options=controller.field(F::fast_symbol_rate).options;
            const auto automatic=std::find_if(rate_options.begin(),rate_options.end(),[](const auto& item){return item.id=="auto";});
            const auto fixed=std::find_if(rate_options.begin(),rate_options.end(),[](const auto& item){return item.id=="fsk:31.25";});
            check(automatic!=rate_options.end()&&automatic->label.find("31.25")!=std::string::npos&&
                  fixed!=rate_options.end()&&controller.field(F::fast_coding).options.size()==1&&
                  controller.field(F::fast_depth).options.size()==1&&
                  controller.field(F::fast_detail).text.find("22 dB expected SNR")!=std::string::npos,
                "An admitted FSK mode lost its fixed timing and bootstrap coding constraints");
        } else {
            check(controller.field(F::fast_status).text.find("Fast FSK")!=std::string::npos,
                "An FSK mode that fails the configured finite-window receiver check was not clearly rejected");
        }
    }
    controller.select(F::fast_constellation,"4");
    check(controller.field(F::fast_constellation).selected=="4"&&
          controller.field(F::fast_detail).text.find("4-FSK")==std::string::npos,
        "Fast QAM choice did not switch the selected FSK family back to QAM");
    controller.close();

    fast_ui::Controller supported_snr([] {return false;});
    supported_snr.select(F::fast_profile,"ssb");
    supported_snr.select(F::fast_sim_spread,"ft8-disturbed");
    supported_snr.select(F::fast_expected_snr,"62");
    const auto initial_ssb_detail=supported_snr.field(F::fast_detail).text;
    check(supported_snr.field(F::fast_sim_spread).selected=="ft8-disturbed"&&
          supported_snr.field(F::fast_symbol_rate).selected=="auto"&&
          supported_snr.field(F::fast_expected_snr).selected=="62"&&
          initial_ssb_detail.find("Steady modem payload: 0.00")==std::string::npos&&
          initial_ssb_detail.find("Steady modem payload: ")!=std::string::npos&&
          initial_ssb_detail.find(" bit/s")!=std::string::npos,
        "Tested SSB did not present its HF Common waveform and nonzero estimated payload rate");
    for(const auto& [id,spacing]:{std::pair{"2-62.5spacing_31.25rate-FSK","62.50 Hz"},
            std::pair{"4-31.25spacing_31.25rate-FSK","31.25 Hz"}}) {
        supported_snr.select(F::fast_constellation,id);
        const auto& selected=supported_snr.field(F::fast_constellation).selected;
        const auto& status=supported_snr.field(F::fast_status).text;
        const auto selection_diagnostic="SSB HF Common rejected an explicitly selected, admitted FSK mode; selected="+
            selected+", status=["+status+"]";
        check(selected==id&&supported_snr.field(F::fast_expected_snr).selected=="62"&&
              supported_snr.field(F::fast_detail).text.find("62 dB expected SNR")!=std::string::npos&&
              status.find("Fast FSK")==std::string::npos,
            selection_diagnostic.c_str());
        const auto& fsk_detail=supported_snr.field(F::fast_detail).text;
        check(fsk_detail.find(std::string(spacing)+" tone spacing")!=std::string::npos&&
              fsk_detail.find("31.2500 symbols/s")!=std::string::npos&&
              fsk_detail.find("Pre-data training: at least 40 s")!=std::string::npos,
            "The selected SSB FSK mode displayed the wrong tone spacing, symbol rate or training duration");
        supported_snr.select(F::fast_timing_marker,"sync_words");
        check(supported_snr.field(F::fast_timing_marker).selected=="sync_words"&&
              supported_snr.field(F::fast_constellation).selected==id,
            "Radio FSK did not accept explicit constellation sync words");
        supported_snr.select(F::fast_timing_marker,"auto");
        supported_snr.select(F::fast_constellation,"4");
        const auto detail=supported_snr.field(F::fast_detail).text;
        const auto rate_marker=detail.find(" symbols/s");
        const auto rate_start=detail.rfind(" · ",rate_marker);
        const auto detail_rate=std::stod(detail.substr(rate_start+3,rate_marker-rate_start-3));
        const auto automatic=std::find_if(supported_snr.field(F::fast_symbol_rate).options.begin(),
            supported_snr.field(F::fast_symbol_rate).options.end(),[](const auto& option){return option.id=="auto";});
        const auto auto_rate=automatic==supported_snr.field(F::fast_symbol_rate).options.end()?0.:
            std::stod(automatic->label.substr(automatic->label.find("Auto · ")+7));
        check(supported_snr.field(F::fast_constellation).selected=="4"&&
              supported_snr.field(F::fast_expected_snr).selected=="62"&&
              detail.find("62 dB expected SNR")!=std::string::npos&&
              detail.find("Pre-data training: at least 40 s")!=std::string::npos&&
              detail_rate>0.&&
              automatic!=supported_snr.field(F::fast_symbol_rate).options.end()&&
              std::abs(detail_rate-auto_rate)<0.01,
            "Switching from spread FSK to QPSK lost its retained SNR, 40-second training, or matching Auto rate");
        supported_snr.select(F::fast_symbol_rate,"auto");
        check(supported_snr.field(F::fast_constellation).selected=="4"&&
              supported_snr.field(F::fast_symbol_rate).selected=="auto"&&
              supported_snr.field(F::fast_detail).text.find("Pre-data training: at least 40 s")!=std::string::npos,
            "Manual Auto timing did not keep the admitted spread-QPSK waveform");
    }
    for(const auto* spread:{"hf-worst","none","ft8-disturbed"}) {
        supported_snr.select(F::fast_sim_spread,spread);
        const bool admitted=std::string_view(spread)!="hf-worst";
        for(const auto& [id,tones]:expected) {
            const auto& modes=supported_snr.field(F::fast_constellation).options;
            const auto option=std::ranges::find_if(modes,[&](const auto& item) {return item.id==id;});
            check(option!=modes.end()&&option->enabled==admitted,
                "SSB FSK choices did not follow receiver admission for the selected spread");
        }
    }
    supported_snr.select(F::fast_sim_spread,"none");
    const auto& ssb_modes=supported_snr.field(F::fast_constellation).options;
    const auto wide_mode=std::ranges::find(ssb_modes,wide_binary_fsk,&ui::Option::id);
    check(wide_mode!=ssb_modes.end()&&wide_mode->enabled&&
          wide_mode->label=="2-FSK · 125.00 Hz spacing · 15.625 symbols/s",
        "SSB OFDM Auto disabled the 125 Hz constellation despite its supported single-carrier waveform");
    supported_snr.select(F::fast_constellation,wide_binary_fsk);
    check(supported_snr.field(F::fast_constellation).selected==wide_binary_fsk&&
          supported_snr.field(F::fast_detail).text.find("125.00 Hz tone spacing")!=std::string::npos,
        "SSB did not apply the manually selected wide FSK constellation with OFDM Auto");
    supported_snr.close();

    fast_ui::Controller acoustic_tracking([] {return false;});
    acoustic_tracking.set_developer_mode(true);
    acoustic_tracking.select(F::fast_profile,"acoustic");
    select_clean_tested(acoustic_tracking,"25");
    acoustic_tracking.select(F::fast_sim_baseband_oscillator,"off");
    acoustic_tracking.select(F::fast_sim_spread,"hf-midlatitude-moderate");
    const auto check_ofdm=[&](std::string_view fft_id,std::string_view detail) {
        const auto& rates=acoustic_tracking.field(F::fast_symbol_rate);
        check(acoustic_tracking.field(F::fast_expected_snr).selected=="25"&&
              acoustic_tracking.field(F::fast_constellation).selected=="4"&&rates.selected=="auto"&&
              std::ranges::any_of(rates.options,[&](const auto& rate) {return rate.id==fft_id&&rate.enabled;})&&
              acoustic_tracking.field(F::fast_detail).text.find(detail)!=std::string::npos,
            "Acoustic spread did not display its adaptive OFDM timing at the selected Expected SNR");
    };
    check_ofdm("ofdm:8192","170.7 ms blocks");
    acoustic_tracking.edit(F::fast_sim_margin,"2");
    check(acoustic_tracking.field(F::fast_expected_snr).selected=="25"&&
          acoustic_tracking.field(F::fast_constellation).selected=="4"&&
          acoustic_tracking.field(F::fast_symbol_rate).selected=="auto"&&
          acoustic_tracking.field(F::fast_detail).text.find(
              "Single carrier · 4-QAM · 125.00 symbols/s · 1500 Hz carrier")!=std::string::npos,
        "Bulk acoustic HF Common spread did not select the qualified compact tracked 4-QAM");
    acoustic_tracking.edit(F::fast_sim_margin,"1");
    check_ofdm("ofdm:8192","170.7 ms blocks");
    acoustic_tracking.select(F::fast_ofdm,"disabled");
    const auto& rates=acoustic_tracking.field(F::fast_symbol_rate).options;
    check(acoustic_tracking.field(F::fast_expected_snr).selected=="25"&&
          acoustic_tracking.field(F::fast_constellation).selected=="16"&&
          std::ranges::any_of(rates,[](const auto& rate) {
              return rate.id=="auto"&&rate.label.find("250 symbols/s")!=std::string::npos;
          }),"Force Disable did not select 250-symbol/s tracked 16-QAM for the declared acoustic spread");
    acoustic_tracking.select(F::fast_ofdm,"auto");
    check_ofdm("ofdm:8192","170.7 ms blocks");
    acoustic_tracking.select(F::fast_sim_spread,"hf-moderate");
    check(acoustic_tracking.field(F::fast_expected_snr).selected=="25"&&
          acoustic_tracking.field(F::fast_constellation).selected==wide_binary_fsk&&
          acoustic_tracking.field(F::fast_detail).text.find("32 parallel groups")!=std::string::npos,
        "Bulk acoustic HF Moderate spread did not select the qualified FSK bank");
    acoustic_tracking.close();

    fast_ui::Controller short_incompatible([] {return false;});
    select_clean_tested(short_incompatible,"22");
    short_incompatible.select(F::fast_sim_spread,"aurora-worst");
    short_incompatible.select(F::fast_constellation,expected.front().first);
    check(short_incompatible.field(F::fast_constellation).selected!=expected.front().first&&
          short_incompatible.field(F::fast_expected_snr).selected=="22",
          "An incompatible Short-acoustic FSK choice changed the channel's Expected SNR");
    short_incompatible.close();

    fast_ui::Controller short_simulation([] {return false;});
    select_clean_tested(short_simulation,"22");
    short_simulation.select(F::fast_simulation,"simulation");
    short_simulation.edit(F::fast_sim_path_loss,"200");
    short_simulation.select(F::fast_constellation,expected.front().first);
    short_simulation.edit(F::fast_text,"short");
    check(short_simulation.field(F::fast_constellation).selected==expected.front().first&&
          short_simulation.field(F::fast_expected_snr).selected=="22"&&
          short_simulation.field(F::fast_status).text.find("C/N0 floor")!=std::string::npos&&
          !short_simulation.enabled(ui::Command::fast_transmit),
          "The Short-acoustic FSK override bypassed the synthetic link-budget bound");
    short_simulation.close();

    fast_ui::Controller short_manual([] {return false;});
    select_clean_tested(short_manual,"22");
    short_manual.select(F::fast_constellation,"4-31.25spacing_31.25rate-FSK");
    check(short_manual.field(F::fast_constellation).selected=="4-31.25spacing_31.25rate-FSK"&&
          short_manual.field(F::fast_expected_snr).selected=="22",
        "Short-acoustic FSK did not retain its Expected SNR");
    const auto short_tone_available=[&](std::string_view mode) {
        return std::ranges::any_of(short_manual.field(F::fast_constellation).options,[&](const auto& option) {
            return option.id==mode&&option.enabled;
        });
    };
    constexpr std::string_view four="4-31.25spacing_31.25rate-FSK",two="2-62.5spacing_31.25rate-FSK";
    for(const auto* spread:{"hf-midlatitude-moderate","ft8-disturbed"}) {
        short_manual.select(F::fast_sim_spread,spread);
        check(short_tone_available(four)&&short_tone_available(two)&&short_manual.enabled(ui::Command::fast_listen),
            "Acoustic FSK did not stay selectable under bounded moving spread");
    }
    short_manual.select(F::fast_sim_spread,"hf-worst");
    check(!short_tone_available(four)&&short_tone_available(two)&&!short_manual.enabled(ui::Command::fast_listen),
        "Acoustic HF Worst did not limit the fixed FSK choice to the binary receiver");
    short_manual.select(F::fast_constellation,std::string(two));
    check(short_manual.enabled(ui::Command::fast_listen),"The admitted HF Worst binary choice did not recover reception");
    short_manual.select(F::fast_sim_spread,"aurora-worst");
    check(!short_tone_available(four)&&short_tone_available(two)&&short_manual.enabled(ui::Command::fast_listen),
        "Acoustic Short Aurora Worst did not retain the diffuse binary choice");
    short_manual.select(F::fast_sim_spread,"none");
    check(short_tone_available(four)&&short_tone_available(two),
        "Removing the moving-path declaration did not restore acoustic FSK");
    short_manual.close();
}
void fast_fsk_loopback_preflight() {
    using F=ui::Field;using C=ui::Command;
    const auto path=std::filesystem::temp_directory_path()/
        ("datapump-fast-fsk-preflight-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct RemoveFixture {std::filesystem::path path;~RemoveFixture(){std::error_code error;std::filesystem::remove(path,error);}} cleanup{path};
    auto signer_path=path;signer_path += ".key";
    struct RemoveSigner {std::filesystem::path path;~RemoveSigner(){std::error_code error;std::filesystem::remove(path,error);}} signer_cleanup{signer_path};
    {
        std::ofstream output(path,std::ios::binary);
        if(!output)throw Error("Could not create local FSK loopback preflight fixture");
        std::uint32_t state=0x2a91f031U;
        for(unsigned i=0;i<8192;++i) {
            state=state*1664525U+1013904223U;
            const char byte=static_cast<char>(state>>24);
            output.write(&byte,1);
        }
        if(!output)throw Error("Could not write local FSK loopback preflight fixture");
    }
    unsigned acquisitions=0;
    fast_ui::Controller controller([&]{++acquisitions;return false;});
    controller.select(F::fast_profile,"wire");
    select_clean_tested(controller,"70");
    controller.select(F::fast_constellation,"2-62.5spacing_31.25rate-FSK");
    controller.select(F::fast_source,"file");
    controller.edit(F::fast_file,path.string());
    load_fast_amateur_signer(controller,signer_path);
    controller.select(F::fast_simulation,"loopback");
    check(controller.enabled(C::fast_transmit),"FSK loopback fixture did not enable its local test action");
    controller.activate(C::fast_transmit);
    check(controller.active()&&acquisitions==0&&
          controller.field(F::fast_status).text.find("Preparing the exact local FSK source")!=std::string::npos,
          "FSK airtime estimation blocked completion or reached audio before the asynchronous preflight finished");
    const auto oversized_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    while(controller.active()&&std::chrono::steady_clock::now()<oversized_deadline) {
        controller.poll();std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    controller.poll();
    check(acquisitions==0&&!controller.active()&&
          controller.field(F::fast_status).text.find("1200-second loopback audio limit")!=std::string::npos,
        "Oversized local FSK source reached audio acquisition instead of failing the bounded preflight");
    controller.close();

    unsigned small_acquisitions=0;
    fast_ui::Controller small([&]{++small_acquisitions;return false;});
    small.select(F::fast_profile,"wire");
    select_clean_tested(small,"70");
    small.select(F::fast_constellation,"2-62.5spacing_31.25rate-FSK");
    small.edit(F::fast_text,"fox");
    small.select(F::fast_simulation,"loopback");
    small.activate(C::fast_transmit);
    const auto admitted_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    while(small_acquisitions==0&&std::chrono::steady_clock::now()<admitted_deadline) {
        small.poll();std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    check(small_acquisitions==1&&small.field(F::fast_status).text.find("1200-second loopback") == std::string::npos,
        "A small locally estimated FSK transfer was rejected before the audio handoff");
    small.activate(C::fast_cancel);
    small.close();

    const auto cancel_path=std::filesystem::temp_directory_path()/
        ("datapump-fast-fsk-preflight-cancel-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct RemoveCancelFixture {std::filesystem::path path;~RemoveCancelFixture(){std::error_code error;std::filesystem::remove(path,error);}} cancel_cleanup{cancel_path};
    auto cancel_signer_path=cancel_path;cancel_signer_path += ".key";
    struct RemoveCancelSigner {std::filesystem::path path;~RemoveCancelSigner(){std::error_code error;std::filesystem::remove(path,error);}} cancel_signer_cleanup{cancel_signer_path};
    {
        std::ofstream output(cancel_path,std::ios::binary);
        if(!output)throw Error("Could not create Fast FSK preflight cancellation fixture");
        std::array<char,65536> chunk{};std::uint32_t state=0x5a74c921U;
        for(unsigned block=0;block<1024;++block) {
            for(auto& byte:chunk) {state=state*1664525U+1013904223U;byte=static_cast<char>(state>>24);}
            output.write(chunk.data(),static_cast<std::streamsize>(chunk.size()));
        }
        if(!output)throw Error("Could not write Fast FSK preflight cancellation fixture");
    }
    unsigned cancelled_acquisitions=0;
    fast_ui::Controller cancelled([&]{++cancelled_acquisitions;return false;});
    cancelled.select(F::fast_profile,"wire");
    select_clean_tested(cancelled,"70");
    cancelled.select(F::fast_constellation,"2-62.5spacing_31.25rate-FSK");
    cancelled.select(F::fast_source,"file");cancelled.edit(F::fast_file,cancel_path.string());
    load_fast_amateur_signer(cancelled,cancel_signer_path);
    cancelled.select(F::fast_simulation,"loopback");cancelled.activate(C::fast_transmit);
    cancelled.poll();
    check(cancelled_acquisitions==0&&cancelled.active()&&
          cancelled.field(F::fast_status).text.find("Preparing the exact local FSK source")!=std::string::npos,
          "An in-flight exact source estimate triggered audio acquisition on a later UI poll");
    cancelled.activate(C::fast_cancel);
    const auto cancelled_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    while(cancelled.active()&&std::chrono::steady_clock::now()<cancelled_deadline) {
        cancelled.poll();std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    cancelled.poll();
    check(cancelled_acquisitions==0&&!cancelled.active()&&
          cancelled.field(F::fast_sim_status).text.find("cancelled before audio")!=std::string::npos,
          "Cancelling a running local FSK source preflight still reached audio or retained a stale result");
    cancelled.close();
}
void simulation_profile_revalidation() {
    using F=ui::Field;using C=ui::Command;
    unsigned acquisitions=0;
    fast_ui::Controller controller([&] {++acquisitions;return false;});
    controller.set_developer_mode(true);
    controller.edit(F::fast_text,"fox");

    // Keep receiver-bound validation fixtures on the explicit clean profile.
    select_clean_tested(controller,"22");
    controller.select(F::fast_sim_selective,"off");
    controller.select(F::fast_sim_baseband_oscillator,"off");
    controller.select(F::fast_sim_shift_oscillator,"ic-7100");
    const auto short_clean_rate=controller.field(F::fast_diagnostics).text;
    controller.edit(F::fast_sim_shift_hz,"100000000000");
    const auto error=controller.field(F::fast_status).text;
    check(error.starts_with("Fast receiver assumptions exceed "),
          "Receiver bounds did not report an actionable out-of-range diagnostic");
    for(const auto* mode:{"live","simulation","loopback"}) {
        controller.select(F::fast_simulation,mode);
        check(!controller.enabled(C::fast_transmit)&&!controller.enabled(C::fast_listen)&&
              controller.field(F::fast_status).text==error&&
              controller.field(F::fast_sim_shift_hz).text=="100000000000",
              "Changing operating mode bypassed invalid receiver assumptions or discarded the draft");
    }

    controller.report_error("Unrelated diagnostic");
    controller.edit(F::fast_sim_shift_hz,"0");
    check(controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
          controller.field(F::fast_status).text=="Unrelated diagnostic"&&acquisitions==0,
          "Repairing receiver assumptions failed to restore start actions or cleared an unrelated diagnostic");

    controller.edit(F::fast_sim_margin,"0.5");
    check(!controller.enabled(C::fast_transmit)&&!controller.enabled(C::fast_listen),
          "Live accepted an invalid numeric receiver declaration");
    for(const auto* channel:{"wire","ssb","fm","acoustic"}) {
        controller.select(F::fast_profile,channel);
        controller.select(F::fast_sim_spread,"none");
        controller.select(F::fast_sim_selective,"off");
        controller.select(F::fast_sim_baseband_oscillator,"off");
        controller.select(F::fast_sim_shift_oscillator,"ic-7100");
        check(controller.field(F::fast_sim_margin).text=="1"&&
              controller.enabled(C::fast_transmit),
              "A profile switch lost its valid independent receiver draft");
    }
    controller.select(F::fast_profile,"acoustic-short");
    check(controller.field(F::fast_sim_margin).text=="0.5"&&!controller.enabled(C::fast_transmit),
          "Returning to the edited profile did not restore its invalid numeric draft");
    controller.edit(F::fast_sim_margin,"1");
    check(controller.enabled(C::fast_transmit)&&controller.field(F::fast_diagnostics).text==short_clean_rate,
          "Repairing a retained declaration left a stale automatic profile");
    check(acquisitions==0,"Receiver-declaration validation attempted to acquire hardware");
    controller.close();
}
const ui::Control& control(ui::Field field) {
    for(const auto& c:ui::console_screen())if(c.field==field)return c;
    throw Error("Missing shared fast field");
}
const ui::Control& action(ui::Command command) {
    for(const auto& c:ui::console_screen())if(c.command==command)return c;
    throw Error("Missing shared fast action");
}
void fast_noise_control() {
    using F=ui::Field;using C=ui::Command;
    check(fast_ui::noise_bit_count_label(0)=="0bit"&&
          fast_ui::noise_bit_count_label(128,false)=="0128bit"&&
          fast_ui::noise_bit_count_label(1299,false)=="01.2kbit"&&
          fast_ui::noise_bit_count_label(999)=="999bit"&&
          fast_ui::noise_bit_count_label(1000)=="1kbit"&&
          fast_ui::noise_bit_count_label(1299)=="1.2kbit"&&
          fast_ui::noise_bit_count_label(1000000)=="1mbit"&&
          fast_ui::noise_bit_count_label(1000000000)=="1gbit",
          "Fast noise bit count did not use abbreviated decimal units");
    unsigned acquisitions=0;
    fast_ui::Controller controller([&] {++acquisitions;return false;});
    controller.select(F::fast_simulation,"live");
    check(controller.enabled(C::fast_transmit_noise)&&
          controller.field(F::fast_status).text.find("Noise files require")==std::string::npos,
        "Default AMATEUR zeros Fast noise required a key or retained the old disable cue");
    for(const auto* profile:{"ssb","acoustic-short","acoustic","wire"}) {
        controller.select(F::fast_profile,profile);
        check(controller.enabled(C::fast_transmit_noise),
            "Default Fast noise was not available on a normally eligible live profile");
    }
    for(const auto* mode:{"live","loopback"}) {
        controller.select(F::fast_simulation,mode);
        check(controller.enabled(C::fast_transmit_noise)&&!controller.enabled(C::fast_transmit),
            "Fast noise required a Console source");
        for(const auto stop:{C::fast_transmit_noise,C::fast_cancel}) {
            const auto previous=acquisitions;
            controller.activate(C::fast_transmit_noise);
            check(acquisitions==previous+1&&controller.active()&&controller.enabled(C::fast_cancel)&&
                controller.command_label(C::fast_transmit_noise)=="0bit · Stop noise"&&
                !controller.field(F::fast_expected_snr).enabled,
                "A queued Fast noise start failed to lock settings and enable both stop controls");
            controller.activate(stop);
            check(!controller.active()&&!controller.enabled(C::fast_cancel)&&
                controller.enabled(C::fast_transmit_noise)&&controller.command_label(C::fast_transmit_noise)=="Transmit noise",
                "Stopping a queued Fast noise start did not release pending audio acquisition");
        }
    }
    controller.select(F::fast_simulation,"simulation");
    check(!controller.enabled(C::fast_transmit_noise),"Software-only simulation enabled Fast noise playback");
    controller.select(F::fast_simulation,"live");
    for(const auto* security:{"private","amateur_auth"}) {
        controller.select(F::fast_encryption,security);
        check(!controller.enabled(C::fast_transmit_noise),"Fast noise enabled transmission without its selected key");
    }
    controller.close();
}
void audio_settings() {
    using F=ui::Field;
    fast_ui::Controller controller([] {return false;});
    check(control(F::fast_device).kind==ui::Kind::choice&&controller.field(F::fast_device).selected=="default",
          "Fast audio device is not a dropdown with the system default");
    controller.set_devices({{"first","First interface"},{"second","Second interface"}});
    controller.select(F::fast_device,"second");
    check(controller.field(F::fast_device).selected=="second"&&controller.field(F::fast_device).text=="second",
          "Fast device dropdown ignored an enumerated interface");
    controller.edit(F::fast_device,"custom-interface");controller.set_devices({{"first","First interface"}});
    check(controller.field(F::fast_device).selected=="custom-interface"&&
          controller.field(F::fast_device).options.back().id=="custom-interface",
          "Fast enumeration discarded a selected custom device");
    controller.select(F::fast_device,"unknown");
    check(controller.field(F::fast_device).selected=="custom-interface","Fast dropdown accepted an unknown device");
    const std::vector<std::string> volumes={"0.01","0.1","0.5","1","2","3","4","5","10","20","30","40","50","60","70","75","80","85","90","95","100","105","110","115","125","150","175"};
    const auto& volume=controller.field(F::fast_volume);
    check(volume.selected=="100"&&volume.options.size()==volumes.size(),"Short acoustic playback gain or volume choices changed");
    for(std::size_t i=0;i<volumes.size();++i) {
        check(volume.options[i].id==volumes[i]&&volume.options[i].label==volumes[i]+"%","Fast volume choices differ from requested percentages");
        controller.select(F::fast_volume,volumes[i]);
        check(volume.selected==volumes[i],"Fast volume selection ignored");
    }
    check(!controller.field(F::fast_exclusive).checked&&controller.field(F::fast_exclusive).enabled==audio::exclusive_supported(),
          "Fast exclusive access default or platform support is incorrect");
    controller.select(F::fast_profile,"wire");
    check(controller.field(F::fast_exclusive).checked==audio::exclusive_supported(),
          "Selecting Fast Audio cable did not enable supported Exclusive audio");
    if(audio::exclusive_supported()) {
        const auto& device=controller.field(F::fast_device);
        check(device.selected=="default"&&device.text=="default"&&device.enabled&&
            device.options.front().label==audio::default_device_description(),
            "Selecting Fast Audio cable did not select the system default Exclusive device");
        check(std::ranges::find(device.options,"default-shared-tx",&ui::Option::id)!=device.options.end(),
            "Fast Exclusive did not offer an explicit shared-output route");
        controller.select(F::fast_device,"default-shared-tx");
        check(device.selected=="default-shared-tx"&&controller.field(F::fast_exclusive).checked,
            "Shared output disabled Exclusive capture");
        controller.select(F::fast_device,"first");
        check(device.selected=="default-shared-tx","Exclusive accepted an unrelated shared device");
        controller.set_devices({{"first","Renamed interface"}});
        controller.select(F::fast_profile,"acoustic-short");
        check(device.selected=="default-shared-tx"&&device.enabled&&controller.field(F::fast_exclusive).checked,
            "Leaving Fast Audio cable changed the active Exclusive route");
        controller.toggle(F::fast_exclusive,false);
        check(device.enabled&&device.selected=="custom-interface"&&device.text=="custom-interface"&&
            std::ranges::find(device.options,"custom-interface",&ui::Option::id)!=device.options.end(),
            "Disabling Fast Exclusive did not restore the shared custom device after enumeration");
        controller.select(F::fast_profile,"wire");
        check(controller.field(F::fast_exclusive).checked&&device.selected=="default"&&device.enabled,
            "Selecting Fast Audio cable again did not re-enable Exclusive and restore its route");
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        controller.toggle(F::fast_exclusive,false);
        controller.set_devices({{"hw:1,0","Hardware output"},{"plughw:2,0","Hardware input"}});
        controller.select(F::fast_device,"hw:1,0");
        controller.toggle(F::fast_exclusive,true);
        check(device.enabled&&device.selected=="hw:1,0","Exclusive discarded the selected ALSA hardware");
        controller.select(F::fast_device,"plughw:2,0");
        check(device.selected=="plughw:2,0","Exclusive rejected an enumerated ALSA hardware endpoint");
        controller.set_devices({{"hw:1,0","Hardware output"}});
        const auto missing=std::ranges::find(device.options,"plughw:2,0",&ui::Option::id);
        check(device.selected=="plughw:2,0"&&missing!=device.options.end()&&!missing->enabled,
            "A disconnected Exclusive device silently switched to another route");
        controller.toggle(F::fast_exclusive,false);
        check(device.selected=="hw:1,0","Leaving Exclusive did not restore the prior shared device");
        controller.toggle(F::fast_exclusive,true);
#endif
    } else {
        check(controller.field(F::fast_device).selected=="custom-interface"&&
              controller.field(F::fast_device).enabled,
              "Unsupported Exclusive access changed the shared audio route on Audio cable selection");
    }
    controller.select(F::fast_profile,"acoustic-short");
    controller.edit(F::fast_text,"pending TX");controller.activate(ui::Command::fast_transmit);
    for(const auto field:{F::fast_device,F::fast_volume,F::fast_exclusive})
        check(!controller.field(field).enabled,"Fast pending transmit did not lock audio settings");
    controller.select(F::fast_volume,"100");controller.toggle(F::fast_exclusive,false);
    check(volume.selected=="175"&&controller.field(F::fast_exclusive).checked==audio::exclusive_supported(),
          "Fast pending transmit accepted stale audio settings callbacks");
    controller.close();
}
void message_submit_shortcut() {
    using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});
    const auto& editor=control(F::fast_text);
    check(editor.submit==C::fast_transmit&&editor.submit_mode==F::count,
        "Fast message submit is not independent of the regular send-key preference");
    app.select(F::send_key,"enter");app.select(F::fast_mode,"fast");
    const auto idle=app.field(F::fast_status).text;
    check(!app.enabled(C::fast_transmit)&&app.submit(editor,true,false)&&
        app.field(F::fast_status).text==idle,"Empty Fast draft was transmitted by Ctrl+Enter");
    app.edit(F::fast_device,""); // Exercise dispatch without opening an audio device.
    app.edit(F::fast_text,"Shortcut message");
    check(!app.submit(editor,false,false)&&!app.submit(editor,false,true)&&!app.submit(editor,true,true)&&
        app.field(F::fast_status).text==idle,"Plain/Shift+Enter triggered Fast transmission");
    check(app.enabled(C::fast_transmit)&&app.submit(editor,true,false)&&
        app.field(F::fast_status).text=="Select a fast audio device",
        "Ctrl+Enter did not dispatch the Fast transmit action");
    app.report_error("Keep disabled draft");app.toggle(F::fast_encryption,true);
    check(!app.enabled(C::fast_transmit)&&app.submit(editor,true,false)&&
        app.field(F::fast_status).text=="Keep disabled draft","Ctrl+Enter bypassed missing-key protection");
    app.toggle(F::fast_encryption,false);app.select(F::fast_source,"file");
    app.edit(F::fast_file,"unopened-shortcut-fixture.bin");
    check(!app.enabled(C::fast_transmit),"Fast allowed an unauthenticated file transfer");
    const auto hidden=app.field(F::fast_status).text;
    check(app.submit(editor,true,false)&&app.field(F::fast_status).text==hidden,
        "Hidden message editor submitted a file transfer");
    app.select(F::fast_mode,"robust");
    const auto inactive=app.field(F::fast_status).text;
    check(app.submit(editor,true,false)&&app.field(F::fast_status).text==inactive,
        "Inactive Fast editor submitted from another modem");
    app.close();
}
void expected_profile_controls() {
    using F=ui::Field;using C=ui::Command;
    fast_ui::Controller controller([] {return false;});
    select_clean_tested(controller,"22");
    const auto& expected=controller.field(F::fast_expected_snr);
    check(std::string_view(control(F::fast_expected_snr).label)=="Expected",
        "Fast Expected dropdown label is incorrect");
    using MenuRow=std::pair<std::string_view,std::string_view>;
    constexpr std::array short_menu{
        MenuRow{"manual","Manual"},
        MenuRow{"22","Auto: Tested 22dB SNR 17.5kHz bw"},
        MenuRow{"generous-baseline","Auto: Baseline Generous 22dB SNR 17.5kHz bw"},
        MenuRow{"generous:20","Auto: Generous -00%bw 20dB SNR 17.5kHz bw"},
        MenuRow{"generous:10","Auto: Generous -20%bw 10dB SNR 17.5kHz bw"},
        MenuRow{"generous:0","Auto: Generous -40%bw 0dB SNR 17.5kHz bw"},
        MenuRow{"generous:-10","Auto: Generous -40%bw -10dB SNR 17.5kHz bw"},
        MenuRow{"generous:-20","Auto: Generous -40%bw -20dB SNR 17.5kHz bw"},
        MenuRow{"generous:-30","Auto: Generous -40%bw -30dB SNR 17.5kHz bw"},
    };
    check(std::ranges::equal(expected.options,short_menu,[](const ui::Option& option,const MenuRow& row) {
        return option.id==row.first&&option.label==row.second;
    }),"Fast short-acoustic Expected menu did not match its specified order and labels");
    check_auto_snr(expected,"22","17.5");
    check(!expected.options.back().enabled,
        "The unsupported low-SNR short-acoustic Generous choice was enabled");
    controller.select(F::fast_expected_snr,"generous:-30");
    check_auto_snr(expected,"22","17.5");

    controller.edit(F::fast_text,"Expected profile controls");
    const auto waveform=[&] {
        return std::array{controller.field(F::fast_constellation).selected,
            controller.field(F::fast_coding).selected,controller.field(F::fast_fec).selected,
            controller.field(F::fast_depth).selected,controller.field(F::fast_rate).text,
            controller.field(F::fast_airtime).text};
    };
    const auto tested_waveform=waveform();
    const auto tested_diagnostics=controller.field(F::fast_diagnostics).text;
    controller.select(F::fast_expected_snr,"generous-baseline");
    const auto& generous_detail=controller.field(F::fast_detail).text;
    check(expected.selected=="generous-baseline"&&generous_detail.find("Generous")!=std::string::npos&&
        (generous_detail.find("theoretical")!=std::string::npos||generous_detail.find("Theoretical")!=std::string::npos),
        "Baseline Generous did not apply or identify its theoretical selection");
    for(const auto field:{F::fast_symbol_rate,F::fast_constellation,F::fast_coding,F::fast_fec,F::fast_depth,
        F::fast_pure_ciphertext,F::fast_line_code,F::fast_differential,F::fast_timing_marker,
        F::fast_terminator_marker,F::fast_preamble_marker}) {
        check(!controller.field(field).enabled,"A waveform override remained enabled during Generous selection");
    }
    check(controller.field(F::fast_ofdm).enabled&&controller.field(F::fast_sim_spread).enabled,
        "Generous selection disabled OFDM policy or spread controls");
    const auto generous_waveform=waveform();
    const auto generous_diagnostics=controller.field(F::fast_diagnostics).text;
    const auto expected_admission=[&](std::string_view id,bool admitted) {
        return std::ranges::any_of(expected.options,[&](const ui::Option& option) {
            return option.id==id&&option.enabled==admitted;
        });
    };
    check(expected_admission("generous-baseline",true)&&controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen),
        "The initial Baseline Generous waveform was not admitted");
    controller.select(F::fast_sim_spread,"acoustic-worst");
    const auto long_delay_ofdm=[&] {
        return generous_detail.find(" · OFDM · 4-QAM · ")!=std::string::npos&&
            generous_detail.find("4 observations per coded label")!=std::string::npos&&
            controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen);
    };
    const auto& coding=controller.field(F::fast_coding);
    check(controller.field(F::fast_sim_spread).selected=="acoustic-worst"&&
        expected.selected=="generous-baseline"&&expected_admission("generous-baseline",true)&&
        long_delay_ofdm()&&coding.selected=="half"&&waveform()!=generous_waveform,
        "Acoustic Worst did not refresh Baseline Generous to the long-delay OFDM waveform");
    controller.select(F::fast_expected_snr,"generous:20");
    check(expected.selected=="generous:20"&&expected_admission("generous:20",true)&&long_delay_ofdm()&&
        coding.selected=="half",
        "Short Acoustic Worst did not retain half-rate long-delay OFDM at 20 dB");
    controller.select(F::fast_expected_snr,"generous:10");
    check(expected.selected=="generous:10"&&expected_admission("generous:10",true)&&long_delay_ofdm()&&
        coding.selected=="half"&&
        generous_detail.find("504–10998 Hz")!=std::string::npos,
        "Short Acoustic Worst did not narrow the long-delay band at 10 dB");
    for(const auto spread:{"sub9-best","sub9-moderate","sub9-worst","hf-best","hf-midlatitude-moderate"}) {
        controller.select(F::fast_sim_spread,spread);
        controller.select(F::fast_expected_snr,"generous:20");
        check(expected.selected=="generous:20"&&expected_admission("generous:20",true)&&long_delay_ofdm()&&
            coding.selected=="three-quarters"&&generous_detail.find("504–18000 Hz")!=std::string::npos,
            "Short smaller-delay spread lost the full-band three-quarter-rate OFDM waveform at 20 dB");
        controller.select(F::fast_expected_snr,"generous:10");
        check(expected.selected=="generous:10"&&expected_admission("generous:10",true)&&long_delay_ofdm()&&
            coding.selected=="half"&&generous_detail.find("504–10998 Hz")!=std::string::npos,
            "Short smaller-delay spread lost the narrow half-rate OFDM waveform at 10 dB");
    }
    controller.select(F::fast_expected_snr,"generous-baseline");
    controller.select(F::fast_sim_spread,"none");
    check(controller.field(F::fast_sim_spread).selected=="none"&&
        expected.selected=="generous-baseline"&&expected_admission("generous-baseline",true)&&
        controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
        waveform()==generous_waveform&&controller.field(F::fast_diagnostics).text==generous_diagnostics,
        "Clearing the spread did not restore the selected Baseline Generous waveform and admission");
    controller.select(F::fast_expected_snr,"manual");
    check(expected.selected=="manual"&&controller.field(F::fast_symbol_rate).enabled&&
        controller.field(F::fast_constellation).enabled&&waveform()==generous_waveform&&
        controller.field(F::fast_detail).text.find("Manual waveform")!=std::string::npos&&
        controller.field(F::fast_diagnostics).text.find("Shannon")==std::string::npos,
        "Manual did not preserve the waveform, restore edits and remove the SNR-based estimate");
    controller.select(F::fast_expected_snr,"22");
    check_auto_snr(expected,"22","17.5");
    check(controller.field(F::fast_symbol_rate).selected=="auto"&&waveform()==tested_waveform&&
        controller.field(F::fast_diagnostics).text==tested_diagnostics,
        "Selecting Tested did not restore the short-acoustic geometry and rate estimate");

    controller.select(F::fast_expected_snr,"generous:10");
    check(expected.selected=="generous:10"&&generous_detail.find(" · OFDM · 4-QAM · ")!=std::string::npos,
        "Generous did not prefer admitted OFDM at 10 dB");
    constexpr auto lower_id="generous:0";
    controller.select(F::fast_expected_snr,lower_id);
    const auto single_carrier=[&] {
        return expected.selected==lower_id&&expected_admission(lower_id,true)&&
            generous_detail.find(" · Single carrier · 4-QAM · ")!=std::string::npos&&
            controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen);
    };
    check(controller.field(F::fast_ofdm).selected=="auto"&&single_carrier()&&
        controller.field(F::fast_airtime).text.starts_with("Transmit ≈ "),
        "OFDM Auto did not admit single-carrier 4-QAM and estimate its airtime at 0 dB");
    const auto lower_waveform=waveform();
    controller.select(F::fast_sim_spread,"acoustic-worst");
    check(expected.selected==lower_id&&expected_admission(lower_id,false)&&
        !controller.enabled(C::fast_transmit)&&!controller.enabled(C::fast_listen)&&
        controller.field(F::fast_diagnostics).text=="Waveform unavailable",
        "The low-SNR single carrier bypassed the declared spread limits");
    for(const auto spread:{"sub9-best","sub9-moderate","hf-best","hf-midlatitude-moderate"}) {
        controller.select(F::fast_sim_spread,spread);
        check(single_carrier()&&generous_detail.find("125.00 symbols/s · 1500 Hz carrier")!=std::string::npos,
            "Short shallow spread did not admit the tracked 4-QAM waveform at 0 dB");
    }
    controller.select(F::fast_sim_spread,"sub9-worst");
    check(expected.selected==lower_id&&expected_admission(lower_id,false)&&
        !controller.enabled(C::fast_transmit)&&!controller.enabled(C::fast_listen),
        "Sub9 Worst admitted the shallow-delay 0 dB fallback");
    controller.select(F::fast_sim_spread,"none");
    check(single_carrier()&&waveform()==lower_waveform,
        "Clearing spread did not restore the automatic single-carrier fallback");
    controller.select(F::fast_ofdm,"disabled");
    check(controller.field(F::fast_ofdm).selected=="disabled"&&single_carrier(),
        "Force Disable did not allow the 0 dB single-carrier configuration");
    controller.select(F::fast_ofdm,"auto");
    check(controller.field(F::fast_ofdm).selected=="auto"&&single_carrier()&&waveform()==lower_waveform,
        "Returning to OFDM Auto did not restore the lower Expected profile waveform");
    controller.select(F::fast_expected_snr,"22");
    check_auto_snr(expected,"22","17.5");
    check(generous_detail.find(" · OFDM · 4-QAM · ")!=std::string::npos&&waveform()==tested_waveform&&
        controller.field(F::fast_diagnostics).text==tested_diagnostics,
        "Returning from single-carrier Generous to Tested did not restore the original OFDM waveform");

    controller.select(F::fast_expected_snr,"generous-baseline");
    controller.select(F::fast_profile,"wire");
    select_clean_tested(controller,"70");
    check_auto_snr(expected,"70","17.45");
    check(generous_detail.find("Burst repair · 255 source cycles + 8 parity cycles")!=std::string::npos,
        "The Tested Audio Cable detail did not report its cross-cycle repair geometry");
    constexpr std::array cable_menu{
        MenuRow{"manual","Manual"},MenuRow{"70","Auto: Tested 70dB SNR 17.45kHz bw"},
        MenuRow{"generous-baseline","Auto: Baseline Generous 70dB SNR 17.45kHz bw"},
        MenuRow{"generous:60","Auto: Generous -00%bw 60dB SNR 17.45kHz bw"},
        MenuRow{"generous:50","Auto: Generous -00%bw 50dB SNR 17.45kHz bw"},
        MenuRow{"generous:40","Auto: Generous -00%bw 40dB SNR 17.45kHz bw"},
        MenuRow{"generous:20","Auto: Generous -00%bw 20dB SNR 17.45kHz bw"},
        MenuRow{"generous:10","Auto: Generous -00%bw 10dB SNR 17.45kHz bw"},
        MenuRow{"generous:0","Auto: Generous -01%bw 0dB SNR 17.45kHz bw"},
        MenuRow{"generous:-10","Auto: Generous -01%bw -10dB SNR 17.45kHz bw"},
        MenuRow{"generous:-20","Auto: Generous -01%bw -20dB SNR 17.45kHz bw"},
        MenuRow{"generous:-30","Auto: Generous -01%bw -30dB SNR 17.45kHz bw"}};
    check(std::ranges::equal(expected.options,cable_menu,[](const ui::Option& option,const MenuRow& row) {
        return option.id==row.first&&option.label==row.second;
    }),"Audio Cable Expected menu did not match its specified order and labels");
    controller.select(F::fast_expected_snr,"generous:60");
    check(expected.selected=="generous:60"&&controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
        generous_detail.find("Generous theoretical estimate · 60 dB declared")!=std::string::npos&&
        generous_detail.find("0% bandwidth loss")!=std::string::npos,
        "Audio Cable did not admit the 60 dB Generous budget");
    controller.select(F::fast_expected_snr,"generous-baseline");
    check(expected.selected=="generous-baseline"&&controller.enabled(C::fast_transmit)&&
        generous_detail.find("Generous theoretical estimate · 70 dB declared")!=std::string::npos&&
        generous_detail.find("0% bandwidth loss")!=std::string::npos&&
        generous_detail.find("Burst repair · 255 source cycles + 3 parity cycles")!=std::string::npos,
        "Cable Baseline Generous did not apply its modeled reserve at the new reference");
    for(const auto* snr:{"50","40"}) {
        const auto id=std::string("generous:")+snr;
        controller.select(F::fast_expected_snr,id);
        check(expected.selected==id&&controller.enabled(C::fast_transmit)&&
            generous_detail.find(std::string("Generous theoretical estimate · ")+snr+" dB declared")!=std::string::npos&&
            generous_detail.find("0% bandwidth loss")!=std::string::npos&&
            generous_detail.find("Burst repair · 255 source cycles + 3 parity cycles")!=std::string::npos,
            "Audio Cable did not use its high-SNR Generous budget");
    }
    controller.select(F::fast_expected_snr,"generous:0");
    check(expected.selected=="generous:0"&&controller.enabled(C::fast_transmit)&&
        generous_detail.find("1% bandwidth loss")!=std::string::npos,
        "Audio Cable did not apply the lower tiers' 1% bandwidth allowance");
    controller.select(F::fast_expected_snr,"generous:-20");
    check(expected.selected=="generous:-20"&&controller.enabled(C::fast_transmit)&&
        generous_detail.find(" · Single carrier · 4-QAM · 15.625 symbols/s")!=std::string::npos,
        "The low-rate cable receiver was not reachable through Expected SNR");
    const auto minimum=std::ranges::find(expected.options,"generous:-30",&ui::Option::id);
    check(minimum!=expected.options.end()&&!minimum->enabled,
        "Cable admitted a sensitivity row outside its measured receiver budget");
    controller.select(F::fast_profile,"acoustic-short");
    select_clean_tested(controller,"22");
    check_auto_snr(expected,"22","17.5");
    check(expected.options.size()==short_menu.size()&&
        std::ranges::none_of(expected.options,[](const ui::Option& option) {
            return option.id=="generous:60"||option.id=="generous:50"||option.id=="generous:40";
        }),"Audio Cable Expected choices leaked into the Short profile");

    controller.select(F::fast_profile,"ssb");
    controller.select(F::fast_expected_snr,"62");
    constexpr std::array ssb_menu{
        MenuRow{"manual","Manual"},MenuRow{"62","Auto: Tested 62dB SNR 2.4kHz bw"},
        MenuRow{"generous-baseline","Auto: Baseline Generous 62dB SNR 2.4kHz bw"},
        MenuRow{"generous:60","Auto: Generous -00%bw 60dB SNR 2.4kHz bw"},
        MenuRow{"generous:50","Auto: Generous -00%bw 50dB SNR 2.4kHz bw"},
        MenuRow{"generous:40","Auto: Generous -00%bw 40dB SNR 2.4kHz bw"},
        MenuRow{"generous:30","Auto: Generous -00%bw 30dB SNR 2.4kHz bw"},
        MenuRow{"generous:20","Auto: Generous -00%bw 20dB SNR 2.4kHz bw"},
        MenuRow{"generous:10","Auto: Generous -00%bw 10dB SNR 2.4kHz bw"},
        MenuRow{"generous:0","Auto: Generous -05%bw 0dB SNR 2.4kHz bw"},
        MenuRow{"generous:-10","Auto: Generous -05%bw -10dB SNR 2.4kHz bw"},
        MenuRow{"generous:-20","Auto: Generous -05%bw -20dB SNR 2.4kHz bw"},
        MenuRow{"generous:-30","Auto: Generous -05%bw -30dB SNR 2.4kHz bw"}};
    check(std::ranges::equal(expected.options,ssb_menu,[](const ui::Option& option,const MenuRow& row) {
        return option.id==row.first&&option.label==row.second;
    }),"SSB Expected menu did not match its specified order and labels");
    check_auto_snr(expected,"62","2.4");
    const auto ssb_spreads=controller.field(F::fast_sim_spread).options;
    check(ssb_spreads.size()==tuning::spread_presets().size()+2&&
          ssb_spreads[0].id=="none"&&ssb_spreads[1].id=="acoustic-worst",
        "SSB did not expose all Fast declared spreads with Acoustic Worst after None");
    for(const auto& spread:ssb_spreads) {
        controller.select(F::fast_sim_spread,spread.id);
        check(controller.field(F::fast_sim_spread).selected==spread.id&&expected.selected=="62",
            "An SSB spread could not be selected while keeping Tested");
    }
    controller.select(F::fast_sim_spread,"acoustic-worst");
    check(controller.enabled(C::fast_transmit)&&generous_detail.find(" · OFDM · 4-QAM · ")!=std::string::npos&&
          generous_detail.find("LDPC frame: 16200 bits")!=std::string::npos,
        "The SSB long-delay OFDM preset lost its admitted 16200-bit geometry through the GUI");
    controller.select(F::fast_sim_spread,"none");
    controller.select(F::fast_expected_snr,"generous-baseline");
    check(expected.selected=="generous-baseline"&&controller.enabled(C::fast_transmit)&&
        generous_detail.find("Generous theoretical estimate · 62 dB declared")!=std::string::npos&&
        generous_detail.find("5% bandwidth loss")!=std::string::npos,
        "SSB Baseline Generous did not apply its modeled reserves at the 62 dB reference");
    for(const auto snr:{"60","50","40","30"}) {
        const auto id=std::string("generous:")+snr;
        controller.select(F::fast_expected_snr,id);
        check(expected.selected==id&&controller.enabled(C::fast_transmit)&&
            generous_detail.find(std::string("Generous theoretical estimate · ")+snr+" dB declared")!=std::string::npos&&
            generous_detail.find("5% bandwidth loss")!=std::string::npos,
            "SSB did not apply its model to a high-SNR Generous choice");
    }
    controller.select(F::fast_sim_spread,"aurora-worst");
    controller.select(F::fast_expected_snr,"62");
    controller.select(F::fast_ofdm,"disabled");
    controller.select(F::fast_constellation,wide_binary_fsk);
    check(controller.field(F::fast_constellation).selected==wide_binary_fsk&&
        generous_detail.find("parallel groups")==std::string::npos,
        "SSB did not retain the wide FSK constellation with OFDM disabled");
    controller.select(F::fast_ofdm,"auto");
    check(controller.field(F::fast_constellation).selected==wide_binary_fsk&&
        generous_detail.find("4 parallel groups")!=std::string::npos&&controller.enabled(C::fast_transmit),
        "Restoring OFDM Auto did not restore the SSB profile's four FSK pairs");
    controller.select(F::fast_sim_spread,"none");
    controller.select(F::fast_profile,"fm");
    controller.select(F::fast_expected_snr,"62");
    check_auto_snr(expected,"62","2.4");
    constexpr std::array fm_menu{
        MenuRow{"manual","Manual"},MenuRow{"62","Auto: Tested 62dB SNR 2.4kHz bw"},
        MenuRow{"generous-baseline","Auto: Baseline Generous 62dB SNR 2.4kHz bw"},
        MenuRow{"generous:40","Auto: Generous -00%bw 40dB SNR 2.4kHz bw"},
        MenuRow{"generous:30","Auto: Generous -00%bw 30dB SNR 2.4kHz bw"},
        MenuRow{"generous:20","Auto: Generous -00%bw 20dB SNR 2.4kHz bw"},
        MenuRow{"generous:10","Auto: Generous -00%bw 10dB SNR 2.4kHz bw"},
        MenuRow{"generous:0","Auto: Generous -01%bw 0dB SNR 2.4kHz bw"},
        MenuRow{"generous:-10","Auto: Generous -01%bw -10dB SNR 2.4kHz bw"},
        MenuRow{"generous:-20","Auto: Generous -01%bw -20dB SNR 2.4kHz bw"},
        MenuRow{"generous:-30","Auto: Generous -01%bw -30dB SNR 2.4kHz bw"}};
    check(std::ranges::equal(expected.options,fm_menu,[](const ui::Option& option,const MenuRow& row) {
        return option.id==row.first&&option.label==row.second;
    }),"FM Expected choices differ from its specification");
    for(const auto* spread:{"none","hf-best"}) {
        controller.select(F::fast_sim_spread,spread);
        controller.select(F::fast_expected_snr,"generous-baseline");
        check(expected.selected=="generous-baseline"&&controller.enabled(C::fast_transmit)&&
            generous_detail.find("Generous theoretical estimate · 62 dB declared")!=std::string::npos&&
            generous_detail.find("0.1% bandwidth loss")!=std::string::npos,
            "FM Baseline Generous did not use the 62 dB reference for the declared spread");
    }
    controller.close();
}

void generous_fsk_controls() {
    using F=ui::Field;using C=ui::Command;
    fast_ui::Controller controller([] {return false;});
    const auto& expected=controller.field(F::fast_expected_snr);
    const auto& ofdm=controller.field(F::fast_ofdm);
    const auto& detail=controller.field(F::fast_detail).text;
    const auto& constellation=controller.field(F::fast_constellation);
    const auto expected_admission=[&](std::string_view id,bool admitted) {
        return std::ranges::any_of(expected.options,[&](const ui::Option& option) {
            return option.id==id&&option.enabled==admitted;
        });
    };
    const auto short_tracked_qam=[&] {
        return constellation.selected=="4"&&
            detail.find(" · Single carrier · 4-QAM · 125.00 symbols/s · 1500 Hz carrier")!=std::string::npos&&
            controller.field(F::fast_diagnostics).text.find("24.1 bit/s")!=std::string::npos&&
            controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen);
    };

    controller.edit(F::fast_text,"Lower Expected fallback");
    controller.select(F::fast_sim_spread,"none");
    controller.select(F::fast_expected_snr,"generous:10");
    const auto clean_short_detail=detail;
    check(expected.selected=="generous:10"&&detail.find(" · OFDM · 4-QAM · ")!=std::string::npos,
        "Short's clean 10 dB profile lost its admitted OFDM waveform");
    controller.select(F::fast_sim_spread,"ft8-disturbed");
    check(expected.selected=="generous:10"&&expected_admission("generous:10",true)&&ofdm.selected=="auto"&&
        short_tracked_qam()&&controller.field(F::fast_airtime).text.starts_with("Transmit ≈ "),
        "Short at 10 dB and HF Common spread did not present tracked 4-QAM and its airtime");
    check(expected_admission("generous:0",false),
        "Short at HF Common spread admitted the weaker 0 dB declaration");
    controller.select(F::fast_ofdm,"disabled");
    check(ofdm.selected=="disabled"&&expected.selected=="generous:10"&&short_tracked_qam(),
        "Force Disable lost the admitted Short tracked 4-QAM waveform");
    controller.select(F::fast_ofdm,"auto");
    check(ofdm.selected=="auto"&&expected.selected=="generous:10"&&short_tracked_qam(),
        "Returning to OFDM Auto lost the admitted Short tracked 4-QAM waveform");
    for(const auto id:{"generous-baseline","generous:20"}) {
        controller.select(F::fast_expected_snr,id);
        check(expected.selected==id&&expected_admission(id,true)&&constellation.selected==wide_binary_fsk&&
            detail.find("32 parallel groups")!=std::string::npos&&
            controller.field(F::fast_diagnostics).text.find("36.2 bit/s")!=std::string::npos&&
            controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen),
            "Short HF Common lost the 32-pair bank at a stronger Generous level");
    }
    controller.select(F::fast_expected_snr,"generous:10");
    controller.select(F::fast_sim_spread,"acoustic-worst");
    check(expected.selected=="generous:10"&&expected_admission("generous:10",true)&&
        detail.find("OFDM · 4-QAM · 504–10998 Hz")!=std::string::npos&&
        controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen),
        "Short 10 dB did not replace its HF Common single carrier with long-delay OFDM");
    controller.select(F::fast_sim_spread,"ft8-disturbed");
    check(expected.selected=="generous:10"&&expected_admission("generous:10",true)&&short_tracked_qam(),
        "Returning to HF Common did not restore Short tracked 4-QAM");
    for(const auto spread:{"eme-focused","aurora-best"}) {
        controller.select(F::fast_sim_spread,spread);
        check(expected.selected=="generous:10"&&expected_admission("generous:10",true)&&
            constellation.selected==wide_binary_fsk&&
            detail.find("125.00 Hz tone spacing · 15.6250 symbols/s")!=std::string::npos&&
            detail.find("32 parallel groups")==std::string::npos&&
            controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen),
            "Short shallow spread at 10 dB did not retain the admitted single wide FSK pair");
    }
    for(const auto spread:{"hf-moderate","hf-worst","aurora-worst"}) {
        controller.select(F::fast_sim_spread,spread);
        check(expected.selected=="generous:10"&&expected_admission("generous:10",true)&&
            constellation.selected==wide_binary_fsk&&
            detail.find("125.00 Hz tone spacing · 15.6250 symbols/s")!=std::string::npos&&
            detail.find("32 parallel groups")!=std::string::npos&&
            detail.find("8 observations per coded label")!=std::string::npos&&
            controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen),
            "Short spread at 10 dB did not select the admitted diverse wide FSK bank");
    }
    controller.select(F::fast_expected_snr,"generous:20");
    const auto wide_pair=[&](bool bank) {
        return expected.selected=="generous:20"&&expected_admission("generous:20",true)&&
            constellation.selected==wide_binary_fsk&&
            detail.find("125.00 Hz tone spacing · 15.6250 symbols/s")!=std::string::npos&&
            detail.find(bank?"32 parallel groups":"weaker tone")!=std::string::npos&&
            controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen);
    };
    check(ofdm.selected=="auto"&&wide_pair(true)&&expected_admission("generous:0",false),
        "Short Aurora Worst Auto did not select the erasure-tolerant bank at 20 dB");
    controller.select(F::fast_ofdm,"disabled");
    check(ofdm.selected=="disabled"&&wide_pair(false),
        "Force Disable did not retain the admitted Aurora Worst single wide pair");
    controller.select(F::fast_ofdm,"auto");
    check(ofdm.selected=="auto"&&wide_pair(true),
        "Restoring OFDM Auto did not restore the admitted Aurora Worst parallel bank");
    controller.select(F::fast_sim_spread,"none");
    controller.select(F::fast_expected_snr,"generous:10");
    check(expected.selected=="generous:10"&&detail==clean_short_detail&&
        controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen),
        "Clearing spread did not return Short to its admitted OFDM waveform");

    controller.select(F::fast_profile,"ssb");
    select_clean_tested(controller,"62");
    const auto tested_detail=detail;
    check_auto_snr(expected,"62","2.4");
    check(expected_admission("generous:10",true),"SSB did not expose the usable 10 dB clean choice");
    controller.select(F::fast_expected_snr,"generous:10");
    const auto clean_ssb_detail=detail;
    check(expected.selected=="generous:10"&&ofdm.selected=="auto"&&
        controller.enabled(C::fast_transmit)&&controller.enabled(C::fast_listen)&&
        detail.find("Generous theoretical estimate · 10 dB declared")!=std::string::npos&&
        controller.field(F::fast_airtime).text.starts_with("Transmit ≈ "),
        "SSB Auto did not present its admitted 10 dB waveform and airtime");
    controller.select(F::fast_ofdm,"disabled");
    check(ofdm.selected=="disabled"&&controller.enabled(C::fast_transmit)&&detail.find(" · OFDM · ")==std::string::npos,
        "Force Disable did not admit a single-carrier SSB waveform");
    controller.select(F::fast_ofdm,"auto");
    check(ofdm.selected=="auto"&&detail==clean_ssb_detail,"Returning to OFDM Auto lost the admitted SSB waveform");
    controller.select(F::fast_sim_spread,"aurora-best");
    const bool aurora_admitted=expected_admission("generous:10",true);
    check(expected.selected=="generous:10"&&controller.enabled(C::fast_transmit)==aurora_admitted&&
        controller.enabled(C::fast_listen)==aurora_admitted,
        "SSB Aurora Best did not apply its 10 dB admission decision to both actions");
    controller.select(F::fast_sim_spread,"none");
    check(expected.selected=="generous:10"&&expected_admission("generous:10",true)&&detail==clean_ssb_detail,
        "Clearing spread did not restore the admitted SSB waveform");
    controller.select(F::fast_expected_snr,"62");
    check_auto_snr(expected,"62","2.4");
    check(detail==tested_detail,"Returning to Tested did not restore the original SSB QAM waveform");

    controller.select(F::fast_profile,"wire");
    controller.select(F::fast_expected_snr,"generous:0");
    check(expected.selected=="generous:0"&&controller.enabled(C::fast_transmit),
        "Lower Expected cable Auto did not admit a usable waveform");
    const auto cable_auto_detail=detail;
    controller.select(F::fast_ofdm,"disabled");
    check(ofdm.selected=="disabled"&&expected.selected=="generous:0"&&controller.enabled(C::fast_transmit)&&
        detail.find(" · OFDM · ")==std::string::npos,
        "Lower Expected cable Force Disable did not return a usable single-carrier waveform");
    controller.select(F::fast_ofdm,"auto");
    check(ofdm.selected=="auto"&&expected.selected=="generous:0"&&detail==cable_auto_detail,
        "Restoring cable Auto did not restore the admitted QAM OFDM waveform");
    controller.close();
}

void snr_and_symbol_rate_controls() {
    using F=ui::Field;using C=ui::Command;
    unsigned acquisitions=0;
    fast_ui::Controller controller([&] {++acquisitions;return false;});
    check(controller.field(F::fast_profile).selected=="acoustic-short"&&
        controller.field(F::fast_sim_spread).selected=="acoustic-worst"&&
        controller.field(F::fast_expected_snr).selected=="generous:10"&&
        controller.field(F::fast_symbol_rate).selected=="auto"&&controller.field(F::fast_mono).selected=="left"&&
        controller.field(F::fast_volume).selected=="100",
        "Fast GUI did not load the short acoustic room preset and playback settings");
    for(const auto field:{F::fast_expected_snr,F::fast_symbol_rate}) {
        const auto& c=control(field);
        check(c.kind==ui::Kind::choice&&c.persistent==(field==F::fast_expected_snr)&&c.scope==ui::ScreenScope::fast&&c.help[0],
            "SNR/rate dropdown is missing from the shared Fast screen or lacks help");
    }
    struct DefaultSnr {std::string_view channel;std::string_view id;std::string_view reference;};
    constexpr std::array snr_defaults{
        DefaultSnr{"wire","70","17.45"},DefaultSnr{"ssb","62","2.4"},DefaultSnr{"fm","62","2.4"},
        DefaultSnr{"acoustic","25","17.5"},DefaultSnr{"acoustic-short","22","17.5"}
    };
    for(const auto& preset:snr_defaults) {
        controller.select(F::fast_profile,std::string(preset.channel));
        select_clean_tested(controller,preset.id);
        check_auto_snr(controller.field(F::fast_expected_snr),preset.id,preset.reference);
        const auto detail=controller.field(F::fast_detail).text;
        check(detail.find("Auto preset · "+std::string(preset.id)+" dB SNR (assumed)")!=std::string::npos&&
            controller.field(F::fast_symbol_rate).selected=="auto",
            "Channel change left waveform settings from a previous Expected SNR");
        controller.select(F::fast_expected_snr,"13");
        check_auto_snr(controller.field(F::fast_expected_snr),preset.id,preset.reference);
        check(controller.field(F::fast_detail).text==detail,
            "A removed Expected SNR choice changed the resolved modem settings");
    }
    controller.select(F::fast_profile,"acoustic");
    check(controller.field(F::fast_expected_snr).selected=="generous:10"&&
        controller.field(F::fast_symbol_rate).selected=="auto"&&controller.field(F::fast_mono).selected=="left"&&
        controller.field(F::fast_volume).selected=="100",
        "Acoustic profile did not load its independent default SNR and playback settings");
    const auto& acoustic_spreads=controller.field(F::fast_sim_spread).options;
    check(acoustic_spreads.size()>2&&acoustic_spreads[0].id=="none"&&
        acoustic_spreads[1].id=="acoustic-worst"&&acoustic_spreads[1].label=="Acoustic worst 0.5Hz 35ms"&&
        std::ranges::none_of(acoustic_spreads,[](const auto& option){return option.id=="room-echo";}),
        "Fast acoustic spread menu did not retire Room Echo and keep Acoustic Worst after None");
    controller.select(F::fast_profile,"acoustic-short");
    check(controller.field(F::fast_sim_spread).options.size()>1&&
        controller.field(F::fast_sim_spread).options[1].id=="acoustic-worst",
        "Fast short-acoustic profile omitted its declared acoustic worst spread");
    controller.select(F::fast_sim_spread,"acoustic-worst");
    check(controller.field(F::fast_sim_spread).selected=="acoustic-worst"&&
        controller.field(F::fast_detail).text.find("OFDM · 4-QAM")!=std::string::npos&&
        controller.field(F::fast_detail).text.find("waveform unavailable")==std::string::npos,
        "Fast short-acoustic worst spread did not select a usable 4-QAM OFDM waveform");
    controller.select(F::fast_sim_spread,"none");
    controller.select(F::fast_profile,"acoustic");
    const auto acoustic_worst=tuning::parse_fast_spread_preset("acoustic-worst");
    check(acoustic_worst.delay_ms==35.&&acoustic_worst.doppler_hz==.5&&
        acoustic_worst.doppler_law==tuning::SpreadPreset::DopplerLaw::gaussian_rays,
        "Fast acoustic worst spread did not resolve to 0.5 Hz Gaussian Doppler and 35 ms delay");
    controller.select(F::fast_sim_spread,"acoustic-worst");
    check(controller.field(F::fast_detail).text.find("OFDM · 4-QAM")!=std::string::npos&&
        controller.field(F::fast_detail).text.find("waveform unavailable")==std::string::npos,
        "Fast bulk-acoustic worst spread did not select a usable 4-QAM OFDM waveform");
    controller.select(F::fast_sim_spread,"none");
    controller.select(F::fast_expected_snr,"25");
    const auto default_acoustic=fast::resolve_snr_preset(fast::Channel::acoustic,25).profile;
    const auto& selected_depth=controller.field(F::fast_depth);
    check(selected_depth.selected==std::to_string(default_acoustic.interleave_depth)&&
        std::ranges::any_of(selected_depth.options,[&](const auto& option) {
            return option.id==selected_depth.selected&&option.enabled;
        }),"Automatic acoustic depth has no matching selectable dropdown entry");
    const auto detail=controller.field(F::fast_detail).text;
    check(detail.find("reference bandwidth")!=std::string::npos&&
        detail.find("Auto preset · 25 dB SNR (assumed)")!=std::string::npos&&
        detail.find("not measured throughput or receiver qualification")!=std::string::npos,
        "Automatic preset was presented as measured or negotiated SNR");
    const auto options=fast::symbol_rate_options(default_acoustic);
    const auto current=fast::symbol_rate_option_id(default_acoustic);
    check(std::ranges::any_of(controller.field(F::fast_symbol_rate).options,[&](const auto& option) {
        return option.id==current&&option.enabled;
    }),"Automatic acoustic timing has no matching explicit rate option");
    const auto rate=std::find_if(options.begin(),options.end(),[&](const auto& option){return option.id!="auto"&&option.id!=current;});
    check(rate!=options.end(),"Acoustic symbol-rate dropdown has no alternate timing");
    controller.select(F::fast_symbol_rate,rate->id);
    check(controller.field(F::fast_symbol_rate).selected==rate->id&&
        controller.field(F::fast_expected_snr).selected=="25"&&
        controller.field(F::fast_detail).text.find("Manual waveform")!=std::string::npos,
        "Explicit acoustic timing lost the channel SNR or the manual waveform status");
    controller.select(F::fast_constellation,"64");controller.toggle(F::fast_mono,false);
    controller.select(F::fast_volume,"60");
    check(controller.field(F::fast_symbol_rate).selected==rate->id,
        "Manual constellation edit reset explicit symbol timing");
    controller.select(F::fast_profile,"wire");
    check(controller.field(F::fast_expected_snr).selected=="generous:50"&&
        controller.field(F::fast_symbol_rate).selected=="auto"&&controller.field(F::fast_mono).selected=="left"&&
        controller.field(F::fast_volume).selected=="100",
        "Acoustic overrides leaked into the cable profile");
    controller.select(F::fast_profile,"acoustic");
    check(controller.field(F::fast_expected_snr).selected=="generous:10"&&
        controller.field(F::fast_symbol_rate).selected=="auto"&&
        controller.field(F::fast_mono).selected=="stereo"&&
        controller.field(F::fast_volume).selected=="60",
        "Changing channel did not reset the SNR/profile preset while preserving output routing");
    controller.select(F::fast_expected_snr,"25");
    controller.select(F::fast_fec,"sparse");
    check_auto_snr(controller.field(F::fast_expected_snr),"25","17.5");
    controller.select(F::fast_constellation,"64");
    controller.select(F::fast_symbol_rate,"auto");
    check(controller.field(F::fast_constellation).selected=="64"&&
        controller.field(F::fast_expected_snr).selected=="25"&&
        controller.field(F::fast_symbol_rate).selected=="auto"&&
        controller.field(F::fast_detail).text.find("Manual waveform")!=std::string::npos&&
        controller.field(F::fast_detail).text.find("25 dB expected SNR")!=std::string::npos,
        "Automatic timing discarded independent manual constellation settings");
    auto excessive_manual=default_acoustic;
    excessive_manual.constellation=4194304;
    excessive_manual=fast::apply_symbol_rate_option(excessive_manual,"auto");
    bool excessive_rejected=false;
    try {fast::validate_fast_expected_snr(excessive_manual,25);}catch(const Error&) {excessive_rejected=true;}
    const auto excessive_option=std::any_of(controller.field(F::fast_constellation).options.begin(),
        controller.field(F::fast_constellation).options.end(),[](const auto& option){return option.id=="4194304";});
    check(excessive_rejected&&excessive_option,
        "The retained-SNR override fixture is not a supported GUI choice rejected by the common bound");
    controller.select(F::fast_constellation,"4194304");
    check(controller.field(F::fast_constellation).selected=="64"&&
          !controller.field(F::fast_status).text.empty(),
        "A second manual modulation override bypassed the channel's Expected SNR bound");
    controller.select(F::fast_expected_snr,"25");
    check_auto_snr(controller.field(F::fast_expected_snr),"25","17.5");
    check(controller.field(F::fast_constellation).selected==std::to_string(default_acoustic.constellation)&&
        controller.field(F::fast_symbol_rate).selected=="auto"&&
        controller.field(F::fast_detail).text.find("Auto preset · 25 dB SNR (assumed)")!=std::string::npos,
        "Selecting the channel's Auto SNR did not restore automatic waveform settings");
    controller.select(F::fast_profile,"acoustic-short");
    select_clean_tested(controller,"22");
    const auto short_acoustic=fast::resolve_snr_preset(fast::Channel::acoustic_short,22).profile;
    check(controller.field(F::fast_profile).selected=="acoustic-short"&&
        controller.field(F::fast_expected_snr).selected=="22"&&
        controller.field(F::fast_symbol_rate).selected=="auto"&&
        controller.field(F::fast_constellation).selected==std::to_string(short_acoustic.constellation)&&
        controller.field(F::fast_depth).selected==std::to_string(short_acoustic.interleave_depth)&&
        controller.field(F::fast_mono).selected=="left"&&controller.field(F::fast_volume).selected=="100"&&
        controller.field(F::fast_detail).text.find("acoustic-short")!=std::string::npos,
        "Short acoustic profile did not select its independent room preset");
    check(controller.field(F::fast_coding).options.size()==3U&&
        controller.field(F::fast_coding).options[0].id=="half"&&
        controller.field(F::fast_coding).options.back().id=="three-quarters",
        "Short-transfer acoustic offered unsupported coding rates");
    const auto short_coding=controller.field(F::fast_coding).selected;
    controller.select(F::fast_coding,"nine-tenths");
    check(controller.field(F::fast_coding).selected==short_coding,
        "Unsupported normal-frame LDPC rate was accepted for short-transfer acoustic");
    controller.select(F::fast_coding,"two-thirds");
    check(controller.field(F::fast_coding).selected=="two-thirds"&&
        controller.field(F::fast_expected_snr).selected=="22",
        "Short profile rejected the supported LDPC selection or changed Expected SNR");
    controller.select(F::fast_mono,"right");
    controller.select(F::fast_profile,"acoustic");
    check(controller.field(F::fast_expected_snr).selected=="generous:10"&&
        controller.field(F::fast_mono).selected=="stereo",
        "Short-transfer acoustic settings changed the existing acoustic profile");
    controller.select(F::fast_expected_snr,"25");
    check(
        controller.field(F::fast_depth).selected==std::to_string(default_acoustic.interleave_depth)&&
        controller.field(F::fast_coding).options.size()==6,"Acoustic Tested lost its coding choices");
    controller.select(F::fast_profile,"acoustic-short");
    check(controller.field(F::fast_expected_snr).selected=="generous:10"&&
        controller.field(F::fast_mono).selected=="right",
        "Returning to short-transfer acoustic did not reset SNR while retaining its output routing");
    controller.select(F::fast_profile,"wire");
    check(controller.field(F::fast_expected_snr).selected=="generous:50",
        "Returning to cable did not select its Generous 50 dB default");
    controller.select(F::fast_expected_snr,"70");
    controller.set_selected(true);controller.activate(C::fast_listen);
    check(acquisitions==1&&controller.active()&&controller.field(F::fast_expected_snr).enabled&&
        controller.field(F::fast_constellation).enabled,"Pending listening disabled editable modem settings");
    controller.select(F::fast_constellation,"4194304");
    check(controller.field(F::fast_symbol_rate).enabled,"Pending listening disabled the editable QAM symbol rate");
    controller.select(F::fast_expected_snr,"70");controller.edit(F::fast_text,"Draft while waiting for input");
    check(controller.field(F::fast_expected_snr).selected=="70"&&controller.enabled(C::fast_transmit),
        "Listening could not accept a new profile or transmit draft");
    check(!controller.enabled(C::fast_cancel),"A pending listener exposed Cancel transmission");
    controller.activate(C::fast_cancel);check(controller.active(),"Cancel transmission stopped a listener");
    controller.set_selected(false);
    check(!controller.active()&&controller.field(F::fast_expected_snr).enabled&&controller.field(F::fast_constellation).enabled,
        "Leaving Fast mode did not release pending audio acquisition");
    controller.close();
}
void presentation_and_retention() {
    using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});
    const auto& mode=control(F::fast_mode);
    check(mode.kind==ui::Kind::choice&&mode.persistent&&mode.scope==ui::ScreenScope::shared&&app.field(F::fast_mode).selected=="robust",
          "Simulation launch must retain the Robust Modem facilities");
    check(app.field(F::fast_mode).options.size()==4&&app.field(F::fast_mode).options[0].label=="Fast Modem"&&
        app.field(F::fast_mode).options[1].label=="Robust Modem"&&
        app.field(F::fast_mode).options[2].label=="Legacy Modem"&&
        app.field(F::fast_mode).options[3].label=="Matrix Modem","Modem selector labels changed");
    const auto& wrong_key=control(F::wrong_key_admission);
    check(wrong_key.kind==ui::Kind::choice&&wrong_key.label==std::string("Wrong Key Admission")&&wrong_key.persistent&&
          wrong_key.font_size==11&&control(F::symbol_burst_random).font_size==11&&
          wrong_key.purpose==ui::ControlPurpose::presentation&&!wrong_key.open_upward&&
          std::string(wrong_key.help).find("1/10 means 90% filtered")!=std::string::npos&&
          std::string(wrong_key.help).find("* Extrapolated model target")!=std::string::npos&&
          std::string(wrong_key.help).find("visibility in coarse HF reference tests")!=std::string::npos&&
          std::string(wrong_key.help).find("not exact power costs or statistical bounds")!=std::string::npos&&
          std::string(wrong_key.help).find("No guaranteed rejection fraction, fixed dB cost, daily rate or authentication")!=std::string::npos&&
          app.control(wrong_key).visible&&app.control(wrong_key).enabled&&
          app.field(F::wrong_key_admission).selected=="current"&&app.field(F::wrong_key_admission).options.size()==6&&
          app.field(F::wrong_key_admission).options[0].label=="Unfiltered"&&
          app.field(F::wrong_key_admission).options[1].label=="2/3 reduction ~1dB"&&
          app.field(F::wrong_key_admission).options[2].label=="1/3 reduction ~2dB"&&
          app.field(F::wrong_key_admission).options[3].label=="1/10 reduction ~3dB"&&
          app.field(F::wrong_key_admission).options[4].label=="1/100 reduction ~6dB*"&&
          app.field(F::wrong_key_admission).options.back().label=="1/1000 reduction ~6dB*",
          "Wrong Key Admission must expose reversible Robust browser filters and their limits");
    app.select(wrong_key,"guarded");
    check(app.field(F::wrong_key_admission).selected=="guarded","Wrong Key Admission choice was not accepted");
    app.select(mode,"fast");
    check(!app.control(wrong_key).visible&&!app.control(wrong_key).enabled&&
          app.field(F::wrong_key_admission).selected=="guarded",
          "Wrong Key Admission leaked into Fast mode or lost its retained Robust choice");
    app.select(mode,"robust");
    check(app.control(wrong_key).visible&&app.control(wrong_key).enabled&&
          app.field(F::wrong_key_admission).selected=="guarded",
          "Returning to Robust did not restore Wrong Key Admission selection");
    app.toggle(F::developer_mode,true);app.select_page(ui::Page::compression);
    app.edit(F::binary,"001");const auto bits=app.field(F::binary).text;
    app.select(F::fec,"off");const auto fec=app.field(F::fec).selected;
    app.select(mode,"fast");
    check(app.field(F::fast_mode).selected=="fast","Fast Modem choice was not accepted");
    check(app.field(F::fast_profile).selected=="acoustic-short"&&
        app.field(F::fast_sim_spread).selected=="acoustic-worst"&&app.field(F::fast_expected_snr).selected=="generous:10"&&
        app.field(F::fast_mono).selected=="left"&&app.field(F::fast_volume).selected=="100",
        "Fast must load the short acoustic room waveform and playback settings");
    select_clean_tested(app,"22");
    app.select_page(ui::Page::fast_modem);
    check(app.field(F::fast_ofdm).selected=="auto"&&app.control(control(F::fast_ofdm)).enabled&&!control(F::fast_ofdm).read_only&&
          app.field(F::fast_ofdm).options.size()==2&&
          std::any_of(app.field(F::fast_ofdm).options.begin(),app.field(F::fast_ofdm).options.end(),
              [](const auto& option){return option.id=="disabled"&&option.label=="Force Disable";}),
          "Fast Modem details omitted the editable OFDM policy");
    app.select(control(F::fast_constellation),"4-31.25spacing_31.25rate-FSK");
    check(app.field(F::fast_constellation).selected=="4-31.25spacing_31.25rate-FSK"&&
          app.field(F::fast_expected_snr).selected=="22"&&
          app.field(F::fast_detail).text.find("Manual waveform")!=std::string::npos,
          "The visible Short-acoustic Modem details selector rejected its direct FSK choice");
    app.select(control(F::fast_ofdm),"disabled");
    check(app.field(F::fast_ofdm).selected=="disabled"&&
          app.field(F::fast_constellation).selected=="4-31.25spacing_31.25rate-FSK",
          "Forcing OFDM off replaced a manual FSK waveform");
    app.select(F::fast_profile,"acoustic");
    select_clean_tested(app,"25");
    check(app.field(F::fast_ofdm).selected=="disabled"&&app.field(F::fast_expected_snr).selected=="25"&&
          app.field(F::fast_detail).text.find("Single carrier")!=std::string::npos,
          "The acoustic preset bypassed Force Disable or changed its numeric SNR");
    app.select(control(F::fast_ofdm),"auto");
    check(app.field(F::fast_ofdm).selected=="auto"&&app.field(F::fast_expected_snr).selected=="25"&&
          app.field(F::fast_detail).text.find(" · OFDM · ")!=std::string::npos,
          "Restoring OFDM Auto did not restore the supported acoustic OFDM preset");
    app.select(control(F::fast_ofdm),"disabled");
    check(app.field(F::fast_ofdm).selected=="disabled"&&app.field(F::fast_expected_snr).selected=="25"&&
          app.field(F::fast_detail).text.find("Single carrier")!=std::string::npos,
          "Force Disable did not replace the active acoustic OFDM preset");
    app.select(control(F::fast_ofdm),"auto");
    app.select(F::fast_profile,"acoustic-short");
    check(app.field(F::fast_ofdm).selected=="auto"&&app.field(F::fast_detail).text.find(" · OFDM · ")!=std::string::npos,
          "OFDM Auto did not select the short acoustic room waveform");
    app.select(F::fast_expected_snr,"22");
    app.select_page(ui::Page::console);
    check(app.field(F::fast_qr_brightness).selected=="dark"&&app.field(F::fast_qr_brightness).options.size()==4,
        "Fast QR brightness choices/default differ from the shared convention");
    for(const auto& c:ui::console_screen()) {
        if(c.scope==ui::ScreenScope::regular||c.scope==ui::ScreenScope::legacy)check(!app.control(c).visible,"Other modem controls leaked into the fast interface");
        else if(c.scope==ui::ScreenScope::fast&&c.page==ui::Page::console)
            check(app.control(c).visible==(c.field!=F::fast_file),"Fast interface failed to show the selected source controls");
    }
    for(const auto& tab:app.tab_layout(ui::default_width,ui::default_height))
        check(tab.visible==(tab.page==ui::Page::console||tab.page==ui::Page::fast_simulation||tab.page==ui::Page::fast_modem),"Fast tabs are not scoped to Console, Sim / live, and developer Modem details");
    app.select_page(ui::Page::fast_modem);
    app.toggle(F::developer_mode,false);
    for(const auto& tab:app.tab_layout(ui::default_width,ui::default_height))
        check(tab.visible==(tab.page==ui::Page::console),
            "Normal Fast view must hide both Developer pages");
    check(app.page()==ui::Page::console,"Hiding developer pages did not return Fast to Console");
    app.select_page(ui::Page::fast_modem);
    check(app.page()==ui::Page::console&&
          !app.control(control(F::fast_pure_ciphertext)).visible&&!app.control(control(F::fast_line_code)).visible,
        "Fast Modem details remained reachable with Developer mode off");
    for(const auto* security:{"private","amateur_auth"}) {
        app.select(control(F::fast_encryption),security);
        check(app.field(F::fast_encryption).selected==security&&app.control(control(F::fast_encryption)).visible&&
              app.control(control(F::fast_key)).visible&&
              app.control(action(C::fast_open_key)).visible&&app.control(action(C::fast_open_key)).enabled&&
              app.control(action(C::fast_generate_key)).visible&&app.control(action(C::fast_generate_key)).enabled,
            "Fast key setup must stay accessible from the ordinary Console");
    }
    app.select(control(F::fast_encryption),"amateur_zeros");
    app.toggle(F::developer_mode,true);
    const auto acoustic=fast::resolve_snr_preset(fast::Channel::acoustic,25).profile;
    const auto& profiles=app.field(F::fast_profile).options;
    check(profiles.size()==5&&profiles[0].id=="wire"&&profiles[1].id=="ssb"&&
        profiles[2].id=="fm"&&profiles[3].id=="acoustic"&&profiles[4].id=="acoustic-short"&&
          profiles[4].label=="Speakers / mic · short"&&
          qam_catalog_count(app.field(F::fast_constellation))==11&&
          fsk_catalog_count(app.field(F::fast_constellation))==fast::fsk_modes(fast::Channel::acoustic_short).size(),
          "Fast channel/constellation selections are incomplete");
    check(app.field(F::fast_constellation).options.front().id=="4"&&
          app.field(F::fast_constellation).options.front().label=="4-QAM",
        "Fast must label its four-point QAM choice consistently");
    check(!app.field(F::fast_encryption).checked&&app.field(F::fast_encryption).selected=="amateur_zeros"&&
        app.enabled(C::fast_listen)&&!app.enabled(C::fast_transmit),"Fast defaults must use AMATEUR zeros and require nonempty transmit text");
    app.select(F::fast_simulation,"live");
    const auto& tape_time_control=control(F::fast_epoch);
    const auto& cancel_control=action(C::fast_cancel);
    const auto& noise_control=action(C::fast_transmit_noise);
    check(&noise_control==&cancel_control+1&& &tape_time_control==&noise_control+1&&
          app.control(noise_control).visible&&app.control(noise_control).enabled&&
          noise_control.help&&std::string_view(noise_control.help).find("selected security")!=std::string_view::npos&&
          std::string_view(noise_control.help).find("normal receive and save rules")!=std::string_view::npos&&
          app.control(noise_control).label=="Transmit noise",
          "Fast Console omitted or failed to explain Transmit noise between Cancel and Tape time");
    const auto& tape_time_presentation=app.control(tape_time_control);
    check(tape_time_presentation.visible&&tape_time_control.kind==ui::Kind::text&&
          tape_time_control.byte_limit==16&&tape_time_control.label=="Tape time (UTC)",
          "Fast Console omitted its bounded cassette-time editor");
    const auto& mark_tape_control=control(F::fast_mark_tape);
    check(app.control(mark_tape_control).visible&&app.control(mark_tape_control).enabled&&
          mark_tape_control.kind==ui::Kind::toggle&&
          !app.field(F::fast_mark_tape).checked,"Mark tape did not start unchecked beside the tape time");
    app.toggle(mark_tape_control,true);
    check(app.field(F::fast_mark_tape).checked,"Developer could not opt into Mark tape from Console");
    app.edit(F::fast_epoch,"2026-02-29 1");
    check(!app.enabled(C::fast_listen),
          "Invalid cassette date remained eligible for receiving");
    app.edit(F::fast_epoch,"1970-01-01 0");
    check(!app.enabled(C::fast_listen),"The zero Unix epoch remained eligible for replay");
    app.edit(F::fast_epoch,"2024-02-29 86399");
    check(app.enabled(C::fast_listen)&&app.field(F::fast_epoch).text=="2024-02-29 86399",
          "Valid leap-day and seconds were rejected");
    app.toggle(F::developer_mode,false);
    check(app.control(mark_tape_control).visible&&!app.control(mark_tape_control).enabled&&
          !app.field(F::fast_mark_tape).checked&&app.field(F::fast_epoch).text=="2024-02-29 86399",
        "Leaving Developer mode did not turn off Mark tape while preserving manual Tape time");
    app.toggle(F::developer_mode,true);
    check(app.control(mark_tape_control).enabled&&!app.field(F::fast_mark_tape).checked,
        "Re-entering Developer mode silently restored Mark tape");
    app.edit(F::fast_epoch,"");
    check(app.enabled(C::fast_listen),"Blank cassette time did not restore automatic live acquisition");
    const auto option_enabled=[&](F field,std::string_view id) {
        const auto& options=app.field(field).options;
        const auto found=std::find_if(options.begin(),options.end(),[&](const auto& option){return option.id==id;});
        return found!=options.end()&&found->enabled;
    };
    const auto tabs=app.tab_layout(1280,900);
    const auto modem_tab=std::find_if(tabs.begin(),tabs.end(),[](const auto& tab){return tab.page==ui::Page::fast_modem;});
    check(!option_enabled(F::fast_pure_ciphertext,"disabled")&&!option_enabled(F::fast_line_code,"none")&&
        !option_enabled(F::fast_timing_marker,"sync_noise")&&!option_enabled(F::fast_terminator_marker,"noise")&&
        modem_tab!=tabs.end()&&modem_tab->visible,"Fast exposed prohibited options or hid Developer controls");
    const auto& line_code=app.field(F::fast_line_code);
    check(line_code.options.size()==3&&line_code.options[0].id=="auto"&&line_code.options[0].enabled&&
        line_code.options[1].id=="arbitrary"&&line_code.options[1].enabled&&line_code.options[2].id=="none"&&
        line_code.selected=="auto","Fast line coding did not offer just Auto and Arbitrary with None disabled");
    for(const auto retired:{"8b10b","efm","efm_plus"}) {
        app.select(F::fast_line_code,retired);
        check(line_code.selected=="auto","A retired Fast line-code selection overrode Auto");
    }
    const auto& differential=app.field(F::fast_differential);
    check(differential.options.size()==2&&differential.options[0].id=="auto"&&differential.options[0].enabled&&
        differential.options[1].id=="enabled"&&differential.options[1].enabled&&differential.selected=="auto",
        "Fast differential encoding did not offer only Auto and Force Enabled");
    app.select(F::fast_differential,"disabled");
    check(differential.selected=="auto","A retired Force Disabled selection overrode Fast differential encoding");
    check(!app.field(F::fast_key).enabled&&!app.enabled(C::fast_open_key)&&!app.enabled(C::fast_generate_key),"Plain mode retained active key controls");
    check(app.field(F::fast_source).selected=="text"&&control(F::fast_text).multiline&&control(F::fast_text).byte_limit==fast::text_byte_limit,
          "Fast text composer must be the default and bound UTF-8 input to 32768 bytes");
    const std::string fast_text="Fast UTF-8 café\nSecond line";
    app.edit(control(F::fast_text),fast_text);
    check(app.enabled(C::fast_transmit)&&app.command_label(C::fast_transmit)=="Transmit text","Plain text source did not enable source-aware transmit");
    app.toggle(F::fast_encryption,true);
    check(!app.enabled(C::fast_listen)&&!app.enabled(C::fast_transmit)&&app.enabled(C::fast_open_key),"Encrypted Fast allowed a missing key or disabled key loading");
    check(app.field(F::fast_auth).text=="Receive integrity · no received stream yet","Unused receiver was labeled with an encryption result before any transfer");
    app.activate(C::fast_listen);check(!app.enabled(C::fast_cancel),"Missing encryption key silently started plain reception");
    app.toggle(F::fast_encryption,false);
    app.edit(control(F::binary),"111");app.select(control(F::fec),"rs60");
    app.edit(F::message,"stale");app.dispatch(C::use_text);app.navigate(ui::Page::planner);
    check(app.field(F::binary).text==bits&&app.field(F::fec).selected==fec,"Inactive regular callbacks mutated retained settings");
    app.select(F::fast_line_code,"arbitrary");
    check(line_code.selected=="arbitrary","Fast could not select Arbitrary line coding explicitly");
    app.select(F::fast_line_code,"auto");
    check(line_code.selected=="auto","Fast could not restore Auto line coding");
    app.select(F::fast_differential,"enabled");
    check(differential.selected=="enabled","Fast could not explicitly enable differential encoding");
    app.select(F::fast_differential,"auto");
    check(differential.selected=="auto","Fast could not restore Auto differential encoding");
    app.select(control(F::fast_profile),"ssb");
    select_clean_tested(app,"62");
    app.select(F::fast_sim_selective,"off");
    const auto clean_ssb_detail=app.field(F::fast_detail).text;
    check(clean_ssb_detail.find("LDPC frame: ")!=std::string::npos,
          "Explicit clean SSB configuration did not expose its frame geometry");
    check_auto_snr(app.field(F::fast_expected_snr),"62","2.4");
    app.select(F::fast_expected_snr,"20");
    check_auto_snr(app.field(F::fast_expected_snr),"62","2.4");
    check(clean_ssb_detail.find("Auto preset · 62 dB SNR (assumed)")!=std::string::npos&&
          clean_ssb_detail.find("Pre-data training")!=std::string::npos&&
          clean_ssb_detail.find("not measured throughput or receiver qualification")!=std::string::npos,
          "SSB expected SNR did not distinguish its preset from estimated rate and receiver qualification");
    check(std::any_of(app.field(F::fast_coding).options.begin(),app.field(F::fast_coding).options.end(),
        [](const auto& option){return option.id=="eight-ninths";}),
        "Short SSB hid standard-frame rates needed for manual normalization");
    app.select(F::fast_constellation,"64");app.select(F::fast_coding,"eight-ninths");app.select(F::fast_depth,"8");
    check(app.field(F::fast_detail).text.find("LDPC frame: 64800 bits")!=std::string::npos&&
          app.field(F::fast_constellation).selected=="64"&&app.field(F::fast_coding).selected=="eight-ninths"&&
          app.field(F::fast_depth).selected=="8",
          "Manual SSB high-rate choices did not normalize transactionally to the standard frame");
    app.select(F::fast_profile,"wire");
    select_clean_tested(app,"70");
    check(app.field(F::fast_detail).text.find("Auto preset")!=std::string::npos&&
          app.field(F::fast_detail).text.find("Pre-data training")!=std::string::npos&&
          app.field(F::fast_detail).text.find("not measured throughput or receiver qualification")!=std::string::npos,
          "Non-SSB SNR details omitted modulation-specific training or confused estimates with receiver qualification");
    app.select(F::fast_profile,"ssb");
    app.select(F::fast_expected_snr,"62");
    check(app.field(F::fast_sim_spread).selected=="none"&&app.field(F::fast_sim_selective).selected=="off"&&
          app.field(F::fast_detail).text==clean_ssb_detail,
          "Returning to the retained clean SSB declaration did not restore its Tested frame");
    app.select(F::fast_constellation,"256");
    check(app.field(F::fast_mono).checked,"Radio output routing default changed");
    app.toggle(F::fast_mono,false);check(!app.field(F::fast_mono).checked,"Explicit radio stereo override ignored");
    const auto& source_action=action(C::fast_source_action);
    check(app.control(source_action).visible&&app.control(source_action).enabled&&
          app.control(source_action).label=="Attach file…","Text source lost its attachment action");
    app.activate(source_action);
    auto picker=app.take_services();
    check(picker.size()==1&&picker.front().kind==ui::ServiceKind::open_file,
          "Fast source action did not open the file chooser");
    app.complete_service({picker.front().id,true,{},{}});
    check(app.control(control(F::fast_text)).visible&&app.field(F::fast_text).text==fast_text&&
          app.control(source_action).label=="Attach file…","Cancelling the file chooser changed the text draft or source action");
    app.activate(source_action);
    picker=app.take_services();
    check(picker.size()==1,"Fast source action did not reopen the file chooser after cancellation");
    app.complete_service({picker.front().id,false,"/tmp/attached-source.bin",{}});
    check(app.field(F::fast_file).text=="/tmp/attached-source.bin","File picker did not set the Fast source path");
    app.edit(control(F::fast_file),"/tmp/independent-source.bin");
    check(!app.control(control(F::fast_text)).visible&&app.control(source_action).visible&&
          app.control(source_action).label=="Use text"&&app.command_label(C::fast_transmit)=="Transmit file",
          "File source did not replace the composer and update the action labels");
    app.edit(F::fast_text,"stale hidden source edit");
    app.activate(source_action);
    check(app.control(control(F::fast_text)).visible&&app.control(source_action).label=="Attach file…"&&
          app.field(F::fast_text).text==fast_text&&app.field(F::fast_file).text=="/tmp/independent-source.bin"&&app.take_services().empty(),
          "Use text did not restore the composer and retain both drafts");
    app.edit(F::fast_text,std::string(fast::text_byte_limit,'x'));
    check(app.field(F::fast_text).text.size()==fast::text_byte_limit,"Fast text rejected its inclusive byte limit");
    app.edit(F::fast_text,std::string(fast::text_byte_limit+1,'x'));
    app.edit(F::fast_text,std::string("\xc3",1));app.edit(F::fast_text,std::string("a\0b",3));
    check(app.field(F::fast_text).text.size()==fast::text_byte_limit,"Invalid or oversized UTF-8 edit replaced the retained draft");
    app.edit(F::fast_text,fast_text);
    check(app.field(F::fast_profile).selected=="ssb"&&app.field(F::fast_constellation).selected=="256","Fast profile did not retain local selections");
    for(const auto size:{ui::Rect{0,0,ui::min_width,ui::fast_min_height},
                         ui::Rect{0,0,ui::default_width,ui::fast_default_height}}) {
        for(const auto& c:ui::console_screen())if(c.scope==ui::ScreenScope::fast) {
            const auto geometry=app.control_layout(c,size.w,size.h);const auto r=geometry.frame;
            check(r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=size.w&&r.y+r.h<=size.h,"Fast layout escaped desktop bounds");
            if(c.kind==ui::Kind::bitmap&&c.bitmap!=ui::Bitmap::fast_qr)check(r.h>=100&&geometry.widget.w>=300&&geometry.widget.h>=70&&geometry.has_caption,
                "Fast live plots lost useful dimensions or their metadata captions");
            if(c.field==F::fast_history)check(c.list_row_height==ui::fast_signal_row_height&&
                geometry.widget.h>=c.list_row_height+2&&(size.h==ui::fast_min_height||geometry.widget.h>=110),
                "Fast Signals lost its full wrapped row or room at the default height");
        }
        const auto occupied=[&](const ui::Control& c) {
            const auto geometry=app.control_layout(c,size.w,size.h);auto r=geometry.frame;
            if(geometry.has_label&&geometry.label.y<r.y) {r.h+=r.y-geometry.label.y;r.y=geometry.label.y;}
            return r;
        };
        const auto cancel=occupied(cancel_control),noise=occupied(noise_control),tape=occupied(tape_time_control);
        check(cancel.x+cancel.w<=noise.x&&noise.x+noise.w<=tape.x&&cancel.y==noise.y,
            "Transmit noise did not fit between Cancel and Tape time");
        for(const auto field:{F::fast_expected_snr,F::fast_symbol_rate}) {
            const auto r=occupied(control(field));
            check(r.w>=180,"SNR/rate dropdowns lost room for their descriptive choices");
            for(const auto& c:ui::console_screen())if(c.scope==ui::ScreenScope::fast&&c.field!=field&&app.control(c).visible&&
                (c.persistent||control(field).persistent||c.page==control(field).page)) {
                const auto other=occupied(c);
                check(r.x+r.w<=other.x||other.x+other.w<=r.x||r.y+r.h<=other.y||other.y+other.h<=r.y,
                    "SNR/rate dropdown overlaps another Fast control or its label");
            }
        }
        const auto title=ui::DesktopLayout(size.w,size.h)[ui::Slot::header];
        const auto toggle=app.control_layout(mode,size.w,size.h).frame;
        check(toggle.x>=title.x+title.w&&toggle.x<title.x+title.w+24,"Modem selector is not adjacent to DATA PUMP");
    }
    app.select(mode,"robust");
    check(app.page()==ui::Page::compression&&app.field(F::binary).text==bits&&app.field(F::fec).selected==fec,
          "Returning to regular mode changed its selected page or exact draft");
    const auto retained_snr=app.field(F::fast_expected_snr).selected,retained_rate=app.field(F::fast_symbol_rate).selected;
    app.edit(control(F::fast_file),"/tmp/stale.bin");app.select(control(F::fast_profile),"wire");app.activate(source_action);
    app.select(F::fast_expected_snr,"62");app.select(F::fast_symbol_rate,"auto");
    check(app.field(F::fast_file).text=="/tmp/independent-source.bin"&&app.field(F::fast_profile).selected=="ssb"&&app.take_services().empty(),
          "Hidden fast callbacks changed state or opened native services");
    check(app.field(F::fast_expected_snr).selected==retained_snr&&app.field(F::fast_symbol_rate).selected==retained_rate,
        "Hidden Fast callbacks changed retained SNR or symbol timing");
    app.select(mode,"fast");check(app.field(F::fast_constellation).selected=="256"&&app.field(F::fast_text).text==fast_text&&app.field(F::fast_source).selected=="text",
        "Fast settings or source draft were discarded on mode switch");
    check(app.field(F::fast_airtime).text.find("Transmit")!=std::string::npos,"Fast draft has no airtime estimate");
    check(app.field(F::fast_detail).text.find("Shannon–Hartley")!=std::string::npos,"Fast capacity explanation missing");
    app.select(F::fast_profile,"acoustic");
    select_clean_tested(app,"25");
    check(app.field(F::fast_mono).selected=="left","Acoustic profile must default to Left mono output");
    check(app.field(F::fast_detail).text.starts_with("Next: acoustic"),"Acoustic GUI selection silently used cable identity");
    if(acoustic.acoustic_ofdm)check(app.field(F::fast_detail).text.find("OFDM")!=std::string::npos&&
        app.field(F::fast_detail).text.find("ms equalizer memory")!=std::string::npos&&
        app.field(F::fast_detail).text.find("ms blocks")!=std::string::npos&&
        app.field(F::fast_detail).text.find("symbols/s")==std::string::npos,
        "OFDM detail used inactive single-carrier symbol-rate fields");
    check(app.field(F::fast_constellation).selected==std::to_string(acoustic.constellation)&&app.field(F::fast_depth).selected==std::to_string(acoustic.interleave_depth)&&
        app.field(F::fast_coding).selected=="half"&&app.field(F::fast_fec).selected=="sparse",
        "Acoustic room preset defaults were not applied to GUI");
    app.select(F::fast_constellation,"64");app.toggle(F::fast_mono,false);
    check(app.field(F::fast_constellation).selected=="64"&&!app.field(F::fast_mono).checked,
        "Admitted acoustic 64-QAM and both-speaker output were not independently selectable");
    app.select(F::fast_profile,"acoustic");
    check(app.field(F::fast_constellation).selected=="64"&&!app.field(F::fast_mono).checked,
        "Reselecting acoustic discarded its retained modulation and output settings");
    app.select(F::fast_expected_snr,"25");app.toggle(F::fast_mono,true);
    check(app.field(F::fast_constellation).selected==std::to_string(acoustic.constellation)&&
          app.field(F::fast_coding).selected=="half",
        "Automatic acoustic SNR selection did not restore its modulation and coding defaults");
    app.select(F::fast_coding,"two-thirds");
    check(app.field(F::fast_coding).selected=="two-thirds","Acoustic LDPC2/3 option missing");
    app.select(F::fast_coding,"half");
    check(app.field(F::fast_coding).selected=="half","Acoustic LDPC1/2 option missing");
    app.select(F::fast_profile,"wire");
    select_clean_tested(app,"70");
    check(app.field(F::fast_mono).selected=="left","Cable profile did not retain left mono routing");
    app.toggle(F::fast_mono,true);check(app.field(F::fast_mono).checked,"Explicit cable left-mono override ignored");
    const auto wire=fast::resolve_snr_preset(fast::Channel::wire,70).profile;
    check(fast::uses_cable_apsk(wire)&&app.field(F::fast_constellation).selected=="configured-cable-apsk"&&
        app.field(F::fast_depth).selected==std::to_string(wire.interleave_depth)&&
        app.field(F::fast_fec).selected=="sparse", "Cable 70 dB defaults differ from the resolved modem preset");
    const auto wire_auto_detail=app.field(F::fast_detail).text;
    const bool single_carrier_available=cable_tested_single_carrier_available();
    check(std::any_of(app.field(F::fast_ofdm).options.begin(),app.field(F::fast_ofdm).options.end(),
          [&](const auto& option){return option.id=="disabled"&&option.enabled==single_carrier_available;}),
        "Cable Force Disable availability differed from receiver admission");
    app.select(F::fast_ofdm,"disabled");
    check(app.field(F::fast_ofdm).selected==(single_carrier_available?"disabled":"auto"),
        "Cable policy selection differed from its availability");
    app.select(F::fast_ofdm,"auto");
    app.select(F::fast_constellation,"64");app.select(F::fast_ofdm,"disabled");
    check(app.field(F::fast_expected_snr).selected=="70"&&
          app.field(F::fast_detail).text.find("Manual waveform")!=std::string::npos&&
          app.field(F::fast_detail).text.find("Single carrier")!=std::string::npos,
        "Cable manual waveform could not restore single-carrier geometry at the channel's SNR");
    app.select(F::fast_ofdm,"auto");app.select(F::fast_expected_snr,"70");
    check(app.field(F::fast_detail).text==wire_auto_detail,"Cable OFDM Auto did not restore the preset");
    app.select(F::fast_constellation,"1024");app.select(F::fast_coding,"nine-tenths");app.select(F::fast_depth,"8");
    check(app.field(F::fast_constellation).selected=="1024"&&app.field(F::fast_coding).selected=="nine-tenths"&&
        app.field(F::fast_depth).selected=="8","Capacity QAM/LDPC choices ignored");
    app.select(F::fast_coding,"half");check(app.field(F::fast_coding).selected=="half","Capacity LDPC1/2 choice ignored");
    app.select(F::fast_profile,"fm");
    check(std::none_of(app.field(F::fast_constellation).options.begin(),app.field(F::fast_constellation).options.end(),
        [](const auto& option){return option.label.find("APSK")!=std::string::npos;}),
        "The FM modulation choices exposed an Audio cable APSK format");
    select_clean_tested(app,"62");
    const auto fm_auto_detail=app.field(F::fast_detail).text;
    check(app.field(F::fast_profile).selected=="fm"&&app.field(F::fast_expected_snr).selected=="62"&&
        app.field(F::fast_fec).selected=="sparse"&&app.field(F::fast_mono).checked&&
        fm_auto_detail.find("Auto preset · 62 dB SNR (assumed) over 2400 Hz")!=std::string::npos,
        "FM radio capacity defaults differ from modem profile");
    if(std::ranges::any_of(app.field(F::fast_ofdm).options,[](const auto& option) {
        return option.id=="disabled"&&option.enabled;
    })) {
        app.select(F::fast_ofdm,"disabled");
        check(app.field(F::fast_expected_snr).selected=="62"&&
              app.field(F::fast_detail).text.find("Single carrier")!=std::string::npos,
            "FM Force Disable did not resolve its admitted single-carrier geometry");
        app.select(F::fast_ofdm,"auto");
        check(app.field(F::fast_detail).text==fm_auto_detail,"FM OFDM Auto did not restore the preset");
    }
    app.select(F::fast_constellation,"4");app.select(F::fast_ofdm,"disabled");
    check(app.field(F::fast_expected_snr).selected=="62"&&
          app.field(F::fast_detail).text.find("Manual waveform")!=std::string::npos&&
          app.field(F::fast_detail).text.find("Single carrier")!=std::string::npos,
        "FM manual waveform could not restore single-carrier geometry at the channel's SNR");
    app.select(F::fast_ofdm,"auto");app.select(F::fast_expected_snr,"62");
    app.select(F::fast_depth,"16");check(app.field(F::fast_depth).selected=="16","Fast radio LDPC depth choice ignored");
    check(std::none_of(app.field(F::fast_depth).options.begin(),app.field(F::fast_depth).options.end(),
        [](const auto& option){return option.id=="62"||option.id=="64";}),
        "Fast interleaver choices still expose the retired Classic format");
    app.close();app.select(mode,"robust");check(app.field(F::fast_mode).selected=="fast","Closed application accepted mode callback");
}
void live_plot_presentation() {
    using P=fast_ui::FastPlots;using B=ui::Bitmap;
    P plots;const auto start=P::Clock::time_point{};
    auto data=std::make_shared<fast::Diagnostics>();data->stream_id=17;data->revision=1;data->samples=1024;
    data->sample_rate=48000;data->constellation=256;data->acquired=true;data->spectrum_valid=true;
    data->waveform_count=data->waveform.size();data->constellation_count=3;
    for(std::size_t i=0;i<data->waveform.size();++i)data->waveform[i]=static_cast<float>(.6*std::sin(i*.13));
    data->spectrum_db.fill(-100);data->spectrum_db[40]=-6;
    data->constellation_points[0]={0,0};data->constellation_points[1]={.28F,.73F};data->constellation_points[2]={-.62F,-.31F};
    check(plots.update(data,true,start)&&plots.history_size()==1,"Fast telemetry did not advance the live plots");
    check(plots.title(B::fast_constellation).find("RX equalized")!=std::string::npos&&plots.caption(B::fast_constellation).find("3 points")!=std::string::npos,
        "RX plot mislabeled actual equalized observations");
    check(plots.caption(B::fast_waveform).find("21.3 ms")!=std::string::npos&&plots.caption(B::fast_waterfall,310).find("120")!=std::string::npos,
        "Fast plot scale metadata did not use the captured sample rate and fixed dBFS scale");
    const auto paint=[](const BitmapSource& source,BitmapRequest request,bool preference=true) {
        BitmapImage image(request.width,request.height);source.paint(request,[&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);},preference);return image;
    };
    P fsk_plots;
    auto fsk_data=std::make_shared<fast::Diagnostics>(*data);++fsk_data->revision;fsk_data->fsk=true;
    fsk_data->constellation=2;fsk_data->fsk_groups=1;
    fsk_data->constellation_points[0]={-1.F,0.F};fsk_data->constellation_points[1]={1.F,0.F};
    fsk_data->constellation_points[2]={-.25F,.5F};
    fsk_plots.update(fsk_data,true,start);
    check(fsk_plots.title(B::fast_constellation)=="Live RX FSK constellation"&&
          fsk_plots.caption(B::fast_constellation)=="Opening verified · Tone balance · Leakage ↑"&&
          fsk_plots.caption(B::fast_waveform).find("RMS")!=std::string::npos,
          "FSK display did not identify tone measurements separately from audio amplitude");
    const auto fsk_request=full_bitmap_request(65,65);
    const auto colored=[](const auto& pixels,unsigned x,unsigned y) {
        return pixels[(y*65+x)*3]>180;
    };
    const auto scatter=paint(fsk_plots.source(B::fast_constellation),fsk_request).pixels();
    check(colored(scatter,5,58)&&colored(scatter,59,58)&&colored(scatter,25,32)&&!colored(scatter,32,32),
          "FSK DATA did not render clean and blurred tone measurements at their actual positions");
    fsk_data=std::make_shared<fast::Diagnostics>(*fsk_data);++fsk_data->revision;
    fsk_data->constellation_count=0;fsk_data->input_count=0;
    fsk_plots.update(fsk_data,true,start);
    check(fsk_plots.caption(B::fast_constellation)=="Opening verified · awaiting DATA",
          "Verified FSK training was presented as DATA before observations arrived");
    fsk_data=std::make_shared<fast::Diagnostics>(*fsk_data);++fsk_data->revision;fsk_data->acquired=false;
    fsk_plots.update(fsk_data,true,start);
    check(fsk_plots.caption(B::fast_constellation)=="Searching for preamble",
          "Empty FSK plot was mislabeled as acquired");
    const auto empty_fsk=paint(fsk_plots.source(B::fast_constellation),fsk_request);
    fsk_data=std::make_shared<fast::Diagnostics>(*fsk_data);++fsk_data->revision;
    fsk_data->input_count=1;fsk_data->input_points[0]={.7F,0.F};
    fsk_plots.update(fsk_data,true,start);
    check(paint(fsk_plots.source(B::fast_constellation),fsk_request).pixels()==empty_fsk.pixels(),
          "Free-running FSK PCM was presented as a measured tone symbol");
    fsk_data=std::make_shared<fast::Diagnostics>(*fsk_data);++fsk_data->revision;
    fsk_data->fsk_groups=32;fsk_data->preamble_count=2;
    fsk_data->opening.stage=fast::OpeningStage::timing_candidate;
    fsk_data->preamble_points[0]={-.25F,.5F};fsk_data->preamble_points[1]={0.F,.75F};
    fsk_plots.update(fsk_data,true,start);
    const auto preamble=paint(fsk_plots.source(B::fast_constellation),fsk_request).pixels();
    check(fsk_plots.caption(B::fast_constellation)=="Preamble timing candidate · Tone balance · Leakage ↑"&&
          fsk_plots.caption(B::fast_constellation,340)=="Preamble timing candidate · Leakage ↑"&&
          colored(preamble,25,32)&&colored(preamble,32,19)&&!colored(preamble,5,58),
          "Parallel FSK preamble measurements did not use the same fixed axes as DATA");
    fsk_data=std::make_shared<fast::Diagnostics>(*fsk_data);++fsk_data->revision;
    fsk_data->fsk_groups=1;fsk_data->constellation=4;fsk_data->acquired=true;fsk_data->preamble_count=4;
    fsk_data->preamble_points[0]={-1.F,-1.F};fsk_data->preamble_points[1]={1.F,-1.F};
    fsk_data->preamble_points[2]={1.F,1.F};fsk_data->preamble_points[3]={-1.F,1.F};
    fsk_plots.update(fsk_data,true,start);
    const auto training=paint(fsk_plots.source(B::fast_constellation),fsk_request).pixels();
    check(fsk_plots.caption(B::fast_constellation)=="Opening verified · Tone balance"&&
          colored(training,7,57)&&colored(training,57,57)&&colored(training,57,7)&&colored(training,7,7),
          "Four-tone preamble observations did not render at their ideal corners");
    auto reacquiring=std::make_shared<fast::Diagnostics>(*fsk_data);++reacquiring->revision;
    reacquiring->samples+=1024;reacquiring->constellation_count=1;
    reacquiring->constellation_sample=reacquiring->samples-1024;reacquiring->preamble_sample=reacquiring->samples;
    reacquiring->acquired=false;reacquiring->opening.stage=fast::OpeningStage::tracking;
    fsk_plots.update(reacquiring,true,start);
    check(fsk_plots.title(B::fast_constellation)=="Live RX FSK constellation"&&
          fsk_plots.caption(B::fast_constellation).starts_with("Tracking preamble"),
          "Retained DATA obscured a newer fitted FSK opening");
    reacquiring=std::make_shared<fast::Diagnostics>(*reacquiring);++reacquiring->revision;
    reacquiring->samples+=3*reacquiring->sample_rate;
    fsk_plots.update(reacquiring,true,start);
    check(fsk_plots.title(B::fast_constellation)=="Last RX FSK constellation"&&
          fsk_plots.caption(B::fast_constellation).starts_with("Opening unverified"),
          "Expired FSK opening evidence remained labeled live");
    fsk_data=std::make_shared<fast::Diagnostics>(*fsk_data);++fsk_data->revision;
    fsk_data->stream_id=20;fsk_data->input_count=0;fsk_data->constellation_count=1;fsk_data->transmitting=true;
    fsk_plots.update(fsk_data,true,start);
    check(fsk_plots.title(B::fast_constellation)=="Live TX FSK constellation"&&
          fsk_plots.caption(B::fast_constellation)=="Mapped tones",
          "Transmitted FSK symbols were presented as measured tone energy");
    for(const auto id:{B::fast_waveform,B::fast_waterfall,B::fast_constellation}) {
        const auto source=plots.source(id);
        for(const auto format:{PixelFormat::gray8,PixelFormat::rgb24,PixelFormat::mono1}) {
            auto request=full_bitmap_request(177,91,format==PixelFormat::mono1,format==PixelFormat::rgb24);
            const auto full=paint(source,request);BitmapImage split(177,91);
            for(const auto damage:{PixelRect{0,0,63,37},PixelRect{63,0,114,37},PixelRect{0,37,63,54},PixelRect{63,37,114,54}}) {
                request.damage=damage;
                source.paint(request,[&](unsigned x,unsigned y,PixelBlock block) {
                    check(block.format==format&&block.height==1&&block.width<=request.width,"Fast source violated the requested row pixel format/bound");
                    split.blit(x,y,block);
                });
            }
            check(split.pixels()==full.pixels(),"Fast damage repaint changed the immutable full pixel grid");
        }
        bool gray=false;source.paint(full_bitmap_request(17,11,false,true),[&](unsigned,unsigned,PixelBlock block){gray=block.format==PixelFormat::gray8;},false);
        check(gray,"Fast plots ignored the shared color preference");
    }
    const auto original=plots.source(B::fast_constellation);
    const auto original_image=paint(original,full_bitmap_request(65,65));
    const auto middle=(32*65+32)*3;
    check(original_image.pixels()[middle]>180,"Fast constellation did not render the actual zero-I/Q observation");
    const auto old_revision=plots.revision();
    check(!plots.update(data,true,start+std::chrono::milliseconds(100))&&plots.revision()==old_revision&&plots.history_size()==1,
        "Polling an unchanged frame duplicated waterfall rows or invalidated native images");
    auto decoder_only=std::make_shared<fast::Diagnostics>(*data);++decoder_only->revision;
    check(plots.update(decoder_only,true,start+std::chrono::seconds(3))&&plots.title(B::fast_waveform).find("Stalled")!=std::string::npos&&
          plots.history_size()==1,
        "Receiver progress without fresh PCM falsely marked capture live or advanced the waterfall");
    check(plots.update(decoder_only,false,start+std::chrono::seconds(4))&&plots.title(B::fast_waterfall).find("Retained")!=std::string::npos,
        "Stopped telemetry was still labeled live");
    for(std::size_t i=0;i<P::history_capacity+10;++i) {
        auto next=std::make_shared<fast::Diagnostics>(*data);next->revision=i+2;next->samples=(i+2)*1024;
        next->transmitting=true;next->constellation_points[0]={.6F,.6F};
        plots.update(next,true,start+std::chrono::seconds(5)+std::chrono::milliseconds(i*100));
    }
    check(plots.history_size()==P::history_capacity&&plots.title(B::fast_constellation).find("TX constellation")!=std::string::npos,
        "Fast waterfall retention grew without bound or TX points were labeled received");
    check(paint(original,full_bitmap_request(65,65)).pixels()==original_image.pixels(),"Later telemetry mutated a retained native bitmap source");
    check(paint(plots.source(B::fast_constellation),full_bitmap_request(65,65)).pixels()[middle]<180,
        "Fast constellation substituted fixed reference points for changed observations");
    plots.reset();check(plots.history_size()==0&&plots.caption(B::fast_waveform).find("Waiting")!=std::string::npos,"New session retained old plot history");
    plots.update(data,false,start+std::chrono::seconds(20));check(plots.history_size()==0,"Delayed previous-session telemetry repopulated cleared plots");
    auto next=std::make_shared<fast::Diagnostics>(*data);next->stream_id=18;next->revision=0;next->waveform_count=0;next->constellation_count=0;next->spectrum_valid=false;
    next->acquired=false;
    plots.update(next,true,start+std::chrono::seconds(21));
    check(plots.history_size()==0&&plots.caption(B::fast_constellation)=="Searching for preamble",
        "Unacquired new session fabricated spectrum or constellation observations");
    next=std::make_shared<fast::Diagnostics>(*data);next->stream_id=18;next->revision=1;
    plots.update(next,true,start+std::chrono::seconds(22));check(plots.history_size()==1,"New stream failed to start fresh waterfall history");
    auto resumed=std::make_shared<fast::Diagnostics>(*next);resumed->revision=2;resumed->samples+=512;
    const auto hidden_revision=plots.revision();
    check(plots.update(resumed,true,start+std::chrono::seconds(22)+std::chrono::milliseconds(100))&&
          plots.revision()>hidden_revision&&plots.history_size()==2&&
          plots.title(B::fast_waterfall)=="Live RX waterfall",
          "New telemetry after a hidden display interval did not refresh the retained waterfall");
    next=std::make_shared<fast::Diagnostics>(*next);next->stream_id=19;
    plots.update(next,true,start+std::chrono::seconds(23));check(plots.history_size()==1,"Stream identity change mixed distinct waterfall histories");

    P acoustic_plots;
    auto acoustic=std::make_shared<fast::Diagnostics>(*data);
    acoustic->acoustic_ofdm=true;acoustic->constellation_sample=acoustic->samples;
    acoustic_plots.update(acoustic,true,start);
    check(acoustic_plots.caption(B::fast_constellation).find("sampled points")!=std::string::npos&&
          acoustic_plots.title(B::fast_constellation)=="Live RX equalized constellation",
          "OFDM plot did not identify its fresh representative sample");
    acoustic=std::make_shared<fast::Diagnostics>(*acoustic);
    ++acoustic->revision;acoustic->samples+=3*acoustic->sample_rate;
    acoustic_plots.update(acoustic,true,start+std::chrono::seconds(3));
    check(acoustic_plots.title(B::fast_constellation)=="Last RX equalized constellation"&&
          acoustic_plots.title(B::fast_waveform)=="Live RX waveform",
          "Fresh PCM falsely marked an unchanged OFDM constellation live or stopped audio");
    acoustic=std::make_shared<fast::Diagnostics>(*acoustic);
    ++acoustic->revision;acoustic->constellation_sample=acoustic->samples;
    acoustic_plots.update(acoustic,true,start+std::chrono::milliseconds(3100));
    check(acoustic_plots.title(B::fast_constellation)=="Live RX equalized constellation",
          "New OFDM points failed to restore constellation freshness");
    acoustic=std::make_shared<fast::Diagnostics>(*acoustic);
    ++acoustic->revision;acoustic->constellation_count=0;acoustic->input_count=1;
    acoustic->input_points[0]={.001F,.002F};acoustic->input_sample=0;
    acoustic_plots.update(acoustic,true,start+std::chrono::milliseconds(3200));
    check(acoustic_plots.title(B::fast_constellation)=="Last RX input I/Q"&&
          acoustic_plots.caption(B::fast_constellation).find("sampled")!=std::string::npos,
          "OFDM unsynchronized input history lacks sampling or freshness labels");

    P single_carrier_plots;
    single_carrier_plots.update(data,true,start);
    auto quiet_tail=std::make_shared<fast::Diagnostics>(*data);
    ++quiet_tail->revision;quiet_tail->samples+=3*quiet_tail->sample_rate;
    single_carrier_plots.update(quiet_tail,true,start+std::chrono::seconds(3));
    check(single_carrier_plots.title(B::fast_constellation)=="Last RX equalized constellation"&&
          single_carrier_plots.title(B::fast_waterfall)=="Live RX waterfall"&&single_carrier_plots.history_size()==2,
          "New single-carrier quiet-tail audio falsely refreshed the constellation or stalled the waterfall");
}
void service_generations() {
    using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});
    const auto regular_key=app.field(F::key).selected;
    app.activate(C::open_keyfile);auto regular=app.take_services();
    check(regular.size()==1,"Robust keyfile service unavailable");
    app.select(F::fast_mode,"fast");app.select(F::fast_source,"file");app.activate(C::fast_choose_file);auto fast=app.take_services();
    check(fast.size()==1&&fast.front().id!=regular.front().id,"Mode services reused a callback identity");
    app.complete_service({regular.front().id,false,"/tmp/stale-regular.key",{}});
    app.complete_service({fast.front().id,false,"/tmp/fast-current.bin",{}});
    check(app.field(F::fast_file).text=="/tmp/fast-current.bin","Fast file service routed to the wrong controller");
    app.activate(C::fast_choose_file);auto old=app.take_services();check(old.size()==1,"Second fast service unavailable");
    app.select(F::fast_mode,"robust");
    check(app.field(F::key).selected==regular_key&&app.control(action(C::open_keyfile)).enabled,
          "Stale Robust service changed keys or started keyfile loading after a mode change");
    app.select(F::fast_mode,"fast");
    app.complete_service({old.front().id,false,"/tmp/stale-fast.bin",{}});
    check(app.field(F::fast_file).text=="/tmp/fast-current.bin","Stale service survived a mode generation change");
    app.close();
}
void unsynchronized_plot_presentation() {
    using B=ui::Bitmap;
    fast_ui::FastPlots plots;
    auto data=std::make_shared<fast::Diagnostics>();data->stream_id=30;data->revision=1;
    data->sample_rate=48000;data->waveform_count=1024;data->waveform_rms=.001;data->waveform_peak=.002;
    data->input_count=3;
    data->input_points[0]={0,0};data->input_points[1]={.00002F,.00001F};data->input_points[2]={-.00001F,-.00002F};
    plots.update(data,true);
    check(plots.title(B::fast_constellation)=="Live RX input I/Q"&&
          plots.caption(B::fast_constellation).find("Unsynchronized · auto ±")!=std::string::npos,
          "Unacquired input was mislabeled as equalized payload symbols");
    check(plots.caption(B::fast_waveform).find("RMS -60 dBFS")!=std::string::npos,
          "Low-level captured audio has no calibrated amplitude readout");
    const auto paint=[](const BitmapSource& source) {
        BitmapImage image(65,65);
        source.paint(full_bitmap_request(65,65),[&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image.pixels();
    };
    const auto retained=plots.source(B::fast_constellation);const auto weak=paint(retained);
    bool visible=false;
    for(int y=0;y<65;++y)for(int x=0;x<65;++x)
        if(std::abs(x-32)>8&&std::abs(y-32)>8&&weak[(y*65+x)*3]>180)visible=true;
    check(visible,"Real weak microphone I/Q collapsed into an unhelpful center dot");
    auto next=std::make_shared<fast::Diagnostics>(*data);++next->revision;
    for(auto& point:next->input_points)point*=1000;
    next->waveform_peak=1.;plots.update(next,true);
    check(paint(plots.source(B::fast_constellation))==weak,"Input display changed geometry with microphone gain alone");
    check(plots.caption(B::fast_waveform,310).find("CLIPPING")!=std::string::npos,"Full-scale audio has no clipping indication");
    next=std::make_shared<fast::Diagnostics>(*next);++next->revision;next->acquired=true;
    next->constellation_count=1;next->constellation_points[0]={.7F,.7F};next->input_points[0]={100,100};
    auto candidate=std::make_shared<fast::Diagnostics>(*next);candidate->acoustic_ofdm=true;candidate->acquired=false;
    candidate->constellation_count=0;candidate->preamble_count=1;candidate->preamble_points[0]={.7F,.7F};
    candidate->opening.stage=fast::OpeningStage::tracking;
    plots.update(candidate,true);
    check(plots.title(B::fast_constellation)=="Live RX preamble I/Q"&&
          plots.caption(B::fast_constellation).find("Tracking preamble · 1 preamble point · I/Q")!=std::string::npos,
          "Acoustic OFDM preamble observations were hidden or mislabeled as an acquired constellation");
    auto rejected=std::make_shared<fast::Diagnostics>(*candidate);++rejected->revision;
    rejected->opening={};rejected->input_sample=rejected->preamble_sample+1;
    plots.update(rejected,true);
    check(plots.title(B::fast_constellation)=="Live RX input I/Q"&&
          plots.caption(B::fast_constellation).starts_with("Unsynchronized"),
          "A rejected QAM candidate obscured newer searching observations");
    next->revision=rejected->revision+1;
    plots.update(next,true);
    check(plots.title(B::fast_constellation)=="Live RX equalized constellation"&&
          plots.caption(B::fast_constellation).find("1 points · I/Q ±1.5")!=std::string::npos,
          "Acquired payload plot mixed unsynchronized input or its automatic scale");
    check(paint(retained)==weak,"Acquisition mutated a retained unsynchronized input snapshot");
    next=std::make_shared<fast::Diagnostics>(*data);++next->revision;next->transmitting=true;
    plots.update(next,true);
    check(plots.title(B::fast_constellation)=="Live TX constellation"&&
          plots.caption(B::fast_constellation)=="Waiting for mapped payload symbols",
          "Transmitter displayed receiver input as mapped symbols");
}
void retained_key_and_result_presentation() {
    using F=ui::Field;using C=ui::Command;
    unsigned acquisitions=0;
    fast_ui::Controller controller([&] {++acquisitions;return false;});
    controller.toggle(F::fast_encryption,true);controller.activate(C::fast_listen);
    check(acquisitions==0,"Encrypted missing-key action reached audio acquisition");
    const auto path=std::filesystem::temp_directory_path()/("datapump-fast-gui-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code e;std::filesystem::remove(path,e);}} cleanup{path};
    const auto generated=create_keyring(path,{"GUI retained key"},std::nullopt,fixture_keyfile::generation());
    check(generated.audio_used,"Fast GUI key fixture did not collect synthetic audio");
    controller.activate(C::fast_open_key);const auto request=controller.take_services();check(request.size()==1,"Encrypted key service unavailable");
    controller.complete_service({request.front().id,false,path.string(),{}});
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!controller.enabled(C::fast_listen)&&std::chrono::steady_clock::now()<end) {controller.poll();std::this_thread::sleep_for(std::chrono::milliseconds(5));}
    check(controller.enabled(C::fast_listen),"Fast key did not load");
    const auto key=controller.field(F::fast_key).selected,key_label=controller.field(F::fast_key).options.front().label;
    check(key_label=="GUI retained key - "+path.string(),"Fast key option must show its full keyfile path");
    controller.toggle(F::fast_encryption,false);
    check(controller.enabled(C::fast_listen)&&!controller.field(F::fast_key).enabled&&!controller.enabled(C::fast_generate_key),"AMATEUR zeros did not disable the private key controls");
    controller.select(F::fast_source,"file");
    controller.edit(F::fast_file,"blocked-unsigned.bin");
    check(!controller.enabled(C::fast_transmit),"A retained private key permitted a file in AMATEUR zeros mode");
    controller.toggle(F::fast_encryption,true);
    check(controller.enabled(C::fast_listen)&&controller.field(F::fast_key).selected==key&&controller.field(F::fast_key).options.front().label==key_label,"Encryption toggle discarded the loaded key");
    const auto profile=fast::profile(fast::Channel::wire);
    Bytes source(4200,'x');source[0]='h';source[1]='i';source[2]='\n';source[3]=0;source[4]=255;
    fast::StreamEncoder encoder(profile,std::nullopt,fast::byte_source(source));
    fast::StreamDecoder decoder(profile,std::nullopt);
    Bytes bits(fast::physical_interval_bits);std::vector<float> soft(bits.size());
    while(encoder.next_interval(bits)) {
        for(std::size_t i=0;i<bits.size();++i)soft[i]=bits[i]?10.0F:-10.0F;
        decoder.push_interval(soft);
    }
    decoder.finish(true);check(bool(decoder.result()),"Plain preview fixture failed to decode");
    fast::Snapshot snapshot;snapshot.file=decoder.result();snapshot.checksum_groups=decoder.snapshot().checksum_groups;
    snapshot.physical_complete=true;snapshot.complete=true;
    check(decoder.result()->size()==source.size(),"Raw binary receive size changed");
    for(const auto& control:fast_ui::screen())
        check(std::string_view(control.label).find("preview")==std::string::npos,"Fast source preview surface remains");
    const auto stage=fast_ui::transfer_stage(snapshot),integrity=fast_ui::integrity_label(snapshot);
    check(stage.find("checksum verified, unauthenticated")!=std::string::npos&&integrity.find("checksum-verified")!=std::string::npos,
          "Completed plain reception was mislabeled authenticated");
    controller.toggle(F::fast_encryption,false); // Result rendering has no settings dependency.
    check(fast_ui::transfer_stage(snapshot)==stage&&fast_ui::integrity_label(snapshot)==integrity,"Settings relabeled an existing reception");
    snapshot.encrypted=true;snapshot.authenticated=true;snapshot.authenticated_groups=2;snapshot.checksum_groups=0;
    check(fast_ui::transfer_stage(snapshot)=="RECEIVED · authenticated"&&fast_ui::integrity_label(snapshot).find("complete source authenticated")!=std::string::npos,
          "Encrypted completion lost its captured authentication result");
    controller.close();
}
void amateur_keyfile_gui_permissions() {
    using F=ui::Field;using C=ui::Command;
    const auto base=std::filesystem::temp_directory_path()/
        ("datapump-fast-amateur-gui-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(base);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {std::error_code error;std::filesystem::remove_all(path,error);}
    } cleanup{base};
    const auto signing_path=base/"sender.key";
    const auto verification_path=base/"sender.key.pub";
    fast_ui::Controller controller([] {return false;});
    controller.select(F::fast_encryption,"amateur_auth");
    controller.edit(F::fast_text,"signed text");
    check(!controller.enabled(C::fast_listen)&&!controller.enabled(C::fast_transmit)&&
          controller.enabled(C::fast_generate_key),"AMATEUR authentication admitted an absent credential");

    controller.activate(C::fast_generate_key);
    auto requests=controller.take_services();
    check(requests.size()==1,"AMATEUR signing-key save service unavailable");
    controller.complete_service({requests.front().id,false,signing_path.string(),{}});
    const auto wait_until=[&](auto predicate,const char* message) {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(!predicate()&&std::chrono::steady_clock::now()<deadline) {
            controller.poll();std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        check(predicate(),message);
    };
    wait_until([&]{return controller.enabled(C::fast_transmit);},
        "Generated AMATEUR signing key did not enable authenticated text transmission");
    check(std::filesystem::exists(signing_path)&&std::filesystem::exists(verification_path),
        "AMATEUR key generation did not write both credentials");
    const auto signing=fast::AmateurKey::load(signing_path);
    const auto verification=fast::AmateurKey::load(verification_path);
    check(signing.can_sign()&&!verification.can_sign(),
        "Generated AMATEUR signing and verification files have the wrong permissions");
    controller.select(F::fast_simulation,"live");
    check(controller.enabled(C::fast_transmit_noise),
        "AMATEUR signing credentials did not admit Fast noise as an authenticated attachment");

    controller.select(F::fast_source,"file");
    controller.edit(F::fast_file,"selected.bin");
    check(controller.enabled(C::fast_transmit),"AMATEUR signing key did not permit authenticated file transmission");
    controller.select(F::fast_encryption,"amateur_zeros");
    controller.select(F::fast_source,"text");
    controller.edit(F::fast_text,"public text");
    check(controller.enabled(C::fast_transmit_noise),
        "AMATEUR zeros required public-attachment opt-in for Fast noise");
    check(controller.enabled(C::fast_transmit),"AMATEUR zeros did not permit public text transmission");
    controller.select(F::fast_profile,"wire");
    controller.select(F::fast_source,"file");
    controller.edit(F::fast_file,"unsigned.bin");
    check(!controller.enabled(C::fast_transmit),"AMATEUR zeros permitted unauthenticated file transmission");
    check(controller.enabled(C::fast_transmit_noise),
        "Ordinary public file rejection incorrectly disabled noise transmission");

    controller.select(F::fast_encryption,"amateur_auth");
    controller.activate(C::fast_open_key);
    requests=controller.take_services();
    check(requests.size()==1,"AMATEUR verification-key open service unavailable");
    controller.complete_service({requests.front().id,false,verification_path.string(),{}});
    wait_until([&]{return controller.enabled(C::fast_listen);},
        "AMATEUR verification-only key did not enable receiving");
    controller.select(F::fast_source,"text");
    controller.edit(F::fast_text,"must not sign");
    check(!controller.enabled(C::fast_transmit),
        "AMATEUR verification-only key was allowed to transmit text");
    controller.select(F::fast_source,"file");
    controller.edit(F::fast_file,"must-not-send.bin");
    check(controller.enabled(C::fast_listen)&&!controller.enabled(C::fast_transmit),
        "AMATEUR verification-only key did not preserve receive-only operation");
    controller.close();
}
void received_history_preview_boundary() {
    const Bytes source(200,'x');
    const auto public_preview=fast_ui::received_signal_preview(source,false,false);
    const auto authenticated_preview=fast_ui::received_signal_preview(source,true,false);
    const Bytes exact_boundary(128,'y');
    check(public_preview==std::string(128,'x')+"…"&&
          authenticated_preview==std::string(160,'x')+"…"&&
          fast_ui::received_signal_preview(exact_boundary,false,false)==std::string(128,'y'),
          "Fast Signals preview exposed more than 128 unauthenticated source bytes");
    const Bytes multiline{'h','i','\n','R','X',':',' ','@','1','\r','\t',0x1b};
    check(fast_ui::received_signal_preview(multiline,true,false)=="hi RX_ @1___"&&
          fast_ui::received_signal_preview(multiline,true,true)=="hi RX: @1___",
          "Fast Signals preview allowed control characters or lost its current ASCII policy");
}
void robust_keyfile_menu_label() {
    using F=ui::Field;using C=ui::Command;
    const auto path=std::filesystem::temp_directory_path()/(
        "datapump-robust-gui-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
    const auto replacement=std::filesystem::temp_directory_path()/("datapump-robust-replacement-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
    struct Cleanup {std::vector<std::filesystem::path> paths;~Cleanup(){for(const auto& path:paths){std::error_code e;std::filesystem::remove(path,e);}}} cleanup{{path,replacement}};
    check(create_keyring(path,{"GUI key"},std::nullopt,fixture_keyfile::generation()).audio_used&&
          create_keyring(replacement,{"Replacement key"},std::nullopt,fixture_keyfile::generation()).audio_used,
          "Robust GUI fixture did not use synthetic audio");
    launch_command::Patch patch;patch.keyfile=path.string();
    Application app({.simulation=true,.settings=patch});app.select(F::fast_mode,"robust");app.start();
    const auto& item=action(C::acknowledge_key_failure);
    std::vector<const ui::Control*> key_actions;
    for(const auto& candidate:ui::console_screen())
        if(candidate.menu==ui::Menu::keyfile)key_actions.push_back(&candidate);
    const auto key_menu=[&] {return app.menu(key_actions);};
    const auto wait_for=[&](const auto& predicate) {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(!predicate()&&std::chrono::steady_clock::now()<deadline) {
            app.tick();std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return predicate();
    };
    check(wait_for([&]{return app.field(F::key).selected=="key:GUI key";}),
          "Robust startup keyfile did not load its named key");
    const auto& key=app.field(F::key);
    check(key.options.size()==1&&key.options.front().id=="key:GUI key",
          "Loaded Robust keyfile exposed a choice outside its named keys");
    const auto initial_menu=key_menu();
    check(!app.control(item).visible&&
          std::none_of(initial_menu.options.begin(),initial_menu.options.end(),[](const auto& option) {
              return option.label.starts_with("Resume with current key");
          }),"Robust recovery action appeared before a keyfile failure");
    app.activate(C::open_keyfile);auto request=app.take_services();
    check(request.size()==1,"Robust replacement keyfile service unavailable");
    const auto missing=path.string()+".missing";
    app.complete_service({request.front().id,false,missing,{}});
    check(wait_for([&]{return app.control(item).visible&&app.control(item).enabled;}),
          "Failed Robust keyfile did not expose recovery for the retained key");
    check(app.field(F::key).selected=="key:GUI key"&&app.field(F::mode).text=="Robust idle",
          "Failed keyfile did not retain its key while pausing Robust capture");
    check(app.control(item).label=="Resume with current key - "+path.filename().string(),
          "Robust key recovery label did not identify the retained file");
    const auto failed_menu=key_menu();
    const auto retained=std::find_if(failed_menu.options.begin(),failed_menu.options.end(),[&](const auto& option) {
        return option.label==app.control(item).label&&option.enabled;
    });
    check(retained!=failed_menu.options.end(),"Robust recovery action was absent from its visible Keyfile menu");
    app.select_menu(key_actions,retained->id);
    check(!app.control(item).visible,"Robust recovery action remained visible after resuming");
    check(wait_for([&]{return app.field(F::mode).text=="Robust receiving";}),
          "Resuming with the retained Robust key did not restart capture");
    app.activate(C::open_keyfile);request=app.take_services();
    check(request.size()==1,"Robust second replacement keyfile service unavailable");
    const auto second_missing=path.string()+".second-missing";
    app.complete_service({request.front().id,false,second_missing,{}});
    check(wait_for([&]{return app.control(item).visible&&app.control(item).enabled;}),
          "Second failed replacement did not re-expose the current-key recovery action");
    app.activate(C::open_keyfile);request=app.take_services();
    check(request.size()==1,"Robust successful replacement keyfile service unavailable");
    app.complete_service({request.front().id,false,replacement.string(),{}});
    check(wait_for([&]{return app.field(F::key).selected=="key:Replacement key";}),
          "Successful Robust key replacement did not select its new named key");
    check(!app.control(item).visible,"Successful Robust key replacement retained the recovery action");
    app.activate(C::load_amateur);
    check(app.field(F::key).selected=="key:WARNING-Amateur"&&app.field(F::key).enabled,
          "Robust failed to replace a file-backed key with Amateur");
    app.close();
}
void robust_amateur_keyfile_recovery() {
    using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});app.select(F::fast_mode,"robust");app.start();
    const auto& item=action(C::acknowledge_key_failure);
    app.activate(C::open_keyfile);const auto request=app.take_services();
    check(request.size()==1,"Robust Amateur key replacement service unavailable");
    const auto missing=std::filesystem::temp_directory_path()/("datapump-amateur-replacement-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".missing");
    app.complete_service({request.front().id,false,missing.string(),{}});
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(!app.control(item).visible&&std::chrono::steady_clock::now()<deadline) {
        app.tick();std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.control(item).visible&&app.control(item).enabled&&
          app.control(item).label=="Resume with current key - Amateur (public)",
          "Failed keyfile did not identify the retained public Amateur key");
    check(app.field(F::mode).text=="Robust idle","Failed Amateur replacement did not pause Robust capture");
    app.select(F::fast_mode,"fast");app.tick();
    check(!app.control(item).visible&&app.field(F::mode).text=="Robust idle",
          "Switching to Fast exposed Robust recovery or restarted its capture");
    app.select(F::fast_mode,"robust");
    app.activate(C::acknowledge_key_failure);
    check(!app.control(item).visible,"Amateur recovery action remained visible after resuming");
    const auto resumed=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(app.field(F::mode).text!="Robust receiving"&&std::chrono::steady_clock::now()<resumed) {
        app.tick();std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(app.field(F::mode).text=="Robust receiving","Amateur recovery did not resume Robust capture");
    app.close();
}
void robust_public_key_warning() {
    using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});app.select(F::fast_mode,"robust");
    const auto& status=control(F::status);
    check(app.control(status).label.starts_with("WARNING: Amateur key is public"),
          "Public Robust key warning was not visible in the shared status presentation");
    Controller controller({.simulation=true});
    check(app.field(F::key).selected=="key:WARNING-Amateur"&&controller.settings().transfer.key.has_value(),
          "Robust GUI did not keep a keyed Amateur default");
    app.activate(C::load_amateur);
    check(app.control(status).label.find("Public amateur key")!=std::string::npos&&
          !app.control(status).label.starts_with("WARNING: Amateur key is public"),
          "Public key load notice was duplicated or suppressed");
    app.close();
}
void robust_missing_startup_key() {
    using F=ui::Field;using C=ui::Command;
    const auto path=std::filesystem::temp_directory_path()/(
        "datapump-robust-missing-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
    launch_command::Patch patch;patch.keyfile=path.string();
    Controller controller({.simulation=true,.smoke=true,.launch_settings=patch});
    controller.edit(F::message,"e");
    controller.start();
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!controller.enabled(C::load_amateur)&&std::chrono::steady_clock::now()<deadline) {
        controller.poll();std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(controller.enabled(C::load_amateur)&&!controller.enabled(C::acknowledge_key_failure),
          "A failed startup keyfile must allow choosing a key but has no current key to keep");
    check(controller.try_suspend_capture(),"A failed startup keyfile owned Robust capture");
    controller.resume_capture();
    controller.poll();
    check(controller.field(F::key).options.empty()&&!controller.field(F::key).enabled&&
          !controller.settings().transfer.key&&!controller.snapshot().running&&
          !controller.enabled(C::transmit)&&!controller.enabled(C::transmit_noise),
          "A failed startup keyfile let Robust operate without a selected key");
    controller.activate(C::load_amateur);
    check(controller.field(F::key).selected=="key:WARNING-Amateur"&&controller.settings().transfer.key,
          "Loading Amateur did not recover from the startup keyfile failure");
    const auto start_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!controller.snapshot().running&&std::chrono::steady_clock::now()<start_deadline) {
        controller.poll();std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(controller.snapshot().running,"Selecting Amateur after startup failure did not start Robust");
    controller.close();

    Application app({.simulation=true,.settings=patch});app.select(F::fast_mode,"robust");app.start();
    const auto& resume=action(C::acknowledge_key_failure);
    const auto app_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(app.field(F::status).text.find("cannot open keyfile")==std::string::npos&&
          std::chrono::steady_clock::now()<app_deadline) {
        app.tick();std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(!app.control(resume).visible&&!app.control(resume).enabled&&
          app.control(action(C::load_amateur)).enabled&&!app.field(F::key).enabled,
          "Failed startup keyfile exposed recovery without an existing key");
    app.close();
}
void robust_boundary_keeps_polling() {
    using F=ui::Field;using C=ui::Command;
    // Configuring a real Robust session must not fabricate reception or lose
    // the independent draft when the shared host switches modems.
    Application app({.simulation=true});
    app.edit(F::short_bits,"001");app.edit(F::bandwidth,"1.2 kHz");app.start();app.tick();
    const auto bits=app.field(F::short_bits).text;
    const auto rate=app.field(F::bandwidth).text;
    const auto key=app.field(F::key).selected;
    check(bits=="001"&&app.field(F::signals).records.empty(),
          "Configuring Robust lost its raw draft or fabricated reception");
    app.select(F::fast_mode,"fast");app.edit(F::fast_text,"Keep this Fast draft");
    const auto before=app.poll_count();
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(1);
    while(app.poll_count()==before&&std::chrono::steady_clock::now()<end) {
        app.tick();std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(app.poll_count()>before,"Mode switch stopped shared event polling");
    app.select(F::fast_mode,"robust");
    check(app.field(F::short_bits).text==bits&&app.field(F::bandwidth).text==rate&&
          app.field(F::key).selected==key&&app.field(F::message).enabled,
          "Fast mode replaced the retained Robust draft or settings");
    check(app.field(F::signals).records.empty(),"Mode switch fabricated Robust reception");
    app.select(F::fast_mode,"fast");
    check(app.field(F::fast_text).text=="Keep this Fast draft"&&app.field(F::fast_text).enabled,
          "Returning to Fast lost its independent draft or editor");
    app.close();
}
void robust_native_settings() {
    using F=ui::Field;
    Controller controller({.simulation=true});
    const auto& spacing_options=controller.field(F::minimum_carrier_spacing).options;
    const std::vector<ui::Option> expected_spacing{{"0","0 Hz"},{"3.5","3.5 Hz"},
        {"6.25","6.25 Hz"},{"18.75","18.75 Hz"},{"31.25","31.25 Hz"},
        {"62.5","62.50 Hz"},{"125","125 Hz"},{"265","265 Hz"}};
    check(controller.field(F::bandwidth).text=="10 Hz"&&
          controller.field(F::dsss_version).selected=="interleave"&&
          controller.field(F::dsss_factor).selected=="10"&&
          controller.settings().added_interleave&&controller.settings().added_symbols==10&&
          controller.field(F::minimum_carrier_spacing).selected=="31.25"&&
          controller.settings().minimum_carrier_spacing_hz==31.25&&
          std::equal(spacing_options.begin(),spacing_options.end(),expected_spacing.begin(),expected_spacing.end(),
                     [](const auto& a,const auto& b){return a.id==b.id&&a.label==b.label&&a.enabled==b.enabled;})&&
          control(F::minimum_carrier_spacing).page==ui::Page::robust_setup&&
          std::string_view(control(F::minimum_carrier_spacing).label)=="Minimum carrier spacing",
          "Robust setup must expose the startup waveform and all carrier spacing choices");
    const auto partial_settings=launch_command::parse("--rate 20");
    Controller partial_controller({.simulation=true,.launch_settings=partial_settings});
    check(partial_controller.field(F::bandwidth).text=="20 Hz"&&
          partial_controller.field(F::dsss_version).selected=="interleave"&&
          partial_controller.field(F::dsss_factor).selected=="10"&&
          partial_controller.field(F::minimum_carrier_spacing).selected=="31.25",
          "Partial saved settings must retain newly selected Robust startup defaults");
    check(controller.settings().transfer.fec==FecMode::off&&!controller.settings().receiver_memory_limit&&
          controller.settings().transfer.content_limit==1024*1024,
          "Robust must preserve FEC Off, automatic receiver headroom, and the local decoded-byte quota");
    controller.edit(F::link_power,"1 W");controller.edit(F::link_loss,"90 dB");
    controller.edit(F::link_noise,"-164 dBm/Hz");controller.edit(F::snr,"20");
    controller.select(F::dsss_factor,"10");controller.edit(F::bandwidth,"36 Hz");
    controller.select(F::symbol_burst,"2");controller.select(F::symbol_burst_random,"3");
    controller.select(F::wrong_key_admission,"strict");
    controller.select(F::fhss,"fake-fcc");controller.select(F::fec,"rs20");
    controller.edit(F::helper_power,"100 mW");controller.select(F::helper_ratio_limit,"20");
    controller.edit(F::helper_callsign,"K1ABC");
    controller.edit(F::calendar_epoch,"1793850000");controller.edit(F::calendar_ordinal,"12");
    controller.edit(F::live_noise_dbfs_hz,"-92.25");
    controller.select(F::minimum_carrier_spacing,"125");
    const auto& s=controller.settings();
    check(s.tx_dbm==30&&s.path_loss_db==90&&s.noise_dbm_hz==-164&&s.target_cn0_db_hz==20,
          "Robust link/target edits did not reach the session");
    check(s.added_interleave&&s.added_symbols==10&&s.transfer.modem.bandwidth_hz==36&&
          s.symbol_burst_wait==2&&s.symbol_burst_random==3&&s.fhss_profile=="fake-fcc",
          "Robust waveform controls remained saved-only preferences");
    check(s.minimum_carrier_spacing_hz==125,
          "Selected minimum carrier spacing did not reach native settings");
    check(s.helper.power_w==.1&&s.helper.ratio_limit_db==20&&s.helper.callsign=="K1ABC"&&
          s.transfer.fec==FecMode::rs20&&s.calendar&&s.calendar->epoch==1793850000&&
          s.calendar->initial_ordinal==12&&s.live_noise_dbfs_hz==-92.25&&s.wrong_key_admission=="strict",
          "Robust Helper/codec/calendar settings did not reach the session");
    const auto exported=launch_command::parse(controller.field(F::planner_command).text);
    check(exported.calendar_epoch==1793850000ULL&&exported.calendar_ordinal==12&&
          exported.live_noise_dbfs_hz==-92.25&&exported.fec=="rs20"&&exported.workspace_percent==0&&
          exported.wrong_key_admission=="strict"&&exported.minimum_carrier_spacing_hz==125,
          "Native receiver settings were lost from saved launch parameters");
    controller.select(F::minimum_carrier_spacing,"3.5");
    const auto three_point_five_command=controller.field(F::planner_command).text;
    const auto three_point_five_patch=launch_command::parse(three_point_five_command);
    Controller reloaded_spacing({.simulation=true,.launch_settings=three_point_five_patch});
    check(controller.settings().minimum_carrier_spacing_hz==3.5&&
          three_point_five_patch.minimum_carrier_spacing_hz==3.5&&
          three_point_five_command.find("--minimum-carrier-spacing 3.5")!=std::string::npos&&
          reloaded_spacing.field(F::minimum_carrier_spacing).selected=="3.5"&&
          reloaded_spacing.settings().minimum_carrier_spacing_hz==3.5,
          "3.5 Hz carrier spacing must reach native settings and survive canonical launch reload");
    for(const auto* value:{"6.25","18.75","31.25","62.5"}) {
        controller.select(F::minimum_carrier_spacing,value);
        const auto command=controller.field(F::planner_command).text;
        const auto patch=launch_command::parse(command);
        Controller reloaded({.simulation=true,.launch_settings=patch});
        const auto spacing=std::stod(value);
        check(controller.settings().minimum_carrier_spacing_hz==spacing&&
              patch.minimum_carrier_spacing_hz==spacing&&
              reloaded.field(F::minimum_carrier_spacing).selected==value&&
              reloaded.settings().minimum_carrier_spacing_hz==spacing,
              "Fractional carrier spacing must reach native settings and survive canonical launch reload");
    }
    launch_command::Patch explicit_zero;explicit_zero.minimum_carrier_spacing_hz=0;
    Controller zero({.simulation=true,.launch_settings=explicit_zero});
    check(zero.field(F::minimum_carrier_spacing).selected=="0"&&
          zero.settings().minimum_carrier_spacing_hz==0&&
          launch_command::parse(zero.field(F::planner_command).text).minimum_carrier_spacing_hz==0,
          "Explicit zero carrier spacing floor was not loaded and retained");
    controller.edit(F::short_bits,"001");
    check(controller.field(F::fec).selected=="rs20"&&controller.field(F::fec).display_text=="Off (exact raw bits)",
          "Raw transmission must retain the FEC preference while reporting its effective bypass");
    controller.edit(F::calendar_epoch,"none");controller.edit(F::live_noise_dbfs_hz,"unspecified");
    check(!controller.settings().calendar&&!controller.settings().live_noise_dbfs_hz,
          "Explicitly clearing live configuration retained a stale calendar/noise model");
}
}
int main(int argc,char** argv) {
    try {
        if(argc==2&&std::string_view(argv[1])=="--suite-controls") {
            fast_suite_controls();
            std::cout<<"Fast suite estimate and controls checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--parallel-suite") {
            fast_parallel_simulation_suite();
            std::cout<<"Fast parallel simulation suite checks passed\n";
            return 0;
        }
        if(argc!=1)throw Error("Unknown Fast GUI test option");
        fast_parallel_simulation_suite();
        policy_spread_recovery();manual_qam_ofdm_policy();blocked_manual_qam_ofdm_policy();fsk_constellation_ofdm_policy();acoustic_hf_moderate();audio_settings();rate_and_spectrum_presentation();damaged_reception_presentation();fast_simulation_controls();fast_noise_control();fast_channel_defaults();fast_suite_controls();fast_fsk_catalog_ui();fast_fsk_loopback_preflight();simulation_profile_revalidation();expected_profile_controls();generous_fsk_controls();snr_and_symbol_rate_controls();message_submit_shortcut();presentation_and_retention();service_generations();retained_key_and_result_presentation();amateur_keyfile_gui_permissions();received_history_preview_boundary();live_plot_presentation();unsynchronized_plot_presentation();robust_keyfile_menu_label();robust_amateur_keyfile_recovery();robust_public_key_warning();robust_missing_startup_key();robust_boundary_keeps_polling();robust_native_settings();std::cout<<"Fast GUI isolation tests passed\n";
    }
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
