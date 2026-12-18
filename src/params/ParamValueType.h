#pragma once

#include <algorithm>
#include <cmath>
#include <clap/ext/params.h>
#include <iomanip>
#include <ios>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "params/ValueMapping.h"
#include "utils/Utils.h"

namespace stfefane::params {

struct ParamValueType {
    ParamValueType(double min, double max, double defaultVal, std::string unit = std::string(), MappingType mapping = MappingType::Linear)
        : mMapping(mapping, min, max), mDefault(mMapping.normalize(defaultVal)), mUnit(std::move(unit)) {}
    virtual ~ParamValueType() = default;

    ValueMapping mMapping;
    double mDefault = 0.;
    std::string mUnit;
    uint32_t mFlags = CLAP_PARAM_IS_AUTOMATABLE;

    [[nodiscard]] virtual std::string toText(double value, bool unit = true) const {
        std::ostringstream os;
        os << std::fixed << std::setprecision(2) << denormalizedValue(value);
        if (unit) {
            os << mUnit;
        }
        return os.str();
    }

    // Nothing if the text can't be converted.
    [[nodiscard]] virtual std::optional<double> toValue(const std::string& text) const {
        if (const auto value = utils::stringToDouble(text)) {
            return normalizedValue(*value);
        }
        return std::nullopt;
    }

    [[nodiscard]] double denormalizedValue(double value) const {
        return mMapping.denormalize(value);
    }

    [[nodiscard]] double normalizedValue(double value) const {
        return mMapping.normalize(value);
    }
};

struct SteppedValueType : public ParamValueType {
    explicit SteppedValueType(std::vector<std::string>&& values, double defaultVal)
        : ParamValueType(0., static_cast<double>(values.size() - 1), defaultVal)
        , mValues(std::move(values)) {
        mDefault = defaultVal;
        mFlags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED;
    }

    [[nodiscard]] std::string toText(double value, bool unit) const override {
        // Round like the DSP does (a truncation would show step 0 for 0.9999).
        const auto rounded = std::lround(value);
        const auto index = static_cast<size_t>(rounded);
        if (rounded < 0 || index >= mValues.size()) {
            return "INVALID INDEX";
        }
        return mValues[index];
    }

    [[nodiscard]] std::optional<double> toValue(const std::string& text) const override {
        if (const auto it = std::ranges::find(mValues, text); it != mValues.end()) {
            const auto index = std::distance(mValues.begin(), it);
            return static_cast<double>(index);
        }
        return std::nullopt;
    }

    const std::vector<std::string> mValues;
};

struct BooleanValueType final : SteppedValueType {
    explicit BooleanValueType(bool defaultVal)
        : SteppedValueType({ "Off", "On" }, defaultVal) {}
};

}
