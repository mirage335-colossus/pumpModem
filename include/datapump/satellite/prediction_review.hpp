#pragma once

#include "datapump/satellite/storage.hpp"

namespace datapump::satellite {

// Presentation of a stopped receiver's live learning. Counts and UTCs are
// diagnostic only. Never use them to authorize or construct a correction.
struct PredictionEvidence {
    unsigned samples=0, passes=0;
    double validated_utc=0;
    bool pending_samples=false, pending_phase=false, pending_orbit=false, pending_withdrawal=false;
};
using PredictionReview=std::map<int,PredictionEvidence>;

class ObservationExchange;

// Borrowed only during a synchronous review/save on the stopped management
// page. A receiver without an applied live station contributes no draft.
struct PredictionDraft {
    Predictions* current=nullptr;
    Predictions* baseline=nullptr;
    std::chrono::steady_clock::time_point chosen{};
    bool blocked=false;
};

struct PredictionPlan {
    Predictions accepted;
    PredictionReview direct;
    bool station=false, imports=false, deferred=false;
};

// Publication belongs to the shared editor. Both radios may have independent
// direct samples for the same parent. Keep a single writer for that history.
PredictionPlan plan_predictions(const Predictions& disk, PredictionDraft editor,
                                PredictionDraft legacy, const ObservationExchange&, double utc);
bool commit_predictions(const std::filesystem::path&, const PredictionPlan&, Predictions disk,
                        PredictionDraft editor, PredictionDraft legacy, ObservationExchange&, double utc);

} // namespace datapump::satellite
