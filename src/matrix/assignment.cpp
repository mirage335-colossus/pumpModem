#include "matrix/assignment.hpp"

#include "datapump/types.hpp"

#include <exception>
#include <iterator>
#include <limits>

namespace datapump::matrix::detail::assignment {
namespace {

double seconds(Round::Clock::duration duration) {
    return std::chrono::duration<double>(duration).count();
}

// Before any measurement, take the coherent ladder to gain more from a device
// than the energy gather does. Measured ratios replace this order.
double prior_appeal(Kind kind) { return kind == Kind::coherent ? 2. : 1.; }

// Units of the three tiles a measuring session takes before its estimate decides.
constexpr std::uint32_t probe_units = 2 * minimum_tile + measure_tile;

} // namespace

Round::Round(Ledger& ledger, Knowledge& knowledge, std::span<const Job> jobs, unsigned lanes,
             unsigned devices, std::stop_token stop)
    : ledger_(ledger), knowledge_(knowledge), jobs_(jobs), lanes_(std::max(1u, lanes)),
      devices_(std::min({devices, device_limit, lanes_})), stop_(std::move(stop)) {
    if (jobs_.size() > job_limit) throw Error("Matrix scoring round has too many jobs.");
    std::uint64_t total = 0;
    std::array<double, job_limit> appeal{};
    const auto present = devices_ ? (1u << devices_) - 1u : 0u;
    for (unsigned j = 0; j < jobs_.size(); ++j) {
        const auto& job = jobs_[j];
        const auto kind = std::size_t(job.kind);
        if (job.host && !job.score) throw Error("Matrix scoring job has no host scorer.");
        if (!job.host && (!job.session || !(job.devices & present))) {
            failed_[j] = true;
            errors_[j] = "No scoring device is available for a device-only Matrix job.";
            continue;
        }
        queue_[j].reset(job.units);
        total += job.units;
        for (unsigned device = 0; device < devices_; ++device) {
            if (!job.session || !(job.devices >> device & 1u)) continue;
            eligible_[device][kind] = true;
            const auto& health = ledger_.health[device][kind];
            if (!health.usable || health.rest) continue;
            const auto& worth = knowledge_.device[device][kind];
            const auto& cost = worth.tile;
            const double host = knowledge_.host_unit_seconds[kind];
            const bool resolved = cost.known() && !worth.unresolved();
            appeal[j] = std::max(appeal[j], resolved && host > 0. ? host / worth.unit() : prior_appeal(job.kind));
            if (resolved && cost.unit() > 0. && !(worth.gain > 0. && worth.gain < 1.)) {
                device_unit_[device][j] = float(worth.unit());
                device_fixed_[device][j] = float(cost.fixed());
            }
        }
        if (job.host) host_order_[host_jobs_++] = j;
    }
    // Host lanes begin where a device would gain least, and devices begin
    // where they gain most, so each works towards the other's preference.
    std::stable_sort(host_order_.begin(), host_order_.begin() + host_jobs_,
                     [&](unsigned a, unsigned b) { return appeal[a] < appeal[b]; });
    // While devices score less than half of a round, their worth depends on
    // a current host-only time. Leave them out of this round to measure it.
    bool baseline = true, shared = false;
    for (unsigned j = 0; j < jobs_.size(); ++j) {
        if (!jobs_[j].host || !jobs_[j].units) continue;
        baseline = baseline && knowledge_.solo_unit_seconds[std::size_t(jobs_[j].kind)] > 0.;
        shared = shared || (jobs_[j].session && (jobs_[j].devices & present));
    }
    solo_ = shared && knowledge_.device_share < .5 &&
        (!baseline || knowledge_.rounds_since_solo >= knowledge_.solo_interval);
    if (shared && knowledge_.yield.devices != devices_) {
        // A shape new to this number of devices starts from the share last
        // adopted for it, and otherwise from the one that fits the processors.
        knowledge_.yield = {};
        knowledge_.yield.devices = std::uint8_t(devices_);
        knowledge_.yield.level = ledger_.yield_devices == devices_ ? ledger_.yield_level : fitted_yield();
    }
    yield_testing_ = knowledge_.yield.testing;
    yield_level_ = yield_testing_ ? knowledge_.yield.trial : knowledge_.yield.level;
    yield_ = shared && !solo_ ? yielding(yield_level_) : 0;
    yield_from_ = lanes_ - yield_;
    if (ledger_.processors > devices_ && lanes_ > devices_) {
        double longest = 0.;
        bool known = true;
        for (unsigned j = 0; j < jobs_.size(); ++j) {
            if (!jobs_[j].host || !jobs_[j].units) continue;
            const double each = knowledge_.host_unit_seconds[std::size_t(jobs_[j].kind)];
            known = known && each > 0.;
            longest = std::max(longest, each);
        }
        if (known && longest > 0.) pause_stretch_ = std::uint64_t((4. * longest + 1e-3) * 1e9);
    }
    pending_.store(total, std::memory_order_relaxed);
    coordinators_left_.store(devices_, std::memory_order_relaxed);
    if (!ledger_.parking || ledger_.parking->size() < lanes_) ledger_.parking = std::make_unique<Parking>(lanes_);
    parking_ = ledger_.parking.get();
    if (ledger_.throttles) throttles_before_ = ledger_.throttles();
    throttles_seen_.fill(throttles_before_.value_or(0));
}

void Round::background(std::uint32_t units, std::function<void(std::uint32_t)> work) {
    background_units_ = work ? units : 0;
    background_ = std::move(work);
}

double Round::host_unit(Kind kind) const noexcept {
    std::uint64_t nanoseconds = 0;
    std::uint32_t units = 0;
    for (unsigned j = 0; j < jobs_.size(); ++j) {
        if (jobs_[j].kind != kind) continue;
        nanoseconds += host_nanoseconds_[j].load(std::memory_order_relaxed);
        units += host_units_[j].load(std::memory_order_relaxed);
    }
    // This round's own lanes are the better witness once each has reported.
    const double remembered = knowledge_.host_unit_seconds[std::size_t(kind)];
    if (units >= 2 * lanes_ || (units && !(remembered > 0.))) return double(nanoseconds) * 1e-9 / units;
    return remembered;
}

// Lanes that make progress at the same instant when all of them score.
double Round::running_lanes() const noexcept {
    return double(ledger_.processors ? std::min(lanes_, ledger_.processors) : lanes_);
}

Round::Outlook Round::outlook(unsigned device) const noexcept {
    std::array<double, job_limit> work{};
    std::array<std::uint32_t, job_limit> left{};
    double all = 0.;
    for (unsigned j = 0; j < jobs_.size(); ++j) {
        if (!jobs_[j].host) continue;
        left[j] = queue_[j].remaining();
        work[j] = left[j] * host_unit(jobs_[j].kind);
        all += work[j];
    }
    // This device's coordinator scores nothing on the host while it waits,
    // and neither do the lanes standing aside for it.
    unsigned away = 1 + yield_;
    // Another device in session scores the rest of its job and then the
    // jobs it has not opened, each at its own rate for that job. It counts
    // as the host lanes that would score the same work in the same time.
    // Its rate on the job it is in says nothing of the others. A device
    // that scores coherent units a hundred times faster than a lane, and
    // energy units ten times faster, is not a hundred lanes of energy work.
    double relief = 0.;
    std::uint32_t reachable = 0;
    for (unsigned other = 0; other < devices_; ++other) {
        const unsigned current = sessions_running_[other].load(std::memory_order_relaxed);
        if (other == device || !current) continue;
        ++away;
        const auto opened = opened_[other].load(std::memory_order_relaxed);
        double replaced = 0., seconds = 0.;
        for (unsigned j = 0; j < jobs_.size(); ++j) {
            const double unit = device_unit_[other][j];
            if (!(work[j] > 0.) || !(unit > 0.) || (j + 1 != current && (opened >> j & 1u))) continue;
            replaced += work[j];
            seconds += left[j] * unit;
            reachable |= 1u << j;
        }
        if (seconds > 0.) relief += std::min(1e6, replaced / seconds);
    }
    const double host_lanes = lanes_ > away ? double(lanes_ - away) : 0.;
    double lanes = host_lanes + relief;
    // Work that no device in session will reach waits for the host lanes.
    if (relief > 0.) {
        double host_only = 0.;
        for (unsigned j = 0; j < jobs_.size(); ++j)
            if (!(reachable >> j & 1u)) host_only += work[j];
        if (host_only > 0.) lanes = std::min(lanes, all * host_lanes / host_only);
    }
    // With every host lane aside, the device is sized to take what remains.
    lanes = std::max(yield_ ? 1e-3 : 1., lanes);
    return {all / lanes, lanes};
}

Round::Choice Round::choose(unsigned device, const std::array<bool, job_limit>& visited) {
    Choice best;
    double best_rank = 0.;
    unsigned best_sharers = 0;
    const auto look = outlook(device);
    for (unsigned j = 0; j < jobs_.size(); ++j) {
        const auto& job = jobs_[j];
        if (visited[j] || !job.session || !(job.devices >> device & 1u) || !queue_[j].remaining()) continue;
        const auto kind = std::size_t(job.kind);
        double rank = 0.;
        bool exploring = false, trial = false;
        if (!job.host) {
            const auto& health = ledger_.health[device][kind];
            if (job.audit_device_only && (!health.usable || health.rest)) continue;
            rank = 4e30; // Required on a device.
        } else if (solo_) {
            continue;
        } else {
            const auto& health = ledger_.health[device][kind];
            if (!health.usable || health.rest) continue;
            const auto& cost = knowledge_.device[device][kind];
            const double host = host_unit(job.kind);
            const bool measured = cost.tile.known() && !cost.unresolved() && host > 0.;
            // A session's first tile also pays for its uploads.
            const double fixed = cost.tile.fixed() + (cost.overhead_known ? cost.overhead : 0.);
            if (measured) {
                const double units = std::min<double>(queue_[j].remaining(), std::max(
                    equal_finish_units(look.seconds, host / look.lanes, fixed, cost.unit()),
                    within_one_unit(host, fixed, cost.unit())));
                // The coordinating lane scores nothing on the host meanwhile.
                // A session repays that when it saves more lane time.
                if (units >= minimum_tile && units * host > fixed + cost.unit() * units) {
                    rank = std::min(1e29, host / cost.unit());
                    // Rounds it shared ran slower than the host lanes alone.
                    // Try it again at its interval, one such device a round.
                    if (cost.gain > 0. && cost.gain < 1.) {
                        if (cost.idle_rounds < cost.probe_interval || trial_taken_.load(std::memory_order_relaxed))
                            continue;
                        trial = true;
                    }
                }
            }
            if (rank == 0.) {
                // Measure a device that is new here, or whose estimate is
                // growing stale. One known to trail a host lane waits its
                // interval, and a probe expected to outlast the round waits
                // until the rounds since its last session have earned it.
                const double elsewhere = ledger_.advantage[device][kind];
                double probe_seconds = 0.;
                bool due = true;
                if (measured) {
                    probe_seconds = fixed + 2. * cost.tile.fixed() + cost.unit() * probe_units;
                    due = cost.idle_rounds >= cost.probe_interval;
                } else if (cost.unresolved()) {
                    // The larger tile that resolves the record takes at most
                    // its size at the ratio on record. Where that fits the
                    // round it is not put off, since the record keeps the
                    // device from this job until then.
                    probe_seconds = fixed + cost.tile.seconds(cost.tile.typical()) + cost.unit() * cost.separating_units();
                    due = probe_seconds <= .5 * look.seconds || cost.idle_rounds >= cost.probe_interval;
                } else if (cost.overhead_known) {
                    // An earlier session here ended before a second tile was timed.
                    probe_seconds = cost.overhead;
                    due = cost.idle_rounds >= cost.probe_interval;
                } else if (host > 0. && elsewhere > 0. && elsewhere < 1.) {
                    probe_seconds = minimum_tile * host / elsewhere;
                    due = cost.idle_rounds >= cost.probe_interval;
                }
                // One long session start may have been a stalled host, so a
                // second measurement settles it before that budget applies.
                const bool settled = cost.overhead_count != 1;
                if (!due || (settled && probe_seconds > .5 * look.seconds &&
                             cost.idle_seconds * probe_allowance < probe_seconds))
                    continue;
                rank = measured ? 1e30 : 2e30;
                exploring = true;
            }
        }
        // Of jobs it gains the same on, one that no other device is in
        // leaves every device fewer jobs to open, and each opening costs
        // that device its uploads.
        unsigned sharers = 0;
        for (unsigned other = 0; other < devices_; ++other)
            sharers += other != device && sessions_running_[other].load(std::memory_order_relaxed) == j + 1;
        if (rank > best_rank || (rank > 0. && rank == best_rank && sharers < best_sharers)) {
            best = {int(j), exploring, trial};
            best_rank = rank;
            best_sharers = sharers;
        }
    }
    if (best.trial && trial_taken_.exchange(true, std::memory_order_acq_rel)) return {};
    return best;
}

void Round::lane(std::size_t index) {
    try {
        if (index < devices_) {
            coordinate(unsigned(index));
        } else if (index == 0 && idle_device_ && !halted()) {
            idle_device_();
        }
        host(index);
    } catch (...) {
        abort();
        throw;
    }
}

void Round::coordinate(unsigned device) {
    std::array<bool, job_limit> visited{};
    bool scored = false;
    for (;;) {
        execution::checkpoint();
        if (halted() || !pending_.load(std::memory_order_relaxed)) break;
        const auto choice = choose(device, visited);
        if (choice.job < 0) break;
        visited[choice.job] = true;
        opened_[device].fetch_or(1u << choice.job, std::memory_order_relaxed);
        scored = true;
        run_session(device, choice);
    }
    if (coordinators_left_.fetch_sub(1, std::memory_order_acq_rel) == 1 &&
        pending_.load(std::memory_order_relaxed))
        recover_device_only();
    if (device == 0 && !scored && idle_device_ && !halted()) idle_device_();
}

void Round::recover_device_only() {
    // A failed tile can return after another adapter has already closed its
    // session. The last coordinator owns all device sessions from here and
    // can retry on a survivor without holding the other lanes at a barrier.
    for (unsigned j = 0; j < jobs_.size(); ++j) {
        const auto& job = jobs_[j];
        if (job.host) continue;
        const auto work_left = [&] {
            if (queue_[j].remaining()) return true;
            std::lock_guard lock(mutex_);
            return std::ranges::any_of(returned_, [j](const auto& range) { return range.first == j; });
        };
        if (!work_left()) continue;
        for (unsigned device = 0; device < devices_ && !halted(); ++device) {
            const auto& health = ledger_.health[device][std::size_t(job.kind)];
            if (!(job.devices >> device & 1u) || (failed_device_jobs_[device] >> j & 1u) || !health.usable ||
                (job.audit_device_only && health.rest))
                continue;
            run_session(device, {int(j)});
            if (!work_left()) break;
        }
        std::uint32_t stranded = queue_[j].take_front(std::numeric_limits<std::uint32_t>::max()).count;
        {
            std::lock_guard lock(mutex_);
            std::erase_if(returned_, [&](const auto& entry) {
                if (entry.first != j) return false;
                stranded += entry.second.count;
                return true;
            });
        }
        abandon(j, stranded, "Matrix device-only scoring did not complete.");
    }
}

void Round::run_session(unsigned device, Choice choice) {
    const auto j = unsigned(choice.job);
    const auto& job = jobs_[j];
    const auto kind = std::size_t(job.kind);
    auto& cost = knowledge_.device[device][kind];
    auto& session = sessions_[device];
    session = {};
    session.job = choice.job;
    session.exploring = choice.exploring;
    sessions_running_[device].store(std::uint8_t(j + 1), std::memory_order_relaxed);
    session.paused_at_start = paused_nanoseconds_.load(std::memory_order_relaxed);
    session.started = Clock::now();
    std::string error;
    std::optional<bool> result = false;
    try {
        result = job.session(device, [&](std::uint32_t capacity) { return claim(device, capacity); }, error);
    } catch (const std::exception& failure) {
        error = failure.what();
    } catch (...) {
        error = "Unknown failure in a Matrix device session.";
    }
    const auto ended = Clock::now();
    // The lanes standing aside resume when no session is left. Two sessions
    // that end together must not each take the other for still running.
    sessions_running_[device].store(0, std::memory_order_seq_cst);
    expected_back_[device].store(0, std::memory_order_seq_cst);
    if (deferring_.load(std::memory_order_seq_cst)) parking_->wake_all(devices_);
    if (yield_) {
        bool running = false;
        for (unsigned other = 0; other < devices_; ++other)
            running = running || sessions_running_[other].load(std::memory_order_seq_cst);
        if (!running) parking_->wake_all(yield_from_);
    }
    // A busy adapter, or an adapter that reached the queue after its last
    // claim was taken, measured neither a device dispatch nor a failure.
    if (!session.tiles && (!result || *result)) {
        if (!result) ++busy_device_sessions_[device];
        if (choice.trial) trial_taken_.store(false, std::memory_order_relaxed);
        return;
    }
    if (choice.exploring) explored_[device][kind] = true;
    else if (job.host) shared_[device][kind] = true;
    if (choice.trial) tried_[device][kind] = true;
    auto& work = device_work_[j][device];
    ++work.sessions;
    work.seconds += seconds(ended - session.started);
    cost.idle_rounds = 0;
    cost.idle_seconds = 0.;
    ran_[device][kind] = true;
    auto& health = ledger_.health[device][kind];
    if (result.value_or(false)) {
        // After its last claim a session finishes its last range on the
        // host, with no later range for the device to run meanwhile.
        if (!session.flight.count && session.landing.count)
            cost.session_finish(seconds(ended - session.claimed), session.landing.count);
        settle(device, ended);
        land(device);
        // What the first tile took beyond a later tile of its size went to
        // the session's uploads. A device's very first session also creates
        // buffers and pipelines, which do not recur.
        if (cost.warmed && session.first_units) {
            const double tile = cost.tile.known() ? cost.tile.seconds(session.first_units) : 0.;
            // A device that takes its share in one tile shows its lateness
            // only here.
            if (cost.tile.known() && cost.overhead_known) cost.tile_ran(tile + cost.overhead, session.first_seconds);
            cost.session_overhead(std::max(0., session.first_seconds - tile));
        }
        cost.warmed = true;
        health.next_rest = rest_rounds_minimum;
        health.status.clear();
        return;
    }
    // The tile in flight was not scored, and the one before it may be
    // unfinished. Other processors score both.
    failed_device_jobs_[device] |= 1u << j;
    if (session.flight.count || session.landing.count) {
        {
            std::lock_guard lock(mutex_);
            for (const auto tile : {session.landing, session.flight}) {
                if (!tile.count) continue;
                returned_.emplace_back(j, tile);
                if (job.host) returned_waiting_.fetch_add(1, std::memory_order_relaxed);
            }
        }
        parking_->wake_all();
        session.flight = session.landing = {};
    }
    if (halted()) return;
    health.rest = health.next_rest;
    health.next_rest = std::min(rest_rounds_limit, 2 * health.next_rest);
    health.status = error.empty() ? "A Matrix device session ended before its work was scored." : error;
    std::lock_guard lock(mutex_);
    if (errors_[j].empty()) errors_[j] = health.status;
}

void Round::settle(unsigned device, Clock::time_point now) {
    auto& session = sessions_[device];
    if (!session.flight.count) return;
    const auto j = unsigned(session.job);
    auto& cost = knowledge_.device[device][std::size_t(jobs_[j].kind)];
    // A pause of the whole host is no part of what the device took.
    const auto paused = paused_nanoseconds_.load(std::memory_order_relaxed);
    const auto without = [&](Clock::time_point since, std::uint64_t paused_then) {
        const double whole = seconds(now - since);
        return std::max(.1 * whole, whole - double(paused - paused_then) * 1e-9);
    };
    const double elapsed = without(session.tile_started, session.paused_at_tile);
    const auto count = session.flight.count;
    // A tile that ran far past its estimate may have spanned a stop for the
    // processor quota. Host lanes show such a stop only while they score,
    // and they may have been waiting for this very tile. The kernel's count
    // tells, and a tile that spanned a stop is not timed.
    const auto spanned_stop = [&](double expected, double took) {
        if (!ledger_.throttles || !(expected > 0.) || !(took > 2. * expected)) return false;
        const auto stops = ledger_.throttles();
        if (!stops || *stops == throttles_seen_[device]) return false;
        throttles_seen_[device] = *stops;
        return true;
    };
    if (session.first) {
        // The first tile carries the session's uploads and validation, so it
        // says nothing about the cost of a unit. The session accounts for it
        // when it ends.
        const double first_seconds = without(session.started, session.paused_at_start);
        const double expected = cost.tile.known() && cost.overhead_known ? cost.tile.seconds(count) + cost.overhead : 0.;
        if (!spanned_stop(expected, first_seconds)) {
            session.first_units = count;
            session.first_seconds = first_seconds;
        }
        session.first = false;
    } else if (!spanned_stop(cost.tile.known() ? cost.tile.seconds(count) : 0., elapsed)) {
        if (session.exploring && !session.faded) {
            cost.tile.fade(.25);
            session.faded = true;
        }
        if (cost.tile.known()) cost.tile_ran(cost.tile.seconds(count), elapsed);
        cost.tile.observe(count, elapsed);
    }
    session.previous = count;
    session.previous_seconds = elapsed;
    land(device);
    session.landing = session.flight;
    session.flight = {};
}

// Counts the range before the one just timed as scored. Its session has
// claimed twice since, or has ended well, so nothing of it is outstanding.
void Round::land(unsigned device) {
    auto& session = sessions_[device];
    const auto count = session.landing.count;
    if (!count) return;
    auto& work = device_work_[unsigned(session.job)][device];
    if (!work.ranges.empty() && work.ranges.back().first + work.ranges.back().count == session.landing.first)
        work.ranges.back().count += count;
    else
        work.ranges.push_back(session.landing);
    work.units += count;
    ++work.tiles;
    session.landing = {};
    complete(count);
}

std::uint32_t Round::tile_units(unsigned device, std::uint32_t capacity) const {
    const auto& session = sessions_[device];
    const auto j = unsigned(session.job);
    const auto& job = jobs_[j];
    const auto remaining = queue_[j].remaining();
    if (!remaining) return 0;
    if (!job.host) return std::min(remaining, capacity);
    const auto kind = std::size_t(job.kind);
    const auto& cost = knowledge_.device[device][kind];
    const double host = host_unit(job.kind);
    const auto look = outlook(device);
    const bool measuring = session.exploring || !cost.tile.known() || cost.unresolved() || !(host > 0.);
    double limit = minimum_tile;
    if (measuring && session.tiles < 3) {
        // A record of one small size needs a larger tile before any other.
        const bool larger = session.tiles == 1 && cost.unresolved();
        // Time two tiles of different sizes after the first. Their difference
        // separates the cost of a dispatch from the cost of a unit, so a
        // device with a costly dispatch and cheap units is judged at the
        // size it would really be given. A device already known here or in
        // another shape stops early when even these tiles outlast the round.
        const bool cold = !cost.warmed && !(ledger_.advantage[device][kind] > 0.);
        if (session.tiles && !cold && host > 0.) {
            if (session.previous_seconds > look.seconds) return 0;
            if (session.tiles == 2) {
                limit = std::min<double>(measure_tile,
                    std::floor(look.seconds * session.previous / session.previous_seconds));
                if (limit < 2. * minimum_tile) return 0;
            }
        } else if (session.tiles == 2) {
            limit = measure_tile;
        }
        if (larger) limit = cost.separating_units();
    } else {
        if (!cost.tile.known() || !(host > 0.)) return 0;
        const double fixed = cost.tile.fixed() + (session.tiles == 0 && cost.overhead_known ? cost.overhead : 0.);
        limit = std::max(equal_finish_units(look.seconds, host / look.lanes, fixed, cost.unit()),
                         within_one_unit(host, fixed, cost.unit()));
        // Host lanes per device, by rate. A young model always holds back.
        const double host_rate = cost.unit() * look.lanes / host;
        const bool hold = cost.tile.weight() < 4. ||
            holds_back(cost.late, fixed + cost.unit() * limit, host_rate, cost.tile.fixed());
        if (hold && limit >= 2. * minimum_tile) limit = std::max<double>(minimum_tile, tile_fraction * limit);
        if (cost.tile.weight() < 4. && session.previous) limit = std::min(limit, 4. * session.previous);
        // A measuring session goes on only while a tile repays the lane that
        // waits for it. Its estimate rests on a few small tiles, so a tile is
        // also kept to what would fit in the round if all of the last tile's
        // time had been a cost of its units.
        if (measuring) {
            if (session.previous && session.previous_seconds > 0.)
                limit = std::min(limit, std::floor(look.seconds * session.previous / session.previous_seconds));
            const double units = std::min<double>(limit, remaining);
            if (!(units * host > cost.tile.seconds(units) + cost.finish * units)) return 0;
        }
    }
    if (!(limit >= minimum_tile)) return 0;
    return std::uint32_t(std::min<double>({double(remaining), double(capacity), std::floor(limit)}));
}

void Round::plan_audits(unsigned device, Units taken) {
    const auto& session = sessions_[device];
    const auto j = unsigned(session.job);
    const auto& job = jobs_[j];
    if ((!job.host && !job.audit_device_only) || !job.audit_slots || !job.reference || !job.agrees) return;
    const auto& cost = knowledge_.device[device][std::size_t(job.kind)];
    // A new shape is checked at both ends of its first tiles. Afterwards one
    // unit of each session is checked, at a position that moves every round.
    const std::uint32_t wanted = cost.audits_owed
        ? std::min<std::uint32_t>({cost.audits_owed, taken.count, 2u})
        : (session.tiles == 1 ? 1u : 0u);
    if (!wanted) return;
    std::uint32_t planned = 0;
    {
        std::lock_guard lock(mutex_);
        for (std::uint32_t k = 0; k < wanted && audit_used_[j] < job.audit_slots; ++k) {
            const auto offset = cost.audits_owed
                ? (k ? taken.count - 1 : 0u)
                : std::uint32_t((knowledge_.rounds * 2654435761u + device) % taken.count);
            const auto unit = taken.first + offset;
            const auto slot = audit_used_[j]++;
            audits_.push_back({j, unit, slot, device, false});
            if (job.retain_audit) job.retain_audit(device, unit, slot);
            audits_waiting_.fetch_add(1, std::memory_order_relaxed);
            ++planned;
        }
    }
    // One lane for each audit, among those not standing aside. Where none
    // waits, a scoring lane takes the audit after its unit.
    while (planned-- && parking_->wake_one(devices_, yield_from_)) {}
}

Units Round::claim(unsigned device, std::uint32_t capacity) {
    auto& session = sessions_[device];
    // The host lanes wait on a tile in flight and so are still finishing
    // waits. Silence among them until now was a pause.
    if (session.flight.count) waited();
    session.claimed = Clock::now();
    settle(device, session.claimed);
    execution::checkpoint();
    // Until a tile is taken below, nothing is expected back. A lane that
    // left this job's last units to the device looks again whenever the
    // device has claimed, because it may have left some. The lane counts
    // itself before it looks, and the device writes before it reads the
    // count, so one of the two always sees the other.
    expected_back_[device].store(0, std::memory_order_seq_cst);
    struct Recheck {
        Round& round;
        ~Recheck() {
            if (round.deferring_.load(std::memory_order_seq_cst)) round.parking_->wake_all(round.devices_);
        }
    } recheck{*this};
    if (halted()) return {};
    const auto j = unsigned(session.job);
    const auto& job = jobs_[j];
    capacity = std::max(capacity, 1u);
    Units taken;
    if (!job.host) {
        // A tile another device could not finish comes before fresh work.
        std::lock_guard lock(mutex_);
        for (auto entry = returned_.begin(); entry != returned_.end(); ++entry) {
            if (entry->first != j) continue;
            taken = {entry->second.first, std::min(entry->second.count, capacity)};
            entry->second.first += taken.count;
            entry->second.count -= taken.count;
            if (!entry->second.count) returned_.erase(entry);
            break;
        }
    }
    if (!taken.count) {
        const auto wanted = tile_units(device, capacity);
        if (!wanted) return {};
        taken = queue_[j].take_front(wanted);
        if (!taken.count) return {};
    }
    session.flight = taken;
    ++session.tiles;
    plan_audits(device, taken);
    session.paused_at_tile = paused_nanoseconds_.load(std::memory_order_relaxed);
    session.tile_started = Clock::now();
    // A session that sizes its tiles by its record says when this one is
    // due. A measuring session takes small tiles whatever remains, and its
    // record is not yet one to wait on.
    const auto& cost = knowledge_.device[device][std::size_t(job.kind)];
    if (job.host && !session.exploring && cost.tile.known() && !cost.unresolved() && device_unit_[device][j] > 0.f) {
        const double due = cost.tile.seconds(taken.count) +
            (session.tiles == 1 && cost.overhead_known ? cost.overhead : 0.);
        tile_capacity_[device].store(capacity, std::memory_order_relaxed);
        expected_back_[device].store(elapsed(session.tile_started) + std::uint64_t(std::max(0., due) * 1e9),
                                     std::memory_order_seq_cst);
    }
    return taken;
}

// Whether a device in session on this job is expected to finish all that
// remains of it sooner than a host lane that began one unit now. The lane
// then leaves the unit, which would hold the round for a whole unit's time
// once begun. The device returns its tile in flight and takes the rest in
// tiles that each cost a submission. The round cannot end before that tile
// returns, so a lane that waits on a late device loses at most the time the
// device then needs for the rest. It waits only where it expects to gain at
// least as much.
bool Round::device_finishes_first(unsigned j) const noexcept {
    if (!devices_ || solo_) return false;
    double host = -1.;
    for (unsigned device = 0; device < devices_; ++device) {
        if (sessions_running_[device].load(std::memory_order_seq_cst) != j + 1) continue;
        const auto back = expected_back_[device].load(std::memory_order_seq_cst);
        const double unit = device_unit_[device][j];
        if (!back || !(unit > 0.)) continue;
        const auto left = queue_[j].remaining();
        if (!left) return false;
        if (host < 0.) host = host_unit(jobs_[j].kind);
        if (!(host > 0.)) return false;
        const double now = double(elapsed(Clock::now())) * 1e-9;
        const double tiles = std::ceil(double(left) / std::max(1u, tile_capacity_[device].load(std::memory_order_relaxed)));
        const double rest = tiles * device_fixed_[device][j] + left * unit;
        if (std::max(double(back) * 1e-9, now) + 2. * rest < now + host) return true;
    }
    return false;
}

void Round::complete(std::uint32_t units) {
    if (pending_.fetch_sub(units, std::memory_order_acq_rel) != units) return;
    parking_->wake_all();
}

void Round::abandon(unsigned job, std::uint32_t units, const std::string& error) {
    if (!units) return;
    {
        std::lock_guard lock(mutex_);
        failed_[job] = true;
        if (errors_[job].empty()) errors_[job] = error;
    }
    complete(units);
}

void Round::abort() noexcept {
    aborted_.store(true, std::memory_order_relaxed);
    parking_->wake_all();
}

void Round::score_unit(unsigned job, std::uint32_t unit) {
    began();
    const auto started = Clock::now();
    try {
        jobs_[job].score(unit);
    } catch (...) {
        abort();
        throw;
    }
    const auto ended = Clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(ended - started).count();
    host_nanoseconds_[job].fetch_add(std::uint64_t(std::max<std::int64_t>(0, elapsed)), std::memory_order_relaxed);
    host_units_[job].fetch_add(1, std::memory_order_relaxed);
    finished(ended);
    complete(1);
}

std::uint64_t Round::elapsed(Clock::time_point at) const noexcept {
    return std::uint64_t(std::max<std::int64_t>(
        1, std::chrono::duration_cast<std::chrono::nanoseconds>(at - started_).count()));
}

// Moves the mark and returns the stretch since the mark before it. The lane
// that moves the mark owns that stretch, so each is counted once. Zero when
// another lane was ahead or nothing was marked before.
std::uint64_t Round::advance(std::uint64_t now) noexcept {
    auto last = progress_.load(std::memory_order_relaxed);
    do {
        if (last >= now) return 0;
    } while (!progress_.compare_exchange_weak(last, now, std::memory_order_relaxed));
    return last ? now - last : 0;
}

// A lane starts to score. If none was scoring, silence until now was
// nobody's work, and what counts starts here.
void Round::began() noexcept {
    if (!scoring_.fetch_add(1, std::memory_order_relaxed)) advance(elapsed(Clock::now()));
}

void Round::finished(Clock::time_point at) noexcept {
    const auto stretch = advance(elapsed(at));
    if (pause_stretch_ && stretch > pause_stretch_) paused_nanoseconds_.fetch_add(stretch, std::memory_order_relaxed);
    scoring_.fetch_sub(1, std::memory_order_relaxed);
}

// A lane returns from a short wait. While another lane scores, that lane's
// own progress is the evidence, and this one says nothing.
void Round::waited() noexcept {
    if (scoring_.load(std::memory_order_relaxed)) return;
    const auto stretch = advance(elapsed(Clock::now()));
    if (pause_stretch_ && stretch > pause_stretch_) paused_nanoseconds_.fetch_add(stretch, std::memory_order_relaxed);
}

// How long a waiting lane sleeps before it looks again without being woken.
// The first host lane, and a coordinating lane that has turned to host work,
// wake often: their waits are what shows a pause of the whole host while no
// lane scores. For every other lane the wait is only a bound on a wake that
// went missing.
std::chrono::microseconds Round::patience(std::size_t index) const noexcept {
    return std::chrono::microseconds(index <= devices_ ? 500 : 20000);
}

void Round::host(std::size_t index) {
    for (;;) {
        execution::checkpoint();
        if (halted()) return;
        if (index >= yield_from_ && pending_.load(std::memory_order_relaxed) && in_session()) {
            // Leave the processor to the device's coordinating lane.
            parking_->wait(index, patience(index), [&] {
                return !in_session() || !pending_.load(std::memory_order_relaxed) ||
                       aborted_.load(std::memory_order_relaxed);
            });
            waited();
            continue;
        }
        if (audits_waiting_.load(std::memory_order_relaxed)) {
            Audit audit;
            std::size_t index = 0;
            bool found = false;
            {
                std::lock_guard lock(mutex_);
                if (audits_taken_ < audits_.size()) {
                    index = audits_taken_++;
                    audit = audits_[index];
                    audits_waiting_.fetch_sub(1, std::memory_order_relaxed);
                    found = true;
                }
            }
            if (found) {
                began();
                const auto started = Clock::now();
                try {
                    jobs_[audit.job].reference(audit.unit, audit.slot);
                } catch (...) {
                    abort();
                    throw;
                }
                const auto ended = Clock::now();
                const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(ended - started).count();
                audit_nanoseconds_[audit.job].fetch_add(
                    std::uint64_t(std::max<std::int64_t>(0, elapsed)), std::memory_order_relaxed);
                finished(ended);
                {
                    std::lock_guard lock(mutex_);
                    audits_[index].scored = true;
                }
                continue;
            }
        }
        if (returned_waiting_.load(std::memory_order_relaxed)) {
            unsigned job = 0;
            std::uint32_t unit = 0;
            bool found = false;
            {
                std::lock_guard lock(mutex_);
                for (auto entry = returned_.begin(); entry != returned_.end(); ++entry) {
                    if (!jobs_[entry->first].host) continue;
                    job = entry->first;
                    unit = entry->second.first + --entry->second.count;
                    if (!entry->second.count) {
                        returned_.erase(entry);
                        returned_waiting_.fetch_sub(1, std::memory_order_relaxed);
                    }
                    found = true;
                    break;
                }
            }
            if (found) {
                score_unit(job, unit);
                continue;
            }
        }
        bool scored = false;
        unsigned deferred = 0; // Jobs whose last units this lane leaves to a device.
        for (unsigned k = 0; k < host_jobs_ && !scored; ++k) {
            const auto job = host_order_[k];
            if (device_finishes_first(job)) {
                deferred |= 1u << job;
                continue;
            }
            const auto taken = queue_[job].take_back(1);
            if (!taken.count) continue;
            score_unit(job, taken.first);
            scored = true;
        }
        if (scored) continue;
        // A lane that left units in a queue stays until they are taken.
        if (!deferred && !audits_waiting_.load(std::memory_order_relaxed)) {
            if (!pending_.load(std::memory_order_acquire)) return;
            // Work reaches a waiting host lane only from a coordinating
            // lane: an audit of a claimed tile, or a range that a failed
            // session returns. Once none remains, or where no job is the
            // host's to score, what is in flight belongs to other lanes,
            // and a lane that waited for the round's end would only be one
            // more to wake when it comes. One lane stays while a device
            // works, because its waits show a pause of the whole host.
            const bool coordinating = coordinators_left_.load(std::memory_order_acquire) != 0;
            const bool reachable = coordinating && (host_jobs_ || index == devices_);
            if (!reachable && !audits_waiting_.load(std::memory_order_relaxed) &&
                !returned_waiting_.load(std::memory_order_relaxed))
                return;
        }
        // What remains is in flight on a device.
        if (background_next_.load(std::memory_order_relaxed) < background_units_) {
            const auto unit = background_next_.fetch_add(1, std::memory_order_relaxed);
            if (unit < background_units_) {
                const auto began = Clock::now();
                try {
                    background_(unit);
                } catch (...) {
                    abort();
                    throw;
                }
                background_nanoseconds_.fetch_add(std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                    Clock::now() - began).count()), std::memory_order_relaxed);
                // How long that preparation takes is not known here, so it
                // moves the mark and judges nothing.
                if (!scoring_.load(std::memory_order_relaxed)) advance(elapsed(Clock::now()));
                continue;
            }
        }
        // A lane that left units to a device is woken by that device's
        // next claim and by the end of its session.
        if (deferred) deferring_.fetch_add(1, std::memory_order_seq_cst);
        parking_->wait(index, patience(index), [&] {
            if (!pending_.load(std::memory_order_relaxed) || audits_waiting_.load(std::memory_order_relaxed) ||
                returned_waiting_.load(std::memory_order_relaxed) || aborted_.load(std::memory_order_relaxed))
                return true;
            for (unsigned job = 0; job < jobs_.size(); ++job)
                if ((deferred >> job & 1u) && !device_finishes_first(job)) return true;
            return false;
        });
        if (deferred) deferring_.fetch_sub(1, std::memory_order_seq_cst);
        waited();
    }
}

std::uint8_t Round::fitted_yield() const noexcept {
    // Host lanes aside until those still running, with one coordinating lane
    // for each device, number the processors.
    const unsigned processors = ledger_.processors;
    if (!processors || !devices_ || lanes_ <= processors || lanes_ <= devices_) return 0;
    const unsigned host = lanes_ - devices_;
    const unsigned aside = lanes_ - std::max(processors, devices_);
    return std::uint8_t(std::min(yield_levels - 1, (8 * aside + host / 2) / host));
}

// gain compares a judged round with the host lanes alone, pauses left out,
// and is zero for a round that judged nothing. alone and whole are the
// host-only time and the round's whole time, and both are zero where no
// device shared.
void Round::learn_yield(double gain, double alone, double whole, bool stopped) {
    auto& yield = knowledge_.yield;
    // Both blocks are full whenever they are compared.
    const auto median = [](std::array<double, yield_block> values) {
        std::sort(values.begin(), values.end());
        return .5 * (values[(yield_block - 1) / 2] + values[yield_block / 2]);
    };
    const auto close = [&] {
        yield.testing = false;
        yield.bracket = 0;
        yield.since = 0;
    };
    // A comparison by whole rounds that changed nothing waits at least two
    // of its own lengths, so that such comparisons take a bounded share of
    // the rounds.
    const auto reject = [&](bool whole_rounds) {
        yield.step = std::uint8_t((yield.step + 1) % 6);
        yield.interval = std::min(yield_interval_limit,
            std::max(2 * yield.interval, whole_rounds ? 2 * yield_stop_block : 0u));
        close();
    };
    const auto adopt = [&] {
        yield.level = yield.trial;
        if (yield.tried_count == yield_block) yield.held = yield.tried;
        yield.interval = yield_interval_minimum;
        ledger_.yield_level = yield.level;
        ledger_.yield_devices = yield.devices;
        close();
    };
    const auto bracket = [&] {
        yield.testing = false;
        yield.bracket = 1;
        yield.bracket_rounds = 0;
        yield.around_alone = yield.around_whole = 0.;
    };
    const bool judged = gain > 0.;
    if (!(alone > 0.)) {
        // The device stopped sharing, and a comparison has nothing to show.
        if (yield.testing || yield.bracket > 1) reject(false);
        else if (yield.bracket) close();
        return;
    }
    yield.stops = yield.stops * (1. - 1. / yield_stop_memory) + (stopped ? 1. : 0.);
    if (!yield.testing) {
        if (judged) {
            yield.held[yield.since % yield_block] = gain;
            yield.held_count = std::uint8_t(std::min<unsigned>(yield_block, yield.held_count + 1u));
            ++yield.since;
        }
        if (yield.bracket) {
            yield.around_alone += alone;
            yield.around_whole += whole;
            if (++yield.bracket_rounds < yield_stop_block / 2 || yield.held_count < yield_block) return;
            yield.bracket_rounds = 0;
            if (yield.bracket == 1) {
                yield.before_alone = yield.around_alone;
                yield.before_whole = yield.around_whole;
                yield.tried_alone = yield.tried_whole = 0.;
                yield.tried_count = 0;
                yield.poor = 0;
                yield.bracket = 2;
                yield.testing = true;
            } else if (yield.tried_alone * yield.around_whole > yield_margin * yield.around_alone * yield.tried_whole) {
                adopt();
            } else {
                reject(true);
            }
            return;
        }
        if (!judged || yield.since < yield.interval || yield.held_count < yield_block) return;
        // Compare another share next. Small steps find a gradual optimum.
        // The half-ladder step finds one that appears only once the
        // runnable lanes fit the processors, as under a processor quota.
        static constexpr std::array<int, 6> steps{4, 1, -1, 2, -2, -4};
        for (unsigned tried = 0; tried < steps.size(); ++tried) {
            const int step = steps[(yield.step + tried) % steps.size()];
            int target = int(yield.level) + step;
            while (target >= 0 && target < int(yield_levels) && yielding(unsigned(target)) == yielding(yield.level))
                target += step > 0 ? 1 : -1;
            if (target < 0 || target >= int(yield_levels)) continue;
            yield.step = std::uint8_t((yield.step + tried) % steps.size());
            yield.trial = std::uint8_t(target);
            yield.tried_count = 0;
            yield.poor = 0;
            if (yield.stops >= .5) bracket();
            else yield.testing = true;
            return;
        }
        yield.since = 0;
        return;
    }
    if (judged) {
        if (yield.tried_count < yield_block) yield.tried[yield.tried_count++] = gain;
        // A judged round far slower than the held share ends the short
        // comparison. Among the many rounds of the longer one, a round
        // that audits or a late tile slowed says little of the share, and
        // two such rounds in a row end it.
        yield.poor = gain < yield_slack * median(yield.held) ? std::uint8_t(yield.poor + 1) : std::uint8_t(0);
        if (yield.poor > (yield.bracket ? 1 : 0)) return reject(yield.bracket != 0);
    }
    if (yield.bracket) {
        yield.tried_alone += alone;
        yield.tried_whole += whole;
        ++yield.bracket_rounds;
        // The sum of its rounds bounds what a share costs that is worse
        // by less than that. It is given up at a quarter of its length
        // when it is far behind the rounds before it, and at half when it
        // is behind by the margin.
        const double behind = yield.bracket_rounds == yield_stop_block / 4 ? yield_slack
            : yield.bracket_rounds == yield_stop_block / 2 ? 1. / yield_margin : 0.;
        if (yield.tried_alone * yield.before_whole < behind * yield.before_alone * yield.tried_whole)
            return reject(true);
        if (yield.bracket_rounds < yield_stop_block) return;
        yield.bracket_rounds = 0;
        yield.bracket = 3;
        yield.testing = false;
        return;
    }
    // A stop inside the short comparison: it begins again by whole rounds.
    if (stopped) return bracket();
    if (yield.tried_count < yield_block) return;
    if (median(yield.tried) > yield_margin * median(yield.held)) adopt();
    else reject(false);
}

Report Round::finish(const std::function<double(const Report&)>& finalize) {
    Report report;
    report.seconds = seconds(Clock::now() - started_);
    report.lanes = lanes_;
    report.yielding = yield_;
    report.background_units = std::min(background_next_.load(std::memory_order_relaxed), background_units_);
    for (const auto sessions : busy_device_sessions_) report.gpu_busy_sessions += sessions;
    std::array<double, kind_count> host_seconds{};
    std::array<std::uint64_t, kind_count> host_units{};
    std::array<std::array<std::uint32_t, kind_count>, device_limit> device_units{};
    for (unsigned j = 0; j < jobs_.size(); ++j) {
        auto& job = report.jobs[j];
        const auto kind = std::size_t(jobs_[j].kind);
        job.host_units = host_units_[j].load(std::memory_order_relaxed);
        job.host_lane_seconds = double(host_nanoseconds_[j].load(std::memory_order_relaxed)) * 1e-9;
        job.audit_lane_seconds = double(audit_nanoseconds_[j].load(std::memory_order_relaxed)) * 1e-9;
        job.failed = failed_[j];
        job.error = errors_[j];
        for (unsigned device = 0; device < device_limit; ++device) {
            device_units[device][kind] += device_work_[j][device].units;
            job.device[device] = std::move(device_work_[j][device]);
            // A survivor can finish an older returned range after its own
            // newer ranges. Order these before looking up audited units.
            if (jobs_[j].audit_device_only && !jobs_[j].host)
                std::ranges::sort(job.device[device].ranges, {}, &Units::first);
        }
        host_seconds[kind] += job.host_lane_seconds;
        host_units[kind] += job.host_units;
    }
    // Compare the audited units before anything replaces a device result.
    std::array<std::array<bool, kind_count>, device_limit> withdrawn{};
    for (const auto& audit : audits_) {
        if (halted() || !audit.scored) continue;
        // Count an audit only where this device completed the range. An
        // uncompleted range can instead belong to a surviving adapter.
        const auto& ranges = report.jobs[audit.job].device[audit.device].ranges;
        const auto after = std::ranges::upper_bound(ranges, audit.unit, {}, &Units::first);
        if (after == ranges.begin()) continue;
        const auto& range = *std::prev(after);
        if (audit.unit - range.first >= range.count) continue;
        const auto kind = std::size_t(jobs_[audit.job].kind);
        auto& cost = knowledge_.device[audit.device][kind];
        ++report.audited;
        if (jobs_[audit.job].agrees(audit.unit, audit.slot)) {
            if (cost.audits_owed) --cost.audits_owed;
            continue;
        }
        ++report.disagreed;
        auto& health = ledger_.health[audit.device][kind];
        health.usable = false;
        health.status = "Matrix device results disagreed with the host reference.";
        withdrawn[audit.device][kind] = true;
    }
    for (unsigned j = 0; j < jobs_.size(); ++j)
        for (unsigned device = 0; device < device_limit; ++device) {
            if (!withdrawn[device][std::size_t(jobs_[j].kind)]) continue;
            for (const auto range : report.jobs[j].device[device].ranges)
                for (std::uint32_t unit = range.first; unit < range.first + range.count; ++unit)
                    report.repair.emplace_back(j, unit);
        }
    // Device tile timings describe score production. Choosing a sharing
    // policy also requires the host work that makes those scores usable.
    const double service_seconds = report.seconds + (finalize ? finalize(report) : 0.);
    const bool intact = !halted();
    if (intact)
        knowledge_.round_seconds = knowledge_.round_seconds > 0.
            ? .75 * knowledge_.round_seconds + .25 * report.seconds : report.seconds;
    bool devices_scored = false;
    for (unsigned device = 0; device < device_limit; ++device)
        for (std::size_t kind = 0; kind < kind_count; ++kind) devices_scored = devices_scored || device_units[device][kind];
    // A pause of the whole host says nothing about a device and is left
    // out of its gain. A device that slows the host lanes lengthens their
    // units instead, and those still finish one after another.
    const double paused = intact
        ? std::min(.9 * report.seconds, double(paused_nanoseconds_.load(std::memory_order_relaxed)) * 1e-9) : 0.;
    report.paused_seconds = paused;
    // A quota stops the lanes that were spending it. A stop that fell where
    // only a coordinating lane was at work shows in no host lane's units.
    // The kernel's count shows it, and such a round judges no device. The
    // limit keeps a host that is stopped in every round from hiding one.
    if (intact && throttles_before_ && ledger_.throttles) {
        const auto after = ledger_.throttles();
        report.quota_observed = after.has_value();
        report.throttled = after && *after != *throttles_before_;
    }
    report.unjudged = report.throttled && devices_scored && ledger_.unjudged_rounds < unjudged_round_limit;
    if (intact && devices_scored) ledger_.unjudged_rounds = report.unjudged ? ledger_.unjudged_rounds + 1 : 0;
    for (std::size_t kind = 0; kind < kind_count && intact; ++kind) {
        if (!host_units[kind]) continue;
        const double sample = host_seconds[kind] / double(host_units[kind]);
        knowledge_.host_unit_seconds[kind] = smallest_recent(knowledge_.host_unit_recent[kind], sample);
        // A calibration round can still contain a mandatory device job.
        // Learn a host baseline for optional kinds it ran entirely on the
        // host, even while a different kind was required on the device.
        const bool device_scored_kind = std::ranges::any_of(device_units,
            [kind](const auto& scored) { return scored[kind] != 0; });
        if (devices_scored && (!solo_ || device_scored_kind)) continue;
        // A round with fewer lanes than usual, as while a device
        // initializes, measures the same processor time for a unit.
        const double alone = sample * running_lanes() / lanes_;
        auto& solo = knowledge_.solo_unit_seconds[kind];
        if (solo_ && solo > 0. && !(paused > 0.) && !report.throttled)
            knowledge_.solo_interval = std::abs(alone - solo) <= .1 * solo
                ? std::min(solo_interval_limit, 2 * knowledge_.solo_interval) : solo_interval_minimum;
        solo = smallest_recent(knowledge_.solo_unit_recent[kind], alone);
    }
    const bool valid_results = intact && !report.disagreed &&
        std::ranges::none_of(report.jobs, &JobReport::failed);
    if (valid_results && (!devices_scored || solo_)) {
        knowledge_.rounds_since_solo = 0;
        knowledge_.device_share *= .75;
    } else if (valid_results) {
        ++knowledge_.rounds_since_solo;
        // Compare this round with the host lanes scoring all of it alone.
        double all = 0., shared = 0., units = 0., device = 0.;
        bool baseline = true;
        for (unsigned j = 0; j < jobs_.size(); ++j) {
            const auto kind = std::size_t(jobs_[j].kind);
            std::uint32_t scored = 0;
            for (const auto& work : report.jobs[j].device) scored += work.units;
            // Lane time for a unit if this round's lanes scored alone.
            const double each = knowledge_.solo_unit_seconds[kind] * lanes_ / running_lanes();
            baseline = baseline && (each > 0. || !jobs_[j].host);
            units += report.jobs[j].host_units + scored;
            device += scored;
            if (!jobs_[j].host) continue;
            all += (report.jobs[j].host_units + scored) * each;
            shared += scored * each;
        }
        const double share = baseline && all > 0. ? shared / all : (units > 0. ? device / units : 0.);
        knowledge_.device_share = .75 * knowledge_.device_share + .25 * share;
        bool sharing = false;
        // The total wall time of a mixed policy includes its mandatory
        // device jobs. The host baseline above contains only optional work.
        // Comparing the two would penalize a fast optional route for costs
        // shared by both policies. Keep per-tile learning in that case.
        const bool comparable = std::ranges::none_of(jobs_,
            [](const auto& job) { return !job.host && job.units; });
        if (comparable && baseline && all > 0. && service_seconds > 0.) {
            const double gain = all / lanes_ / (service_seconds - paused);
            for (unsigned d = 0; d < devices_; ++d)
                for (std::size_t kind = 0; kind < kind_count; ++kind)
                    sharing = sharing || (shared_[d][kind] && device_units[d][kind]);
            // Lanes that stand aside prepare nothing for the next group.
            // That preparation is work the receiver would otherwise do
            // later with every lane, so the round is credited with it.
            const double prepared = double(background_nanoseconds_.load(std::memory_order_relaxed)) * 1e-9 / lanes_;
            const auto net = [&](double seconds) { return std::max(.5 * seconds, seconds - prepared); };
            // The standing-aside share is judged by whole rounds as well,
            // because it decides how fast a quota is spent.
            if (sharing)
                learn_yield(report.unjudged ? 0. : all / lanes_ / net(service_seconds - paused), all / lanes_,
                            net(service_seconds), report.throttled || paused > 0.);
            for (unsigned d = 0; d < devices_ && !report.unjudged; ++d)
                for (std::size_t kind = 0; kind < kind_count; ++kind) {
                    if (!shared_[d][kind] || !device_units[d][kind]) continue;
                    auto& cost = knowledge_.device[d][kind];
                    const bool worthwhile = !(cost.gain > 0. && cost.gain < 1.);
                    cost.shared_round(gain, tried_[d][kind]);
                    if (cost.gain < 1.) {
                        // A trial that itself lost to the host, or a device
                        // that stopped repaying its sessions soon after a
                        // round it lost. A trial that gained while the
                        // average is still below one keeps its interval: one
                        // stall is then repaid by a few trials, not by ever
                        // fewer.
                        if ((tried_[d][kind] && gain < 1.) ||
                            (worthwhile && cost.steady_rounds < 2 * cost.probe_interval))
                            cost.probe_interval = std::min(probe_interval_limit, 2 * cost.probe_interval);
                        cost.steady_rounds = 0;
                    } else if (gain < 1.) {
                        // A stall that the rounds on record have repaid. The
                        // device keeps sharing, and its steady run ends.
                        cost.steady_rounds = 0;
                    } else {
                        cost.steady_rounds = std::min(cost.steady_rounds + 1, 4 * probe_interval_limit);
                        if (cost.steady_rounds >= cost.probe_interval && cost.probe_interval > probe_interval_minimum) {
                            cost.probe_interval /= 2;
                            cost.steady_rounds = 0;
                        }
                    }
                }
        }
        // A comparison whose device stopped sharing has nothing to show.
        // A round that the host scored alone to measure itself says nothing
        // about a share, and the comparison goes on after it.
        if (comparable && !sharing && !solo_ && (yield_testing_ || knowledge_.yield.bracket))
            learn_yield(0., 0., 0., false);
    }
    if (valid_results) ledger_.device_share = knowledge_.device_share;
    for (unsigned device = 0; device < devices_; ++device)
        for (std::size_t kind = 0; kind < kind_count; ++kind) {
            if (!eligible_[device][kind]) continue;
            auto& cost = knowledge_.device[device][kind];
            auto& health = ledger_.health[device][kind];
            if (!ran_[device][kind]) {
                ++cost.idle_rounds;
                cost.idle_seconds += report.seconds;
                if (health.rest) --health.rest;
            }
            const double host = knowledge_.host_unit_seconds[kind];
            if (cost.tile.known() && !cost.unresolved() && host > 0.)
                ledger_.advantage[device][kind] = host / cost.unit();
            if (explored_[device][kind])
                cost.probe_interval = device_units[device][kind] > probe_units
                    ? probe_interval_minimum : std::min(probe_interval_limit, 2 * cost.probe_interval);
        }
    ++knowledge_.rounds;
    report.completion_seconds = seconds(Clock::now() - started_);
    return report;
}

} // namespace datapump::matrix::detail::assignment
