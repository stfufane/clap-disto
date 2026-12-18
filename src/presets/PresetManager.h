#pragma once

#include <nlohmann/json.hpp>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace stfefane {
class Disstortion;
}

namespace stfefane::presets {

enum class PresetLoad {
    ePrev,
    eNext
};

using std::literals::operator ""sv;

// [main-thread] Everything here must be called from the main thread.
class PresetManager {
public:
    explicit PresetManager(Disstortion& d);
    ~PresetManager();

    class Listener {
    public:
        Listener() = delete;
        explicit Listener(PresetManager& manager) : mPresetManager(manager) {
            mPresetManager.addListener(this);
        }
        virtual ~Listener() {
            mPresetManager.removeListener(this);
        }
        // Called when the current preset, or its modified state, changes.
        virtual void currentPresetChanged(const std::string& preset_name, bool modified) = 0;
    protected:
        PresetManager& mPresetManager;
    };

    // Content of a preset file: the parameter values.
    [[nodiscard]] nlohmann::json getCurrentState() const;
    // Content of the host state: the parameter values and the current preset.
    [[nodiscard]] nlohmann::json getSessionState() const;
    bool loadSessionState(const char* buffer);

    // Rescans the presets folder (files can be added or removed outside the plugin).
    void refreshPresetList();
    [[nodiscard]] const std::vector<std::string>& getPresetList() const { return mPresetList; }
    [[nodiscard]] const std::string& getCurrentPreset() const { return mCurrentPreset; }
    [[nodiscard]] bool isModified() const { return mModified; }
    // True when the current preset is a file of the presets folder (it can be saved or deleted).
    [[nodiscard]] bool isCurrentPresetAFile() const;
    [[nodiscard]] bool presetExists(std::string_view preset_name) const;

    // Returns a name usable as a file name (forbidden characters removed, trimmed), or nothing if there's no usable name left.
    [[nodiscard]] static std::optional<std::string> sanitizePresetName(std::string_view preset_name);

    void resetPresetState();
    // Overwrites the preset if it already exists: ask the user before.
    bool savePreset(std::string_view preset_name);
    bool loadPreset(std::string_view preset_name);
    void loadPreset(PresetLoad load);
    bool deletePreset(std::string_view preset_name);

    void addListener(Listener* listener);
    void removeListener(Listener* listener);

private:
    // Bump it only when the state format or the meaning of stored values changes, and add the migration
    // from the previous version in parseValues().
    static constexpr int kStateVersion = 1;
    static constexpr auto kInitPreset = "init"sv;
    static constexpr auto kExtension = ".diss"sv;

    class ParamWatcher;

    [[nodiscard]] static std::filesystem::path presetPath(std::string_view preset_name);

    // Values ordered like Parameters::getParams().
    using Values = std::vector<double>;
    [[nodiscard]] std::optional<Values> parseValues(const nlohmann::json& j) const;
    [[nodiscard]] std::optional<Values> readPresetFile(std::string_view preset_name) const;
    [[nodiscard]] Values currentValues() const;
    [[nodiscard]] Values defaultValues() const;
    void applyValues(const Values& values);

    [[nodiscard]] std::optional<size_t> getCurrentPresetIndex() const;
    // The reference values are the ones of the current preset as loaded/saved, to know if it has been modified.
    void setCurrentPreset(std::string_view preset_name, Values reference_values);
    void onParameterChanged();
    void updateModified();
    void notifyListeners();

    Disstortion& mDisstortion;

    std::vector<Listener*> mListeners;
    std::vector<std::unique_ptr<ParamWatcher>> mParamWatchers;

    std::vector<std::string> mPresetList;
    std::string mCurrentPreset { kInitPreset };
    Values mReferenceValues;
    bool mModified = false;
    bool mApplyingValues = false;
};

}
