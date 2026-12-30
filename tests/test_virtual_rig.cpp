#include "datapump/virtual_radio/device.hpp"
#include "datapump/satellite/rig.hpp"
#include "../src/gui/matrix/ic7100_hardware.hpp"

#include <iostream>
#include <stdexcept>

namespace {
using namespace datapump;
class FakeStation final : public virtual_radio::Endpoint {
public:
    bool keyed_state=false;
    satellite::RigPlan last{};
    unsigned tunes=0;
    bool guest() const noexcept override {return false;}
    double utc() const noexcept override {return 0;}
    unsigned speed() const noexcept override {return 1;}
    std::uint64_t epoch() const noexcept override {return 0;}
    void tune(const satellite::RigPlan& p) override {last=p;++tunes;}
    void key(bool value) override {keyed_state=value;}
    bool keyed() const override {return keyed_state;}
    bool begin_capture() override {return false;}
    void end_capture() override {}
    bool read(virtual_radio::Samples&,double&,std::uint64_t&,std::stop_token) override {return false;}
    bool write(const virtual_radio::Samples&,std::stop_token) override {return false;}
};
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
}

int main() try {
    using namespace datapump;
    satellite::Rig physical("/dev/ttyUSB0");
    auto endpoint=std::make_shared<FakeStation>();
    virtual_radio::station.store(endpoint);
    satellite::RigPlan plan;
    plan.rx_dial_hz=14074000;
    plan.tx_dial_hz=14074000;
    check(!physical.tune(plan).empty(),"physical radio remained available during virtual operation");
    {
        satellite::Rig rig(std::string(virtual_radio::device_id));
        check(rig.tune(plan).empty(),"virtual tune failed");
        check(endpoint->tunes==1&&endpoint->last.rx_dial_hz==14074000,"tuning plan was not routed");
        check(!rig.key_transmit([]{return false;}).empty()&&!endpoint->keyed(),
              "cancelled virtual transmission was keyed");
        check(rig.key_transmit().empty()&&endpoint->keyed(),"virtual PTT did not key");
        bool tx=false;
        check(rig.transmit_state(tx).empty()&&tx,"virtual TX state was not reported");
        check(rig.finish_transmit().empty()&&!endpoint->keyed(),"virtual PTT did not release");
        {
            virtual_radio::ScopedOperatorPtt ptt(true);
            check(bool(ptt)&&endpoint->keyed(),"scoped virtual PTT did not key");
        }
        check(!endpoint->keyed(),"scoped virtual PTT was not released");
        check(rig.tune(plan).empty()&&rig.key_virtual_operator().empty()&&endpoint->keyed(),
              "manual virtual PTT did not key a user-started data plan");
        check(rig.finish_transmit().empty()&&!endpoint->keyed(),
              "manual virtual PTT did not release");
        auto operator_plan=plan;
        operator_plan.operator_ptt=true;
        check(rig.tune(operator_plan).empty(),"virtual operator-PTT tune failed");
        check(rig.key_virtual_operator().empty()&&endpoint->keyed(),
              "virtual operator-PTT did not key");
        check(rig.finish_transmit().empty()&&!endpoint->keyed(),
              "virtual operator-PTT did not release");
        auto receive_only=plan;
        receive_only.receive_only=true;
        check(rig.tune(receive_only).empty(),"receive-only virtual tune failed");
        check(!rig.key_transmit().empty()&&!endpoint->keyed(),
              "receive-only virtual radio was keyed");
        check(rig.release().empty(),"virtual release failed");
    }
    auto usb=gui::matrix_ui::virtual_ic7100_usb();
    check(bool(usb)&&usb.port==virtual_radio::device_id,"virtual paired audio was not discovered");
    auto playback=gui::matrix_ui::ic7100_playback(usb);
    check(!playback.description.empty()&&!playback.muted,"virtual playback was not reported");
    virtual_radio::station.store({});
    satellite::Rig stale(std::string(virtual_radio::device_id));
    satellite::RigPlan stale_plan;
    stale_plan.rx_dial_hz=14074000;stale_plan.tx_dial_hz=14074000;
    check(!stale.tune(stale_plan).empty(),"stale virtual radio was allowed");
    std::cout<<"virtual rig tests passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
