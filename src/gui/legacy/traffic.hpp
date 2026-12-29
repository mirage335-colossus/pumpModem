#pragma once
#include "keys.hpp"
#include "plots.hpp"
#include "presentation.hpp"
#include "stations.hpp"
#include "datapump/legacy/monitor.hpp"
#include "datapump/execution.hpp"
#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <tuple>

namespace datapump::gui::legacy_ui {
// One assembly per physical carrier. Only the tuned decoder feeds incremental
// plain chat. A verified packet is published once, whichever decoder got it.
class Traffic {
public:
    Traffic(Keys& keys,Stations& stations):keys_(keys),stations_(stations) {}
    ~Traffic();
    void reset_tuned();
    void reset_reports(std::optional<ui::Field> source={});
    // Clear map observations while allowing pending verification to finish.
    void clear_map_spots(legacy::Monitor::Position through={});
    void consume(const legacy::Snapshot&,legacy::Config);
    void ft_played(legacy::Mode,const legacy::FtSlot&);
    void consume(const legacy::MonitorSnapshot&,legacy::Config,bool tuned_active=true,
                 std::optional<std::uint64_t> session_segment={},bool notify_off_frequency=true,
                 bool show_all_ft=false,std::string_view scan_preset={});
    std::uint64_t take_sos_replay();
    // Clear the RX and TX presentation and partial records without interrupting TX
    // or discarding an admitted key-verification operation.
    void clear_received(ui::FieldState& transcript);
    bool present(ui::FieldState& transcript,ui::FieldState& draft,ui::FieldState& status,bool receive_keys,
                 Waterfall::Clock::time_point now=Waterfall::Clock::now());
    const std::string& verification() const {return verification_;}
    std::string receiving_status() const;
    void refresh_trust(ui::FieldState& transcript);
    void set_shellcode(bool enabled,ui::FieldState& transcript);
    void block_unsigned(bool enabled,ui::FieldState& transcript);
    // Transfer fresh display coordinates to the waterfall with each snapshot.
    std::vector<Annotation> annotations(bool hidden,const Waterfall* plot=nullptr);
    void close();
    bool ready_to_close() const;
    TextPresentation presentation;
private:
    struct Preview {
        struct Part {std::uint64_t serial;std::size_t first,end;};
        std::string wire;
        std::vector<Part> parts;
    };
    enum class Source {independent,tuned,browser};
    struct Receipt {
        std::chrono::sys_seconds utc{};
        Annotation::Arrival arrival{};
        Source source=Source::independent;
    };
    struct Line {
        std::string bytes;
        std::string report;
        std::string preview; // Bounded off-channel prefix awaiting its attachment.
        Preview readable; // Exact prefix and labels from this decoder assembly.
        legacy::Config config;
        std::chrono::steady_clock::time_point last_byte{};
        Annotation::Arrival arrival{};
        bool plain=false,discard=false,copy_pending=false;
        std::uint64_t relay=0;
        unsigned breaks=0;
        std::size_t tail=0,plotted_from=0;
        std::size_t probed_bytes=0;
        unsigned idle_probes=0;
        Receipt receipt;
        std::uint64_t last=0,annotation=0;
        std::uint64_t map_generation=0;
    };
    struct Packet {
        legacy::Config config;
        std::string wire;
        std::shared_ptr<legacy::auth::Keyring> ring;
        Waterfall::Clock::time_point received_at;
        Receipt receipt;
        bool unterminated=false;
        Preview readable;
        std::uint64_t map_generation=0;
    };
    struct Result {
        legacy::Config config;
        std::shared_ptr<legacy::auth::Keyring> ring;
        Waterfall::Clock::time_point received_at;
        legacy::auth::ReceiveResult received;
        std::optional<std::vector<legacy::auth::KeyInfo>> inventory;
        bool unterminated=false;
        Preview readable;
        std::uint64_t map_generation=0;
        Receipt receipt;
    };
    struct Unpaired {
        std::uint64_t serial;
        Source source;
        Annotation::Arrival first;
        Waterfall::Clock::time_point seen;
    };
    struct TunedBatch {
        std::uint64_t end;
        Annotation::Arrival arrival;
    };
    enum class Copy {different,matching,pending};
    struct PendingCopy {
        legacy::Config config;
        std::string wire;
        Annotation::Arrival arrival;
        Waterfall::Clock::time_point seen;
    };
    // The plot consumes the arrival list once. Keep the last sample date
    // to align an SOS or two decoders of the same physical signal.
    struct Message : Annotation {Arrival last{};Source decoder=Source::independent;};
    bool paired_verification(const Result& result);
    Copy duplicate_tuned(legacy::Config,std::string_view bytes,Annotation::Arrival,std::string_view preview={}) const;
    void remember_tuned(legacy::Config,std::string_view,Annotation::Arrival);
    void finish_copy(Line&,legacy::Config,Annotation::Arrival,bool force=false);
    void push(Line&,legacy::Config,std::string_view,bool tuned,bool off_channel=false,Annotation::Arrival arrival={},
              bool compare_tuned=false,bool map_allowed=true,
              std::chrono::sys_seconds auth_received_utc={});
    void chat(std::string_view text,bool tx=false,const std::string& key={},std::uint64_t record=0);
    void sos(legacy::Config,const legacy::SosMatch&,bool notify);
    std::uint64_t pending_sos_=0;
    void plot(legacy::Config,std::string_view,const std::string& key={},std::uint64_t* active=nullptr,
              std::optional<Waterfall::Clock::time_point> received_at={},Annotation::Arrival arrival={},
              Source source=Source::independent);
    void trim_annotations();
    void queue(legacy::Config,std::string,std::optional<Waterfall::Clock::time_point> unterminated_at,
               const Preview* readable,std::uint64_t map_generation,Receipt receipt);
    std::vector<Annotation::TimingSource> timing_sources(const Preview&,std::string_view) const;
    Keys& keys_;
    Stations& stations_;
    std::uint64_t event_=0,serial_=0,segment_=0,sequence_=0,annotation_serial_=0;
    std::uint64_t map_generation_=0;
    legacy::Monitor::Position map_cleared_through_;
    std::uint64_t record_serial_=0,tuned_record_=0,loopback_record_=0;
    bool label_tuned_=false;
    legacy::Snapshot pending_;
    Line tuned_;
    bool separate_cw_=false;
    std::optional<AudioSegment> monitor_origin_;
    std::map<std::pair<legacy::Mode,double>,Line> tracks_;
    // Display-only continuations for the adjacent IF channels. They do
    // not enter the primary decoder's text or verification state.
    std::map<std::tuple<legacy::Mode,int,int>,std::uint64_t> if_records_;
    std::deque<Message> messages_;
    std::deque<Unpaired> unpaired_;
    std::string tuned_wire_;
    std::uint64_t tuned_offset_=0,tuned_minimum_=0;
    legacy::Config tuned_config_;
    std::deque<TunedBatch> tuned_batches_;
    std::deque<PendingCopy> pending_copies_;
    Waterfall::Clock::time_point tuned_seen_{};
    std::size_t annotation_bytes_=0;
    std::deque<Packet> queue_;
    mutable execution::Mutex mutex_;
    std::optional<Result> result_;
    execution::Task worker_;
    bool busy_=false,closing_=false,blocked_=false,shellcode_=false,hide_completion_=false;
    std::string notice_,verification_,verification_key_;
};
}
