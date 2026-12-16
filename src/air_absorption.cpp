#include "air_absorption.h"
#include "ambisonic_decoder.h"

#ifdef _WIN32
#define NOMINMAX
#endif
#include <saf.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <stdexcept>

namespace ambi {
namespace {

constexpr int fft_size = 1024;
constexpr double reference_pressure = 101.325;
constexpr double reference_temperature = 293.15;
constexpr double triple_point = 273.16;

// ISO 9613-1 pure-tone loss. The forms below follow the Volpe Center report
// DOT-VNTSC-FAA-12-14, equations 1–6. The gain calculation uses nepers per metre.
struct AbsorptionRate {
    double classical, oxygen, nitrogen, oxygen_hz, nitrogen_hz;

    explicit AbsorptionRate(const AirConditions& air)
    {
        const auto temperature = air.temperature_c + 273.15;
        const auto relative_temperature = temperature / reference_temperature;
        const auto relative_pressure = air.pressure_kpa / reference_pressure;
        const auto t = temperature / triple_point;
        const auto saturation = 10.79586 * (1.0 - 1.0 / t) - 5.02808 * std::log10(t) +
            1.50474e-4 * (1.0 - std::pow(10.0, -8.29692 * (t - 1.0))) +
            0.42873e-3 * (std::pow(10.0, 4.76955 * (1.0 - 1.0 / t)) - 1.0) - 2.2195983;
        const auto water_molar_percent = air.relative_humidity * std::pow(10.0, saturation) / relative_pressure;
        const auto h = water_molar_percent;
        oxygen_hz = relative_pressure * (24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h));
        nitrogen_hz = relative_pressure / std::sqrt(relative_temperature) *
            (9.0 + 280.0 * h * std::exp(-4.170 * (std::pow(relative_temperature, -1.0 / 3.0) - 1.0)));
        classical = 1.84e-11 * std::sqrt(relative_temperature) / relative_pressure;
        const auto relaxation_scale = std::pow(relative_temperature, -2.5);
        oxygen = relaxation_scale * 0.01275 * std::exp(-2239.1 / temperature) * oxygen_hz;
        nitrogen = relaxation_scale * 0.1068 * std::exp(-3352.0 / temperature) * nitrogen_hz;
    }

    double at(double frequency) const noexcept
    {
        const auto f2 = frequency * frequency;
        return f2 * (classical + oxygen / (oxygen_hz * oxygen_hz + f2) +
                     nitrogen / (nitrogen_hz * nitrogen_hz + f2));
    }
};

} // namespace

AirAbsorptionDesigner::AirAbsorptionDesigner()
{
    void* fft = nullptr;
    saf_rfft_create(&fft, fft_size);
    if (!fft) {
        throw std::runtime_error("Could not initialize the air absorption FFT.");
    }
    fft_.reset(fft);
}

void AirAbsorptionDesigner::FftDeleter::operator()(void* fft) const noexcept
{
    saf_rfft_destroy(&fft);
}

AirAbsorptionImpulse AirAbsorptionDesigner::design(double metres, const AirConditions& air) const
{
    const AbsorptionRate rate(air);
    std::array<float_complex, fft_size / 2 + 1> spectrum{};
    std::array<float, fft_size> impulse{};
    for (std::size_t bin = 0; bin < spectrum.size(); ++bin) {
        const auto frequency = static_cast<double>(bin) * sample_rate / fft_size;
        spectrum[bin] = cmplxf(static_cast<float>(-std::min(rate.at(frequency) * metres, 80.0)), 0.0f);
    }

    // Turn the real cepstrum of the log magnitude into a causal, minimum-phase response.
    saf_rfft_backward(fft_.get(), spectrum.data(), impulse.data());
    for (int sample = 1; sample < fft_size / 2; ++sample) {
        impulse[sample] *= 2.0f;
    }
    std::fill(impulse.begin() + fft_size / 2 + 1, impulse.end(), 0.0f);
    saf_rfft_forward(fft_.get(), impulse.data(), spectrum.data());
    for (auto& bin : spectrum) {
        bin = std::exp(bin);
    }
    saf_rfft_backward(fft_.get(), spectrum.data(), impulse.data());

    // Taper the final quarter of the truncated tail, leaving the direct part intact.
    AirAbsorptionImpulse result{};
    constexpr auto taper_start = result.size() * 3 / 4;
    for (std::size_t sample = 0; sample < result.size(); ++sample) {
        const auto taper = sample < taper_start ? 1.0f :
            static_cast<float>(result.size() - 1 - sample) / (result.size() - 1 - taper_start);
        result[sample] = taper * impulse[sample];
    }
    return result;
}

} // namespace ambi
