// One bounded cancellation-order discriminator. Reuse the existing audio
// fixture and canonical Cable implementation; no modem algorithm is copied.
#define main existing_fast_session_test_main
#include "../../tests/test_fast_session.cpp"
#undef main

int main() try {
    const auto profile=fast::classic_profile(fast::Channel::wire);
    const auto rate=profile.sample_rate;
    fixture::reset({},false,false,true);
    fast::detail::CableOptions options{profile,"fixture","fixture",audio::ChannelMode::left_mono,
        .1,0,false,5ULL*rate,std::chrono::steady_clock::now()+5s};
    options.completion_grace_samples=2ULL*rate;
    fast::detail::CableCallbacks callbacks;
    std::stop_source stop;
    std::atomic<bool> source_eof=false,progress_stopped=false;
    std::atomic<std::uint64_t> produced=0;
    std::mutex gate_mutex;
    std::condition_variable_any gate;
    std::uint64_t delivered=0,consumed=0;
    std::atomic<bool> forced=false,wait_expired=false;
    // Permit one observed packet at a time, retaining its original samples.
    // This test provider can wait; it is not a hardware-throughput claim.
    callbacks.capture_observer=[&](std::span<const float> pcm) {
        std::unique_lock lock(gate_mutex);
        if(!gate.wait(lock,stop.get_token(),[&]{return delivered==consumed;})||stop.stop_requested())return false;
        delivered+=pcm.size();return true;
    };
    callbacks.produce=[&](std::span<float> pcm) {
        if(produced>=rate/4) {
            std::unique_lock lock(gate_mutex);
            if(!gate.wait_for(lock,2s,[&]{return forced.load();}))wait_expired=true;
            source_eof=true;return fast::detail::CableProduced{0,false};
        }
        const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(),rate/4-produced.load()));
        std::fill_n(pcm.begin(),count,.1f);produced+=count;
        return fast::detail::CableProduced{count,false};
    };
    callbacks.publish_progress=[&](const fast::detail::CableProgress& progress) {
        if(source_eof&&progress.phase==fast::detail::CablePhase::waiting_completion) {
            progress_stopped=true;stop.request_stop();
        }
    };
    callbacks.consume=[&](std::span<const float> pcm,bool) {
        if(produced>=rate/4&&!forced.exchange(true)) {
            gate.notify_all();
            const auto deadline=std::chrono::steady_clock::now()+2s;
            // Finish a pending receiver callback AFTER explicit cancellation
            // and provider teardown, with no queued packet behind this one.
            while((!stop.stop_requested()||fixture::active.load()!=0)&&
                  std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(1ms);
            wait_expired=wait_expired.load()||!stop.stop_requested()||fixture::active.load()!=0;
        } else {
            {std::lock_guard lock(gate_mutex);consumed+=pcm.size();}
            gate.notify_all();
        }
        return fast::detail::CableConsumed{pcm.size(),false};
    };
    const auto result=fast::detail::run_cable_loopback(options,callbacks,stop);
    std::cout<<"cancel_order source_eof="<<source_eof<<" forced_pending_return="<<forced
        <<" progress_requested_stop="<<progress_stopped<<" setup_wait_expired="<<wait_expired
        <<" end="<<fast::detail::cable_end_name(result.end)<<" error="<<result.error
        <<" transmitted="<<result.transmitted_samples<<" consumed="<<result.consumed_samples
        <<" captured="<<result.captured_samples<<" stop="<<stop.stop_requested()
        <<" active="<<fixture::active<<'\n';
    if(!forced||!progress_stopped||wait_expired) {
        std::cerr<<"Cancellation-order discriminator setup failed; zero acceptance assertions\n";return 2;
    }
    check(source_eof&&result.end==fast::detail::CableEnd::cancelled&&result.error.empty()&&
          result.transmitted_samples>rate/4&&fixture::active==0,
          "Cancellation after source EOF was overwritten after pending receiver work returned");
    std::cout<<"Canonical cable cancellation order passed one acceptance assertion\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
