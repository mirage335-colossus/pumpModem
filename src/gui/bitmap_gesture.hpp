#pragma once
#include <cstdint>
#include <cstdlib>

namespace datapump::gui {
// A pan press can become either a selection or a rotation. Defer the
// selection until release so a rotation never also selects a satellite.
class BitmapGesture {
public:
    void cancel() { pressed_=dragging_=false; }
    template<class Send>
    void press(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision,Send&& send) {
        pressed_=true;dragging_=false;
        x_=x;y_=y;width_=width;height_=height;
        // Capture what was actually under the pointer. An animated bitmap
        // can advance before release, even during a quick click.
        send(x,y,width,height,false,revision,true,false);
    }
    template<class Send>
    void move(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision,Send&& send) {
        if(!pressed_)return;
        if(width!=width_||height!=height_) {cancel();return;}
        if(!dragging_) {
            const auto dx=std::int64_t(x)-x_,dy=std::int64_t(y)-y_;
            if(std::abs(dx)<4&&std::abs(dy)<4&&dx*dx+dy*dy<16)return;
            dragging_=true;
        }
        send(x,y,width,height,true,revision,true,false);
    }
    template<class Send>
    void release(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision,Send&& send) {
        if(!pressed_)return;
        if(width!=width_||height!=height_) {cancel();return;}
        if(!dragging_) {
            move(x,y,width,height,revision,send);
            if(!dragging_)send(x_,y_,width,height,true,revision,false,false);
        }
        cancel();
    }
private:
    bool pressed_=false,dragging_=false;
    unsigned x_=0,y_=0,width_=0,height_=0;
};
}
