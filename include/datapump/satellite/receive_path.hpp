#pragma once

namespace datapump::satellite {

// Fixed-dial preference for Legacy and Matrix, also used by Fast when
// borrowing Legacy satellite tuning. Legacy and Matrix track with wide IF.
// The radio owner resolves this before configuring either end of a capture.
enum class ReceivePath { automatic, wide_if };

} // namespace datapump::satellite
