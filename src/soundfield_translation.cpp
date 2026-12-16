#include "soundfield_translation.h"

#ifdef _WIN32
#define NOMINMAX
#endif
#include <saf.h>
#if defined(SAF_USE_OPEN_BLAS_AND_LAPACKE)
#include <cblas.h>
#elif defined(SAF_USE_APPLE_ACCELERATE_LP64)
#include <Accelerate/Accelerate.h>
#endif

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace ambi {
namespace {

constexpr auto directions = std::size(__Tdesign_degree_21_dirs_deg);
constexpr double radians = std::numbers::pi / 180.0;

std::array<float, 2> spherical_angles(const std::array<double, 3>& direction)
{
    const auto [x, y, z] = direction;
    return {static_cast<float>(std::atan2(y, x) / radians),
            static_cast<float>(std::atan2(z, std::hypot(x, y)) / radians)};
}

struct Sphere {
    std::array<std::array<double, 3>, directions> points{};
    std::array<float, max_ambisonic_channels> to_n3d{};
    std::array<float, max_ambisonic_channels * directions> projection{};

    Sphere()
    {
        std::array<float, directions * 2> angles{};
        for (std::size_t i = 0; i < directions; ++i) {
            const auto* direction = __Tdesign_degree_21_dirs_deg[i];
            const double azimuth = direction[0] * radians;
            const double elevation = direction[1] * radians;
            const double horizontal = std::cos(elevation);
            points[i] = {horizontal * std::cos(azimuth), horizontal * std::sin(azimuth), std::sin(elevation)};
            angles[2 * i] = direction[0];
            angles[2 * i + 1] = direction[1];
        }
        getRSH(max_order, angles.data(), static_cast<int>(directions), projection.data());
        for (int degree = 0; degree <= max_order; ++degree) {
            const auto scale = std::sqrt(static_cast<float>(2 * degree + 1));
            for (int channel = degree * degree; channel < (degree + 1) * (degree + 1); ++channel) {
                to_n3d[channel] = scale;
                auto* row = projection.data() + channel * directions;
                for (auto& value : std::span(row, directions)) {
                    value *= scale / static_cast<float>(directions);
                }
            }
        }
    }
};

const Sphere& sampling_sphere()
{
    static const Sphere sphere;
    return sphere;
}

using GridHarmonics = std::array<float, max_ambisonic_channels * directions>;

SoundfieldMatrix reproject_soundfield(int order, const GridHarmonics& warped, const Sphere& sphere)
{
    const auto channels = static_cast<int>(channel_count(order));
    SoundfieldMatrix result;
    result.identity = false;
    // Project onto the spherical grid, move its directions, then re-encode.
    // The two basis matrices account for SAF's N3D and our input/output SN3D.
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasTrans, channels, channels, static_cast<int>(directions),
                1.0f, warped.data(), static_cast<int>(directions), sphere.projection.data(),
                static_cast<int>(directions), 0.0f, result.coefficients.data(), channels);
    return result;
}

} // namespace

SoundfieldMatrix make_soundfield_translation(int order, const std::array<double, 3>& direction, float strength)
{
    if (order < min_order || order > max_order || !std::isfinite(strength) ||
        !std::all_of(direction.begin(), direction.end(), [](double value) { return std::isfinite(value); })) {
        throw std::invalid_argument("Invalid soundfield translation parameters.");
    }
    SoundfieldMatrix result;
    const auto length = std::hypot(direction[0], direction[1], direction[2]);
    if (strength <= 0.0f || length == 0.0) {
        return result;
    }

    const auto& sphere = sampling_sphere();
    // Godot world coordinates to Ambisonic forward, left, up.
    const std::array axis{-direction[2] / length, -direction[0] / length, direction[1] / length};
    const auto channels = static_cast<int>(channel_count(order));
    auto axis_angles = spherical_angles(axis);
    std::array<float, max_ambisonic_channels> axis_sh{};
    getRSH(order, axis_angles.data(), 1, axis_sh.data());
    result.identity = false;
    if (strength >= 1.0f) {
        // With every direction coincident, only the summed (omnidirectional) input remains.
        for (int row = 0; row < channels; ++row) {
            result.coefficients[row * channels] = axis_sh[row] / sphere.to_n3d[row];
        }
        return result;
    }

    const double spread = 1.0 - strength;
    std::array<float, directions * 2> angles{};
    std::array<float, directions> rear_cap{};
    std::array<std::array<float, directions>, max_order + 1> ring_sh{};
    for (std::size_t i = 0; i < directions; ++i) {
        const auto& point = sphere.points[i];
        const auto alignment = std::inner_product(point.begin(), point.end(), axis.begin(), 0.0);
        const std::array tangent{point[0] - alignment * axis[0], point[1] - alignment * axis[1],
                                 point[2] - alignment * axis[2]};
        const auto sine = std::hypot(tangent[0], tangent[1], tangent[2]);
        const auto angle = spread * std::atan2(sine, alignment);
        const auto along_axis = std::cos(angle);
        const auto across_axis = sine > 1e-12 ? std::sin(angle) / sine : 0.0;
        const auto warped_angles = spherical_angles({along_axis * axis[0] + across_axis * tangent[0],
                                                      along_axis * axis[1] + across_axis * tangent[1],
                                                      along_axis * axis[2] + across_axis * tangent[2]});
        angles[2 * i] = warped_angles[0];
        angles[2 * i + 1] = warped_angles[1];

        // Opposite the anchor there is no unique shortest path around the sphere.
        // Fade to the azimuthal average of the compressed ring near that pole.
        const double rear_cap_sine = 0.06 * strength;
        if (alignment < 0.0 && sine < rear_cap_sine) {
            const auto t = 1.0 - sine / rear_cap_sine;
            rear_cap[i] = static_cast<float>(t * t * (3.0 - 2.0 * t));
            ring_sh[0][i] = 1.0f;
            ring_sh[1][i] = static_cast<float>(along_axis);
            for (int degree = 2; degree <= order; ++degree) {
                ring_sh[degree][i] = static_cast<float>(
                    ((2 * degree - 1) * along_axis * ring_sh[degree - 1][i] -
                     (degree - 1) * ring_sh[degree - 2][i]) / degree);
            }
        }
    }

    GridHarmonics warped{};
    getRSH(order, angles.data(), static_cast<int>(directions), warped.data());
    for (int degree = 0; degree <= order; ++degree) {
        for (int channel = degree * degree; channel < (degree + 1) * (degree + 1); ++channel) {
            for (std::size_t i = 0; i < directions; ++i) {
                auto& value = warped[channel * directions + i];
                value = std::lerp(value, axis_sh[channel] * ring_sh[degree][i], rear_cap[i]) /
                        sphere.to_n3d[channel];
            }
        }
    }
    return reproject_soundfield(order, warped, sphere);
}

SoundfieldMatrix make_perspective_translation(int order, const std::array<double, 3>& toward_centre)
{
    if (order < min_order || order > max_order ||
        !std::all_of(toward_centre.begin(), toward_centre.end(), [](double value) { return std::isfinite(value); })) {
        throw std::invalid_argument("Invalid perspective translation parameters.");
    }
    if (toward_centre == std::array<double, 3>{}) {
        return {};
    }

    const auto& sphere = sampling_sphere();
    const std::array offset{-toward_centre[2], -toward_centre[0], toward_centre[1]};
    std::array<float, directions * 2> angles{};
    std::array<float, directions> gains{}, focus{};
    constexpr double near_distance = 0.1; // In reference radii.
    for (std::size_t i = 0; i < directions; ++i) {
        const auto& point = sphere.points[i];
        const std::array relative{point[0] + offset[0], point[1] + offset[1], point[2] + offset[2]};
        const auto distance = std::hypot(relative[0], relative[1], relative[2]);
        const auto arrival = spherical_angles(relative);
        angles[2 * i] = arrival[0];
        angles[2 * i + 1] = arrival[1];
        gains[i] = static_cast<float>(1.0 / std::max(distance, near_distance));

        // Broaden the point near coincidence so crossing it cannot flip a sharp image.
        const auto t = std::min(distance / near_distance, 1.0);
        focus[i] = static_cast<float>(t * t * (3.0 - 2.0 * t));
    }

    GridHarmonics warped{};
    getRSH(order, angles.data(), static_cast<int>(directions), warped.data());
    for (int degree = 0; degree <= order; ++degree) {
        for (int channel = degree * degree; channel < (degree + 1) * (degree + 1); ++channel) {
            for (std::size_t i = 0; i < directions; ++i) {
                warped[channel * directions + i] *= gains[i] / sphere.to_n3d[channel];
            }
        }
        for (std::size_t i = 0; i < directions; ++i) {
            gains[i] *= focus[i];
        }
    }
    return reproject_soundfield(order, warped, sphere);
}

const float* translate_soundfield(const SoundfieldMatrix& matrix, std::size_t channels, std::size_t frames,
                                  const float* input, float* output) noexcept
{
    if (matrix.identity) {
        return input;
    }
    const auto rows = static_cast<int>(channels);
    const auto columns = static_cast<int>(frames);
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, rows, columns, rows, 1.0f,
                matrix.coefficients.data(), rows, input, columns, 0.0f, output, columns);
    return output;
}

} // namespace ambi
