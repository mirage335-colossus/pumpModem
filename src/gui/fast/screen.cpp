#include "screen.hpp"
namespace datapump::gui::fast_ui {
using namespace ui;
namespace {
Control placed(Kind kind,Field field,Command command,const char* label,Slot slot,const char* help="") {
    Control c{kind,field,command,Bitmap::none,Page::console,0,label};
    c.slot=slot;c.scope=ScreenScope::fast;c.help=help;
    c.byte_limit=32768;
    switch(slot) {
    case Slot::fast_profile:case Slot::fast_expected_snr:case Slot::fast_volume:
    case Slot::fast_baseband_oscillator:case Slot::fast_shift_oscillator:case Slot::fast_spread:
    case Slot::fast_selective:case Slot::fast_margin:case Slot::fast_shift_hz:case Slot::fast_epoch:case Slot::fast_mark_tape:
        c.purpose=ControlPurpose::operating_parameter;break;
    case Slot::clear:case Slot::fast_transmit:case Slot::fast_cancel:case Slot::fast_transmit_noise:
        c.purpose=ControlPurpose::operation;break;
    case Slot::fast_receive_time:
        c.purpose=ControlPurpose::setup;break;
    case Slot::fast_device:case Slot::fast_mono:case Slot::fast_exclusive:
    case Slot::fast_encryption:case Slot::fast_key:case Slot::fast_open_key:case Slot::fast_generate_key:
    case Slot::fast_pure_ciphertext:case Slot::fast_line_code:case Slot::fast_differential:
    case Slot::fast_timing_marker:case Slot::fast_terminator_marker:case Slot::fast_preamble_marker:
        c.purpose=ControlPurpose::setup;break;
    case Slot::fast_text:case Slot::fast_file:case Slot::fast_source_action:
    case Slot::fast_save:case Slot::fast_copy_signal:case Slot::fast_paste_signal:
        c.purpose=ControlPurpose::content;break;
    default:break;
    }
    switch(slot) {
    case Slot::fast_selective:
        c.developer_only=true;break;
    case Slot::fast_symbol_rate:case Slot::fast_constellation:case Slot::fast_coding:
    case Slot::fast_depth:case Slot::fast_fec:case Slot::fast_progress:case Slot::fast_rate:
    case Slot::fast_tracking:case Slot::fast_correction:case Slot::fast_auth:case Slot::fast_detail:case Slot::fast_ofdm:
    case Slot::fast_pure_ciphertext:case Slot::fast_line_code:case Slot::fast_differential:
    case Slot::fast_timing_marker:case Slot::fast_terminator_marker:case Slot::fast_preamble_marker:
        c.page=Page::fast_modem;c.developer_only=true;break;
    case Slot::clear:case Slot::fast_airtime:case Slot::fast_device:case Slot::fast_profile:
    case Slot::fast_expected_snr:case Slot::fast_mono:case Slot::fast_volume:case Slot::fast_exclusive:case Slot::fast_diagnostics:
        c.persistent=true;break;
    default:break;
    }
    c.open_upward=slot==Slot::fast_device||slot==Slot::fast_profile||slot==Slot::fast_expected_snr||
        slot==Slot::fast_mono||slot==Slot::fast_volume||slot==Slot::fast_baseband_oscillator||
        slot==Slot::fast_shift_oscillator||slot==Slot::fast_spread||slot==Slot::fast_selective||
        slot==Slot::fast_margin||slot==Slot::fast_shift_hz;
    return c;
}
Control plot(Bitmap bitmap,const char* label,Slot slot,const char* help) {
    auto c=placed(Kind::bitmap,Field::count,Command::none,label,slot,help);c.bitmap=bitmap;c.font_size=12;return c;
}
Control suite(Kind kind,Field field,Command command,const char* label,Slot slot,const char* help="") {
    auto c=placed(kind,field,command,label,slot,help);
    c.page=Page::fast_simulation;c.panel=Slot::fast_suite_frame;
    if(slot==Slot::fast_suite_frame)c.instance=1;
    c.purpose=kind==Kind::action?ControlPurpose::operation:
        kind==Kind::toggle?ControlPurpose::setup:ControlPurpose::presentation;
    return c;
}
}
bool owns(Field field) {return field>=Field::fast_profile&&field<=Field::fast_suite_log;}
bool owns(Command command) {
    return (command>=Command::fast_open_key&&command<=Command::fast_source_action)||
        command==Command::fast_transmit_noise;
}
const std::vector<Control>& screen() {
    static const std::vector<Control> controls{
        placed(Kind::action,Field::count,Command::fast_clear_received,"Clear received",Slot::clear,
            "Clear the signal and file browsers."),
        placed(Kind::label,Field::fast_airtime,Command::none,"",Slot::fast_airtime),
        placed(Kind::choice,Field::fast_profile,Command::none,"Channel profile",Slot::fast_profile,"Both ends must use identical local profile, constellation and coding selections."),
        placed(Kind::choice,Field::fast_expected_snr,Command::none,"Expected",Slot::fast_expected_snr,"Tested restores the channel's reference preset. Generous applies theoretical margins and tries QAM before FSK. Choices outside the receiver limits are disabled. Manual keeps the current waveform and clears the SNR assumption. Both peers must match."),
        placed(Kind::choice,Field::fast_symbol_rate,Command::none,"Symbol rate",Slot::fast_symbol_rate,"Auto uses timing for the current waveform and channel settings. OFDM values are symbols per second per tone. An explicit rate keeps any selected Expected SNR as an admission bound. Both peers must match."),
        placed(Kind::choice,Field::fast_constellation,Command::none,"Modulation / QAM",Slot::fast_constellation,
            "Choose a QAM order or an FSK constellation. The configured receiver bounds determine which waveforms fit the declared spread. FSK choices set tone count, spacing and symbol rate together. Both peers must use the same waveform."),
        placed(Kind::choice,Field::fast_coding,Command::none,"Inner error correction",Slot::fast_coding),
        placed(Kind::choice,Field::fast_depth,Command::none,"Interleave depth",Slot::fast_depth,"More blocks spread brief disturbances; fewer blocks reduce short-message latency. Both peers must match."),
        placed(Kind::choice,Field::fast_fec,Command::none,"Interleaved Reed–Solomon",Slot::fast_fec),
        placed(Kind::choice,Field::fast_ofdm,Command::none,"OFDM",Slot::fast_ofdm,
            "Auto permits a supported multicarrier QAM or parallel FSK waveform. Force Disable selects a supported single-carrier waveform. Match the waveform at both ends."),
        placed(Kind::choice,Field::fast_device,Command::none,"Audio device",Slot::fast_device,
            "Exclusive uses the system default or a selected ALSA hardware device. Shared TX · Exclusive RX uses the system defaults and keeps exclusive input gain control. Other playback can mix with the signal."),
        placed(Kind::choice,Field::fast_mono,Command::none,"",Slot::fast_mono,"Choose Left mono, Right mono, or Stereo. Fast profiles start in Left mono. Mono devices use their sole channel."),
        placed(Kind::choice,Field::fast_volume,Command::none,"TX volume",Slot::fast_volume,transmit_volume_help),
        placed(Kind::toggle,Field::fast_exclusive,Command::none,"Exclusive",Slot::fast_exclusive,
            "Use exclusive hardware access. Choose shared TX in Audio device to keep exclusive receive gain control while allowing other applications to share playback. Turning Exclusive off restores your shared audio device."),
        placed(Kind::choice,Field::fast_encryption,Command::none,"Security",Slot::fast_encryption,"Private keyfile encrypts and authenticates. AMATEUR zeros randomizes public data. Audio cable and Speakers / microphone allow public files and longer clipboard text with Shellcode mode enabled. AMATEUR authentication uses a group MAC for short text and public-key signatures for larger messages and files."),
        placed(Kind::choice,Field::fast_key,Command::none,"Encryption key entry",Slot::fast_key),
        placed(Kind::action,Field::count,Command::fast_open_key,"Open keyfile…",Slot::fast_open_key),
        placed(Kind::action,Field::count,Command::fast_generate_key,"Generate keyfile…",Slot::fast_generate_key),
        placed(Kind::choice,Field::fast_pure_ciphertext,Command::none,"Pure ciphertext keystream",Slot::fast_pure_ciphertext,
            "The outer keystream masks coded DATA after line coding and differential encoding. Fresh keystream symbols provide synchronization and framing. The selected Security mode determines source confidentiality and authentication."),
        placed(Kind::choice,Field::fast_line_code,Command::none,"Line coding",Slot::fast_line_code,"Auto uses Arbitrary line coding."),
        placed(Kind::choice,Field::fast_differential,Command::none,"Differential encoding",Slot::fast_differential,
            "Auto and Force Enabled keep differential encoding active to help resolve constellation-label ambiguity during acquisition and reacquisition."),
        placed(Kind::choice,Field::fast_timing_marker,Command::none,"Timing marker",Slot::fast_timing_marker),
        placed(Kind::choice,Field::fast_terminator_marker,Command::none,"Terminator marker",Slot::fast_terminator_marker),
        placed(Kind::choice,Field::fast_preamble_marker,Command::none,"Preamble marker",Slot::fast_preamble_marker),
        [] {auto c=placed(Kind::text,Field::fast_text,Command::none,"Message",Slot::fast_text,"Exact UTF-8 bytes, up to 32,768 bytes. Ctrl+Enter transmits; Enter inserts a newline.");c.multiline=true;c.tab_navigation=true;c.submit=Command::fast_transmit;return c;}(),
        placed(Kind::text,Field::fast_file,Command::none,"Source file",Slot::fast_file),
        placed(Kind::action,Field::count,Command::fast_source_action,"Attach file…",Slot::fast_source_action),
        placed(Kind::action,Field::count,Command::fast_transmit,"Transmit text",Slot::fast_transmit),
        placed(Kind::action,Field::count,Command::fast_cancel,"Cancel",Slot::fast_cancel),
        placed(Kind::action,Field::count,Command::fast_transmit_noise,"Transmit noise",Slot::fast_transmit_noise,
            "Sends message.bin with the selected security. The receiver applies its normal receive and save rules. The count estimates encoded source bits from playback progress. A leading zero marks an incomplete first source block. Click again or use Cancel to finish normally. Force Stop Noise aborts the remaining transmission."),
        [] {auto c=placed(Kind::text,Field::fast_epoch,Command::none,"Tape time (UTC)",Slot::fast_epoch,
            "Format YYYY-MM-DD N (UTC), where N is seconds since midnight. Enter the recorded time for manual replay. An automatically displayed time is informational.");c.byte_limit=16;return c;}(),
        placed(Kind::toggle,Field::fast_mark_tape,Command::none,"Mark tape",Slot::fast_mark_tape,
            "Developer mode enables this option to send and receive a public tape timestamp so a receiver can follow a recording. Treat that time as untrusted metadata. You can enter Tape time manually."),
        placed(Kind::action,Field::count,Command::fast_save,"Save selected…",Slot::fast_save),
        placed(Kind::label,Field::fast_progress,Command::none,"",Slot::fast_progress),
        plot(Bitmap::fast_waveform,"Fast waveform",Slot::fast_waveform,"Actual recent PCM at the audio sample rate. The fixed vertical range is −1 to +1; dense samples retain their minimum and maximum. RMS is the recent audio level in dBFS; CLIPPING marks samples reaching full scale."),
        plot(Bitmap::fast_waterfall,"Fast waterfall",Slot::fast_waterfall,"Actual 512-sample Hann FFT, 256 bins from DC to Nyquist. Fixed −120 to 0 dBFS scale. Newest frame at top; at most 96 frames retained."),
        plot(Bitmap::fast_constellation,"Fast constellation",Slot::fast_constellation_plot,"QAM shows raw input while searching, then fitted I/Q. FSK plots received tone measurements on fixed axes. Clear symbols cluster near their reference crosses and blurred symbols spread between them. In binary FSK, the lower tone is left, the upper tone is right, and leakage rises vertically. Parallel FSK uses the same scale for each pair. The caption shows the current opening stage or labels retained observations."),
        placed(Kind::label,Field::fast_rate,Command::none,"",Slot::fast_rate),
        placed(Kind::label,Field::fast_tracking,Command::none,"",Slot::fast_tracking),
        placed(Kind::label,Field::fast_correction,Command::none,"",Slot::fast_correction),
        placed(Kind::label,Field::fast_auth,Command::none,"",Slot::fast_auth),
        [] {auto c=placed(Kind::label,Field::fast_detail,Command::none,"",Slot::fast_detail);c.font_size=12;return c;}(),
        [] {auto c=placed(Kind::list,Field::fast_history,Command::none,"Signals",Slot::fast_history);
            c.help="Received bytes outside the restricted ASCII set appear as underscores, including Copy and Paste as message. Newlines are allowed in both modes. Developer Shellcode mode permits additional printable ASCII text.";
            c.list_row_height=fast_signal_row_height;c.follow_tail=true;c.activate_record=Command::fast_copy_signal;c.activate_on_select=true;c.empty_text="No received signals";return c;}(),
        [] {auto c=placed(Kind::list,Field::fast_files,Command::none,"Files in memory",Slot::fast_files);c.list_row_height=36;c.activate_record=Command::fast_save;c.empty_text="No files in memory";return c;}(),
        placed(Kind::action,Field::count,Command::fast_copy_signal,"Copy selected",Slot::fast_copy_signal),
        placed(Kind::action,Field::count,Command::fast_paste_signal,"Paste as message",Slot::fast_paste_signal),
        [] {auto c=placed(Kind::toggle,Field::fast_receive_time,Command::none,"Receive time",Slot::fast_receive_time,
            "Set the clock from a fully received Fast transmission. Requires Developer mode and clock-setting permission. AMATEUR zeros can supply unauthenticated time only when Shellcode mode is on.");c.developer_only=true;return c;}(),
        [] {auto c=placed(Kind::label,Field::fast_diagnostics,Command::none,"",Slot::fast_diagnostics);c.font_size=12;return c;}(),
        placed(Kind::label,Field::fast_snr,Command::none,"",Slot::fast_snr),
        placed(Kind::choice,Field::fast_qr_brightness,Command::none,"",Slot::fast_qr_brightness),
        [] {auto c=plot(Bitmap::fast_qr,"",Slot::fast_qr,"Click to expand the message QR code. Escape restores the console.");c.bitmap_caption=BitmapCaption::overlay_error;c.click=Command::fast_toggle_qr_expanded;return c;}(),
        placed(Kind::label,Field::fast_status,Command::none,"",Slot::fast_status),
        [] {auto c=placed(Kind::choice,Field::fast_simulation,Command::none,"Mode",Slot::none);
            c.page=Page::fast_simulation;c.row=0;c.stretch=1;c.purpose=ControlPurpose::setup;
            c.help="Live audio sends the selected modem waveform for communications. Simulation applies the modeled channel in software. Live loopback applies the selected oscillator, spread and fading effects to playback and uses the physical input. It monitors live input between tests.";return c;}(),
        [] {auto c=placed(Kind::choice,Field::fast_sim_link_preset,Command::none,"Link budget",Slot::none);
            c.page=Page::fast_simulation;c.row=0;c.stretch=2;c.purpose=ControlPurpose::setup;
            c.help="Simulation only. Select a measured cable or speaker-to-microphone setup, or use Manual to edit power, path loss, noise density, and noise spectrum. Measured setups use normalized equivalent power.";return c;}(),
        [] {auto c=placed(Kind::text,Field::fast_sim_tx_power,Command::none,"Transmit power (W)",Slot::none);
            c.page=Page::fast_simulation;c.row=1;c.stretch=1;c.purpose=ControlPurpose::planning;
            c.help="Simulation only. Average transmit power assumed in the modeled receive link budget.";return c;}(),
        [] {auto c=placed(Kind::text,Field::fast_sim_path_loss,Command::none,"Path loss (dB)",Slot::none);
            c.page=Page::fast_simulation;c.row=1;c.stretch=1;c.purpose=ControlPurpose::planning;
            c.help="Simulation only. Total path loss assumed in the modeled receive link budget.";return c;}(),
        [] {auto c=placed(Kind::text,Field::fast_sim_noise,Command::none,"Noise (dBm/Hz or off)",Slot::none);
            c.page=Page::fast_simulation;c.row=1;c.stretch=1;c.purpose=ControlPurpose::planning;
            c.help="Simulation only. Assumed receiver noise density in dBm/Hz. Enter off to disable modeled noise.";return c;}(),
        [] {auto c=placed(Kind::choice,Field::fast_sim_noise_spectrum,Command::none,"Noise spectrum",Slot::none);
            c.page=Page::fast_simulation;c.row=1;c.stretch=1;c.purpose=ControlPurpose::planning;
            c.help="Simulation only. Shapes the modeled receiver noise. Add Expected SNR noise is a separate test control.";return c;}(),
        placed(Kind::choice,Field::fast_sim_baseband_oscillator,Command::none,"Baseband oscillator",Slot::fast_baseband_oscillator,
            "Declared relative oscillator bound for receiver search and automatic transmission settings. Values describe both ends, not measured device performance or hardware control. Simulation and explicit loopback tests also inject the selected model; ordinary Live transmission stays clean."),
        placed(Kind::choice,Field::fast_sim_shift_oscillator,Command::none,"Shift oscillator",Slot::fast_shift_oscillator,
            "Declares the RF oscillator bound. SSB and FM default to the IC-7100 model, ±0.5 ppm per radio."),
        placed(Kind::choice,Field::fast_sim_spread,Command::none,"Doppler / delay",Slot::fast_spread,
            "Sets the expected Doppler width and differential delay. IC-7100 FM offers None for line of sight and HF best for short-range multipath. Auto assumes diffuse fading for nonzero spread. Simulation and explicit loopback apply the selected spread."),
        placed(Kind::choice,Field::fast_sim_selective,Command::none,"Selective AM",Slot::fast_selective,
            "Applies frequency-selective amplitude variation in Simulation and explicit loopback. Slow uses 0.1 Hz, Fast uses 1 Hz, and Each applies both. Pre-data settling follows the selected waveform. Select None for Live audio."),
        placed(Kind::text,Field::fast_sim_margin,Command::none,"Search margin (x)",Slot::fast_margin,
            "The default is 1×. On IC-7100 profiles this scales the RF tuning allowance. For other profiles it scales the audio receiver bounds."),
        placed(Kind::text,Field::fast_sim_shift_hz,Command::none,"Shift frequency (Hz)",Slot::fast_shift_hz,
            "Converts the declared shift oscillator error to a frequency allowance. SSB defaults to 54 MHz and FM defaults to 450 MHz. Tune the radio to bring the signal into its passband."),
        [] {auto c=placed(Kind::label,Field::fast_sim_status,Command::none,"",Slot::none);
            c.page=Page::fast_simulation;c.row=2;c.stretch=3;c.purpose=ControlPurpose::presentation;return c;}(),
        [] {auto c=placed(Kind::action,Field::count,Command::fast_transmit,"Transmit",Slot::none);
            c.page=Page::fast_simulation;c.row=3;c.instance=1;c.purpose=ControlPurpose::operation;
            c.help="Simulation uses the message or file from Console. Live loopback sends the selected source through the audio device at TX volume. Exact verified reception appears in Signals, and the draft is preserved.";return c;}(),
        [] {auto c=placed(Kind::action,Field::count,Command::fast_cancel,"Cancel",Slot::none);
            c.page=Page::fast_simulation;c.row=3;c.instance=1;c.purpose=ControlPurpose::operation;return c;}(),
        suite(Kind::label,Field::count,Command::none,"",Slot::fast_suite_frame),
        suite(Kind::label,Field::count,Command::none,"Test suite",Slot::fast_suite_title),
        suite(Kind::label,Field::fast_suite_status,Command::none,"",Slot::fast_suite_status),
        suite(Kind::toggle,Field::fast_suite_noise,Command::none,"Add Expected SNR noise",Slot::fast_suite_noise,
            "Add flat cryptographically random noise at each case's named Expected SNR in Simulation or Live loopback. Manual has no named SNR."),
        suite(Kind::action,Field::count,Command::fast_suite_spreads,"All spreads",Slot::fast_suite_spreads,
            "Run the selected mode for each Doppler / delay choice with the current Expected and channel profile. "
            "The estimate covers transmitted or simulated audio. Setup, processing, and extra receive waiting can add time. "
            "Attached files use a size-based upper bound."),
        suite(Kind::action,Field::count,Command::fast_suite_expected,"All spreads, all Expected profiles",Slot::fast_suite_expected,
            "Run each Doppler / delay and Expected combination for the current channel profile. "
            "The estimate covers transmitted or simulated audio. Setup, processing, and extra receive waiting can add time. "
            "Attached files use a size-based upper bound."),
        suite(Kind::action,Field::count,Command::fast_suite_channels,"All spreads, all Expected profiles, all channel profiles",Slot::fast_suite_channels,
            "Run each channel profile and its Doppler / delay and Expected combinations on the selected audio route. "
            "The estimate covers transmitted or simulated audio. Setup, processing, and extra receive waiting can add time. "
            "Attached files use a size-based upper bound."),
        [] {auto c=suite(Kind::text,Field::fast_suite_log,Command::none,"Test log",Slot::fast_suite_log);
            c.multiline=true;c.tab_navigation=true;c.scrollable=true;c.appends_text=true;c.byte_limit=fast_suite_log_byte_limit;return c;}()
    };
    return controls;
}
}
