#include "PresetManager.h"

#include "disstortion.h"
#include "params/IParameterListener.h"
#include "utils/Logger.h"
#include "utils/Folders.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace stfefane::presets {

std::filesystem::path PresetManager::presetPath(std::string_view preset_name) {
    return utils::folders::PRESETS_DIR / std::string(preset_name).append(kExtension);
}

// Gets notified (on the main thread) of every parameter change, whatever its origin (UI, host, automation).
class PresetManager::ParamWatcher : public params::IParameterListener {
public:
    ParamWatcher(params::Parameter* param, PresetManager& manager) : IParameterListener(param), mManager(manager) {}
    void onParameterUpdated(double) override { mManager.onParameterChanged(); }
private:
    PresetManager& mManager;
};

PresetManager::PresetManager(Disstortion& d) : mDisstortion(d) {
    for (const auto& param: mDisstortion.getParameters().getParams()) {
        mParamWatchers.push_back(std::make_unique<ParamWatcher>(param.get(), *this));
    }
    mReferenceValues = defaultValues();
    refreshPresetList();
}

PresetManager::~PresetManager() = default;

nlohmann::json PresetManager::getCurrentState() const {
    nlohmann::json j;
    // Store all parameters in the JSON object
    j["state_version"] = kStateVersion;
    j["plugin_version"] = PROJECT_VERSION; // informative only
    // Keyed by clap_id (which must never change), so that parameters can be renamed safely.
    auto& params = j["parameters"];
    for (const auto& param: mDisstortion.getParameters().getParams()) {
        params[std::to_string(param->getInfo().id)] = param->getValue();
    }
    return j;
}

nlohmann::json PresetManager::getSessionState() const {
    auto j = getCurrentState();
    j["preset_name"] = mCurrentPreset;
    return j;
}

bool PresetManager::loadSessionState(const char* buffer) {
    try {
        const auto j = nlohmann::json::parse(buffer);
        LOG_DEBUG("param", "[stateLoad] -> {}", j.dump(4));
        const auto values = parseValues(j);
        if (!values) {
            return false;
        }
        applyValues(*values);

        // Restore the preset name. The reference values come from the preset file (if it still exists),
        // so that the "modified" state is the same as when the session was saved.
        std::string preset_name(kInitPreset);
        if (const auto it = j.find("preset_name"); it != j.end() && it->is_string()) {
            preset_name = it->get<std::string>();
        }
        Values reference;
        if (preset_name == kInitPreset) {
            reference = defaultValues();
        } else if (auto file_values = readPresetFile(preset_name)) {
            reference = std::move(*file_values);
        }
        // Otherwise the preset file is gone: no reference, the state shows as modified.
        setCurrentPreset(preset_name, std::move(reference));
        return true;
    } catch (std::exception& e) {
        LOG_ERROR("param", "Disstortion: Failed to load state -> {}", e.what());
        return false;
    }
}

std::optional<PresetManager::Values> PresetManager::parseValues(const nlohmann::json& j) const {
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

    Values values;
    for (const auto& param: mDisstortion.getParameters().getParams()) {
        const auto& info = param->getInfo();
        const auto key = keyed_by_id ? std::to_string(info.id) : std::string(info.name);
        // A parameter missing from the state (e.g. added in a later version) gets its default value.
        const auto it = stored.find(key);
        values.push_back((it != stored.end() && it->is_number()) ? it->get<double>() : info.default_value);
    }
    return values;
}

std::optional<PresetManager::Values> PresetManager::readPresetFile(std::string_view preset_name) const {
    const auto content = utils::folders::readFileContent(presetPath(preset_name));
    if (content.empty()) {
        LOG_ERROR("fs", "Could not read preset [{}]", preset_name);
        return std::nullopt;
    }
    try {
        return parseValues(nlohmann::json::parse(content));
    } catch (std::exception& e) {
        LOG_ERROR("fs", "Could not parse preset [{}] -> {}", preset_name, e.what());
        return std::nullopt;
    }
}

PresetManager::Values PresetManager::currentValues() const {
    Values values;
    for (const auto& param: mDisstortion.getParameters().getParams()) {
        values.push_back(param->getValue());
    }
    return values;
}

PresetManager::Values PresetManager::defaultValues() const {
    Values values;
    for (const auto& param: mDisstortion.getParameters().getParams()) {
        values.push_back(param->getInfo().default_value);
    }
    return values;
}

void PresetManager::applyValues(const Values& values) {
    // The parameters notify us one by one: only compute the modified state once everything is applied.
    mApplyingValues = true;
    const auto& params = mDisstortion.getParameters().getParams();
    for (size_t i = 0; i < params.size() && i < values.size(); ++i) {
        mDisstortion.setParameterFromMainThread(params[i]->getInfo().id, values[i]);
    }
    mDisstortion.endMainThreadParameterChanges();
    mApplyingValues = false;
}

void PresetManager::refreshPresetList() {
    auto preset_files = utils::folders::listDirectory(utils::folders::PRESETS_DIR);
    std::erase_if(preset_files, [](const auto& filename) {
        return std::filesystem::path(filename).extension() != kExtension;
    });
    std::ranges::for_each(preset_files, [](auto& filename) {
        filename = std::filesystem::path(filename).stem().string();
    });
    std::ranges::sort(preset_files);
    mPresetList = std::move(preset_files);
    LOG_INFO("fs", "Loaded preset list -> {}", utils::rangeValues(mPresetList));
}

bool PresetManager::isCurrentPresetAFile() const {
    return getCurrentPresetIndex().has_value();
}

bool PresetManager::presetExists(std::string_view preset_name) const {
    std::error_code ec;
    return std::filesystem::exists(presetPath(preset_name), ec);
}

std::optional<std::string> PresetManager::sanitizePresetName(std::string_view preset_name) {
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

std::optional<size_t> PresetManager::getCurrentPresetIndex() const {
    if (const auto found = std::ranges::find(mPresetList, mCurrentPreset); found != mPresetList.end()) {
        return found - mPresetList.begin();
    }
    return std::nullopt;
}

void PresetManager::setCurrentPreset(std::string_view preset_name, Values reference_values) {
    mCurrentPreset = preset_name;
    mReferenceValues = std::move(reference_values);
    mModified = false;
    updateModified();
    notifyListeners();
}

void PresetManager::onParameterChanged() {
    if (mApplyingValues) {
        return;
    }
    const bool was_modified = mModified;
    updateModified();
    if (mModified != was_modified) {
        notifyListeners();
    }
}

void PresetManager::updateModified() {
    const auto& params = mDisstortion.getParameters().getParams();
    if (mReferenceValues.size() != params.size()) {
        mModified = true;
        return;
    }
    mModified = false;
    for (size_t i = 0; i < params.size(); ++i) {
        if (std::abs(params[i]->getValue() - mReferenceValues[i]) > 1e-6) {
            mModified = true;
            return;
        }
    }
}

void PresetManager::resetPresetState() {
    const auto defaults = defaultValues();
    applyValues(defaults);
    setCurrentPreset(kInitPreset, defaults);
}

bool PresetManager::savePreset(std::string_view preset_name) {
    const auto sanitized = sanitizePresetName(preset_name);
    if (!sanitized) {
        LOG_ERROR("fs", "Invalid preset name [{}]", preset_name);
        return false;
    }
    LOG_INFO("fs", "Saving preset {}", *sanitized);
    if (!utils::folders::createDirectory(utils::folders::PRESETS_DIR)
        || !utils::folders::writeFileContent(presetPath(*sanitized), getCurrentState().dump(4))) {
        LOG_ERROR("fs", "Could not save preset [{}]", *sanitized);
        return false;
    }
    refreshPresetList();
    setCurrentPreset(*sanitized, currentValues());
    return true;
}

bool PresetManager::loadPreset(std::string_view preset_name) {
    auto values = readPresetFile(preset_name);
    if (!values) {
        LOG_ERROR("fs", "Could not load preset [{}]", preset_name);
        return false;
    }
    applyValues(*values);
    // Reference = the values as stored by the parameters (stepped values are rounded).
    setCurrentPreset(preset_name, currentValues());
    return true;
}

void PresetManager::loadPreset(PresetLoad load) {
    refreshPresetList();
    const auto nb_presets = mPresetList.size();
    if (nb_presets == 0) {
        return;
    }
    size_t new_index = load == PresetLoad::eNext ? 0 : nb_presets - 1;
    if (const auto current_index = getCurrentPresetIndex()) {
        // Adding nb_presets before subtracting keeps everything unsigned and wraps from the first to the last preset.
        new_index = load == PresetLoad::eNext ? (*current_index + 1) % nb_presets
                                              : (*current_index + nb_presets - 1) % nb_presets;
    }
    // Otherwise (init state, or the current preset file is gone): next goes to the first one, prev to the last one.
    loadPreset(mPresetList[new_index]);
}

bool PresetManager::deletePreset(std::string_view preset_name) {
    if (!utils::folders::removeFile(presetPath(preset_name))) {
        return false;
    }
    refreshPresetList();
    if (preset_name == mCurrentPreset) {
        // The values are kept but they're not saved anywhere anymore.
        setCurrentPreset(mCurrentPreset, {});
    }
    return true;
}

void PresetManager::addListener(Listener* listener) {
    if (std::ranges::find(mListeners, listener) == mListeners.end()) {
        mListeners.push_back(listener);
    }
}

void PresetManager::removeListener(Listener* listener) {
    std::erase(mListeners, listener);
}

void PresetManager::notifyListeners() {
    for (auto* listener: mListeners) {
        listener->currentPresetChanged(mCurrentPreset, mModified);
    }
}

} // namespace stfefane::presets
