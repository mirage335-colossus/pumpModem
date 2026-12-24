#pragma once
#include "datapump/legacy/clock.hpp"
#include "datapump/execution.hpp"
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace datapump::gui::legacy_ui {
// The GUI owns review state. The task owns a snapshot while an injected,
// cancellable platform service obtains permission and applies the dated time.
class ClockJob {
public:
    using Setter=legacy::ClockReview::Setter;
    ClockJob()=default;
    explicit ClockJob(Setter setter):review_(std::move(setter)) {}
    explicit ClockJob(legacy::ClockAccess access):review_(std::move(access)) {}
    ClockJob(legacy::ClockAccess access,Setter setter):review_(std::move(access),std::move(setter)) {}
    ~ClockJob() {close();if(worker_.joinable())worker_.join();}
    ClockJob(const ClockJob&)=delete;
    ClockJob& operator=(const ClockJob&)=delete;
    void receive(legacy::TimeFix fix) {if(!closing_)review_.receive(std::move(fix));}
    void invalidate_latest() {review_.invalidate_latest();}
    std::string preview() const {
        return review_.preview(busy_?"Applying held time. Authorization may be required.":"");
    }
    bool can_hold() const {return !closing_&&!busy_&&review_.can_hold();}
    void hold() {editable();review_.hold();}
    void hold_average(std::span<const legacy::TimeCorrection> selected) {
        editable();review_.hold_average(selected);
    }
    bool held() const {return review_.held();}
    bool has_reading() const {return review_.has_reading();}
    void release() {editable();review_.release();}
    bool can_sync() const {return !closing_&&!busy_&&review_.can_sync();}
    bool busy() const {return busy_;}
    void sync() {
        editable();
        if(!review_.can_sync())throw std::runtime_error("Hold a valid time and review its correction before syncing");
        if(worker_.joinable())worker_.join();
        completion_=std::make_shared<Completion>();
        const auto completion=completion_;
        busy_=true;
        try {
            worker_=execution::Task([completion,attempt=review_.copy_for_sync()](std::stop_token stop) mutable {
                // ClockReview retains a standard error for failed attempts.
                try {attempt.sync(stop);}catch(const std::exception&) {}
                {std::lock_guard lock(completion->mutex);completion->result=std::move(attempt);}
                completion->done.store(true,std::memory_order_release);
            });
        }catch(...) {busy_=false;throw;}
    }
    bool poll() {
        bool changed=false;
        if(busy_&&completion_->done.load(std::memory_order_acquire)) {
            worker_.join();
            std::optional<legacy::ClockReview> result;
            {std::lock_guard lock(completion_->mutex);result=std::move(completion_->result);}
            busy_=false;
            if(result&&!closing_)review_.finish_sync(*result);
            changed=true;
        }
        const auto view=preview();
        const unsigned actions=(can_hold()?1u:0u)|(can_sync()?2u:0u)|(held()?4u:0u)|(busy_?8u:0u);
        if(view!=last_view_||actions!=last_actions_) {
            last_view_=view;last_actions_=actions;changed=true;
        }
        return changed;
    }
    void close() {closing_=true;worker_.request_stop();}
    void cancel() {worker_.request_stop();}
    bool ready_to_close() const {
        return closing_&&(!busy_||completion_->done.load(std::memory_order_acquire));
    }
private:
    struct Completion {
        execution::Mutex mutex;
        std::atomic<bool> done=false;
        std::optional<legacy::ClockReview> result;
    };
    void editable() const {
        if(closing_)throw std::runtime_error("Time review is closing");
        if(busy_)throw std::runtime_error("System clock synchronization is underway");
    }
    legacy::ClockReview review_;
    std::shared_ptr<Completion> completion_;
    execution::Task worker_;
    bool busy_=false,closing_=false;
    std::string last_view_;
    unsigned last_actions_=0;
};
}
