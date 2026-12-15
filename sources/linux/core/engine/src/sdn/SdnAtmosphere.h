#pragma once
// Atmospheric absorption of sound (ISO 9613-1:1993, equations 3 to 5 and B.1).
// Evaluated when the network is prepared, never per sample.
#include "SdnBands.h"
#include <string>

namespace organ::sdn {

struct SdnAtmosphere {
    bool enabled = true;
    double temperatureCelsius = 20;
    double relativeHumidityPercent = 50;
    double pressureHectopascal = 1013.25;
};

// Range check: -20..50 °C, 0..100 % relative humidity, 500..1100 hPa.
bool validateAtmosphere(const SdnAtmosphere &atmosphere, std::string &error);

// Pure-tone attenuation coefficient in dB per metre (ISO 9613-1 alpha / 1000).
double airAttenuationDbPerMetre(double frequency, const SdnAtmosphere &atmosphere) noexcept;

// Amplitude factor after `metres` of propagation, per band centre. All ones
// when the atmosphere is disabled.
SdnBandArray airAmplitudeGains(double metres, const SdnAtmosphere &atmosphere) noexcept;

// Speed of sound in dry-air approximation, 331.3 * sqrt(1 + T / 273.15) m/s,
// to keep the geometry consistent with a configured temperature if desired.
double speedOfSound(double temperatureCelsius) noexcept;

} // namespace organ::sdn
