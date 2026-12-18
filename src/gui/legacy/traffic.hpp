#pragma once
#include "keys.hpp"
#include "plots.hpp"
#include "presentation.hpp"
#include "stations.hpp"
#include "datapump/legacy/monitor.hpp"
#include "datapump/execution.hpp"
#include <deque>
#include <map>
#include <mutex>

namespace datapump::gui::legacy_ui {
// One assembly per physical carrier. Only the tuned decoder feeds incremental
// plain chat. A verified packet is published once, whichever decoder got it.
class Traffic {
public:
    Traffic(Keys& keys,Stations& stations):keys_(keys),stations_(stations) {}
    ~Traffic();
    void reset_tuned();
    void reset_reports(std::optional<ui::Field> source={});
    void consume(const legacy::Snapshot&,legacy::Config);
    void consume(const legacy::MonitorSnapshot&,legacy::Config);
    bool present(ui::FieldState& transcript,ui::FieldState& draft,ui::FieldState& status,bool receive_keys);
    void refresh_trust(ui::FieldState& transcript);
    void set_shellcode(bool enabled,ui::FieldState& transcript);
    void block_unsigned(bool enabled,ui::FieldState& transcript);
    std::vector<Annotation> annotations(bool hidden) const;
    void close();
    bool ready_to_close() const;
    TextPresentation presentation;
private:
    struct Line {
        std::string bytes;
        std::string report;
        legacy::Config config;
        std::chrono::steady_clock::time_point last_byte{};
        bool plain=false,discard=false;
        unsigned breaks=0;
        std::size_t tail=0;
        std::uint64_t last=0;
    };
    struct Packet {
        legacy::Config config;
        std::string wire;
        std::shared_ptr<legacy::auth::Keyring> ring;
    };
    struct Result {legacy::Config config;std::shared_ptr<legacy::auth::Keyring> ring;legacy::auth::ReceiveResult received;};
    void push(Line&,legacy::Config,std::string_view,bool tuned);
    void chat(std::string_view text,bool tx=false,const std::string& key={});
    void tuned_chat(legacy::Config,std::string_view);
    bool withdraw_preview(legacy::Config,std::string_view);
    void plot(legacy::Config,std::string_view,const std::string& key={},bool partial=false);
    void queue(legacy::Config,std::string);
    Keys& keys_;
    Stations& stations_;
    std::uint64_t event_=0,serial_=0,segment_=0,sequence_=0,annotation_serial_=0;
    legacy::Snapshot pending_;
    Line tuned_;
    std::string tuned_tail_;
    legacy::Config tail_config_;
    std::map<std::pair<legacy::Mode,double>,Line> tracks_;
    std::deque<Annotation> messages_;
    std::deque<Packet> queue_;
    mutable execution::Mutex mutex_;
    std::optional<Result> result_;
    execution::Task worker_;
    bool busy_=false,closing_=false,blocked_=false,shellcode_=false;
    std::string notice_;
};
}
