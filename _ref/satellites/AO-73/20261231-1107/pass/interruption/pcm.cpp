#define main test_main
#include "test_matrix_audio.cpp"
#undef main
#include <fstream>
#include <iomanip>
int main(int argc,char**argv){
 using namespace datapump;using namespace datapump::matrix;using namespace datapump::gui::matrix_ui;
 auto ke=Crypto::amateur(); auto m=*std::ranges::find(satellite::catalog(),39444,&satellite::Mode::norad);
 SatelliteSettings set;set.fill_pass=true;auto plans=pass_receive_plans(m,435142000.,set);
 auto &p=plans.front().profile;auto s=plans.front().search;s.compute=Compute::cpu;s.workers=4;s.quiet_slots=satellite_quiet_slots;s.track_helper=false;s.satellite_carrier_tracking=true;s.clock_sync.reset();
 int sec=argc>1?atoi(argv[1]):290;
 std::ifstream f(argc>2?argv[2]:"../af-cut/receiver.s16",std::ios::binary);std::vector<int16_t> pcm(sec*48000);if(!f.read((char*)pcm.data(),pcm.size()*2))return 2;
 for(auto x:pcm)captured.push_back(x/32768.f);
 fixture_iq_rate=p.iq_rate();capture_segments={{0,UtcTime{std::chrono::seconds(1798715515)}}};
 std::cout<<"seconds="<<sec<<" word="<<plans.front().word_seconds<<" center="<<p.receive_audio_center_hz()<<std::endl;
 try{listen(p,ke,s,"fixture",[&](SessionUpdate u){
    processed_iq_samples.store(u.processing.received);
    for(auto&r:u.receipts)std::cout<<"decision="<<int(r.decision)<<" payload="<<r.payload.value_or(65535)<<" score="<<std::setprecision(9)<<r.score<<" cutoff="<<r.cutoff<<" first="<<r.first_sample<<" end="<<r.word_end_sample<<" missing="<<r.missing_suffix_samples<<" ordinal="<<r.ordinal<<std::endl;
  });}catch(std::exception&e){std::cerr<<e.what()<<std::endl;return 3;}std::cout<<"samples="<<processed_iq_samples.load()<<std::endl;
}
