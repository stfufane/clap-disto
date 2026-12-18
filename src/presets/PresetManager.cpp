#include "PresetManager.h"

#include "disstortion.h"
#include "utils/Logger.h"
#include "utils/Folders.h"

namespace stfefane::presets {

PresetManager::PresetManager(Disstortion& d) : mDisstortion(d) {
    initPresetList();
}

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

bool PresetManager::loadStateFromBuffer(const char* buffer) const {
    try {
        nlohmann::json j = nlohmann::json::parse(buffer);
        LOG_DEBUG("param", "[stateLoad] -> {}", j.dump(4));

        // Development files saved before v1 have no integer state_version (version 0).
        const auto version_it = j.find("state_version");
        const int version = (version_it != j.end() && version_it->is_number_integer()) ? version_it->get<int>() : 0;
        if (version > kStateVersion) {
            // Saved by a newer version of the plugin: its parameters may not mean the same thing anymore.
            LOG_ERROR("param", "State version {} is newer than the supported one ({})", version, kStateVersion);
            return false;
        }
        // Migrations between versions go here when they are needed, e.g. if (version < 2) { ... }

        // Pre-v1 development files stored the values keyed by parameter name, at the root of the object.
        const bool keyed_by_id = j.contains("parameters") && j["parameters"].is_object();
        const auto& values = keyed_by_id ? j["parameters"] : j;

        for (const auto& param: mDisstortion.getParameters().getParams()) {
            const auto& info = param->getInfo();
            const auto key = keyed_by_id ? std::to_string(info.id) : std::string(info.name);
            // A parameter missing from the state (e.g. added in a later version) gets its default value.
            const auto it = values.find(key);
            const double value = (it != values.end() && it->is_number()) ? it->get<double>() : info.default_value;
            mDisstortion.setParameterFromMainThread(info.id, value);
        }
        mDisstortion.endMainThreadParameterChanges();
        return true;
    } catch (std::exception& e) {
        LOG_ERROR("param", "Disstortion: Failed to load state -> {}", e.what());
        return false;
    }
}

void PresetManager::initPresetList() {
    auto preset_files = utils::folders::listDirectory(utils::folders::PRESETS_DIR);
    preset_files.erase(std::ranges::remove_if(preset_files, [](const auto& filename) {
            return std::filesystem::path(filename).extension() != kExtension;
        }).begin(), preset_files.end());
    std::ranges::for_each(preset_files, [](auto& filename) {
        filename = std::filesystem::path(filename).stem().string();
    });
    std::ranges::sort(preset_files);
    mPresetList = std::move(preset_files);
    LOG_INFO("fs", "Loaded preset list -> {}", utils::rangeValues(mPresetList));
}

std::optional<size_t> PresetManager::getCurrentPresetIndex() const {
    if (const auto found = std::ranges::find(mPresetList, mCurrentPreset); found != mPresetList.end()) {
        return found - mPresetList.begin();
    }
    LOG_WARN("fs", "Could not find index of current preset -> {}", mCurrentPreset);
    return std::nullopt;
}

void PresetManager::loadPresetIndex(size_t preset_index) {
    if (preset_index >= mPresetList.size()) {
        LOG_WARN("fs", "No preset at index {}", preset_index);
        return;
    }
    const auto& preset_name = mPresetList[preset_index];
    loadPreset(preset_name);
}

void PresetManager::setCurrentPreset(std::string_view preset_name) {
    mCurrentPreset = preset_name;
    notifyListeners();
}

void PresetManager::resetPresetState() {
    for (const auto& param: mDisstortion.getParameters().getParams()) {
        mDisstortion.setParameterFromMainThread(param->getInfo().id, param->getInfo().default_value);
    }
    mDisstortion.endMainThreadParameterChanges();
    setCurrentPreset(kInitPreset);
}

void PresetManager::savePreset(std::string_view preset_name) {
    LOG_INFO("fs", "Loading preset {}", preset_name);
    const auto state = getCurrentState();
    // TODO: sanitize preset_name + ensure file does not already exist.
    if (utils::folders::writeFileContent(utils::folders::PRESETS_DIR / std::string(preset_name).append(kExtension), state.dump())) {
        initPresetList();
        setCurrentPreset(preset_name);
    }
}

void PresetManager::loadPreset(std::string_view preset_name) {
    const auto preset_path = utils::folders::PRESETS_DIR / std::string(preset_name).append(kExtension);
    const auto json_state = utils::folders::readFileContent(preset_path);
    if (!loadStateFromBuffer(json_state.data())) {
        LOG_ERROR("fs", "Could not load preset [{}]", preset_name);
        return;
    }
    setCurrentPreset(preset_name);
}

void PresetManager::loadPreset(PresetLoad load) {
    const auto current_preset_index = getCurrentPresetIndex();
    if (!current_preset_index) {
        return;
    }
    const auto nb_presets = mPresetList.size();
    if (nb_presets == 0) {
        return;
    }
    // Adding nb_presets before subtracting keeps everything unsigned and wraps from the first to the last preset.
    const auto new_index = load == PresetLoad::eNext ? (*current_preset_index + 1) % nb_presets
                                                     : (*current_preset_index + nb_presets - 1) % nb_presets;
    loadPresetIndex(new_index);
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
        listener->currentPresetChanged(mCurrentPreset);
    }
}

} // namespace stfefane::presets