#pragma once

namespace datapump::satellite {

// Fixed-dial preference. Tracked satellite data always uses wide IF.
// The radio owner resolves this before configuring either end of a capture.
enum class ReceivePath { automatic, wide_if };

} // namespace datapump::satellite
