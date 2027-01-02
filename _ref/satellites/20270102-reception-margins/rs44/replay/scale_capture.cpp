#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
int main(int argc,char**argv) try {
 namespace fs=std::filesystem;
 if(argc!=4)throw std::runtime_error("usage scale_capture INPUT OUTPUT GAIN");
 const fs::path input=argv[1],output=argv[2];const float gain=std::stof(argv[3]);
 if(!(gain>0&&gain<1)||!fs::create_directory(output))throw std::runtime_error("bad gain or output directory exists");
 std::ifstream in(input/"capture.f32le",std::ios::binary);std::ofstream out(output/"capture.f32le",std::ios::binary);
 if(!in||!out)throw std::runtime_error("capture open failed");
 std::array<float,8192> x;std::uint64_t n=0;long double before=0,after=0;float peak=0;
 while(in.read(reinterpret_cast<char*>(x.data()),sizeof(x))||in.gcount()){
  const auto bytes=in.gcount();for(std::size_t i=0;i<std::size_t(bytes)/sizeof(float);++i){const double v=x[i];before+=v*v;x[i]*=gain;after+=double(x[i])*x[i];peak=std::max(peak,std::abs(x[i]));++n;}
  out.write(reinterpret_cast<const char*>(x.data()),bytes);
 }
 out.close();if(!in.eof()||!out||!n||n*4!=fs::file_size(input/"capture.f32le"))throw std::runtime_error("capture processing failed");
 for(const auto f:{"capture.tsv","session.txt"})fs::copy_file(input/f,output/f);
 std::cout<<std::setprecision(12)<<"samples="<<n<<" gain="<<gain<<" measured_loss_db="<<10*std::log10(double(after/before))<<" baseline_rms="<<std::sqrt(double(before/n))<<" output_rms="<<std::sqrt(double(after/n))<<" peak="<<peak<<'\n';
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
