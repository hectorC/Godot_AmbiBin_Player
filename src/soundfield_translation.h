#pragma once

#include "ambisonic_decoder.h"

namespace ambi {

inline constexpr auto max_ambisonic_channels = channel_count(max_order);

struct SoundfieldMatrix {
    bool identity = true;
    // Active coefficients are contiguous in row-major order for the WAV's order.
    std::array<float, max_ambisonic_channels * max_ambisonic_channels> coefficients{};
};

// Focus toward the scene centre, in Godot world axes, with a strength from 0 to 1.
// Call on the scene thread. The matrix maps ACN/SN3D to ACN/SN3D at the same order.
[[nodiscard]] SoundfieldMatrix make_soundfield_translation(int order, const std::array<double, 3>& direction,
                                                          float strength);

// Move the listening position relative to the unit sampling sphere. The offset
// points from the listener toward the sphere centre, in Godot world axes.
[[nodiscard]] SoundfieldMatrix make_perspective_translation(int order, const std::array<double, 3>& toward_centre);

// Audio-thread operation on preallocated planar blocks. Identity aliases the input.
[[nodiscard]] const float* translate_soundfield(const SoundfieldMatrix& matrix, std::size_t channels,
                                                std::size_t frames, const float* input, float* output) noexcept;

} // namespace ambi
