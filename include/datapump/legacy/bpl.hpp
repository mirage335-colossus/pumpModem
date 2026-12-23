#pragma once
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// Observes 100 kHz Loran/Eurofix group timing via a nominal 1 kHz USB beat.
// A matching group is not proof of station identity or UTC.
class BplDecoder {
public:
    explicit BplDecoder(std::function<void(double,std::string_view)> announce);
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
