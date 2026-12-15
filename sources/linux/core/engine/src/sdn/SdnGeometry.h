#pragma once
// Geometry of the scattering delay network: node positions, acoustic volumes,
// openings between adjacent volumes, sources and listener. Pure functions turn
// the geometry into a propagation plan (delays and gains); no DSP state here.
//
// Coordinates are metres: x across, y along the main axis (west to east),
// z up. Volumes are axis-aligned boxes. A connection between two nodes of the
// same volume is always visible (a box is convex). A connection between nodes
// of two adjacent volumes is visible only through an opening: the segment must
// cross the shared face inside the opening rectangle. Volumes that do not share
// an opening cannot be connected directly. Without volumes, visibility is not
// checked.
#include "SdnMaterials.h"
#include "SdnTopology.h"
#include <array>
#include <string>
#include <vector>

namespace organ::sdn {

struct Vec3 {
    double x = 0, y = 0, z = 0;
    double operator[](int axis) const noexcept { return axis == 0 ? x : axis == 1 ? y : z; }
};
double distance(const Vec3 &a, const Vec3 &b) noexcept;

struct AcousticVolume {
    std::string name;
    Vec3 minimum, maximum;
    bool contains(const Vec3 &point, double tolerance = 1e-9) const noexcept;
};

// Rectangular aperture in the face shared by two adjacent volumes, such as the
// arch between nave and choir. normalAxis is 0, 1 or 2; `plane` is the face
// coordinate on that axis. minimum/maximum bound the rectangle on the two other
// axes; their normal-axis components are ignored.
struct AcousticOpening {
    std::string name;
    int firstVolume = 0, secondVolume = 1;
    int normalAxis = 1;
    double plane = 0;
    Vec3 minimum, maximum;
};

struct SdnNodePlacement {
    Vec3 position;
    int volume = -1; // index into SdnGeometry::volumes, -1 without volumes
    // Energy absorption coefficient of the surface the node stands for, per
    // octave band (0 <= alpha <= 0.99). Reflection amplitude is sqrt(1 - alpha).
    SdnBandArray absorption = materials::stone;
};

// Two spatial buses (left and right of the case) for each of up to ten zones
// (organ::maxZones: five divisions, C and C-sharp sides).
inline constexpr int maximumSdnSources = 20;

// First-order directivity: gain = omni + dipole * cos(angle to the axis). The
// axis is horizontal (azimuth in degrees, 0 = +x, 90 = +y). Omni is {1, 0};
// cardioid {0.5, 0.5}. Applied to the 1 / d gains, which are then normalised
// to unit energy again, so the pattern selects directions without changing the
// diffuse level (the engine keeps that in its microphone gains).
struct SdnDirectivity {
    double azimuthDegrees = 0;
    double omni = 1, dipole = 0;
    double gain(const Vec3 &from, const Vec3 &to) const noexcept;
};

struct SdnGeometry {
    std::vector<AcousticVolume> volumes;
    std::vector<AcousticOpening> openings;
    std::vector<SdnNodePlacement> nodes;
    // Each source (an organ zone or the summed excitation) injects into every
    // node with its own distance-dependent delay and gain.
    std::vector<Vec3> sources;
    // Optional, one per source; empty means omnidirectional sources.
    std::vector<SdnDirectivity> sourceDirectivity;
    Vec3 listenerLeft, listenerRight;
    SdnDirectivity listenerDirectivity[2];
    // false: injection and output delays are relative to the closest node (all
    // sources share one reference, both ears share another), so an external
    // predelay sets the onset. true: absolute propagation times from the
    // source positions and to the microphones, for use beside direct sound.
    bool absoluteDelays = false;
    double speedOfSound = 343;
    // Shorter connections are rejected: they would leave no room for the
    // all-pass diffuser inside the line and create very high modal density.
    double minimumConnectionLength = 1;
};

// Map the geometry linearly, axis by axis, so that the bounding box of its
// volumes (of its nodes without volumes) becomes [0, size]. Axis-aligned
// scaling keeps boxes, shared faces, openings and visibility. Sources and
// listeners are not moved: they are given in the target coordinates.
SdnGeometry scaleGeometry(const SdnGeometry &geometry, const Vec3 &size);

// True if the segment between the two nodes stays inside the volumes through
// at most one opening. Always true when the geometry has no volumes.
bool connectionVisible(const SdnGeometry &geometry, int firstNode, int secondNode);
// Index of the opening a connection between two volumes passes through; -1
// inside one volume, without volumes, or when no opening is crossed.
int connectionOpening(const SdnGeometry &geometry, int firstNode, int secondNode);
// Box surface (m2, openings included) and opening area (m2).
double volumeSurface(const AcousticVolume &volume) noexcept;
double openingArea(const AcousticOpening &opening) noexcept;

// Check node count, volumes, openings, node membership, connection lengths and
// visibility against the topology. Returns false with an English message.
bool validateGeometry(const SdnGeometry &geometry, const SdnTopology &topology,
                      std::string &error);

// Physical propagation, in samples, derived from the validated geometry.
struct SdnPropagationPlan {
    // One entry per directional line; both directions of an edge are equal.
    std::vector<double> lineLengthSamples;
    // [source][node]: relative to the closest source-node distance of all
    // sources (or absolute, see SdnGeometry::absoluteDelays). Gains have unit
    // energy per source, after directivity.
    std::vector<std::vector<double>> injectionDelaySamples, injectionGains;
    // [ear][node]: relative to the closest node of both ears (or absolute);
    // unit energy per ear, after directivity.
    std::array<std::vector<double>, 2> outputDelaySamples, outputGains;
};
SdnPropagationPlan planPropagation(const SdnGeometry &geometry, const SdnTopology &topology,
                                   double sampleRate);

} // namespace organ::sdn
