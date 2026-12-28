// SO-131's measured slow relaxation is a channel hypothesis. The
// receiver is not given the gain, relaxation, onset, phase or payload.
#include "matrix/coded_mfsk.hpp"
#include "datapump/crypto.hpp"

#include <array>
#include <iostream>
#include <numbers>
#include <random>

namespace {
using namespace datapump::matrix;
void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

constexpr unsigned ordinal = 17;

// Independent synthetic examples, away from the archived callsign,
// ordinal and timestamp. One lost stretch plus a slow bias ramp.
std::vector<Sample> distorted(const Profile& p, const datapump::Crypto& key, std::span<const unsigned> payload,
                              std::size_t onset, double gain, double tau) {
    const auto n = p.tone_samples();
    const unsigned width = payload.size();
    std::vector<DataTone> transmitted(width*p.tone_count());
    for (unsigned lane=0; lane<width; ++lane) {
        const auto schedule = make_schedule(p,key,ordinal+lane);
        for (unsigned i=0; i<schedule.tones.size(); ++i)
            transmitted[p.mfsk_interleaved_tone(lane,i,width)] =
                selected_tone(schedule.tones[i],payload[lane]^schedule.word_mask);
    }
    std::vector<Sample> iq((width+1)*p.max_word_samples()+onset+2*n+2048);
    std::mt19937 rng(1093);
    const auto noise = [&] { return float(double(rng())/4294967296.-.5); };
    for (auto& z : iq) z = {noise(),noise()};
    const auto decay = std::exp(-1./(p.iq_rate_hz()*tau));
    double previous = 0, response = 0;
    for (unsigned i=0; i<transmitted.size(); ++i) {
        const auto& t = transmitted[i];
        const auto hz = p.position_hz(t.position);
        response += hz - previous;
        previous = hz;
        double phase = .25*t.phase_quarters;
        for (unsigned k=0; k<n; ++k) {
            const auto at = i*n+k;
            if (i<12 || i>=25)
                iq[onset+at] += std::polar(.45f,float(2*std::numbers::pi*phase));
            phase += (-540.+4.*at/p.iq_rate_hz()+gain*response)/p.iq_rate_hz();
            response *= decay;
        }
    }
    return iq;
}

void check() {
    const auto key = datapump::Crypto::amateur();
    const Profile p{.copies=2,.waveform=Waveform::mid_15_62,.audio_carrier_hz=1850.,.coded_mfsk=true,
                    .mfsk_looks=10,.mfsk_blind_limit=1};
    Search s{.first_ordinal=ordinal,.ordinal_count=1,.quiet_slots=1,.carrier_radius_hz=290.f,.wide_offset_guard_hz=85.f,
             .workers=1,.compute=Compute::cpu,.keep_detector=false,.spread_bins=10,
             .acquisition_window_samples=unsigned(5*p.tone_samples()),.carrier_slew_hz_per_second=.05f,.mfsk_offset_windows=true};
    const auto ordinary = s;
    require(!s.so131_jump_recovery, "Enabled relay-specific search on unrelated links");
    s.so131_jump_recovery = true;
    require(detail::MfskBank::workspace(p,s)>detail::MfskBank::workspace(p,ordinary),
            "Missing SO-131 peak-history budget");
    std::array<std::uint8_t,64> a{}, b{};
    a.fill(0x53);
    b.fill(0x7c);
    const auto wrong_key=datapump::Crypto::from_independent_roots(a,b);
    const auto onset = 3*p.tone_samples()+79;
    for (const auto payload : {379u,822u}) {
        const auto iq = distorted(p,key,std::span(&payload,1),onset,payload==379 ? 1.36 : 1.04,
                                  payload==379 ? .48 : .67);
        require(Receiver(p,key,ordinary).push(iq).empty(), "Distorted fixture no longer isolates jump recovery");
        const auto split = onset+p.max_word_samples()+2*p.tone_samples();
        std::optional<Receipt> first;
        for (bool detector : {false,true}) {
            auto search = s;
            search.keep_detector = detector;
            Receiver rx(p,key,search);
            auto prefix = std::span(iq).first(split);
            std::vector<Receipt> receipts;
            while (!prefix.empty()) {
                const auto n=detector ? std::min<std::size_t>(631,prefix.size()) : prefix.size();
                const auto block=rx.push(prefix.first(n));
                receipts.insert(receipts.end(),block.begin(),block.end());
                prefix=prefix.subspan(n);
            }
            require(receipts.size()==1 && receipts[0].decision==Decision::data &&
                    receipts[0].payload==payload && receipts[0].ordinal==ordinal &&
                    receipts[0].so131_jumps && receipts[0].score>receipts[0].cutoff &&
                    receipts[0].cutoff>s.energy_cutoff_for(p,true) &&
                    !receipts[0].satellite_tracking_bins,
                    "SO-131 jump search failed or lost threshold charge");
            if (first) require(first->score==receipts[0].score && first->first_sample==receipts[0].first_sample,
                               "Ingress chunk boundaries changed SO-131 evidence");
            else first=receipts[0];
            const auto quiet=rx.push(std::span(iq).subspan(split));
            require(quiet.size()==1 && quiet[0].decision==Decision::complete &&
                    !quiet[0].so131_jumps && quiet[0].scored_through<=iq.size(),
                    "SO-131 did not close on observed quiet");
        }
        auto wrong = s;
        ++wrong.first_ordinal;
        require(Receiver(p,key,wrong).push(iq).empty(),"SO-131 accepted an unrelated address");
        require(Receiver(p,wrong_key,s).push(iq).empty(),"SO-131 accepted an unrelated key");
        auto clipped=iq;
        std::fill(clipped.begin()+onset+6*p.tone_samples(),clipped.end(),Sample{});
        require(Receiver(p,key,s).push(clipped).empty(),"SO-131 accepted an isolated short run");
        Receiver rx(p,key,s);
        require(rx.push(std::span(iq).first(split/2)).empty(),"SO-131 admitted a partial word");
        rx.discontinuity();
        require(rx.push(clipped).empty(),"SO-131 retained jump evidence across a gap");
        auto flat=modulate(p,make_schedule(p,key,ordinal),payload);
        flat.resize(flat.size()+2*p.tone_samples());
        const auto good=Receiver(p,key,s).push(flat);
        const auto control=Receiver(p,key,ordinary).push(flat);
        require(good.size()==control.size() && !good.empty() && good[0].decision==Decision::data &&
                !good[0].so131_jumps && good[0].payload==payload && good[0].score==control[0].score,
                "Jump search displaced ordinary admission");
    }

    const std::vector<Sample> carrier(2*p.max_word_samples(),Sample{1.f,0.f});
    require(Receiver(p,key,s).push(carrier).empty(),"Stationary carrier passed SO-131 admission");

    auto slow=p;
    slow.mfsk_looks=40;
    const unsigned payload=163;
    const auto tail=distorted(slow,key,std::span(&payload,1),onset,1.36,.59);
    const auto held=Receiver(slow,key,s).push(tail);
    require(held.size()==2 && held[0].so131_jumps && held[0].payload==payload &&
            held[1].decision==Decision::complete,"Lost SO-131 transitions across long relaxing holds");

    // Each lane visits different neighbours in every stripe. All five
    // words must survive the same physical gap without a cross-lane crib.
    auto interleaved=p;
    constexpr std::array page{379u,122u,793u,219u,571u};
    interleaved.copies=3;
    interleaved.mfsk_looks=4;
    interleaved.mfsk_blind_limit=page.size();
    s.acquisition_window_samples=unsigned(5*interleaved.tone_samples());
    const auto iq=distorted(interleaved,key,page,3*interleaved.tone_samples()+79,1.36,.45);
    const auto data=Receiver(interleaved,key,s).push(iq);
    require(data.size()==page.size(),"Incomplete or spurious SO-131 interleaved group");
    for (unsigned i=0; i<page.size(); ++i)
        require(data[i].decision==Decision::data && data[i].so131_jumps &&
                data[i].mfsk_depth==page.size() && data[i].payload==page[i],
                "SO-131 jump recovery mixed interleaved lanes");
}
} // namespace

int main() try {
    check();
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
