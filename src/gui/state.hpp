#pragma once

#include "datapump/types.hpp"
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::gui {
// Names are comma-separated in the generation dialog. The keyfile codec
// validates printable UTF-8, uniqueness and its production format limits.
std::vector<std::string> key_entry_names(std::string_view text);
// Numbered labels identify named entries in the loaded keyfile.
// Labels are literal UTF-8. Native menu escaping belongs in the adapter.
std::vector<std::string> key_choice_labels(std::span<const std::string> names);
// An absolute, percent-encoded file URI for the native directory launcher.
// No command string is constructed and no keyfile content is exposed.
std::string folder_uri(const std::filesystem::path& directory);
std::string display_label(std::string_view text);
}
