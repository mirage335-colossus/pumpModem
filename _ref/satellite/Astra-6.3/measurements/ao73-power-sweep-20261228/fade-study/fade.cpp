// Offline AO-73 sensitivity check using the native satellite receiver.
#include "matrix_field_capture.hpp"
#include "gui/matrix/satellite_link.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/receiver.hpp"
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {
using namespace std;
using namespace datapump;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;
using namespace matrix_field;

// Reconstruct the historical 8.75 W NM noise-study excerpt, as specified in
// ../replay.md. Pass the decompressed packet table via standard input.
void project_nm(const fs::path& archive) {
    constexpr int rate = 48000, half = 192, frames = 30 * rate;
    vector<double> epochs;
    string line, site, session, kind;
    getline(cin, line);
    size_t bytes = 0;
    double ms, hz;
    for (int row = 0; row < 19135; ++row) {
        if (!(cin >> ms >> bytes >> hz)) throw runtime_error("short NM packet prefix");
        const auto n = 2 * (bytes / 1009 * 1001 + max(0, int(bytes % 1009) - 8));
        epochs.push_back(ms / 1000. - double(n) / rate);
    }
    if (bytes != 20414314) throw runtime_error("wrong NM packet prefix");
    sort(epochs.begin(), epochs.end());
    const double t0 = epochs[epochs.size()/100] - .170;
    const auto pcm = read_adpcm(archive / "captures/NM-wide-1.adpcm", bytes);
    vector<DialPoint> dials;
    ifstream monitor(archive / "captures/NM-wide.monitor");
    while (getline(monitor, line)) {
        istringstream row(line);
        if (row >> ms >> site >> session >> kind && kind == "dial" && row >> hz)
            dials.push_back({ms / 1000. + .115, hz});
    }
    if (dials.empty()) throw runtime_error("no NM dials");
    ifstream orbit(archive / "orbits/NM.orbit.tsv");
    getline(orbit, line);
    double utc, az, el, km, velocity, sun, epoch = 0.;
    vector<OrbitPoint> track;
    while (orbit >> utc >> az >> el >> km >> velocity >> sun) {
        if (track.empty()) epoch = utc;
        if (utc != epoch + track.size()) throw runtime_error("orbit gap");
        track.push_back({velocity});
    }
    if (track.size() < 2) throw runtime_error("missing orbit");
    vector<Complex> mixed(frames + 2*half);
    const auto start = llround((1798496622. - t0)*rate) - half;
    double phase = 0.;
    size_t dial = 0;
    for (size_t i = 0; i < mixed.size(); ++i) {
        const auto k = start + i;
        const double t = t0 + double(k)/rate;
        while (dial + 1 < dials.size() && dials[dial+1].utc <= t) ++dial;
        const double freq = 145959481. * (1. - interpolated_center(track,epoch,t)/299792.458);
        const double x = pcm.at(k)/16384.f;
        mixed[i] = Complex(x*cos(phase), x*sin(phase));
        phase += 2*pi * (dials[dial].hz - freq)/rate;
        if (abs(phase) > pi) phase = remainder(phase,2*pi);
    }
    array<float,2*half> fir{};
    for (int k = 0; k < 2*half; ++k) {
        const double u = k - (half-1), a = 2*pi*1925*u/rate, w = pi*u/half;
        fir[k] = 2.*1925/rate * (a == 0 ? 1. : sin(a)/a) * (.42+.5*cos(w)+.08*cos(2*w));
    }
    vector<Complex> y(frames/6);
    double energy = 0.;
    for (size_t j = 0; j < y.size(); ++j) {
        for (size_t k = 0; k < fir.size(); ++k) y[j] += mixed[6*j+1+k]*fir[k];
        energy += norm(y[j]);
    }
    if (!(energy > 0) || !isfinite(energy)) throw runtime_error("bad NM energy");
    for (auto& z : y) z /= float(sqrt(energy/y.size()));
    if (!cout.write(reinterpret_cast<const char*>(y.data()),y.size()*sizeof(Complex)))
        throw runtime_error("NM write failed");
}

LinkPlan field_plan() {
    const auto catalog = satellite::catalog();
    const auto mode = ranges::find(catalog, 39444, &satellite::Mode::norad);
    if (mode == catalog.end()) throw runtime_error("AO-73 unavailable");
    SatelliteSettings settings;
    settings.fill_pass = true;
    auto plans = pass_receive_plans(*mode,435142000.,settings);
    for (auto& plan : plans) {
        if (abs(plan.word_seconds - 3.072) > 1e-6) continue;
        auto& p = plan.profile;
        p.fec_channel = FecChannel::parse("0");
        p.validate();
        if (p.iq_rate() != 8000 || p.tone_count() != 96 || p.fsk_rate_hz() != 31.25 ||
            p.copies != 3 || p.mfsk_interleave_depth() != 5) throw runtime_error("field grid changed");
        auto& s = plan.search;
        s.compute = Compute::cpu;
        s.workers = 2;
        s.keep_detector = false;
        s.quiet_slots = 5;
        s.satellite_carrier_tracking = true;
        s.track_helper = false;
        s.clock_sync = ClockSync{};
        return plan;
    }
    throw runtime_error("field plan unavailable");
}

struct Event {
    const char* site;
    size_t samples;
    double epoch;
    int first_data_sample;
    uint64_t ordinal;
    double baseline_score;
};

void trials(const Event& e, const fs::path& file, const LinkPlan& plan) {
    ifstream f(file,ios::binary);
    vector<Complex> raw(e.samples);
    if (!f.read(reinterpret_cast<char*>(raw.data()),raw.size()*sizeof(Complex)) || f.peek()!=EOF)
        throw runtime_error("unexpected capture length");
    auto test = [&](string pattern, int erased, int first, int stride) {
        auto x = raw;
        for (int i = 0; i < erased; ++i) {
            const int j = e.first_data_sample + 256*(first + i*stride);
            copy_n(raw.begin()+j-112*256,256,x.begin()+j);
        }
        Receiver rx(plan.profile,Crypto::amateur(),plan.search);
        const double t = e.epoch + (pattern=="wrong_slot" ? 3.072 : 0.);
        rx.set_capture_utc(UtcTime(chrono::nanoseconds(llround(t*1e9))));
        vector<uint16_t> words;
        int hits=0, wrong=0, complete=0, other=0, receipts=0;
        double score=0.;
        for (size_t j = 0; j < x.size(); j += 16000) {
            auto block = span(x).subspan(j,min<size_t>(16000,x.size()-j));
            for (const auto& r : rx.push(block)) {
                ++receipts;
                if (r.decision == Decision::data && r.payload) {
                    words.push_back(*r.payload);
                    if (r.ordinal == e.ordinal && *r.payload == 1004) { ++hits; score=r.score; }
                    else ++wrong;
                }
                if (r.decision == Decision::complete) {
                    bool expected = false;
                    if (words.size()==1 && words[0]==1004 && hits==1 && r.ordinal==e.ordinal+5) {
                        const auto msg = decode_message(MessageKind::text,words);
                        expected = string(msg.text.begin(),msg.text.end())=="ab3pi";
                    }
                    if (expected) ++complete;
                    else ++other;
                    words.clear();
                }
            }
        }
        const auto gaps = rx.processing().input_gaps;
        cout << e.site << ',' << pattern << ',' << erased << ',' << first << ',' << stride
             << ',' << receipts << ',' << hits << ',' << wrong << ',' << complete << ',' << other
             << ',' << gaps << ',';
        if (hits) cout << fixed << setprecision(5) << score;
        cout << endl;
        if (pattern=="original" && (complete!=1 || abs(score-e.baseline_score)>.000005))
            throw runtime_error("baseline mismatch");
        if (gaps) throw runtime_error("input gap");
    };
    test("original",0,0,0);
    test("all",96,0,1);
    test("wrong_slot",0,0,0);
    for (const int n : {12,24,48}) {
        for (int start : {0,(96-n)/2,96-n}) test("contiguous",n,start,1);
        const int period = 96/n;
        for (int phase : {0,period/2,period-1}) {
            test("periodic",n,phase,period);
            if (phase==period-1) break;
        }
    }
}
}

int main(int argc, char** argv) try {
    if (argc==3 && string_view(argv[1])=="project-NM") project_nm(argv[2]);
    else if (argc==4 && string_view(argv[1])=="compare") {
        const auto plan=field_plan();
        cout << "site,mask,replaced_tones,first_tone,stride,receipts,expected_data,other_data,"
                "complete_ab3pi,other_complete,input_gaps,expected_data_score\n";
        trials({"NY",239530,1798452604.080,39552,585433792,11.88515},argv[2],plan);
        trials({"NM",240000,1798496622.192,44160,585448121,9.90457},argv[3],plan);
    } else throw runtime_error("expected project-NM archive_dir or compare NY.cf32 NM.cf32");
    return cout.flush() ? 0 : 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
