#pragma once

#include "datapump/tunnel/security.hpp"
#include "datapump/tunnel/sonate_signal.hpp"
#include <bitset>

namespace datapump::tunnel::sonate {

// Fixed public calendar. The phase is shared by every station and preserves
// the 2026-12-29 continuation (22:52:18 UTC = pilot 0, code byte 54).
inline constexpr unsigned source_count=54, coordinates=150;
inline constexpr double spacing=4., phase=2.;
inline constexpr unsigned max_pass_slots=slots;
inline constexpr std::array<unsigned,5> dimensions{54,56,58,60,72};
inline constexpr double planning_cn0=24.; // USB-D engineering reference before operator reserve
// A local, explicit calendar shared by both stations. Never infer it from
// received data. Splitting the energy alone predicts a 3 dB cost, but the
// extra acquisition cost matters. See the noisy USB page in validation.
enum class Profile { sensitive, balanced, extended, alternating, rapid };
constexpr const char* profile_name(Profile p) {
    switch(p) {
    case Profile::sensitive:return "Sensitive";
    case Profile::balanced:return "Balanced";
    case Profile::extended:return "Extended quiet";
    case Profile::alternating:return "Alternating";
    case Profile::rapid:return "Rapid";
    }
    return "Unknown";
}
constexpr unsigned bytes_per_field(Profile p) {
    return p==Profile::sensitive?1u:p==Profile::rapid?4u:2u;
}
constexpr double planning_threshold(Profile p) {
    // Rapid's shorter lanes have less distance as well as less energy.
    // A provisional extra 6 dB over Balanced, subject to the RF screen.
    return p==Profile::sensitive?planning_cn0:p==Profile::rapid?38.:32.;
}
static_assert(source_count==page_minimum_observation_bytes);
struct Slot {
    std::int64_t index;
    double utc;
    unsigned pilot, position;
};
Slot slot_at(double utc);   // slot containing the timestamp
Slot slot_after(double utc); // first scheduled key at or after the timestamp
struct FieldPlan {
    bool active{};
    unsigned count{};
    std::array<unsigned,4> positions{};
};
FieldPlan field_plan(Slot,Profile);

// Input is planning_bytes(), with partially packed bytes rounded up to
// their actual protection class. Receiver hypotheses never use this value.
unsigned required_positions(std::size_t planned_bytes);
Bytes encode(const Record&,unsigned required=source_count);
struct Observations {
    std::array<std::optional<std::uint8_t>,coordinates> at{};
    unsigned count() const;
    std::optional<Message> verify(std::string_view channel="0",const Keys& keys={}) const;
};
// One fixed set of page hypotheses, independent of packet contents.
struct Recovery {
    Record record;
    std::vector<std::size_t> erased;
    Message message;
};
std::optional<Recovery> recover(const Observations&,const Keys&,std::string_view channel,
                                unsigned required);

} // namespace datapump::tunnel::sonate
