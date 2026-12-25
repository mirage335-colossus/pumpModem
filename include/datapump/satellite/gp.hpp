#pragma once

#include "datapump/satellite/catalog.hpp"

#include <map>
#include <string>
#include <string_view>

namespace datapump::satellite {

// Parse the bounded AMSAT GP KVN subset used by the local updater. The parser
// accepts consecutive CCSDS OMM key/value records and retains only SGP4 data.
// Names and descriptive metadata are discarded.
std::map<int, Elements> parse_gp_kvn(std::string_view text);

// Produce one locally generated GP KVN record using OMM keywords for numeric
// GP data. The result ends in a newline and can be concatenated with records.
std::string gp_kvn(const GeneralPerturbations& elements);

} // namespace datapump::satellite
