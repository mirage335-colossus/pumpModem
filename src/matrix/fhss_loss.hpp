#pragma once

#include "datapump/matrix/session.hpp"
#include "datapump/crypto.hpp"
#include "datapump/execution.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
#include <stop_token>

namespace datapump::matrix::detail {

enum class FhssLoss { none, attenuated, noisy };

// A separate key gives each simulation an independent environment. Addressing
// draws by physical word/dwell makes the result independent of render order,
// clock stretch, interpolation and the number of worker lanes.
class FhssLossPlan {
public:
    FhssLossPlan(const Profile& profile, std::span<const std::uint16_t> payloads, unsigned percent,
                 std::optional<std::uint64_t> fixture)
        : key_(fixture ? fixture_key(*fixture) : Crypto::temporary()), payloads_(payloads),
          block_(profile.block_samples()), dwell_(profile.dwell_samples()),
          per_word_(1 + (block_ - 1) / dwell_), percent_(percent) {
        if (payloads.size() > std::numeric_limits<std::uint64_t>::max() / per_word_ / 4)
            throw std::length_error("Matrix FHSS loss address exceeds the stream range");
    }

    class Reader {
    public:
        static constexpr std::uint64_t cache_bytes = 4096;
        explicit Reader(const FhssLossPlan& plan) : plan_(plan) {}
        FhssLoss at(double sample) {
            if (!(sample >= 0.) || sample >= double(plan_.payloads_.size()) * double(plan_.block_))
                return FhssLoss::none;
            const auto pos = static_cast<std::uint64_t>(sample);
            const auto word = pos / plan_.block_;
            if (plan_.payloads_[word] == quiet_transmit_slot) return FhssLoss::none;
            const auto hop = (pos % plan_.block_) / plan_.dwell_;
            return at_address(word * plan_.per_word_ + hop);
        }
        FhssLoss at_address(std::uint64_t address) {
            if (address == last_address_) return last_loss_;
            // 32-bit rejection sampling gives exactly 200 equiprobable
            // outcomes. Each address owns one four-byte draw; rare rejected
            // draws use a separate epoch, preserving random access.
            const auto byte = address * 4;
            std::uint32_t draw = read(byte);
            for (std::uint64_t retry = 1; draw >= 4294967200u; ++retry) {
                const auto bytes = plan_.key_.stream(StreamPurpose::Fhss, retry, byte, 4);
                draw = decode(bytes.data());
            }
            const auto value = draw % 200;
            last_address_ = address;
            last_loss_ = value >= 2 * plan_.percent_ ? FhssLoss::none :
                (value & 1 ? FhssLoss::noisy : FhssLoss::attenuated);
            return last_loss_;
        }
    private:
        static std::uint32_t decode(const std::uint8_t* p) {
            return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) |
                (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
        }
        std::uint32_t read(std::uint64_t byte) {
            constexpr std::uint64_t page_bytes = cache_bytes;
            const auto page = byte / page_bytes;
            if (page != page_) {
                bytes_ = plan_.key_.stream(StreamPurpose::Fhss, 0, page * page_bytes, page_bytes);
                page_ = page;
            }
            return decode(bytes_.data() + byte % page_bytes);
        }
        const FhssLossPlan& plan_;
        std::uint64_t page_ = std::numeric_limits<std::uint64_t>::max();
        std::uint64_t last_address_ = std::numeric_limits<std::uint64_t>::max();
        FhssLoss last_loss_ = FhssLoss::none;
        Bytes bytes_;
    };

    SimulationFhssLossReport report(std::stop_token stop = {}) const {
        SimulationFhssLossReport result;
        Reader reader(*this);
        for (std::size_t word = 0; word < payloads_.size(); ++word) {
            execution::checkpoint();
            if (payloads_[word] == quiet_transmit_slot) continue;
            for (std::size_t hop = 0; hop < per_word_; ++hop) {
                if ((hop & 4095) == 0 && stop.stop_requested())
                    throw std::runtime_error("Matrix simulation cancelled");
                ++result.transmitted_dwells;
                switch (reader.at_address(word * per_word_ + hop)) {
                case FhssLoss::attenuated: ++result.attenuated_dwells; break;
                case FhssLoss::noisy: ++result.noisy_dwells; break;
                case FhssLoss::none: break;
                }
            }
        }
        return result;
    }
private:
    static Crypto fixture_key(std::uint64_t seed) {
        std::array<std::uint8_t, 32> root{};
        constexpr std::array<std::uint8_t, 8> domain{'f','h','s','s','t','e','s','t'};
        std::copy(domain.begin(), domain.end(), root.begin());
        for (unsigned i = 0; i < 8; ++i) root[8 + i] = std::uint8_t(seed >> (8 * i));
        return Crypto(root);
    }
    Crypto key_;
    std::span<const std::uint16_t> payloads_;
    std::size_t block_, dwell_, per_word_;
    unsigned percent_;
};
} // namespace datapump::matrix::detail
