#pragma once

#include <array>
#include <cstddef>
#include <memory>

namespace ambi {

inline constexpr std::size_t air_absorption_taps = 256;
using AirAbsorptionImpulse = std::array<float, air_absorption_taps>;

struct AirConditions {
    double temperature_c = 20.0;
    double relative_humidity = 50.0;
    double pressure_kpa = 101.325;
};

// Construct and use on the scene thread. The resulting filter is minimum-phase.
class AirAbsorptionDesigner {
public:
    AirAbsorptionDesigner();
    [[nodiscard]] AirAbsorptionImpulse design(double metres, const AirConditions& air) const;

private:
    struct FftDeleter {
        void operator()(void* fft) const noexcept;
    };
    std::unique_ptr<void, FftDeleter> fft_;
};

} // namespace ambi
