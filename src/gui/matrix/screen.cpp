#include "screen.hpp"

namespace datapump::gui::matrix_ui {
using namespace ui;

namespace {
Control control(Kind kind, Field field, Command command, Bitmap bitmap,
                Page page, unsigned row, const char* label, const char* help = "") {
    Control result{kind, field, command, bitmap, page, row, label};
    result.scope = ScreenScope::matrix;
    result.help = help;
    if(kind==Kind::bitmap)result.unslotted_height=420;
    result.purpose = kind == Kind::action ? ControlPurpose::operation :
        kind == Kind::bitmap || kind == Kind::list ? ControlPurpose::presentation :
        ControlPurpose::operating_parameter;
    return result;
}

Control matrix_page(Kind kind, Field field, Command command, Page page,
                    unsigned row, const char* label, const char* help = "") {
    return control(kind, field, command, Bitmap::none, page, row, label, help);
}
Control scope_control(Page page,unsigned row) {
    auto result=control(Kind::bitmap,Field::count,Command::none,Bitmap::matrix_scope,page,row,
                        "Observed IQ trace",
                        "Full-width I/Q samples captured by the receiver for the selected history receipt.");
    result.unslotted_height=128;
    return result;
}
Control search_observation_control(Page page,unsigned row) {
    auto result=control(Kind::bitmap,Field::count,Command::none,Bitmap::matrix_search_observation,page,row,
                        "Raw acquisition aperture",
                        "Separate below-cutoff receiver search observation; it is not a DATA result or completion receipt.");
    result.unslotted_height=128;
    return result;
}
Control readout(Field field, const char* label, Page page, unsigned row) {
    auto value=matrix_page(Kind::text, field, Command::none, page, row, label);
    value.multiline=true;
    value.read_only=true;
    value.unslotted_height=108;
    value.purpose=ControlPurpose::presentation;
    return value;
}
Control radio_readout(Page page,unsigned row) {
    auto value=readout(Field::matrix_radio_readout,"PEP and radio drive estimate",page,row);
    value.unslotted_height=184;
    return value;
}
}
bool owns(Field field) { return field >= Field::matrix_source && field <= Field::matrix_processing; }
bool owns(Command command) {
    return command >= Command::matrix_start && command <= Command::matrix_next;
}

const std::vector<Control>& screen() {
    static const std::vector<Control> controls{
        matrix_page(Kind::choice, Field::matrix_source, Command::none, Page::matrix_setup, 0,
                    "Operation", "Live uses the configured audio device. Simulation renders a continuous noisy receiver input."),
        matrix_page(Kind::choice, Field::matrix_profile, Command::none, Page::matrix_setup, 0,
                    "Waveform profile", "The initial 6.25 Hz, 160 ms cell HF profile is an experimental profile."),
        matrix_page(Kind::choice, Field::matrix_position_pool, Command::none, Page::matrix_setup, 0,
                    "Frequency position pool", "HF wide uses 352 positions. HF guarded uses 128 positions from 1475 through 2268.75 Hz before nominal shift. This is a frequency pool, not Helper acquisition."),
        matrix_page(Kind::choice, Field::matrix_compute, Command::none, Page::matrix_setup, 1,
                    "Compute", "Default (fastest) assigns the complete supported search across qualified CPU and GPU routes."),
        matrix_page(Kind::choice, Field::matrix_device, Command::none, Page::matrix_setup, 1,
                    "Audio device", "Live operation uses the selected native audio route."),
        matrix_page(Kind::choice, Field::matrix_channel, Command::none, Page::matrix_simulation, 0,
                    "Channel profile", "Flat forces zero excess delay and Doppler width. Other profiles are diagnostics, not field qualification."),
        matrix_page(Kind::choice, Field::matrix_start_mode, Command::none, Page::matrix_simulation, 0,
                    "Search mode", "Blind searches 8 consecutive ordinals over an 18.75 Hz carrier guard. Aligned uses one configured ordinal and requires zero arrival, carrier, drift, and clock errors."),
        matrix_page(Kind::choice, Field::matrix_search_kind, Command::none, Page::matrix_simulation, 0,
                    "Phase acquisition", "Coarse is the default blind search. Fine phase acquire is experimental, needs one-cell tones and a declared blind arrival window; work grows sharply with carrier radius, window, and duration."),
        matrix_page(Kind::text, Field::matrix_shift, Command::none, Page::matrix_setup, 1, "Nominal shift (Hz)"),
        matrix_page(Kind::choice, Field::matrix_copies, Command::none, Page::matrix_setup, 2,
                    "Copies per word", "More copies increase airtime and energy while spreading coded evidence."),
        matrix_page(Kind::choice, Field::matrix_hold, Command::none, Page::matrix_setup, 2,
                    "Cells per tone", "Held tones retain one keyed phase across every interior cell."),
        matrix_page(Kind::choice, Field::matrix_hopping, Command::none, Page::matrix_setup, 2,
                    "Tone hopping", "Experimental 0.4 s two-tone hopping. The current receiver supports it only with one-cell tones."),
        matrix_page(Kind::choice, Field::matrix_key, Command::none, Page::matrix_setup, 3,
                    "Waveform key", "Select a loaded key. The shared keyring interface validates the keyfile and entry."),
        matrix_page(Kind::action, Field::count, Command::open_keyfile, Page::matrix_setup, 3, "Open keyfile…"),
        matrix_page(Kind::action, Field::count, Command::load_amateur, Page::matrix_setup, 3, "Use public Amateur"),
        matrix_page(Kind::text, Field::matrix_epoch, Command::none, Page::matrix_setup, 4,
                    "Address epoch (seconds)"),
        matrix_page(Kind::text, Field::matrix_ordinal, Command::none, Page::matrix_setup, 4,
                    "First ordinal"),
        matrix_page(Kind::text, Field::matrix_payload, Command::none, Page::matrix_setup, 3,
                    "Ten-bit word", "Enter an integer from 0 through 1023 for the initial prototype word."),
        matrix_page(Kind::text, Field::matrix_words, Command::none, Page::matrix_simulation, 1,
                    "Simulation words", "Comma-separated ten-bit integers, transmitted at consecutive configured ordinals."),
        matrix_page(Kind::text, Field::matrix_en0, Command::none, Page::matrix_simulation, 1,
                    "Block E/N0 (dB)", "Energy per ten-bit word divided by one receiver block's noise energy."),
        matrix_page(Kind::text, Field::matrix_seed, Command::none, Page::matrix_simulation, 1,
                    "Channel seed", "Nonnegative integer for repeatable channel realizations."),
        matrix_page(Kind::text, Field::matrix_carrier_radius, Command::none, Page::matrix_simulation, 1,
                    "Carrier radius (Hz)", "Search radius is 0–31.25 Hz. Fine phase acquire covers the declared radius around coarse-bin residuals; larger radii cost more work."),
        matrix_page(Kind::text, Field::matrix_start_window, Command::none, Page::matrix_simulation, 1,
                    "Start search window (ms)", "Fine blind acquisition searches local start offsets through this window, up to 20000 ms. Independent of simulated arrival offset."),
        matrix_page(Kind::text, Field::matrix_clock_trial, Command::none, Page::matrix_simulation, 4,
                    "Receiver ±clock trial (ppm)", "Optional discrete affine receiver trials; independent of the simulated clock error."),
        matrix_page(Kind::text, Field::matrix_drift_trial, Command::none, Page::matrix_simulation, 4,
                    "Receiver ±drift trial (Hz/s)", "Optional discrete affine receiver trials; independent of the simulated drift."),
        matrix_page(Kind::choice, Field::matrix_covariance_mode, Command::none, Page::matrix_simulation, 5,
                    "Diffuse covariance model", "Optional receiver-side two-ray covariance model, independent of the simulated channel effects."),
        matrix_page(Kind::text, Field::matrix_covariance_width, Command::none, Page::matrix_simulation, 5,
                    "Covariance Doppler width (Hz)", "Used only when Diffuse covariance model is On; supported range is 0–100 Hz."),
        matrix_page(Kind::text, Field::matrix_covariance_delay, Command::none, Page::matrix_simulation, 5,
                    "Covariance delay (ms)", "Used only when Diffuse covariance model is On; supported range is 0–500 ms."),
        matrix_page(Kind::text, Field::matrix_cover_ratio, Command::none, Page::matrix_simulation, 5,
                    "Cover power ratio (linear)", "Simulation-only integrated shaped-cover power relative to unit DATA FSK power. 0 is exact Off; range is 0–16."),
        matrix_page(Kind::text, Field::matrix_arrival, Command::none, Page::matrix_simulation, 1,
                    "Arrival offset (s)"),
        matrix_page(Kind::text, Field::matrix_carrier, Command::none, Page::matrix_simulation, 2,
                    "Carrier error (Hz)"),
        matrix_page(Kind::text, Field::matrix_drift, Command::none, Page::matrix_simulation, 2,
                    "Drift (Hz/s)"),
        matrix_page(Kind::text, Field::matrix_clock, Command::none, Page::matrix_simulation, 2,
                    "Clock error (ppm)"),
        matrix_page(Kind::text, Field::matrix_spread, Command::none, Page::matrix_simulation, 3,
                    "Doppler width (Hz)"),
        matrix_page(Kind::text, Field::matrix_energy_aperture, Command::none, Page::matrix_simulation, 3,
                    "Energy aperture ±bins",
                    "Receiver-side wider per-tone energy aperture in 6.25 Hz bins; independent of injected Doppler width."),
        matrix_page(Kind::text, Field::matrix_delay, Command::none, Page::matrix_simulation, 3,
                    "Excess delay (ms)"),
        matrix_page(Kind::action, Field::count, Command::matrix_start, Page::matrix_setup, 5, "Start receiving"),
        matrix_page(Kind::action, Field::count, Command::matrix_transmit, Page::matrix_setup, 5, "Transmit word"),
        matrix_page(Kind::action, Field::count, Command::matrix_cancel, Page::matrix_setup, 5, "Cancel"),
        matrix_page(Kind::choice, Field::matrix_view, Command::none, Page::matrix_setup, 6,
                    "Waterfall plane"),
        matrix_page(Kind::choice, Field::matrix_track, Command::none, Page::matrix_setup, 6,
                    "Track"),
        matrix_page(Kind::choice, Field::matrix_phase, Command::none, Page::matrix_setup, 6,
                    "Phase reference"),
        scope_control(Page::matrix_setup,7),
        control(Kind::bitmap, Field::count, Command::none, Bitmap::matrix_waterfall,
                Page::matrix_setup, 8, "Matrix waterfall",
                "Received FFT or detector evidence. The display does not narrow receiver hypotheses."),
        search_observation_control(Page::matrix_setup,9),
        matrix_page(Kind::choice, Field::matrix_history, Command::none, Page::matrix_setup, 10,
                    "History row"),
        matrix_page(Kind::action, Field::count, Command::matrix_follow, Page::matrix_setup, 10, "Follow"),
        matrix_page(Kind::action, Field::count, Command::matrix_previous, Page::matrix_setup, 10, "Previous row"),
        matrix_page(Kind::action, Field::count, Command::matrix_next, Page::matrix_setup, 10, "Next row"),
        readout(Field::matrix_results, "Received words and closure", Page::matrix_setup, 11),
        matrix_page(Kind::label, Field::matrix_status, Command::none, Page::matrix_setup, 12, ""),
        matrix_page(Kind::choice,Field::matrix_helper_live_assist,Command::none,Page::matrix_setup,13,
                    "Live receiver Helper assistance",
                    "Off by default. On adds a measured Helper carrier hypothesis to live receive processing; it does not supply timing, ordinal, payload, or authentication. Requires HF guarded pool and zero nominal shift."),
        readout(Field::matrix_processing, "Receiver processing", Page::matrix_processing, 0),
        {.kind=Kind::bitmap,.bitmap=Bitmap::cpu_utilization,.page=Page::matrix_processing,.row=1,
            .label="Current CPU utilization",.stretch=5,.scope=ScreenScope::matrix,.unslotted_height=86},
        {.kind=Kind::bitmap,.bitmap=Bitmap::ram_usage,.page=Page::matrix_processing,.row=1,
            .label="Current RAM usage",.stretch=3,.scope=ScreenScope::matrix,.unslotted_height=86},
        {.kind=Kind::bitmap,.bitmap=Bitmap::gpu_utilization,.page=Page::matrix_processing,.row=1,
            .label="Current GPU utilization",.stretch=4,.scope=ScreenScope::matrix,.unslotted_height=86},
        {.kind=Kind::bitmap,.bitmap=Bitmap::vram_usage,.page=Page::matrix_processing,.row=1,
            .label="Current VRAM usage",.stretch=4,.scope=ScreenScope::matrix,.unslotted_height=86},
        matrix_page(Kind::action, Field::count, Command::matrix_start, Page::matrix_simulation, 4, "Run simulation"),
        matrix_page(Kind::action, Field::count, Command::matrix_play, Page::matrix_simulation, 4, "Play"),
        matrix_page(Kind::action, Field::count, Command::matrix_pause, Page::matrix_simulation, 4, "Pause"),
        matrix_page(Kind::action, Field::count, Command::matrix_replay, Page::matrix_simulation, 4, "Replay"),
        matrix_page(Kind::action, Field::count, Command::matrix_cancel, Page::matrix_simulation, 4, "Cancel"),
        matrix_page(Kind::choice, Field::matrix_playback, Command::none, Page::matrix_simulation, 5,
                    "Replay speed"),
        matrix_page(Kind::choice, Field::matrix_view, Command::none, Page::matrix_simulation, 5, "Waterfall plane"),
        matrix_page(Kind::choice, Field::matrix_track, Command::none, Page::matrix_simulation, 5, "Track"),
        matrix_page(Kind::choice, Field::matrix_phase, Command::none, Page::matrix_simulation, 6, "Phase reference"),
        matrix_page(Kind::choice, Field::matrix_history, Command::none, Page::matrix_simulation, 6, "History row"),
        matrix_page(Kind::action, Field::count, Command::matrix_follow, Page::matrix_simulation, 6, "Follow"),
        scope_control(Page::matrix_simulation,7),
        control(Kind::bitmap, Field::count, Command::none, Bitmap::matrix_waterfall,
                Page::matrix_simulation, 8, "Matrix simulation",
                "The replay displays detector observations published by the Matrix receiver."),
        search_observation_control(Page::matrix_simulation,9),
        matrix_page(Kind::action,Field::count,Command::matrix_preview,Page::matrix_simulation,12,
                    "Generate emitted TX waterfall preview",
                    "Renders expected transmitter composite with its stated AWGN reference. This is not a receiver receipt and contains no propagation channel effects."),
        control(Kind::bitmap,Field::count,Command::none,Bitmap::matrix_tx_preview,
                Page::matrix_simulation,13,"Expected emitted composite · TX preview only",
                "A source-side preview with explicit noise reference; it is separate from modeled receiver observations and never enters message history."),
        readout(Field::matrix_results, "Received words and closure", Page::matrix_simulation, 10),
        matrix_page(Kind::label, Field::matrix_status, Command::none, Page::matrix_simulation, 11, ""),
        matrix_page(Kind::choice,Field::matrix_helper_tx,Command::none,Page::matrix_simulation,12,
                    "Transmit experimental Helper", "Off by default. Adds the explicitly configured Helper waveform in the simulated source only; no source truth is passed to the receiver. Requires HF guarded pool, zero nominal shift, and hopping Off."),
        matrix_page(Kind::choice,Field::matrix_helper_sim_assist,Command::none,Page::matrix_simulation,12,
                    "Receiver Helper assistance", "Independent of simulated Helper transmission. Adds only a measured carrier hypothesis and Helper processing work. Requires HF guarded pool and zero nominal shift."),
        matrix_page(Kind::text,Field::matrix_helper_lead,Command::none,Page::matrix_simulation,13,"Helper lead (s)"),
        matrix_page(Kind::text,Field::matrix_helper_tail,Command::none,Page::matrix_simulation,13,"Helper tail (s)"),
        matrix_page(Kind::text,Field::matrix_helper_high_db,Command::none,Page::matrix_simulation,14,"High pilot / DATA (dB)"),
        matrix_page(Kind::choice,Field::matrix_helper_aux_mode,Command::none,Page::matrix_simulation,14,"Auxiliary tone"),
        matrix_page(Kind::text,Field::matrix_helper_aux_db,Command::none,Page::matrix_simulation,15,"Auxiliary / DATA (dB)"),
        matrix_page(Kind::choice,Field::matrix_radio_mode,Command::none,Page::matrix_transmission,0,
                     "Radio calibration","Off retains the previous 0.7 normalized amplitude transmit path. Calibrated mode is live-only and estimates output PEP/drive; it does not set hardware gain. Live Helper requires Calibrated mode."),
        matrix_page(Kind::choice,Field::matrix_helper_live_tx,Command::none,Page::matrix_transmission,0,
                    "Live Helper transmit","Off by default. On adds the configured experimental Helper composite to calibrated live transmission; requires guarded HF pool, zero shift, and Radio calibration On."),
        matrix_page(Kind::text,Field::matrix_radio_fsk,Command::none,Page::matrix_transmission,1,"FSK power"),
        matrix_page(Kind::choice,Field::matrix_radio_fsk_unit,Command::none,Page::matrix_transmission,1,"FSK unit"),
        matrix_page(Kind::text,Field::matrix_radio_cover,Command::none,Page::matrix_transmission,2,"Integrated cover power"),
        matrix_page(Kind::choice,Field::matrix_radio_cover_unit,Command::none,Page::matrix_transmission,2,"Cover unit"),
        matrix_page(Kind::text,Field::matrix_radio_reference,Command::none,Page::matrix_transmission,3,"Calibrated radio PEP reference"),
        matrix_page(Kind::choice,Field::matrix_radio_reference_unit,Command::none,Page::matrix_transmission,3,"Reference unit"),
        matrix_page(Kind::action,Field::count,Command::matrix_transmit,Page::matrix_transmission,4,"Transmit configured word"),
        radio_readout(Page::matrix_transmission,5),
        matrix_page(Kind::text,Field::matrix_helper_stray_limit,Command::none,Page::matrix_transmission,6,
                    "Protected-band stray limit (dB relative to DATA)",
                    "Maximum modeled out-of-band Helper stray relative to DATA, including the native model's 50 Hz protected-band skirts. The native radio model enforces this bound; requested components are never silently changed."),
        matrix_page(Kind::text,Field::matrix_helper_lead,Command::none,Page::matrix_transmission,7,"Shared Helper lead (s)"),
        matrix_page(Kind::text,Field::matrix_helper_tail,Command::none,Page::matrix_transmission,7,"Shared Helper tail (s)"),
        matrix_page(Kind::text,Field::matrix_helper_high_db,Command::none,Page::matrix_transmission,8,"Shared high pilot / DATA (dB)"),
        matrix_page(Kind::choice,Field::matrix_helper_aux_mode,Command::none,Page::matrix_transmission,8,"Shared Auxiliary tone"),
        matrix_page(Kind::text,Field::matrix_helper_aux_db,Command::none,Page::matrix_transmission,9,"Shared Auxiliary / DATA (dB)")
    };
    return controls;
}
}

namespace datapump::gui::ui {
const std::vector<Control>& matrix_screen() {
    return matrix_ui::screen();
}
}
