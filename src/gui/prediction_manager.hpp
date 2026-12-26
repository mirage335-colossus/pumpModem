#pragma once

#include "datapump/satellite/prediction_review.hpp"

namespace datapump::tunnel { class Mission; }
namespace datapump::gui {
struct PredictionReport {
    std::string table, status, receipt;
};
PredictionReport manage_predictions(satellite::PredictionDraft editor, satellite::PredictionDraft legacy,
                                    tunnel::Mission*, satellite::ObservationExchange&, double utc, bool save);
} // namespace datapump::gui
