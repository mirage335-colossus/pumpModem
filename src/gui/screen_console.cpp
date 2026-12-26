#include "ui_contract.hpp"
#include "fast/screen.hpp"
#include "legacy/screen.hpp"
#include "matrix/screen.hpp"
#include "tunnel/screen.hpp"
namespace datapump::gui::ui {
namespace {
Control shared(Kind kind,Field field,Command command,const char* label,Slot slot,const char* help="") {
    Control control{kind,field,command,Bitmap::none,Page::console,0,label};
    control.slot=slot;control.scope=ScreenScope::shared;control.persistent=true;control.help=help;
    control.purpose=slot==Slot::header?ControlPurpose::auxiliary:
        slot==Slot::fast_mode?ControlPurpose::operating_parameter:ControlPurpose::setup;
    if(slot==Slot::header)control.font_size=22;
    if(slot==Slot::shellcode_mode)control.developer_only=true;
    return control;
}
Control transceiver(Kind kind,Field field,Slot slot,const char* label,const char* help) {
    auto control=shared(kind,field,Command::none,label,slot,help);
    if(field==Field::transceiver_mode||field==Field::transceiver_rf_shift||
       field==Field::transceiver_baseband||field==Field::transceiver_shift||field==Field::transceiver_gain)
        control.purpose=ControlPurpose::operating_parameter;
    control.font_size=10;
    if(field==Field::transceiver_channels||field==Field::transceiver_fhss_lower||
       field==Field::transceiver_fhss_upper)control.developer_only=true;
    if(kind==Kind::text)control.byte_limit=32;
    return control;
}
}
const char* window_title() {return "Data Pump";}
const std::vector<PageDefinition>& pages() {
    static const std::vector<PageDefinition> definitions{
        {Page::console,"console","Console",false,86},
        {Page::fast_modem,"fast-modem","Modem details",false,142,true},
        {Page::fast_simulation,"fast-simulation","Sim / live",false,108,true},
        {Page::matrix_satellite,"matrix-satellite","Satellite",false,96},
        {Page::matrix_setup,"matrix-setup","Matrix Modem",false,138,true},
        {Page::matrix_simulation,"matrix-simulation","Matrix Simulation",false,156,true},
        {Page::matrix_processing,"matrix-processing","Matrix Processing",false,164,true},
        {Page::matrix_transmission,"matrix-transmission","Matrix Transmission",false,178,true},
        {Page::matrix_fhss,"matrix-fhss","Matrix FHSS",false,118},
        {Page::matrix_test_suite,"matrix-test-suite","Test Suites",false,112,true,true},
        {.id=Page::tunnel_satellite,.name="tunnel-satellite",.title="Satellite",
         .tab_width=96,.scrollable=true},
        {.id=Page::tunnel_live,.name="tunnel-live",.title="Live / Test",
         .tab_width=112,.developer_only=true,.scrollable=true},
        {.id=Page::legacy_satellite,.name="legacy-satellite",.title="Satellite",
         .tab_width=96,.scrollable=true},
        {.id=Page::legacy_templates,.name="legacy-templates",.title="Templates",
         .tab_width=108,.scrollable=true},
        {Page::legacy_trust,"legacy-trust","Web of trust",false,125},
        {Page::legacy_map,"legacy-map","World map",false,108},
        {Page::legacy_radio,"legacy-radio","Frequencies",false,124},
        {.id=Page::legacy_practice,.name="legacy-practice",.title="Morse practice",
         .tab_width=142,.developer_only=true},
        {.id=Page::legacy_suites,.name="legacy-suites",.title="Sim / Live",
         .tab_width=112,.developer_only=true},
        {Page::screensaver,"screensaver","Screensaver",false,112},
        {.id=Page::recovery,.name="recovery",.title="Satellite Recovery",
         .tab_width=172,.developer_only=true}
    };
    return definitions;
}
const std::vector<Control>& console_screen() {
    static const std::vector<Control> controls=[] {
        std::vector<Control> result{
            shared(Kind::label,Field::count,Command::none,"DATA PUMP",Slot::header),
            shared(Kind::choice,Field::fast_mode,Command::none,"",Slot::fast_mode,
                "Choose Screensaver for map-only viewing, a modem for its console, Satellite Radiotellegraphy for Legacy satellite operation, or Legacy Monitor for a separate window."),
            [] {auto c=shared(Kind::label,Field::matrix_header_status,Command::none,"",Slot::matrix_header_status,
                "Legacy SOS distress notifications and Matrix operation status.");
                c.purpose=ControlPurpose::presentation;return c;}(),
            shared(Kind::toggle,Field::gpu,Command::none,"GPU",Slot::gpu,
                "Fast Modem uses the CPU. Legacy FT reception and Matrix FSK have separate GPU controls."),
            shared(Kind::toggle,Field::developer_mode,Command::none,"Developer mode",Slot::developer_mode,
                "Show advanced controls, inspection tabs and Satellite Recovery. Turning this off stops recovery and disarms its probes."),
            shared(Kind::toggle,Field::automatic_file_saving,Command::none,
                "Automatic File Saving - Satellite Predictions and Web of Trust",Slot::automatic_file_saving,
                "Uncheck before leaving Screensaver to keep updates in memory. Leaving with this checked saves accepted public keys and validated satellite corrections, including earlier ones. Returning here pauses saving. Messages and signatures are excluded."),
            shared(Kind::toggle,Field::satellite_auto_clock,Command::none,"Auto clock",Slot::satellite_auto_clock,
                satellite_clock_help),
            shared(Kind::toggle,Field::shellcode_mode,Command::none,"Shellcode mode",Slot::shellcode_mode,
                "Allow printable English ASCII in received text. Newlines are allowed in both modes; other controls and non-ASCII bytes remain underscores. Turning Developer mode off resets this exception."),
            transceiver(Kind::text,Field::transceiver_tuning,Slot::transceiver_tuning,"Satellite Tuning",
                "Choose Auto or force a modem to control tuning. On a linear satellite, enter an offset in Hz from the nominal downlink center and press Enter. Positive offsets move the needle right."),
            [] {auto c=shared(Kind::action,Field::count,Command::matrix_cancel,"Cancel Matrix TX",Slot::clear,
                "Cancel the scheduled or active Matrix transmission while monitoring it from another modem.");
                c.instance=1;c.purpose=ControlPurpose::operation;return c;}(),
            [] {auto c=shared(Kind::action,Field::tunnel_received,Command::tunnel_clear_received,"Clear received",Slot::clear,
                "Clear received Satellite Tunnel blocks and files.");
                c.instance=2;c.purpose=ControlPurpose::operation;return c;}(),
            transceiver(Kind::choice,Field::transceiver_radio,Slot::transceiver_radio,"Radio control",
                "Choose how Data Pump controls the transceiver. This setting is shared across modems."),
            transceiver(Kind::choice,Field::transceiver_mode,Slot::transceiver_mode,"Radio mode",
                "Choose the radio mode for manual tuning. Satellite tracking can supply its own mode."),
            transceiver(Kind::choice,Field::transceiver_device,Slot::transceiver_device,"Audio device",
                "Select the audio device for modem input, output and monitoring."),
            transceiver(Kind::choice,Field::transceiver_channels,Slot::transceiver_channels,"Channels",
                "Select the audio channels for the shared device. The paired IC-7100 uses left-channel RX and stereo TX."),
            transceiver(Kind::text,Field::transceiver_rf_shift,Slot::transceiver_rf_shift,"RF shift (Hz)",
                "Set the radio frequency shift in hertz for manual operation."),
            transceiver(Kind::choice,Field::transceiver_baseband,Slot::transceiver_baseband,"Baseband osc.",
                "Allow for both stations' audio clock errors. IC-7100 uses Free-run even with an IC-7100 class calibration."),
            transceiver(Kind::choice,Field::transceiver_shift,Slot::transceiver_shift,"Shift osc.",
                "Allow for both stations' RF errors. Use a wider model for a less stable peer. Direct control limits precision to supported radio classes."),
            transceiver(Kind::choice,Field::transceiver_gain,Slot::transceiver_gain,"Gain (dBi)",
                "Antenna gain toward the satellite minus feedline loss. Shared by Legacy and Matrix for satellite power, and by Matrix and Tunnel for receive estimates. Peer and QO-100 gains follow this value unless overridden."),
            transceiver(Kind::text,Field::transceiver_fhss_lower,Slot::transceiver_fhss_lower,"FHSS Lower",
                "Lower hopping offset in Hz from RF shift. Satellite hopping is disabled."),
            transceiver(Kind::text,Field::transceiver_fhss_upper,Slot::transceiver_fhss_upper,"FHSS Upper",
                "Upper offset in Hz from RF shift. Auto adds the configured hop span. Use 0 for a negative lower offset. Satellite hopping is disabled."),
            [] {auto scale=shared(Kind::bitmap,Field::count,Command::none,"Satellite tuning",Slot::transceiver_scale,
                "Tunnel shows fixed nominal and Doppler-shifted channels. On linear transponders, scroll in 100 Hz steps without snapping. Click FT to recall search. Amber shows the modeled USB passband (300–2700 Hz) inside the FT decoder range (0–3900 Hz). Radio filters vary. Green shows Matrix carrier search inside the full FSK tone range. Dim green is a forecast. Hover for frequencies or type a downlink offset in Satellite Tuning. Beacons are receive only.");
                scale.bitmap=Bitmap::satellite_tuning_bar;
                scale.bitmap_caption=BitmapCaption::compact;
                scale.pointer_coordinates=scale.bitmap_wheel=scale.hide_label=scale.wide_bitmap=true;
                scale.purpose=ControlPurpose::operating_parameter;return scale;}()
        };
        const auto& fast=fast_ui::screen();result.insert(result.end(),fast.begin(),fast.end());
        const auto& legacy=legacy_ui::screen();result.insert(result.end(),legacy.begin(),legacy.end());
        const auto& matrix=matrix_ui::screen();result.insert(result.end(),matrix.begin(),matrix.end());
        const auto& tunnel=tunnel_ui::screen();result.insert(result.end(),tunnel.begin(),tunnel.end());
        // Read-only orbit visualization shares the satellite map widgets with
        // Legacy, but has no radio, audio, or transmit controls.
        auto viewer=[](Kind kind,Field field,Bitmap bitmap,const char* label,const char* help) {
            Control c{kind,field,Command::none,bitmap,Page::screensaver,0,label};
            c.scope=ScreenScope::shared;c.help=help;c.purpose=ControlPurpose::presentation;
            c.persistent=kind==Kind::choice;
            return c;
        };
        auto map=viewer(Kind::bitmap,Field::count,Bitmap::legacy_sat_map,"Satellite map",
            "Select a satellite for visualization. Drag the globe to rotate it. The map shows predicted positions and coverage.");
        map.pointer_coordinates=map.wide_bitmap=map.hide_label=true;
        result.push_back(map);
        auto timeline=viewer(Kind::scrollbar,Field::legacy_sat_history,Bitmap::none,"Map time",
            "Preview the next 24 hours. Return to the left edge to follow the current time.");
        timeline.horizontal_scrollbar=true;timeline.wheel_step=60;result.push_back(timeline);
        auto passes=viewer(Kind::list,Field::legacy_sat_passes,Bitmap::none,"Predicted passes · next 24 hours",
            "Select a pass to preview its peak on the map.");
        passes.list_row_height=40;passes.scrollable=true;result.push_back(passes);
        result.push_back(viewer(Kind::choice,Field::satellite_orbit,Bitmap::none,"Orbit",
            "Show low Earth orbit or geostationary satellites on the map and in the pass list."));
        result.push_back(viewer(Kind::choice,Field::legacy_sat_projection,Bitmap::none,"Map view",
            "Switch between the world map and the rotatable globe."));
        result.push_back(viewer(Kind::choice,Field::legacy_sat_exaggeration,Bitmap::none,"Altitude",
            "Exaggerate satellite altitude on the globe."));
        result.push_back(viewer(Kind::choice,Field::legacy_sat_rotation,Bitmap::none,"Rotation",
            "Rotate the globe or drag it directly."));
        auto recovery=[&](Kind kind,Field field,const char* label,const char* help,
                          Command command=Command::none) -> Control& {
            auto& c=result.emplace_back(Control{kind,field,command,Bitmap::none,Page::recovery,0,label});
            c.scope=ScreenScope::shared;c.help=help;c.developer_only=true;
            c.purpose=kind==Kind::action?ControlPurpose::operation:
                kind==Kind::choice||kind==Kind::toggle||kind==Kind::list?
                    ControlPurpose::operating_parameter:ControlPurpose::presentation;
            if(kind==Kind::text) {
                c.read_only=true;
                c.scrollable=c.multiline=field!=Field::recovery_cq;
            }
            return c;
        };
        recovery(Kind::text,Field::recovery_warning,"Recovery warning",
            "Each damaged or displaced satellite is an untested case. Review the experiment before enabling transmission.").hide_label=true;
        recovery(Kind::choice,Field::recovery_source,"Source",
            "Normal simulations and satellite searches use the catalog. Unknown-transponder discovery scans a receive window and can send explicitly enabled FT4 probes in a separately chosen transmit window.");
        auto& recovery_center=recovery(Kind::text,Field::recovery_center,"Center frequency (Hz)",
            "Receive center in Hz for FT4/FT8 searches. The transmit probe range is independent.");
        recovery_center.read_only=false;recovery_center.multiline=false;recovery_center.scrollable=false;recovery_center.byte_limit=24;
        auto& recovery_width=recovery(Kind::text,Field::recovery_width,"Search width (Hz)",
            "Total receive bandwidth in Hz for catalog-independent FT4/FT8 searches.");
        recovery_width.read_only=false;recovery_width.multiline=false;recovery_width.scrollable=false;recovery_width.byte_limit=24;
        auto& recovery_tx_center=recovery(Kind::text,Field::recovery_tx_center,"Probe center (Hz)",
            "Operator-selected center frequency for occasional unknown-transponder FT4 probes.");
        recovery_tx_center.read_only=false;recovery_tx_center.multiline=false;recovery_tx_center.scrollable=false;recovery_tx_center.byte_limit=24;
        auto& recovery_tx_width=recovery(Kind::text,Field::recovery_tx_width,"Probe width (Hz)",
            "Total operator-selected RF span in which unknown-transponder probes may be sent.");
        recovery_tx_width.read_only=false;recovery_tx_width.multiline=false;recovery_tx_width.scrollable=false;recovery_tx_width.byte_limit=24;
        recovery(Kind::toggle,Field::recovery_no_hf,"No TX below 30 MHz",
            "Prohibit probe transmissions whose occupied RF spectrum is below 30 MHz. Receive searches may still include HF.");
        recovery(Kind::choice,Field::recovery_range,"Frequency range",
            "Filter targets by RF range. Verify authorization and equipment coverage before enabling probes.");
        recovery(Kind::choice,Field::recovery_span,"Velocity search",
            "Include both signs of radial velocity across the entire passband to cover uncertain Doppler.");
        recovery(Kind::choice,Field::recovery_power,"Fixed TX power",
            "Simulation sets the remote station’s EIRP. Radio mode requests fixed power without courtesy attenuation. Verify actual output.");
        recovery(Kind::choice,Field::recovery_duty,"TX duty (total)",
            "Average probe airtime shared by all selected satellites. Adding satellites does not increase the total.");
        recovery(Kind::choice,Field::recovery_projection,"Map view",
            "Show predicted positions on a flat map or a rotatable globe.");
        recovery(Kind::choice,Field::recovery_scenario,"Simulation",
            "Choose a simulated relay condition to exercise the search and fragment matching.");
        recovery(Kind::choice,Field::recovery_antenna,"Simulated RX",
            "Choose omnidirectional reception or the pointing of a simulated directional antenna.");
        recovery(Kind::text,Field::recovery_cq,"FT4 probe message",
            "Set your callsign and grid in Legacy Modem → Templates before entering Satellite Recovery.");
        recovery(Kind::toggle,Field::recovery_probe,"FT4 probes",
            "Allow occasional single FT4 probes on selected targets or within the explicit unknown-transponder TX window. Leave unchecked for passive reception.");
        recovery(Kind::toggle,Field::recovery_maintain,"Maintain after recovery",
            "Keep improving the prediction until Stop. Changing this option disarms probes. Re-arm separately if needed.");
        recovery(Kind::action,Field::count,"Start search",
            "Start the selected experiment or stop and disarm it.",Command::recovery_start);
        recovery(Kind::action,Field::count,"Clear evidence",
            "Clear the survey and reception history. New observations remain available on Predictions.",Command::recovery_clear);
        recovery(Kind::action,Field::count,"Overview",
            "Choose satellites and review current predictions and search status.",Command::recovery_overview);
        recovery(Kind::action,Field::count,"Survey",
            "Inspect receiver coverage, target search limits and predictions.",Command::recovery_show_survey);
        recovery(Kind::action,Field::count,"Evidence",
            "Expand the reception and fragment matching history.",Command::recovery_show_evidence);
        recovery(Kind::action,Field::count,"Predictions",
            "Review evidence for improving future passes and what measurements are still needed.",Command::recovery_show_predictions);
        recovery(Kind::action,Field::count,"TLE export",
            "Preview a recovered TLE and export it together with the full-precision GP KVN orbit.",Command::recovery_show_tle);
        recovery(Kind::action,Field::count,"Save predictions",
            "Save checked predictions locally. Simulations go to a separate folder for review and never update live tracking.",Command::recovery_save);
        recovery(Kind::action,Field::count,"Discard unsaved",
            "Revert unsaved observations for this station to the last loaded or saved history. No files are removed.",Command::recovery_discard);
        recovery(Kind::action,Field::count,"Save TLE",
            "Save a standard TLE and full-precision GP KVN in the separate local exports folder. The preview shows its assigned temporary number.",Command::recovery_export_tle);
        auto& recovery_map=recovery(Kind::bitmap,Field::count,"Predicted positions",
            "Click a satellite to change the search selection. Drag the globe to rotate. Actual positions may differ substantially.");
        recovery_map.bitmap=Bitmap::legacy_sat_map;
        recovery_map.pointer_coordinates=recovery_map.wide_bitmap=recovery_map.hide_label=true;
        auto& targets=recovery(Kind::list,Field::recovery_targets,"Targets · click to select",
            "Toggle catalog targets or select a recovered orbit to review its forecast. In live discovery this also centers the receive search.");
        targets.list_row_height=40;targets.scrollable=true;
        recovery(Kind::text,Field::recovery_status,"Search status",
            "Check the source, frequency coverage and probe state.");
        recovery(Kind::text,Field::recovery_results,"Reception evidence",
            "Review candidate fragments and decodes. A match alone does not identify a relay.");
        auto& survey_plot=recovery(Kind::bitmap,Field::count,"Search coverage",
            "Compare the explored and remaining search range. A visited frequency does not establish that a relay is active.");
        survey_plot.bitmap=Bitmap::recovery_scan;
        survey_plot.wide_bitmap=survey_plot.hide_label=true;
        recovery(Kind::text,Field::recovery_survey,"Target search ranges and forecasts",
            "Search progress per target. Predicted passes may be unreliable when the orbit has changed.");
        recovery(Kind::choice,Field::recovery_prediction_view,"Prediction view",
            "Review a saved simulation at its simulated time. TLE export follows this selection. Searches always use the current setup.");
        recovery(Kind::text,Field::recovery_predictions,"Prediction updates",
            "Review supported catalog corrections or verified anonymous orbit candidates and their observation evidence before saving.").copy_selection=true;
        recovery(Kind::choice,Field::recovery_tle_target,"Recovered orbit",
            "Select a later-checked fit from discovery or a blind search. Simulation exports are marked SIM.");
        auto& tle_number=recovery(Kind::text,Field::recovery_tle_number,"TLE number",
            "This five digit TLE catalog field is local to the export and can be changed to avoid conflicts in other software.");
        tle_number.read_only=false;tle_number.multiline=false;tle_number.scrollable=false;tle_number.byte_limit=5;
        auto& tle_text=recovery(Kind::text,Field::recovery_tle_text,"Standard TLE",
            "Exact standard two-line element text. Select and copy the lines to use them in another compatible application.");
        tle_text.read_only=true;tle_text.multiline=true;tle_text.scrollable=true;tle_text.copy_selection=true;
        recovery(Kind::text,Field::recovery_tle_status,"Export status",
            "Shows fit evidence, epoch, precision limits, export location and whether the numeric identifier is temporary.").copy_selection=true;
        return result;
    }();
    return controls;
}
}
