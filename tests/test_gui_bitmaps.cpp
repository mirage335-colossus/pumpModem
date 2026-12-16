#include "../src/gui/plot_render.hpp"
#include "../src/gui/matrix/activity_window.hpp"
#include "../src/gui/theme.hpp"
#include "../src/gui/bitmap_sources.hpp"
#include "../src/gui/control_layout.hpp"
#include "../src/gui/terminal_bitmap.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <thread>

using namespace datapump;
using namespace datapump::gui;
using plots::PlotSnapshot;
namespace {
void check(bool value, const char* message) { if (!value) throw Error(message); }
template<class Operation> void rejected(Operation operation, const char* message) {
    bool caught = false;
    try { operation(); } catch (const std::exception&) { caught = true; }
    check(caught, message);
}
BitmapImage render(const BitmapSource& source, BitmapRequest request, bool color = true) {
    BitmapImage result(request.width, request.height);
    source.paint(request, [&](unsigned x, unsigned y, PixelBlock block) {
        check(block.height == 1, "shared producer must use bounded scanline storage");
        check(block.width == request.damage.width, "row transfer must cover exactly the requested damage");
        result.blit(x, y, block);
    }, color);
    return result;
}
unsigned char red(const BitmapImage& image, unsigned x, unsigned y) {
    return image.pixels()[(static_cast<std::size_t>(y) * image.width() + x) * 3];
}
void resource_charts() {
    constexpr std::uint64_t gib = std::uint64_t{1} << 30;
    const std::array<std::uint8_t,16> active{1};
    auto history=std::make_shared<ResourceHistory>();
    history->samples.push_back({25.,27.2,execution::MemoryUsage{2*gib,4*gib,true},
        {{0,{},0,execution::MemoryUsage{16*gib,32*gib}},{1,active,80,execution::MemoryUsage{24*gib,32*gib}}},
        32,27.2});
    const auto request=full_bitmap_request(120,40);
    const auto cpu=PlotSnapshot::resource_history(ResourceMetric::cpu,history,{},54);
    check(cpu.caption()=="25.0% of 27.20 quota cores · 32 affinity CPUs · 54 receiver workers max",
          "CPU chart confused quota, affinity and software workers");
    auto affinity_only=std::make_shared<ResourceHistory>();
    affinity_only->samples.push_back({0.,4.,{},{},4,8.});
    check(PlotSnapshot::resource_history(ResourceMetric::cpu,affinity_only).caption()=="0.0% of 4.00 effective cores",
          "CPU chart reported a higher quota instead of the limiting affinity");
    const auto ram=PlotSnapshot::resource_history(ResourceMetric::ram,history);
    check(ram.caption().find("2.0/4.0 GiB")!=std::string::npos &&
          ram.caption().find("container allocation")!=std::string::npos,"RAM chart lost its allocation scope");
    const auto gpu=PlotSnapshot::resource_history(ResourceMetric::gpu,history,active);
    check(gpu.caption()=="NVIDIA GPU 0 0% · NVIDIA GPU 1 (receiver) 80%",
          "GPU chart confused idle and selected devices");
    const auto pixels=render(gpu,request,false);
    check(red(pixels,119,19)==theme::accent && red(pixels,119,23)==theme::accent,
          "GPU chart lost measured activity or zero in distinct device lanes");
    const auto vram=PlotSnapshot::resource_history(ResourceMetric::vram,history,active);
    check(vram.caption()=="NVIDIA GPU 0 16.0/32.0 GiB · NVIDIA GPU 1 (receiver) 24.0/32.0 GiB",
          "VRAM chart lost driver used or total bytes");
    check(PlotSnapshot::resource_history(ResourceMetric::gpu,std::make_shared<ResourceHistory>()).caption()
          =="Awaiting compute-host samples","GPU chart fabricated an initial zero sample");

    auto mixed=std::make_shared<ResourceHistory>();
    mixed->samples.push_back({{},{},{},
        {{0,{},35,execution::MemoryUsage{2*gib,4*gib},GpuVendor::nvidia},
         {0,{},70,execution::MemoryUsage{3*gib,8*gib},GpuVendor::amd}}});
    mixed->samples.push_back({{},{},{},
        {{0,{},0,execution::MemoryUsage{2*gib,4*gib},GpuVendor::nvidia},
         {0,{},std::nullopt,std::nullopt,GpuVendor::amd}}});
    const auto mixed_gpu=PlotSnapshot::resource_history(ResourceMetric::gpu,mixed);
    check(mixed_gpu.caption()=="NVIDIA GPU 0 0% · AMD GPU 0 unavailable",
          "GPU chart merged vendor indices or treated missing activity as zero");
    const auto mixed_pixels=render(mixed_gpu,request,false);
    check(red(mixed_pixels,118,25)==theme::accent && red(mixed_pixels,119,19)==theme::accent &&
          red(mixed_pixels,119,39)!=theme::accent,
          "GPU trace joined same-index devices or plotted missing AMD activity");
    auto empty_latest=std::make_shared<ResourceHistory>();
    empty_latest->samples.push_back({{},{},{},{}});
    check(PlotSnapshot::resource_history(ResourceMetric::gpu,empty_latest).caption()
          =="GPU utilization unavailable","GPU chart used a vendor-specific empty caption");
    check(PlotSnapshot::resource_history(ResourceMetric::vram,empty_latest).caption()
          =="VRAM usage unavailable","VRAM chart used a vendor-specific empty caption");
}

void resource_activity_timeline() {
    using namespace std::chrono_literals;
    const auto start=std::chrono::steady_clock::time_point{};
    auto history=std::make_shared<ResourceHistory>();
    for(const auto [time,usage]:std::array<std::pair<std::chrono::milliseconds,std::optional<double>>,6>{{
        {0ms,50.},{9s,50.},{9500ms,{}},{10s,50.},{10500ms,50.},{11s,{}}
    }}) {
        ResourceSample sample;
        sample.observed_at=start+time;
        sample.cpu_busy_percent=usage;
        history->samples.push_back(std::move(sample));
    }
    const auto request=full_bitmap_request(101,26);
    const auto activity=PlotSnapshot::resource_activity(ResourceMetric::cpu,history,{},10,false);
    const auto frame=render(activity,request,false);
    const auto background=red(frame,0,17);
    check(red(frame,80,17)>background && red(frame,92,17)>background,
          "activity plot moved samples away from their captured time anchor");
    check(red(frame,85,17)==background && red(frame,100,17)==background,
          "activity plot filled a missing sample with invented utilization");
    check(red(frame,49,1)==red(frame,0,1),"activity label flashed N/A on a missed latest sample");
    const auto missing=render(PlotSnapshot::resource_activity(ResourceMetric::cpu,{}, {},10,false),request,false);
    check(red(missing,49,1)>red(missing,0,1),"activity label concealed missing telemetry");

    BitmapImage tiled(request.width,request.height);
    for(const unsigned x:{0,51}) {
        auto part=request;
        part.damage={x,0,x?50U:51U,request.height};
        activity.paint(part,[&](unsigned left,unsigned top,PixelBlock row){tiled.blit(left,top,row);},false);
    }
    check(tiled.pixels()==frame.pixels(),"activity plot repainted a tile at a different time");
}

void gpu_activity_uses_selected_device() {
    using namespace std::chrono_literals;
    constexpr execution::PciAddress amd_address{0,7,0,0};
    constexpr execution::PciAddress nvidia_address{0,8,0,0};
    constexpr std::array<std::uint8_t,16> amd_vulkan_uuid{1};
    constexpr std::array<std::uint8_t,16> nvidia_nvml_uuid{2};
    constexpr std::array<std::uint8_t,16> nvidia_vulkan_uuid{3};
    const GpuIdentity active_amd{amd_vulkan_uuid,amd_address};
    const auto history=std::make_shared<ResourceHistory>();
    ResourceSample sample;
    sample.gpus.push_back({0,{},50,{},GpuVendor::amd,amd_address});
    history->samples.push_back(sample);
    sample.observed_at+=500ms;
    history->samples.push_back(sample);

    const auto request=full_bitmap_request(101,26);
    const auto plot=[&](std::shared_ptr<const ResourceHistory> samples,
                        std::optional<GpuIdentity> active = {}, unsigned count = 3, bool mean = false) {
        return render(PlotSnapshot::resource_activity(ResourceMetric::gpu,std::move(samples),active,count,false,mean),request,false);
    };
    const auto idle=plot(history,{},0);
    const auto selected=plot(history,active_amd);
    const auto unavailable=plot({},active_amd);
    const auto background=red(unavailable,100,17);
    check(red(idle,100,17)>background && red(selected,100,17)==red(idle,100,17),
          "The first AMD assignment lost the measured trace because sysfs provides no UUID");
    check(plot(history,GpuIdentity{amd_vulkan_uuid,{}}).pixels()==unavailable.pixels(),
          "An unmatched Vulkan UUID borrowed utilization from the only monitored GPU");
    check(plot(history,GpuIdentity{}).pixels()==unavailable.pixels(),
          "An assigned GPU with unknown identity borrowed another device's utilization");

    auto mixed=std::make_shared<ResourceHistory>(*history);
    for(auto& frame:mixed->samples)
        frame.gpus.push_back({0,nvidia_nvml_uuid,80,{},GpuVendor::nvidia,nvidia_address});
    const auto& devices=mixed->samples.front().gpus;
    matrix::Processing processing;
    processing.projection_vulkan.assignments=3;
    processing.device_uuid=amd_vulkan_uuid;
    processing.device_pci_address=amd_address;
    check(plot(mixed,matrix_ui::processing_gpu(processing,mixed.get())).pixels()==selected.pixels(),
          "Projection-only work followed a busier unrelated GPU");
    processing.simulation_work.emplace();
    auto& simulation=*processing.simulation_work;
    simulation.render_vulkan.assignments=5;
    auto& renderer=simulation.render_adapters.emplace_back();
    renderer.uuid=amd_vulkan_uuid;
    renderer.pci_address=amd_address;
    renderer.render.units=2048;
    processing.projection_vulkan={};
    processing.device_uuid.reset();
    processing.device_pci_address.reset();
    check(plot(mixed,matrix_ui::processing_gpu(processing,mixed.get())).pixels()==selected.pixels(),
          "Renderer-only work followed a busier unrelated GPU");
    check(find_gpu_usage(active_amd,devices)==&devices.front() &&
          find_gpu_usage(GpuIdentity{nvidia_vulkan_uuid,nvidia_address},devices)==&devices.back() &&
          !find_gpu_usage(GpuIdentity{nvidia_nvml_uuid,amd_address},devices) &&
          !find_gpu_usage(GpuIdentity{},devices),
          "GPU identity lookup selected an unmatched or conflicting adapter");
    auto duplicate=devices;
    duplicate.push_back(devices.front());
    check(!find_gpu_usage(active_amd,duplicate),"GPU identity lookup accepted an ambiguous PCI address");
    const auto nvidia=plot(mixed,GpuIdentity{nvidia_vulkan_uuid,nvidia_address});
    check(plot(mixed).pixels()==nvidia.pixels(),
          "Activity without a receiver-selected GPU must show the busiest monitored adapter");
    const auto mean=plot(mixed,{},3,true);
    check(red(mean,100,14)>background && red(mean,100,11)==background && red(mean,100,17)==background,
          "Suite GPU activity did not average both reporting adapters");
    check(plot(mixed,active_amd).pixels()==selected.pixels() &&
          nvidia.pixels()==plot(mixed,GpuIdentity{nvidia_nvml_uuid,{}}).pixels(),
          "PCI fallback did not pick the same adapter as its exact UUID");
    check(red(nvidia,100,11)>red(unavailable,100,11) && red(nvidia,100,17)==background,
          "PCI fallback drew activity from the wrong vendor lane");
    check(plot(mixed,GpuIdentity{nvidia_nvml_uuid,amd_address}).pixels()==unavailable.pixels(),
          "Conflicting UUID and PCI identities produced a trace");

    auto missing=std::make_shared<ResourceHistory>(*mixed);
    sample.observed_at+=500ms;
    sample.gpus.front().busy_percent.reset();
    sample.gpus.push_back({0,nvidia_nvml_uuid,80,{},GpuVendor::nvidia,nvidia_address});
    missing->samples.push_back(sample);
    const auto gap=plot(missing,active_amd);
    check(red(gap,95,17)>background && red(gap,100,17)==background &&
          red(gap,100,11)==red(unavailable,100,11),
          "Temporarily missing AMD telemetry erased history or filled the gap with NVIDIA activity");
    const auto mean_with_gap=plot(missing,{},3,true);
    check(red(mean_with_gap,95,14)>background && red(mean_with_gap,100,11)>background,
          "Suite GPU activity included a missing adapter sample in its average");
    for(auto& frame:mixed->samples)frame.gpus.back().pci_address=amd_address;
    check(plot(mixed,active_amd).pixels()==unavailable.pixels(),
          "Ambiguous PCI identity guessed between multiple monitored devices");
}

void transfer_contract() {
    std::array<unsigned char, 6> packed{0xa5, 0xff, 0x42, 0x5a, 0x7f, 0x24};
    BitmapImage image(14, 4, PixelFormat::gray8);
    image.blit(3, 1, {9, 2, 3, PixelFormat::mono1, packed.data()});
    for (unsigned y = 0; y < 4; ++y) for (unsigned x = 0; x < 14; ++x) {
        const auto value = image.pixels()[y * 14 + x];
        if (y == 0 || y == 3 || x < 3 || x > 11) check(value == 0, "blit changed pixels outside its rectangle");
        else check(value == ((packed[(y-1)*3+(x-3)/8] & (0x80U >> ((x-3)%8))) ? 255 : 0),
                   "Mono1 must be MSB-first and respect row padding");
    }
    const auto copied = image.pixels(); packed.fill(0);
    check(image.pixels() == copied, "blit retained borrowed source storage");
    const std::array<unsigned char, 5> levels{0, 127, 128, 255, 42};
    BitmapImage mono(12, 1, PixelFormat::mono1);
    mono.blit(5, 0, {4, 1, 5, PixelFormat::gray8, levels.data()});
    check(mono.pixels() == std::vector<unsigned char>({1, 128}), "Gray8 threshold or unaligned Mono1 destination is incorrect");
    const std::array<unsigned char, 8> colors{20, 30, 40, 50, 60, 70, 99, 99};
    BitmapImage rgb(2, 1);
    rgb.blit(0, 0, {2, 1, 8, PixelFormat::rgb24, colors.data()});
    check(rgb.pixels() == std::vector<unsigned char>({20, 30, 40, 50, 60, 70}), "RGB transfer changed channel order or copied padding");
    rejected([&] { rgb.blit(1, 0, {2, 1, 8, PixelFormat::rgb24, colors.data()}); }, "out-of-grid placement must fail");
    rejected([&] { rgb.blit(0, 0, {2, 1, 5, PixelFormat::rgb24, colors.data()}); }, "short stride must fail");
    rejected([&] { rgb.blit(0, 0, {2, 1, 6, PixelFormat::rgb24, nullptr}); }, "null pixel storage must fail");
    rgb.blit(0, 0, {0, 1, 0, PixelFormat::gray8, nullptr});
    check(pixel_row_bytes(9, PixelFormat::mono1) == 2, "Mono1 row length must round up");
    BitmapSource retained;
    {
        const auto producer=PlotSnapshot::constellation({{.5,0},{0,.5}},true);
        retained=producer;
    }
    const auto request=full_bitmap_request(71,53,false,true);
    check(render(retained,request).pixels()==render(PlotSnapshot::constellation({{.5,0},{0,.5}},true),request).pixels(),
          "Opaque source lost its producer snapshot when the factory handle expired");
}
void producer_lifetime() {
    const auto request=full_bitmap_request(2,1);
    for(const bool replace:{false,true})for(const bool fail:{false,true}) {
        auto content=std::make_shared<const std::array<unsigned char,2>>(std::array<unsigned char,2>{42,73});
        const std::weak_ptr<const std::array<unsigned char,2>> lifetime=content;
        BitmapSource source([content](const BitmapRequest&,const BitmapSink& sink,bool) {
            sink(0,0,{1,1,1,PixelFormat::gray8,content->data()});
            sink(1,0,{1,1,1,PixelFormat::gray8,content->data()+1});
        });
        content.reset();
        unsigned replacement_calls=0,calls=0;
        const BitmapSource replacement([&](const BitmapRequest&,const BitmapSink&,bool) {++replacement_calls;});
        BitmapImage image(2,1,PixelFormat::gray8);
        bool caught=false;
        try {
            source.paint(request,[&](unsigned x,unsigned y,PixelBlock block) {
                source=replace?replacement:BitmapSource{};
                check(!lifetime.expired(),"Receiver released the executing producer's captured pixels");
                image.blit(x,y,block);
                ++calls;
                if(fail)throw Error("Receiver failed after releasing the source");
            });
        } catch(const Error&) {
            if(!fail||calls!=1)throw;
            caught=true;
        }
        check(caught==fail&&calls==(fail?1U:2U),"Source replacement interrupted or restarted the executing producer");
        check(lifetime.expired(),"Completed or failed paint retained its released producer");
        check(image.pixels()==std::vector<unsigned char>({42,static_cast<unsigned char>(fail?0:73)}),
              "Source release corrupted borrowed pixels");
        check(replacement_calls==0,"Replacement source ran before the original paint returned");
        source.paint(request,{});
        check(replacement_calls==(replace?1U:0U),"Later paint did not use the receiver's replacement source");
    }
    // Retaining the callable must preserve its state across paints, including
    // a retry after a producer failure; copying the callable per paint does not.
    BitmapSource retry([attempts=0](const BitmapRequest&,const BitmapSink& sink,bool) mutable {
        if(attempts++==0)throw Error("Transient producer failure");
        const unsigned char pixel=42;
        sink(0,0,{1,1,1,PixelFormat::gray8,&pixel});
    });
    rejected([&]{retry.paint(request,{});},"Transient producer failure was swallowed");
    unsigned calls=0;
    retry.paint(request,[&](unsigned,unsigned,PixelBlock block) {
        check(block.pixels[0]==42,"Retried producer lost its pixels");++calls;
    });
    check(calls==1,"Retaining the producer reset its retry state");
    BitmapSource(BitmapSource::Paint{}).paint(request,{});
}
void tiled_replay() {
    modem::Config config; config.carrier_hz = 900; config.sample_rate = 4800;
    std::vector<float> wave(192);
    for (std::size_t i = 0; i < wave.size(); ++i) wave[i] = static_cast<float>(std::sin(static_cast<double>(i) * .7));
    plots::SpectrumHistory history;
    for (unsigned y = 0; y < 19; ++y) {
        std::vector<double> bins(123);
        for (unsigned x = 0; x < bins.size(); ++x) bins[x] = -100 + (x * 11 + y * 13) % 100;
        history.push(bins, 20);
    }
    const std::vector<PlotSnapshot> sources{
        PlotSnapshot{}, PlotSnapshot::waveform(wave, config), PlotSnapshot::waveform(wave, config, 256),
        PlotSnapshot::constellation({{.25, .2}, {.75, 0}, {-.1, -.8}}, true),
        PlotSnapshot::waterfall(history), PlotSnapshot::waterfall(history, true),
        PlotSnapshot::qr(encode_qr("tile transfer")), PlotSnapshot::qr(encode_qr("tile transfer"), plots::QrBrightness::normal),
        PlotSnapshot::codeword(16, 8)
    };
    for (const auto& source : sources) for (unsigned mode = 0; mode < 3; ++mode) {
        auto request = full_bitmap_request(77, 43, mode == 2, mode == 1);
        request.sample_aspect_ratio = 1.75;
        const BitmapSource opaque=source;
        const auto complete = render(opaque, request);
        BitmapImage tiled(request.width, request.height);
        // Deliberately unaligned damage and reverse row order exercise sources
        // which accidentally base phase, geometry or bit packing on tile origin.
        for (int y = 42; y >= 0; y -= 7) {
            const unsigned top = static_cast<unsigned>(std::max(0, y - 6));
            for (unsigned x = 0; x < request.width; x += 11) {
                request.damage = {x, top, std::min(11U, request.width - x), static_cast<unsigned>(y) - top + 1};
                opaque.paint(request, [&](unsigned px, unsigned py, PixelBlock block) { tiled.blit(px, py, block); });
            }
        }
        check(complete.pixels() == tiled.pixels(), "complete image differs from tiled repaint using the same snapshot");
    }
    auto invalid = full_bitmap_request(10, 10);
    invalid.damage.width = 11;
    rejected([&] { render(sources[0], invalid); }, "out-of-grid damage must fail");
    invalid = full_bitmap_request(10, 10); invalid.sample_aspect_ratio = 0;
    rejected([&] { render(sources[0], invalid); }, "invalid sample geometry must fail");
}
void measured_plots() {
    modem::Config config; config.carrier_hz = 0;
    std::vector<float> wave(1024); wave[31] = .9f; wave[37] = -.9f;
    const auto source = PlotSnapshot::waveform(wave, config);
    wave.assign(wave.size(), 0);
    const auto envelope = render(source, full_bitmap_request(16, 101));
    check(red(envelope, 0, 7) == 255 && red(envelope, 0, 94) == 255, "waveform reduction lost a measured peak or retained mutable input");
    const auto points = render(PlotSnapshot::constellation({{.25, 0}, {.75, 0}}, true), full_bitmap_request(100, 100));
    check(red(points, 61, 50) == 255 && red(points, 82, 50) == 255, "constellation did not retain one common amplitude scale");
    auto aspect = full_bitmap_request(100, 100); aspect.sample_aspect_ratio = 2;
    const auto geometry = render(PlotSnapshot::constellation({{1, 0}, {0, 1}}, true), aspect);
    check(red(geometry, 72, 50) == 255 && red(geometry, 50, 7) == 255, "non-square samples distorted I/Q geometry");
    const auto mono = render(PlotSnapshot::constellation({}), full_bitmap_request(20, 20, true));
    check(red(mono, 2, 10) == 255 && red(mono, 3, 10) == 0, "monochrome crosshair must remain visible with dotted white marks");
    plots::SpectrumHistory history;
    history.push(std::vector<double>{-100, -50, 0, -100}, 10);
    const auto retained = PlotSnapshot::waterfall(history);
    history.push(std::vector<double>{40, 40, 40, 40}, 10);
    const auto scalar = render(retained, full_bitmap_request(4, 1));
    check(red(scalar, 0, 0) == 0 && red(scalar, 1, 0) == 127 && red(scalar, 2, 0) == 255,
          "waterfall lost fixed scalar intensities or snapshot ownership");
    const auto color = render(retained, full_bitmap_request(4, 1, false, true));
    check(color.pixels()[3] == theme::waterfall_palette[127].red && color.pixels()[4] == theme::waterfall_palette[127].green,
          "waterfall RGB does not use the common scalar lookup");
    const auto disabled = render(retained, full_bitmap_request(4, 1, false, true), false);
    check(disabled.pixels() == scalar.pixels(), "color override must use original scalar values");
    const auto compressed = render(retained, full_bitmap_request(1, 1));
    check(red(compressed, 0, 0) == 255, "narrow waterfall lost a peak between output columns");
}
void environmental_oscilloscope() {
    for(const auto rate:{64U,400U,6000U,48000U}) {
        const auto extent=plots::oscilloscope_extent(rate);
        const auto request=full_bitmap_request(321,101);
        const auto empty=render(PlotSnapshot::oscilloscope({},rate),request);
        std::string timebase;
        for(const std::size_t count:{1U,3U,static_cast<unsigned>(extent/2),static_cast<unsigned>(extent)}) {
            const auto source=PlotSnapshot::oscilloscope(std::vector<float>(count,.5f),rate);
            const auto bitmap=render(source,request);
            const auto left=320-320*(count-1)/(extent-1);
            for(unsigned x=0;x+1<left;++x)
                check(red(bitmap,x,7)==red(empty,x,7),"oscilloscope stretched partial capture into unobserved time");
            check(red(bitmap,320,7)==255,"oscilloscope lost its newest measured sample");
            const auto caption=source.caption();const auto duration=caption.substr(0,caption.find(" / "));
            if(timebase.empty())timebase=duration;
            check(timebase==duration,"oscilloscope timebase changes while capture fills");
        }
    }
    check(plots::oscilloscope_extent(64)==33 && plots::oscilloscope_extent(48000)==2048 &&
          plots::oscilloscope_extent(64,128)==2048,"environmental timebase lost its low-rate cap or retained zoom");
    check(PlotSnapshot::oscilloscope(std::vector<float>(2048,.5f),48000).caption().starts_with("42.6 ms"),
          "hardware waveform caption used the narrowband receiver clock");
    check(PlotSnapshot::oscilloscope(std::vector<float>(400,.5f),48000).caption(640).find("reconstructed")==std::string::npos,
          "partial oscilloscope envelope was labeled as reconstruction");
    const auto simulated=PlotSnapshot::oscilloscope(std::vector<float>(1024,.5f),6000,1,true);
    const auto measured=render(simulated,full_bitmap_request(321,101));
    check(red(measured,0,7)==255 && red(measured,320,7)==255 &&
          std::abs(std::stod(simulated.caption())-170.5)<.55 &&
          simulated.caption().find("/ 1024 samples")!=std::string::npos,
          "the simulated receiver waveform still reserves an unmeasured left half");
}
void pattern_evidence() {
    const auto& controls=ui::console_screen();
    const auto pattern=std::find_if(controls.begin(),controls.end(),[](const auto& c) {
        return c.bitmap==ui::Bitmap::pattern_scores;
    });
    check(pattern!=controls.end(),"Pattern evidence declaration is missing");
    for(const auto [width,height]:{std::pair{ui::min_width,ui::min_height},
                                  std::pair{ui::default_width,ui::default_height},std::pair{1920,1200}})
        for(const bool scope_visible:{false,true}) {
            const auto layout=ui::control_layout(*pattern,{},width,height,controls,scope_visible);
            check(layout.widget.h==layout.frame.h-30 && layout.widget.h>0 &&
                  layout.widget.y+layout.widget.h<=layout.caption.y &&
                  layout.caption.y+layout.caption.h==layout.frame.y+layout.frame.h,
                  "Pattern evidence did not fill the plot slot alongside its single caption");
        }
    live::PatternStep step;
    step.index=10;step.evidence_complete=true;
    // An evolving-channel branch reverses the affine diagnostic preference.
    // The plot must use the operational alternatives without reconstructing
    // their ratio from the now nonoperational affine scores.
    step.bit_evidence={std::log(6.),std::log(2.)};
    step.operational_bit_evidence={0.,std::log(3.)};
    step.operational_log_e=std::log(2.);step.operational_threshold=3.;
    step.quiet_modes=5;step.quiet_energy=4.;step.quiet_threshold=8.;
    const auto points=pattern_evidence_points(std::span(&step,1));
    check(points.size()==1 && points[0].bit_log_e &&
          std::abs((*points[0].bit_log_e)[0])<1e-12 &&
          std::abs((*points[0].bit_log_e)[1]-std::log(3.))<1e-12,
          "pattern alternatives lost the original-grid correction or counted bit mixture twice");
    const auto complete=PlotSnapshot::pattern_evidence(points);
    check(complete.caption()=="log E 0.693 / 3",
          "pattern caption must fit the shared single-line bitmap caption");
    auto admitted_points=points,rejected_points=points;
    admitted_points[0].browser_admitted=true;rejected_points[0].browser_admitted=false;
    const auto admitted_plot=PlotSnapshot::pattern_evidence(admitted_points);
    const auto rejected_plot=PlotSnapshot::pattern_evidence(rejected_points);
    const auto admitted_pixels=render(admitted_plot,full_bitmap_request(71,53,false,true));
    const auto rejected_pixels=render(rejected_plot,full_bitmap_request(71,53,false,true));
    check(admitted_points[0].bit_log_e==points[0].bit_log_e && rejected_points[0].bit_log_e==points[0].bit_log_e &&
          admitted_pixels.pixels()!=rejected_pixels.pixels(),
          "browser admission changed likelihoods or failed to draw a separate result marker");
    check(admitted_pixels.pixels()[(38*71+70)*3]==theme::positive_tint.red &&
          rejected_pixels.pixels()[(39*71+70)*3]==theme::negative_tint.red &&
          admitted_plot.caption()=="Browser filter markers · 1/1" &&
          rejected_plot.caption()=="Browser filter markers · 0/1",
          "pattern browser result marker lacks a distinct visible legend and count");
    auto rated=admitted_points;auto rejected_again=rejected_points;
    rated.push_back(rejected_again.front());rated.back().slot=11;
    const auto mixed=PlotSnapshot::pattern_evidence(rated);
    check(mixed.caption(185)=="Browser filter markers · 1/2",
          "pattern caption did not count both browser filter outcomes");
    step.evidence_complete=false;
    const auto incomplete=pattern_evidence_points(std::span(&step,1));
    check(!incomplete[0].bit_log_e && !incomplete[0].quiet_energy,
          "unscored slot fabricated zero evidence or quiet energy");
    const auto blank=render(PlotSnapshot::pattern_evidence(incomplete),full_bitmap_request(71,53));
    check(std::all_of(blank.pixels().begin(),blank.pixels().end(),[](auto value){return value==0;}),
          "incomplete pattern slot painted scored evidence");
    check(PlotSnapshot::pattern_evidence({}).caption()=="No scored public slots yet" &&
          PlotSnapshot::pattern_evidence(incomplete).caption().find("incomplete")!=std::string::npos,
          "empty/incomplete evidence has no honest status");
    auto unrated=points;unrated[0].browser_admitted=true;
    unrated[0].bit_log_e.reset();unrated[0].operational_log_e.reset();unrated[0].operational_threshold.reset();
    const auto no_unrated_marker=PlotSnapshot::pattern_evidence(unrated);
    check(no_unrated_marker.caption().find("Browser filter markers")==std::string::npos,
          "an incomplete slot retained a browser admission result");

    step.evidence_complete=true;
    step.operational_bit_evidence[0]=std::numeric_limits<double>::quiet_NaN();
    step.quiet_energy=std::numeric_limits<double>::infinity();
    const auto invalid=pattern_evidence_points(std::span(&step,1));
    check(invalid==pattern_evidence_points(std::span(&step,1)) &&
          !invalid[0].bit_log_e && !invalid[0].quiet_energy,
          "nonfinite receiver diagnostics leaked into the plot or churn its snapshot identity");
    auto unsafe=points;
    unsafe[0].bit_log_e=std::array{std::numeric_limits<double>::infinity(),0.};
    unsafe[0].quiet_threshold=-1.;
    check(render(PlotSnapshot::pattern_evidence(unsafe),full_bitmap_request(71,53)).pixels()==blank.pixels(),
          "plot factory accepted invalid independent caller evidence");

    auto gap=admitted_points;gap.push_back(rejected_points.front());gap.back().slot=12;
    const auto gap_source=PlotSnapshot::pattern_evidence(gap);
    const auto gap_image=render(gap_source,full_bitmap_request(71,53),false);
    for(unsigned y=0;y<53;++y)
        check(red(gap_image,35,y)<=theme::grid,"pattern plot connected evidence across a missing public slot");
    gap.clear();
    check(render(gap_source,full_bitmap_request(71,53),false).pixels()==gap_image.pixels(),
          "pattern producer retained mutable input storage");
    for(unsigned width:{1U,7U,71U})for(unsigned height:{1U,3U,53U})for(bool color:{false,true}) {
        auto request=full_bitmap_request(width,height,false,color);
        const auto full=render(gap_source,request,color);
        BitmapImage tiled(width,height);
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;) {
            const auto count=std::min(3U,width-x);request.damage={x,y,count,1};
            gap_source.paint(request,[&](unsigned px,unsigned py,PixelBlock block){tiled.blit(px,py,block);},color);
            x+=count;
        }
        check(full.pixels()==tiled.pixels(),"pattern evidence changed with disjoint repaint or small viewport");
    }
    auto huge=points;huge[0].bit_log_e=std::array{-std::numeric_limits<double>::max(),std::numeric_limits<double>::max()};
    huge[0].quiet_energy=std::numeric_limits<double>::max();huge[0].quiet_threshold=std::numeric_limits<double>::denorm_min();
    (void)render(PlotSnapshot::pattern_evidence(huge),full_bitmap_request(71,53));
    auto dynamic=points;
    dynamic[0].bit_log_e=std::array{1e9,2e9};
    dynamic[0].operational_log_e=2e9;
    dynamic.push_back(points.front());
    dynamic.back().slot++;
    dynamic.back().bit_log_e=std::array{-55.,-50.};
    dynamic.back().operational_log_e=-50.1;
    const auto visible=render(PlotSnapshot::pattern_evidence(dynamic),full_bitmap_request(96,88,false,true));
    bool visible_threshold=false;
    for(unsigned y=2;y<58;++y)
        visible_threshold|=red(visible,48,y)==theme::caution_tint.red;
    check(visible_threshold,"strong evidence collapsed the admission threshold against the plot edge");
    std::vector<live::PatternStep> history(80);
    for(std::size_t i=0;i<history.size();++i)history[i].index=i;
    const auto bounded=pattern_evidence_points(history);
    check(bounded.size()==plots::pattern_evidence_capacity && bounded.front().slot==16 && bounded.back().slot==79,
          "pattern evidence lost bounded retention or original public slot indices");
    rejected([&]{auto reversed=points;reversed.push_back(points.front());
        (void)PlotSnapshot::pattern_evidence(reversed);},"duplicate pattern indices were presented as chronological evidence");
}
void fitted_history() {
    plots::SpectrumHistory history;
    for(unsigned row=0;row<160;++row) {
        std::array<double,8> bins;bins.fill(-100);
        if(row==1)bins[3]=0;
        if(row==78)bins[6]=-20;
        history.push(bins,10);
    }
    const auto source=PlotSnapshot::waterfall(history);
    auto request=full_bitmap_request(4,4);
    const auto cropped=render(source,request,false);
    check(red(cropped,1,0)==0,"Default native history cropping changed");
    request.fit_content=true;
    const auto fitted=render(source,request,false);
    check(red(fitted,1,0)==255,"Fit discarded an old short carrier between sampled rows");
    check(red(fitted,3,1)==204,"Fit discarded a later carrier during temporal pooling");
    BitmapImage tiled(4,4);
    for(unsigned y=0;y<4;++y) {
        request.damage={0,y,4,1};
        source.paint(request,[&](unsigned x,unsigned py,PixelBlock block){tiled.blit(x,py,block);},false);
    }
    check(tiled.pixels()==fitted.pixels(),"Fitted history damage changed sample identity");
    check(render(PlotSnapshot::waterfall({}),request,false).pixels()==std::vector<unsigned char>(48,0),
          "Empty fitted history invented pixels");
}
void waterfall_resize() {
    plots::SpectrumHistory history;
    for (unsigned row = 0; row < 160; ++row)
        history.push(std::vector<double>{-80. + row / 2., -100., 0.}, 20);
    const auto source = PlotSnapshot::waterfall(history);
    const auto original = render(source, full_bitmap_request(3, 160));
    for (const unsigned height : {161U, 320U, 479U}) {
        const auto enlarged = render(source, full_bitmap_request(9, height));
        for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < 9; ++x)
            check(red(enlarged, x, y) == red(original, x / 3, y * 160 / height),
                  "enlarged waterfall must scale its retained history across the full plot");
    }
    const auto smaller = render(source, full_bitmap_request(3, 80));
    for (unsigned y = 0; y < 80; ++y) for (unsigned x = 0; x < 3; ++x)
        check(red(smaller, x, y) == red(original, x, y + 80),
              "smaller live waterfall must preserve its latest rows and time order");
    check(render(source, full_bitmap_request(3, 160)).pixels() == original.pixels(),
          "resizing waterfall changed its retained snapshot");

    history.clear();
    for (unsigned row = 0; row < 40; ++row)
        history.push(std::vector<double>{-80. + row, 0.}, 20);
    const auto partial = PlotSnapshot::waterfall(history);
    const auto partial_original = render(partial, full_bitmap_request(2, 160));
    const auto partial_enlarged = render(partial, full_bitmap_request(6, 321));
    for (unsigned y = 0; y < 321; ++y) for (unsigned x = 0; x < 6; ++x)
        check(red(partial_enlarged, x, y) == red(partial_original, x / 3, y * 160 / 321),
              "partial waterfall history must keep its bottom alignment when enlarged");
    check(red(partial_enlarged, 0, 240) == 0 && red(partial_enlarged, 0, 241) != 0 &&
          red(partial_enlarged, 0, 320) == red(partial_original, 0, 159),
          "enlarged waterfall invented history or lost the newest row");
    const auto overview = render(PlotSnapshot::waterfall(history, true), full_bitmap_request(2, 320));
    check(red(overview, 0, 0) == red(partial_original, 0, 120) &&
          red(overview, 0, 319) == red(partial_original, 0, 159),
          "overview waterfall must continue fitting all available rows");
    const auto empty = render(PlotSnapshot::waterfall({}), full_bitmap_request(6, 321));
    check(std::all_of(empty.pixels().begin(), empty.pixels().end(), [](auto value) { return value == 0; }),
          "empty enlarged waterfall must remain blank");
}
void modeled_waterfall_timebase() {
    const auto bins=[](double level) { return std::vector<double>(4,level); };
    plots::SpectrumHistory first_history;
    first_history.push(bins(-20),1);
    const auto first=PlotSnapshot::waterfall_timeline_shared(
        std::make_shared<const plots::SpectrumHistory>(first_history),8);
    auto request=full_bitmap_request(1,8);
    const auto first_image=render(first,request,false);
    check(red(first_image,0,0)>0 && red(first_image,0,1)==0,
          "modeled overview stretched an early row into unrecorded future time");

    auto later_history=first_history;
    later_history.push(bins(-40),1);later_history.push(bins(-60),1);
    const auto later=PlotSnapshot::waterfall_timeline_shared(
        std::make_shared<const plots::SpectrumHistory>(later_history),8);
    const auto later_image=render(later,request,false);
    check(red(later_image,0,0)==red(first_image,0,0) && red(later_image,0,1)>0 &&
          red(later_image,0,3)==0,
          "new modeled rows shifted the first row or filled the future portion of the fixed timebase");

    plots::SpectrumHistory after_clear;
    after_clear.push(bins(-50),1);after_clear.push(bins(-70),1);
    const auto cleared=PlotSnapshot::waterfall_timeline_shared(
        std::make_shared<const plots::SpectrumHistory>(after_clear),8,3);
    const auto cleared_image=render(cleared,request,false);
    check(red(cleared_image,0,0)==0 && red(cleared_image,0,2)==0 &&
          red(cleared_image,0,3)>0 && red(cleared_image,0,4)>0,
          "cleared modeled rows did not retain their absolute positions on the bit timebase");

    request.fit_content=true;
    check(render(first,request,false).pixels()==first_image.pixels(),
          "fit-content changed the fixed modeled-time axis");

    plots::SpectrumHistory instant;
    const auto amplitude=bins(-20);
    instant.push(amplitude,1,{}, {},0,2,9);
    instant.push_empty_detail();
    instant.push_empty_detail();
    instant.push(bins(-60),1,{}, {},6,2,9);
    const auto detail=PlotSnapshot::waterfall_detail(
        std::make_shared<const plots::SpectrumHistory>(instant),{},"Search",4.0);
    const auto timed=render(detail,full_bitmap_request(2,4),false);
    check(red(timed,0,0)>0 && red(timed,0,1)==0 && red(timed,0,2)==0 && red(timed,0,3)>0 &&
          detail.caption().starts_with("Last 4 modeled s"),
          "expanded simulated view stretched measured FFTs across gaps or lost its fixed-time label");
}
void simulated_waterfall_reference() {
    plots::SpectrumHistory history;
    // Keep this moderate reference on the original 40 dB presentation range.
    history.push(std::array{-10.,10.,-35.,-10.},10,10.);
    const auto source=PlotSnapshot::waterfall(history);
    const auto image=render(source,full_bitmap_request(4,2));
    check(red(image,0,0)==0 && red(image,0,1)==38 && red(image,1,1)==165 &&
          red(image,2,1)==0 && red(image,3,1)==38,
          "Simulated waterfall failed to show dim noise and a brighter signal in a fixed 40 dB range");
    check(source.caption().find("dB relative to modeled noise")!=std::string::npos,
          "Simulated waterfall scale mislabeled its power reference");

    // A 1024-sample receiver FFT under the reported +77 dB-Hz modeled link
    // has about +67.6 dB of bin-reference gain. Keep modeled noise dim while
    // rendering two strong levels distinctly instead of clipping both.
    constexpr double gain_db=67.6;
    std::vector<double> native(1024/2+1,-gain_db);
    native[40]=native[41]=52.-gain_db;
    plots::SpectrumHistory configured;
    configured.push(native,6000./1024,gain_db);
    native[40]=native[41]=66.-gain_db;
    configured.push(native,6000./1024,gain_db);
    const auto configured_source=PlotSnapshot::waterfall(configured);
    const auto configured_image=render(configured_source,full_bitmap_request(256,2));
    check(std::abs(configured.upper_db()-(gain_db+12.))<1e-9 &&
          std::abs(configured.intensity(0.)-.15)<1e-12 &&
          red(configured_image,0,0)==red(configured_image,0,1) &&
          red(configured_image,0,0)<red(configured_image,20,0) &&
          red(configured_image,20,0)<red(configured_image,20,1) &&
          red(configured_image,20,1)<255,
          "Configured simulation waterfall clipped distinct strong levels or brightened modeled noise");

    // A changed simulation reference starts a fresh scale segment instead of
    // mixing history rows that no longer share comparable dB references.
    configured.push(native,6000./1024,77.);
    check(configured.rows().size()==1 && std::abs(configured.upper_db()-89.)<1e-9,
          "Changed simulation reference mixed waterfall rows across scale segments");
}
void detailed_waterfall_phase() {
    constexpr std::size_t count=plots::SpectrumHistory::native_bins,k=777;
    constexpr std::uint64_t start=(std::uint64_t{1}<<60)+13,delta=137;
    constexpr double bin_hz=48000./2048;
    std::vector<double> db(count,-100);db[k]=0;db[k+1]=-10;db[k-1]=-30;db[k+2]=-80;
    std::vector<std::complex<float>> first(count),second(count);
    first[k]=first[k+1]={1,0};
    second[k]=std::polar(1.f,static_cast<float>(2*std::numbers::pi*k*delta/2048+std::numbers::pi/4));
    second[k+1]=std::polar(1.f,static_cast<float>(2*std::numbers::pi*(k+1)*delta/2048-std::numbers::pi/2));
    for(const auto bin:{k-1,k+2}) {
        first[bin]={1,0};
        second[bin]=std::polar(1.f,static_cast<float>(2*std::numbers::pi*bin*delta/2048+std::numbers::pi/4));
    }
    plots::SpectrumHistory history;
    history.push(db,bin_hz,{},first,start,2048,7);
    check(!std::isfinite(history.detail_rows().back().phase_degrees[k]),"first FFT window invented prior phase");
    history.push(db,bin_hz,{},second,start+delta,2048,7);
    check(std::abs(history.detail_rows().back().phase_degrees[k]-45)<.01 &&
          !std::isfinite(history.detail_rows().back().phase_degrees[0]) &&
          !std::isfinite(history.detail_rows().back().phase_degrees.back()),
          "line phase lost actual sample delta, wrapping or DC/Nyquist exclusion");
    constexpr std::size_t receiver_fft=1024, receiver_bin=111;
    constexpr std::uint64_t preview_stride=25*receiver_fft+17;
    const std::vector<double> receiver_db(receiver_fft/2+1,-40.);
    std::vector<std::complex<float>> receiver_first(receiver_db.size()),receiver_second(receiver_db.size());
    receiver_first[receiver_bin]={1,0};
    receiver_second[receiver_bin]=std::polar(1.f,static_cast<float>(
        2*std::numbers::pi*receiver_bin*(preview_stride%receiver_fft)/receiver_fft+std::numbers::pi/6));
    plots::SpectrumHistory preview;
    preview.push(receiver_db,6000./receiver_fft,30.,receiver_first,start,receiver_fft,9);
    preview.push(receiver_db,6000./receiver_fft,30.,receiver_second,start+preview_stride,receiver_fft,9);
    check(preview.rows().size()==2 && preview.detail_rows().back().start_sample==start+preview_stride &&
          std::abs(preview.detail_rows().back().phase_degrees[receiver_bin]-30)<.01,
          "coalesced receiver previews fabricated quiet rows or lost their native FFT phase");
    auto frozen=std::make_shared<const plots::SpectrumHistory>(history);
    const auto source=PlotSnapshot::waterfall_detail(frozen,std::pair{k*bin_hz,(k+1)*bin_hz});
    // Two context bins per side yield six native bins, each occupying six
    // amplitude/phase pairs at this width. Both outside reference bins remain
    // visible, on exactly the same power/phase scale as the searched bins.
    auto request=full_bitmap_request(72,2);
    const auto pixels=render(source,request,false);
    check(red(pixels,24,1)==255 && red(pixels,25,1)>=159 && red(pixels,25,1)<=160,
          "paired phase did not come from the amplitude-winning native bin");
    check(red(pixels,12,1)>3*red(pixels,48,1) &&
          red(pixels,13,1)>3*red(pixels,49,1) && red(pixels,49,1)>0,
          "surrounding strong/quiet bins lost their shared amplitude/phase contrast");
    const auto colored=render(source,full_bitmap_request(72,2,false,true),true);
    const auto brightness=[&](unsigned x,unsigned y) {
        const auto at=(static_cast<std::size_t>(y)*colored.width()+x)*3;
        return *std::max_element(colored.pixels().begin()+at,colored.pixels().begin()+at+3);
    };
    check(brightness(25,1)==255 && brightness(13,1)>3*brightness(49,1) && brightness(49,1)>0,
          "quiet noise phase remained as bright as a strong signal's phase");
    for(unsigned x=1;x<72;x+=2)check(brightness(x,0)==0,"startup phase invented a reference");
    const auto native=PlotSnapshot::waterfall_shared(frozen);
    const auto compact=render(native,full_bitmap_request(256,2),false);
    history.clear();
    check(render(native,full_bitmap_request(256,2),false).pixels()==compact.pixels() &&
          render(source,request,false).pixels()==pixels.pixels(),"expanded and compact snapshots retained mutable history");
    for(const unsigned width:{1U,7U,64U,511U})for(const bool color:{false,true}) {
        request=full_bitmap_request(width,321,false,color);const auto complete=render(source,request,color);
        BitmapImage tiled(width,321);
        for(unsigned y=0;y<321;++y) {
            request.damage={0,y,width,1};source.paint(request,[&](unsigned x,unsigned py,PixelBlock block){tiled.blit(x,py,block);},color);
        }
        check(complete.pixels()==tiled.pixels(),"expanded phase changed across damage repaints or resize");
        BitmapImage horizontal(width,321);
        for(unsigned x=0;x<width;) {
            const auto chunk=std::min(3U,width-x);request.damage={x,0,chunk,321};
            source.paint(request,[&](unsigned px,unsigned py,PixelBlock block){horizontal.blit(px,py,block);},color);x+=chunk;
        }
        check(complete.pixels()==horizontal.pixels(),"odd-x damage shifted paired amplitude/phase columns");
    }
    check(source.caption().starts_with("Search ") &&
          source.caption().find("surrounding spectrum")<source.caption().find('\n') &&
          source.caption().find("retained 23.4375 Hz/bin")!=std::string::npos &&
          source.caption().find("noise phase arbitrary")!=std::string::npos &&
          source.caption().find("phase brightness follows amplitude")!=std::string::npos &&
          source.caption().find("surrounding spectrum")!=std::string::npos,
          "expanded spectrum invented resolution or phase certainty");
    plots::SpectrumHistory buckets;auto distinct=db;
    std::fill(distinct.begin(),distinct.end(),-100);distinct[k+2]=0;
    buckets.push(distinct,bin_hz);
    const auto disjoint=PlotSnapshot::waterfall_detail(std::make_shared<const plots::SpectrumHistory>(buckets),
        std::pair{k*bin_hz,(k+63)*bin_hz});
    const auto bucket_pixels=render(disjoint,full_bitmap_request(64,1),false);
    check(red(bucket_pixels,6,0)==0 && red(bucket_pixels,8,0)==255 && red(bucket_pixels,10,0)==0,
          "native peak leaked into the adjacent downsampled frequency bucket");
    const auto fractional=PlotSnapshot::waterfall_detail(frozen,std::pair{(k+.2)*bin_hz,(k+.8)*bin_hz});
    check(fractional.caption().find("rounded outward to retained FFT grid")!=std::string::npos,
          "fractional search crop implied finer resolution than retained FFT bins");
    for(const auto band:{std::pair{-bin_hz,bin_hz},std::pair{1023*bin_hz,1025*bin_hz}}) {
        const auto edge=PlotSnapshot::waterfall_detail(frozen,band);
        check(edge.caption().find("clipped by capture Nyquist")!=std::string::npos,
              "context clipping hid the requested out-of-capture search edge");
        for(const auto width:{7U,72U}) {
            const auto edge_pixels=render(edge,full_bitmap_request(width,2),false);
            check(std::all_of(edge_pixels.pixels().begin(),edge_pixels.pixels().end(),[](auto x){return x==0;}),
                  "clipped context wrapped around to an unrelated signal");
        }
    }
    check(render(PlotSnapshot::waterfall_detail(frozen,std::pair{0.,24000.}),full_bitmap_request(72,2),false).pixels()==
          render(PlotSnapshot::waterfall_detail(frozen),full_bitmap_request(72,2),false).pixels(),
          "full-capture context changed its extent");
    auto endpoint_db=db;endpoint_db[k]=-1;auto endpoint_phase=second;
    endpoint_phase[k]=std::polar(1.f,static_cast<float>(2*std::numbers::pi*k*delta/2048-std::numbers::pi+1e-4));
    plots::SpectrumHistory endpoint;endpoint.push(endpoint_db,bin_hz,{},first,start,2048,7);
    endpoint.push(endpoint_db,bin_hz,{},endpoint_phase,start+delta,2048,7);
    check(endpoint.detail_rows().back().phase_degrees[k]<-179,"endpoint fixture missed the negative phase boundary");
    const auto endpoint_pixels=render(PlotSnapshot::waterfall_detail(std::make_shared<const plots::SpectrumHistory>(endpoint),
        std::pair{k*bin_hz,(k+1)*bin_hz}),full_bitmap_request(72,2),false);
    check(red(endpoint_pixels,25,1)>0,"finite above-floor endpoint phase became unavailable in grayscale");
    for(const auto geometry:{std::pair{start+delta,7ULL},std::pair{start+delta+1,8ULL}}) {
        history=*frozen;history.push(db,bin_hz,{},first,geometry.first,2048,geometry.second);
        check(!std::isfinite(history.detail_rows().back().phase_degrees[k]),"duplicate sample position or new segment retained phase coherence");
    }
    history=*frozen;history.push(db,bin_hz,{},first,start+2*delta,137,7);
    check(!std::isfinite(history.detail_rows().back().phase_degrees[k]),"partial FFT produced full-window phase");
    history=*frozen;history.push(db,bin_hz); // Replay carries power only.
    check(!std::isfinite(history.detail_rows().back().phase_degrees[k]),"power-only replay fabricated phase");
    for(unsigned i=0;i<200;++i)history.push(db,bin_hz);
    check(history.rows().size()==160 && history.detail_rows().size()==160 && history.detail_rows().back().db.size()==1025,
          "native detail exceeded its bounded shared row retention");
    for(const auto band:{std::pair{0.,0.},std::pair{k*bin_hz,k*bin_hz}}) {
        const auto empty=render(PlotSnapshot::waterfall_detail(frozen,band),full_bitmap_request(72,2),false);
        check(std::all_of(empty.pixels().begin(),empty.pixels().end(),[](auto x){return x==0;}),
              "zero-width search band gained surrounding data");
    }
    const auto outside=PlotSnapshot::waterfall_detail(frozen,std::pair{30000.,40000.});
    const auto blank=render(outside,full_bitmap_request(64,2),false);
    check(std::all_of(blank.pixels().begin(),blank.pixels().end(),[](auto x){return x==0;}) &&
          outside.caption().find("clipped by capture Nyquist")!=std::string::npos,
          "out-of-capture searched band silently substituted environmental data");
}
void qr_rendering() {
    const auto code = encode_qr("Backend-independent QR");
    const auto side = static_cast<unsigned>((code.size() + 8) * 2);
    const auto normal = render(PlotSnapshot::qr(code, plots::QrBrightness::normal), full_bitmap_request(side, side));
    const auto dark = render(PlotSnapshot::qr(code), full_bitmap_request(side, side, false, true));
    const auto gray = render(PlotSnapshot::qr(code), full_bitmap_request(side, side));
    const BitmapSource terminal_source=PlotSnapshot::qr(code);
    check(terminal_source.sampling()==BitmapSampling::discrete &&
          terminal_source.minimum_extent().width==static_cast<unsigned>(code.size()+8) &&
          terminal_source.minimum_extent().height==static_cast<unsigned>(code.size()+8),
          "QR source lost discrete sampling or its quiet-zone extent");
    const auto binary=render(PlotSnapshot::qr(code),full_bitmap_request(side,side,true));
    check(binary.pixels()==normal.pixels(),"binary display lost QR contrast at default dark brightness");
    const auto modules=static_cast<unsigned>(code.size()+8);
    for(bool blocks:{false,true}) {
        const auto cells=terminal::bitmap_cells(terminal_source,blocks?modules:modules*2,
                                               blocks?(modules+1)/2:modules,0,blocks);
        check(cells.notice.empty(),"A fitting QR was replaced by a size notice");
        for(unsigned y=0;y<modules;++y)for(unsigned x=0;x<modules;++x) {
            const auto& cell=cells.cells[static_cast<std::size_t>(blocks?y/2:y)*cells.width+(blocks?x:x*2)];
            const bool lit=cell.reverse||cell.glyph==(y%2?U'\u2584':U'\u2580');
            const bool quiet=x<4||y<4||x>=modules-4||y>=modules-4;
            const bool expected=quiet||!code.dark(static_cast<int>(x)-4,static_cast<int>(y)-4);
            check(lit==expected,"Terminal rendering changed an actual QR module or quiet-zone sample");
        }
    }
    auto rectangular_request=full_bitmap_request(side,side*2,true);
    rectangular_request.sample_aspect_ratio=2;
    const auto rectangular=render(PlotSnapshot::qr(code),rectangular_request);
    for(unsigned y=0;y<side*2;++y)for(unsigned x=0;x<side;++x)
        check(red(rectangular,x,y)==red(binary,x,y/2),"QR did not preserve square modules on rectangular samples");
    for (unsigned y = 0; y < side; ++y) for (unsigned x = 0; x < side; ++x) {
        const auto offset = (static_cast<std::size_t>(y) * side + x) * 3;
        const bool black = red(normal, x, y) == 0;
        check(red(dark, x, y) == (black ? 0 : 32) && dark.pixels()[offset+1] == 0 && dark.pixels()[offset+2] == 0,
              "dark QR changed module geometry or red background");
        check(red(gray, x, y) == (black ? 0 : 32), "monochrome preference changed QR module geometry or brightness");
        if (x < 8 || y < 8 || x >= side - 8 || y >= side - 8) check(!black, "QR quiet zone is not four modules wide");
    }
    const auto off = render(PlotSnapshot::qr(code, plots::QrBrightness::off), full_bitmap_request(side, side, false, true));
    check(std::all_of(off.pixels().begin(), off.pixels().end(), [](auto value) { return value == 0; }), "off QR must be entirely black");
    const auto binary_off=render(PlotSnapshot::qr(code,plots::QrBrightness::off),full_bitmap_request(side,side,true));
    check(binary_off.pixels()==off.pixels(),"binary QR mode overrode explicit off setting");
    const auto small = render(PlotSnapshot::qr(code, plots::QrBrightness::normal), full_bitmap_request(10, 10));
    check(std::all_of(small.pixels().begin(), small.pixels().end(), [](auto value) { return value == 255; }), "undersized QR must not crop modules/quiet zone");
}
}

int main(int argc,char** argv) {
    try {
        if(argc==2&&std::string_view(argv[1])=="--waterfall-only") {
            waterfall_resize();modeled_waterfall_timebase();simulated_waterfall_reference();detailed_waterfall_phase();
            std::cout<<"Focused waterfall display contracts passed\n";return 0;
        }
        transfer_contract(); producer_lifetime(); tiled_replay(); measured_plots(); environmental_oscilloscope(); pattern_evidence(); resource_charts(); resource_activity_timeline(); gpu_activity_uses_selected_device(); waterfall_resize(); modeled_waterfall_timebase(); simulated_waterfall_reference(); detailed_waterfall_phase(); fitted_history(); qr_rendering();
        std::cout << "GUI bitmap contract and shared producer tests passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
