// The standalone updater replaces only the validated initializer data.
// See docs/matrix-satellite.md for the publication sources.
#include "datapump/satellite/catalog.hpp"

namespace datapump::satellite {
std::map<int, Elements> builtin_elements() {
    return {
#include "elements.inc"
    };
}
} // namespace datapump::satellite
