#pragma once
#include <functional>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace datapump::legacy {
// A group observation has no calendar. The two calendar variants remain
// unverified candidates and cannot authorize a clock adjustment.
struct BplObservation {
    enum class Kind : std::uint8_t { group, type_i, type_ii };
    Kind kind=Kind::group;
    std::uint16_t year=0,millisecond=0,microsecond=0,ten_nanoseconds=0;
    std::int16_t deviation=0;
    std::uint8_t month=0,day=0,hour=0,minute=0,second=0,status=0,tai_utc=0,logo=0;
    bool has_time() const {return kind==Kind::type_i||kind==Kind::type_ii;}
};
// Presentation only. Received observations contain no text.
std::string bpl_description(const BplObservation&,bool compact=false);
// Observes 100 kHz Loran/Eurofix group timing via a nominal 1 kHz USB beat.
// A matching group is not proof of station identity or UTC.
class BplDecoder {
public:
    using Callback=std::function<void(double,BplObservation)>;
    explicit BplDecoder(Callback announce);
    ~BplDecoder();
    BplDecoder(const BplDecoder&)=delete;
    BplDecoder& operator=(const BplDecoder&)=delete;
    // 8000 Hz mono PCM. Recreate after a capture discontinuity.
    void push(std::span<const float> pcm);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
