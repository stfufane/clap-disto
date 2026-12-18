#pragma once

#include "Parameter.h"

#include <clap/id.h>
#include <vector>
#include <unordered_map>

namespace stfefane::params {

// Parameter ids are stored by hosts (automation, mappings) and in presets: they must NEVER change.
// - Each id is explicit and assigned once: the order of this list doesn't matter.
// - New parameter: take the next free id.
// - Removed parameter: comment its id out as retired and never reuse it.
// - A parameter whose range or meaning changes should get a new id (or a migration, see PresetManager).
// The display order in the host is the order of the addParameter() calls in Parameters.cpp.
enum param_ids : clap_id {
    eDrive          = 0,
    eDriveType      = 1,
    eInGain         = 2,
    eOutGain        = 3,
    ePreFilterOn    = 4,
    ePreFilterType  = 5,
    ePreFilterFreq  = 6,
    ePreFilterQ     = 7,
    ePreFilterGain  = 8,
    ePostFilterOn   = 9,
    ePostFilterType = 10,
    ePostFilterFreq = 11,
    ePostFilterQ    = 12,
    ePostFilterGain = 13,
    eAsymmetry      = 14,
    eMix            = 15,
    eAutoGain       = 16,
    // Next free id: 17
};

class Parameters {
public:
    Parameters();

    void addParameter(clap_id id, const std::string& name, std::unique_ptr<ParamValueType> value_type);

    [[nodiscard]] size_t count() const noexcept { return mParameters.size(); }

    [[nodiscard]] bool isValidParamId(const clap_id param_id) const noexcept { return mIdToParameter.contains(param_id); }
    [[nodiscard]] double getParamValue(const clap_id param_id) const { return mIdToParameter.at(param_id)->getValue(); }
    [[nodiscard]] const ParamValueType& getParamValueType(const clap_id param_id) const { return mIdToParameter.at(param_id)->getValueType(); }

    [[nodiscard]] Parameter* getParamById(clap_id id) const noexcept;
    [[nodiscard]] Parameter* getParamByIndex(size_t index) const noexcept;

    [[nodiscard]] const std::vector<std::unique_ptr<Parameter>>& getParams() const { return mParameters; }

private:
    std::vector<std::unique_ptr<Parameter>> mParameters;
    std::unordered_map<clap_id, Parameter*> mIdToParameter;
};

} // namespace stfefane::params