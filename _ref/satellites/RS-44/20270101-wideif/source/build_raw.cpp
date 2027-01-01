#include "matrix_field_capture.hpp"
#include "gui/matrix/satellite_if_plan.hpp"
#include "search_fft.hpp"

#include <array>
#include <bit>
#include <complex>
#include <numbers>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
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
    double dial_hz() const { return dial.value(); }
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

class MeasuredResponse {
    std::vector<std::pair<double,double>> rows;
public:
    explicit MeasuredResponse(const fs::path& file) {
        std::ifstream in(file);
        std::string line;
        if(!std::getline(in,line)||line!=
            "Offset_Hz,5MHz_dB,10MHz_dB,combined_dB,resample_low_dB,resample_high_dB")
            throw std::runtime_error("invalid measured response header");
        while(std::getline(in,line)) {
            std::replace(line.begin(),line.end(),',',' ');
            std::istringstream fields(line);
            double offset, five, ten, combined, low, high;
            if(!(fields>>offset>>five>>ten>>combined>>low>>high)||
               !std::isfinite(offset)||!std::isfinite(combined)||
               (!rows.empty()&&offset!=rows.back().first+10.))
                throw std::runtime_error("invalid measured response row");
            std::string extra;
            if(fields>>extra)throw std::runtime_error("trailing measured response fields");
            rows.emplace_back(offset,combined);
        }
        if(!in.eof()||rows.size()!=2041||rows.front().first!=-10200.||rows.back().first!=10200.)
            throw std::runtime_error("measured response must cover -10200..10200 Hz in 10 Hz steps");
    }
    double voltage(double offset) const {
        if(offset<rows.front().first||offset>rows.back().first)return 0.;
        const double position=(offset-rows.front().first)/10.;
        const auto first=std::min(rows.size()-2,static_cast<std::size_t>(position));
        const double db=std::lerp(rows[first].second,rows[first+1].second,position-first);
        return std::pow(10.,db/20.);
    }
};

// Linear convolution with a centered analytic FIR. Its real spectral
// amplitude is the measured voltage response, so its phase is zero before
// the explicit frequency translation. FFT blocking changes no timestamps.
// Reuse the native application's FFT, with FP32 samples/products/sums.
class MeasuredIf {
    using Complex=std::complex<float>;
    static constexpr std::size_t radius=2048, design_size=32768, block_size=16384;
    static constexpr std::size_t valid_size=block_size-2*radius;
    static constexpr double tau=2*std::numbers::pi;
    MeasuredResponse response;
    HeldIf placement;
    datapump::modem::detail::search_fft::FloatPlan fft_plan{design_size};
    std::vector<Complex> taps=std::vector<Complex>(2*radius+1);
    std::vector<Complex> transfer=std::vector<Complex>(block_size);
    std::vector<Complex> buffer=std::vector<Complex>(block_size);
    std::ofstream audit;
    std::optional<double> dial;
    std::optional<std::size_t> cache_first;
    double phase=0.,step=0.,translate=0.,rf_shift;

    double expected_voltage(double original_hz) const {
        if(original_hz<90.||original_hz>23000.)return 0.;
        return response.voltage(original_hz+translate-12000.);
    }
    double realized_voltage(double original_hz) const {
        std::complex<double> total{};
        for(std::size_t j=0;j<taps.size();++j) {
            const auto k=static_cast<double>(j)-radius;
            total+=std::complex<double>(taps[j])*std::polar(1.,-tau*original_hz*k/rate);
        }
        return std::abs(total)/2.;
    }
    void design(double utc) {
        std::vector<Complex> spectrum(design_size);
        for(std::size_t j=1;j<design_size/2;++j) {
            const double f=rate*j/design_size;
            spectrum[j]=float(2.*expected_voltage(f));
        }
        datapump::modem::detail::search_fft::fft(spectrum,true,fft_plan);
        for(std::size_t j=0;j<taps.size();++j) {
            const auto k=static_cast<std::ptrdiff_t>(j)-static_cast<std::ptrdiff_t>(radius);
            const auto index=k>=0?static_cast<std::size_t>(k):design_size-static_cast<std::size_t>(-k);
            const double window=.5+.5*std::cos(std::numbers::pi*double(k)/radius);
            taps[j]=spectrum[index]*float(window);
        }
        std::fill(transfer.begin(),transfer.end(),Complex{});
        std::copy(taps.begin(),taps.end(),transfer.begin());
        datapump::modem::detail::search_fft::fft(transfer,false,fft_plan);
        for(double offset:{-10000.,-9000.,-8500.,-8000.,-7000.,-5000.,-3000.,-1000.,
                           0.,1000.,3000.,4000.,5000.,6800.,8000.,8500.,9000.,10000.}) {
            const double original=12000.+offset-translate;
            const double wanted=expected_voltage(original),realized=realized_voltage(original);
            audit<<std::setprecision(17)<<utc<<','<<*dial<<','<<rf_shift<<','<<offset<<','<<original<<','
                 <<int(original>=90.&&original<=23000.)<<',';
            if(wanted>0)audit<<20.*std::log10(wanted);
            audit<<','<<20.*std::log10(std::max(realized,1.e-30))<<',';
            if(wanted>0)audit<<20.*std::log10(realized/wanted);
            audit<<'\n';
        }
        audit.flush();
        if(!audit)throw std::runtime_error("measured response audit write failed");
    }
public:
    MeasuredIf(const fs::path& file,const fs::path& audit_file,double shift)
        :response(file),audit(audit_file),rf_shift(shift) {
        if(!audit)throw std::runtime_error("cannot create measured response audit");
        audit<<"utc,dial_hz,rf_reference_shift_hz,if_offset_hz,original_usb_hz,source_available,"
               "expected_voltage_gain_db,realized_voltage_gain_db,error_db\n";
    }
    double place(double utc,double rf) {
        const double center=placement.place(utc,rf);
        if(!dial||*dial!=placement.dial_hz()) {
            dial=placement.dial_hz();
            // The deliberate RF shift precedes the measured IF attenuation.
            translate=receiver_dial+12000.-*dial+rf_shift;
            step=tau*translate/rate;
            cache_first.reset();
            design(utc);
            std::cout<<std::setprecision(17)<<"modeled_rf_reference_shift_hz="<<rf_shift
                     <<" actual_if_center_hz="<<center+rf_shift<<'\n';
        }
        return center;
    }
    float sample(const std::vector<std::int16_t>& pcm,std::size_t frame) {
        if(!cache_first||frame<*cache_first||frame>=*cache_first+valid_size) {
            if(frame<radius||frame-radius+block_size>pcm.size())
                throw std::runtime_error("missing measured FIR context");
            for(std::size_t j=0;j<block_size;++j)buffer[j]=pcm[frame-radius+j]/32768.f;
            datapump::modem::detail::search_fft::fft(buffer,false,fft_plan);
            for(std::size_t j=0;j<block_size;++j)buffer[j]*=transfer[j];
            datapump::modem::detail::search_fft::fft(buffer,true,fft_plan);
            cache_first=frame;
        }
        const auto z=buffer[2*radius+frame-*cache_first];
        const float result=float(z.real()*std::cos(phase)-z.imag()*std::sin(phase));
        phase=std::remainder(phase+step,tau);
        return result;
    }
    void check_response(double utc,std::ostream& out) {
        constexpr std::size_t count=9600;
        std::vector<std::int16_t> tone(block_size+2*radius);
        for(double offset:{-10000.,-9000.,-8500.,-8000.,-7000.,-5000.,-3000.,-1000.,
                           0.,1000.,3000.,4000.,5000.,6800.,8000.,8500.,9000.,10000.}) {
            const double frequency=12000.+offset-translate;
            const double wanted=expected_voltage(frequency);
            if(!wanted)continue;
            for(std::size_t j=0;j<tone.size();++j)
                tone[j]=static_cast<std::int16_t>(std::lround(8192.*std::cos(tau*frequency*j/rate)));
            phase=0.;cache_first.reset();
            double re=0.,im=0.;
            for(std::size_t j=0;j<count;++j) {
                const double value=sample(tone,radius+j);
                const double angle=tau*(12000.+offset)*j/rate;
                re+=value*std::cos(angle);im+=value*std::sin(angle);
            }
            const double measured=std::hypot(re,im)*2./count/.25;
            const double realized=realized_voltage(frequency);
            const double difference=20.*std::log10(measured/realized);
            out<<std::setprecision(17)<<utc<<','<<*dial<<','<<rf_shift<<','<<offset<<','<<frequency<<','
               <<20.*std::log10(wanted)<<','<<20.*std::log10(realized)<<','
               <<20.*std::log10(measured)<<','<<difference<<'\n';
            if(!std::isfinite(difference)||std::abs(difference)>.01)
                throw std::runtime_error("FP32 FFT convolution disagrees with FIR response on a public test tone");
        }
        phase=0.;cache_first.reset();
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
    const double fixed_min = 12000. + high + uncertainty + half_span + guard - if_high;
    const double fixed_max = 12000. + low - uncertainty - half_span - guard - if_low;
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
        << "\nlow_guarded_if_at_minimum_dial_hz=" << 12000.+low-fixed_min-uncertainty-half_span-guard
        << "\nhigh_guarded_if_at_minimum_dial_hz=" << 12000.+high-fixed_min+uncertainty+half_span+guard
        << "\nlow_guarded_if_at_maximum_dial_hz=" << 12000.+low-fixed_max-uncertainty-half_span-guard
        << "\nhigh_guarded_if_at_maximum_dial_hz=" << 12000.+high-fixed_max+uncertainty+half_span+guard
        << "\nmaximum_fitting_symmetric_center_uncertainty_hz="
        << .5 * (if_high - if_low - (high - low)) - half_span - guard << '\n';
}

int main(int argc, char** argv) try {
    if(argc==5&&std::string_view(argv[1])=="--check-measured-if") {
        const auto points=orbit(fs::path(argv[3])/"LV.orbit");
        std::ofstream out(argv[4]);
        if(!out)throw std::runtime_error("cannot create response check output");
        out<<"utc,dial_hz,rf_reference_shift_hz,if_offset_hz,original_usb_hz,expected_voltage_gain_db,"
             "fir_voltage_gain_db,tone_voltage_gain_db,fft_minus_fir_db\n";
        for(double shift:{-2500.,0.,2500.}) {
            const auto audit=std::string(argv[4])+"."+std::to_string(int(shift))+".fir.csv";
            MeasuredIf radio(argv[2],audit,shift);
            // These are the three placement instants produced by the
            // public orbital model in this excerpt, independent of DATA.
            for(double utc:{1798766980.,1798767162.3000002,1798767370.8000002}) {
                radio.place(utc,model(points,utc).first);
                radio.check_response(utc,out);
            }
        }
        if(!out)throw std::runtime_error("response check output failed");
        return 0;
    }
    if (argc == 6 && std::string_view(argv[1]) == "--geometry") {
        geometry(argv[2], std::stod(argv[3]), std::stod(argv[4]), std::stod(argv[5]));
        return 0;
    }
    int first_arg=1;
    bool held=false;
    std::optional<fs::path> measured_csv;
    double rf_shift=0.;
    if(argc>1&&std::string_view(argv[1])=="--held-if") {held=true;++first_arg;}
    else if(argc>2&&std::string_view(argv[1])=="--measured-if") {
        measured_csv=argv[2];first_arg=3;
        if(argc-first_arg==3||argc-first_arg==5) {
            rf_shift=std::stod(argv[first_arg++]);
            if(!std::isfinite(rf_shift)||std::abs(rf_shift)>10000.)
                throw std::runtime_error("invalid modeled RF reference shift");
        }
    }
    const auto remaining=argc-first_arg;
    if (remaining != 2 && remaining != 4)
        throw std::runtime_error("Usage: build_raw [--held-if] ORIGINAL_PASS_DIRECTORY OUTPUT_DIRECTORY [START_UTC END_UTC]\n"
            "       build_raw --measured-if CSV [RF_REFERENCE_SHIFT_HZ] ORIGINAL_PASS_DIRECTORY OUTPUT_DIRECTORY [START_UTC END_UTC]\n"
            "       build_raw --check-measured-if CSV ORIGINAL_PASS_DIRECTORY OUTPUT.csv\n"
            "       build_raw --geometry ORIGINAL_PASS_DIRECTORY START_UTC END_UTC UNCERTAINTY_HZ");
    const fs::path original = argv[first_arg], output = argv[first_arg+1];
    const double requested_start = remaining == 4 ? std::stod(argv[first_arg+2]) : 1798766980.;
    const double requested_end = remaining == 4 ? std::stod(argv[first_arg+3]) : 1798767850.;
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
    std::unique_ptr<MeasuredIf> measured;
    if(measured_csv)measured=std::make_unique<MeasuredIf>(*measured_csv,output/"realized-response.csv",rf_shift);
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
        const double center = measured ? measured->place(utc,rf) : held ? radio.place(utc,rf) : rf - receiver_dial;
        minimum = std::min(minimum, center);
        maximum = std::max(maximum, center);
        const auto offset = frame - first;
        map << sequence++ << '\t' << frame << '\t' << utc << '\t' << 1. / rate
            << "\t2\t" << timeline.p99_minus_p01 << "\t0\t0\t" << offset << '\t' << count
            << "\t1\t" << center - 12000. << '\t' << slew << '\t' << utc + count / rate + 1.e-5
            << "\t0\t1\t0\t-3000\t3000\t0\t1000\t0\t" << pass_end
            << "\t0\t0\t0\t" << center << '\n';
        for (std::uint64_t i = 0; i < count; ++i)
            float_le(audio,measured ? measured->sample(pcm,frame+i) : held ? radio.sample(pcm,frame+i) : pcm[frame+i]/32768.f);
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
        << (held||measured ? "\nminimum_predicted_if_hz=" : "\nminimum_predicted_usb_hz=") << minimum
        << (held||measured ? "\nmaximum_predicted_if_hz=" : "\nmaximum_predicted_usb_hz=") << maximum
        << "\nmodeled_rf_reference_shift_hz="<<rf_shift
        << "\nassumed_packet_latency_s=0\nfitted_clock_correction_s=0\nfitted_frequency_correction_hz=0\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
