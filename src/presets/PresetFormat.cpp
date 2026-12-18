#include "PresetFormat.h"

#include "params/Parameters.h"
#include "utils/Logger.h"

#include <algorithm>
#include <cctype>
#include <iterator>

namespace stfefane::presets {

nlohmann::json serializeParameters(const params::Parameters& parameters) {
    nlohmann::json j;
    // Store all parameters in the JSON object
    j["state_version"] = kStateVersion;
    j["plugin_version"] = PROJECT_VERSION; // informative only
    // Keyed by clap_id (which must never change), so that parameters can be renamed safely.
    auto& params = j["parameters"];
    for (const auto& param: parameters.getParams()) {
        params[std::to_string(param->getInfo().id)] = param->getValue();
    }
    return j;
}

std::optional<ParameterValues> parseParameterValues(const nlohmann::json& j, const params::Parameters& parameters) {
    // Development files saved before v1 have no integer state_version (version 0).
    const auto version_it = j.find("state_version");
    const int version = (version_it != j.end() && version_it->is_number_integer()) ? version_it->get<int>() : 0;
    if (version > kStateVersion) {
        // Saved by a newer version of the plugin: its parameters may not mean the same thing anymore.
        LOG_ERROR("param", "State version {} is newer than the supported one ({})", version, kStateVersion);
        return std::nullopt;
    }
    // Migrations between versions go here when they are needed, e.g. if (version < 2) { ... }

    // Pre-v1 development files stored the values keyed by parameter name, at the root of the object.
    const bool keyed_by_id = j.contains("parameters") && j["parameters"].is_object();
    const auto& stored = keyed_by_id ? j["parameters"] : j;

    ParameterValues values;
    for (const auto& param: parameters.getParams()) {
        const auto& info = param->getInfo();
        const auto key = keyed_by_id ? std::to_string(info.id) : std::string(info.name);
        // A parameter missing from the state (e.g. added in a later version) gets its default value.
        const auto it = stored.find(key);
        values.push_back((it != stored.end() && it->is_number()) ? it->get<double>() : info.default_value);
    }
    return values;
}

std::optional<std::string> sanitizePresetName(std::string_view preset_name) {
    static constexpr std::string_view kForbidden = R"(/\:*?"<>|)";
    static constexpr size_t kMaxLength = 64;

    std::string name;
    for (const char c: preset_name) {
        const auto uc = static_cast<unsigned char>(c);
        if (uc < 0x20 || uc == 0x7f || kForbidden.find(c) != std::string_view::npos) {
            continue;
        }
        name += c;
    }
    if (name.size() > kMaxLength) {
        // Don't cut an UTF-8 character in the middle.
        size_t end = kMaxLength;
        while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) {
            --end;
        }
        name.resize(end);
    }
    // No leading dot (hidden file), no leading/trailing space, no trailing dot (refused by Windows).
    const auto first = name.find_first_not_of(" .");
    if (first == std::string::npos) {
        return std::nullopt;
    }
    name.erase(0, first);
    name.erase(name.find_last_not_of(" .") + 1);

    std::string lower = name;
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // "init" is the name shown for the default state, and the others are reserved by Windows.
    static constexpr std::string_view kReserved[] = {
        "init", "con", "prn", "aux", "nul",
        "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
        "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
    };
    if (std::ranges::find(kReserved, lower) != std::end(kReserved)) {
        return std::nullopt;
    }
    return name;
}

} // namespace stfefane::presets
