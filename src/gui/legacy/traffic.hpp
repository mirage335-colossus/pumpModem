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
    void consume(const legacy::MonitorSnapshot&,legacy::Config,bool tuned_active=true,
                 std::optional<std::uint64_t> session_segment={});
    // Clear the RX and TX presentation and partial records without interrupting TX
    // or discarding an admitted key-verification operation.
    void clear_received(ui::FieldState& transcript);
    bool present(ui::FieldState& transcript,ui::FieldState& draft,ui::FieldState& status,bool receive_keys,
                 Waterfall::Clock::time_point now=Waterfall::Clock::now());
    const std::string& verification() const {return verification_;}
    void refresh_trust(ui::FieldState& transcript);
    void set_shellcode(bool enabled,ui::FieldState& transcript);
    void block_unsigned(bool enabled,ui::FieldState& transcript);
    // Transfer fresh display coordinates to the waterfall with each snapshot.
    std::vector<Annotation> annotations(bool hidden);
    void close();
    bool ready_to_close() const;
    TextPresentation presentation;
private:
    struct Line {
        std::string bytes;
        std::string report;
        std::string preview; // Bounded off-channel prefix awaiting its attachment.
        legacy::Config config;
        std::chrono::steady_clock::time_point last_byte{};
        bool plain=false,discard=false;
        std::uint64_t relay=0;
        unsigned breaks=0;
        std::size_t tail=0,plotted_from=0;
        std::size_t probed_bytes=0;
        unsigned idle_probes=0;
        std::uint64_t last=0,annotation=0;
    };
    struct Packet {
        legacy::Config config;
        std::string wire;
        std::shared_ptr<legacy::auth::Keyring> ring;
        Waterfall::Clock::time_point received_at;
        bool unterminated=false;
    };
    struct Result {
        legacy::Config config;
        std::shared_ptr<legacy::auth::Keyring> ring;
        Waterfall::Clock::time_point received_at;
        legacy::auth::ReceiveResult received;
        std::optional<std::vector<legacy::auth::KeyInfo>> inventory;
        bool unterminated=false;
    };
    enum class Source {independent,tuned,browser};
    struct Unpaired {
        std::uint64_t serial;
        Source source;
        Annotation::Arrival first;
        Waterfall::Clock::time_point seen;
    };
    void push(Line&,legacy::Config,std::string_view,bool tuned,bool off_channel=false,Annotation::Arrival arrival={});
    void chat(std::string_view text,bool tx=false,const std::string& key={},std::uint64_t record=0);
    void plot(legacy::Config,std::string_view,const std::string& key={},std::uint64_t* active=nullptr,
              std::optional<Waterfall::Clock::time_point> received_at={},Annotation::Arrival arrival={},
              Source source=Source::independent);
    void trim_annotations();
    void queue(legacy::Config,std::string,std::optional<Waterfall::Clock::time_point> unterminated_at={});
    Keys& keys_;
    Stations& stations_;
    std::uint64_t event_=0,serial_=0,segment_=0,sequence_=0,annotation_serial_=0;
    std::uint64_t record_serial_=0,tuned_record_=0;
    bool label_tuned_=false;
    legacy::Snapshot pending_;
    Line tuned_;
    bool separate_cw_=false;
    std::map<std::pair<legacy::Mode,double>,Line> tracks_;
    std::deque<Annotation> messages_;
    std::deque<Unpaired> unpaired_;
    std::size_t annotation_bytes_=0;
    std::deque<Packet> queue_;
    mutable execution::Mutex mutex_;
    std::optional<Result> result_;
    execution::Task worker_;
    bool busy_=false,closing_=false,blocked_=false,shellcode_=false,hide_completion_=false;
    std::string notice_,verification_,verification_key_;
};
}
