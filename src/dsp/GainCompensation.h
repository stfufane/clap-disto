#pragma once

#include "Shapers.h"

#include <array>

namespace stfefane::dsp {

/**
 * Auto gain: for each distortion type and drive amount, the gain that brings the output back to the
 * level of the input.
 *
 * It is measured once (not computed analytically): a reference sine (-12 dBFS peak) goes through each
 * curve for a range of drive values and the RMS levels are compared. The audio thread only interpolates
 * in the table. The bitcrusher keeps the level of the signal so it isn't compensated.
 */
class GainCompensation {
public:
    // The table is built on first use: call it once from the main thread before processing.
    static const GainCompensation& get();

    // Linear gain to apply on the wet signal
    [[nodiscard]] double gain(DistortionType type, double drive_db) const;

private:
    GainCompensation();

    static constexpr double kStepDb = 0.5;
    static constexpr int kNbPoints = static_cast<int>(kMaxDriveDb / kStepDb) + 1;
    static constexpr int kNbTypes = static_cast<int>(DistortionType::FUZZ_FACE) + 1;

    std::array<std::array<double, kNbPoints>, kNbTypes> mTable{};
};

} // namespace stfefane::dsp
