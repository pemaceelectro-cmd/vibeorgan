#include "SdnPresets.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <stdexcept>

namespace organ::sdn {

namespace {
using namespace materials;

constexpr SdnPresetCalibration calibrationTable[sdnPresetCount] = {
#include "SdnPresetCalibration.inc"
};

// Area-weighted mixture of materials.
SdnBandArray mix(std::initializer_list<std::pair<const SdnBandArray &, double>> parts) {
    SdnBandArray out{};
    for (const auto &[material, fraction] : parts)
        for (int b = 0; b < sdnBandCount; ++b)
            out[b] += fraction * material[b];
    return out;
}

AcousticVolume box(std::string name, Vec3 minimum, Vec3 maximum) {
    return {std::move(name), minimum, maximum};
}

// Opening in a face normal to y (the main axis): x and z ranges.
AcousticOpening archAlongY(std::string name, int first, int second, double y, double x0,
                           double x1, double z0, double z1) {
    return {std::move(name), first, second, 1, y, {x0, 0, z0}, {x1, 0, z1}};
}

// Opening in a face normal to x (side arcades, transept arms): y and z ranges.
AcousticOpening archAlongX(std::string name, int first, int second, double x, double y0,
                           double y1, double z0, double z1) {
    return {std::move(name), first, second, 0, x, {0, y0, z0}, {0, y1, z1}};
}

struct FamilyNode {
    Vec3 position;
    int volume = 0;
    SdnBandArray base;
    bool treatable = true;
};

struct FamilyLayout {
    std::vector<AcousticVolume> volumes;
    std::vector<AcousticOpening> openings;
    std::vector<FamilyNode> nodes;
    std::vector<SdnEdge> edges;
    std::vector<Vec3> sources;
    std::vector<SdnMeasurementPair> pairs;
    // Clear, Neutral, Warm.
    std::array<SdnTreatment, sdnCharacterCount> treatments;
    int outputStages = 3;
    double outputGain = .55, outputScale = 1;
};

// Microphone pair 0.6 m apart across the room, at height z.
SdnMeasurementPair pair(double x, double y, double z = 1.6) {
    return {{x - .3, y, z}, {x + .3, y, z}};
}

// A recording room, 6.2 x 8.4 x 3.6 m: four walls, ceiling and floor.
FamilyLayout studio() {
    FamilyLayout f;
    f.volumes = {box("room", {0, 0, 0}, {6.2, 8.4, 3.6})};
    f.nodes = {{{0.35, 2.5, 1.55}, 0, plaster},          // west wall
               {{5.85, 5.35, 1.9}, 0, plaster},          // east wall
               {{2.65, 0.35, 1.3}, 0, plaster},          // south wall
               {{3.75, 8.05, 2.1}, 0, plaster},          // north wall
               {{2.2, 4.9, 3.25}, 0, plaster},           // ceiling
               {{4.4, 3.15, 0.25}, 0, woodFloor, false}}; // floor
    f.edges = {{0, 2}, {0, 3}, {0, 4}, {1, 2}, {1, 3}, {1, 5}, {2, 5}, {3, 4}, {4, 5}, {2, 4}};
    f.sources = {{2.6, 6.6, 1.3}, {4.1, 7.1, 1.6}};
    f.pairs = {pair(3.1, 3.0, 1.5), pair(2.3, 2.0, 1.5), pair(3.8, 4.6)};
    f.treatments = {SdnTreatment{.70, .20, 0, 0}, SdnTreatment{.45, .18, .08, 0},
                    SdnTreatment{.20, .14, .18, .5}};
    f.outputStages = 1;
    f.outputGain = .5;
    f.outputScale = .4;
    return f;
}

// A rehearsal or recital room, 9.5 x 12.5 x 4.8 m.
FamilyLayout smallRoom() {
    FamilyLayout f;
    f.volumes = {box("room", {0, 0, 0}, {9.5, 12.5, 4.8})};
    f.nodes = {{{0.4, 5.1, 2.1}, 0, plaster},                                   // west wall
               {{9.1, 7.6, 2.4}, 0, plaster},                                   // east wall
               {{3.9, 0.4, 1.9}, 0, mix({{plaster, .8}, {glass, .2}})},         // south, windows
               {{5.8, 12.1, 2.3}, 0, plaster},                                  // north wall
               {{3.1, 4.2, 4.4}, 0, plaster},                                   // ceiling
               {{6.6, 9.3, 4.4}, 0, plaster},                                   // ceiling
               {{6.4, 3.4, 0.3}, 0, woodFloor, false},                          // floor
               {{2.9, 9.6, 0.3}, 0, woodFloor, false}};                         // floor
    f.edges = {{0, 2}, {0, 4}, {0, 6}, {0, 7}, {1, 3}, {1, 5}, {1, 6}, {1, 7},
               {2, 4}, {2, 6}, {3, 5}, {3, 7}, {4, 5}, {4, 6}, {5, 7}};
    f.sources = {{3.6, 10.4, 1.4}, {6.0, 10.9, 1.8}};
    f.pairs = {pair(4.7, 4.5, 1.5), pair(3.3, 2.8, 1.5), pair(6.4, 6.8)};
    f.treatments = {SdnTreatment{.70, .20, 0, 0}, SdnTreatment{.40, .15, .08, 0},
                    SdnTreatment{.20, .11, .18, .5}};
    f.outputStages = 2;
    f.outputGain = .5;
    f.outputScale = .5;
    return f;
}

// A chamber music hall, 13 x 24 x 8.5 m, platform at the north end.
FamilyLayout chamberHall() {
    FamilyLayout f;
    f.volumes = {box("hall", {0, 0, 0}, {13, 24, 8.5})};
    f.nodes = {{{0.4, 6.2, 3.1}, 0, plaster},                         // west wall, audience
               {{0.4, 17.3, 3.8}, 0, plaster},                        // west wall, platform
               {{12.6, 8.9, 2.9}, 0, plaster},                        // east wall, audience
               {{12.6, 19.6, 4.1}, 0, plaster},                       // east wall, platform
               {{6.1, 0.4, 3.6}, 0, plaster},                         // rear wall
               {{7.3, 23.6, 3.2}, 0, woodPanelling},                  // platform wall
               {{5.2, 7.4, 8.1}, 0, plaster},                         // ceiling
               {{8.1, 17.9, 8.1}, 0, plaster},                        // ceiling over the platform
               {{7.8, 6.3, 0.6}, 0, upholsteredSeats, false},         // seating
               {{5.4, 20.8, 1.0}, 0, woodFloor, false}};              // platform floor
    f.edges = {{0, 1}, {0, 4}, {0, 6}, {0, 8}, {1, 5}, {1, 7}, {1, 9}, {2, 3}, {2, 4}, {2, 6},
               {2, 8}, {3, 5}, {3, 7}, {3, 9}, {4, 6}, {4, 8}, {5, 7}, {5, 9}, {6, 7}, {8, 9}};
    f.sources = {{5.0, 20.5, 1.6}, {8.2, 21.0, 1.6}};
    f.pairs = {pair(6.5, 9.0), pair(6.5, 4.0), pair(3.3, 12.0)};
    f.treatments = {SdnTreatment{.585, .0225, 0, 0}, SdnTreatment{.33, 0, .08, 0},
                    SdnTreatment{.17, 0, .18, .5}};
    f.outputStages = 2;
    f.outputGain = .55;
    f.outputScale = .6;
    return f;
}

// A shoebox concert hall, 22 x 44 x 17 m, stage at the north end with a canopy.
FamilyLayout concertHall() {
    FamilyLayout f;
    f.volumes = {box("hall", {0, 0, 0}, {22, 44, 17})};
    f.nodes = {{{0.4, 9.5, 5.2}, 0, plaster},                   // west wall
               {{0.4, 30.2, 7.1}, 0, plaster},                  // west wall
               {{21.6, 14.3, 6.4}, 0, plaster},                 // east wall
               {{21.6, 35.8, 5.6}, 0, plaster},                 // east wall
               {{10.3, 0.4, 6.9}, 0, plaster},                  // rear wall
               {{12.4, 43.6, 5.3}, 0, plaster},                 // stage wall
               {{7.9, 12.6, 16.6}, 0, plaster},                 // ceiling
               {{14.3, 31.4, 16.6}, 0, plaster},                // ceiling
               {{8.4, 8.8, 1.0}, 0, upholsteredSeats, false},   // stalls
               {{13.6, 24.1, 1.2}, 0, upholsteredSeats, false}, // stalls
               {{9.7, 38.6, 1.4}, 0, woodFloor, false},         // stage floor
               {{11.6, 37.2, 11.5}, 0, plaster}};               // canopy over the stage
    f.edges = {{0, 1}, {0, 4}, {0, 6}, {0, 8}, {1, 5}, {1, 7}, {1, 9}, {2, 3},
               {2, 4}, {2, 6}, {2, 8}, {3, 5}, {3, 7}, {3, 9}, {4, 6}, {4, 8},
               {5, 10}, {5, 11}, {6, 7}, {8, 9}, {9, 10}, {10, 11}, {7, 11}};
    f.sources = {{8.6, 38.0, 1.8}, {13.8, 39.2, 1.8}};
    f.pairs = {pair(10.7, 20.0), pair(10.7, 8.0), pair(5.3, 28.0)};
    f.treatments = {SdnTreatment{.75, .0025, 0, 0}, SdnTreatment{.45, 0, .08, 0},
                    SdnTreatment{.20, 0, .18, .5}};
    f.outputStages = 3;
    f.outputGain = .55;
    f.outputScale = .9;
    return f;
}

// A large hall, 32 x 56 x 22 m, with a stage canopy and a side terrace.
FamilyLayout largeHall() {
    FamilyLayout f;
    f.volumes = {box("hall", {0, 0, 0}, {32, 56, 22})};
    f.nodes = {{{0.4, 12.4, 6.1}, 0, plaster},                  // west wall
               {{0.4, 38.7, 8.3}, 0, plaster},                  // west wall
               {{31.6, 17.9, 7.2}, 0, plaster},                 // east wall
               {{31.6, 44.1, 6.6}, 0, plaster},                 // east wall
               {{14.7, 0.4, 8.4}, 0, plaster},                  // rear wall
               {{17.2, 55.6, 6.3}, 0, plaster},                 // stage wall
               {{10.3, 14.2, 21.6}, 0, plaster},                // ceiling
               {{21.8, 27.5, 21.6}, 0, plaster},                // ceiling
               {{12.4, 43.9, 21.6}, 0, plaster},                // ceiling
               {{16.1, 47.2, 13.5}, 0, plaster},                // canopy
               {{9.6, 10.8, 1.2}, 0, upholsteredSeats, false},  // stalls
               {{22.4, 22.6, 1.5}, 0, upholsteredSeats, false}, // stalls
               {{6.2, 33.4, 3.1}, 0, upholsteredSeats, false},  // side terrace
               {{15.3, 50.2, 1.4}, 0, woodFloor, false}};       // stage floor
    f.edges = {{0, 1},  {0, 4},  {0, 6},  {0, 10}, {1, 5},   {1, 8},   {1, 12},
               {2, 3},  {2, 4},  {2, 7},  {2, 11}, {3, 5},   {3, 8},   {3, 13},
               {4, 6},  {4, 10}, {5, 9},  {5, 13}, {6, 7},   {6, 10},  {7, 8},
               {7, 11}, {8, 9},  {9, 13}, {10, 11}, {11, 12}, {12, 13}};
    f.sources = {{12.6, 50.5, 1.8}, {19.8, 51.3, 1.8}};
    f.pairs = {pair(15.7, 26.0), pair(15.7, 10.0), pair(7.3, 36.0, 3.0)};
    f.treatments = {SdnTreatment{.81, 0, 0, 0}, SdnTreatment{.45, 0, .08, 0},
                    SdnTreatment{.20, 0, .18, .5}};
    f.outputStages = 3;
    f.outputGain = .6;
    f.outputScale = 1;
    return f;
}

// Nave 8 x 18 x 9.5 m and a narrower sanctuary behind a 7.2 m arch.
FamilyLayout chapel() {
    FamilyLayout f;
    f.volumes = {box("nave", {0, 0, 0}, {8, 18, 9.5}), box("sanctuary", {1.5, 18, 0}, {6.5, 24, 8})};
    f.openings = {archAlongY("sanctuary arch", 0, 1, 18, 1.5, 6.5, 0, 7.2)};
    f.nodes = {{{0.4, 3.1, 3.2}, 0, mix({{stone, .85}, {glass, .15}})},          // west wall
               {{7.6, 6.4, 2.7}, 0, mix({{stone, .8}, {glass, .2}})},            // east wall
               {{0.4, 12.7, 4.1}, 0, stone},                                     // west wall
               {{7.6, 15.2, 3.6}, 0, mix({{stone, .85}, {glass, .15}})},         // east wall
               {{3.3, 4.9, 9.1}, 0, plaster},                                    // vault
               {{4.9, 11.6, 0.3}, 0, mix({{emptyPews, .6}, {stoneFloor, .4}}), false}, // floor
               {{1.9, 21.3, 3.1}, 1, mix({{stone, .9}, {glass, .1}})},           // sanctuary
               {{6.1, 23.6, 5.4}, 1, mix({{woodPanelling, .4}, {stone, .6}})}};  // sanctuary
    f.edges = {{0, 1}, {0, 2}, {0, 4}, {1, 3}, {1, 4}, {2, 3}, {2, 5},
               {3, 5}, {3, 6}, {4, 5}, {4, 7}, {5, 6}, {5, 7}, {6, 7}};
    f.sources = {{4.6, 1.2, 5.5}, {2.4, 16.5, 2.0}};
    f.pairs = {pair(3.9, 10.5), pair(3.9, 6.0), pair(3.3, 15.5)};
    f.treatments = {SdnTreatment{.20, .06, 0, 0}, SdnTreatment{.075, .025, .08, 0},
                    SdnTreatment{.055, .0025, .18, .5}};
    f.outputStages = 3;
    f.outputGain = .55;
    f.outputScale = .8;
    return f;
}

// Nave 13 x 32 x 15 m, a transept 29 m across with the crossing, and the choir.
FamilyLayout church() {
    FamilyLayout f;
    f.volumes = {box("nave", {0, 0, 0}, {13, 32, 15}), box("transept", {-8, 32, 0}, {21, 42, 14}),
                 box("choir", {2, 42, 0}, {11, 54, 13})};
    f.openings = {archAlongY("crossing arch", 0, 1, 32, 0, 13, 0, 13),
                  archAlongY("choir arch", 1, 2, 42, 2, 11, 0, 12)};
    const auto window = mix({{stone, .85}, {glass, .15}});
    f.nodes = {{{0.4, 7.2, 4.8}, 0, mix({{stone, .9}, {glass, .1}})},          // nave west wall
               {{12.6, 27.5, 4.2}, 0, window},                                 // nave east wall
               {{7.3, 0.4, 8.1}, 0, stone},                                    // facade
               {{5.1, 16.8, 0.3}, 0, mix({{emptyPews, .6}, {stoneFloor, .4}}), false}, // pews
               {{0.4, 26.6, 5.9}, 0, stone},                                   // nave west wall
               {{6.2, 13.5, 14.6}, 0, plaster},                                // nave vault
               {{-7.6, 36.4, 5.8}, 1, window},                                 // north arm
               {{20.6, 38.1, 5.2}, 1, stone},                                  // south arm
               {{6.9, 37.3, 13.6}, 1, plaster},                                // crossing vault
               {{2.4, 46.1, 4.4}, 2, mix({{woodPanelling, .4}, {stone, .6}})}, // choir stalls
               {{10.6, 50.8, 5.1}, 2, stone},                                  // choir wall
               {{6.1, 53.6, 6.5}, 2, window},                                  // apse
               {{4.4, 38.6, 0.3}, 1, stoneFloor, false}};                      // crossing floor
    f.edges = {{0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 2},  {1, 5},  {1, 6},  {1, 8},  {2, 3},
               {2, 5}, {3, 4}, {3, 8}, {4, 5}, {4, 7},  {4, 12}, {6, 7},  {6, 8},  {6, 12},
               {7, 8}, {7, 12}, {8, 9}, {9, 10}, {9, 11}, {10, 11}, {10, 12}, {11, 12}};
    f.sources = {{6.5, 2.0, 7.5}, {3.2, 44.5, 3.0}};
    f.pairs = {pair(6.5, 18.0), pair(6.5, 8.0), pair(6.5, 36.0)};
    f.treatments = {SdnTreatment{.22, .06, 0, 0}, SdnTreatment{.12, .0275, .08, 0},
                    SdnTreatment{.075, .0025, .18, .5}};
    f.outputStages = 4;
    f.outputGain = .6;
    f.outputScale = 1;
    return f;
}

// Nave with two side aisles behind arcades, a wide transept including the
// crossing, the choir and a Lady chapel of bare stone behind a narrow arch:
// a coupled volume whose four nodes reach the choir through a single
// connection, across the arch.
FamilyLayout cathedral() {
    FamilyLayout f;
    f.volumes = {box("nave", {0, 0, 0}, {14, 60, 28}),
                 box("north aisle", {-7, 0, 0}, {0, 60, 13}),
                 box("south aisle", {14, 0, 0}, {21, 60, 13}),
                 box("transept", {-18, 60, 0}, {32, 74, 27}),
                 box("choir", {0, 74, 0}, {14, 104, 26}),
                 box("Lady chapel", {3, 104, 0}, {11, 118, 16})};
    f.openings = {
        archAlongX("north arcade", 0, 1, 0, 3, 57, 0, 10),
        archAlongX("south arcade", 0, 2, 14, 3, 57, 0, 10),
        archAlongY("western crossing arch", 0, 3, 60, 0, 14, 0, 25),
        archAlongY("north aisle arch", 1, 3, 60, -7, 0, 0, 10),
        archAlongY("south aisle arch", 2, 3, 60, 14, 21, 0, 10),
        archAlongY("eastern crossing arch", 3, 4, 74, 0, 14, 0, 23),
        archAlongY("Lady chapel arch", 4, 5, 104, 4.5, 9.5, 0, 10),
    };
    const auto window = mix({{stone, .8}, {glass, .2}});
    const auto pews = mix({{emptyPews, .6}, {stoneFloor, .4}});
    const auto stalls = mix({{woodPanelling, .4}, {stone, .6}});
    f.nodes = {
        {{7.9, 0.4, 6.3}, 0, mix({{stone, .9}, {glass, .1}})}, // west wall
        {{5.1, 21.7, 27.6}, 0, stone},                         // nave vault
        {{9.3, 47.2, 27.6}, 0, stone},                         // nave vault
        {{4.1, 38.9, 0.3}, 0, pews, false},                    // nave floor
        {{10.2, 9.7, 0.3}, 0, pews, false},                    // nave floor
        {{-6.6, 11.3, 4.2}, 1, window},                        // north aisle wall
        {{-4.2, 51.6, 5.1}, 1, stone},                         // north aisle
        {{20.6, 27.2, 4.8}, 2, window},                        // south aisle wall
        {{16.3, 55.2, 3.9}, 2, stone},                         // south aisle
        {{-17.6, 66.1, 8.7}, 3, window},                       // north transept end
        {{31.6, 72.9, 7.3}, 3, window},                        // south transept end
        {{5.8, 67.3, 26.6}, 3, stone},                         // crossing vault
        {{2.2, 70.9, 0.3}, 3, stoneFloor, false},              // crossing floor
        {{0.4, 83.6, 7.4}, 4, stalls},                         // choir north wall
        {{13.6, 95.1, 6.6}, 4, stalls},                        // choir south wall
        {{6.9, 103.6, 8.4}, 4, window},                        // apse
        {{3.4, 109.5, 5.2}, 5, stone, false},                  // Lady chapel north wall
        {{10.6, 113.8, 4.6}, 5, stone, false},                 // Lady chapel south wall
        {{7.4, 117.6, 6.8}, 5, stone, false},                  // Lady chapel east wall
        {{6.2, 111.2, 15.6}, 5, stone, false},                 // Lady chapel vault
    };
    f.edges = {{0, 1},   {0, 4},   {0, 5},   {0, 7},   {1, 2},   {1, 3},   {2, 3},   {2, 12},
               {3, 4},   {3, 6},   {3, 8},   {4, 5},   {4, 7},   {5, 6},   {6, 12},  {7, 8},
               {8, 10},  {9, 10},  {9, 11},  {9, 12},  {10, 11}, {10, 12}, {11, 13}, {11, 14},
               {12, 15}, {13, 14}, {13, 15}, {14, 15}, {15, 16}, {16, 17}, {16, 18}, {16, 19},
               {17, 18}, {17, 19}, {18, 19}};
    f.sources = {{7.0, 2.0, 12.0}, {1.0, 80.0, 6.0}};
    f.pairs = {pair(6.9, 36.0), pair(6.9, 15.0), pair(6.9, 66.0)};
    f.treatments = {SdnTreatment{.18, .0425, 0, 0}, SdnTreatment{.065, .0125, .08, 0},
                    SdnTreatment{.045, 0, .18, .5}};
    f.outputStages = 4;
    f.outputGain = .6;
    f.outputScale = 1.3;
    return f;
}

FamilyLayout family(SdnFamily id) {
    switch (id) {
    case SdnFamily::Studio: return studio();
    case SdnFamily::SmallRoom: return smallRoom();
    case SdnFamily::Chamber: return chamberHall();
    case SdnFamily::ConcertHall: return concertHall();
    case SdnFamily::LargeHall: return largeHall();
    case SdnFamily::Chapel: return chapel();
    case SdnFamily::Church: return church();
    case SdnFamily::Cathedral: return cathedral();
    }
    throw std::logic_error("Unknown SDN family");
}

double boxVolume(const AcousticVolume &v) {
    return (v.maximum.x - v.minimum.x) * (v.maximum.y - v.minimum.y) *
           (v.maximum.z - v.minimum.z);
}
SdnPresetDefinition build(SdnPreset id) {
    const auto layout = family(sdnFamilyOf(id));
    SdnPresetDefinition preset;
    preset.id = id;
    preset.family = sdnFamilyOf(id);
    preset.character = sdnCharacterOf(id);
    preset.key = sdnPresetKeys[int(id)];
    preset.name = sdnPresetNames[int(id)];
    preset.treatment = layout.treatments[int(preset.character)];
    preset.geometry.volumes = layout.volumes;
    preset.geometry.openings = layout.openings;
    // Surface of each volume, without its openings, shared by its nodes.
    std::vector<double> surface(layout.volumes.size());
    std::vector<int> members(layout.volumes.size());
    for (std::size_t v = 0; v < layout.volumes.size(); ++v) {
        surface[v] = volumeSurface(layout.volumes[v]);
        preset.volume += boxVolume(layout.volumes[v]);
    }
    for (const auto &opening : layout.openings) {
        surface[opening.firstVolume] -= openingArea(opening);
        surface[opening.secondVolume] -= openingArea(opening);
    }
    for (const auto &node : layout.nodes)
        ++members[node.volume];
    for (const auto &node : layout.nodes) {
        SdnNodePlacement placement;
        placement.position = node.position;
        placement.volume = layout.volumes.size() > 0 ? node.volume : -1;
        placement.absorption = treatedAbsorption(node.base, node.treatable, preset.treatment);
        preset.geometry.nodes.push_back(placement);
        preset.baseMaterial.push_back(node.base);
        preset.treatable.push_back(node.treatable);
        preset.nodeArea.push_back(surface[node.volume] / members[node.volume]);
        preset.surface += surface[node.volume] / members[node.volume];
    }
    preset.edges = layout.edges;
    preset.nodeCount = int(layout.nodes.size());
    preset.measurementSources = layout.sources;
    preset.measurementPairs = layout.pairs;
    preset.geometry.sources = {layout.sources.front()};
    preset.geometry.listenerLeft = layout.pairs.front().left;
    preset.geometry.listenerRight = layout.pairs.front().right;
    // Clear diffuses a little less inside the lines, Warm a little more.
    const double characterStep = double(int(preset.character) - 1);
    preset.diffusion.allpassGain = .5 + .05 * characterStep;
    preset.outputDiffusion.stages = layout.outputStages;
    preset.outputDiffusion.gain = layout.outputGain + .05 * characterStep;
    preset.outputDiffusion.delayScale = layout.outputScale;
    preset.calibration = calibrationTable[int(id)];
    return preset;
}

// Eyring per volume, each with its own nodes and its openings closed (the
// decoupled rooms of coupled-volume theory). Without volumes: one value for all.
std::vector<SdnBandArray> eyringVolumeRt60(const SdnPresetDefinition &p,
                                           const SdnAtmosphere &atmosphere) {
    const int volumes = std::max<int>(1, int(p.geometry.volumes.size()));
    std::vector<SdnBandArray> rt60(volumes);
    for (int v = 0; v < volumes; ++v) {
        const double size =
            p.geometry.volumes.empty() ? p.volume : boxVolume(p.geometry.volumes[v]);
        for (int b = 0; b < sdnBandCount; ++b) {
            double absorption = 0;
            for (int n = 0; n < p.nodeCount; ++n)
                if (p.geometry.volumes.empty() || p.geometry.nodes[n].volume == v)
                    absorption -= p.nodeArea[n] * std::log(1 - p.geometry.nodes[n].absorption[b]);
            // ISO 9613-1 gives dB per metre; m is the energy attenuation per metre.
            const double m = atmosphere.enabled
                                 ? airAttenuationDbPerMetre(sdnBandCentres[b], atmosphere) /
                                       (10 * std::log10(std::exp(1.)))
                                 : 0.;
            rt60[v][b] = .161 * size / (absorption + 4 * m * size);
        }
    }
    return rt60;
}

const std::array<SdnPresetDefinition, sdnPresetCount> &definitions() {
    static const std::array<SdnPresetDefinition, sdnPresetCount> all = [] {
        std::array<SdnPresetDefinition, sdnPresetCount> built;
        for (int i = 0; i < sdnPresetCount; ++i)
            built[i] = build(SdnPreset(i));
        for (auto &preset : built) {
            preset.volumeRt60 = eyringVolumeRt60(preset, SdnAtmosphere{});
            preset.rt60 = preset.volumeRt60.front();
        }
        return built;
    }();
    return all;
}

Vec3 boundingMinimum(const SdnGeometry &geometry) {
    Vec3 low{1e300, 1e300, 1e300};
    for (const auto &v : geometry.volumes) {
        low.x = std::min(low.x, v.minimum.x);
        low.y = std::min(low.y, v.minimum.y);
        low.z = std::min(low.z, v.minimum.z);
    }
    return low;
}
} // namespace

SdnBandArray treatedAbsorption(const SdnBandArray &base, bool treatable,
                               const SdnTreatment &treatment) noexcept {
    if (!treatable)
        return base;
    const double rest = 1 - treatment.lowFrequency - treatment.broadband - treatment.treble;
    SdnBandArray out{};
    for (int b = 0; b < sdnBandCount; ++b) {
        const double massive = (1 - treatment.mass) * base[b] + treatment.mass * materials::stone[b];
        out[b] = std::min(.99, rest * massive + treatment.lowFrequency * materials::thinPanel[b] +
                                   treatment.broadband * materials::porousAbsorber[b] +
                                   treatment.treble * materials::lightFabric[b]);
    }
    return out;
}

SdnBandArray sdnPresetTargetRt60(SdnPreset preset, const SdnAtmosphere &atmosphere) {
    return eyringVolumeRt60(sdnPresetDefinition(preset), atmosphere).front();
}

std::vector<SdnBandArray> sdnPresetVolumeRt60(SdnPreset preset, const SdnAtmosphere &atmosphere) {
    return eyringVolumeRt60(sdnPresetDefinition(preset), atmosphere);
}

std::vector<SdnBandArray> sdnVolumeRatios(const std::vector<SdnBandArray> &volumeRt60) {
    if (volumeRt60.size() < 2)
        return {};
    std::vector<SdnBandArray> ratios(volumeRt60.size());
    for (std::size_t v = 0; v < volumeRt60.size(); ++v)
        for (int b = 0; b < sdnBandCount; ++b)
            ratios[v][b] = std::clamp(volumeRt60[v][b] / volumeRt60.front()[b], .05, 20.);
    return ratios;
}

const SdnPresetDefinition &sdnPresetDefinition(SdnPreset preset) {
    const int index = int(preset);
    if (index < 0 || index >= sdnPresetCount)
        throw std::out_of_range("Unknown SDN preset");
    return definitions()[index];
}

const std::array<SdnPreset, sdnPresetCount> &allSdnPresets() {
    static const std::array<SdnPreset, sdnPresetCount> all = [] {
        std::array<SdnPreset, sdnPresetCount> ids{};
        for (int i = 0; i < sdnPresetCount; ++i)
            ids[i] = SdnPreset(i);
        return ids;
    }();
    return all;
}

SdnSettings sdnPresetSettings(SdnPreset preset, double sampleRate) {
    const auto &definition = sdnPresetDefinition(preset);
    SdnSettings settings;
    settings.sampleRate = sampleRate;
    settings.diffusion = definition.diffusion;
    settings.outputDiffusion = definition.outputDiffusion;
    settings.decayFit.enabled = true;
    for (int b = 0; b < sdnBandCount; ++b)
        settings.decayFit.rt60[b] = definition.rt60[b] * definition.calibration.rt60Scale[b];
    settings.decayFit.volumeRatio = sdnVolumeRatios(definition.volumeRt60);
    settings.firstOrderGain = definition.calibration.firstOrderGain;
    return settings;
}

bool prepareSdnPreset(SdnPreset preset, const SdnSettings &settings, SdnNetwork &network,
                      std::string &error) {
    const int index = int(preset);
    if (index < 0 || index >= sdnPresetCount) {
        error = "Unknown SDN preset";
        return false;
    }
    const auto &definition = definitions()[index];
    SdnTopology topology;
    if (!SdnTopology::build(definition.nodeCount, definition.edges, topology, error))
        return false;
    return network.prepare(topology, definition.geometry, settings, error);
}

SdnGeometry sdnRoomGeometry(SdnPreset preset, const SdnRoomPlacement &placement,
                            const SdnAtmosphere &atmosphere) {
    const auto &definition = sdnPresetDefinition(preset);
    auto geometry = scaleGeometry(definition.geometry, placement.size);
    // A small room shrinks every connection: accept them down to 5 cm, which
    // still leaves samples for the line all-pass.
    double shortest = 1e300;
    for (const auto &edge : definition.edges)
        shortest = std::min(shortest, distance(geometry.nodes[edge.first].position,
                                               geometry.nodes[edge.second].position));
    geometry.minimumConnectionLength =
        std::max(sdnRoomMinimumConnectionFloor, std::min(sdnRoomMinimumConnection, shortest));
    geometry.sources = placement.sources;
    geometry.sourceDirectivity = placement.sourceDirectivity;
    geometry.listenerLeft = placement.listener[0];
    geometry.listenerRight = placement.listener[1];
    geometry.listenerDirectivity[0] = placement.microphone[0];
    geometry.listenerDirectivity[1] = placement.microphone[1];
    geometry.absoluteDelays = placement.absoluteDelays;
    geometry.speedOfSound = speedOfSound(atmosphere.temperatureCelsius);
    return geometry;
}

bool prepareSdnInRoom(SdnPreset preset, const SdnRoomPlacement &placement,
                      const SdnSettings &settings, SdnNetwork &network, std::string &error) {
    const int index = int(preset);
    if (index < 0 || index >= sdnPresetCount) {
        error = "Unknown SDN preset";
        return false;
    }
    const auto &definition = definitions()[index];
    SdnTopology topology;
    if (!SdnTopology::build(definition.nodeCount, definition.edges, topology, error))
        return false;
    return network.prepare(topology, sdnRoomGeometry(preset, placement, settings.atmosphere),
                           settings, error);
}

Vec3 sdnPresetSize(SdnPreset preset) {
    const auto &geometry = sdnPresetDefinition(preset).geometry;
    const auto low = boundingMinimum(geometry);
    Vec3 high{-1e300, -1e300, -1e300};
    for (const auto &v : geometry.volumes) {
        high.x = std::max(high.x, v.maximum.x);
        high.y = std::max(high.y, v.maximum.y);
        high.z = std::max(high.z, v.maximum.z);
    }
    return {high.x - low.x, high.y - low.y, high.z - low.z};
}

Vec3 sdnPresetMainVolumePoint(SdnPreset preset, const Vec3 &normalised) {
    const auto &geometry = sdnPresetDefinition(preset).geometry;
    const auto low = boundingMinimum(geometry);
    const auto &main = geometry.volumes.front();
    Vec3 point;
    for (int axis = 0; axis < 3; ++axis) {
        const double lo = main.minimum[axis] + .3, hi = main.maximum[axis] - .3;
        const double value = lo + std::clamp(normalised[axis], 0., 1.) * (hi - lo);
        (axis == 0 ? point.x : axis == 1 ? point.y : point.z) = value - low[axis];
    }
    return point;
}

} // namespace organ::sdn
