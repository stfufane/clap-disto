// Unit tests for the logic that doesn't need a host: parameter mappings and the preset format.
// Run with ctest, or directly: ./disstortion_tests (returns the number of failures).

#include "dsp/Shapers.h"
#include "dsp/TubeScreamer.h"
#include "params/Parameters.h"
#include "presets/PresetFormat.h"
#include "utils/Utils.h"

#include <cmath>
#include <iostream>

using namespace stfefane;

namespace {

int gFailures = 0;

#define CHECK(condition)                                                                   \
    do {                                                                                   \
        if (!(condition)) {                                                                \
            ++gFailures;                                                                   \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #condition "\n"; \
        }                                                                                  \
    } while (false)

bool approxEqual(double a, double b, double tolerance = 1e-9) {
    return std::abs(a - b) <= tolerance;
}

void testStringToDouble() {
    CHECK(utils::stringToDouble("12") == 12.);
    CHECK(utils::stringToDouble(" 12 dB") == 12.);
    CHECK(utils::stringToDouble("+3") == 3.);
    CHECK(utils::stringToDouble("-1.5") == -1.5);
    CHECK(!utils::stringToDouble("abc"));
    CHECK(!utils::stringToDouble(""));
    CHECK(!utils::stringToDouble("   "));
}

void testValueMapping() {
    using params::MappingType;
    using params::ValueMapping;
    for (const auto& mapping : {ValueMapping(MappingType::Linear, -24., 6.), ValueMapping(MappingType::Logarithmic, 20., 20000.),
                                ValueMapping(MappingType::BipolarSCurve, -.5, .5)}) {
        for (double t = 0.; t <= 1.; t += .05) {
            CHECK(approxEqual(mapping.normalize(mapping.denormalize(t)), t, 1e-6));
        }
        // Out of range values are clamped
        CHECK(mapping.normalize(mapping.getMin() - 1000.) == 0.);
        CHECK(mapping.normalize(mapping.getMax() + 1000.) == 1.);
        CHECK(approxEqual(mapping.denormalize(2.), mapping.getMax()));
    }
    // Log mapping: the geometric middle is at the middle of the course
    const ValueMapping log_mapping(MappingType::Logarithmic, 20., 20000.);
    CHECK(approxEqual(log_mapping.denormalize(.5), std::sqrt(20. * 20000.), 1e-6));
    CHECK(log_mapping.normalize(0.) == 0.);
    // Bipolar: the center is at 0
    CHECK(approxEqual(ValueMapping(MappingType::BipolarSCurve, -.5, .5).denormalize(.5), 0.));
}

void testParameters() {
    const params::Parameters parameters;
    CHECK(parameters.getParamById(9999) == nullptr);

    auto* filter_type = parameters.getParamById(params::ePreFilterType);
    CHECK(filter_type != nullptr);
    if (filter_type) {
        const auto& type = filter_type->getValueType();
        CHECK(type.toValue("HighPass") == 1.);
        CHECK(!type.toValue("Nope"));
        CHECK(type.toText(.9999, false) == "HighPass"); // rounded, not truncated
        // Out of range values are clamped (stepped values are used as indices by the DSP)
        filter_type->setValue(99.);
        CHECK(filter_type->getValue() == filter_type->getInfo().max_value);
        filter_type->setValue(-3.);
        CHECK(filter_type->getValue() == 0.);
    }

    auto* mix = parameters.getParamById(params::eMix);
    CHECK(mix != nullptr);
    if (mix) {
        CHECK(approxEqual(*mix->getValueType().toValue("25"), .25));
        CHECK(!mix->getValueType().toValue("abc"));
        mix->setValue(1.5);
        CHECK(mix->getValue() == 1.);
    }
}

void testPresetFormat() {
    const params::Parameters parameters;
    const auto& params = parameters.getParams();
    for (size_t i = 0; i < params.size(); ++i) {
        params[i]->setValue(params[i]->isStepped() ? 1. : .1 + .05 * static_cast<double>(i));
    }

    // Round trip
    const auto state = presets::serializeParameters(parameters);
    CHECK(state["state_version"] == presets::kStateVersion);
    const auto values = presets::parseParameterValues(state, parameters);
    CHECK(values && values->size() == params.size());
    if (values) {
        for (size_t i = 0; i < params.size(); ++i) {
            CHECK(approxEqual((*values)[i], params[i]->getValue()));
        }
    }

    // A missing or invalid value gets the default value
    auto partial = state;
    partial["parameters"].erase(std::to_string(params::eDrive));
    partial["parameters"][std::to_string(params::eMix)] = "not a number";
    if (const auto partial_values = presets::parseParameterValues(partial, parameters)) {
        for (size_t i = 0; i < params.size(); ++i) {
            const auto id = params[i]->getInfo().id;
            if (id == params::eDrive || id == params::eMix) {
                CHECK((*partial_values)[i] == params[i]->getInfo().default_value);
            }
        }
    } else {
        CHECK(false);
    }

    // States from a newer version are refused
    auto newer = state;
    newer["state_version"] = presets::kStateVersion + 1;
    CHECK(!presets::parseParameterValues(newer, parameters));

    // Development files from before v1: keyed by parameter name, no integer version
    nlohmann::json legacy;
    legacy["state_version"] = "0.1.0";
    legacy["Mix"] = .75;
    if (const auto legacy_values = presets::parseParameterValues(legacy, parameters)) {
        for (size_t i = 0; i < params.size(); ++i) {
            if (params[i]->getInfo().id == params::eMix) {
                CHECK((*legacy_values)[i] == .75);
            }
        }
    } else {
        CHECK(false);
    }
}

// usesAsymmetry() drives the UI (the asymmetry knob is dimmed): it must match what the curves really do.
void testUsesAsymmetry() {
    using dsp::DistortionType;
    const auto asymmetry_changes_output = [](DistortionType type) {
        if (type == DistortionType::TUBE_SCREAMER) {
            // Stateful: MultiDisto applies the asymmetry through TubeScreamer::setAsymmetry
            const auto render = [](double asym) {
                dsp::TubeScreamer ts;
                ts.setSampleRates(48000., 192000.);
                ts.setDrive(.5);
                ts.setAsymmetry(asym);
                double sum = 0.;
                for (int i = 0; i < 2000; ++i) {
                    sum += ts.processClipping(.5 * std::sin(i * .05));
                }
                return sum;
            };
            return !approxEqual(render(0.), render(.4), 1e-6);
        }
        // The bitcrusher is processed by MultiDisto and doesn't take the asymmetry: shape() returns the input.
        for (const double x : {-.8, -.3, .2, .7}) {
            if (!approxEqual(dsp::shapers::shape(type, x, 4., 0.), dsp::shapers::shape(type, x, 4., .4), 1e-9)) {
                return true;
            }
        }
        return false;
    };
    for (int t = 0; t <= static_cast<int>(DistortionType::FUZZ_FACE); ++t) {
        const auto type = static_cast<DistortionType>(t);
        if (dsp::usesAsymmetry(type) != asymmetry_changes_output(type)) {
            ++gFailures;
            std::cerr << "usesAsymmetry() is wrong for drive type " << t << "\n";
        }
    }
}

void testSanitizePresetName() {
    CHECK(presets::sanitizePresetName("My Preset") == "My Preset");
    CHECK(presets::sanitizePresetName("  ../evil/name.  ") == "evilname");
    CHECK(presets::sanitizePresetName("a:b*c?") == "abc");
    CHECK(!presets::sanitizePresetName(""));
    CHECK(!presets::sanitizePresetName("..."));
    CHECK(!presets::sanitizePresetName("INIT"));
    CHECK(!presets::sanitizePresetName("nul"));
    CHECK(presets::sanitizePresetName(std::string(100, 'a'))->size() == 64);
}

} // namespace

int main() {
    testStringToDouble();
    testValueMapping();
    testParameters();
    testPresetFormat();
    testUsesAsymmetry();
    testSanitizePresetName();
    std::cout << (gFailures == 0 ? "All tests passed\n" : std::to_string(gFailures) + " failure(s)\n");
    return gFailures;
}
