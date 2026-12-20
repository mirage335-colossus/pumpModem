#include "datapump/legacy/sos.hpp"
#include "datapump/legacy/modem.hpp"
#include "legacy_morse_fixture.hpp"
#include "legacy_practice_sos.hpp"
#include "legacy_recordings.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump::legacy;
using morse_fixture::key;
void check(bool ok,const std::string& message) {if(!ok)throw std::runtime_error(message);}

void draft_distress() {
    using D=DistressCall;
    for(const auto mode:{Mode::morse,Mode::bpsk31,Mode::olivia4_2000}) {
        for(const auto text:{"SOS","sOs","CQ SOS TEST","S.O.S.","S/O/S","S O S","S-OS",
                             "<SOS>","🆘","S\nO\tS","SOS SOS","SOSOS","SOSSOS","SOSSOSSOS"})
            check(distress_call(text,mode)==D::sos,"Missed SOS draft "+std::string(text));
        for(const auto text:{"MAYDAY","may day","M.A.Y.D.A.Y","MAYDAYMAYDAY","CQ MAYDAY ship"})
            check(distress_call(text,mode)==D::mayday,"Missed MAYDAY draft "+std::string(text));
        for(const auto text:{"...---...","... --- ...",". . . - - - . . .","···–––···",
                             "...---......---...","...---......---......---...",
                             "…---…","… ——— …","…---……---…"})
            check(distress_call(text,mode)==D::prosign,"Missed prosign draft "+std::string(text));
        for(const auto text:{"","ordinary text","ASOS","SOSK","ISOSCELES","S O SK",
                             "maydays","MAYDAYZ","Xmayday","SOSO","....---....",
                             "...---....","…---….","····–––····"})
            check(distress_call(text,mode)==D::none,"Unexpected distress in "+std::string(text));
        check(distress_call("MAYDAY then SOS",mode)==D::mayday,"Wrong first distress call");
    }
    for(const auto text:{"VMS","VMSVMS","EEE TTT EEE","I E T T T I E","3B","S:","EI:","IE:","EEE:"})
        check(distress_call(text,Mode::morse)==D::prosign,"Missed keyed prosign "+std::string(text));
    check(distress_call("VMS",Mode::bpsk31)==D::none,"Morse-only check affected PSK");
    check(distress_call("VMSVMSK",Mode::morse)==D::none,"Embedded group triggered Morse warning");
    check(distress_call("ISOSCELES",Mode::morse)==D::none,"Embedded Morse marks triggered warning");
    check(distress_call(std::string(32768,' '),Mode::morse)==D::none,"Whitespace triggered warning");
    check(distress_call("S"+std::string(200,' ')+"O"+std::string(200,' ')+"S",Mode::bpsk31)==D::sos,
          "Long separators prevented SOS detection");
    check(distress_call("..."+std::string(200,' ')+"---"+std::string(200,' ')+"...",Mode::morse)==D::prosign,
          "Long separators prevented prosign detection");
    check(distress_call("EEE"+std::string(200,' ')+"TTT"+std::string(200,' ')+"EEE",Mode::morse)==D::prosign,
          "Long separators prevented keyed prosign detection");
}

// Independent keying supplies only audio to the search, never the tuned
// frequency, WPM, timing, alphabet or output of the regular Morse receiver.
struct Scan {
    std::vector<SosMatch> found;
    SosSearch search{[this](const SosMatch& match){found.push_back(match);}};
    void drain() {while(search.step()){}}
    void feed(std::span<const float> audio) {
        while(!audio.empty()) {
            const auto n=std::min<std::size_t>(137,audio.size());
            search.push(audio.first(n));
            drain();
            audio=audio.subspan(n);
        }
    }
};

SosMatch single(std::span<const float> audio,const std::string& name) {
    Scan scan;
    scan.search.enable(true);
    scan.feed(audio);
    check(scan.found.size()==1,name+" produced "+std::to_string(scan.found.size())+" matches");
    return scan.found.front();
}
void timing() {
    for(double wpm:{5.,18.,35.,50.})for(bool spelled:{false,true}) {
        const double hz=spelled?2371.3:681.7;
        const unsigned lead=1200;
        const auto source=key("SOS",wpm,{.character_gap=spelled?3.:1.,.carrier=hz,.lead=lead});
        const auto name=std::to_string(wpm)+" WPM "+(spelled?"spelled":"joined");
        const auto match=single(source.pcm,name);
        const auto tolerance=sample_rate*(.6/wpm+.010);
        check(std::abs(match.carrier_hz-hz)<8,name+" located wrong frequency");
        check(std::abs(double(match.sample_begin)-lead)<tolerance&&
              std::abs(double(match.sample_end)-source.ends.back())<tolerance,
              name+" misplaced audio interval "+std::to_string(match.sample_begin)+".."+
              std::to_string(match.sample_end));
    }
    single(key("SOS",16,{.character_gap=1,.hand=true,.reset_phase=true}).pcm,"uneven keying");

    // Three dots between complete prosigns and just over three dots of
    // actual silence at the end. The detector receives no EOF notification.
    auto repeated=key("SOS SOS",20,{.character_gap=1,.word_gap=3,.carrier=975.5});
    repeated.pcm.resize(repeated.ends.back()+3*480+sample_rate/10);
    Scan scan;
    scan.search.enable(true);
    scan.feed(repeated.pcm);
    check(scan.found.size()==2&&scan.found.front().sample_end<scan.found.back().sample_begin,
          "repeated prosigns merged, duplicated or missed");
}

void spacing() {
    // SOS can be a whole word within a longer transmission. Use the
    // timing of an S (five dots), word gaps and unequal pauses.
    const std::string prefix="CQ ",suffix=" TEST";
    for(auto call:{"SOS","S OS","SO S","S O S"}) {
        auto recording=key(prefix+call+suffix,18,{.character_gap=3,.word_gap=7,.hand=true});
        const auto hit=single(recording.pcm,call);
        check(hit.sample_begin>recording.ends[1]&&hit.sample_begin<recording.ends[2]&&
              hit.sample_end>recording.ends[3]&&hit.sample_end<recording.ends[5],
              "SOS escaped its word boundaries");
    }
    single(key("SOS",15,{.character_gap=5,.inner_gap=2}).pcm,"slow taps with five-dot pauses");
    single(key("SOS",15,{.character_gap=12}).pcm,"stretched letter spacing");

    for(auto text:{"ASOS","SOSK","ASOSA","AS O S","S O SK","AS OS","SO SK"}) {
        Scan scan;
        scan.search.enable(true);
        scan.feed(key(text,18,{.hand=true}).pcm);
        check(scan.found.empty(),"embedded SOS in "+std::string(text));
    }
    Scan unrelated;
    unrelated.search.enable(true);
    unrelated.feed(key("S O S",15,{.word_gap=40}).pcm);
    check(unrelated.found.empty(),"unrelated calls were joined across long silences");
}

void calls_in_traffic() {
    for(bool historical:{false,true}) {
        for(auto message:{"CQ SOS DE K1ABC","CQ # DE K1ABC","CQ SOS SOS DE K1ABC"}) {
            Scan scan;
            scan.search.live(!historical);
            scan.search.enable(historical);
            scan.feed(key(message,20,{.carrier=913.4,.reset_phase=true}).pcm);
            const std::size_t expected=std::string_view(message).find("SOS SOS")!=std::string_view::npos?2:1;
            check(scan.found.size()==expected,std::string("CW word missed or duplicated in ")+message+
                  (historical?" (historical)":" (live)"));
        }
        Scan embedded;
        embedded.search.live(!historical);
        embedded.search.enable(historical);
        embedded.feed(key("CQ ASOSA DE K1ABC",20,{.carrier=913.4,.reset_phase=true}).pcm);
        check(embedded.found.empty(),"SOS embedded in a CW word");
    }
    // Real modem waveforms are not Morse distress calls, even when their
    // decoded payload contains the letters SOS.
    for(auto mode:{Mode::bpsk31,Mode::qpsk63,Mode::olivia4_2000}) {
        Transmitter tx({mode,1500},"CQ SOS DE K1ABC");
        std::vector<float> audio;
        std::array<float,1024> block{};
        for(std::size_t n;(n=tx.read(block))!=0;)audio.insert(audio.end(),block.begin(),block.begin()+n);
        audio.insert(audio.end(),2*sample_rate,0.f);
        Scan scan;
        scan.search.live(true);
        scan.feed(audio);
        scan.search.enable(true);
        scan.drain();
        check(scan.found.empty(),"digital traffic reported as Morse SOS");
    }
}

void practice_rhythm() {
    // An uneven button sequence with a pause at only the first switch.
    single(morse_fixture::practice_taps(700.,0,{101,80,536,80,126,101,170,131}).pcm,
           "one pause in a tapped SOS");

    // The same nine marks can also spell EIOS, IEOS, 3B or V7.
    // A letter-sized break inside a triplet must count against SOS.
    Scan scan;
    scan.search.enable(true);
    for(auto text:{"E EE TTT EEE","EE E TTT EEE","EEETT TEEE","EEET TTEEE"}) {
        scan.feed(key(text,18,{.character_gap=1,.word_gap=3}).pcm);
        check(scan.found.empty(),"Wrong grouping reported SOS in "+std::string(text));
    }

    // Move a prolonged hold through all three dash positions. A real
    // 0.35-dot interruption near its center makes four dashes. Some FFT
    // windows bridge the interruption. Check the original samples.
    for(int i:{3,4,5}) {
        constexpr unsigned dot=520;
        morse_fixture::Holds holds{65,65,65,195,195,195,65,65,65};
        holds[i]=6.35*65;
        auto call=morse_fixture::practice_taps(700.,0,{65,65,260,65,65,455,65,65},holds);
        const auto gap=call.begin+(9+(i-3)*4+3)*dot;
        auto broken=call.pcm;
        std::fill_n(broken.begin()+gap,35*dot/100,0.f);
        const auto previous=scan.found.size();
        scan.feed(broken);
        check(scan.found.size()==previous,"Two dashes merged into a held dash");
        scan.feed(call.pcm);
        check(scan.found.size()==previous+1,"A held dash lost the next independent call");
    }
}

void history() {
    const auto call=key("SOS",22,{.character_gap=1});
    Scan scan;
    scan.search.push(call.pcm);
    scan.drain();
    check(scan.found.empty(),"SOS search enabled by default");
    scan.search.enable(true);
    scan.drain();
    check(scan.found.size()==1,"idle enable missed earlier PCM");
    scan.search.enable(false);
    scan.search.push(call.pcm);
    scan.drain();
    check(scan.found.size()==1,"SOS search ran while disabled");
    scan.search.enable(true);
    scan.drain();
    check(scan.found.size()==2&&scan.found.back().sample_begin>=call.pcm.size(),
          "resume skipped new history or replayed an old match");
    const auto halves=std::span(call.pcm);
    scan.feed(halves.first(call.ends[1]));
    scan.search.clear();
    scan.feed(halves.subspan(call.ends[1]));
    check(scan.found.size()==2,"call crossed clear boundary");
    scan.feed(call.pcm);
    check(scan.found.size()==3&&scan.found.back().sample_begin>=3*call.pcm.size(),
          "clear reset the clock or disabled search");

    // Overwrite the old call while disabled. One more call straddles
    // the physical wrap point, well outside a display snapshot.
    Scan ring;
    constexpr std::size_t horizon=8192*256;
    ring.search.push(call.pcm);
    const std::vector<float> silence(horizon-call.pcm.size()-call.ends[1]);
    ring.search.push(silence);
    ring.search.push(call.pcm);
    ring.search.push(std::span(silence).first(10*sample_rate));
    ring.search.enable(true);
    check(ring.search.step()&&ring.found.empty(),"history scan took over the worker");
    ring.drain();
    check(ring.found.size()==1&&ring.found.front().sample_begin<horizon&&ring.found.front().sample_end>horizon,
          "expired audio was replayed or the surviving call was split at ring wrap");
}

void noisy(std::vector<float>& pcm,std::mt19937& rng,int db);
void live_search() {
    const auto call=key("SOS",22,{.character_gap=3,.carrier=1043.7});
    Scan scan;
    scan.search.live(true);
    scan.feed(call.pcm);
    check(scan.found.size()==1&&std::abs(scan.found.back().carrier_hz-1043.7)<8,
          "live search missed a clear call");
    scan.search.enable(true);
    scan.drain();
    check(scan.found.size()==1,"historical rescan duplicated a live call");
    scan.search.enable(false);
    scan.feed(key("ASOS",22,{.character_gap=1}).pcm);
    check(scan.found.size()==1,"live search accepted an embedded call");
    const auto halves=std::span(call.pcm);
    scan.feed(halves.first(call.ends[1]));
    scan.search.clear();
    scan.feed(halves.subspan(call.ends[1]));
    check(scan.found.size()==1,"live call crossed the clear boundary");
    scan.feed(call.pcm);
    check(scan.found.size()==2,"clear disabled live search or lost a new call");

    // Enabling the deeper search must revisit input already consumed by live
    // scanning, including when live is switched off before the request.
    auto weak=key("SOS",15,{.character_gap=1,.carrier=1287.5,.reset_phase=true});
    std::mt19937 rng(1683);
    noisy(weak.pcm,rng,-13);
    Scan deeper;
    deeper.search.live(true);
    deeper.search.push(weak.pcm);
    deeper.drain();
    deeper.search.live(false);
    deeper.search.enable(true);
    deeper.drain();
    check(deeper.found.size()==1&&std::abs(deeper.found.back().carrier_hz-1287.5)<4,
          "historical search failed to revisit the live-scanned input");
}

void levels() {
    const auto clean=key("SOS",15,{.character_gap=1,.carrier=873.4});
    // The fixture's key-down sine has amplitude 0.7. Set its RMS relative
    // to all 0-4 kHz white noise samples, and add a far-off tone with the
    // same RMS as the signal for the interference case.
    for(int db:{-10,10}) {
        std::mt19937 rng(5726);
        std::normal_distribution<double> noise(0,.08);
        const double rms=.08*std::pow(10.,db/20.);
        std::vector<float> pcm;
        for(auto sample:clean.pcm)pcm.push_back(static_cast<float>(sample*rms*std::sqrt(2.)/.7+noise(rng)));
        const auto measured=single(pcm,"broadband SNR").snr_db;
        check(std::abs(measured-db)<=2,"expected "+std::to_string(db)+" dB, got "+std::to_string(measured));
        if(db<0)continue;
        for(auto& sample:pcm)sample*=.01f;
        check(std::abs(single(pcm,"input gain").snr_db-measured)<=1,"gain changed SNR");
        for(std::size_t n=0;n<pcm.size();++n)
            pcm[n]+=static_cast<float>(.01*rms*std::sqrt(2.)*std::cos(2*std::numbers::pi*3012*n/sample_rate));
        // P / (P + P/10) = -0.41 dB, even though the local noise floor
        // around the keyed carrier is unchanged.
        check(std::abs(single(pcm,"distant tone").snr_db)<=2,"SNR missed full-band interference");
    }
    check(sos_snr_label(0)=="+00dB"&&sos_snr_label(7)=="+07dB"&&
          sos_snr_label(-12)=="-12dB"&&sos_snr_label(-100)=="-99dB"&&
          sos_snr_label(105)=="+99dB","incorrect signed dB badge");
}

double reference_noise(std::mt19937& rng) {
    // Reproducible, approximately Gaussian reference with unit variance.
    double noise=-6;
    for(int i=0;i<12;++i)noise+=rng()/4294967296.;
    return noise;
}
void onset_level() {
    // The first tap rises over 20 ms. Moving the exact same capture
    // half a short FFT hop must not turn its attack into measured noise.
    auto call=morse_fixture::practice_sos(800.,{.straight=true,.inner=1.75});
    constexpr unsigned ramp=sample_rate/50;
    for(unsigned i=0;i<ramp;++i)call.pcm[call.begin+i]*=float(i)/ramp;
    std::mt19937 rng(49351);
    const double rms=.10/std::sqrt(2.)*std::pow(10.,-55./20.);
    for(auto& sample:call.pcm)sample+=float(rms*reference_noise(rng));
    const int first=single(call.pcm,"practice attack").snr_db;
    call.pcm.insert(call.pcm.begin(),16,0.f);
    const int shifted=single(call.pcm,"shifted practice attack").snr_db;
    check(std::abs(first-55)<=2&&std::abs(shifted-55)<=2&&std::abs(first-shifted)<=1,
          "practice SNR changed with onset alignment ("+std::to_string(first)+
          " and "+std::to_string(shifted)+" dB)");
}
void noisy(std::vector<float>& pcm,std::mt19937& rng,int db) {
    const double gain=std::sqrt(2.)/.7*std::pow(10.,db/20.);
    for(auto& x:pcm)x=static_cast<float>(.08*(reference_noise(rng)+x*gain));
}
void weak_history() {
    std::mt19937 rng(1683);
    auto call=key("SOS",15,{.character_gap=1,.carrier=1287.5,.reset_phase=true});
    noisy(call.pcm,rng,-13);
    const auto hit=single(call.pcm,"weak historical match");
    check(std::abs(hit.carrier_hz-1287.5)<4&&std::abs(hit.snr_db+13)<=3,
          "weak match lost its carrier or full-band SNR");

    // A pause between taps must not dilute the key-down SNR. Exercise
    // both signs of the dB reading on a separate stream of noise.
    std::mt19937 hand_noise(4471);
    for(int db:{-5,10}) {
        auto spaced=key("SOS",15,{.character_gap=5,.hand=true,.carrier=814.7,.inner_gap=2});
        noisy(spaced.pcm,hand_noise,db);
        const auto match=single(spaced.pcm,"spaced SOS in noise");
        check(std::abs(match.snr_db-db)<=2&&std::abs(match.carrier_hz-814.7)<4,
              "spaced call lost the signal strength or carrier");
    }

    // Strong central dashes must not conceal missing or extra marks.
    Scan scan;
    scan.search.enable(true);
    for(auto word:{"ESOS","SOSE","EOS","SMS","SOSM","SOSG","EE EEE TTT EEE TETE E ETEE E EEE"})
        for(int speed:{18,30})for(int db:{-10,-5}) {
            auto other=key(word,speed,{.character_gap=1,.word_gap=3,.hand=db==-10,.carrier=951.37});
            noisy(other.pcm,rng,db);
            scan.search.clear();
            scan.feed(other.pcm);
            check(scan.found.empty(),std::string("noisy near miss reported SOS in ")+word);
        }
}

void weak_repeats() {
    // The complete stream and every isolated copy have the same noise,
    // FFT alignment, lead and tail. No speed or carrier is supplied.
    for(bool spaced:{false,true}) {
        auto source=key("SOS SOS SOS SOS",15,{.character_gap=spaced?3.:1.,.word_gap=9.,
                        .carrier=1287.5,.lead=3072,.reset_phase=true});
        constexpr unsigned dot=640;
        const auto stride=(spaced?36:32)*dot;
        std::mt19937 rng(32487),reference(rng);
        noisy(source.pcm,rng,-16);
        std::vector<float> floor(source.pcm.size());
        noisy(floor,reference,-16);
        Scan cleared;
        cleared.search.enable(true);
        for(unsigned i=0;i<4;++i) {
            auto isolated=floor;
            std::copy_n(source.pcm.begin()+i*stride,stride,isolated.begin()+i*stride);
            Scan one;
            one.search.push(isolated);
            one.search.enable(true);
            one.drain();
            check(one.found.empty(),"isolated copy already detected in weak repeat control");
            cleared.search.clear();
            cleared.feed(std::span(source.pcm).subspan(i*stride,i==3?std::dynamic_extent:stride));
        }
        check(cleared.found.empty(),"repeat evidence survived a clear");

        Scan history;
        history.search.push(source.pcm);
        history.search.enable(true);
        history.drain();
        check(history.found.size()==1,"missed or duplicated a weak SOS sequence");
        const auto& hit=history.found.front();
        const auto copy=hit.sample_begin/stride;
        check(copy>0&&copy<4&&std::abs(double(hit.sample_begin)-(copy*stride+3072))<dot/2&&
              std::abs(double(hit.sample_end)-source.ends[3*copy+2])<dot/2&&
              std::abs(hit.carrier_hz-1287.5)<2&&std::abs(hit.snr_db+16)<=3,
              "pooled SOS lost its location or reported integration gain as SNR");
        const auto live=single(source.pcm,"streamed weak repeats");
        check(live.sample_begin==hit.sample_begin&&live.sample_end==hit.sample_end&&
              live.carrier_hz==hit.carrier_hz&&live.snr_db==hit.snr_db,
              "PCM chunking changed weak SOS result");
    }
    // Alternating missing or extra elements must not repair each other.
    for(auto text:{"EETTTEEE EEETTTEE EETTTEEE EEETTTEE",
                   "EEEETTTEEE EEETTTEEEE EEEETTTEEE EEETTTEEEE",
                   "EEETTEEE EEETETEEE EEETTEEE EEETETEEE"}) {
        auto partial=key(text,15,{.character_gap=1,.word_gap=5,.carrier=1172.35,
                                  .lead=3711,.reset_phase=true});
        std::mt19937 rng(899150);
        noisy(partial.pcm,rng,-14);
        Scan scan;
        scan.search.enable(true);
        scan.feed(partial.pcm);
        check(scan.found.empty(),"partial calls combined into SOS");
    }
}

void simultaneous() {
    auto a=key("SOS",16,{.character_gap=1,.carrier=495.3});
    const auto b=key("SOS",20,{.carrier=1572.5});
    a.pcm.resize(std::max(a.pcm.size(),b.pcm.size()));
    for(std::size_t i=0;i<a.pcm.size();++i)a.pcm[i]=.5f*(a.pcm[i]+(i<b.pcm.size()?b.pcm[i]:0.f));
    Scan scan;
    scan.search.enable(true);
    scan.feed(a.pcm);
    for(auto hz:{495.3,1572.5})
        check(std::count_if(scan.found.begin(),scan.found.end(),[&](const auto& match){
            return std::abs(match.carrier_hz-hz)<8;
        })==1,"missing or duplicate overlapping SOS at "+std::to_string(hz)+" Hz");
    check(scan.found.size()==2,"phantom overlapping SOS");
}

void negatives() {
    Scan scan;
    scan.search.enable(true);
    std::mt19937 rng(197201);
    std::normal_distribution<float> noise(0,.08f);
    std::vector<float> pcm(20*sample_rate);
    for(std::size_t i=0;i<pcm.size();++i) {
        pcm[i]=noise(rng);
        if(i>=pcm.size()/2)pcm[i]+=static_cast<float>(.45*std::cos(2*std::numbers::pi*837*i/sample_rate));
    }
    scan.feed(pcm);
    check(scan.found.empty(),"noise or sustained carrier reported SOS");
    for(auto message:{"SMS","SOTS","ESOS","SOSE","SOE","SOSO","SSS","CQ CQ TEST"}) {
        scan.feed(key(message,20,{.character_gap=1}).pcm);
        check(scan.found.empty(),"near miss reported SOS in "+std::string(message));
    }
    // ISOSCELES keyed with E/T standing for individual dots and dashes.
    scan.feed(key("EE EEE TTT EEE TETE E ETEE E EEE",17,{.character_gap=1,.word_gap=3}).pcm);
    check(scan.found.empty(),"embedded letters in ISOSCELES reported standalone SOS");
    // See tests/fixtures/legacy/WIKIMEDIA.md and README.md for provenance.
    // The 40 m excerpt triggered an early loose template on an adjacent bin.
    for(auto file:{"2022-11-06-40m-cw.s16le","NonDirectional-Beacon-WG.s16le","hand-sending-we-do.s16le"}) {
        scan.search.clear();
        scan.feed(legacy_test::fixture(file,32768.));
        check(scan.found.empty(),std::string("unexpected SOS in ")+file);
    }
}
}

int main() {
    try {
        draft_distress();timing();spacing();calls_in_traffic();practice_rhythm();history();live_search();levels();onset_level();
        weak_history();weak_repeats();simultaneous();negatives();
        std::cout<<"Legacy historical SOS checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
