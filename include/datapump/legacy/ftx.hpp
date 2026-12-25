#pragma once
#include "datapump/legacy/modem.hpp"
#include <complex>
#include <optional>
#include <string>

namespace datapump::legacy {
// Both decoder paths must give a repeated sender only one clock vote.
inline std::uint32_t ftx_caller_hash(std::string_view call) {
    if(call.size()<3||call.size()>12)return 0;
    bool letter=false,digit=false;
    std::uint32_t hash=2166136261u;
    for(const char c:call) {
        if(c>='A'&&c<='Z')letter=true;
        else if(c>='0'&&c<='9')digit=true;
        else if(c!='/')return 0;
        hash=(hash^static_cast<unsigned char>(c))*16777619u;
    }
    return letter&&digit?(hash?hash:1):0;
}

// Audio extent of the FT search grid. A complete tone template must fit
// the available bins. The radio filter may pass a much narrower interval.
inline constexpr double ftx_search_high_hz=3900.;
// Includes the ramps, excluding the silent part of the UTC period.
std::uint64_t ftx_waveform_samples(Mode);
// Standard 8 kHz complex baseband, with the lowest tone at zero Hz. The
// waveform includes the protocol's Gaussian shaping and endpoint ramps.
// Uses the same message validation and waveform generation as the transmitter.
std::vector<std::complex<float>> ftx_baseband(Mode,std::string_view);
// Standard FT carriers name the lowest FSK tone. The caller schedules FT8 at
// UTC slot+0.5 s (15 s slots). FT4's leading R begins at slot+0.452 s (7.5 s
// slots), placing the first full sync symbol at the standard slot+0.5 s.
// Reception uses a rolling sample clock and does not require aligned capture.
struct FtxStatistics {
    std::uint64_t windows=0,candidates=0,decoded=0;
    std::uint64_t subtractions=0,historical_decoded=0;
    // Count completed GPU Costas searches, including residual drift and
    // subtraction passes. All LDPC and CRC checks use the native CPU decoder.
    std::uint64_t gpu_windows=0;
    std::string gpu_status;
    // Extra historical work only. One trajectory window covers all audio
    // frequencies at the newly available complete start hypotheses.
    std::uint64_t trajectory_windows=0,trajectory_refinements=0;
    // Separate bounds for weak FT4 on original audio only, per FT4 hop.
    std::uint64_t contrast_refinements=0,repeat_refinements=0;
};
class FtxBrowser {
public:
    // In a detection, historical_search identifies a result added by
    // the second pass. The caller retains its own search preference.
    using Callback=std::function<void(Config,std::string_view)>;
    // Start of the decoded waveform in samples from the last reset at 8 kHz.
    // This is an estimated alignment, not a calibrated antenna timestamp.
    using TimedCallback=std::function<void(Config,std::string_view,std::int64_t)>;
    // The final argument identifies a decoded standard-message grid field.
    // Free text and reports never set it, even when their text resembles a grid.
    using GridCallback=std::function<void(Config,std::string_view,std::int64_t,bool)>;
    // Optional decoded-waveform metrology. The ordinary start stays on the
    // decoder grid. A qualified numeric fit carries its own fractional start
    // and errors. Carrier frequency is a nuisance parameter, not an RF clock
    // reference. Unknown/free-text station identities remain zero.
    using CalibrationCallback=std::function<void(Config,std::string_view,std::int64_t,bool,std::optional<FtxCalibration>)>;
    FtxBrowser(bool historical_search,Callback);
    FtxBrowser(bool historical_search,TimedCallback);
    // refine controls the ordinary fine timing/frequency search. Intensive
    // replay always adds its own wider trajectory and retained-PCM search,
    // including on the residual after removing an overlapping transmission.
    FtxBrowser(bool historical_search,GridCallback,bool refine=false,bool gpu_enabled=false);
    FtxBrowser(bool historical_search,CalibrationCallback,bool refine=false,bool gpu_enabled=false);
    ~FtxBrowser();
    FtxBrowser(const FtxBrowser&)=delete;
    FtxBrowser& operator=(const FtxBrowser&)=delete;
    // Call on one DSP owner, outside the capture callback. Work, samples and
    // duplicate history are bounded independently of input or message lengths.
    void push(std::span<const float>);
    void reset();
    // Switch proposal scoring without losing rolling PCM or duplicate history.
    void gpu_enabled(bool);
    // Retain PCM and duplicate history when enabling or suspending metrology.
    // Existing constructors leave this additional work disabled.
    void calibration_enabled(bool);
    FtxStatistics statistics() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
