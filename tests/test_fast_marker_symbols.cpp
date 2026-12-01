#include "single_carrier_waveform.hpp"
#include "sync_keystream.hpp"
#include "line_code.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using datapump::fast::detail::square_qam_sync_point;

namespace {
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
}

int main() {
    try {
        constexpr std::array<std::uint8_t,16> expected_keystream_prefix{
            0x62,0xef,0xd7,0xab,0x2e,0xf4,0x17,0x8d,0x74,0x27,0xc7,0x68,0x62,0x93,0x0e,0xc2};
        const auto& keystream=datapump::fast::detail::sync_keystream();
        require(std::equal(expected_keystream_prefix.begin(),expected_keystream_prefix.end(),keystream.begin()),
                "public AES sync keystream differs from its fixed counter vector");
        constexpr char expected_frame_quadrants[]=
            "0203000200030100030203020001030103020102000203000203000201000102"
            "0002000103000203020300020302010002030203010201030103020301020300";
        constexpr std::array<unsigned,16> expected_pilot_quadrants{
            0,0,3,1,0,2,1,3,1,3,0,2,3,2,0,1};
        for(unsigned order=4;order<=4194304;order*=4) {
            const auto axis_bits=static_cast<unsigned>(std::countr_zero(order)/2);
            const auto side=1u<<axis_bits;
            const auto scale=std::sqrt(2.*(order-1)/3.);
            for(std::size_t index=0;index<64;++index) {
                for(const auto rotated:{false,true}) {
                    const auto point=square_qam_sync_point(order,index,rotated);
                    const auto i=(point.real()*scale+side-1)/2;
                    const auto q=(point.imag()*scale+side-1)/2;
                    require(std::abs(i-std::round(i))<1e-9&&std::abs(q-std::round(q))<1e-9,
                            "sync point is outside the configured square-QAM grid");
                    require(std::abs(point.real())>0.&&std::abs(point.imag())>0.,
                            "sync point lost its quadrant identity");
                    require(std::norm(point)>.8&&std::norm(point)<1.25,
                            "sync point energy is too far from the unit reference energy");
                    const auto next=square_qam_sync_point(order,(index+1)%64,rotated);
                    require(point!=next,"frame sync word contains an adjacent repeated symbol");
                    const auto base=square_qam_sync_point(order,index);
                    const auto quarter_turn=square_qam_sync_point(order,index,true);
                    require(quarter_turn==std::complex<double>{-base.imag(),base.real()},
                            "training quarter-turn is not an exact constellation rotation");
                }
            }
            for(std::size_t index=0;index<256;++index)
                require(square_qam_sync_point(order,index)!=square_qam_sync_point(order,index+1),
                        "unique frame sync word contains an adjacent repeated symbol");
            unsigned differs_from_frame=0;
            for(std::size_t index=0;index<64;++index) {
                const auto point=datapump::fast::detail::square_qam_terminator_point(order,index);
                const auto next=datapump::fast::detail::square_qam_terminator_point(order,(index+1)%64);
                require(point!=next,"terminator word contains an adjacent repeated symbol");
                differs_from_frame+=point!=square_qam_sync_point(order,index);
                require(std::norm(point)>.8&&std::norm(point)<1.25,
                        "terminator symbol energy is too far from the unit reference energy");
            }
            require(differs_from_frame>32,"terminator word lacks held-out separation from the frame marker");
            for(std::size_t index=0;index<sizeof(expected_frame_quadrants)-1;index+=2) {
                const auto point=square_qam_sync_point(order,index/2);
                const auto quadrant=static_cast<unsigned>(point.real()<0.)|
                    static_cast<unsigned>(point.imag()<0.)<<1;
                const auto from_hex=[](char digit) {return digit<='9'?digit-'0':digit-'a'+10;};
                const auto expected=static_cast<unsigned>(from_hex(expected_frame_quadrants[index])*16+
                                                          from_hex(expected_frame_quadrants[index+1]));
                require(quadrant==expected,
                        "QAM frame quadrant sequence differs from the AES sync word");
            }
            const auto pilot0=datapump::fast::detail::square_qam_pilot_point(order,0);
            const auto pilot1=datapump::fast::detail::square_qam_pilot_point(order,1);
            require(pilot0==pilot1,"timing pilot word is missing its fixed initial repeated symbol");
            for(std::size_t index=1;index<15;++index)
                require(datapump::fast::detail::square_qam_pilot_point(order,index)!=
                            datapump::fast::detail::square_qam_pilot_point(order,index+1),
                        "timing pilot word contains an unexpected repeated symbol");
            for(std::size_t index=0;index<expected_pilot_quadrants.size();++index) {
                const auto point=datapump::fast::detail::square_qam_pilot_point(order,index);
                const auto quadrant=static_cast<unsigned>(point.real()<0.)|
                    static_cast<unsigned>(point.imag()<0.)<<1;
                require(quadrant==expected_pilot_quadrants[index],
                        "timing pilot quadrant sequence differs from its AES stream");
            }
        }

        for(unsigned width=2;width<=22;width+=2) {
            for(unsigned stride=16;stride<=1024;++stride) {
                datapump::fast::Profile profile;
                profile.constellation=1u<<width;
                profile.pilot_spacing_symbols=stride;
                datapump::fast::detail::SingleCarrierSchedule schedule(profile);
                const auto first_pilot=schedule.marker_symbols(1)+std::min<std::size_t>(stride,schedule.data_symbols);
                const auto pilot=schedule.position(1,first_pilot);
                const auto repeated_pilot=schedule.position(1,first_pilot+1);
                require(pilot.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::pilot&&
                            repeated_pilot.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::pilot&&
                            pilot.known_value==repeated_pilot.known_value,
                        "first timing-pilot pair is not repeated at the wire scheduler");
                std::vector<bool> frame_marker,forced_repeat;
                const auto label_block=datapump::fast::detail::line_label_block_length(profile);
                for(std::size_t interval=0;interval<3;++interval) {
                    const auto count=schedule.interval_symbols(interval);
                    for(std::size_t position=0;position<count;++position) {
                        const auto current=schedule.position(interval,position);
                        frame_marker.push_back(current.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::marker);
                        bool repeated=false;
                        if(current.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::data&&position+1<count) {
                            const auto next=schedule.position(interval,position+1);
                            const auto current_label=current.bit_offset/width;
                            const auto next_label=next.bit_offset/width;
                            repeated=next.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::data&&
                                current_label%label_block==0&&next_label==current_label+1;
                        } else if(current.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::pilot&&
                                  position+1<count) {
                            const auto next=schedule.position(interval,position+1);
                            repeated=next.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::pilot&&
                                current.known_value==next.known_value;
                        }
                        forced_repeat.push_back(repeated);
                    }
                }
                std::vector<unsigned> marker_prefix(frame_marker.size()+1),repeat_prefix(forced_repeat.size()+1);
                for(std::size_t index=0;index<frame_marker.size();++index) {
                    marker_prefix[index+1]=marker_prefix[index]+frame_marker[index];
                    repeat_prefix[index+1]=repeat_prefix[index]+forced_repeat[index];
                }
                for(std::size_t begin=0;begin+64<=forced_repeat.size();++begin) {
                    const auto contains_frame=marker_prefix[begin+64]!=marker_prefix[begin];
                    if(!contains_frame)
                        require(repeat_prefix[begin+63]!=repeat_prefix[begin],
                                "a 64-symbol DATA/pilot window across interval boundaries lost every forced repeat");
                }
            }
        }
        for(unsigned stride=16;stride<=32;++stride) {
            datapump::fast::Profile profile;
            profile.channel=datapump::fast::Channel::acoustic_short;
            profile.ldpc_frame_bits=1944;
            profile.constellation=4;
            profile.pilot_spacing_symbols=stride;
            datapump::fast::detail::SingleCarrierSchedule schedule(profile);
            require(datapump::fast::detail::line_label_block_length(profile)==48,
                    "compact acoustic bootstrap no longer uses its 48-label repeat cadence");
            const auto pilot_pos=schedule.marker_symbols(1)+std::min<std::size_t>(stride,schedule.data_symbols);
            const auto first_pilot=schedule.position(1,pilot_pos);
            const auto second_pilot=schedule.position(1,pilot_pos+1);
            require(first_pilot.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::pilot&&
                        second_pilot.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::pilot&&
                        first_pilot.known_value==second_pilot.known_value,
                    "compact acoustic schedule lost its adjacent timing-pilot repeat");
            std::vector<bool> marker,repeat;
            for(std::size_t interval=0;interval<3;++interval) {
                const auto count=schedule.interval_symbols(interval);
                for(std::size_t position=0;position<count;++position) {
                    const auto current=schedule.position(interval,position);
                    marker.push_back(current.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::marker);
                    bool repeated=false;
                    if(current.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::data&&position+1<count) {
                        const auto next=schedule.position(interval,position+1);
                        const auto current_label=current.bit_offset/2;
                        repeated=next.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::data&&
                            current_label%48==0&&next.bit_offset/2==current_label+1;
                    } else if(current.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::pilot&&position+1<count) {
                        const auto next=schedule.position(interval,position+1);
                        repeated=next.kind==datapump::fast::detail::SingleCarrierSchedule::Kind::pilot&&
                            current.known_value==next.known_value;
                    }
                    repeat.push_back(repeated);
                }
            }
            std::vector<unsigned> marker_prefix(marker.size()+1),repeat_prefix(repeat.size()+1);
            for(std::size_t i=0;i<marker.size();++i) {
                marker_prefix[i+1]=marker_prefix[i]+marker[i];
                repeat_prefix[i+1]=repeat_prefix[i]+repeat[i];
            }
            for(std::size_t begin=0;begin+64<=repeat.size();++begin)
                if(marker_prefix[begin+64]==marker_prefix[begin])
                    require(repeat_prefix[begin+63]!=repeat_prefix[begin],
                            "compact acoustic 64-symbol DATA/pilot window lost every forced repeat");
        }
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
