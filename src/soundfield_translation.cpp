#include "soundfield_translation.h"
#include "ambix_move_grid.h"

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
#include <stdexcept>
#include <vector>

namespace ambi {
namespace {

constexpr auto directions = static_cast<int>(move_grid.size());
using GridHarmonics = std::array<double, directions * max_ambisonic_channels>;

void move_harmonics(int order, double azimuth, double elevation, double weight, double* output)
{
    static const auto normalization = [] {
        std::array<double, max_ambisonic_channels> scales{};
        for (int degree = 0; degree <= max_order; ++degree) {
            const auto center = degree * (degree + 1);
            scales[center] = 1.0;
            double scale = std::sqrt(2.0);
            for (int m = 1; m <= degree; ++m) {
                scale /= std::sqrt(static_cast<double>((degree + m) * (degree - m + 1)));
                scales[center + m] = scale;
            }
        }
        return scales;
    }();

    const auto vertical = std::sin(elevation);
    const auto horizontal = std::cos(elevation);
    double diagonal = 1.0;
    for (int m = 0; m <= order; ++m) {
        const auto cosine = std::cos(m * azimuth);
        // Ambix Move's SH library uses negative sine for the negative ACN indices.
        const auto sine = -std::sin(m * azimuth);
        double previous = 0.0;
        double current = diagonal;
        for (int degree = m; degree <= order; ++degree) {
            const auto center = degree * (degree + 1);
            const auto value = weight * current * normalization[center + m];
            output[center + m] = value * cosine;
            if (m != 0) {
                output[center - m] = value * sine;
            }
            const auto next = ((2 * degree + 1) * vertical * current - (degree + m) * previous) /
                              (degree - m + 1);
            previous = current;
            current = next;
        }
        diagonal *= (2 * m + 1) * horizontal;
    }
}

const double* grid_projection(int order)
{
    static const auto projections = [] {
        std::array<std::vector<double>, max_order - min_order + 1> all;
        GridHarmonics basis{};
        for (int n = min_order; n <= max_order; ++n) {
            const auto channels = static_cast<int>(channel_count(n));
            for (int i = 0; i < directions; ++i) {
                const auto [x, y, z] = move_grid[i];
                move_harmonics(n, std::atan2(y, x), std::atan2(z, std::hypot(x, y)), 1.0,
                               basis.data() + i * channels);
            }
            auto& projection = all[n - min_order];
            projection.resize(channels * directions);
            utility_dpinv(nullptr, basis.data(), directions, channels, projection.data());
        }
        return all;
    }();
    return projections[order - min_order].data();
}

} // namespace

SoundfieldMatrix make_perspective_translation(int order, const std::array<double, 3>& toward_centre,
                                             double reference_radius, float fade)
{
    if (order < min_order || order > max_order || !std::isfinite(fade) ||
        !std::isfinite(reference_radius) || reference_radius <= 0.0 ||
        !std::all_of(toward_centre.begin(), toward_centre.end(), [](double value) { return std::isfinite(value); })) {
        throw std::invalid_argument("Invalid perspective translation parameters.");
    }
    if (fade == 0.0f) {
        SoundfieldMatrix silence;
        silence.identity = false;
        return silence;
    }
    if (toward_centre == std::array<double, 3>{}) {
        SoundfieldMatrix centred;
        if (fade != 1.0f) {
            const auto channels = channel_count(order);
            centred.identity = false;
            for (std::size_t channel = 0; channel < channels; ++channel) {
                centred.coefficients[channel * channels + channel] = fade;
            }
        }
        return centred;
    }

    const auto channels = static_cast<int>(channel_count(order));
    // Convert Godot world axes to Move's grid axes. Its negative sine convention
    // reverses the grid Y axis relative to the standard ambiX Y channel.
    const std::array offset{-toward_centre[2], toward_centre[0], toward_centre[1]};
    GridHarmonics warped{};
    for (int i = 0; i < directions; ++i) {
        const auto& point = move_grid[i];
        const auto x = reference_radius * point[0] + offset[0];
        const auto y = reference_radius * point[1] + offset[1];
        const auto z = reference_radius * point[2] + offset[2];
        const auto distance = std::max(std::sqrt(x * x + y * y + z * z), 1.0e-6);
        move_harmonics(order, std::atan2(y, x), std::asin(z / distance), reference_radius / distance,
                       warped.data() + i * channels);
    }

    std::array<double, max_ambisonic_channels * max_ambisonic_channels> coefficients{};
    cblas_dgemm(CblasRowMajor, CblasTrans, CblasTrans, channels, channels, directions, 1.0,
                warped.data(), channels, grid_projection(order), directions,
                0.0, coefficients.data(), channels);
    SoundfieldMatrix result;
    result.identity = false;
    for (int i = 0; i < channels * channels; ++i) {
        if (std::abs(coefficients[i]) >= 1.0e-5) {
            result.coefficients[i] = static_cast<float>(fade * coefficients[i]);
        }
    }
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
