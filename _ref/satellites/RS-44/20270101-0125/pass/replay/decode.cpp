#include "../../../tests/matrix_field_capture.hpp"
#include <cstdint>
#include <fstream>
#include <iostream>
int main(int argc,char**argv){
 if(argc<3||argc>4){std::cerr<<"usage: decode input.adpcm output.s16 [adpcm-bytes]\n";return 2;}
 const auto limit=argc==4?static_cast<std::size_t>(std::stoull(argv[3])):0;
 const auto pcm=matrix_field::read_adpcm(argv[1],limit);
 if(pcm.empty())throw std::runtime_error("capture has no decoded ADPCM samples");
 std::ofstream f(argv[2],std::ios::binary);if(!f)throw std::runtime_error("cannot create PCM output");
 f.write(reinterpret_cast<const char*>(pcm.data()),static_cast<std::streamsize>(pcm.size()*sizeof(pcm[0])));
 if(!f)throw std::runtime_error("PCM write failed");
 std::cout<<pcm.size()<<" S16 samples at 48 kHz, "<<pcm.size()/48000.0<<" seconds\n";
}
