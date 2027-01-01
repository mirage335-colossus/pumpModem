#include "matrix_field_capture.hpp"
#include "gui/matrix/satellite_if_plan.hpp"

#include <array>
#include <bit>
#include <complex>
#include <numbers>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>

// By default repackage the original fixed USB audio without changing it.
// The separate --held-if experiment renders a modeled radio front end.
namespace fs = std::filesystem;
constexpr double rate = 48000.;
constexpr double receiver_dial = 435622000.;
constexpr double pass_end = 1798767847.3055358;
struct Point { double utc, rf, elevation, range_rate; };

std::vector<Point> orbit(const fs::path& file) {
    std::ifstream input(file);
    std::vector<Point> result;
    double utc, beacon, data, elevation, range_rate;
    while (input >> utc >> beacon >> data >> elevation >> range_rate) {
        if (!result.empty() && utc <= result.back().utc)
            throw std::runtime_error("nonmonotone orbit");
        result.push_back({utc, data, elevation, range_rate});
    }
    if (!input.eof() || result.size() < 2) throw std::runtime_error("invalid orbit");
    return result;
}

std::pair<double, double> model(const std::vector<Point>& points, double utc) {
    const auto next = std::upper_bound(points.begin(), points.end(), utc,
        [](double t, const Point& point) { return t < point.utc; });
    if (next == points.begin() || next == points.end())
        throw std::runtime_error("capture exceeds orbit support");
    const auto previous = next - 1;
    const double slew = (next->rf - previous->rf) / (next->utc - previous->utc);
    return {previous->rf + (utc - previous->utc) * slew, slew};
}

struct Clock { double origin, p99_minus_p01; std::uint64_t packets, last_byte; };
Clock clock(const fs::path& file) {
    std::ifstream input(file);
    std::vector<double> origins;
    double ms, dial, previous_ms = 0;
    std::uint64_t bytes, previous_bytes = 0;
    while (input >> ms >> bytes >> dial) {
        if (dial != receiver_dial || bytes <= previous_bytes || ms < previous_ms)
            throw std::runtime_error("changed dial or nonmonotone packet timeline");
        // Every independent 1009-byte ADPCM block consists of an 8-byte
        // reset header and 1001 bytes holding two samples each.
        const auto remainder = bytes % 1009;
        const auto samples = (bytes / 1009 * 1001 + (remainder > 8 ? remainder - 8 : 0)) * 2;
        origins.push_back(ms * .001 - static_cast<double>(samples) / rate);
        previous_ms = ms;
        previous_bytes = bytes;
    }
    if (!input.eof() || origins.size() < 100) throw std::runtime_error("invalid packet clock");
    std::sort(origins.begin(), origins.end());
    return {origins[origins.size() / 100],
        origins[origins.size() * 99 / 100] - origins[origins.size() / 100],
        origins.size(), previous_bytes};
}

void manifest(const fs::path& file) {
    std::ofstream out(file);
    out << "DATAPUMP-MATRIX-CAPTURE 1\nrate=48000\nchannels=1\nformat=f32le\n"
        "key_material=excluded\nreceiver_payloads=excluded\nsatellite_channel=RS-44/scheduled\n"
        "sample_correction_ppm=0\nfrequency_correction_hz=0\ncalendar_count=5\n";
    // These five public calendars were present in the station's Auto family.
    // saved_public_pass reconstructs admission and resource policy itself.
    constexpr unsigned lengths[]{160, 80, 40, 20, 10};
    constexpr unsigned depths[]{7, 7, 8, 7, 14};
    out << std::setprecision(17);
    for (unsigned index = 0; index < 5; ++index) {
        out << "calendar=" << index << " waveform=6 coded_mfsk=1 copies=6 looks=" << lengths[index]
            << " cells_per_tone=1 iq_rate=8000 word_seconds=" << 3.072 * lengths[index]
            << " audio_center_hz=1650 nominal_shift_hz=0 position_pool=0 wide_if=0 wide_eme=0"
            " fm_compact=0 so131_narrow=0 address_mode=1 fec_channel=0 epoch=0 hopping=0"
            " rf_shift_hz=145967350 mfsk_message_words=0 mfsk_blind_limit=" << depths[index]
            << " mfsk_page_search=0 mfsk_sparse_utc=0\n";
    }
    if (!out) throw std::runtime_error("manifest write failed");
}

void float_le(std::ofstream& out, float value) {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    const char bytes[]{static_cast<char>(bits), static_cast<char>(bits >> 8),
        static_cast<char>(bits >> 16), static_cast<char>(bits >> 24)};
    out.write(bytes, 4);
}

// A controlled comparison with the *same* source samples. Use the actual
// GUI placement function. Limit the positive-frequency USB signal to the
// intersection of the two receiver windows, then translate it to real IF.
// The centered FIR reads real samples on both sides of the excerpt, so
// it adds neither an onset hint nor a group-delay correction to the clock.
class HeldIf {
    static constexpr int radius=128;
    static constexpr double tau=2*std::numbers::pi;
    std::array<std::complex<float>,2*radius+1> filter{};
    std::optional<double> dial;
    double phase=0., step=0.;
public:
    double place(double utc,double rf) {
        const datapump::gui::matrix_ui::MatrixIfPlan plan{0.,{-3000.,3000.,0.,1000.}};
        const double next=plan.receive_dial(rf,dial);
        if(!dial||next!=*dial) {
            dial=next;
            const double translate=receiver_dial+12000.-next;
            const double low=std::max(90.,3500.-translate)/rate;
            const double high=std::min(23000.,18800.-translate)/rate;
            if(low>=high)throw std::runtime_error("disjoint receiver windows");
            step=tau*translate/rate;
            for(int k=-radius;k<=radius;++k) {
                const double w=.5+.5*std::cos(std::numbers::pi*k/radius);
                const double a=k ? 2.*std::sin(std::numbers::pi*(high-low)*k)/(std::numbers::pi*k)
                                 : 2.*(high-low);
                filter[k+radius]=std::complex<float>(a*w*std::polar(1.,std::numbers::pi*(high+low)*k));
            }
            std::cout<<std::setprecision(17)<<"placement_utc="<<utc<<" dial_hz="<<next
                     <<" center_hz="<<12000.+rf-next<<'\n';
        }
        return 12000.+rf-next;
    }
    float sample(const std::vector<std::int16_t>& pcm,std::size_t frame) {
        if(frame<radius||frame+radius>=pcm.size())throw std::runtime_error("missing FIR input");
        std::complex<float> z{};
        for(int k=-radius;k<=radius;++k)z+=filter[k+radius]*float(pcm[frame-k]);
        const float y=float(z.real()*std::cos(phase)-z.imag()*std::sin(phase))/32768.f;
        phase=std::remainder(phase+step,tau);
        return y;
    }
};

void geometry(const fs::path& original, double first, double last, double uncertainty) {
    if (!std::isfinite(first) || !std::isfinite(last) || first >= last ||
        !std::isfinite(uncertainty) || uncertainty < 0 || uncertainty > 10000)
        throw std::runtime_error("invalid geometry interval or uncertainty");
    const auto points = orbit(original / "LV.orbit");
    double low = std::min(model(points, first).first, model(points, last).first);
    double high = std::max(model(points, first).first, model(points, last).first);
    for (const auto& point : points) if (point.utc > first && point.utc < last) {
        low = std::min(low, point.rf); high = std::max(high, point.rf);
    }
    // Provisional engineering shoulders from the archived IC-7100 HF
    // sweep. These inputs do not qualify VHF/UHF hardware response.
    constexpr double if_low = 3500., if_high = 18800.;
    constexpr double half_span = 1000., guard = 500.;
    const double fixed_min = high + uncertainty + half_span + guard - if_high;
    const double fixed_max = low - uncertainty - half_span - guard - if_low;
    std::cout << std::setprecision(17)
        << "geometry_first_utc=" << first << "\ngeometry_last_utc=" << last
        << "\npredicted_rf_low_hz=" << low << "\npredicted_rf_high_hz=" << high
        << "\npredicted_rf_span_hz=" << high - low
        << "\noriginal_web_dial_hz=" << receiver_dial
        << "\npredicted_web_usb_low_center_hz=" << low - receiver_dial
        << "\npredicted_web_usb_high_center_hz=" << high - receiver_dial
        << "\nassumed_if_low_hz=" << if_low << "\nassumed_if_high_hz=" << if_high
        << "\nassumed_grid_half_span_hz=" << half_span
        << "\nassumed_guard_each_side_hz=" << guard
        << "\nassumed_center_uncertainty_each_side_hz=" << uncertainty
        << "\nrequired_guarded_capture_width_hz=" << high - low + 2 * (uncertainty + half_span + guard)
        << "\nfixed_dial_minimum_hz=" << fixed_min
        << "\nfixed_dial_maximum_hz=" << fixed_max
        << "\nfixed_dial_interval_exists=" << (fixed_min <= fixed_max)
        << "\nmaximum_fitting_symmetric_center_uncertainty_hz="
        << .5 * (if_high - if_low - (high - low)) - half_span - guard << '\n';
}

int main(int argc, char** argv) try {
    const bool held=argc>1&&std::string_view(argv[1])=="--held-if";
    if(held) {--argc;++argv;}
    if (argc == 6 && std::string_view(argv[1]) == "--geometry") {
        geometry(argv[2], std::stod(argv[3]), std::stod(argv[4]), std::stod(argv[5]));
        return 0;
    }
    if (argc != 3 && argc != 5)
        throw std::runtime_error("Usage: build_raw [--held-if] ORIGINAL_PASS_DIRECTORY OUTPUT_DIRECTORY [START_UTC END_UTC]\n"
            "       build_raw --geometry ORIGINAL_PASS_DIRECTORY START_UTC END_UTC UNCERTAINTY_HZ");
    const fs::path original = argv[1], output = argv[2];
    const double requested_start = argc == 5 ? std::stod(argv[3]) : 1798766980.;
    const double requested_end = argc == 5 ? std::stod(argv[4]) : 1798767850.;
    if (!std::isfinite(requested_start) || !std::isfinite(requested_end) ||
        requested_end <= requested_start || requested_end - requested_start > 1800)
        throw std::runtime_error("invalid requested interval");
    if (fs::exists(output)) throw std::runtime_error("output already exists");
    const auto timeline = clock(original / "LV-RS44-1.tsv");
    if (timeline.last_byte != fs::file_size(original / "LV-RS44-1.adpcm"))
        throw std::runtime_error("packet cursor does not cover the complete original file");
    const auto points = orbit(original / "LV.orbit");
    const auto pcm = matrix_field::read_adpcm(original / "LV-RS44-1.adpcm");
    if (requested_start < timeline.origin || requested_end - timeline.origin > pcm.size() / rate)
        throw std::runtime_error("requested interval exceeds original PCM");
    const auto first = static_cast<std::uint64_t>(std::ceil((requested_start - timeline.origin) * rate));
    const auto last = static_cast<std::uint64_t>(std::floor((requested_end - timeline.origin) * rate));
    if (last <= first || last > pcm.size())
        throw std::runtime_error("requested interval exceeds original PCM");
    fs::create_directories(output);
    manifest(output / "session.txt");
    std::ofstream audio(output / "capture.f32le", std::ios::binary);
    std::ofstream map(output / "capture.tsv");
    map << "seq\tfirst_frame\tutc\tseconds_per_frame\tutc_source\tuncertainty_seconds"
        "\tdiscontinuity\tended\tsample_offset\tsamples\ttuning_generation\toffset_hz\trate_hz_s"
        "\tuntil_utc\tcapture_correction_ms\tsatellite_if\tif_lsb\tif_low_hz\tif_high_hz"
        "\tif_prior_hz\tif_half_span_hz\tif_intermittent\tpass_end_utc"
        "\ttiming_revision\tclock_discontinuity\tingress_adjustment_seconds\tapplied_audio_center_hz\n";
    map << std::setprecision(17);
    std::uint64_t sequence = 0;
    HeldIf radio;
    double minimum = std::numeric_limits<double>::infinity(), maximum = -minimum;
    for (auto frame = first; frame < last;) {
        const double utc = timeline.origin + static_cast<double>(frame) / rate;
        // An orbit knot is also a tuning segment boundary. Keep the model
        // piecewise linear, without fitting frequency to the audio.
        const auto until_knot = static_cast<std::uint64_t>(std::max(1., std::ceil((std::floor(utc) + 1. - utc) * rate)));
        const auto count = std::min({std::uint64_t{2400}, last - frame, until_knot});
        const auto [rf, slew] = model(points, utc);
        const double center = held ? radio.place(utc,rf) : rf - receiver_dial;
        minimum = std::min(minimum, center);
        maximum = std::max(maximum, center);
        const auto offset = frame - first;
        map << sequence++ << '\t' << frame << '\t' << utc << '\t' << 1. / rate
            << "\t2\t" << timeline.p99_minus_p01 << "\t0\t0\t" << offset << '\t' << count
            << "\t1\t" << center - 12000. << '\t' << slew << '\t' << utc + count / rate + 1.e-5
            << "\t0\t1\t0\t-3000\t3000\t0\t1000\t0\t" << pass_end
            << "\t0\t0\t0\t" << center << '\n';
        for (std::uint64_t i = 0; i < count; ++i)
            float_le(audio,held ? radio.sample(pcm,frame+i) : pcm[frame+i]/32768.f);
        frame += count;
    }
    map << sequence << '\t' << last << "\t-\t" << 1. / rate << "\t0\t-\t0\t1\t"
        << last - first << "\t0\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t0\t0\t0\t-\n";
    audio.close(); map.close();
    if (!audio || !map) throw std::runtime_error("capture write failed");
    std::cout << std::setprecision(17)
        << "receipt_origin_p01=" << timeline.origin << '\n'
        << "receipt_origin_p99_minus_p01_s=" << timeline.p99_minus_p01 << '\n'
        << "packet_rows=" << timeline.packets << "\nsource_samples=" << pcm.size()
        << "\nfirst_source_frame=" << first << "\nlast_source_frame_exclusive=" << last
        << "\nfirst_sample_utc=" << timeline.origin + first / rate
        << "\nlast_sample_exclusive_utc=" << timeline.origin + last / rate
        << "\noutput_samples=" << last - first
        << (held ? "\nminimum_predicted_if_hz=" : "\nminimum_predicted_usb_hz=") << minimum
        << (held ? "\nmaximum_predicted_if_hz=" : "\nmaximum_predicted_usb_hz=") << maximum
        << "\nassumed_packet_latency_s=0\nfitted_clock_correction_s=0\nfitted_frequency_correction_hz=0\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
