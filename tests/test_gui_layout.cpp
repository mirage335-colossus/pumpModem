#include "../src/gui/desktop_layout.hpp"
#include "../src/gui/control_layout.hpp"
#include "../src/gui/chrome_layout.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump::gui::ui;
namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
bool contains(Rect outer, Rect inner) {
    return inner.x >= outer.x && inner.y >= outer.y &&
        inner.x + inner.w <= outer.x + outer.w && inner.y + inner.h <= outer.y + outer.h;
}
bool contains_desktop_slot(Rect window,Slot slot,Rect rect) {
    const bool toolbar=slot>=Slot::matrix_suite_run_all&&slot<=Slot::matrix_suite_gpu_activity;
    const bool interference=slot>=Slot::matrix_suite_interference_8&&slot<=Slot::matrix_suite_interference_family;
    if(!toolbar&&!interference&&slot!=Slot::matrix_suite_results)return contains(window,rect);
    // At the end of the scroll range the complete toolbar and results
    // must fit together, with the scrollbar outside their right edge.
    auto viewport=matrix_page_rect(window.w,window.h);
    const auto results=DesktopLayout(window.w,window.h)[Slot::matrix_suite_results];
    viewport.y=std::max(viewport.y,results.y+results.h+margin-viewport.h);
    viewport.w-=page_scrollbar_width;
    return contains(viewport,rect);
}
void established_default() {
    const DesktopLayout layout;
    check(DesktopLayout::default_width == 1244 && DesktopLayout::default_height == 976+transceiver_row_height &&
          DesktopLayout::min_width == 1194 && DesktopLayout::min_height == 920+transceiver_row_height,
          "desktop default or minimum size changed");
    check(layout[Slot::tabs] == Rect{16,227+transceiver_row_height,1212,591} &&
          layout[Slot::page] == Rect{16,259+transceiver_row_height,1212,559},
          "Generic document and extension viewport geometry changed");
    check(layout[Slot::header]==Rect{16,10,145,32} &&
          layout[Slot::fast_mode]==Rect{169,12,175,28},
          "The shared application heading and modem selector moved");
    for(const auto slot:{Slot::message,Slot::binary,Slot::short_bits,Slot::signals,
                         Slot::wrong_key_admission,Slot::transmit_scope,Slot::mode})
        check(layout[slot]==Rect{},"A retired Robust-only slot retained active geometry");
}

void transceiver_geometry() {
    constexpr std::array fields{Slot::transceiver_radio,Slot::transceiver_mode,Slot::transceiver_receive_path,Slot::transceiver_device,
        Slot::transceiver_channels,Slot::transceiver_rf_shift,Slot::transceiver_baseband,
        Slot::transceiver_shift,Slot::transceiver_fhss_lower,Slot::transceiver_fhss_upper};
    // Compact 10 px Courier captions and selector values, including the
    // native arrows and a nine-digit dial beside the Legacy preset button.
    constexpr std::array required_width{92,61,70,73,62,85,79,61,61,61};
    Control scale{Kind::bitmap,Field::count,Command::none,Bitmap::satellite_tuning_bar};
    scale.slot=Slot::transceiver_scale;
    scale.bitmap_caption=BitmapCaption::compact;
    scale.hide_label=true;
    for(const int width:{legacy_min_width,900,949,950,951,1029,1030,legacy_default_width,1130,1131,min_width,default_width,1920}) {
        const DesktopLayout layout(width,legacy_min_height,true,false,false,false,true,false,true);
        const DesktopLayout without_rx(width,legacy_min_height);
        check(without_rx[Slot::transceiver_receive_path]==Rect()&&
              without_rx[Slot::transceiver_device].x==without_rx[Slot::transceiver_mode].x+
                  without_rx[Slot::transceiver_mode].w+4,
              "An unavailable RX path must reserve no gap in the shared row");
        const auto selector=layout[Slot::fast_mode];
        const auto tabs_y=fast_page_top-28;
        int right=0;
        for(std::size_t i=0;i<fields.size();++i) {
            const auto slot=fields[i];
            const auto rect=layout[slot];
            check(persistent_slot(slot)&&rect.x>right&&rect.w>=required_width[i]&&rect.h==field_height&&
                  rect.label_above().y>selector.y+selector.h&&rect.y+rect.h<tabs_y&&
                  rect.y==layout[fields.front()].y,
                  "Transceiver labels and controls must fit between the modem selector and the tabs");
            right=rect.x+rect.w;
        }
        check(layout[fields.front()].x==margin&&right<=width-margin&&
              layout[Slot::transceiver_device].w<=130&&layout[Slot::transceiver_fhss_upper].w<=70,
              "Device and hop controls must stay compact at all widths");
        const auto owner=layout[Slot::transceiver_tuning],clear=layout[Slot::clear];
        check(owner.x>=layout[Slot::developer_mode].x+layout[Slot::developer_mode].w&&
              owner.x+owner.w<clear.x&&owner.w>=140&&owner.label_above().y>=0&&
              owner.y<clear.y+clear.h&&owner.y+owner.h<layout[fields.front()].label_above().y,
              "Satellite Tuning must fit on the top row immediately before Clear received");
        const auto airtime=layout[Slot::fast_airtime];
        check(airtime.y+airtime.h<layout[fields.front()].label_above().y,
              "Fast airtime must stay above the shared transceiver captions");
        check(layout[Slot::transceiver_scale]==Rect{}&&persistent_slot(scale.slot),
              "The satellite scale must reserve no space in the ordinary transceiver row");

        const DesktopLayout satellite(width,legacy_min_height,true,false,false,true,true,false,true);
        const DesktopLayout station(width,legacy_min_height,true,false,false,true,false,false,true);
        check(station[Slot::transceiver_scale].w>=320&&station[Slot::transceiver_receive_path].w>=70,
              "Default satellite controls cramped the tuner or hid RX path");
        const auto bar=control_layout(scale,{},width,legacy_min_height,{&scale,1},true,false,{},false,true,true,false,true);
        check(bar.frame==satellite[Slot::transceiver_scale]&&bar.widget.w>=320&&bar.widget.h>=48&&
              bar.widget==bar.frame&&bar.caption_overlay&&bar.widget.y>airtime.y+airtime.h&&
              bar.widget.y+bar.widget.h==bar.caption.y+bar.caption.h&&
              bar.has_caption&&!bar.has_label&&bar.caption.w==bar.widget.w&&bar.caption.h>=14&&
              bar.caption.y+bar.caption.h<tabs_y&&contains(bar.frame,bar.caption)&&contains(bar.frame,bar.widget),
              "The clickable tuning scale and frequency caption must fit the existing shared row");
        for(const auto hidden:{Slot::transceiver_fhss_lower,Slot::transceiver_fhss_upper})
            check(satellite[hidden]==Rect{},"The tuning scale must replace the disabled hop controls");
        right=0;
        for(const auto slot:{Slot::transceiver_radio,Slot::transceiver_mode,Slot::transceiver_receive_path,Slot::transceiver_device,
                             Slot::transceiver_channels,Slot::transceiver_rf_shift,Slot::transceiver_baseband,
                             Slot::transceiver_shift,Slot::transceiver_gain,Slot::transceiver_scale}) {
            const auto field=satellite[slot];
            if(slot==Slot::transceiver_receive_path) {
                check(field.w>=70&&field.x>right&&field.y>=bar.frame.y&&
                      field.y+field.h<=bar.frame.y+bar.frame.h,
                      "Satellite RX path must fit without overlapping adjacent controls or the tuner");
                right=field.x+field.w;
                continue;
            }
            if(slot==Slot::transceiver_channels&&width<1030) {
                check(field==Rect(),"Compact satellite row should reuse the hidden channel slot for RX path");
                continue;
            }
            check(field.x>right&&field.w>=61&&field.y>=bar.frame.y&&field.y+field.h<=bar.frame.y+bar.frame.h&&
                  (slot!=Slot::transceiver_gain||field.w>=68),
                  "Satellite tuning controls must stay in one non-overlapping row");
            right=field.x+field.w;
        }
        check(right==width-margin&&satellite[Slot::transceiver_tuning]==owner&&
              satellite[Slot::matrix_link_preset]==layout[Slot::matrix_link_preset],
              "The scale must reach the right margin without moving Satellite Tuning or the tabs");
        const DesktopLayout ordinary(width,legacy_min_height,true,false,false,true,false);
        check(ordinary[Slot::transceiver_channels]==Rect{}&&ordinary[Slot::shellcode_mode]==Rect{}&&
              ordinary[Slot::transceiver_gain].w>=68&&satellite[Slot::transceiver_gain].w>=68&&
              ordinary[Slot::transceiver_shift].x+ordinary[Slot::transceiver_shift].w<ordinary[Slot::transceiver_gain].x&&
              ordinary[Slot::transceiver_gain].x+ordinary[Slot::transceiver_gain].w<ordinary[Slot::transceiver_scale].x&&
              ordinary[Slot::transceiver_scale].w>=320&&
              ordinary[Slot::transceiver_device].w>satellite[Slot::transceiver_device].w&&
              ordinary[Slot::transceiver_scale].w>satellite[Slot::transceiver_scale].w&&
              ordinary[Slot::transceiver_device].w<=115&&
              ordinary[Slot::transceiver_scale].x+ordinary[Slot::transceiver_scale].w==width-margin,
              "Hiding developer controls must return most of the space to the tuning scale");
        check(layout[Slot::transceiver_gain]==Rect{}&&
              satellite[Slot::transceiver_gain].label_above().y>selector.y+selector.h&&
              ordinary[Slot::transceiver_gain].label_above().y>selector.y+selector.h,
              "Gain must fit on the satellite row and leave the console row unchanged");
    }
}

void maximized_geometry() {
    for(const auto size:{Rect{0,0,1920,1080},Rect{0,0,1536,832}}) {
        const DesktopLayout layout(size.w,size.h);
        check(contains(fast_page_rect(size.w,size.h),layout[Slot::fast_waterfall]) &&
              layout[Slot::fast_waterfall].h>=100 &&
              layout[Slot::fast_history].y+layout[Slot::fast_history].h<layout[Slot::fast_waterfall].y,
              "Scaled and maximized Fast windows must retain history and the waterfall");
        check(contains(matrix_page_rect(size.w,size.h),layout[Slot::matrix_waterfall]) &&
              layout[Slot::matrix_waterfall].h>=150 &&
              layout[Slot::matrix_scope].y+layout[Slot::matrix_scope].h<layout[Slot::matrix_waterfall].y,
              "Scaled and maximized Matrix windows must retain the scope and waterfall");
    }
}

void legacy_compact_geometry() {
    check(legacy_default_width==1040&&legacy_default_height==760+transceiver_row_height&&
          legacy_min_width==880&&legacy_min_height==600+transceiver_row_height,
          "Legacy window defaults or minimum size changed");
    for(const auto size:{Rect{0,0,legacy_min_width,legacy_min_height},
                         Rect{0,0,legacy_default_width-1,legacy_default_height},
                         Rect{0,0,legacy_default_width,legacy_default_height},
                         Rect{0,0,1109,760},Rect{0,0,1110,760},Rect{0,0,1130,760},Rect{0,0,1131,760},
                         Rect{0,0,1244,800+transceiver_row_height},
                         Rect{0,0,1920,1080}}) {
        const DesktopLayout layout(size.w,size.h);
        const auto status=layout[Slot::matrix_header_status],mode=layout[Slot::fast_mode];
        const auto gpu=layout[Slot::gpu],header=layout[Slot::header];
        check(status.w>=236&&status.y==mode.y&&status.h==mode.h&&
              mode.x+mode.w<status.x&&status.x+status.w<gpu.x&&
              (size.w<1131?header==Rect{}:header.w==145),
              "The distress status must fit between the modem selector and GPU at every Legacy width");
        const auto intensive=layout[Slot::ft_intensive];
        check(intensive.x>mode.x+mode.w&&intensive.w>=160&&intensive.y==gpu.y&&
              intensive.h==gpu.h&&intensive.x+intensive.w<gpu.x&&gpu.x-intensive.x-intensive.w<=8,
              "FT4/FT8 Intensive must fit directly to the left of GPU");
        const auto transcript=layout[Slot::legacy_transcript];
        const auto draft=layout[Slot::legacy_text];
        const auto waterfall=layout[Slot::legacy_waterfall];
        const auto squelch=layout[Slot::legacy_squelch];
        const auto volume=layout[Slot::legacy_volume];
        const auto verification=layout[Slot::legacy_verification];
        check(transcript.x==margin&&draft.x==margin&&transcript.w==draft.w&&
              transcript.y==258+transceiver_row_height&&verification.x==margin&&verification.w==draft.w&&
              verification.y>transcript.y+transcript.h&&draft.y==verification.y+verification.h+24&&
              draft.h>=70&&draft.h<=150&&draft.y+draft.h==size.h-104,
              "Legacy text panes must share a compact left column with a clear title gap");
        const auto hovered=layout[Slot::legacy_hovered_key],quarantine=layout[Slot::legacy_quarantine_key];
        const auto history=layout[Slot::legacy_history_scroll];
        const std::array history_buttons{layout[Slot::legacy_older],layout[Slot::legacy_newer],
            layout[Slot::legacy_live],layout[Slot::legacy_find_verified],layout[Slot::legacy_read_labels]};
        constexpr std::array min_button_widths{56,56,46,75,100};
        for(std::size_t i=0;i<history_buttons.size();++i) {
            const auto button=history_buttons[i];
            check(button.w>=min_button_widths[i]&&button.y>=waterfall.y+waterfall.h&&
                  button.y+button.h<=hovered.label_above().y&&
                  (i==0||history_buttons[i-1].x+history_buttons[i-1].w<button.x)&&
                  button.x+button.w<=size.w-margin,
                  "Legacy history actions must fit in order with room for their captions");
        }
        check(waterfall.x==transcript.x+transcript.w+10&&waterfall.y==transcript.y&&
              waterfall.x+waterfall.w<history.x&&history.x+history.w==size.w-margin&&
              history.y==waterfall.y&&history.h==waterfall.h&&history.w>=16&&waterfall.y+waterfall.h+26<=hovered.y&&
              hovered.y+hovered.h==quarantine.y+quarantine.h&&hovered.x+hovered.w<quarantine.x&&
              quarantine.x+quarantine.w==size.w-margin,
              "Legacy waterfall must use the right column and grow with the window");
        check(squelch.x==margin&&squelch.y==size.h-80&&squelch.y==hovered.y&&
              squelch.x+squelch.w==draft.x+draft.w&&squelch.x+squelch.w<hovered.x&&
              waterfall.y+waterfall.h<squelch.y-label_height&&
              squelch.y+squelch.h<volume.y-label_height,
              "Legacy squelch must align with the signer and leave room for volume");
        if(size.w==1244&&size.h==800+transceiver_row_height)
            check(waterfall.h-28>=365,"The Console clipped the 43-character Olivia history example");
        for(const auto slot:{Slot::legacy_profile,Slot::legacy_carrier,Slot::legacy_ft_slot,
                             Slot::legacy_rig_status,
                             Slot::legacy_ft_status,Slot::legacy_console_status,
                             Slot::legacy_transmit,Slot::legacy_transcript,Slot::legacy_text,
                             Slot::legacy_waterfall,Slot::legacy_squelch,
                             Slot::legacy_status,Slot::legacy_volume,Slot::legacy_exclusive,
                             Slot::legacy_callsign,Slot::legacy_signature,Slot::legacy_receive_keys,
                             Slot::legacy_sos_search,Slot::legacy_sos_notifications,Slot::legacy_send_key,Slot::legacy_send_selected,
                             Slot::legacy_hide_messages,Slot::legacy_block_unsigned,Slot::legacy_monitor,
                             Slot::legacy_hovered_key,Slot::legacy_quarantine_key,
                             Slot::legacy_keys_directory,Slot::legacy_open_keys,Slot::legacy_identity,
                             Slot::legacy_trust_callsign,Slot::legacy_generate_keys,Slot::legacy_cipher,
                             Slot::legacy_filter,Slot::legacy_filter_text,Slot::legacy_not_filter,
                             Slot::legacy_check_all,Slot::legacy_uncheck_all,Slot::legacy_quarantine_all,
                             Slot::legacy_key_list,Slot::legacy_key_notice,Slot::legacy_approve_key,Slot::legacy_reject_key,
                             Slot::legacy_map_ft,Slot::legacy_map_psk,Slot::legacy_map_olivia,Slot::legacy_map_morse,
                             Slot::legacy_map_clear,Slot::legacy_map,Slot::legacy_map_list,Slot::legacy_map_detail,
                             Slot::legacy_map_reports,Slot::legacy_map_time,Slot::legacy_map_frequency,
                             Slot::legacy_map_ft_time,Slot::legacy_map_ft_frequency,Slot::legacy_map_gnss,
                             Slot::legacy_ft_satellites,Slot::legacy_ft_cal_scan,Slot::legacy_correction_text,
                             Slot::legacy_gnss_write,Slot::legacy_gnss_status,Slot::legacy_gnss_apply,Slot::legacy_gnss_park,
                             Slot::legacy_map_contestia,Slot::legacy_duration,Slot::legacy_key_duration,Slot::legacy_older,Slot::legacy_newer,Slot::legacy_live,Slot::legacy_find_verified,Slot::legacy_read_labels,
                             Slot::legacy_time_review,Slot::legacy_time_preset,Slot::legacy_time_choices,Slot::legacy_copy_time,Slot::legacy_hold_time,Slot::legacy_sync_clock,
                             Slot::legacy_frequency_choices,Slot::legacy_frequency_review,Slot::legacy_copy_frequency,Slot::legacy_apply_calibration,Slot::legacy_reset_calibration,
                             Slot::legacy_time_scan_scope,Slot::legacy_oscillator_prior,Slot::legacy_time_precision,Slot::legacy_time_scan_status,Slot::legacy_time_scan,
                             Slot::legacy_ten_mhz_reference,
                             Slot::legacy_frequencies,Slot::legacy_frequency_group,Slot::legacy_shift_oscillator,
                             Slot::legacy_scan_list,Slot::legacy_scan_add,Slot::legacy_scan_group,Slot::legacy_scan_remove,
                             Slot::legacy_scan_clear,Slot::legacy_scan_start,Slot::legacy_scan_status,
                             Slot::legacy_rf_detail,Slot::legacy_practice_help,
                             Slot::legacy_practice_wpm,Slot::legacy_practice_pitch,Slot::legacy_practice_device,
                             Slot::legacy_practice_keyer,Slot::legacy_practice_reverse,Slot::legacy_practice_guide,
                             Slot::legacy_sending_help,Slot::legacy_sending_status,
                             Slot::legacy_fill_practice,Slot::legacy_sending_check,
                             Slot::legacy_practice_audio,Slot::legacy_practice_key,Slot::legacy_practice_dot,Slot::legacy_practice_dash,
                             Slot::legacy_practice_clear,Slot::legacy_practice_marks,Slot::legacy_practice_text,Slot::legacy_practice_status,
                             Slot::legacy_practice_example,Slot::legacy_practice_preview,Slot::legacy_practice_transmit,
                             Slot::legacy_verification,Slot::legacy_practice_decoded,Slot::legacy_practice_waterfall,Slot::legacy_practice_scroll})
            check(contains(size,layout[slot])&&layout[slot].w>0&&layout[slot].h>0,
                  "Legacy control falls outside its compact, default, or maximized window");
        const auto timing=layout[Slot::legacy_practice_text],decoded=layout[Slot::legacy_practice_decoded],
            practice_plot=layout[Slot::legacy_practice_waterfall],practice_scroll=layout[Slot::legacy_practice_scroll];
        const auto example=layout[Slot::legacy_practice_example],preview=layout[Slot::legacy_practice_preview];
        const auto straight=layout[Slot::legacy_practice_key];
        const auto keyer=layout[Slot::legacy_practice_keyer],swap=layout[Slot::legacy_practice_reverse],
            help=layout[Slot::legacy_practice_help],guide=layout[Slot::legacy_practice_guide],
            speed=layout[Slot::legacy_practice_wpm];
        check(speed.y+speed.h<=keyer.label_above().y&&keyer.x+keyer.w<swap.x&&swap.x+swap.w<help.x&&
              help.x+help.w<guide.x&&keyer.y+keyer.h<straight.y&&guide.y+guide.h<straight.y,
              "Practice keyer controls overlap settings or paddles");
        check(straight.y+straight.h<=example.label_above().y&&
              example.x+example.w<layout[Slot::legacy_practice_transmit].x&&
              example.y+example.h<=preview.label_above().y&&
              preview.x+preview.w<layout[Slot::legacy_practice_marks].x&&
              preview.y+preview.h<=timing.label_above().y,"Practice example fields overlap keying or reception");
        const auto sending_help=layout[Slot::legacy_sending_help],sending_status=layout[Slot::legacy_sending_status],
            fill=layout[Slot::legacy_fill_practice],sending_check=layout[Slot::legacy_sending_check];
        check(preview.y+preview.h<=sending_help.y&&sending_help.y+sending_help.h<=sending_status.y&&
              sending_status.x+sending_status.w<fill.x&&fill.x+fill.w<sending_check.x&&
              sending_status.y==fill.y&&fill.y==sending_check.y&&
              sending_check.y+sending_check.h<=timing.label_above().y,
              "Sending check controls overlap the practice editor or receiver");
        check(timing.y+timing.h<=decoded.label_above().y&&decoded.x+decoded.w<practice_plot.x&&
              practice_plot.y==timing.y&&decoded.y+decoded.h==practice_plot.y+practice_plot.h&&
              practice_scroll.x>practice_plot.x+practice_plot.w&&practice_scroll.h==practice_plot.h&&
              practice_scroll.y==practice_plot.y&&practice_scroll.x+practice_scroll.w==size.w-margin&&
              practice_scroll.y+practice_scroll.h<layout[Slot::legacy_practice_status].y,
              "Practice readouts, waterfall and history must stay separate");
        const auto suite_frame=layout[Slot::legacy_suite_frame];
        constexpr std::array suite_rates{Slot::legacy_suite_5,Slot::legacy_suite_8,Slot::legacy_suite_10,
            Slot::legacy_suite_12,Slot::legacy_suite_15,Slot::legacy_suite_18,Slot::legacy_suite_20,
            Slot::legacy_suite_22,Slot::legacy_suite_25,Slot::legacy_suite_30,Slot::legacy_suite_35,
            Slot::legacy_suite_40,Slot::legacy_suite_45,Slot::legacy_suite_50,Slot::legacy_suite_60};
        const auto inside=[](Rect outer,Rect inner) {
            return inner.w>0&&inner.h>0&&inner.x>=outer.x&&inner.y>=outer.y&&
                inner.x+inner.w<=outer.x+outer.w&&inner.y+inner.h<=outer.y+outer.h;
        };
        for(const auto slot:{Slot::legacy_suite_title,Slot::legacy_suite_help,Slot::legacy_suite_mode,
                             Slot::legacy_suite_pitch,Slot::legacy_suite_device,Slot::legacy_suite_preset,
                             Slot::legacy_suite_power,Slot::legacy_suite_loss,Slot::legacy_suite_noise,
                             Slot::legacy_suite_spread,Slot::legacy_suite_received,Slot::legacy_suite_all,Slot::legacy_suite_stop,
                             Slot::legacy_suite_status,Slot::legacy_suite_test_to_fail,
                             Slot::legacy_suite_save,Slot::legacy_suite_log})
            check(inside(suite_frame,layout[slot]),"Morse suite control falls outside its panel");
        for(std::size_t i=0;i<suite_rates.size();++i) {
            const auto r=layout[suite_rates[i]];
            check(inside(suite_frame,r)&&r.w>=70&&r.y>layout[Slot::legacy_suite_pitch].y+
                  layout[Slot::legacy_suite_pitch].h&&r.y>layout[Slot::legacy_suite_spread].y+
                  layout[Slot::legacy_suite_spread].h&&r.y+r.h<=layout[Slot::legacy_suite_all].y,
                  "Morse suite speed button is clipped or overlaps another control");
            for(std::size_t j=0;j<i;++j) {
                const auto other=layout[suite_rates[j]];
                check(r.x+r.w<=other.x||other.x+other.w<=r.x||r.y+r.h<=other.y||other.y+other.h<=r.y,
                      "Morse suite speed buttons overlap");
            }
        }
        const auto suite_all=layout[Slot::legacy_suite_all],suite_stop=layout[Slot::legacy_suite_stop],
            suite_status=layout[Slot::legacy_suite_status];
        const auto suite_fail=layout[Slot::legacy_suite_test_to_fail],
            suite_save=layout[Slot::legacy_suite_save],suite_log=layout[Slot::legacy_suite_log];
        const auto suite_mode=layout[Slot::legacy_suite_mode],pitch=layout[Slot::legacy_suite_pitch],
            suite_device=layout[Slot::legacy_suite_device],preset=layout[Slot::legacy_suite_preset],
            received=layout[Slot::legacy_suite_received];
        check(suite_mode.x+suite_mode.w<pitch.x&&pitch.x+pitch.w<suite_device.x&&suite_device==preset&&
              suite_device.y+suite_device.h<layout[Slot::legacy_suite_power].label_above().y,
              "Morse suite mode, pitch or mutually exclusive link controls overlap");
        const auto suite_squelch=layout[Slot::legacy_suite_squelch];
        check(inside(suite_frame,suite_squelch)&&suite_squelch.x==suite_mode.x&&
              suite_squelch.y==layout[Slot::legacy_suite_spread].y&&suite_squelch.w>=250&&
              suite_squelch.x+suite_squelch.w==suite_device.x+suite_device.w,
              "Live RX squelch must have the whole second row when the simulation budget is hidden");
        constexpr std::array budget{Slot::legacy_suite_power,Slot::legacy_suite_loss,
                                    Slot::legacy_suite_noise,Slot::legacy_suite_spread};
        for(std::size_t i=0;i<budget.size();++i) {
            const auto r=layout[budget[i]];
            check(r.w>=150&&r.y==layout[budget[0]].y&&r.y+r.h<layout[suite_rates[0]].y,
                  "Morse suite channel control is too small or overlaps the rate buttons");
            if(i)check(layout[budget[i-1]].x+layout[budget[i-1]].w<r.x,
                       "Morse suite channel controls overlap");
        }
        check(inside({0,0,size.w,size.h},suite_frame)&&suite_all.x+suite_all.w<suite_stop.x&&
              suite_stop.x+suite_stop.w<suite_fail.x&&suite_stop.y==suite_fail.y&&
              suite_fail.x+suite_fail.w<suite_save.x&&suite_fail.y==suite_save.y&&
              suite_save.y+suite_save.h<suite_status.y&&suite_status.y+suite_status.h<received.label_above().y&&
              received.y+received.h<suite_log.label_above().y&&suite_log.h>=90&&
              suite_log.y+suite_log.h<=size.h-margin,
              "Morse suite actions, status, or log overlap or are clipped");
        const auto list=layout[Slot::legacy_key_list],notice=layout[Slot::legacy_key_notice];
        check(list.h>=170&&list.y+list.h<=notice.label_above().y&&
              notice.y+notice.h<layout[Slot::legacy_approve_key].y&&
              layout[Slot::legacy_filter_text].label_above().y>=
                  layout[Slot::legacy_identity].y+layout[Slot::legacy_identity].h,
              "Legacy trust controls must preserve list, notice, and confirmation space");
        const auto map=layout[Slot::legacy_map],reports=layout[Slot::legacy_map_list],
            detail=layout[Slot::legacy_map_detail],clear=layout[Slot::legacy_map_clear];
        const auto above=[](Rect a,Rect b){return a.y+a.h<=b.y;};
        const auto left=[](Rect a,Rect b){return a.x+a.w<b.x;};
        const auto separate=[&](Rect a,Rect b){return above(a,b)||above(b,a)||left(a,b)||left(b,a);};
        Control world{Kind::bitmap,Field::count,Command::none,Bitmap::legacy_map};
        const auto pixels=control_content_layout(world,{},map).widget;
        // Account for the renderer's 12px inset as well as the plot caption.
        check(pixels.w-24==2*(pixels.h-24)&&map.w>=size.w/2&&map.h>=size.h/3&&
              above(clear,map)&&reports.h>=106&&detail.h>=100&&
              (left(map,reports)?(above(reports,detail.label_above())&&reports.x==detail.x):
                (above(map,reports.label_above(23))&&reports.y==detail.y&&left(reports,detail)))&&
              detail.x+detail.w==size.w-margin,
              "World map must use the larger projection and keep both report panes accessible");
        if(size.w==legacy_default_width)
            check(map.w>=700&&reports.y>map.y+map.h,
                  "The default-width window should preserve a useful map above the reports");
        if(size.w==1920)check(map.w>=1400&&left(map,reports),
              "A wide map should use the full height beside a right panel");
        const auto review=layout[Slot::legacy_time_review],choices=layout[Slot::legacy_time_choices],
            hold=layout[Slot::legacy_hold_time],sync=layout[Slot::legacy_sync_clock],
            copy=layout[Slot::legacy_copy_time],select_text=layout[Slot::legacy_correction_text];
        check(review==layout[Slot::legacy_frequency_review]&&choices==layout[Slot::legacy_frequency_choices]&&
              copy==layout[Slot::legacy_copy_frequency]&&hold==layout[Slot::legacy_apply_calibration]&&
              sync==layout[Slot::legacy_reset_calibration]&&choices.w>=320&&choices.h>=108&&
              review.w>=320&&review.h>=100&&select_text.w>=110,
              "Time and Frequency panels should share readable lists, previews and actions");
        const auto picker=layout[Slot::legacy_time_preset],scope=layout[Slot::legacy_time_scan_scope],
            prior=layout[Slot::legacy_oscillator_prior],precision=layout[Slot::legacy_time_precision],
            reference=layout[Slot::legacy_ten_mhz_reference],
            progress=layout[Slot::legacy_time_scan_status],scan_time=layout[Slot::legacy_time_scan];
        const auto with_label=[](Rect r,int h){return Rect{r.x,r.y-h,r.w,r.h+h};};
        const std::array items{map,with_label(review,label_height),with_label(choices,23),select_text,copy,hold,sync};
        for(std::size_t i=0;i<items.size();++i) {
            check(above(clear,items[i])&&above(items[i],picker.label_above()),"Map panel overlaps header or scan");
            for(std::size_t j=i+1;j<items.size();++j)
                check(separate(items[i],items[j]),"World map or calibration controls overlap");
        }
        for(const auto button:{copy,hold,sync})check(button.w>=160&&button.h>=compact_action_height,
             "Correction action caption does not fit");
        check(picker.w>=220&&left(picker,scope)&&left(scope,precision)&&left(precision,prior)&&
              left(prior,scan_time)&&above(scan_time,progress)&&above(picker,reference)&&
              reference.w>=110&&left(reference,progress)&&progress.w>=700&&progress.x+progress.w==size.w-margin&&
              above(detail,picker.label_above())&&above(reports,picker.label_above()),
              "World map scan and report controls overlap");
        const auto tabs=std::array{Slot::legacy_map_ft,Slot::legacy_map_psk,Slot::legacy_map_olivia,
            Slot::legacy_map_contestia,Slot::legacy_map_morse,Slot::legacy_map_clear,Slot::legacy_map_reports,
            Slot::legacy_map_time,Slot::legacy_map_frequency};
        for(std::size_t i=1;i<tabs.size();++i)
            check(left(layout[tabs[i-1]],layout[tabs[i]])&&layout[tabs[i]].y==clear.y,
                  "World map filters and panels must share one row without overlap");
        const auto ft_time=layout[Slot::legacy_map_ft_time],ft_frequency=layout[Slot::legacy_map_ft_frequency],
            ft_gnss=layout[Slot::legacy_map_gnss],
            ft_satellites=layout[Slot::legacy_ft_satellites],ft_scan=layout[Slot::legacy_ft_cal_scan];
        const bool stacked=above(ft_time,ft_frequency)&&above(ft_frequency,ft_gnss)&&above(ft_satellites,ft_scan)&&
            left(ft_scan,map)&&left(ft_satellites,map)&&left(map,ft_time)&&left(map,ft_frequency)&&left(map,ft_gnss);
        const bool paired=left(ft_time,ft_frequency)&&left(ft_frequency,ft_gnss)&&
            ft_time.y==ft_frequency.y&&ft_frequency.y==ft_gnss.y&&
            left(ft_satellites,ft_scan)&&above(ft_time,map)&&above(ft_scan,map);
        check((stacked||paired)&&
              ft_time.y>clear.y+clear.h&&ft_gnss.x+ft_gnss.w==size.w-margin&&
              ft_time.w>=100&&ft_frequency.w>=100&&
              ft_gnss.w>=100&&
              ft_satellites.x==margin&&ft_satellites.y==ft_time.y&&
              ft_satellites.w>=138&&ft_scan.w>=120&&
              ft_scan.x+ft_scan.w<ft_time.x,
              "FT calibration panels and optional satellite scan must fit on a separate second tab row");
        const auto gnss=layout[Slot::legacy_gnss_status],write_gnss=layout[Slot::legacy_gnss_write],
            use_gnss=layout[Slot::legacy_gnss_apply],park_gnss=layout[Slot::legacy_gnss_park];
        check(gnss==reports&&gnss.h>=106&&write_gnss.w>=200&&write_gnss.h>=compact_action_height&&
              use_gnss.w==write_gnss.w&&use_gnss.h>=compact_action_height&&
              park_gnss.w==write_gnss.w&&park_gnss.h>=compact_action_height&&
              separate(gnss,detail)&&park_gnss.x==write_gnss.x&&write_gnss.x==use_gnss.x&&
              park_gnss.y+park_gnss.h<write_gnss.y&&write_gnss.y+write_gnss.h<use_gnss.y&&
              use_gnss.y+use_gnss.h<=detail.y+detail.h,
              "Community GNSS must provide a readable status pane and fitted parked/write/map actions");
        const auto profile=layout[Slot::legacy_profile],carrier=layout[Slot::legacy_carrier],
            ft_slot=layout[Slot::legacy_ft_slot],send=layout[Slot::legacy_send_key];
        check(profile.w>=350&&profile.x+profile.w<carrier.x&&carrier.w>=150&&
              carrier.y==profile.y&&carrier.x+carrier.w<ft_slot.x&&ft_slot.y==carrier.y&&
              ft_slot.w>=144&&ft_slot.x+ft_slot.w<send.x&&send.x+send.w<layout[Slot::legacy_transmit].x,
              "Legacy modulation, carrier, FT slot and send controls overlap");
        const auto rig_status=layout[Slot::legacy_rig_status],audio_status=layout[Slot::legacy_console_status];
        check(audio_status.w>=330&&audio_status.x+audio_status.w<rig_status.x&&rig_status.w>=230&&
              rig_status.x+rig_status.w+12==volume.x&&rig_status.y==volume.y,
              "Legacy radio connection status overlaps the audio controls");
        const auto backend=layout[Slot::legacy_ft_status];
        const auto callsign=layout[Slot::legacy_callsign];
        check(backend.y>callsign.y+callsign.h&&backend.x==margin&&backend.w>=250&&
              backend.x+backend.w<layout[Slot::legacy_hide_messages].x&&
              backend.y==layout[Slot::legacy_monitor].y&&backend.y+backend.h<transcript.label_above().y,
              "Legacy FT4/FT8 status overlaps another row or the message controls");
        const std::array options{layout[Slot::legacy_signature],layout[Slot::legacy_receive_keys],
            layout[Slot::legacy_sos_search],layout[Slot::legacy_sos_notifications]};
        constexpr std::array option_widths{108,240,250,180};
        for(std::size_t i=0;i<options.size();++i) {
            const auto r=options[i];
            check(r.x>callsign.x+callsign.w&&r.x+r.w<=size.w-margin&&r.y>send.y+send.h&&
                  r.y+r.h<backend.y&&r.w>=option_widths[i]&&
                  (size.w<legacy_default_width||r.y==callsign.y),
                  "Legacy key and SOS checkboxes need room for their captions");
            for(std::size_t j=0;j<i;++j) {
                const auto p=options[j];
                check(r.x>p.x+p.w||p.x>r.x+r.w||r.y>p.y+p.h||p.y>r.y+r.h,
                      "Legacy key and SOS checkboxes overlap");
            }
        }
        const auto frequencies=layout[Slot::legacy_frequencies],scan=layout[Slot::legacy_scan_list];
        const auto add=layout[Slot::legacy_scan_add],group=layout[Slot::legacy_scan_group];
        const auto remove=layout[Slot::legacy_scan_remove],scan_clear=layout[Slot::legacy_scan_clear];
        const auto start=layout[Slot::legacy_scan_start],scan_status=layout[Slot::legacy_scan_status];
        const auto rf_detail=layout[Slot::legacy_rf_detail];
        const auto show=layout[Slot::legacy_frequency_group],presets=layout[Slot::legacy_shift_oscillator];
        check(show.x==margin&&show.w>=155&&show.x+show.w<presets.x&&show.y==presets.y&&
              presets.w>=600&&presets.x+presets.w==size.w-margin&&
              presets.y+presets.h<frequencies.label_above(23).y&&
              frequencies.w>=590&&frequencies.h>=210&&frequencies.x+frequencies.w<scan.x&&
              frequencies.h==scan.h&&frequencies.y==scan.y&&scan.w>=250&&scan.x+scan.w==size.w-margin,
              "Legacy frequency and scan lists must have separate readable columns");
        check(frequencies.y+frequencies.h<add.y&&add.x==frequencies.x&&add.x+add.w<group.x&&
              group.x+group.w<=frequencies.x+frequencies.w&&group.x+group.w<remove.x&&
              remove.x+remove.w<scan_clear.x&&scan_clear.x+scan_clear.w<start.x&&start.x+start.w==scan.x+scan.w&&
              start.w>=160&&add.y==group.y&&group.y==remove.y&&remove.y==scan_clear.y&&scan_clear.y==start.y&&
              start.y+start.h<scan_status.y&&scan_status.y+scan_status.h<rf_detail.label_above().y&&rf_detail.h>=90,
              "Legacy scan actions must fit below their lists without obscuring status or radio details");
        const DesktopLayout baseline(size.w,size.h,false,false,false,false,false);
        check(baseline[Slot::legacy_oscillator_prior]==Rect{}&&
              baseline[Slot::legacy_time_preset].w>picker.w&&
              baseline[Slot::legacy_time_precision].w>precision.w&&
              left(baseline[Slot::legacy_time_precision],scan_time)&&
              baseline[Slot::legacy_time_scan_status]==progress&&baseline[Slot::legacy_map]==map&&
              baseline[Slot::legacy_map_ft_time]==ft_time&&
              baseline[Slot::legacy_map_ft_frequency]==ft_frequency&&
              baseline[Slot::legacy_map_gnss]==ft_gnss,
              "Hidden developer calibration control must return its space to the ordinary time scan row");
    }
}
void fast_responsive_geometry() {
    check(fast_default_height==800+transceiver_row_height&&fast_min_height==720+transceiver_row_height,
        "Fast sizing defaults must remain compact without changing shared window dimensions");
    Control mode{Kind::choice};mode.page=Page::fast_simulation;mode.row=0;mode.stretch=3;
    const std::array controls{mode};
    const Rect fast_viewport=fast_page_rect(default_width,fast_min_height);
    const auto actual=control_layout(controls.front(),{},default_width,fast_min_height,controls,
        true,false,fast_viewport).frame;
    const auto fallback=control_layout(controls.front(),{},default_width,fast_min_height,controls).frame;
    check(actual.y==110+transceiver_row_height&&fallback.y==283+transceiver_row_height,
        "Fast row controls must use the actual page viewport while generic callers retain their configured fallback geometry");
    for(const int width:{min_width,default_width,1600})
    for(const int content_height:{720,760,800,839,840,878,879,919,920,976}) {
        const int height=content_height+transceiver_row_height;
        const DesktopLayout layout(width,height);
        const auto history=layout[Slot::fast_history];
        const auto plot=layout[Slot::fast_waveform];
        check(history.h>=fast_signal_row_height+2&&
              (height<fast_default_height||history.h>=110)&&
              history.y+history.h<=plot.y&&plot.y+plot.h<=layout[Slot::fast_snr].y&&
              layout[Slot::fast_status].y+layout[Slot::fast_status].h<=height-104,
            "Compact Fast Console lists, plots, and status must fit without crossing adjacent sections");
        const auto security=layout[Slot::fast_encryption],key=layout[Slot::fast_key];
        const auto open=layout[Slot::fast_open_key],generate=layout[Slot::fast_generate_key];
        const auto tape_time=layout[Slot::fast_epoch],mark_tape=layout[Slot::fast_mark_tape],composer=layout[Slot::fast_text];
        const auto cancel=layout[Slot::fast_cancel],qr=layout[Slot::fast_qr];
        check(tape_time.w>=180&&tape_time.h>=24&&tape_time.x>=cancel.x+cancel.w+10&&
              tape_time.x+tape_time.w<mark_tape.x&&mark_tape.x+mark_tape.w+12<=qr.x&&
              mark_tape.y==tape_time.y&&mark_tape.h==tape_time.h&&tape_time.label_above().y>=composer.y+composer.h&&
              tape_time.y+tape_time.h<security.label_above().y,
            "Fast Console tape time and mark must fit among the composer, source actions, QR and security row");
        const auto receive_time=layout[Slot::fast_receive_time],paste=layout[Slot::fast_paste_signal];
        check(receive_time.w>=140&&receive_time.h==action_height&&receive_time.y==paste.y&&
              receive_time.x>=paste.x+paste.w+12&&receive_time.x+receive_time.w<=history.x+history.w&&
              receive_time.y>=qr.y+qr.h&&receive_time.y+receive_time.h<plot.label_above().y,
            "Fast Receive time must fit beside the Signals actions clear of the QR and plots");
        const Control list{Kind::list,Field::fast_history,Command::none,Bitmap::none,Page::console,0,"Signals"};
        const auto history_label=control_content_layout(list,{},history).label;
        check(security.x==margin&&security.w>=270&&key.w>=500&&open.w>=140&&generate.w>=140&&
              security.y==key.y&&key.y==open.y&&open.y==generate.y&&
              security.x+security.w+12==key.x&&key.x+key.w+12==open.x&&
              open.x+open.w+12==generate.x&&generate.x+generate.w==width-margin&&
              layout[Slot::fast_qr].y+layout[Slot::fast_qr].h+7<=generate.y&&
              generate.y+generate.h+3<=history_label.y,
            "Fast security and key actions must fit above Signals and Files without clipping");
        if(content_height<920) {
            const auto text=layout[Slot::fast_text],choose=layout[Slot::fast_source_action];
            const auto copy=layout[Slot::fast_copy_signal],plot_label=plot.label_above();
            check(text.h>=64&&choose.y>=text.y+text.h+8&&
                  choose.y+choose.h+5<=security.y-label_height&&
                  history.y+history.h+4<=copy.y&&copy.y+copy.h+6<=plot_label.y,
                "Compact Fast Console composer, QR, source/key actions, list actions, or plot labels overlap");
        }
        const auto viewport=fast_page_rect(width,height);
        const auto page_bottom=viewport.y+viewport.h;
        Control ordinary_action{Kind::action};ordinary_action.page=Page::fast_simulation;ordinary_action.row=3;
        const auto ordinary=control_layout(ordinary_action,{},width,height,{&ordinary_action,1},true,false,viewport).frame;
        Control suite_frame{Kind::label};suite_frame.slot=suite_frame.panel=Slot::fast_suite_frame;
        const auto suite=control_layout(suite_frame,{},width,height,{&suite_frame,1},true,false,viewport);
        const auto suite_title=layout[Slot::fast_suite_title],suite_status=layout[Slot::fast_suite_status];
        const auto suite_noise=layout[Slot::fast_suite_noise];
        const auto suite_spreads=layout[Slot::fast_suite_spreads],suite_expected=layout[Slot::fast_suite_expected];
        const auto suite_channels=layout[Slot::fast_suite_channels],suite_log=layout[Slot::fast_suite_log];
        check(suite.border&&!suite.has_label&&contains(viewport,suite.frame)&&ordinary.y+ordinary.h<suite.frame.y,
              "Fast test suite must have a separate frame below the ordinary action");
        for(const auto part:{suite_title,suite_status,suite_noise,suite_spreads,suite_expected,suite_channels,suite_log,suite_log.label_above()})
            check(contains(suite.frame,part),"Fast test suite control escaped the frame");
        check(suite_status.x+suite_status.w<suite_noise.x&&suite_status.y==suite_noise.y&&
              suite_noise.y+suite_noise.h<suite_spreads.y,
            "The suite noise toggle overlapped the status or scope buttons");
        check(suite_spreads.y==suite_expected.y&&suite_spreads.x+suite_spreads.w<suite_expected.x&&
              suite_expected.y+suite_expected.h<suite_channels.y&&suite_channels.y+suite_channels.h<suite_log.label_above().y&&
              suite_spreads.w>=290&&suite_expected.w>=510&&suite_channels.w>=730&&suite_log.h>=148,
              "Fast test suite buttons must reserve full live-mode labels and leave a usable log viewport");
        const auto detail=layout[Slot::fast_detail];
        check(detail.h>=160&&detail.y+detail.h<=page_bottom&&
              layout[Slot::fast_auth].y+layout[Slot::fast_auth].h<=detail.y,
            "Fast developer details must remain inside the actual page viewport at compact heights");
        check(layout[Slot::fast_waterfall].h>=100&&layout[Slot::fast_constellation_plot].h>=100,
            "Compact Fast plots must retain a visible minimum height");
        const auto status=layout[Slot::fast_status],profile=layout[Slot::fast_profile];
        Rect previous{};
        for(const auto slot:{Slot::fast_spread,Slot::fast_selective,Slot::fast_margin}) {
            const auto assumption=layout[slot];
            check(assumption.w>=120&&assumption.h==field_height&&!persistent_slot(slot)&&
                  assumption.y-label_height>=status.y+status.h+4&&
                  assumption.y+assumption.h+7<=profile.y-label_height&&
                  contains(viewport,assumption)&&contains(viewport,assumption.label_above()),
                "Fast receiver assumptions must fit on Console between full-width status and persistent profile controls");
            if(previous.w)check(assumption.x==previous.x+previous.w+8&&assumption.y==previous.y,
                "Fast receiver assumptions must share one ordered three-column row");
            else check(assumption.x==margin,"Fast receiver assumptions must start at the shared margin");
            previous=assumption;
        }
        check(previous.x+previous.w==width-margin,
            "Fast receiver assumptions must use the available Console width");
        const auto expected=layout[Slot::fast_expected_snr];
        check(layout[Slot::fast_spread].w>=400&&profile.x==margin&&profile.w>=500&&
              profile.x+profile.w<expected.x&&profile.y==expected.y&&expected.x+expected.w==width-margin,
            "Fast profile and expected SNR should span the available width");
        check(page_bottom+4==profile.y-label_height,
            "Fast page clipping must leave a clear gap above persistent profile labels");
    }
    check(DesktopLayout(default_width,default_height)[Slot::fast_detail]==Rect{16,580+transceiver_row_height,1212,160},
        "Fast developer geometry at the established regular height changed");
}
void document_widths() {
    for(const auto viewport:{480,1000,1400}) {
        const auto full=document_content_width(viewport);
        check(full+2*document_side_padding==viewport,"Document content lost its shared horizontal margins");
        check(document_content_width(viewport,17)+17==full,"Native scrollbar reservation changed shared document margins");
    }
    check(document_content_width(100)==document_min_content_width&&document_content_width(240,30)==document_min_content_width,
        "Small native viewports ignored the shared minimum document content width");
}
void supported_sizes() {
    for (const auto size : {Rect{0, 0, min_width, min_height}, Rect{0, 0, min_width, default_height},
                            Rect{0, 0, min_width, 1200}, Rect{0, 0, 1920, min_height},
                            Rect{0, 0, default_width, default_height},
                            Rect{0, 0, 1387, 1097}, Rect{0, 0, 1920, 1080}, Rect{0, 0, 1920, 1128}}) {
        const DesktopLayout layout(size.w, size.h);
        const auto fast_qr=layout[Slot::fast_qr],fast_brightness=layout[Slot::fast_qr_brightness];
        check(fast_brightness.x==fast_qr.x&&fast_brightness.w==fast_qr.w&&
              fast_brightness.y+fast_brightness.h<fast_qr.y&&fast_qr.w==fast_qr.h&&
              fast_qr.y+fast_qr.h<layout[Slot::fast_generate_key].y,
              "Fast QR brightness must fit above its preview without overlapping key controls");
        const auto fast_key=layout[Slot::fast_key],fast_history=layout[Slot::fast_history],fast_files=layout[Slot::fast_files];
        check(fast_history.y==fast_key.y+fast_key.h+35&&fast_files.y==fast_history.y&&
              fast_history.y-label_height>fast_key.y+fast_key.h,
              "Fast history and file lists must reclaim the filename row while retaining clear labels");
        for(const auto audio_slots:{std::array{Slot::fast_volume,Slot::fast_exclusive,Slot::fast_diagnostics},
                                    std::array{Slot::legacy_volume,Slot::legacy_exclusive,Slot::legacy_status}}) {
            const auto volume=layout[audio_slots[0]],exclusive=layout[audio_slots[1]],status=layout[audio_slots[2]];
            check(volume.y==size.h-31&&exclusive.y==volume.y&&volume.h==field_height&&exclusive.h==volume.h&&
                  volume.w>=132&&exclusive.w>=116&&volume.x+volume.w+12==exclusive.x&&
                  exclusive.x+exclusive.w==size.w-margin&&status.x+status.w+12==volume.x,
                  "Every modem must keep its volume and Exclusive controls adjacent at the lower right, clear of status");
            Control choice{Kind::choice};choice.slot=audio_slots[0];choice.label="TX volume";choice.open_upward=true;
            const auto native=control_layout(choice,{},size.w,size.h,std::span<const Control>{&choice,1});
            check(native.has_label&&native.label.y==volume.y-label_height&&native.widget==volume&&native.popup_upward,
                  "TX volume must retain its native label and upward dropdown geometry");
        }
        check(layout[Slot::fast_diagnostics].w>=552&&
              layout[Slot::fast_expected_snr].y+field_height<layout[Slot::fast_volume].y-label_height,
              "Audio volume labels overlap the preceding modem controls or waterfall");
        const auto active_slot=[](Slot slot) {
            switch(slot) {
            // Screensaver lays these out in Application::control_layout.
            // test_satellite_transceiver checks both header arrangements.
            case Slot::automatic_file_saving:case Slot::satellite_auto_clock:case Slot::simple_mode:
            case Slot::reserved_legacy_history:case Slot::reserved_legacy_gpu:
            // The default layout has no virtual radio. The separate virtual
            // geometry checks cover both satellite and terrestrial rows.
            case Slot::transceiver_time_acceleration:case Slot::transceiver_added_noise:case Slot::transceiver_spread:
            case Slot::transceiver_scale:case Slot::transceiver_gain:case Slot::transceiver_receive_path:
            case Slot::legacy_console_dial:case Slot::legacy_rig:case Slot::legacy_console_sideband:
            case Slot::legacy_mono:case Slot::legacy_device:case Slot::legacy_suite_input:
            case Slot::legacy_dial:case Slot::legacy_sideband:
            case Slot::fast_device:case Slot::fast_mono:case Slot::fast_baseband_oscillator:
            case Slot::fast_shift_oscillator:case Slot::fast_shift_hz:case Slot::matrix_link_baseband:
            case Slot::matrix_link_shift_oscillator:case Slot::matrix_link_rf_shift:return false;
            default:break;
            }
            if(slot>=Slot::fast_profile&&slot<=Slot::legacy_mono)return true;
            if(slot>=Slot::matrix_scope)return true;
            switch(slot) {
            case Slot::header:case Slot::fast_mode:case Slot::gpu:case Slot::developer_mode:
            case Slot::shellcode_mode:case Slot::clear:case Slot::tabs:case Slot::page:return true;
            default:return false;
            }
        };
        for (std::size_t index=1;index<static_cast<std::size_t>(Slot::count);++index) {
            const auto slot=static_cast<Slot>(index);
            // Developer-only choices and their alternative QR occupy mutually
            // exclusive areas and are checked in matrix_console_geometry.
            if(slot==Slot::matrix_link_environment||slot==Slot::matrix_link_rf_environment||
               slot==Slot::matrix_link_command||slot==Slot::matrix_load_link_command||
               slot==Slot::matrix_preamble_repeats||slot==Slot::matrix_workspace)continue;
            const auto rect=layout[slot];
            if(active_slot(slot))
                check(rect.w>0&&rect.h>0&&contains_desktop_slot(size,slot,rect),
                      "A surviving modem control falls outside its window or scrollable suite content");
            else check(rect==Rect{},"A hidden or retired control reserved space on an operating page");
        }
        const auto mode=layout[Slot::fast_mode],gpu=layout[Slot::gpu];
        const auto developer=layout[Slot::developer_mode],shellcode=layout[Slot::shellcode_mode];
        const auto clear=layout[Slot::clear],header=layout[Slot::header];
        check(header.x+header.w<mode.x&&mode.x+mode.w<gpu.x&&
              gpu.x+gpu.w==developer.x&&developer.x==shellcode.x&&developer.y+developer.h<=shellcode.y&&
              shellcode.x+shellcode.w<layout[Slot::transceiver_tuning].x&&clear.x+clear.w==size.w-margin,
              "The shared heading, modem selector and mode controls must remain ordered and separate");
    }
}



void compact_link_header() {
    for(const auto size:{Rect{0,0,min_width,min_height},Rect{0,0,default_width,default_height},
                         Rect{0,0,1387,1089},Rect{0,0,1920,1128}}) {
        const DesktopLayout layout(size.w,size.h);
        check(page_rect(size.w,size.h)==layout[Slot::page]&&
              tabs_rect(size.w,size.h).y==layout[Slot::tabs].y,
              "Shared page and tab helpers must use the generic fallback geometry");
        const std::vector<PageDefinition> definitions{{Page::console,"console","Console"},
            {Page::matrix_setup,"matrix-setup","Matrix Modem"}};
        const auto tabs=tab_layout(size.w,size.h,definitions);
        check(tabs.front().frame.y==layout[Slot::tabs].y,
              "Tab frames must align with the configured viewport");
        std::array<Control,2> controls{Control{Kind::text},Control{Kind::text}};
        controls[0].slot=Slot::matrix_message_editor;controls[1].slot=Slot::fast_text;
        for(const auto& control:controls)
            check(control_layout(control,{},size.w,size.h,controls).frame==layout[control.slot],
                  "Native control geometry must match the surviving modem slots");
    }
}

void adapter_helpers() {
    const Rect rect{10, 20, 100, 80};
    check(rect.label_above() == Rect{10, 4, 100, 16}, "native field label geometry changed");
    check(rect.without_footer() == Rect{10, 20, 100, 56}, "compact action footer reservation changed");
    check(rect.without_footer(100).h == 0, "footer reservation produced negative content height");
    check(!persistent_slot(Slot::none) && !persistent_slot(Slot::message) && !persistent_slot(Slot::paste_previous) &&
          !persistent_slot(Slot::tabs) && persistent_slot(Slot::header) &&
          persistent_slot(Slot::developer_mode) && persistent_slot(Slot::matrix_header_status) &&
          persistent_slot(Slot::ft_intensive) && persistent_slot(Slot::gpu),
          "page membership changed");
    const std::vector<PageDefinition> pages{{Page::matrix_setup,"first","First",true,180},{Page::console,"second","Second",false,75}};
    const auto tabs=tab_layout(default_width,default_height,pages);
    check(tabs.size()==2&&tabs[0].page==Page::matrix_setup&&tabs[1].page==Page::console&&
          tabs[0].frame.w==180&&tabs[1].frame.w==75&&tabs[1].frame.x==tabs[0].frame.x+180&&
          tabs[0].frame.y==tabs[1].frame.y,
          "Native tab placement lost shared declaration order or widths");
}
void relative_controls() {
    std::vector<Control> controls(3,Control{Kind::text});
    for(std::size_t index=0;index<controls.size();++index)controls[index].instance=static_cast<unsigned>(index);
    FieldState state;state.options={{"preset","Preset"}};
    controls[0].stretch=0;
    auto layout=control_layout(controls[0],state,default_width,default_height,controls);
    check(layout.frame.w==0&&layout.widget.w==0&&layout.suggestions.w==0,
        "Zero stretch produced a negative editor or suggestion width");
    for(auto& control:controls)control.stretch=0;
    for(const auto& control:controls) {
        layout=control_layout(control,state,default_width,default_height,controls);
        check(layout.frame.w==0&&layout.frame.x==24,"All-zero row did not remain empty");
    }
    const auto available=DesktopLayout(default_width,default_height)[Slot::page].w-16;
    for(auto& control:controls)control.stretch=std::numeric_limits<unsigned>::max();
    for(std::size_t index=0;index<controls.size();++index) {
        layout=control_layout(controls[index],state,default_width,default_height,controls);
        check(layout.frame.x==24+available*static_cast<int>(index)/3&&layout.frame.w==available/3-8,
            "Large relative stretch weights overflowed their shared allocation");
    }
    for(const auto kind:{Kind::text,Kind::bitmap})for(const auto caption:{BitmapCaption::footer,BitmapCaption::overlay_error}) {
        controls[0].kind=kind;controls[0].bitmap_caption=caption;controls[0].stretch=0;controls[0].footer_height=100;
        layout=control_layout(controls[0],state,default_width,default_height,controls);
        for(const auto rect:{layout.widget,layout.suggestions,layout.caption})
            check(rect.w>=0&&rect.h>=0,"Exhausted control allocation produced a negative native rectangle");
        check(contains(layout.frame,layout.widget)&&(!layout.has_caption||contains(layout.frame,layout.caption)),
            "Zero-sized native content escaped its shared frame");
    }
}
void declaration_identity() {
    // Ordinary labels have no field/action binding. Their declaration addresses
    // still distinguish positions, as do repeated instances of the same action.
    std::vector<Control> labels(3,Control{Kind::label});
    labels[0].label="First";labels[1].label="Second";labels[2].label="Third";
    const auto require_ordered=[](const std::vector<Control>& controls) {
        auto previous=control_layout(controls.front(),{},default_width,default_height,controls).frame;
        for(std::size_t index=1;index<controls.size();++index) {
            const auto next=control_layout(controls[index],{},default_width,default_height,controls).frame;
            check(previous.x+previous.w<next.x&&previous.y==next.y,
                "Identically bound ordinary controls lost their declaration order");
            previous=next;
        }
    };
    require_ordered(labels);
    std::vector<Control> actions(3,Control{Kind::action});
    for(auto& action:actions)action.command=Command::clear_received;
    require_ordered(actions);

    // Copies are used by shared callers as well. Their binding identity must
    // distinguish page/persistent scope, menu membership and explicit instance.
    std::vector<Control> scoped(3,Control{Kind::text,Field::matrix_message_text});
    scoped[1].persistent=true;scoped[2].instance=1;
    require_ordered(scoped);
    for(const auto& declaration:scoped) {
        const auto copy=declaration;
        check(control_layout(copy,{},default_width,default_height,scoped).frame==
              control_layout(declaration,{},default_width,default_height,scoped).frame,
              "Copied binding matched a different persistent scope or instance");
    }
    std::vector<Control> menu{
        {Kind::action,Field::count,Command::clear_received},
        {Kind::action,Field::count,Command::clear_received},
        {Kind::action,Field::count,Command::clear_received}
    };
    menu[0].menu=Menu::keyfile;menu[2].menu=Menu::keyfile;menu[2].persistent=true;
    require_ordered(menu);
    for(const auto& declaration:menu) {
        const auto copy=declaration;
        check(control_layout(copy,{},default_width,default_height,menu).frame==
              control_layout(declaration,{},default_width,default_height,menu).frame,
              "Copied action confused a menu, ordinary action or persistent menu");
    }
    auto other_page=scoped[1];other_page.page=Page::matrix_setup;scoped.push_back(other_page);
    const auto copy=scoped.back();
    check(control_layout(copy,{},default_width,default_height,scoped).frame.x==24,
        "Copied binding borrowed another page's row allocation");
}
void expanded_bitmaps() {
    Control bitmap{Kind::bitmap};bitmap.bitmap_caption=BitmapCaption::overlay_error;bitmap.surface=1;
    for(const auto bounds:{Rect{0,0,default_width,default_height},Rect{0,0,min_width,min_height},
                          Rect{0,0,1920,1128},Rect{0,0,1080,1920},Rect{0,0,0,0}}) {
        const auto layout=control_layout(bitmap,{},bounds.w,bounds.h,{});
        check(layout.frame==bounds&&layout.widget==bounds,"Expanded bitmap did not fill the available viewport");
        check(layout.caption_overlay&&contains(bounds,layout.caption)&&!layout.has_label,
              "Expanded error caption escaped the viewport or reserved an ordinary desktop label");
    }
}
void matrix_console_geometry() {
    constexpr Rect work{0,24,1280,876};
    check(fit_window_height({10,24,1244,840},work,matrix_min_height)==Rect{10,24,1244,840}&&
          fit_window_height({10,80,1244,840},work,matrix_min_height)==Rect{10,60,1244,840}&&
          fit_window_height({10,24,1244,976},work,matrix_min_height)==Rect{10,24,1244,876}&&
          fit_window_height({10,24,1244,976},{0,24,1280,720},matrix_min_height)==Rect{10,24,1244,800+transceiver_row_height},
          "Fitting a restored Matrix window must honor its minimum and preserve heights that fit");
    for(const auto size:{Rect{0,0,900,720+transceiver_row_height},Rect{0,0,min_width,matrix_min_height},
                         Rect{0,0,default_width,matrix_default_height},
                         Rect{0,0,min_width,min_height},Rect{0,0,default_width,default_height},
                         Rect{0,0,1920,1080}}) {
        const DesktopLayout layout(size.w,size.h);
        // The suite page scrolls. Its content keeps a usable results area
        // even when the viewport ends above the toolbar or results.
        const auto suite_viewport=matrix_page_rect(size.w,size.h);
        const auto suite_results=layout[Slot::matrix_suite_results];
        const auto suite_toolbar=layout[Slot::matrix_suite_run_all];
        const auto suite_overlap=layout[Slot::matrix_suite_overlap_3];
        constexpr std::array suite_filters{Slot::matrix_suite_overlap_1,Slot::matrix_suite_overlap_2,
            Slot::matrix_suite_overlap_3,Slot::matrix_suite_ssb_filter};
        int filter_right=0;
        for(const auto slot:suite_filters) {
            const auto rect=layout[slot];
            check(rect.w>=(size.w>=min_width?250:200)&&rect.h>0&&rect.y==suite_overlap.y&&
                  rect.x>=filter_right&&rect.x+rect.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width,
                  "Matrix suite overlap and SSB filter controls must fit the scrollable viewport");
            filter_right=rect.x+rect.w;
        }
        constexpr std::array fhss_rows{
            std::array{Slot::matrix_suite_fhss_4,Slot::matrix_suite_dwell_4,Slot::matrix_suite_loss_4,Slot::matrix_suite_carrier_4},
            std::array{Slot::matrix_suite_fhss_5,Slot::matrix_suite_dwell_5,Slot::matrix_suite_loss_5,Slot::matrix_suite_carrier_5},
            std::array{Slot::matrix_suite_fhss_6,Slot::matrix_suite_dwell_6,Slot::matrix_suite_loss_6,Slot::matrix_suite_carrier_6},
            std::array{Slot::matrix_suite_fhss_7,Slot::matrix_suite_dwell_7,Slot::matrix_suite_loss_7,Slot::matrix_suite_carrier_7}};
        int previous_bottom=suite_overlap.y+suite_overlap.h;
        constexpr std::array carriers{Slot::matrix_suite_carrier_1,Slot::matrix_suite_carrier_2,Slot::matrix_suite_carrier_3};
        int carrier_right=0;
        for(const auto slot:carriers) {
            const auto rect=layout[slot];
            check(rect.w>=250&&rect.h>0&&rect.y-label_height>=previous_bottom&&rect.x>=carrier_right&&
                  rect.x+rect.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width,
                  "Matrix suite carrier controls must fit the scrollable viewport");
            carrier_right=rect.x+rect.w;
        }
        previous_bottom=layout[carriers.front()].y+layout[carriers.front()].h;
        for(const auto& row:fhss_rows) {
            int previous_right=0;
            for(const auto slot:row) {
                const auto rect=layout[slot];
                check(rect.w>=(size.w>=min_width?250:200)&&rect.h>0&&rect.y-label_height>=previous_bottom&&
                      rect.x>=previous_right&&rect.x+rect.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width,
                      "Matrix suite FHSS controls must fit the scrollable viewport with room for labels");
                previous_right=rect.x+rect.w;
            }
            previous_bottom=layout[row.front()].y+layout[row.front()].h;
        }
        constexpr std::array interference_rows{Slot::matrix_suite_interference_8,
            Slot::matrix_suite_interference_9,Slot::matrix_suite_interference_family};
        int interference_right=0;
        for(const auto slot:interference_rows) {
            const auto rect=layout[slot];
            check(rect.w>=(size.w>=min_width?150:130)&&rect.h>0&&rect.y-label_height>=previous_bottom&&
                  rect.x>=interference_right&&rect.x+rect.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width,
                  "Matrix interference controls must fit in three columns on their existing row");
            interference_right=rect.x+rect.w;
        }
        previous_bottom=layout[interference_rows.front()].y+layout[interference_rows.front()].h;
        check(suite_toolbar.y>previous_bottom&&suite_results.y>suite_toolbar.y+suite_toolbar.h&&
              suite_results.h>=160&&suite_results.x+suite_results.w<=suite_viewport.x+suite_viewport.w-page_scrollbar_width&&
              (size.h>=920+transceiver_row_height||suite_results.y+suite_results.h>suite_viewport.y+suite_viewport.h),
              "Matrix suite results and toolbar must remain reachable by scrolling");
        const auto power=layout[Slot::matrix_link_power],unit=layout[Slot::matrix_link_power_unit];
        const auto loss=layout[Slot::matrix_link_loss],noise=layout[Slot::matrix_link_noise];
        const auto margin_control=layout[Slot::matrix_link_margin];
        const auto clock=layout[Slot::matrix_clock_accuracy],region=layout[Slot::matrix_clock_region];
        const auto offset=layout[Slot::matrix_clock_offset],audio=layout[Slot::matrix_audio_error];
        const auto spread=layout[Slot::matrix_link_spread],doppler=layout[Slot::matrix_link_doppler];
        const auto link_status=layout[Slot::matrix_link_status],qr=layout[Slot::matrix_qr];
        const auto carrier=layout[Slot::matrix_link_carrier],fhss=layout[Slot::matrix_fhss];
        const auto dwell=layout[Slot::matrix_fhss_dwell];
        const auto list=layout[Slot::matrix_fhss_list],schedule=layout[Slot::matrix_fhss_status];
        const auto apply=layout[Slot::matrix_fhss_apply];
        check(carrier.y==fhss.y&&fhss.y==dwell.y&&dwell.y+dwell.h==link_status.y+link_status.h&&
              carrier.x+carrier.w<fhss.x&&fhss.x+fhss.w<dwell.x&&dwell.x+dwell.w<link_status.x&&
              fhss.w>0&&dwell.w>0,
              "Matrix FHSS selectors must follow the carrier and precede link status");
        check(list.y==schedule.y&&list.x+list.w<schedule.x&&list.y+list.h<apply.y&&
              apply.x==list.x&&apply.y+apply.h<=size.h-margin&&schedule.y+schedule.h<=size.h-margin&&
              list.h>0&&schedule.h>0,
              "Matrix FHSS list, schedule and Apply action must fit without overlap");
        const auto brightness=layout[Slot::matrix_qr_brightness],operation=layout[Slot::matrix_operation];
        const auto security=layout[Slot::matrix_security],key=layout[Slot::matrix_key_entry];
        const auto open=layout[Slot::matrix_open_keyfile],generate=layout[Slot::matrix_generate_keyfile];
        const auto fec_channel=layout[Slot::matrix_fec_channel],observer=layout[Slot::matrix_observer_ratio];
        const auto key_status=layout[Slot::matrix_key_status],resume=layout[Slot::matrix_resume_key];
        const auto carrier_power=layout[Slot::matrix_carrier_power],carrier_ratio=layout[Slot::matrix_carrier_ratio];
        const auto carrier_call=layout[Slot::matrix_carrier_callsign];
        const auto aux_only=layout[Slot::matrix_aux_only],carrier_status=layout[Slot::matrix_carrier_status];
        check(carrier_power.y==carrier_ratio.y&&carrier_ratio.y==carrier_call.y&&
              carrier_call.y==aux_only.y&&aux_only.y==carrier_status.y&&
              carrier_power.x+carrier_power.w<carrier_ratio.x&&carrier_ratio.x+carrier_ratio.w<carrier_call.x&&
              carrier_call.x+carrier_call.w<aux_only.x&&
              aux_only.x+aux_only.w<carrier_status.x&&carrier_status.w>0&&
              carrier_power.y-label_height>=qr.y+qr.h&&carrier_power.y-label_height>=security.y+security.h,
              "Matrix carrier controls must share a row below the QR and key controls");
        const auto action=layout[Slot::matrix_run_operation];
        const auto cancel=layout[Slot::matrix_cancel],message=layout[Slot::matrix_message_editor];
        const auto transmit_noise=layout[Slot::matrix_transmit_noise];
        const auto modem=layout[Slot::fast_mode],header_status=layout[Slot::matrix_header_status];
        const auto preset=layout[Slot::matrix_link_preset];
        const auto operation_status=layout[Slot::matrix_operation_status];
        const auto signal_list=layout[Slot::matrix_signals],scope=layout[Slot::matrix_scope];
        const auto attach=layout[Slot::matrix_attach_file],use_text=layout[Slot::matrix_use_text_draft];
        const auto file_draft=layout[Slot::matrix_file_draft];
        const auto save=layout[Slot::matrix_save_file],remove=layout[Slot::matrix_delete_signal];
        const auto bits=layout[Slot::matrix_message_bits],use_bits=layout[Slot::matrix_use_bits_draft];
        const auto detail=layout[Slot::matrix_signal_detail];
        const auto previous_page=layout[Slot::matrix_previous_text_page],next_page=layout[Slot::matrix_next_text_page];
        check(attach.w>=96&&attach.h==compact_action_height&&attach.y==use_text.y&&
              file_draft.x>=message.x+100&&file_draft.y==attach.y&&file_draft.x+file_draft.w<attach.x&&
              attach.x+attach.w<use_text.x&&use_text.w>=90&&use_bits.w>=90&&
              use_text.x+use_text.w==message.x+message.w&&use_text.y+use_text.h==message.y&&
              bits.x+bits.w==use_bits.x+use_bits.w&&use_bits.y+use_bits.h==bits.y&&
              save.w>=96&&save.h==compact_action_height&&save.y==remove.y&&
              save.x>=signal_list.x+140&&save.x+save.w<remove.x&&
              remove.x+remove.w==signal_list.x+signal_list.w&&remove.y+remove.h==signal_list.y&&
              detail.y==signal_list.y&&detail.x>=signal_list.x+signal_list.w,
              "Matrix attachment actions must fit the existing editor and received-message headers");
        const auto toggle_text=layout[Slot::matrix_toggle_signal_text];
        check(toggle_text.x-detail.x>=140&&toggle_text.w>=48&&toggle_text.x+toggle_text.w<previous_page.x&&
              toggle_text.y==previous_page.y&&toggle_text.y+toggle_text.h==detail.y&&
              previous_page.w>=24&&next_page.w>=24&&
              previous_page.x+previous_page.w<next_page.x&&next_page.x+next_page.w==detail.x+detail.w&&
              previous_page.y==next_page.y&&previous_page.y+previous_page.h==detail.y&&
              next_page.y+next_page.h==detail.y,
              "Matrix text paging buttons must fit beside the details title");
        const auto waterfall=layout[Slot::matrix_waterfall],status=layout[Slot::matrix_status];
        const auto cpu=layout[Slot::matrix_cpu_activity],gpu=layout[Slot::matrix_gpu_activity];
        const auto volume=layout[Slot::matrix_volume];
        check(header_status.y==modem.y&&header_status.h==modem.h&&modem.x+modem.w<header_status.x&&
              header_status.x+header_status.w<layout[Slot::gpu].x&&
              (size.w<min_width||header_status.w>=236),
              "Matrix session status must fit between the modem and GPU controls");
        check(power.y==unit.y&&unit.y==loss.y&&loss.y==noise.y&&noise.y==margin_control.y&&
              power.x+power.w<unit.x&&unit.x+unit.w<loss.x&&loss.x+loss.w<noise.x&&
              noise.x+noise.w<margin_control.x&&margin_control.x+margin_control.w<link_status.x&&
              link_status.y>=power.y-label_height&&link_status.x+link_status.w<qr.x,
              "Matrix link assumptions must share the first compact Console row");
        check(spread.y==doppler.y&&power.y+power.h<=spread.y-label_height&&
              spread.x==power.x&&spread.w>=300&&spread.x+spread.w<doppler.x&&doppler.x+doppler.w<qr.x,
              "Matrix spread and Doppler controls belong in the second row, clear of the QR");
        check(doppler.y+doppler.h<=clock.y-label_height&&clock.y==region.y&&region.y==offset.y&&
              offset.y==audio.y&&clock.x+clock.w<region.x&&region.x+region.w<offset.x&&
              offset.x+offset.w<audio.x&&audio.x+audio.w<qr.x&&
              audio.y+audio.h<=security.y-label_height&&clock.w>=100&&audio.w>=100,
              "Matrix timing editors must share their own row clear of the QR and security controls");
        check(layout[Slot::matrix_link_environment]==Rect{}&&layout[Slot::matrix_link_rf_environment]==Rect{},
              "Matrix must reclaim the oscillator environment slots outside Developer mode");

        const DesktopLayout developer(size.w,size.h,true,false,true);
        const auto command=developer[Slot::matrix_link_command],load=developer[Slot::matrix_load_link_command];
        for(const auto* console:{&layout,&developer}) {
            const auto status=(*console)[Slot::matrix_link_status],last=(*console)[Slot::matrix_fhss_dwell];
            const auto side=(*console)[console==&layout?Slot::matrix_qr:Slot::matrix_link_command];
            check(status.w>=17*8&&status.h>=2*18&&status.y>=last.y-label_height&&
                  status.y+status.h==last.y+last.h&&last.x+last.w<status.x&&status.x+status.w<side.x,
                  "Matrix FEC channel warning must fit two lines between FHSS dwell and the side panel");
        }
        const auto baseband_env=developer[Slot::matrix_link_environment],rf_env=developer[Slot::matrix_link_rf_environment];
        const auto dev_spread=developer[Slot::matrix_link_spread],dev_doppler=developer[Slot::matrix_link_doppler];
        check(baseband_env.y==spread.y&&rf_env.y==spread.y&&dev_spread.y==spread.y&&dev_doppler.y==spread.y&&
              baseband_env.x+baseband_env.w<rf_env.x&&rf_env.x+rf_env.w<dev_spread.x&&
              dev_spread.x+dev_spread.w<dev_doppler.x&&dev_doppler.x+dev_doppler.w<command.x&&
              baseband_env.w>=100&&rf_env.w>=100&&dev_spread.w>=160&&dev_doppler.w>=100,
              "Matrix Developer environments, spread and Doppler must fit clear of the command panel");
        check(developer[Slot::matrix_security]==security&&developer[Slot::matrix_waterfall]==waterfall,
              "Matrix Developer oscillator environments must fit without moving the key controls or plots");
        check(command.y==power.y&&command.y+command.h==audio.y+audio.h&&command.w>=150&&
              load.x>=command.x&&load.x+load.w==command.x+command.w&&load.y+load.h==command.y,
              "Matrix Developer mode must fit the command editor beside all three link rows");
        check(qr.w==qr.h&&qr.w>=110&&qr.y>=fast_page_top&&qr.x+qr.w==size.w-24&&
              qr.y+qr.h<=operation.y-label_height&&preset.y==brightness.y&&preset.h==brightness.h&&
              brightness.x+brightness.w<preset.x&&preset.x+preset.w==size.w-24&&
              preset.y+preset.h<=qr.y&&developer[Slot::matrix_link_preset]==preset&&
              layout[Slot::matrix_link_command]==Rect{}&&developer[Slot::matrix_qr]==Rect{}&&
              developer[Slot::matrix_qr_brightness]==Rect{},
              "Matrix QR brightness and preset must share the tab row above the larger square QR");
        check(security.y==key.y&&key.y==open.y&&open.y==generate.y&&generate.y==fec_channel.y&&fec_channel.y==resume.y&&
              observer.x==key_status.x&&observer.y+observer.h==key_status.y&&
              observer.y>=fec_channel.y-8&&key_status.y+key_status.h==fec_channel.y+fec_channel.h&&
              (size.w<min_width||observer.w>=176)&&
              security.x+security.w<key.x&&key.x+key.w<open.x&&open.x+open.w<generate.x&&
              generate.x+generate.w<fec_channel.x&&fec_channel.w>=96&&fec_channel.x+fec_channel.w<key_status.x&&
              key_status.x+key_status.w<resume.x&&observer.w<=key_status.w&&
              (size.w<min_width||key_status.w>=190)&&resume.x+resume.w<qr.x&&
              resume.y+resume.h<=operation.y-label_height,
              "Matrix Security and keyfile controls must share a Console row beside the QR");
        const auto lead_in=developer[Slot::matrix_preamble_repeats],workspace=developer[Slot::matrix_workspace];
        const auto dev_status=developer[Slot::matrix_operation_status];
        check(cancel.w>=160&&developer[Slot::matrix_cancel]==cancel&&
              transmit_noise.w>=112&&developer[Slot::matrix_transmit_noise]==transmit_noise,
              "Matrix Cancel and noise actions must fit in both Console layouts");
        check(operation.y==action.y&&action.y==cancel.y&&cancel.y==operation_status.y&&
              operation.x+operation.w<action.x&&action.x+action.w<cancel.x&&
              cancel.x+cancel.w<transmit_noise.x&&transmit_noise.x+transmit_noise.w<operation_status.x&&
              transmit_noise.y==cancel.y&&dev_status.x==operation_status.x&&
              layout[Slot::matrix_preamble_repeats]==Rect{}&&layout[Slot::matrix_workspace]==Rect{}&&
              lead_in.y==operation.y&&workspace.y==operation.y&&dev_status.x+dev_status.w<lead_in.x&&
              lead_in.x+lead_in.w<workspace.x&&workspace.x+workspace.w==size.w-24&&
              operation_status.w>=(size.w>=min_width?400:300)&&
              operation_status.x+operation_status.w==size.w-24&&
              operation.y<message.y&&message.y<signal_list.y&&signal_list.y<scope.y&&scope.y<waterfall.y,
              "Matrix operations, editor, received history and plots must remain in order");
        check(waterfall.h>=(size.h>=min_height?200:150)&&status.w>=300&&status.y==cpu.y&&cpu.y==gpu.y&&gpu.y==volume.y&&
              status.x+status.w<cpu.x&&cpu.x+cpu.w<gpu.x&&gpu.x+gpu.w<volume.x&&
              volume.w==96&&volume.x+volume.w==size.w-24&&volume.y+volume.h==size.h-16,
              "Matrix waterfall and bottom diagnostics must remain visible at supported sizes");
        const auto sub9=layout[Slot::matrix_sub9_suite_frame],stress=layout[Slot::matrix_clock_suite_frame];
        const auto hf=layout[Slot::matrix_hf_suite_frame];
        const auto stress_title=layout[Slot::matrix_clock_suite_title],settings=layout[Slot::matrix_clock_suite_settings];
        const auto run=layout[Slot::matrix_clock_suite_run];
        check(stress.x==margin&&stress.y==fast_page_top+6&&stress.y==sub9.y&&stress.x+stress.w<sub9.x&&
              contains(stress,stress_title)&&contains(stress,settings)&&contains(stress,run)&&
              contains(sub9,layout[Slot::matrix_sub9_suite_title])&&
              contains(sub9,layout[Slot::matrix_sub9_suite_settings])&&
              contains(sub9,layout[Slot::matrix_sub9_suite_all])&&
              contains(sub9,layout[Slot::matrix_sub9_suite_tcxo])&&
              contains(sub9,layout[Slot::matrix_sub9_suite_ocxo])&&
              stress_title.y+stress_title.h<=settings.y+2&&settings.y+settings.h<=run.y&&
              run.w>=250,"Clock sync stress must occupy the top left with Sub9 on its right");
        check(hf.x==stress.x&&hf.x+hf.w==sub9.x+sub9.w&&
              hf.y>std::max(stress.y+stress.h,sub9.y+sub9.h)&&hf.y+hf.h<layout[Slot::matrix_eme_suite_frame].y&&
              contains(hf,layout[Slot::matrix_hf_suite_ic7100])&&contains(hf,layout[Slot::matrix_hf_suite_crystal]),
              "The full-width HF group must fit between the top row and EME");
    }
}
}
int main() {
    try {
        established_default();transceiver_geometry();maximized_geometry();legacy_compact_geometry();fast_responsive_geometry();
        document_widths();
        supported_sizes();
        compact_link_header();
        adapter_helpers();
        relative_controls();
        declaration_identity();
        expanded_bitmaps();
        matrix_console_geometry();
        std::cout << "shared desktop layout passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
