// Offline, known-schedule spectrometry for archived NM and NY recordings.
// Run from comparison/ as described in data-method.md. No receiver search or radio I/O.
#include "matrix_field_capture.hpp"
#include "gui/matrix/satellite_link.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/modem.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <span>
#include <string>

namespace {
using namespace datapump;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;
using namespace std;
constexpr double tau = 2 * numbers::pi;
constexpr int tones = 96;
struct Event {
    double utc, watts, first_utc, correction, residual;
    string_view stream = {};
    size_t bytes = 0;
};
// First sample from each native log. Offsets and clock corrections from margin-live-events.csv.
constexpr Event nm[] = {
    {1798496535.552, 35,   1798495904.1289, .176, 1622},
    {1798496575.488, 17.5, 1798495904.1291, .176, 1559},
    {1798496627.712, 8.75, 1798495904.1296, .192, 1481},
    {1798496713.728, 35,   1798495904.1311, .192, 1396}
};

// Preselected unverified 4.9 W attempt. Interpolate only from the bounding
// NM openings. The first-sample estimate belongs to this attempt's own log.
constexpr double fraction = 52224. / 86016.; // elapsed and total milliseconds
constexpr Event missed[] = {
    {1798496679.936, 4.9, 1798495904.1306,
     lerp(nm[2].correction, nm[3].correction, fraction),
     lerp(nm[2].residual, nm[3].residual, fraction)}
};

// NY prefix table (blind1 and blind2) and winning FSK bins in ranking.tsv.
constexpr Event ny[] = {
    {1798452495.360, 35, 1798452204.0038333, .080, 1931.250, "NYssb-01", 1857053},
    {1798452609.024, 35, 1798452557.0238335, .080, 2446.875, "NYssb-02", 607391}
};

Profile field_profile() {
    const auto catalog = satellite::catalog();
    const auto mode = ranges::find(catalog, 39444, &satellite::Mode::norad);
    if (mode == catalog.end()) throw runtime_error("AO-73 unavailable");
    SatelliteSettings settings;
    settings.fill_pass = true;
    for (auto plan : pass_receive_plans(*mode, 435142000., settings)) {
        auto& p = plan.profile;
        if (abs(plan.word_seconds - 3.072) > 1e-6) continue;
        p.fec_channel = FecChannel::parse("0");
        p.validate();
        if (p.tone_count() != tones || p.fsk_rate_hz() != 31.25 ||
            p.position_count() != 32 || p.tone_spacing_hz() != 62.5 || p.copies != 3)
            throw runtime_error("unexpected field grid");
        return p;
    }
    throw runtime_error("3.072 s calendar unavailable");
}

array<double, tones> audio_grid(const Profile& p, double utc) {
    const auto start = UtcTime(chrono::milliseconds(llround(utc * 1000)));
    const auto schedule = make_utc_opening_schedule(p, Crypto::amateur(), utc_opening_address(start, p));
    if (schedule.tones.size() != tones) throw runtime_error("unexpected opening size");
    array<double, tones> freq{};
    for (int i = 0; i < tones; ++i)
        freq[i] = p.position_hz(schedule.tones[i].position[1004 ^ schedule.word_mask]);
    return freq;
}

struct Recording {
    vector<int16_t> pcm;
    int rate = 48000;
    vector<matrix_field::DialPoint> dials;
    vector<matrix_field::OrbitPoint> orbit_data;
    double epoch{};
    Recording() {
        pcm = matrix_field::read_adpcm("../captures/NM-wide-1.adpcm");
        ifstream monitor("../captures/NM-wide.monitor");
        string line, site, session, action;
        double ms, hz;
        while (getline(monitor, line)) {
            istringstream record(line);
            if (record >> ms >> site >> session >> action && action == "dial" && record >> hz)
                dials.push_back({ms / 1000. + .115, hz});
        }
        if (dials.empty()) throw runtime_error("no receiver dial reference");
        ifstream orbit("../orbits/NM.orbit.tsv");
        getline(orbit, line);
        double utc, az, el, km, velocity, sun;
        while (orbit >> utc >> az >> el >> km >> velocity >> sun) {
            if (orbit_data.empty()) epoch = utc;
            if (utc != epoch + orbit_data.size()) throw runtime_error("orbit gap");
            orbit_data.push_back({velocity});
        }
        if (orbit_data.size() < 2) throw runtime_error("no orbit");
    }
    explicit Recording(const Event& e) : rate(12000) {
        const string archive = "../../ao73-matrix-20261228/";
        const auto prefix = archive + "captures/" + string(e.stream);
        pcm = matrix_field::read_adpcm(prefix + ".adpcm", e.bytes);
        dials = matrix_field::read_dials(prefix + "-dial.tsv");
        ifstream orbit(archive + "orbits/NY.tsv");
        double utc, hz, el, uplink, sun;
        while (orbit >> utc >> hz >> el >> uplink >> sun) {
            if (orbit_data.empty()) epoch = utc;
            if (utc != epoch + orbit_data.size()) throw runtime_error("orbit gap");
            orbit_data.push_back({hz});
        }
        if (orbit_data.size() < 2) throw runtime_error("no orbit");
    }
    vector<complex<double>> mix(const Event& e, double offset, double tone_hz, int n,
                                bool hann) const {
        vector<complex<double>> y(n);
        const auto first = llround((e.utc - e.first_utc - e.correction + offset) * rate);
        double phase = 0;
        size_t d = 0;
        for (int i = 0; i < n; ++i) {
            const double t = e.first_utc + (first + i) / double(rate);
            while (d + 1 < dials.size() && dials[d+1].utc <= t) ++d;
            const double track = matrix_field::interpolated_center(orbit_data, epoch, t);
            const double center = tone_hz + (e.stream.empty()
                ? (145958000. + e.residual) * (1 - track / 299792.458)
                : track + e.residual);
            const double w = hann ? .5 - .5 * cos(tau * (i + .5) / n) : 1.;
            y[i] = double(pcm.at(first + i)) * w * polar(1., phase);
            phase += tau * (dials[d].hz - center) / rate;
        }
        return y;
    }
    vector<complex<double>> window(const Event& e, double offset, double tone_hz) const {
        return mix(e, offset + .002, tone_hz, rate * 28 / 1000, true);
    }
};

// Listen to all five bursts at the same gain. The mixed 48 kHz input is
// filtered before decimation, then translated to 1500 Hz for playback.
void listen() {
    const Recording rx;
    constexpr int out_rate = 8000, half = 192;
    array<double, 2 * half + 1> filter{};
    for (int k = -half; k <= half; ++k) {
        const double x = tau * 1200. * k / rx.rate;
        const double a = numbers::pi * k / half;
        filter[k + half] = (k == 0 ? 1. : sin(x)/x) * (.42 + .5*cos(a) + .08*cos(2*a));
    }
    vector<float> out;
    float peak = 0;
    for (const auto& e : {nm[0], nm[1], nm[2], missed[0], nm[3]}) {
        const auto audio = rx.mix(e, -1. - double(half)/rx.rate, 0., 9 * rx.rate + 2*half, false);
        for (int i = 0; i < 9 * out_rate; ++i) {
            complex<double> baseband{};
            for (size_t k = 0; k < filter.size(); ++k)
                baseband += filter[k] * audio[size_t(i) * (rx.rate / out_rate) + k];
            const double fade = min({1., i / 80., (9 * out_rate - 1 - i) / 80.});
            out.push_back(float(fade * real(baseband * polar(1., tau * 1500. * i / out_rate))));
            peak = max(peak, abs(out.back()));
        }
        out.insert(out.end(), out_rate, 0.f);
    }
    if (!(peak > 0)) throw runtime_error("empty listening copy");
    for (auto& sample : out) sample *= .63f / peak;
    modem::write_wav(cout, out, out_rate);
}

// Midpoint quadrature over exactly 100 Hz. The nine samples are correlated.
using Bands = array<double, 5>;
Bands power(const vector<complex<double>>& x, int rate) {
    Bands sums{};
    for (int band = -2; band <= 2; ++band) for (int bin = -4; bin <= 4; ++bin) {
        const auto step = polar(1., -tau * (250. * band + bin * (100. / 9)) / rate);
        complex<double> acc{};
        for (const auto& sample : x) acc = acc * step + sample;
        // Reversed summation changes the sign of the analysis frequency.
        sums[2-band] += norm(acc) / 9;
    }
    return sums;
}

double band_ratio(const Bands& sums, int side = 1) { return 2*sums[2]/(sums[2-side]+sums[2+side]); }
double db(double x) { return 10 * log10(x); }
void excess(ostream& out, const Bands& sums, int side = 1) {
    const double r = band_ratio(sums, side);
    if (r > 1) out << db(r-1);
}
} // namespace

int main(int argc, char** argv) try {
    const string_view site = argc > 1 ? argv[1] : "";
    if (argc == 2 && site == "NM-audio") {
        listen();
        return cout.flush() ? 0 : 1;
    }
    const bool diagnostic = site == "NM-miss";
    if (argc != 3 || (site != "NM" && site != "NY" && !diagnostic))
        throw runtime_error("usage: data-snr NM|NY|NM-miss per-tone-output.csv > summary.csv");
    const auto profile = field_profile();
    const bool morning = site == "NY";
    const span<const Event> events = diagnostic ? span<const Event>(missed) :
        morning ? span<const Event>(ny) : span<const Event>(nm);
    ofstream detail(argv[2]);
    if (!detail) throw runtime_error("cannot open per-tone output");
    detail << "opening_unix,tone_index,tone_offset_hz,minus500,minus250,center,plus250,plus500\n";
    cout << "opening_unix,tx_setting_nominal_w,";
    if (diagnostic)
        cout << "assumed_residual_hz,assumed_clock_correction_s,center_over_flanks_db,"
                "far_contrast_db,early4ms_contrast_db,late4ms_contrast_db,";
    else
        cout << "snr_100hz_db,center_over_flanks_db,far_snr_100hz_db,"
                "early4ms_snr_100hz_db,late4ms_snr_100hz_db,";
    cout << "blank_m2_db,blank_m1_db,blank_p3_db,blank_p4_db\n";
    auto analyze = [&](const Event& e, const Recording& rx) {
        const auto grid = audio_grid(profile, e.utc);
        auto measure = [&](double offset) {
            Bands sum{};
            for (int i = 0; i < tones; ++i) {
                const auto b = power(rx.window(e, i * .032 + offset, grid[i]), rx.rate);
                for (size_t j = 0; j < b.size(); ++j) sum[j] += b[j];
                if (offset == 0.) {
                    detail << fixed << setprecision(3) << e.utc << ',' << i << ',' << grid[i];
                    for (double v : b) detail << ',' << scientific << setprecision(9) << v;
                    detail << '\n';
                }
            }
            return sum;
        };
        const auto on = measure(0.);
        cout << fixed << setprecision(3) << e.utc << ',' << e.watts << ',' << setprecision(5);
        if (diagnostic) {
            // Report only raw contrasts, even when an excess happens to be positive.
            cout << e.residual << ',' << e.correction << ',' << db(band_ratio(on))
                 << ',' << db(band_ratio(on, 2));
            for (double dt : {-.004, .004}) cout << ',' << db(band_ratio(measure(dt)));
        } else {
            excess(cout, on);
            cout << ',' << db(band_ratio(on)) << ',';
            excess(cout, on, 2);
            for (double dt : {-.004, .004}) { cout << ','; excess(cout, measure(dt)); }
        }
        for (int i : {-2,-1,3,4}) cout << ',' << db(band_ratio(measure(i * 3.072)));
        cout << endl;
    };
    if (morning) {
        for (const auto& e : events) analyze(e, Recording(e));
    } else {
        const Recording rx;
        for (const auto& e : events) analyze(e, rx);
    }
    if (!detail.flush() || !cout) throw runtime_error("output failed");
    return 0;
} catch (const exception& ex) {
    cerr << ex.what() << '\n';
    return 1;
}
