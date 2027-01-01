#include "datapump/tunnel/sonate_page.hpp"

#include "page_code.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace datapump::tunnel::sonate {
namespace {
constexpr std::int64_t minimum_time = 0;
constexpr double maximum_time = 253402300799.0; // 9999-12-31T23:59:59Z

void valid_utc(double utc) {
    if (!std::isfinite(utc) || utc < minimum_time || utc > maximum_time)
        throw std::invalid_argument("SONATE-2 calendar time is outside the supported UTC range");
}

std::size_t historical_offset(unsigned byte) {
    unsigned pair = byte / 2;
    if (pair == 26 || pair == 28) pair = 54 - pair;
    const unsigned row = pair / 4;
    return 2 * (pair % 4 ? 20 + pair - row - 1 : row) + byte % 2;
}

std::size_t page_offset(unsigned position) {
    if (position < source_count)
        return historical_offset(position);
    // The first 54 coordinates are the established 16 initialization bytes
    // plus 38 body bytes. Later page classes append only body bytes and do
    // not insert a second copy of the initialization.
    return page_code::body_offset(38 + position - source_count);
}

bool supported(unsigned count) {
    return std::ranges::find(dimensions, count) != dimensions.end();
}

std::optional<Recovery> recover_one(const Observations& observations, const Keys& keys,
                                    std::string_view channel, unsigned required) {
    if (!supported(required) || observations.count() < required) return {};

    Bytes word(coordinates);
    std::vector<std::size_t> missing;
    missing.reserve(coordinates - required);
    for (unsigned i = 0; i < coordinates; ++i) {
        if (observations.at[i]) word[i] = *observations.at[i];
        else missing.push_back(i);
    }
    if (missing.size() > coordinates - required) return {};
    try {
        datapump::fec::rs_correct(word, coordinates - required, missing);
    } catch (const Error&) {
        return {};
    }

    Record record{};
    std::bitset<page_coded_bytes> present;
    for (unsigned i = 0; i < required; ++i) {
        const auto offset = page_offset(i);
        if (offset >= page_coded_bytes || present[offset]) return {};
        record[offset] = word[i];
        present.set(offset);
    }

    std::vector<std::size_t> erased;
    erased.reserve(page_coded_bytes - required);
    for (std::size_t i = 0; i < page_coded_bytes; ++i)
        if (!present[i]) erased.push_back(i);
    auto message = open_page(keys, channel, record, erased);
    if (!message) return {};
    return Recovery{std::move(record), std::move(erased), std::move(*message)};
}

// valid_utc limits the index to less than 64 billion. Keep the same
// reference phase on both sides of a field boundary, including UTC zero.
Slot calendar(double utc,bool next) {
    valid_utc(utc);
    const auto q=(utc-phase)/spacing;
    const auto index=static_cast<std::int64_t>(next?std::ceil(q):std::floor(q));
    const auto positive_mod=[](std::int64_t v,std::int64_t m) {
        const auto r=v%m;
        return static_cast<unsigned>(r<0?r+m:r);
    };
    return {index,phase+spacing*index,
            positive_mod(index+56,slots),positive_mod(index+20,coordinates)};
}
} // namespace

Slot slot_at(double utc) {return calendar(utc,false);}
Slot slot_after(double utc) {return calendar(utc,true);}

FieldPlan field_plan(Slot slot, Profile profile) {
    if(profile==Profile::sensitive)return {true,1,{slot.position,0}};
    // Advance on active keys only. Re-entering a pass, skipping a key
    // or starting late cannot change any coordinate.
    std::int64_t cycle=0, active=0;
    switch(profile) {
    case Profile::rapid:
    case Profile::balanced: cycle=3;active=2;break;
    case Profile::extended: cycle=6;active=4;break;
    case Profile::alternating: cycle=2;active=1;break;
    default: throw std::invalid_argument("Unknown SONATE-2 field profile");
    }
    // Reduce first. There are 75 pairs, so 75 whole cycles reproduce
    // the phase and coordinates, including at the pre-epoch boundary.
    constexpr auto pairs=std::int64_t(coordinates/2);
    static_assert(coordinates%2==0);
    const auto period=cycle*pairs;
    const auto n=(slot.index%period+period)%period;
    if(n%cycle>=active)return {};
    FieldPlan plan{true,bytes_per_field(profile)};
    const auto pos=unsigned(plan.count*(n/cycle*active+n%cycle)%coordinates);
    for(unsigned lane=0;lane<plan.count;++lane)
        plan.positions[lane]=(pos+lane)%coordinates;
    return plan;
}

unsigned required_positions(std::size_t planned_bytes) {
    if (planned_bytes > page_source_bytes)
        throw std::invalid_argument("SONATE-2 scheduled pages support at most 16 source bytes");
    // planning_bytes() has already rounded each message to the public native
    // protection class. Keep these boundaries aligned with that contract.
    if (planned_bytes <= 2) return dimensions[0];
    if (planned_bytes <= 4) return dimensions[1];
    if (planned_bytes <= 5) return dimensions[2];
    if (planned_bytes <= 7) return dimensions[3];
    return dimensions[4];
}

Bytes encode(const Record& record, unsigned required) {
    if (!supported(required))
        throw std::invalid_argument("Unsupported SONATE-2 protected page size");
    Bytes data(required);
    for (unsigned i = 0; i < required; ++i) data[i] = record[page_offset(i)];
    return datapump::fec::rs_encode(data, coordinates - required);
}

unsigned Observations::count() const {
    return static_cast<unsigned>(std::count_if(at.begin(), at.end(),
                                               [](const auto& x) { return x.has_value(); }));
}

std::optional<Message> Observations::verify(std::string_view channel, const Keys& keys) const {
    for (const auto required : dimensions)
        if (auto result = recover_one(*this, keys, channel, required))
            return std::move(result->message);
    return {};
}

std::optional<Recovery> recover(const Observations& observations, const Keys& keys,
                                std::string_view channel, unsigned required) {
    return recover_one(observations, keys, channel, required);
}
} // namespace datapump::tunnel::sonate
