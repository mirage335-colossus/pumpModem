#pragma once
#include "bitmap.hpp"
#include "plot_data.hpp"
#include "resource_monitor.hpp"
#include "datapump/qr.hpp"
#include <memory>
#include <optional>
#include <string>

namespace datapump::gui::plots {
enum class QrBrightness { normal, dim, dark, off };
// Immutable, toolkit-independent source data. Repaint and disjoint damage use
// exactly the same snapshot and full sample grid. paint emits one bounded row
// at a time; the adapter only copies opaque rectangles. Labels, status and
// navigation are ordinary semantic controls, never rasterized here.
class PlotSnapshot {
public:
    PlotSnapshot();
    static PlotSnapshot waveform(std::vector<float> samples, modem::Config config, double zoom = 1);
    // Simulated previews fit the measured interval when it is shorter than
    // the timebase. Live captures keep the timebase while filling the window.
    static PlotSnapshot oscilloscope(std::vector<float> samples, std::uint32_t sample_rate, double zoom = 1,
        bool fit_capture = false);
    static PlotSnapshot constellation(std::vector<std::complex<double>> points, bool symbols = false);
    static PlotSnapshot waterfall(SpectrumHistory history, bool overview = false);
    static PlotSnapshot waterfall_shared(std::shared_ptr<const SpectrumHistory> history, bool overview = false);
    // Modeled-time view keeps a fixed vertical timebase; rows before
    // first_timeline_row and after available history remain blank.
    static PlotSnapshot waterfall_timeline_shared(std::shared_ptr<const SpectrumHistory> history,
        std::size_t timeline_rows, std::size_t first_timeline_row = 0);
    // Expansion crops retained native bins before pooling; no additional FFT.
    static PlotSnapshot waterfall_detail(std::shared_ptr<const SpectrumHistory> history,
        std::optional<std::pair<double,double>> searched_band_hz = {}, std::string band_label = "Search",
        std::optional<double> fixed_modeled_seconds = {});
    static PlotSnapshot qr(std::optional<QrCode> code, QrBrightness brightness = QrBrightness::dark);
    static PlotSnapshot codeword(std::size_t data, std::size_t parity);
    // Top: the operational bit alternatives and aggregate/threshold on a
    // common symmetric logarithmic display axis.
    // Bottom: separately scored quiet energy relative to its noise threshold.
    static PlotSnapshot pattern_evidence(std::vector<PatternEvidencePoint> points);
    static PlotSnapshot resource_history(ResourceMetric metric, std::shared_ptr<const ResourceHistory> history,
        std::optional<std::array<std::uint8_t,16>> active_gpu = {}, unsigned receiver_workers = 0);
    static PlotSnapshot resource_activity(ResourceMetric metric, std::shared_ptr<const ResourceHistory> history,
        std::optional<GpuIdentity> active_gpu, std::uint64_t recent_work, bool rolling_cells,
        bool mean_gpu = false);
    // color_enabled is user preference, independently gated by target support.
    void paint(const BitmapRequest& request, const BitmapSink& sink, bool color_enabled = true) const;
    // Erase application-specific factories and data at the backend boundary.
    operator BitmapSource() const;
    // Native labels may use this descriptive scale/capture text.
    std::string caption(unsigned width = 640) const;
private:
    struct Data;
    explicit PlotSnapshot(std::shared_ptr<const Data> data);
    std::shared_ptr<const Data> data_;
};
}
