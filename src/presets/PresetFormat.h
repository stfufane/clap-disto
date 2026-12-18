#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace stfefane::params {
class Parameters;
}

// The preset/state format, independent of the plugin instance so that it can be tested on its own.
namespace stfefane::presets {

// Bump it only when the state format or the meaning of stored values changes, and add the migration
// from the previous version in parseParameterValues().
constexpr int kStateVersion = 1;

// Parameter values ordered like Parameters::getParams().
using ParameterValues = std::vector<double>;

// The current values of the parameters, keyed by clap_id, with the format version.
[[nodiscard]] nlohmann::json serializeParameters(const params::Parameters& parameters);

// The values stored in a state/preset. A parameter missing from it gets its default value.
// Nothing if the state was saved by a newer (unsupported) version.
[[nodiscard]] std::optional<ParameterValues> parseParameterValues(const nlohmann::json& j, const params::Parameters& parameters);

// A name usable as a file name (forbidden characters removed, trimmed), or nothing if there's no usable name left.
[[nodiscard]] std::optional<std::string> sanitizePresetName(std::string_view preset_name);

} // namespace stfefane::presets
