#include "plot_render.hpp"
#include "theme.hpp"
#include <climits>
#include <iomanip>
#include <numbers>
#include <sstream>
#include <string_view>
#include <variant>

namespace datapump::gui::plots {
namespace {
struct Waveform {
    std::vector<float> samples;
    modem::Config config;
    double zoom;
    bool environment=false, fit_capture=false;
};
struct WaveformView {
    std::span<const float> samples;
    std::size_t extent;
    unsigned columns(unsigned width) const {
        if (!width || samples.size() >= extent) return width;
        return 1+static_cast<unsigned>(static_cast<std::uint64_t>(width-1)*(samples.size()-1)/(extent-1));
    }
};
WaveformView waveform_view(const Waveform& data) {
    if (!data.environment) {
        const auto view=waveform_window(data.samples,data.config,data.zoom,waveform_kernel_radius);
        return {view,view.size()};
    }
    const auto extent=oscilloscope_extent(data.config.sample_rate,data.zoom);
    const auto view=std::span<const float>(data.samples).last(std::min(extent,data.samples.size()));
    return {view,data.fit_capture?view.size():extent};
}
struct Constellation { std::vector<std::complex<double>> points; bool symbols; };
struct Waterfall {
    std::shared_ptr<const SpectrumHistory> history;
    bool overview;
    std::size_t timeline_rows=0,first_timeline_row=0;
};
struct SpectrumDetail {
    std::shared_ptr<const SpectrumHistory> history;
    std::optional<std::pair<double,double>> band;
    std::string label;
    std::optional<double> fixed_modeled_seconds;
};
struct Qr { std::optional<QrCode> code; QrBrightness brightness; };
struct Codeword { std::size_t data, parity; };
struct PatternEvidence { std::vector<PatternEvidencePoint> points; };
struct ResourceChart {
    ResourceMetric metric;
    std::shared_ptr<const ResourceHistory> history;
    std::optional<std::array<std::uint8_t,16>> active_gpu;
    unsigned receiver_workers;
};
struct ResourceActivity {
    ResourceMetric metric;
    std::shared_ptr<const ResourceHistory> history;
    std::optional<GpuIdentity> active_gpu;
    std::uint64_t recent_work;
    bool rolling_cells, mean_gpu;
};
using Rgb = theme::Rgb;
Rgb gray(unsigned char value) { return {value, value, value}; }
Rgb phase_color(double degrees) {
    // Cyclic phase palette: -180 and +180 have the same red endpoint.
    const auto hue=(std::clamp(degrees,-180.,180.)+180.)/60.;
    const auto sector=static_cast<unsigned>(hue)%6;
    const auto up=static_cast<unsigned char>(255*(hue-std::floor(hue))),down=static_cast<unsigned char>(255-up);
    switch(sector) {
    case 0:return {255,up,0};case 1:return {down,255,0};case 2:return {0,255,up};
    case 3:return {0,down,255};case 4:return {up,0,255};default:return {255,0,down};
    }
}
std::pair<double,double> detail_band(const SpectrumDetail& data) {
    const auto edge=data.history->max_hz();
    auto band=data.band?std::pair{std::clamp(data.band->first,0.,edge),
                                 std::clamp(data.band->second,0.,edge)}:std::pair{0.,edge};
    if(!(band.second>band.first) || data.history->detail_rows().empty())return band;
    const auto count=data.history->detail_rows().back().db.size();
    if(count<2 || !(edge>0))return band;
    const auto spacing=edge/(count-1);
    // Include a little captured background on each side for comparison with
    // the searched bins. This changes only the displayed extent, not RX search.
    const auto context=std::max(2*spacing,.1*(band.second-band.first));
    band.first=std::max(0.,band.first-context);
    band.second=std::min(edge,band.second+context);
    // The displayed endpoints are retained bin centers. Round outward so a
    // narrow configured interval cannot silently discard an admitted edge.
    band.first=std::max(0.,std::floor(band.first/spacing)*spacing);
    band.second=std::min(edge,std::ceil(band.second/spacing)*spacing);
    return band;
}

template<class Sample>
void rows(const BitmapRequest& request, const BitmapSink& sink, bool rgb, Sample sample) {
    const auto format = request.monochrome ? PixelFormat::mono1 : rgb ? PixelFormat::rgb24 : PixelFormat::gray8;
    const auto& d = request.damage;
    std::vector<unsigned char> row(pixel_row_bytes(d.width, format));
    for (unsigned y = d.y; y < d.y + d.height; ++y) {
        std::fill(row.begin(), row.end(), 0);
        for (unsigned x = d.x; x < d.x + d.width; ++x) {
            const auto color = sample(x, y);
            const auto p = static_cast<std::size_t>(x - d.x);
            if (format == PixelFormat::rgb24) {
                row[3 * p] = color.red; row[3 * p + 1] = color.green; row[3 * p + 2] = color.blue;
            } else if (format == PixelFormat::gray8) row[p] = color.red;
            else if (color.red >= 128) row[p / 8] |= static_cast<unsigned char>(0x80U >> (p % 8));
        }
        sink(d.x, y, {d.width, 1, row.size(), format, row.data()});
    }
}
double constellation_scale(const Constellation& data) {
    double scale = 0;
    for (auto point : data.points) if (std::isfinite(std::abs(point))) scale = std::max(scale, std::abs(point));
    if (scale == 0) scale = 1;
    if (data.symbols && scale < std::numeric_limits<double>::max() / 2) scale = std::max(1., std::ceil(scale * 2) / 2);
    return scale;
}

bool device_metric(ResourceMetric metric) { return metric==ResourceMetric::gpu || metric==ResourceMetric::vram; }

const GpuUsage* gpu_usage(const ResourceSample& sample, GpuVendor vendor, unsigned index) {
    const auto found=std::find_if(sample.gpus.begin(),sample.gpus.end(),[vendor,index](const auto& gpu){
        return gpu.vendor==vendor && gpu.index==index;
    });
    return found==sample.gpus.end()?nullptr:&*found;
}

std::optional<double> resource_percent(ResourceMetric metric, const ResourceSample& sample,
        GpuVendor vendor, unsigned index) {
    if(metric==ResourceMetric::cpu) return sample.cpu_busy_percent;
    const auto* gpu=device_metric(metric)?gpu_usage(sample,vendor,index):nullptr;
    if(metric==ResourceMetric::gpu) {
        if(gpu && gpu->busy_percent) return *gpu->busy_percent;
        return {};
    }
    const auto memory=metric==ResourceMetric::ram?sample.ram:gpu?gpu->vram:std::nullopt;
    if(memory && memory->capacity_bytes) return (100.*memory->used_bytes)/memory->capacity_bytes;
    return {};
}

void memory_caption(std::ostringstream& out, const execution::MemoryUsage& memory) {
    constexpr double gib=1024.*1024*1024;
    out<<std::fixed<<std::setprecision(1)<<memory.used_bytes/gib<<"/"<<memory.capacity_bytes/gib<<" GiB";
}

std::string resource_caption(const ResourceChart& chart) {
    if(!chart.history || chart.history->samples.empty()) return "Awaiting compute-host samples";
    const auto& latest=chart.history->samples.back();
    std::ostringstream out;
    if(chart.metric==ResourceMetric::cpu) {
        if(!latest.cpu_capacity) out<<"CPU utilization unavailable";
        else {
            out<<std::fixed;
            if(latest.cpu_busy_percent) out<<std::setprecision(1)<<*latest.cpu_busy_percent<<"% of ";
            const auto cores=*latest.cpu_capacity;
            const bool quota_limited=latest.cpu_cgroup_quota && *latest.cpu_cgroup_quota==cores;
            out<<std::setprecision(2)<<cores<<(quota_limited?" quota cores":" effective cores");
            if(latest.cpu_affinity_threads && *latest.cpu_affinity_threads!=cores)
                out<<" · "<<*latest.cpu_affinity_threads<<" affinity CPUs";
        }
        if(chart.receiver_workers) out<<" · "<<chart.receiver_workers<<" receiver workers max";
    } else if(chart.metric==ResourceMetric::ram) {
        if(!latest.ram) return "RAM usage unavailable";
        memory_caption(out,*latest.ram);
        out<<(latest.ram->limited_group?" · container allocation":" · system RAM");
    } else {
        if(latest.gpus.empty())
            return chart.metric==ResourceMetric::gpu?"GPU utilization unavailable":"VRAM usage unavailable";
        bool first=true;
        for(const auto& gpu:latest.gpus) {
            if(!first) out<<" · ";
            first=false;
            out<<(gpu.vendor==GpuVendor::nvidia?"NVIDIA GPU ":"AMD GPU ")<<gpu.index;
            if(gpu.vendor==GpuVendor::nvidia && chart.active_gpu && gpu.uuid==chart.active_gpu) out<<" (receiver)";
            out<<" ";
            if(chart.metric==ResourceMetric::gpu && gpu.busy_percent) out<<*gpu.busy_percent<<"%";
            else if(chart.metric==ResourceMetric::vram && gpu.vram) memory_caption(out,*gpu.vram);
            else out<<"unavailable";
        }
    }
    return out.str();
}

const GpuUsage* activity_gpu_usage(const ResourceActivity& chart, const ResourceSample& sample) {
    if(!chart.active_gpu) {
        const GpuUsage* busiest=nullptr;
        for(const auto& gpu:sample.gpus) {
            if(gpu.busy_percent&&(!busiest||*gpu.busy_percent>*busiest->busy_percent))
                busiest=&gpu;
        }
        return busiest;
    }
    const auto& active=*chart.active_gpu;
    const auto unique_match=[&](auto matches) -> const GpuUsage* {
        const GpuUsage* found=nullptr;
        for(const auto& gpu:sample.gpus) {
            if(!matches(gpu))continue;
            if(found)return nullptr;
            found=&gpu;
        }
        return found;
    };
    if(active.uuid) {
        if(const auto* gpu=unique_match([&](const auto& entry){return entry.uuid==active.uuid;})) {
            if(active.pci_address && gpu->pci_address && active.pci_address!=gpu->pci_address)return nullptr;
            return gpu;
        }
    }
    // Driver APIs can expose a different UUID or none at all. A unique
    // physical PCI address still identifies the measured adapter.
    if(active.pci_address)
        return unique_match([&](const auto& entry){return entry.pci_address==active.pci_address;});
    return nullptr;
}

std::optional<double> activity_gpu_percent(const ResourceActivity& chart, const ResourceSample& sample) {
    if(!chart.mean_gpu) {
        if(const auto* gpu=activity_gpu_usage(chart,sample);gpu&&gpu->busy_percent)return *gpu->busy_percent;
        return {};
    }
    double total=0.;
    unsigned reporting=0;
    for(const auto& gpu:sample.gpus)if(gpu.busy_percent) {
        total+=*gpu.busy_percent;
        ++reporting;
    }
    if(reporting)return total/reporting;
    return {};
}

// Compact 5x7 glyphs keep the activity identity and count inside the plot
// itself, including on monochrome displays with the caption row hidden.
std::array<unsigned char,7> activity_glyph(char ch) {
    switch(ch) {
    case 'C':return {14,17,16,16,16,17,14}; case 'P':return {30,17,17,30,16,16,16};
    case 'U':return {17,17,17,17,17,17,14}; case 'G':return {14,17,16,23,17,17,15};
    case '0':return {14,17,17,17,17,17,14}; case '1':return {4,12,4,4,4,4,14};
    case '2':return {14,17,1,2,4,8,31}; case '3':return {30,1,1,14,1,1,30};
    case '4':return {2,6,10,18,31,2,2}; case '5':return {31,16,16,30,1,1,30};
    case '6':return {14,16,16,30,17,17,14}; case '7':return {31,1,2,4,8,8,8};
    case '8':return {14,17,17,14,17,17,14}; case '9':return {14,17,17,15,1,1,14};
    case 'N':return {17,25,21,19,17,17,17}; case 'A':return {14,17,17,31,17,17,17};
    case 'J':return {7,2,2,2,18,18,12}; case 'K':return {17,18,20,24,20,18,17};
    case 'M':return {17,27,21,21,17,17,17}; case '.':return {0,0,0,0,0,12,12};
    case '/':return {1,1,2,4,8,16,16};
    default:return {};
    }
}

bool activity_label_pixel(std::string_view label,unsigned x,unsigned y) {
    if(y<1 || y>7)return false;
    unsigned left=1;
    for(const auto ch:label) {
        const auto glyph=activity_glyph(ch);
        if(x>=left && x<left+5 && (glyph[y-1]&(16U>>(x-left))))return true;
        left+=6;
    }
    return false;
}

}
struct PlotSnapshot::Data {
    std::variant<std::monostate, Waveform, Constellation, Waterfall, SpectrumDetail, Qr, Codeword, PatternEvidence, ResourceChart, ResourceActivity> value;
    template<class Value> explicit Data(Value value_) : value(std::move(value_)) {}
};
PlotSnapshot::PlotSnapshot() : data_(std::make_shared<Data>(std::monostate{})) {}
PlotSnapshot::PlotSnapshot(std::shared_ptr<const Data> data) : data_(std::move(data)) {}
PlotSnapshot::operator BitmapSource() const {
    PixelRect minimum;
    auto sampling = BitmapSampling::continuous;
    if (const auto* qr = std::get_if<Qr>(&data_->value)) {
        sampling = BitmapSampling::discrete;
        if (qr->code && qr->brightness != QrBrightness::off)
            minimum.width = minimum.height = static_cast<unsigned>(qr->code->size() + 8);
    }
    return BitmapSource([snapshot=*this](const BitmapRequest& request,const BitmapSink& sink,bool color) {
        snapshot.paint(request,sink,color);
    }, sampling, minimum);
}
PlotSnapshot PlotSnapshot::waveform(std::vector<float> samples, modem::Config config, double zoom) {
    if (!(zoom > 0) || !std::isfinite(zoom)) throw Error("invalid waveform zoom");
    return PlotSnapshot(std::make_shared<Data>(Waveform{std::move(samples), config, zoom}));
}
PlotSnapshot PlotSnapshot::oscilloscope(std::vector<float> samples,std::uint32_t rate,double zoom,bool fit_capture) {
    (void)oscilloscope_extent(rate,zoom);
    modem::Config config;config.sample_rate=rate;
    return PlotSnapshot(std::make_shared<Data>(Waveform{std::move(samples),config,zoom,true,fit_capture}));
}
PlotSnapshot PlotSnapshot::constellation(std::vector<std::complex<double>> points, bool symbols) {
    return PlotSnapshot(std::make_shared<Data>(Constellation{std::move(points), symbols}));
}
PlotSnapshot PlotSnapshot::waterfall(SpectrumHistory history, bool overview) {
    return waterfall_shared(std::make_shared<const SpectrumHistory>(std::move(history)),overview);
}
PlotSnapshot PlotSnapshot::waterfall_shared(std::shared_ptr<const SpectrumHistory> history,bool overview) {
    if(!history)throw Error("missing waterfall history");
    return PlotSnapshot(std::make_shared<Data>(Waterfall{std::move(history),overview,0,0}));
}
PlotSnapshot PlotSnapshot::waterfall_timeline_shared(std::shared_ptr<const SpectrumHistory> history,
    std::size_t timeline_rows,std::size_t first_timeline_row) {
    if(!history)throw Error("missing modeled waterfall history");
    if(!timeline_rows || first_timeline_row>timeline_rows)throw Error("invalid modeled waterfall time extent");
    return PlotSnapshot(std::make_shared<Data>(Waterfall{std::move(history),true,timeline_rows,first_timeline_row}));
}
PlotSnapshot PlotSnapshot::waterfall_detail(std::shared_ptr<const SpectrumHistory> history,
    std::optional<std::pair<double,double>> band,std::string band_label,std::optional<double> fixed_modeled_seconds) {
    if(!history)throw Error("missing detailed waterfall history");
    if(band && (!std::isfinite(band->first) || !std::isfinite(band->second) || band->first>band->second))
        throw Error("invalid searched spectrum band");
    if(fixed_modeled_seconds && (!std::isfinite(*fixed_modeled_seconds) || !(*fixed_modeled_seconds>0)))
        throw Error("invalid modeled spectrum time window");
    return PlotSnapshot(std::make_shared<Data>(SpectrumDetail{std::move(history),band,std::move(band_label),fixed_modeled_seconds}));
}
PlotSnapshot PlotSnapshot::qr(std::optional<QrCode> code, QrBrightness brightness) {
    return PlotSnapshot(std::make_shared<Data>(Qr{std::move(code), brightness}));
}
PlotSnapshot PlotSnapshot::codeword(std::size_t data, std::size_t parity) {
    return PlotSnapshot(std::make_shared<Data>(Codeword{data, parity}));
}
PlotSnapshot PlotSnapshot::pattern_evidence(std::vector<PatternEvidencePoint> points) {
    if(points.size()>pattern_evidence_capacity)
        points.erase(points.begin(),points.end()-static_cast<std::ptrdiff_t>(pattern_evidence_capacity));
    for(std::size_t i=0;i<points.size();++i) {
        auto& point=points[i];
        if(i && point.slot<=points[i-1].slot)throw Error("pattern evidence slots must increase");
        if(!point.bit_log_e || !std::isfinite((*point.bit_log_e)[0]) || !std::isfinite((*point.bit_log_e)[1]) ||
           !point.operational_log_e || !std::isfinite(*point.operational_log_e) ||
           !point.operational_threshold || !std::isfinite(*point.operational_threshold)) {
            point.bit_log_e.reset();point.operational_log_e.reset();point.operational_threshold.reset();
            point.browser_admitted.reset();
        }
        if(!point.quiet_energy || !std::isfinite(*point.quiet_energy) || *point.quiet_energy<0 ||
           !point.quiet_threshold || !std::isfinite(*point.quiet_threshold) || *point.quiet_threshold<=0) {
            point.quiet_energy.reset();point.quiet_threshold.reset();
        }
    }
    return PlotSnapshot(std::make_shared<Data>(PatternEvidence{std::move(points)}));
}

PlotSnapshot PlotSnapshot::resource_history(ResourceMetric metric, std::shared_ptr<const ResourceHistory> history,
        std::optional<std::array<std::uint8_t,16>> active_gpu, unsigned receiver_workers) {
    return PlotSnapshot(std::make_shared<Data>(ResourceChart{metric,std::move(history),active_gpu,receiver_workers}));
}
PlotSnapshot PlotSnapshot::resource_activity(ResourceMetric metric,std::shared_ptr<const ResourceHistory> history,
        std::optional<GpuIdentity> active_gpu,std::uint64_t recent_work,bool rolling_cells,bool mean_gpu) {
    return PlotSnapshot(std::make_shared<Data>(ResourceActivity{
        metric,std::move(history),active_gpu,recent_work,rolling_cells,mean_gpu}));
}

void PlotSnapshot::paint(const BitmapRequest& request, const BitmapSink& sink, bool color_enabled) const {
    const auto& d = request.damage;
    if (d.x > request.width || d.y > request.height || d.width > request.width - d.x || d.height > request.height - d.y)
        throw Error("bitmap damage is outside its sample grid");
    if (!(request.sample_aspect_ratio > 0) || !std::isfinite(request.sample_aspect_ratio))
        throw Error("invalid bitmap sample aspect ratio");
    if (request.width > INT_MAX / 4 || request.height > INT_MAX / 4) throw Error("bitmap dimensions exceed raster range");
    if (!d.width || !d.height) return;
    const bool color = color_enabled && request.supports_rgb24 && !request.monochrome;
    const int width = static_cast<int>(request.width), height = static_cast<int>(request.height);
    const auto reference = [&](unsigned x, unsigned y) {
        return gray(request.monochrome ? ((x + y) % 3 == 0 ? 255 : 0) : theme::grid);
    };
    std::visit([&](const auto& data) {
        using Type = std::decay_t<decltype(data)>;
        if constexpr (std::is_same_v<Type, Waveform>) {
            // Store only two bounds per display column, independent of height.
            // The raw overview keeps both extrema, while a sparse view uses the
            // same measured-sample sinc reconstruction as the FLTK frontend.
            std::vector<std::pair<int, int>> spans(request.width, {height, -1});
            const auto add = [&](int x, int y) {
                if (x < 0 || x >= width || y < 0 || y >= height) return;
                auto& span = spans[static_cast<std::size_t>(x)];
                span.first = std::min(span.first, y); span.second = std::max(span.second, y);
            };
            const auto line = [&](int x0, int y0, int x1, int y1) {
                const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
                const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
                int error = dx + dy;
                for (;;) {
                    add(x0, y0);
                    if (x0 == x1 && y0 == y1) break;
                    const auto twice = 2 * error;
                    if (twice >= dy) { error += dy; x0 += sx; }
                    if (twice <= dx) { error += dx; y0 += sy; }
                }
            };
            if (!data.samples.empty()) {
                const auto window=waveform_view(data);
                const auto view=window.samples;
                // Only live capture keeps unobserved time on its fixed axis.
                const auto draw_width=window.columns(request.width);
                const auto left=static_cast<int>(request.width-draw_width);
                const auto first = static_cast<std::size_t>(view.data() - data.samples.data());
                const auto trace = waveform_reconstruction(data.samples, first, view.size(), draw_width);
                double scale = 1e-12;
                const auto levels=data.environment?view:std::span<const float>(data.samples);
                for (auto value : levels) if (std::isfinite(value)) scale = std::max(scale, std::abs(static_cast<double>(value)));
                for (auto value : trace) if (std::isfinite(value)) scale = std::max(scale, std::abs(value));
                const auto screen_y = [&](double value) {
                    return static_cast<int>(std::lround(height * .5 - value / scale * height * .43));
                };
                if (view.size() <= draw_width) {
                    const auto vertices = trace.empty() ? view.size() : trace.size();
                    int previous_x = 0, previous_y = 0; bool previous_valid = false;
                    for (std::size_t i = 0; i < vertices; ++i) {
                        const auto value = trace.empty() ? view[i] : trace[i];
                        if (!std::isfinite(value)) { previous_valid = false; continue; }
                        const auto px = left+static_cast<int>(static_cast<double>(i) * (draw_width - 1) / static_cast<double>(std::max<std::size_t>(1, vertices - 1)));
                        const auto py = screen_y(value);
                        if (previous_valid) line(previous_x, previous_y, px, py); else add(px, py);
                        previous_x = px; previous_y = py; previous_valid = true;
                    }
                    if (view.size() * 4 < draw_width) for (std::size_t i = 0; i < view.size(); ++i) {
                        if (!std::isfinite(view[i])) continue;
                        const auto px = left+static_cast<int>(static_cast<double>(i) * (draw_width - 1) / static_cast<double>(std::max<std::size_t>(1, view.size() - 1)));
                        const auto py = screen_y(view[i]);
                        add(px - 1, py - 1); add(px - 1, py); add(px, py - 1); add(px, py);
                    }
                } else {
                    const auto columns = waveform_columns(view, draw_width);
                    for (std::size_t i = 0; i < columns.size(); ++i) {
                        const auto px = left+static_cast<int>(i);
                        if (std::isfinite(columns[i].low) && std::isfinite(columns[i].high))
                            line(px, screen_y(columns[i].low), px, screen_y(columns[i].high));
                        if (i && std::isfinite(columns[i-1].last) && std::isfinite(columns[i].first))
                            line(px-1, screen_y(columns[i-1].last), px, screen_y(columns[i].first));
                    }
                }
            }
            rows(request, sink, color, [&](unsigned x, unsigned y) {
                const auto& span = spans[x];
                if (static_cast<int>(y) >= span.first && static_cast<int>(y) <= span.second)
                    return color ? theme::data_tint : gray(255);
                return y == request.height / 2 ? reference(x, y) : gray(0);
            });
        } else if constexpr (std::is_same_v<Type, Constellation>) {
            const auto scale = constellation_scale(data);
            const double cx = width / 2, cy = height / 2;
            const auto rx = std::min(width * .43, height * .43 / request.sample_aspect_ratio);
            const auto ry = std::min(height * .43, width * .43 * request.sample_aspect_ratio);
            // Sparse measured point storage scales with data, never frame area.
            std::vector<std::pair<int, int>> points;
            for (const auto point : data.points) {
                if (!std::isfinite(std::abs(point))) continue;
                const auto x = static_cast<int>(std::lround(cx + point.real() / scale * rx));
                const auto y = static_cast<int>(std::lround(cy - point.imag() / scale * ry));
                for (int dy : {-1, 0}) for (int dx : {-1, 0}) points.emplace_back(y + dy, x + dx);
            }
            std::sort(points.begin(), points.end());
            auto next_point = points.end();
            auto current_row = std::numeric_limits<unsigned>::max();
            rows(request, sink, color, [&](unsigned x, unsigned y) {
                if (current_row != y) {
                    current_row = y;
                    next_point = std::lower_bound(points.begin(), points.end(), std::pair{static_cast<int>(y), static_cast<int>(x)});
                }
                const auto position = std::pair{static_cast<int>(y), static_cast<int>(x)};
                if (next_point != points.end() && *next_point == position) {
                    do { ++next_point; } while (next_point != points.end() && *next_point == position);
                    return color ? theme::data_tint : gray(255);
                }
                if (x == request.width / 2 || y == request.height / 2) return reference(x, y);
                if (!(rx > 0) || !(ry > 0)) return gray(0);
                const auto dx = (x - cx) / rx, dy = (y - cy) / ry;
                const auto radius = std::sqrt(dx * dx + dy * dy);
                const auto tolerance = .6 / std::max(rx, ry);
                if (std::abs(radius - .5) <= tolerance || std::abs(radius - 1) <= tolerance) return reference(x, y);
                return gray(0);
            });
        } else if constexpr (std::is_same_v<Type, Waterfall>) {
            const auto& history = data.history->rows();
            // Keep the recent one-row-per-pixel view in short plots. Beyond
            // retention capacity, scale that same time window to the available
            // height instead of leaving history in a fixed strip at the bottom.
            // Missing startup history stays blank at the top at the same scale.
            const auto visible_rows = std::min<std::size_t>(request.height, SpectrumHistory::capacity);
            rows(request, sink, color, [&](unsigned x, unsigned y) {
                if(data.timeline_rows) {
                    const auto begin=static_cast<std::size_t>(y)*data.timeline_rows/request.height;
                    const auto end=std::min(data.timeline_rows,std::max(begin+1,
                        static_cast<std::size_t>(y+1)*data.timeline_rows/request.height));
                    double peak=-std::numeric_limits<double>::infinity();
                    for(auto timeline_row=begin;timeline_row<end;++timeline_row) {
                        if(timeline_row<data.first_timeline_row)continue;
                        const auto source=timeline_row-data.first_timeline_row;
                        if(source>=history.size())continue;
                        const auto& row=history[source];
                        const auto first=static_cast<std::size_t>(x)*row.size()/request.width;
                        const auto last=std::max(first+1,static_cast<std::size_t>(x+1)*row.size()/request.width);
                        peak=std::max(peak,*std::max_element(row.begin()+static_cast<std::ptrdiff_t>(first),
                            row.begin()+static_cast<std::ptrdiff_t>(last)));
                    }
                    if(!std::isfinite(peak))return gray(0);
                    const auto intensity=static_cast<unsigned char>(data.history->intensity(peak)*255);
                    return color?theme::waterfall_palette[intensity]:gray(intensity);
                }
                if(request.fit_content) {
                    if(history.empty())return gray(0);
                    const auto begin=static_cast<std::size_t>(y)*history.size()/request.height;
                    const auto end=std::min(history.size(),std::max(begin+1,static_cast<std::size_t>(y+1)*history.size()/request.height));
                    double peak=-std::numeric_limits<double>::infinity();
                    for(auto source=begin;source<end;++source) {
                        const auto& row=history[source];
                        const auto first=static_cast<std::size_t>(x)*row.size()/request.width;
                        const auto last=std::min(row.size(),std::max(first+1,static_cast<std::size_t>(x+1)*row.size()/request.width));
                        peak=std::max(peak,*std::max_element(row.begin()+static_cast<std::ptrdiff_t>(first),row.begin()+static_cast<std::ptrdiff_t>(last)));
                    }
                    const auto intensity=static_cast<unsigned char>(data.history->intensity(peak)*255);
                    return color?theme::waterfall_palette[intensity]:gray(intensity);
                }
                const auto source = data.overview ? static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) * history.size() / request.height) :
                    static_cast<std::ptrdiff_t>(history.size()) - static_cast<std::ptrdiff_t>(visible_rows) +
                    static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) * visible_rows / request.height);
                if (source < 0 || static_cast<std::size_t>(source) >= history.size()) return gray(0);
                const auto& row = history[static_cast<std::size_t>(source)];
                const auto first = static_cast<std::size_t>(x) * row.size() / request.width;
                const auto last = std::max(first + 1, static_cast<std::size_t>(x + 1) * row.size() / request.width);
                const auto peak = *std::max_element(row.begin() + static_cast<std::ptrdiff_t>(first), row.begin() + static_cast<std::ptrdiff_t>(last));
                const auto intensity = static_cast<unsigned char>(data.history->intensity(peak) * 255);
                return color ? theme::waterfall_palette[intensity] : gray(intensity);
            });
        } else if constexpr (std::is_same_v<Type, SpectrumDetail>) {
            const auto& history=data.history->detail_rows();
            const auto [low,high]=detail_band(data);
            const auto visible_rows=std::min<std::size_t>(request.height,SpectrumHistory::capacity);
            const bool panels=request.width<64;
            const auto columns=std::max(1U,request.width/2);
            rows(request,sink,color,[&](unsigned x,unsigned y) {
                if(history.empty() || !(high>low) || !(data.history->max_hz()>0))return gray(0);
                const auto source=data.fixed_modeled_seconds?
                    static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y)*history.size()/request.height):
                    static_cast<std::ptrdiff_t>(history.size())-static_cast<std::ptrdiff_t>(visible_rows)+
                    static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y)*visible_rows/request.height);
                if(source<0 || static_cast<std::size_t>(source)>=history.size())return gray(0);
                const auto& row=history[static_cast<std::size_t>(source)];
                if(row.db.empty())return gray(0);
                const bool phase=panels?x>=columns:x%2!=0;
                const auto column=std::min(columns-1,panels?(phase?x-columns:x):x/2);
                const auto coordinate=[&](double hz) {return hz/data.history->max_hz()*(row.db.size()-1);};
                const auto begin=std::min(row.db.size()-1,static_cast<std::size_t>(std::llround(coordinate(low))));
                const auto end=std::min(row.db.size(),static_cast<std::size_t>(std::llround(coordinate(high)))+1);
                // Partition the retained indices exactly. Downsampling never
                // repeats a peak in the adjacent bucket; upsampling repeats a
                // bin explicitly without implying finer frequency resolution.
                const auto first=begin+static_cast<std::size_t>(column)*(end-begin)/columns;
                const auto last=std::min(end,std::max(first+1,begin+static_cast<std::size_t>(column+1)*(end-begin)/columns));
                const auto best=static_cast<std::size_t>(std::max_element(row.db.begin()+static_cast<std::ptrdiff_t>(first),
                    row.db.begin()+static_cast<std::ptrdiff_t>(last))-row.db.begin());
                const auto level=data.history->intensity(row.db[best]);
                if(phase) {
                    const auto degrees=row.phase_degrees[best];
                    if(!std::isfinite(degrees) || level<=0)return gray(0);
                    // Hue carries phase; shared amplitude brightness prevents
                    // quiet, arbitrary noise phase from looking like a peak.
                    if(color) {
                        const auto hue=phase_color(degrees);
                        return Rgb{static_cast<unsigned char>(std::lround(hue.red*level)),
                            static_cast<unsigned char>(std::lround(hue.green*level)),
                            static_cast<unsigned char>(std::lround(hue.blue*level))};
                    }
                    const auto phase_level=std::clamp((degrees+180.)/360.,0.,1.)*254+1;
                    return gray(static_cast<unsigned char>(std::max(1L,std::lround(phase_level*level))));
                }
                const auto intensity=static_cast<unsigned char>(level*255);
                return color?theme::waterfall_palette[intensity]:gray(intensity);
            });
        } else if constexpr (std::is_same_v<Type, Qr>) {
            const unsigned char level = request.monochrome || data.brightness == QrBrightness::normal ? 255 : data.brightness == QrBrightness::dim ? 64 :
                data.brightness == QrBrightness::dark ? 32 : 0;
            const bool red = color && data.brightness != QrBrightness::normal;
            const auto background = red ? Rgb{level, 0, 0} : gray(level);
            const int size = data.code ? data.code->size() + 8 : 0;
            // Never shrink modules below one sample or crop the quiet zone.
            // A too-small view remains background until a suitable size exists.
            const auto aspect = static_cast<long double>(request.sample_aspect_ratio);
            int pitch_x=0, pitch_y=0;
            if(size && aspect>=1) {
                pitch_x=static_cast<int>(std::min<long double>(width / size, height / size / aspect));
                pitch_y=static_cast<int>(std::min<long double>(height / size, std::round(pitch_x * aspect)));
            } else if(size) {
                pitch_y=static_cast<int>(std::min<long double>(height / size, width / size * aspect));
                pitch_x=static_cast<int>(std::min<long double>(width / size, std::round(pitch_y / aspect)));
            }
            const int left = (width - pitch_x * size) / 2 + 4 * pitch_x;
            const int top = (height - pitch_y * size) / 2 + 4 * pitch_y;
            rows(request, sink, red, [&](unsigned x, unsigned y) {
                if (data.brightness == QrBrightness::off) return gray(0);
                if (pitch_x && pitch_y && data.code && static_cast<int>(x) >= left && static_cast<int>(y) >= top) {
                    const auto col = (static_cast<int>(x) - left) / pitch_x, row = (static_cast<int>(y) - top) / pitch_y;
                    if (col < data.code->size() && row < data.code->size() && data.code->dark(col, row)) return gray(0);
                }
                return background;
            });
        } else if constexpr (std::is_same_v<Type, PatternEvidence>) {
            if(data.points.empty()) {
                rows(request,sink,false,[](unsigned,unsigned){return gray(0);});return;
            }
            // Five bounded column envelopes preserve every retained observation
            // when a narrow view pools several slots into one display column.
            // Separate series avoid mixing DATA evidence with quiet energy.
            using Span=std::pair<int,int>;
            std::array<std::vector<Span>,5> traces;
            for(auto& trace:traces)trace.assign(request.width,{height,-1});
            // Strong signals can span many orders of magnitude in log E.
            // Compress each measured value on the same monotone signed axis
            // so quiet evidence and the operational threshold remain visible.
            const auto evidence_coordinate=[](double value) {
                return std::copysign(std::log1p(std::abs(value)),value);
            };
            double lower=0,upper=0;
            bool have_evidence=false,have_quiet=false;
            for(const auto& point:data.points) {
                if(point.bit_log_e) {
                    for(const auto value:{(*point.bit_log_e)[0],(*point.bit_log_e)[1],
                                          *point.operational_log_e,*point.operational_threshold}) {
                        const auto coord=evidence_coordinate(value);
                        lower=std::min(lower,coord);
                        upper=std::max(upper,coord);
                    }
                    have_evidence=true;
                }
                have_quiet|=point.quiet_energy.has_value();
            }
            if(!(upper>lower)) {lower=-1;upper=1;}
            const auto top_stop=std::max(0,height*3/4-2);
            const auto inset=top_stop>4?1:0;
            const auto quiet_top=std::min(height-1,top_stop+3);
            const auto quiet_stop=height-1;
            const auto browser_pass_y=height>4?std::min(height-1,top_stop+1):height/2;
            const auto browser_reject_y=height>4?std::min(height-1,top_stop+2):height/2;
            const auto evidence_y=[&](double value) {
                const auto fraction=std::clamp((evidence_coordinate(value)-lower)/(upper-lower),0.,1.);
                return inset+static_cast<int>(std::llround((1-fraction)*(top_stop-2*inset)));
            };
            const auto quiet_y=[&](long double ratio) {
                const auto fraction=std::clamp(ratio/2,0.L,1.L);
                return quiet_top+static_cast<int>(std::llround((1-fraction)*(quiet_stop-quiet_top)));
            };
            const auto span=data.points.back().slot-data.points.front().slot;
            const auto position=[&](const PatternEvidencePoint& point) {
                return span?static_cast<int>((static_cast<long double>(point.slot-data.points.front().slot)*(width-1))/span):width-1;
            };
            std::vector<unsigned char> browser_pass(width),browser_reject(width);
            for(const auto& point:data.points)if(point.browser_admitted) {
                auto& marker=*point.browser_admitted?browser_pass:browser_reject;
                marker[static_cast<std::size_t>(position(point))]=1;
            }
            const auto add=[&](std::size_t series,int x,int y) {
                if(x<0 || x>=width || y<0 || y>=height)return;
                auto& column=traces[series][static_cast<std::size_t>(x)];
                column.first=std::min(column.first,y);column.second=std::max(column.second,y);
            };
            const auto line=[&](std::size_t series,int x0,int y0,int x1,int y1) {
                const int dx=std::abs(x1-x0),sx=x0<x1?1:-1,dy=-std::abs(y1-y0),sy=y0<y1?1:-1;
                int error=dx+dy;
                for(;;) {
                    add(series,x0,y0);if(x0==x1 && y0==y1)break;
                    const auto twice=2*error;
                    if(twice>=dy) {error+=dy;x0+=sx;}
                    if(twice<=dx) {error+=dx;y0+=sy;}
                }
            };
            std::array<std::optional<std::pair<int,int>>,5> previous;
            std::uint64_t previous_slot=0;
            for(std::size_t i=0;i<data.points.size();++i) {
                const auto& point=data.points[i];const auto x=position(point);
                if(i && (previous_slot==std::numeric_limits<std::uint64_t>::max() || point.slot!=previous_slot+1))
                    previous={};
                std::array<std::optional<int>,5> ys;
                if(point.bit_log_e) {
                    ys[0]=evidence_y((*point.bit_log_e)[0]);ys[1]=evidence_y((*point.bit_log_e)[1]);
                    ys[2]=evidence_y(*point.operational_log_e);ys[3]=evidence_y(*point.operational_threshold);
                }
                if(point.quiet_energy)ys[4]=quiet_y(static_cast<long double>(*point.quiet_energy)/ *point.quiet_threshold);
                for(std::size_t series=0;series<ys.size();++series) {
                    if(!ys[series]) {previous[series].reset();continue;}
                    if(previous[series])line(series,previous[series]->first,previous[series]->second,x,*ys[series]);
                    else add(series,x,*ys[series]);
                    // Measured slots remain visible on an expanded graph.
                    add(series,x-1,*ys[series]);add(series,x,*ys[series]-1);
                    previous[series]=std::pair{x,*ys[series]};
                }
                previous_slot=point.slot;
            }
            const auto hits=[&](std::size_t series,unsigned x,unsigned y) {
                const auto column=traces[series][x];
                return static_cast<int>(y)>=column.first && static_cast<int>(y)<=column.second;
            };
            rows(request,sink,color,[&](unsigned x,unsigned y) {
                if(hits(2,x,y))return theme::text_rgb(color,theme::accent);
                if(hits(0,x,y))return theme::data_rgb(color,theme::accent);
                if(hits(1,x,y))return theme::comparison_rgb(color);
                if(hits(3,x,y) && x%6<3)return color?theme::caution_tint:gray(theme::muted);
                if(hits(4,x,y))return color?theme::positive_tint:gray(theme::accent);
                if(browser_pass[x] && static_cast<int>(y)==browser_pass_y)
                    return color?theme::positive_tint:gray(255);
                if(browser_reject[x] && static_cast<int>(y)==browser_reject_y)
                    return color?theme::negative_tint:gray(255);
                if((have_evidence && static_cast<int>(y)==evidence_y(0)) ||
                   (have_quiet && static_cast<int>(y)==quiet_y(1)))return reference(x,y);
                return gray(0);
            });
        } else if constexpr (std::is_same_v<Type, ResourceActivity>) {
            const bool cpu=data.metric==ResourceMetric::cpu;
            std::string label=cpu?"CPU ":"GPU ";
            const auto scale=data.recent_work>=1'000'000?1'000'000U:data.recent_work>=10'000?1'000U:1U;
            label+=std::to_string(data.recent_work/scale);
            if(scale>1) {
                const auto tenth=data.recent_work%scale/(scale/10);
                if(tenth) {
                    label+='.';
                    label+=std::to_string(tenth);
                }
                label+=scale==1'000'000?'M':'K';
            }
            label+=data.rolling_cells?'C':'J';
            std::vector<std::pair<int,int>> trace(width,{height,-1});
            const auto add=[&](int x,int y) {
                if(x<0 || x>=width || y<0 || y>=height)return;
                auto& span=trace[static_cast<std::size_t>(x)];
                span.first=std::min(span.first,y);span.second=std::max(span.second,y);
            };
            std::optional<std::pair<int,int>> previous;
            bool have_reading=false;
            if(data.history&&!data.history->samples.empty()) {
                const auto& samples=data.history->samples;
                // The same telemetry snapshot must paint the same pixels on
                // exposure, partial transfer and assignment-only refreshes.
                const auto newest=samples.back().observed_at;
                for(std::size_t i=0;i<samples.size();++i) {
                    const auto& sample=samples[i];
                    const auto age=std::chrono::duration<double>(newest-sample.observed_at).count();
                    if(age<0 || age>10.) {previous.reset();continue;}
                    const auto value=cpu?sample.cpu_busy_percent:activity_gpu_percent(data,sample);
                    if(!value || !std::isfinite(*value)) {previous.reset();continue;}
                    have_reading=true;
                    const auto x=static_cast<int>(std::lround((10.-age)*std::max(0,width-1)/10.));
                    const int top=std::min(8,height-1);
                    const int span=std::max(1,height-top-1);
                    const auto y=top+static_cast<int>(std::lround((1.-std::clamp(*value/100.,0.,1.))*span));
                    if(previous) {
                        const auto [px,py]=*previous;
                        const auto delta=std::chrono::duration<double>(sample.observed_at-samples[i-1].observed_at).count();
                        if(delta>0 && delta<=1.25) {
                            int cx=px,cy=py;
                            const int dx=std::abs(x-cx),sx=cx<x?1:-1;
                            const int dy=-std::abs(y-cy),sy=cy<y?1:-1;
                            int error=dx+dy;
                            for(;;) {
                                add(cx,cy);
                                if(cx==x && cy==y)break;
                                const auto twice=2*error;
                                if(twice>=dy){error+=dy;cx+=sx;}
                                if(twice<=dx){error+=dx;cy+=sy;}
                            }
                        }
                    }
                    add(x,y);
                    previous=std::pair{x,y};
                }
            }
            // A missing sample makes a gap. Keep the label steady until the
            // entire displayed interval lacks usable telemetry.
            if(!have_reading) label+=" N/A";
            const auto trace_color=color?(cpu?Rgb{91,151,190}:Rgb{171,128,75}):gray(180);
            const auto label_color=color?(cpu?Rgb{155,182,203}:Rgb{192,168,134}):gray(210);
            rows(request,sink,color,[&](unsigned x,unsigned y) {
                if(activity_label_pixel(label,x,y))return label_color;
                const auto [first,last]=trace[x];
                if(static_cast<int>(y)>=first && static_cast<int>(y)<=last)return trace_color;
                if(y>=8 && y<height && ((y==8)||(y+1==height)))return gray(request.monochrome?0:theme::grid/2);
                return gray(request.monochrome?0:theme::surface);
            });
        } else if constexpr (std::is_same_v<Type, ResourceChart>) {
            if(!data.history || data.history->samples.empty()) {
                rows(request,sink,false,[](unsigned,unsigned){return gray(0);});return;
            }
            const auto& samples=data.history->samples;
            const auto& devices=samples.back().gpus;
            const bool gpu=device_metric(data.metric);
            const auto count=gpu?std::min(devices.size(),static_cast<std::size_t>(height)):1;
            // Separate equal-height lanes map top to bottom to the caption's
            // GPU order. Samples stay on a fixed one-minute horizontal scale.
            using Span=std::pair<int,int>;
            std::vector<std::vector<Span>> traces(count,std::vector<Span>(request.width,{height,-1}));
            for(std::size_t lane=0;lane<count;++lane) {
                const int top=static_cast<int>(lane*height/count);
                const int span=static_cast<int>((lane+1)*height/count)-top-1;
                const auto vendor=gpu?devices[lane].vendor:GpuVendor::nvidia;
                const auto index=gpu?devices[lane].index:0;
                auto& trace=traces[lane];
                const auto add=[&](int x,int y) {
                    trace[x].first=std::min(trace[x].first,y);
                    trace[x].second=std::max(trace[x].second,y);
                };
                std::optional<std::pair<int,int>> previous;
                const auto shown=std::min(samples.size(),resource_sample_limit);
                for(std::size_t i=0;i<shown;++i) {
                    const auto value=resource_percent(data.metric,samples[samples.size()-shown+i],vendor,index);
                    if(!value || !std::isfinite(*value)) {previous.reset();continue;}
                    const auto x=static_cast<int>((resource_sample_limit-shown+i)*static_cast<std::uint64_t>(width-1)/
                        (resource_sample_limit-1));
                    const auto y=top+static_cast<int>((1-std::clamp(*value/100.,0.,1.))*span);
                    if(previous) {
                        const auto [from,start]=*previous;
                        const auto distance=x-from;
                        if(distance) for(int step=0;step<distance;++step) {
                            const auto first=start+(y-start)*static_cast<double>(step)/distance;
                            const auto next=start+(y-start)*static_cast<double>(step+1)/distance;
                            add(from+step,static_cast<int>(first));
                            add(from+step,static_cast<int>(next));
                        }
                    }
                    add(x,y);previous=std::pair{x,y};
                }
            }
            rows(request,sink,color,[&](unsigned x,unsigned y) {
                for(std::size_t lane=0;lane<count;++lane) {
                    const auto [first,last]=traces[lane][x];
                    if(static_cast<int>(y)>=first && static_cast<int>(y)<=last)
                        return theme::data_rgb(color,theme::accent);
                    if(lane && y==lane*request.height/count) return reference(x,y);
                    const auto midpoint=(2*lane+1)*request.height/(2*count);
                    if(y==midpoint && x%6<3) return reference(x,y);
                }
                return gray(0);
            });
        } else if constexpr (std::is_same_v<Type, Codeword>) {
            const auto total = static_cast<long double>(data.data) + data.parity;
            const auto split = total ? static_cast<unsigned>(request.width * (static_cast<long double>(data.data) / total)) : request.width;
            rows(request, sink, false, [&](unsigned x, unsigned y) {
                if (x == split && data.parity) return gray(255);
                if (request.monochrome) return gray(x < split ? ((x + y) % 4 == 0 ? 255 : 0) : ((x + y) % 2 == 0 ? 255 : 0));
                return gray(x < split ? theme::surface : theme::grid);
            });
        } else rows(request, sink, false, [](unsigned, unsigned) { return gray(0); });
    }, data_->value);
}

std::string PlotSnapshot::caption(unsigned width) const {
    return std::visit([&](const auto& data) -> std::string {
        using Type = std::decay_t<decltype(data)>;
        std::ostringstream out;
        if constexpr (std::is_same_v<Type, Waveform>) {
            if (data.samples.empty()) return "No waveform samples";
            const auto window=waveform_view(data);
            const auto view=window.samples;
            const auto seconds=static_cast<double>(window.extent-1)/data.config.sample_rate;
            const auto draw_width=window.columns(width);
            const bool reconstructed = view.size() >= 2 && view.size() <= draw_width && view.size() <= 8193;
            out << std::setprecision(3) << seconds * (seconds < .001 ? 1e6 : 1000) << (seconds < .001 ? " us" : " ms")
                << " / " << view.size() << " samples" << (reconstructed ? " / reconstructed" : "");
        } else if constexpr (std::is_same_v<Type, Constellation>) {
            const auto scale = constellation_scale(data);
            out << std::setprecision(2) << scale / 2 << " / " << scale << " amplitude";
            if (width >= 320) out << " / " << data.points.size() << (data.symbols ? " symbols" : " input points");
        } else if constexpr (std::is_same_v<Type, Waterfall>) {
            out << "0.." << data.history->max_hz() << " Hz / ";
            out << data.history->lower_db() << ".." << data.history->upper_db()
                << (data.history->simulation_reference() ? " dB relative to modeled noise" : " dBFS peak");
        } else if constexpr (std::is_same_v<Type, SpectrumDetail>) {
            const auto [low,high]=detail_band(data);
            const auto count=data.history->detail_rows().empty()?0:data.history->detail_rows().back().db.size();
            const auto spacing=count>1?data.history->max_hz()/(count-1):data.history->bin_hz();
            const bool context=data.band && (low!=std::clamp(data.band->first,0.,data.history->max_hz()) ||
                                             high!=std::clamp(data.band->second,0.,data.history->max_hz()));
            out << std::setprecision(6);
            if(data.fixed_modeled_seconds)
                out << "Last " << *data.fixed_modeled_seconds << " modeled s · individual FFTs · unavailable intervals blank\n";
            if(data.band)out << data.label << " " << data.band->first << ".." << data.band->second << " Hz"
                << (context?" + surrounding spectrum; ":"; ");
            out << low << ".." << high << " Hz shown / retained " << spacing << " Hz/bin; ";
            out << data.history->lower_db() << ".." << data.history->upper_db()
                << (data.history->simulation_reference()?" dB relative to modeled noise\n":" dBFS peak\n");
            out << (width<64?"left amplitude, right phase":"paired columns: amplitude left, phase right");
            out << "; wrapped phase -180..180 deg relative to bin rotation; phase brightness follows amplitude; black=unavailable/below display floor, noise phase arbitrary";
            if(!data.band)out << "; search band unavailable: full capture";
            else if(data.band->first<0 || data.band->second>data.history->max_hz())out << "; searched band clipped by capture Nyquist";
            if(context)out << "; context rounded outward to retained FFT grid";
        } else if constexpr (std::is_same_v<Type, Qr>) {
            if (data.brightness == QrBrightness::off) return "QR preview off";
            return data.code ? "QR preview" : "No QR message";
        } else if constexpr (std::is_same_v<Type, PatternEvidence>) {
            if(data.points.empty())return "No scored public slots yet";
            const auto& latest=data.points.back();
            std::size_t browser_admitted=0,browser_rejected=0;
            for(const auto& point:data.points)if(point.browser_admitted) {
                if(*point.browser_admitted)++browser_admitted;
                else ++browser_rejected;
            }
            const auto rated=browser_admitted+browser_rejected;
            if(rated) {
                out << "Browser filter markers · " << browser_admitted << "/" << rated;
                return out.str();
            }
            if(latest.operational_log_e)out << std::setprecision(3) << "log E " << *latest.operational_log_e
                << " / " << *latest.operational_threshold;
            else out << "Latest evidence incomplete";
        } else if constexpr (std::is_same_v<Type, ResourceChart>) return resource_caption(data);
        else if constexpr (std::is_same_v<Type, ResourceActivity>) return {};
        else if constexpr (std::is_same_v<Type, Codeword>) out << data.data << " data / " << data.parity << " parity bytes";
        return out.str();
    }, data_->value);
}
}
