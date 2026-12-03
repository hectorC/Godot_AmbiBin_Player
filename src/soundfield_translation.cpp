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
#include <stdexcept>

namespace ambi {
namespace {

constexpr auto directions = std::size(__Tdesign_degree_21_dirs_deg);
constexpr double radians = std::numbers::pi / 180.0;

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

} // namespace

SoundfieldMatrix make_soundfield_translation(int order, const std::array<double, 3>& offset, float rolloff_db)
{
    if (order < min_order || order > max_order || !std::isfinite(rolloff_db) ||
        !std::all_of(offset.begin(), offset.end(), [](double value) { return std::isfinite(value); })) {
        throw std::invalid_argument("Invalid soundfield translation parameters.");
    }
    SoundfieldMatrix result;
    if (offset == std::array<double, 3>{}) {
        return result;
    }

    static const Sphere sphere;
    // Godot world coordinates to Ambisonic forward, left, up.
    const std::array listener{-offset[2], -offset[0], offset[1]};
    const double exponent = std::clamp(rolloff_db, 0.0f, 12.0f) / (20.0 * std::log10(2.0));
    std::array<float, directions * 2> angles{};
    std::array<float, directions> gain{}, focus{};
    for (std::size_t i = 0; i < directions; ++i) {
        const auto x = sphere.points[i][0] - listener[0];
        const auto y = sphere.points[i][1] - listener[1];
        const auto z = sphere.points[i][2] - listener[2];
        const auto horizontal = std::hypot(x, y);
        const auto distance = std::hypot(horizontal, z);
        angles[2 * i] = static_cast<float>(std::atan2(y, x) / radians);
        angles[2 * i + 1] = static_cast<float>(std::atan2(z, horizontal) / radians);
        gain[i] = static_cast<float>(std::pow(std::max(distance, 0.5), -exponent));
        // Broaden a virtual source as the listener passes it to avoid a direction flip.
        const auto t = std::min(distance / 0.25, 1.0);
        focus[i] = static_cast<float>(t * t * (3.0 - 2.0 * t));
    }

    const auto channels = static_cast<int>(channel_count(order));
    std::array<float, max_ambisonic_channels * directions> warped{};
    getRSH(order, angles.data(), static_cast<int>(directions), warped.data());
    for (int degree = 0; degree <= order; ++degree) {
        for (int channel = degree * degree; channel < (degree + 1) * (degree + 1); ++channel) {
            for (std::size_t i = 0; i < directions; ++i) {
                warped[channel * directions + i] *= gain[i] / sphere.to_n3d[channel];
            }
        }
        for (std::size_t i = 0; i < directions; ++i) {
            gain[i] *= focus[i];
        }
    }
    // Project onto the spherical grid, move its directions, then re-encode.
    // The two basis matrices account for SAF's N3D and our input/output SN3D.
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasTrans, channels, channels, static_cast<int>(directions),
                1.0f, warped.data(), static_cast<int>(directions), sphere.projection.data(),
                static_cast<int>(directions), 0.0f, result.coefficients.data(), channels);
    result.identity = false;
    return result;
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
