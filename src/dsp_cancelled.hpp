#pragma once

#include "datapump/types.hpp"

namespace datapump {

// Throw only at an explicit DSP stop-token check. The capture owner
// can then distinguish cooperative worker exit from a concurrent fault
// without interpreting diagnostic text. Other callers still catch Error.
class DspCancelled final : public Error {
public:
    using Error::Error;
};

} // namespace datapump
