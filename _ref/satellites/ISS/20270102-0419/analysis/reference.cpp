// Offline ISS FM one-word public reference. No radio or receiver inputs.
#include "gui/matrix/satellite_transfer.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/receiver.hpp"
#include "matrix/fm_relay.hpp"
#include <cmath>
#include <iomanip>
#include <iostream>
#include <fstream>
using namespace datapump;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;
int main(int argc,char**argv) try {
 if(argc!=2&&argc!=3) throw std::runtime_error("reference OBSERVED_UTC_SECONDS [ALPHABET]");
 const auto catalog=satellite::catalog();
 const auto mode=std::ranges::find(catalog,25544,&satellite::Mode::norad);
 if(mode==catalog.end())throw std::runtime_error("missing ISS FM");
 SatelliteSettings settings;
 settings.fill_pass=true;
 const auto plans=pass_receive_plans(*mode,mode->uplink_hz,settings);
 for(const auto& q:plans)std::cerr<<"calendar fits="<<q.fits<<" seconds="<<q.word_seconds<<" audio="<<q.profile.transmit_audio_center_hz()<<" shift="<<q.profile.rf_shift_hz<<" fm="<<q.profile.fm_compact<<" depth="<<q.profile.mfsk_interleave_depth()<<" spacing="<<q.profile.tone_spacing_hz()<<" looks="<<q.profile.mfsk_looks<<" positions="<<q.profile.position_count()<<" tones="<<q.profile.tone_count()<<" hold="<<q.profile.tone_samples()/q.profile.iq_rate_hz()<<'\n';
 const auto plan=std::ranges::find_if(plans,[](const auto& p){return p.fits&&std::abs(p.word_seconds-20.48)<1e-6;});
 if(plan==plans.end())throw std::runtime_error("missing long calendar");
 auto p=plan->profile;
 p.fec_channel=FecChannel::parse("0");
 p.validate();
 if(!p.fm_compact||p.position_count()!=16||p.tone_spacing_hz()!=62.5||p.mfsk_interleave_depth()!=5)
     throw std::runtime_error("unexpected calendar");
 const auto observed=UtcTime{std::chrono::nanoseconds{std::llround(std::stod(argv[1])*1e9)}};
 auto start=utc_data_start_at_or_after(observed,p);
 if(start-observed>p.utc_opening_period()/2)start-=p.utc_opening_period();
 const auto ordinal=utc_transmit_word_address(p,start,0);
 const auto address=utc_opening_address(start,p);
 const auto key=Crypto::amateur();
 const std::string text="ab3pi";
 auto words=encode_message(MessageKind::text,std::vector<std::uint8_t>(text.begin(),text.end()));
 if(words.size()!=1||words.front()!=1004)throw std::runtime_error("payload mismatch");
 matrix::detail::TransmissionWordContext context(p,key,ordinal,address,words);
 auto w=context.prepare(0);
 AudioWaveform wave(p,w.schedule,w.payload,1.f,0,w.adjacent);
 if(argc==3){
    std::ofstream alphabet(argv[2]);
    for(unsigned u=0;u<1024;++u){
        AudioWaveform candidate(p,w.schedule,u,1.f,0,w.adjacent);
        if(candidate.tones().size()!=640)throw std::runtime_error("bad alphabet");
        alphabet<<u;
        for(const auto& t:candidate.tones())alphabet<<'\t'<<std::lround(p.position_hz(t.position)/62.5);
        alphabet<<'\n';
    }
 }
 auto hold=p.tone_samples()/p.iq_rate_hz();
 if(wave.tones().size()!=640||std::abs(hold-.032)>1e-8)throw std::runtime_error("unexpected tone schedule");
 std::cout<<std::fixed<<std::setprecision(6)<<"# observed="<<argv[1]<<" start="<<std::chrono::duration<double>(start.time_since_epoch()).count()
    <<" period="<<std::chrono::duration<double>(p.utc_opening_period()).count()<<" ordinal="<<ordinal<<" address="<<address
    <<" audio_Hz="<<p.audio_carrier_hz.value()<<" rf_shift_Hz="<<p.rf_shift_hz<<" ab3pi=1004 positions="<<p.position_count()<<" looks="<<p.mfsk_looks<<'\n'
    <<"start_s\tend_s\ttarget_Hz\tweight\tindex\tupper_sideband_Hz\tmodeled_playback_rms\n";
 matrix::detail::FmExciter exciter(true,true);
 std::vector<float> playback(1536);
 if(wave.size_samples()!=playback.size()*640)throw std::runtime_error("unexpected PCM length");
 std::size_t i=0;
 for(const auto& t:wave.tones()){
  const double offset=p.position_hz(t.position);
  if(exciter.render(wave,playback,i*playback.size(),fm::playback_amplitude)!=playback.size())
      throw std::runtime_error("short playback reconstruction");
  double power=0;
  for(const auto sample:playback)power+=double(sample)*sample;
  std::cout<<i*hold<<'\t'<<(i+1)*hold<<'\t'<<offset<<"\t1\t"<<i<<'\t'<<fm::sideband_center_hz+offset<<'\t'<<std::sqrt(power/playback.size())<<'\n';++i;
 }
} catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
