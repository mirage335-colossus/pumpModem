#pragma once

#include "datapump/execution.hpp"
#include "parking.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

// Shares one round of ready scoring work among the host lanes and the scoring
// devices. Each job is a queue of units. A device pulls dispatch tiles from the
// front of a queue and host lanes take single units from its back, so the two
// meet wherever their actual speeds put them. No processor holds a share that
// another could have finished sooner, and a device that slows mid-round costs
// at most its current tile.
namespace datapump::matrix::detail::assignment {

inline constexpr unsigned device_limit = 4;
inline constexpr unsigned job_limit = 4;
inline constexpr unsigned kind_count = 2;
enum class Kind : std::uint8_t { energy, coherent };

// Smallest dispatch tile worth a device submission, in units.
inline constexpr std::uint32_t minimum_tile = 4;
// A device that looked unhelpful is measured again after this many rounds.
// The interval doubles while the measurement keeps confirming that, up to a
// limit that keeps every device and job under periodic observation.
inline constexpr std::uint32_t probe_interval_minimum = 4, probe_interval_limit = 64;
// A measuring session times two tiles after its first, the second this many
// units. A session's first tile also carries its uploads, and two later tiles
// of different sizes separate the cost of a dispatch from the cost of a unit.
inline constexpr std::uint32_t measure_tile = 4 * minimum_tile;
// A probe expected to outlast the round is allowed once the rounds since the
// last session have earned it at this fraction of their time.
inline constexpr double probe_allowance = .02;
// A device can take this fraction of its equal-finish share and decide the
// rest afterwards, so a tile that runs late leaves only a short wait. The
// rest then costs another dispatch. The host lanes could have scored their
// share of the units a late tile holds, so the device holds back only when
// that loss, at the lateness its tiles have shown, exceeds one more
// dispatch. A device that carries most of a round, or one whose dispatch is
// costly, takes its whole share in one tile. The second value is the
// lateness assumed before any tile has been compared with its estimate.
inline constexpr double tile_fraction = .8, tile_lateness_prior = .05;
// While devices score less than half of a round, a round without them
// refreshes the host-only baseline at this interval. It doubles while the
// baseline holds steady.
inline constexpr std::uint32_t solo_interval_minimum = 16, solo_interval_limit = 128;
// Shared rounds in a row that go unjudged because a processor quota stopped
// the process during them. The next one is judged whatever happened in it.
inline constexpr std::uint32_t unjudged_round_limit = 3;
// A device's coordinating lane prepares, submits and reads back every tile.
// When more lanes are runnable than the host has processors, that lane is
// delayed and its device waits. Some host lanes can therefore stand aside
// while a device is in session. Their share, in eighths of the host lanes,
// starts where the lanes still running fit the processors that can run at
// the same instant, when that count is known. A processor time quota is
// not counted there. It stops every lane together and delays no lane more
// than another, so its share is left to measurement. A coordinating lane that
// drives a fast device returns far more units per processor second than a
// scoring lane. From there the share is whatever measured the shortest
// rounds. Each comparison runs this many rounds at one other share, and a
// share is adopted when its median round is faster by the margin. A round
// far slower than the held median, by the slack, ends the comparison at
// once, and each comparison that changes nothing doubles the wait for the
// next one. The slack is wide because single rounds differ by a tenth.
// Rounds without a device session, and every other stage, use all lanes.
inline constexpr unsigned yield_levels = 9;
inline constexpr std::uint32_t yield_block = 4;
inline constexpr std::uint32_t yield_interval_minimum = 8, yield_interval_limit = 128;
inline constexpr double yield_margin = 1.05, yield_slack = .8;
// Fewer running lanes spend a processor time quota more slowly, and the
// rounds that a spent quota stops are the ones the comparison above leaves
// out. Where stops have occurred lately, shares are compared by their whole
// rounds, stops included: the other share for yield_stop_block rounds,
// between half as many rounds of the held share before and after. Rounds
// on both sides cancel a steady change in the devices' own part, such as
// their first rounds. The block holds several stops at one in eight rounds.
inline constexpr std::uint32_t yield_stop_block = 32;
// Rounds over which a stop is remembered. One stop keeps the longer
// comparison in use for about two thirds of this.
inline constexpr std::uint32_t yield_stop_memory = 256;
// Units compared with the host reference when a device first scores a shape.
inline constexpr std::uint32_t first_use_audits = 16;
// Rounds a device rests after a failed session before another attempt.
inline constexpr std::uint32_t rest_rounds_minimum = 16, rest_rounds_limit = 1024;

struct Units {
    std::uint32_t first = 0, count = 0;
};

class Queue {
public:
    void reset(std::uint32_t count) noexcept {
        bounds_.store(std::uint64_t(count) << 32, std::memory_order_relaxed);
    }
    Units take_front(std::uint32_t wanted) noexcept {
        auto bounds = bounds_.load(std::memory_order_relaxed);
        for (;;) {
            const auto front = std::uint32_t(bounds), end = std::uint32_t(bounds >> 32);
            const auto count = std::min(wanted, end - front);
            if (!count) return {};
            if (bounds_.compare_exchange_weak(bounds, (std::uint64_t(end) << 32) | (front + count),
                                              std::memory_order_acq_rel, std::memory_order_relaxed))
                return {front, count};
        }
    }
    Units take_back(std::uint32_t wanted) noexcept {
        auto bounds = bounds_.load(std::memory_order_relaxed);
        for (;;) {
            const auto front = std::uint32_t(bounds), end = std::uint32_t(bounds >> 32);
            const auto count = std::min(wanted, end - front);
            if (!count) return {};
            if (bounds_.compare_exchange_weak(bounds, (std::uint64_t(end - count) << 32) | front,
                                              std::memory_order_acq_rel, std::memory_order_relaxed))
                return {end - count, count};
        }
    }
    std::uint32_t remaining() const noexcept {
        const auto bounds = bounds_.load(std::memory_order_relaxed);
        return std::uint32_t(bounds >> 32) - std::uint32_t(bounds);
    }

private:
    std::atomic<std::uint64_t> bounds_{0}; // Front in the low half, end in the high half.
};

// Seconds against units, fitted by least squares over discounted history.
// Tiles of differing size separate the fixed cost of a submission from its
// cost per unit. Equal sizes leave only their ratio, which is right for a
// tile of that size and charges the whole submission to the units of any
// other. Once differing sizes have separated the costs, later tiles of one
// size keep the submission cost found and move the cost of a unit.
class WorkCost {
public:
    void observe(double units, double seconds) noexcept {
        if (!(units > 0.) || !(seconds > 0.) || !std::isfinite(units) || !std::isfinite(seconds)) return;
        if (known()) {
            // Three successive tiles all past twice the expected time, or
            // all under half of it, mark a changed device. Older history
            // would only delay the new fit. Surprises in both directions do
            // not: a stalled tile, one that spanned a pause of the host and
            // then an ordinary tile that looks quick against the estimate
            // those two raised are no change of the device. Until then a
            // fit of at least five tiles counts a tile that ran past twice
            // its estimate as twice. One stalled tile says little about the
            // next, and counted whole it would outweigh every tile on
            // record and leave the device out until it is measured again.
            const double expected = this->seconds(units);
            const int surprise = seconds > 2. * expected ? 1 : seconds < .5 * expected ? -1 : 0;
            surprises_ = !surprise ? 0 : surprise == surprise_ ? surprises_ + 1 : 1;
            surprise_ = surprise;
            if (surprises_ >= 3) *this = {};
            else if (weight_ >= settled_weight) seconds = std::min(seconds, 2. * expected);
        }
        constexpr double keep = .9;
        weight_ = weight_ * keep + 1.;
        units_ = units_ * keep + units;
        seconds_ = seconds_ * keep + seconds;
        squares_ = squares_ * keep + units * units;
        products_ = products_ * keep + units * seconds;
        const double mean_units = units_ / weight_, mean_seconds = seconds_ / weight_;
        const double spread = squares_ / weight_ - mean_units * mean_units;
        const double together = products_ / weight_ - mean_units * mean_seconds;
        unit_ = products_ / squares_;
        fixed_ = 0.;
        if (spread > .01 * mean_units * mean_units) {
            const double unit = together / spread, fixed = mean_seconds - unit * mean_units;
            if (unit > 0. && fixed >= 0.) {
                unit_ = unit;
                fixed_ = fixed;
            } else if (!(unit > 0.)) {
                // Time that does not grow with size is all dispatch: the
                // least-squares fit with both costs non-negative then has
                // no cost per unit. A proportional fit here would charge
                // the dispatch to every unit and keep a good device small.
                // The small floor keeps cost ratios finite.
                unit_ = .01 * mean_seconds / mean_units;
                fixed_ = mean_seconds - unit_ * mean_units;
            }
            separated_ = true;
            dispatch_ = fixed_;
        } else if (separated_) {
            // Tiles of one size again, as when a device takes its share in
            // one large tile and a small remainder. Their ratio alone would
            // forget the submission cost, and the cost of a unit would rise
            // to hold it. That cost stands as far as these tiles leave room
            // for it.
            unit_ = std::max(.01 * mean_seconds / mean_units, (mean_seconds - dispatch_) / mean_units);
            fixed_ = mean_seconds - unit_ * mean_units;
        }
    }
    // Lets the tiles that follow outweigh the history, for a device that is
    // measured again after this estimate left it out.
    void fade(double keep) noexcept {
        weight_ *= keep;
        units_ *= keep;
        seconds_ *= keep;
        squares_ *= keep;
        products_ *= keep;
    }
    bool known() const noexcept { return weight_ > 0.; }
    // Whether tiles of differing size have separated the two costs since
    // the record began.
    bool separated() const noexcept { return separated_; }
    // Mean size of the tiles on record.
    double typical() const noexcept { return weight_ > 0. ? units_ / weight_ : 0.; }
    double weight() const noexcept { return weight_; }
    double fixed() const noexcept { return fixed_; }
    double unit() const noexcept { return unit_; }
    double seconds(double units) const noexcept { return fixed_ + unit_ * units; }

private:
    // The discounted weight of five tiles. A fit measured again after its
    // history was faded is below it and takes every tile whole.
    static constexpr double settled_weight = 4.;
    double weight_ = 0., units_ = 0., seconds_ = 0., squares_ = 0., products_ = 0.;
    double fixed_ = 0., unit_ = 0.;
    unsigned surprises_ = 0;
    int surprise_ = 0; // Direction of the last surprise: slow, quick or none.
    bool separated_ = false;
    double dispatch_ = 0.; // Submission cost of the last fit over differing sizes.
};

// Units a device takes so that its tile ends when the other processors finish
// everything else. They need other_seconds for all unclaimed work and
// other_unit_seconds for one unit of this job. A result below one tile means
// the device cannot finish anything before the others are done.
inline double equal_finish_units(double other_seconds, double other_unit_seconds,
                                 double fixed, double unit) noexcept {
    const double each = unit + other_unit_seconds;
    return each > 0. ? (other_seconds - fixed) / each : 0.;
}

// Units a device finishes in the time one host lane takes for one unit of the
// same job. The rule above treats the host's work as divisible among its
// lanes, so a few last units over many lanes look finished in a fraction of
// a unit's time. A unit is not divisible: one left to the host takes a lane
// at least host_unit_seconds, however many lanes are free. A tile the device
// finishes within that time therefore delays nothing, whatever else remains.
inline double within_one_unit(double host_unit_seconds, double fixed, double unit) noexcept {
    return unit > 0. ? (host_unit_seconds - fixed) / unit : 0.;
}

// Shared rounds on record when one more is averaged in. Their mean time
// decides whether a device keeps sharing, so a device is left out once a
// stall has cost more than the rounds on record saved. One stall in a steady
// run of rounds is then repaid already and changes nothing. Two losing rounds
// in a row are a changed device and count as much as the whole record, as
// does a trial.
inline constexpr std::uint32_t shared_record_limit = 16;

// Whether a device keeps part of its equal-finish share back. late is the
// fraction by which its tiles outlast their estimate, tile_seconds the
// estimate for the whole share, host_rate the host lanes' rate on these units
// as a fraction of the device's, and dispatch the cost of one more tile.
inline bool holds_back(double late, double tile_seconds, double host_rate, double dispatch) noexcept {
    return tile_fraction * late * tile_seconds * host_rate > dispatch;
}

struct DeviceCost {
    WorkCost tile; // Each tile after a session's first.
    // Seconds a session's first tile takes beyond that model of a tile its
    // size: the session's uploads and validation. A session that ended
    // before a second tile was timed counts its whole first tile here. The
    // estimate is the smallest of the last three sessions. A stalled or
    // throttled host lengthens a sample and nothing shortens one, so a real
    // increase is adopted after three sessions and one stall is ignored.
    double overhead = 0.;
    std::array<double, 3> overhead_samples{};
    std::uint8_t overhead_count = 0;
    bool overhead_known = false;
    void session_overhead(double sample) noexcept {
        overhead_samples = {sample, overhead_samples[0], overhead_samples[1]};
        overhead_count = std::uint8_t(std::min<unsigned>(3, overhead_count + 1u));
        overhead = *std::min_element(overhead_samples.begin(), overhead_samples.begin() + overhead_count);
        overhead_known = true;
    }
    // Seconds per unit that a session spends on its last range after its
    // last claim. That is host work on the range which no later range
    // overlaps, so it adds to the cost of a unit in any range that may be
    // the last. The middle of the last three sessions, so that one stalled
    // ending is ignored.
    double finish = 0.;
    std::array<double, 3> finish_samples{};
    std::uint8_t finish_count = 0;
    void session_finish(double seconds, std::uint32_t units) noexcept {
        if (!units) return;
        finish_samples = {seconds / units, finish_samples[0], finish_samples[1]};
        finish_count = std::uint8_t(std::min<unsigned>(3, finish_count + 1u));
        auto sorted = finish_samples;
        std::sort(sorted.begin(), sorted.begin() + finish_count);
        finish = sorted[(finish_count - 1) / 2];
    }
    // The cost of a unit to a session that may end with it.
    double unit() const noexcept { return tile.unit() + finish; }
    // A record that has only ever held small tiles of one size says what
    // such a tile costs and nothing about a larger one. Its ratio charges the
    // submission to every unit, so that a larger tile looks too costly to
    // take, and the small tiles taken instead repeat the same size. Such a
    // record decides nothing. The device is measured again, and the first
    // tile timed then is separating_units() large. If every second of the
    // small tiles did go to their units, that tile takes four times as long
    // as one of them.
    bool unresolved() const noexcept {
        return tile.known() && !tile.separated() && tile.typical() < measure_tile;
    }
    double separating_units() const noexcept { return std::max<double>(measure_tile, std::floor(4. * tile.typical())); }
    bool warmed = false;
    // Recent mean of the fraction by which a tile outlasted its estimate,
    // counting an early tile as zero and one stall as at most the estimate.
    double late = tile_lateness_prior;
    void tile_ran(double estimate, double elapsed) noexcept {
        if (!(estimate > 0.)) return;
        late += .125 * (std::clamp((elapsed - estimate) / estimate, 0., 1.) - late);
    }
    // The host-only round time over the mean time of the rounds on record
    // that this device shared. Below one, its sessions cost the host lanes
    // more than the device returned. Zero means not yet measured. Times are
    // averaged, not their ratios: a mean of ratios would let nine quick
    // rounds hide a tenth that stalled for longer than all of them saved.
    double gain = 0.;
    std::uint32_t record = 0; // Shared rounds behind the gain.
    bool lost = false;        // The last shared round ran slower than the host alone.
    void shared_round(double sample, bool trial) noexcept {
        const bool losing = sample < 1.;
        if (trial || (losing && lost)) record = std::min<std::uint32_t>(record, 1);
        gain = gain > 0. && sample > 0. && record ? (record + 1.) / (record / gain + 1. / sample) : sample;
        record = std::min(shared_record_limit - 1, record + 1);
        lost = losing;
    }
    // Rounds between trials while the gain is below one. A trial that
    // itself loses to the host doubles it. So does a fall below one within twice that
    // many good shared rounds of the last, and as many good rounds in a row
    // halve it. A device that stalls again and again is then tried less and
    // less often, while a stall that outweighs a steady record costs one
    // interval.
    std::uint32_t idle_rounds = 0, probe_interval = probe_interval_minimum, steady_rounds = 0;
    double idle_seconds = 0.;
    std::uint32_t audits_owed = first_use_audits;
};

// Keeps the last three samples and returns the smallest. A paused or
// throttled host lengthens a timing and nothing shortens one, so a lasting
// increase is adopted after three samples and a pause is ignored.
inline double smallest_recent(std::array<double, 3>& recent, double sample) noexcept {
    recent = {sample, recent[0], recent[1]};
    double least = sample;
    for (const double value : recent)
        if (value > 0. && value < least) least = value;
    return least;
}

struct Knowledge {
    std::array<double, kind_count> host_unit_seconds{}; // Lane seconds for one unit.
    // Processor seconds for one unit in rounds no device shared, and the
    // rounds since one. Lanes that outnumber the processors take turns, so
    // a unit's lane time grows with the lane count while its processor time
    // does not. Rounds with different lane counts then share one baseline.
    std::array<double, kind_count> solo_unit_seconds{};
    // The samples behind both estimates, each the smallest of its last three.
    std::array<std::array<double, 3>, kind_count> host_unit_recent{}, solo_unit_recent{};
    std::uint32_t rounds_since_solo = 0, solo_interval = solo_interval_minimum;
    double device_share = 0.; // Recent fraction of a round's work scored by devices.
    std::array<std::array<DeviceCost, kind_count>, device_limit> device{};
    double round_seconds = 0.; // Recent duration of a whole round.
    std::uint64_t rounds = 0;
    // Share of the host lanes standing aside during device sessions, and
    // the comparison in progress with another share.
    struct Yield {
        std::uint8_t level = 0, trial = 0, step = 0, held_count = 0, tried_count = 0;
        std::uint8_t devices = 0; // Devices the share was chosen for. Zero is none yet.
        bool testing = false;
        std::array<double, yield_block> held{}, tried{};
        std::uint32_t since = 0, interval = yield_interval_minimum;
        // The comparison by whole rounds. bracket is 1 in the held share's
        // rounds before the other share, 2 during it and 3 after it.
        std::uint8_t bracket = 0;
        std::uint8_t poor = 0; // Judged rounds of the other share in a row far slower than the held one.
        std::uint32_t bracket_rounds = 0;
        double stops = 0.; // Faded count of stopped rounds that a device shared.
        // Host-only time and whole time of the rounds on each side.
        double around_alone = 0., around_whole = 0., before_alone = 0., before_whole = 0.;
        double tried_alone = 0., tried_whole = 0.;
    } yield;
};

struct Health {
    bool usable = true;      // Cleared when a result disagreed with the host reference.
    std::uint32_t rest = 0;  // Rounds left to skip after a failed session.
    std::uint32_t next_rest = rest_rounds_minimum;
    std::string status;
};

// Receiver-local history for recurring geometry. Costs belong to the shape of
// a unit; device health belongs to the device.
class Ledger {
public:
    struct Shape {
        std::uint32_t tones = 0, cells = 0, tones_per_hop = 0, stride = 0, shifts = 0, bounded = 0;
        bool operator==(const Shape&) const = default;
    };

    Knowledge& find(const Shape& shape) {
        ++clock_;
        for (auto& entry : entries_)
            if (entry.touched && entry.shape == shape) {
                entry.touched = clock_;
                return entry.knowledge;
            }
        auto& oldest = *std::min_element(entries_.begin(), entries_.end(),
            [](const Entry& a, const Entry& b) { return a.touched < b.touched; });
        Entry fresh{shape, {}, clock_};
        fresh.knowledge.device_share = device_share;
        // A shorter row table can occur once at the end of a ready prefix.
        // Seed its host estimate from a wider shape where devices carried
        // most of the work. The scorer arithmetic is the same, and local
        // calibration replaces these estimates where host comparisons matter.
        const Entry* wider = nullptr;
        if (shape.stride) {
            auto compatible = shape;
            for (const auto& entry : entries_) {
                if (!entry.touched || entry.shape.stride <= shape.stride ||
                    entry.knowledge.device_share < .5 || (wider && entry.touched <= wider->touched))
                    continue;
                compatible.stride = entry.shape.stride;
                if (entry.shape == compatible &&
                    std::ranges::any_of(entry.knowledge.solo_unit_recent,
                                        [](const auto& recent) { return recent[0] > 0.; }))
                    wider = &entry;
            }
        }
        if (wider) {
            for (std::size_t kind = 0; kind < kind_count; ++kind) {
                if (!(wider->knowledge.solo_unit_recent[kind][0] > 0.)) continue;
                fresh.knowledge.solo_unit_seconds[kind] = wider->knowledge.solo_unit_seconds[kind];
                fresh.knowledge.host_unit_seconds[kind] = wider->knowledge.host_unit_seconds[kind];
            }
        }
        oldest = std::move(fresh);
        return oldest.knowledge;
    }
    std::array<std::array<Health, kind_count>, device_limit> health{};
    // Latest measured host lanes that each device replaced, from any shape.
    // It tells a new shape whether to try the device at once or as a probe.
    std::array<std::array<double, kind_count>, device_limit> advantage{};
    // Latest device share of any shape, the starting assumption for a new one.
    double device_share = 0.;
    // Latest adopted share of host lanes standing aside, and the number of
    // devices it was measured with. A shape new to that number starts there.
    std::uint8_t yield_level = 0, yield_devices = 0;
    // Hardware threads the lanes can run on at the same instant, within
    // affinity limits. Zero is unknown.
    unsigned processors = 0;
    // Reads how often the kernel has stopped this process for having spent
    // its processor time quota, where the host counts that. A count that
    // moved during a round means the process stood still in it, perhaps
    // where no host lane was scoring to show it. Null reads nothing.
    std::optional<std::uint64_t> (*throttles)() = nullptr;
    std::uint32_t unjudged_rounds = 0; // Shared rounds in a row left unjudged for that.
    // Where the lanes of a round wait. Kept between rounds, and made anew
    // when a round has more lanes than any before it.
    std::unique_ptr<Parking> parking;

private:
    struct Entry {
        Shape shape{};
        Knowledge knowledge;
        std::uint64_t touched = 0;
    };
    std::array<Entry, 16> entries_{};
    std::uint64_t clock_ = 0;
};

using Claim = std::function<Units(std::uint32_t capacity)>;

struct Job {
    Kind kind = Kind::energy;
    std::uint32_t units = 0;
    bool host = true;          // Host lanes may score these units.
    std::uint32_t devices = 0; // Bit mask of devices that may score them.
    // Scores one unit with the host arithmetic into the public results.
    std::function<void(std::uint32_t unit)> score;
    // One device session. It calls claim with its tile capacity until the
    // returned range is empty, and returns true only when every range it
    // claimed was scored. A session may claim its next range while it still
    // finishes the one before: the device result of that range is in, and
    // host work on it overlaps the device's run of the next. A range is
    // therefore taken as scored at the claim after the next, or when the
    // session returns true. A session that fails leaves its last two ranges
    // to other processors. An optional session can return nullopt without
    // claiming any work when another receiver owns that adapter.
    std::function<std::optional<bool>(unsigned device, const Claim& claim, std::string& error)> session;
    // Optional agreement check. reference scores a unit with the host
    // arithmetic into a private slot; agrees compares that slot with the
    // device result once both exist.
    std::uint32_t audit_slots = 0;
    // Require the same audits and honor their device quarantine even when
    // only device lanes may claim the job's primary work.
    bool audit_device_only = false;
    // Optional notification for a device that retains only audited outputs.
    // Runs under the claim mutex before the tile is returned. It must not
    // block or throw.
    std::function<void(unsigned device, std::uint32_t unit, std::uint32_t slot)> retain_audit;
    std::function<void(std::uint32_t unit, std::uint32_t slot)> reference;
    std::function<bool(std::uint32_t unit, std::uint32_t slot)> agrees;
};

struct DeviceWork {
    std::uint32_t units = 0, sessions = 0, tiles = 0;
    double seconds = 0.;
    std::vector<Units> ranges;
};

struct JobReport {
    std::uint32_t host_units = 0;
    double host_lane_seconds = 0.;
    // Host reference work used to audit device results. Kept out of host
    // unit calibration because an audit repeats a device-scored unit.
    double audit_lane_seconds = 0.;
    std::array<DeviceWork, device_limit> device{};
    bool failed = false; // A device-only job could not complete.
    std::string error;
};

struct Report {
    std::array<JobReport, job_limit> jobs{};
    // Device units whose results were withdrawn. Score them on the host.
    std::vector<std::pair<unsigned, std::uint32_t>> repair;
    double seconds = 0.;
    double completion_seconds = 0.; // Wall time through the end of finish().
    std::uint32_t background_units = 0;
    std::uint32_t audited = 0, disagreed = 0; // Units compared with the host reference.
    std::uint32_t gpu_busy_sessions = 0; // Optional sessions that found a busy shared adapter.
    unsigned lanes = 1;
    unsigned yielding = 0; // Host lanes that stood aside during device sessions.
    // Seconds in which no host lane finished anything, as under a processor
    // quota or a suspended process. They are left out of what a device is
    // judged by and of its tile timings.
    double paused_seconds = 0.;
    // The kernel reported a process CPU quota stop during this round.
    // An unjudged round omits the device gain sample from calibration.
    bool quota_observed = false, throttled = false, unjudged = false;
};

class Round {
public:
    using Clock = std::chrono::steady_clock;

    Round(Ledger& ledger, Knowledge& knowledge, std::span<const Job> jobs, unsigned lanes,
          unsigned devices, std::stop_token stop);
    // Optional work for lanes that would otherwise wait for a device tile.
    // Units still unstarted when the required work completes are skipped.
    void background(std::uint32_t units, std::function<void(std::uint32_t)> work);
    // Optional task for the first device when it scores nothing this round.
    void idle_device(std::function<void()> task) { idle_device_ = std::move(task); }
    unsigned lanes() const noexcept { return lanes_; }
    // Body of one of the lanes() pool lanes.
    void lane(std::size_t index);
    // Call once after every lane has returned.
    // Finalize retained results before judging complete service. The callback
    // returns its elapsed time without changing the scoring overlap window.
    Report finish(const std::function<double(const Report&)>& finalize = {});

private:
    struct Session {
        int job = -1;
        Clock::time_point started{}, tile_started{}, claimed{};
        // The range on the device, and the one before it, which the session
        // may still be finishing.
        Units flight{}, landing{};
        bool first = true, exploring = false, faded = false;
        std::uint32_t previous = 0, tiles = 0, first_units = 0;
        double previous_seconds = 0., first_seconds = 0.;
        // The host's pauses so far when the session and its tile began.
        std::uint64_t paused_at_start = 0, paused_at_tile = 0;
    };
    struct Choice {
        int job = -1;
        bool exploring = false, trial = false;
    };
    struct Outlook {
        double seconds = 0., lanes = 1.;
    };
    struct Audit {
        unsigned job = 0;
        std::uint32_t unit = 0, slot = 0;
        unsigned device = 0;
        bool scored = false;
    };

    double host_unit(Kind) const noexcept;
    double running_lanes() const noexcept;
    Outlook outlook(unsigned device) const noexcept;
    Choice choose(unsigned device, const std::array<bool, job_limit>& visited);
    void coordinate(unsigned device);
    void recover_device_only();
    void run_session(unsigned device, Choice);
    Units claim(unsigned device, std::uint32_t capacity);
    void settle(unsigned device, Clock::time_point now);
    void land(unsigned device);
    std::uint32_t tile_units(unsigned device, std::uint32_t capacity) const;
    void plan_audits(unsigned device, Units taken);
    void host(std::size_t index);
    std::chrono::microseconds patience(std::size_t index) const noexcept;
    unsigned yielding(unsigned level) const noexcept {
        return lanes_ > devices_ ? ((lanes_ - devices_) * level + 4) / 8 : 0;
    }
    bool in_session() const noexcept {
        for (unsigned device = 0; device < devices_; ++device)
            if (sessions_running_[device].load(std::memory_order_relaxed)) return true;
        return false;
    }
    std::uint8_t fitted_yield() const noexcept;
    void learn_yield(double gain, double alone, double whole, bool stopped);
    void score_unit(unsigned job, std::uint32_t unit);
    void complete(std::uint32_t units);
    void abandon(unsigned job, std::uint32_t units, const std::string& error);
    void abort() noexcept;
    bool halted() const noexcept {
        return aborted_.load(std::memory_order_relaxed) || stop_.stop_requested();
    }

    Ledger& ledger_;
    Knowledge& knowledge_;
    std::span<const Job> jobs_;
    unsigned lanes_, devices_;
    std::stop_token stop_;
    Clock::time_point started_ = Clock::now();
    std::array<Queue, job_limit> queue_;
    std::array<std::atomic<std::uint32_t>, job_limit> host_units_{};
    std::array<std::atomic<std::uint64_t>, job_limit> host_nanoseconds_{};
    std::array<std::atomic<std::uint64_t>, job_limit> audit_nanoseconds_{};
    // A processor quota or a suspended process stops the lanes that score.
    // A scoring lane finishes a unit or an audit every moment, and lanes
    // that only share processors finish them in turn. A stretch in which
    // lanes were scoring and none finished anything, several times longer
    // than a unit takes, is therefore a pause of the host. A lane that
    // only waits spends no processor time, and a quota does not stop it.
    // Its short waits count only while no lane scores, where they still
    // show a process that was suspended as a whole. These are the
    // nanoseconds since the round began at which a lane last finished
    // something, the stretch that counts, the pauses' sum and the lanes
    // scoring now. A zero stretch judges nothing: the unit costs are not
    // yet known, or no processor is left for a host lane while every
    // coordinating lane is busy, and silence among the host lanes could
    // be a device's work.
    std::atomic<std::uint64_t> progress_{0}, paused_nanoseconds_{0};
    std::atomic<std::uint32_t> scoring_{0};
    std::uint64_t pause_stretch_ = 0;
    std::uint64_t elapsed(Clock::time_point at) const noexcept;
    std::uint64_t advance(std::uint64_t now) noexcept;
    void began() noexcept;
    void finished(Clock::time_point at) noexcept;
    void waited() noexcept;
    std::optional<std::uint64_t> throttles_before_;
    // The kernel's stop count as each device's coordinating lane last read it.
    std::array<std::uint64_t, device_limit> throttles_seen_{};
    std::array<Session, device_limit> sessions_{};
    // One writer per device until the last coordinator takes over recovery.
    std::array<std::uint32_t, device_limit> failed_device_jobs_{};
    std::array<std::uint32_t, device_limit> busy_device_sessions_{};
    std::array<std::array<DeviceWork, device_limit>, job_limit> device_work_{};
    std::array<std::array<bool, kind_count>, device_limit> explored_{}, eligible_{}, ran_{}, tried_{}, shared_{};
    bool solo_ = false;
    // Host lanes from this index stand aside while a device is in session.
    unsigned yield_ = 0, yield_from_ = 0;
    std::uint8_t yield_level_ = 0;
    bool yield_testing_ = false;
    std::atomic<bool> trial_taken_{false};
    // Seconds in which each device scores a unit of each job, as estimated
    // when the round began. Zero where it has no estimate, is resting, or
    // shares the job only on trial.
    std::array<std::array<float, job_limit>, device_limit> device_unit_{}, device_fixed_{};
    // When each device's tile in flight is expected back, in nanoseconds
    // since the round began, and the largest tile its session takes. Zero
    // where no tile of a sized session is in flight.
    std::array<std::atomic<std::uint64_t>, device_limit> expected_back_{};
    std::array<std::atomic<std::uint32_t>, device_limit> tile_capacity_{};
    // Host lanes waiting for a device to take a job's last units.
    std::atomic<std::uint32_t> deferring_{0};
    bool device_finishes_first(unsigned job) const noexcept;
    // The job each device has a session on, counted from one, and the jobs
    // it has opened in this round. Zero is no session.
    std::array<std::atomic<std::uint8_t>, device_limit> sessions_running_{};
    std::array<std::atomic<std::uint32_t>, device_limit> opened_{};
    std::array<unsigned, job_limit> host_order_{};
    unsigned host_jobs_ = 0;
    std::atomic<std::uint64_t> pending_{0};
    std::atomic<std::uint32_t> audits_waiting_{0}, returned_waiting_{0}, coordinators_left_{0};
    std::atomic<bool> aborted_{false};
    std::function<void(std::uint32_t)> background_;
    std::function<void()> idle_device_;
    std::uint32_t background_units_ = 0;
    std::atomic<std::uint32_t> background_next_{0};
    std::atomic<std::uint64_t> background_nanoseconds_{0};
    execution::Mutex mutex_;
    Parking* parking_ = nullptr;
    // The members below are guarded by mutex_.
    std::vector<Audit> audits_;
    std::size_t audits_taken_ = 0;
    std::vector<std::pair<unsigned, Units>> returned_;
    std::array<std::uint32_t, job_limit> audit_used_{};
    std::array<bool, job_limit> failed_{};
    std::array<std::string, job_limit> errors_;
};

} // namespace datapump::matrix::detail::assignment
