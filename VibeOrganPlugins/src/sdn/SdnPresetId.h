#pragma once
// Identifiers shared by the public engine API and the SDN preset library.
// Kept free of DSP and geometry types so OrganEngine.h stays light.
#include <string_view>

namespace organ {

// Late reverberation engine. The shared FDN remains the default and the
// benchmark reference; the SDN is the architectural alternative.
enum class LateReverbModel { SharedFdn = 0, ScatteringDelayNetwork = 1 };

namespace sdn {

// Eight families of spaces, each in three characters. The characters are
// design conventions, not standardised categories (see SDN_ACOUSTIC_RESEARCH.md):
// Clear keeps less bass and more treble and has higher clarity, Warm keeps
// more bass, loses treble faster and has a longer, more enveloping tail.
enum class SdnFamily { Studio, SmallRoom, Chamber, ConcertHall, LargeHall, Chapel, Church, Cathedral };
enum class SdnCharacter { Clear, Neutral, Warm };
inline constexpr int sdnFamilyCount = 8, sdnCharacterCount = 3;
inline constexpr int sdnPresetCount = sdnFamilyCount * sdnCharacterCount;

// Preset index = family * 3 + character.
enum class SdnPreset {
    StudioClear, StudioNeutral, StudioWarm,
    SmallRoomClear, SmallRoomNeutral, SmallRoomWarm,
    ChamberClear, ChamberNeutral, ChamberWarm,
    ConcertHallClear, ConcertHallNeutral, ConcertHallWarm,
    LargeHallClear, LargeHallNeutral, LargeHallWarm,
    ChapelClear, ChapelNeutral, ChapelWarm,
    ChurchClear, ChurchNeutral, ChurchWarm,
    CathedralClear, CathedralNeutral, CathedralWarm
};

constexpr SdnPreset sdnPresetOf(SdnFamily family, SdnCharacter character) noexcept {
    return SdnPreset(int(family) * sdnCharacterCount + int(character));
}
constexpr SdnFamily sdnFamilyOf(SdnPreset preset) noexcept {
    return SdnFamily(int(preset) / sdnCharacterCount);
}
constexpr SdnCharacter sdnCharacterOf(SdnPreset preset) noexcept {
    return SdnCharacter(int(preset) % sdnCharacterCount);
}

// Document keys ("sdn_space") and display names, in SdnPreset order.
inline constexpr const char *sdnPresetKeys[sdnPresetCount] = {
    "studio_clear",       "studio_neutral",       "studio_warm",
    "small_room_clear",   "small_room_neutral",   "small_room_warm",
    "chamber_clear",      "chamber_neutral",      "chamber_warm",
    "concert_hall_clear", "concert_hall_neutral", "concert_hall_warm",
    "large_hall_clear",   "large_hall_neutral",   "large_hall_warm",
    "chapel_clear",       "chapel_neutral",       "chapel_warm",
    "church_clear",       "church_neutral",       "church_warm",
    "cathedral_clear",    "cathedral_neutral",    "cathedral_warm"};
inline constexpr const char *sdnPresetNames[sdnPresetCount] = {
    "Studio Clear",       "Studio Neutral",       "Studio Warm",
    "Small Room Clear",   "Small Room Neutral",   "Small Room Warm",
    "Chamber Clear",      "Chamber Neutral",      "Chamber Warm",
    "Concert Hall Clear", "Concert Hall Neutral", "Concert Hall Warm",
    "Large Hall Clear",   "Large Hall Neutral",   "Large Hall Warm",
    "Chapel Clear",       "Chapel Neutral",       "Chapel Warm",
    "Church Clear",       "Church Neutral",       "Church Warm",
    "Cathedral Clear",    "Cathedral Neutral",    "Cathedral Warm"};

// Keys of the five spaces of the first integration, still accepted on load.
struct SdnLegacyKey {
    const char *key;
    SdnPreset preset;
};
inline constexpr SdnLegacyKey sdnLegacyKeys[] = {{"chamber", SdnPreset::ChamberNeutral},
                                                {"chapel", SdnPreset::ChapelNeutral},
                                                {"small_church", SdnPreset::ChurchClear},
                                                {"large_church", SdnPreset::ChurchNeutral},
                                                {"cathedral", SdnPreset::CathedralNeutral}};

// Index of a current or legacy key, -1 if unknown.
inline int sdnPresetIndex(std::string_view key) noexcept {
    for (int i = 0; i < sdnPresetCount; ++i)
        if (key == sdnPresetKeys[i])
            return i;
    for (const auto &legacy : sdnLegacyKeys)
        if (key == legacy.key)
            return int(legacy.preset);
    return -1;
}

} // namespace sdn
} // namespace organ
