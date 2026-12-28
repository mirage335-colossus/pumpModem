#pragma once

#include "datapump/tunnel/receiver.hpp"
#include "datapump/tunnel/security.hpp"
#include <memory>
#include <optional>

namespace datapump::tunnel {

// Each sweep has fixed geometry selected locally by the rate divider. Whole
// missing stripes remain erasures; no received length selects an allocation.
std::size_t stripes_per_record(unsigned divider,bool page=false);
struct TransmissionStripe {
    unsigned ordinal=0;
    bool half_shift=false;
};
// Pure public geometry shared by Sender and bounded planning projections.
TransmissionStripe transmission_stripe(unsigned divider,std::size_t emission_index,bool page=false);
std::size_t record_byte_offset(unsigned divider,unsigned canonical_ordinal,std::size_t stripe_byte,bool page=false);

class Sender final {
public:
    Sender(Record,unsigned divider,std::size_t repeats=2,unsigned record_slot=0,bool page=false);
    Bytes payload_at(std::size_t index) const;
    std::optional<Bytes> next_payload();
    std::size_t payloads_emitted() const noexcept {return emitted_;}
    std::size_t payloads_total() const noexcept {return total_;}
    std::size_t stripes_per_pass() const noexcept {return stripes_;}
private:
    Record record_{};
    unsigned divider_=5,record_slot_=0;
    bool page_=false;
    std::size_t stripes_=0,total_=0,emitted_=0;
};

// Exactly one explicit noise stripe, suitable for the same TX-only outer
// packet writer. This function never appends noise to an ordinary Sender.
Bytes noise_payload(unsigned divider,unsigned record_slot=0,bool page=false);

class Receiver final {
public:
    Receiver(Keys,std::string channel,unsigned divider,const Search& search={});
    ~Receiver();
    Receiver(Receiver&&) noexcept;
    Receiver& operator=(Receiver&&) noexcept;
    Receiver(const Receiver&)=delete;
    Receiver& operator=(const Receiver&)=delete;

    // Run on the caller's DSP owner, outside the capture callback. Arbitrary
    // block sizes are accepted; continuous history is capped at four seconds.
    void consume(std::span<const float> pcm48k);
    // Feed simultaneous hypotheses from one capture. Spectra are reused
    // only while the complete PCM histories match, on this DSP owner.
    static void consume_group(std::span<Receiver* const>,std::span<const float> pcm48k);
    // Drain regularly: at most four completed messages are queued. Further
    // completions increment dropped_messages() until the queue is drained.
    std::vector<Message> take_messages();
    // Same bounded joiner for an already detected raw analog payload stripe.
    // It never accepts an outer frame, packet header, or packet length.
    // Up to three fixed projections retain latest bytes, competing weighted
    // votes, and a fresh replacement. Optional byte evidence must be finite
    // [0,1], exactly stripe-sized; zero support never replaces a known byte.
    // Pages can retry two initialization subsets and rank up to five encrypted
    // erasure sets. The total stays bounded at six attempts per stripe.
    std::optional<Message> push_stripe(const Stripe&);

    // A PTT/audio discontinuity discards only unprocessed PCM. Accepted stripe
    // observations and the message assembler survive a simplex receive gap.
    void discontinuity() noexcept;
    // At a physical end of capture, score a final partial scan hop without
    // inventing tail samples. Never join evidence across a dial change.
    void finish_capture();
    void reset();
    std::size_t buffered_samples() const noexcept;
    // Observed fixed-size stripes, including received repeats.
    std::size_t stripes_received() const noexcept;
    // Pending assembler cells; completed message delivery releases them.
    std::size_t blocks_received() const noexcept;
    std::size_t dropped_messages() const noexcept;
    std::size_t assembly_attempts() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::tunnel
