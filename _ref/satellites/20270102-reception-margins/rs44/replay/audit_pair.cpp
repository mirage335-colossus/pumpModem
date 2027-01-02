#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
int main(int argc,char**argv) try {
 if(argc!=5)throw std::runtime_error("usage audit_pair CLEAN_DIR LOSS_DIR DATA_START_SAMPLE DATA_SAMPLES");
 const auto start=std::stoull(argv[3]),length=std::stoull(argv[4]);
 std::ifstream a(std::string(argv[1])+"/capture.f32le",std::ios::binary),b(std::string(argv[2])+"/capture.f32le",std::ios::binary);
 if(!a||!b)throw std::runtime_error("capture open failed");
 constexpr double window_samples=12000;const double gain=.25118863582611084;
 std::array<float,8192>x{},y{};std::uint64_t index=0,total=0,inside=0;long double all_a=0,all_b=0,word_a=0,word_b=0;double max_error=0,min_db=1e9,max_db=-1e9;unsigned windows=0;long double wa=0,wb=0;std::uint64_t win_n=0;
 for(;;){a.read(reinterpret_cast<char*>(x.data()),sizeof(x));const auto na=a.gcount();b.read(reinterpret_cast<char*>(y.data()),sizeof(y));const auto nb=b.gcount();if(na!=nb)throw std::runtime_error("PCM lengths differ");if(!na)break;if(na%4)throw std::runtime_error("unaligned PCM");for(std::size_t i=0;i<std::size_t(na)/4;++i,++index){const double u=x[i],v=y[i];all_a+=u*u;all_b+=v*v;max_error=std::max(max_error,std::abs(v-gain*u));if(index>=start&&index<start+length){word_a+=u*u;word_b+=v*v;wa+=u*u;wb+=v*v;++win_n;++inside;if(win_n==window_samples){const double db=10*std::log10(double(wb/wa));min_db=std::min(min_db,db);max_db=std::max(max_db,db);++windows;wa=wb=0;win_n=0;}}++total;}}
 const double rms_a=std::sqrt(double(word_a/inside)),rms_b=std::sqrt(double(word_b/inside));
 std::cout<<std::setprecision(12)<<"total_samples="<<total<<" keyed_data_start_sample="<<start<<" keyed_data_samples="<<inside<<" keyed_data_end_sample="<<start+inside<<"\n"
 <<"data_rms_clean="<<rms_a<<" data_rms_attenuated="<<rms_b<<" data_measured_power_delta_db="<<10*std::log10(double(word_b/word_a))<<" max_sample_scale_residual="<<max_error<<"\n"
 <<"complete_nonoverlap_250ms_data_windows="<<windows<<" window_delta_db_min="<<min_db<<" window_delta_db_max="<<max_db<<" trailing_partial_data_samples="<<win_n<<"\n"
 <<"whole_capture_delta_db="<<10*std::log10(double(all_b/all_a))<<"\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
