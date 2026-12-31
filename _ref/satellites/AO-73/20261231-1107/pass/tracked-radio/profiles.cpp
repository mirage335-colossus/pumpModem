#include "gui/matrix/satellite_link.hpp"
#include <algorithm>
#include <iostream>
using namespace datapump; using namespace gui::matrix_ui;
int main(){
 auto m=*std::ranges::find(satellite::catalog(),39444,&satellite::Mode::norad);
 auto i=matrix_interruption(m);i.minimum_word_seconds=270;
 for(int d:{1,5}){auto p=pass_word_plan(matrix::SatelliteChannel::scheduled(39444),435142000.,i,d,false);auto &q=p.profile;std::cout<<"minimum depth "<<d<<", duration "<<p.word_seconds<<", looks "<<q.mfsk_looks<<", copies "<<q.copies<<", interleave depth "<<q.mfsk_interleave_depth()<<", IQ "<<q.iq_rate()<<", tx_audio "<<q.transmit_audio_center_hz()<<", period ns "<<q.utc_opening_period().count()<<"\n";}
}
