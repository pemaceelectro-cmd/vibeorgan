#include "SdnAtmosphere.h"
#include <cmath>

namespace organ::sdn {

bool validateAtmosphere(const SdnAtmosphere &atmosphere, std::string &error) {
    if (!(atmosphere.temperatureCelsius >= -20 && atmosphere.temperatureCelsius <= 50)) {
        error = "SDN air temperature is outside -20..50 degrees Celsius";
        return false;
    }
    if (!(atmosphere.relativeHumidityPercent >= 0 && atmosphere.relativeHumidityPercent <= 100)) {
        error = "SDN relative humidity is outside 0..100 %";
        return false;
    }
    if (!(atmosphere.pressureHectopascal >= 500 && atmosphere.pressureHectopascal <= 1100)) {
        error = "SDN air pressure is outside 500..1100 hPa";
        return false;
    }
    return true;
}

double airAttenuationDbPerMetre(double frequency, const SdnAtmosphere &atmosphere) noexcept {
    constexpr double referencePressure = 101.325;  // kPa
    constexpr double referenceTemperature = 293.15; // K
    constexpr double triplePoint = 273.16;         // K
    const double temperature = atmosphere.temperatureCelsius + 273.15;
    const double pressureRatio = atmosphere.pressureHectopascal / 10 / referencePressure;
    const double temperatureRatio = temperature / referenceTemperature;
    // Molar concentration of water vapour, percent (Annex B).
    const double exponent = -6.8346 * std::pow(triplePoint / temperature, 1.261) + 4.6151;
    const double humidity =
        atmosphere.relativeHumidityPercent * std::pow(10., exponent) / pressureRatio;
    // Relaxation frequencies of oxygen and nitrogen (equations 3 and 4).
    const double oxygen =
        pressureRatio * (24 + 4.04e4 * humidity * (.02 + humidity) / (.391 + humidity));
    const double nitrogen =
        pressureRatio / std::sqrt(temperatureRatio) *
        (9 + 280 * humidity * std::exp(-4.170 * (std::pow(temperatureRatio, -1. / 3) - 1)));
    const double f2 = frequency * frequency;
    // Equation 5, dB per metre.
    return 8.686 * f2 *
           (1.84e-11 / pressureRatio * std::sqrt(temperatureRatio) +
            std::pow(temperatureRatio, -2.5) *
                (.01275 * std::exp(-2239.1 / temperature) / (oxygen + f2 / oxygen) +
                 .1068 * std::exp(-3352. / temperature) / (nitrogen + f2 / nitrogen)));
}

SdnBandArray airAmplitudeGains(double metres, const SdnAtmosphere &atmosphere) noexcept {
    SdnBandArray gains = uniformBands(1);
    if (!atmosphere.enabled)
        return gains;
    for (int band = 0; band < sdnBandCount; ++band)
        gains[band] =
            std::pow(10., -airAttenuationDbPerMetre(sdnBandCentres[band], atmosphere) * metres / 20);
    return gains;
}

double speedOfSound(double temperatureCelsius) noexcept {
    return 331.3 * std::sqrt(1 + temperatureCelsius / 273.15);
}

} // namespace organ::sdn
