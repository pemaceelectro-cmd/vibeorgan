#include "SdnGeometry.h"
#include <algorithm>
#include <cmath>

namespace organ::sdn {

namespace {
constexpr double faceTolerance = 1e-9;

bool finite(const Vec3 &v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

std::string nodeName(int node) {
    return "SDN node " + std::to_string(node);
}

// True if the opening joins the two volumes through a face they share.
bool openingOnSharedFace(const AcousticOpening &opening, const AcousticVolume &a,
                         const AcousticVolume &b) {
    const int axis = opening.normalAxis;
    const bool aBelow = std::abs(a.maximum[axis] - opening.plane) <= faceTolerance &&
                        std::abs(b.minimum[axis] - opening.plane) <= faceTolerance;
    const bool bBelow = std::abs(b.maximum[axis] - opening.plane) <= faceTolerance &&
                        std::abs(a.minimum[axis] - opening.plane) <= faceTolerance;
    if (!aBelow && !bBelow)
        return false;
    for (int other = 0; other < 3; ++other) {
        if (other == axis)
            continue;
        const double low = opening.minimum[other], high = opening.maximum[other];
        if (!(low < high))
            return false;
        if (low < std::max(a.minimum[other], b.minimum[other]) - faceTolerance ||
            high > std::min(a.maximum[other], b.maximum[other]) + faceTolerance)
            return false;
    }
    return true;
}

bool segmentCrossesOpening(const AcousticOpening &opening, const Vec3 &a, const Vec3 &b) {
    const int axis = opening.normalAxis;
    const double span = b[axis] - a[axis];
    if (std::abs(span) < 1e-12)
        return false;
    const double t = (opening.plane - a[axis]) / span;
    if (t < 0 || t > 1)
        return false;
    for (int other = 0; other < 3; ++other) {
        if (other == axis)
            continue;
        const double crossing = a[other] + t * (b[other] - a[other]);
        if (crossing < opening.minimum[other] - faceTolerance ||
            crossing > opening.maximum[other] + faceTolerance)
            return false;
    }
    return true;
}

// Unit-energy gains proportional to 1 / distance (spherical spreading), with
// distances below one metre clamped to avoid a single dominant node.
std::vector<double> spreadingGains(const std::vector<double> &distances) {
    std::vector<double> gains(distances.size());
    double energy = 0;
    for (std::size_t i = 0; i < distances.size(); ++i) {
        gains[i] = 1 / std::max(1., distances[i]);
        energy += gains[i] * gains[i];
    }
    const double scale = energy > 0 ? 1 / std::sqrt(energy) : 0;
    for (auto &gain : gains)
        gain *= scale;
    return gains;
}

std::vector<double> relativeDelays(const std::vector<double> &distances, double samplesPerMetre,
                                   bool absolute) {
    const double nearest =
        absolute ? 0. : *std::min_element(distances.begin(), distances.end());
    std::vector<double> delays(distances.size());
    for (std::size_t i = 0; i < distances.size(); ++i)
        delays[i] = (distances[i] - nearest) * samplesPerMetre;
    return delays;
}

// Apply a directivity to unit-energy gains and normalise them again. A pattern
// that rejects every node (a dipole broadside to all of them) keeps the omni gains.
void applyDirectivity(std::vector<double> &gains, const SdnDirectivity &pattern,
                      const Vec3 &position, const SdnGeometry &geometry) {
    if (pattern.omni == 1 && pattern.dipole == 0)
        return;
    std::vector<double> shaped(gains.size());
    double energy = 0;
    for (std::size_t node = 0; node < gains.size(); ++node) {
        shaped[node] = gains[node] * pattern.gain(position, geometry.nodes[node].position);
        energy += shaped[node] * shaped[node];
    }
    if (energy < 1e-12)
        return;
    const double scale = 1 / std::sqrt(energy);
    for (std::size_t node = 0; node < gains.size(); ++node)
        gains[node] = shaped[node] * scale;
}

bool validDirectivity(const SdnDirectivity &d) noexcept {
    return std::isfinite(d.azimuthDegrees) && d.omni >= 0 && d.omni <= 1 && d.dipole >= 0 &&
           d.dipole <= 1 && d.omni + d.dipole > 0;
}
} // namespace

double SdnDirectivity::gain(const Vec3 &from, const Vec3 &to) const noexcept {
    const double dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
    const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (length < 1e-9)
        return omni + dipole;
    constexpr double degrees = 3.14159265358979323846 / 180;
    const double cosine = (dx * std::cos(azimuthDegrees * degrees) +
                           dy * std::sin(azimuthDegrees * degrees)) / length;
    return omni + dipole * cosine;
}

double distance(const Vec3 &a, const Vec3 &b) noexcept {
    const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

bool AcousticVolume::contains(const Vec3 &point, double tolerance) const noexcept {
    for (int axis = 0; axis < 3; ++axis)
        if (point[axis] < minimum[axis] - tolerance || point[axis] > maximum[axis] + tolerance)
            return false;
    return true;
}

SdnGeometry scaleGeometry(const SdnGeometry &geometry, const Vec3 &size) {
    Vec3 low{1e300, 1e300, 1e300}, high{-1e300, -1e300, -1e300};
    const auto include = [&](const Vec3 &p) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    };
    for (const auto &volume : geometry.volumes) {
        include(volume.minimum);
        include(volume.maximum);
    }
    if (geometry.volumes.empty())
        for (const auto &node : geometry.nodes)
            include(node.position);
    double factor[3];
    for (int axis = 0; axis < 3; ++axis) {
        const double span = high[axis] - low[axis];
        factor[axis] = span > 1e-9 ? size[axis] / span : 1.;
    }
    const auto map = [&](const Vec3 &p) {
        return Vec3{(p.x - low.x) * factor[0], (p.y - low.y) * factor[1],
                    (p.z - low.z) * factor[2]};
    };
    SdnGeometry scaled = geometry;
    for (auto &volume : scaled.volumes) {
        volume.minimum = map(volume.minimum);
        volume.maximum = map(volume.maximum);
    }
    for (auto &opening : scaled.openings) {
        opening.minimum = map(opening.minimum);
        opening.maximum = map(opening.maximum);
        opening.plane = (opening.plane - low[opening.normalAxis]) * factor[opening.normalAxis];
    }
    for (auto &node : scaled.nodes)
        node.position = map(node.position);
    return scaled;
}

int connectionOpening(const SdnGeometry &geometry, int firstNode, int secondNode) {
    if (geometry.volumes.empty())
        return -1;
    const auto &a = geometry.nodes[firstNode], &b = geometry.nodes[secondNode];
    if (a.volume == b.volume)
        return -1;
    for (int index = 0; index < int(geometry.openings.size()); ++index) {
        const auto &opening = geometry.openings[index];
        const bool joins = (opening.firstVolume == a.volume && opening.secondVolume == b.volume) ||
                           (opening.firstVolume == b.volume && opening.secondVolume == a.volume);
        if (joins && segmentCrossesOpening(opening, a.position, b.position))
            return index;
    }
    return -1;
}

bool connectionVisible(const SdnGeometry &geometry, int firstNode, int secondNode) {
    if (geometry.volumes.empty())
        return true;
    if (geometry.nodes[firstNode].volume == geometry.nodes[secondNode].volume)
        return true;
    return connectionOpening(geometry, firstNode, secondNode) >= 0;
}

double volumeSurface(const AcousticVolume &volume) noexcept {
    const double x = volume.maximum.x - volume.minimum.x, y = volume.maximum.y - volume.minimum.y,
                 z = volume.maximum.z - volume.minimum.z;
    return 2 * (x * y + x * z + y * z);
}

double openingArea(const AcousticOpening &opening) noexcept {
    double area = 1;
    for (int axis = 0; axis < 3; ++axis)
        if (axis != opening.normalAxis)
            area *= opening.maximum[axis] - opening.minimum[axis];
    return area;
}

bool validateGeometry(const SdnGeometry &geometry, const SdnTopology &topology,
                      std::string &error) {
    if (int(geometry.nodes.size()) != topology.nodeCount()) {
        error = "SDN geometry has " + std::to_string(geometry.nodes.size()) +
                " nodes, the topology " + std::to_string(topology.nodeCount());
        return false;
    }
    if (!(geometry.speedOfSound > 100 && geometry.speedOfSound < 1000)) {
        error = "SDN speed of sound is outside 100..1000 m/s";
        return false;
    }
    if (!(geometry.minimumConnectionLength > 0)) {
        error = "SDN minimum connection length must be positive";
        return false;
    }
    if (geometry.sources.empty() || int(geometry.sources.size()) > maximumSdnSources) {
        error = "SDN geometry needs 1.." + std::to_string(maximumSdnSources) + " sources";
        return false;
    }
    for (const auto &source : geometry.sources)
        if (!finite(source)) {
            error = "SDN source position is not finite";
            return false;
        }
    if (!geometry.sourceDirectivity.empty() &&
        geometry.sourceDirectivity.size() != geometry.sources.size()) {
        error = "SDN source directivity count does not match the sources";
        return false;
    }
    for (const auto &pattern : geometry.sourceDirectivity)
        if (!validDirectivity(pattern)) {
            error = "SDN source directivity is invalid";
            return false;
        }
    if (!validDirectivity(geometry.listenerDirectivity[0]) ||
        !validDirectivity(geometry.listenerDirectivity[1])) {
        error = "SDN microphone directivity is invalid";
        return false;
    }
    if (!finite(geometry.listenerLeft) || !finite(geometry.listenerRight)) {
        error = "SDN listener position is not finite";
        return false;
    }
    const int volumeCount = int(geometry.volumes.size());
    for (const auto &volume : geometry.volumes)
        if (!finite(volume.minimum) || !finite(volume.maximum) ||
            !(volume.minimum.x < volume.maximum.x && volume.minimum.y < volume.maximum.y &&
              volume.minimum.z < volume.maximum.z)) {
            error = "SDN volume '" + volume.name + "' has an empty or invalid extent";
            return false;
        }
    for (const auto &opening : geometry.openings) {
        if (opening.normalAxis < 0 || opening.normalAxis > 2 || opening.firstVolume < 0 ||
            opening.secondVolume < 0 || opening.firstVolume >= volumeCount ||
            opening.secondVolume >= volumeCount || opening.firstVolume == opening.secondVolume) {
            error = "SDN opening '" + opening.name + "' names invalid volumes or axis";
            return false;
        }
        if (!openingOnSharedFace(opening, geometry.volumes[opening.firstVolume],
                                 geometry.volumes[opening.secondVolume])) {
            error = "SDN opening '" + opening.name +
                    "' does not lie inside a face shared by its two volumes";
            return false;
        }
    }
    for (int node = 0; node < topology.nodeCount(); ++node) {
        const auto &placement = geometry.nodes[node];
        if (!finite(placement.position)) {
            error = nodeName(node) + " position is not finite";
            return false;
        }
        for (double alpha : placement.absorption)
            if (!(alpha >= 0 && alpha <= .99)) {
                error = nodeName(node) + " absorption is outside 0..0.99";
                return false;
            }
        if (volumeCount == 0) {
            if (placement.volume != -1) {
                error = nodeName(node) + " names a volume, but the geometry has none";
                return false;
            }
            continue;
        }
        if (placement.volume < 0 || placement.volume >= volumeCount) {
            error = nodeName(node) + " names a missing volume";
            return false;
        }
        if (!geometry.volumes[placement.volume].contains(placement.position)) {
            error = nodeName(node) + " lies outside volume '" +
                    geometry.volumes[placement.volume].name + "'";
            return false;
        }
    }
    for (const auto &edge : topology.edges()) {
        const double length =
            distance(geometry.nodes[edge.first].position, geometry.nodes[edge.second].position);
        const std::string label = std::to_string(edge.first) + "-" + std::to_string(edge.second);
        if (length < geometry.minimumConnectionLength) {
            error = "SDN connection " + label + " is shorter than the minimum length";
            return false;
        }
        if (!connectionVisible(geometry, edge.first, edge.second)) {
            error = "SDN connection " + label + " is not visible through the geometry";
            return false;
        }
    }
    return true;
}

SdnPropagationPlan planPropagation(const SdnGeometry &geometry, const SdnTopology &topology,
                                   double sampleRate) {
    const double samplesPerMetre = sampleRate / geometry.speedOfSound;
    SdnPropagationPlan plan;
    plan.lineLengthSamples.resize(topology.lineCount());
    for (int e = 0; e < topology.edgeCount(); ++e) {
        const auto &edge = topology.edges()[e];
        const double length =
            distance(geometry.nodes[edge.first].position, geometry.nodes[edge.second].position) *
            samplesPerMetre;
        plan.lineLengthSamples[2 * e] = plan.lineLengthSamples[2 * e + 1] = length;
    }
    const int nodeCount = topology.nodeCount(), sourceCount = int(geometry.sources.size());
    // All sources share one reference so that their relative timing remains.
    std::vector<double> allSources;
    for (const auto &source : geometry.sources)
        for (int node = 0; node < nodeCount; ++node)
            allSources.push_back(distance(source, geometry.nodes[node].position));
    const auto sourceDelays = relativeDelays(allSources, samplesPerMetre, geometry.absoluteDelays);
    for (int source = 0; source < sourceCount; ++source) {
        const auto begin = allSources.begin() + source * nodeCount;
        plan.injectionDelaySamples.emplace_back(sourceDelays.begin() + source * nodeCount,
                                                sourceDelays.begin() + (source + 1) * nodeCount);
        auto gains = spreadingGains(std::vector<double>(begin, begin + nodeCount));
        if (source < int(geometry.sourceDirectivity.size()))
            applyDirectivity(gains, geometry.sourceDirectivity[source], geometry.sources[source],
                             geometry);
        plan.injectionGains.push_back(std::move(gains));
    }
    // Both ears share one reference so the interaural time difference remains.
    const Vec3 ears[2] = {geometry.listenerLeft, geometry.listenerRight};
    std::vector<double> bothEars;
    for (int ear = 0; ear < 2; ++ear)
        for (int node = 0; node < nodeCount; ++node)
            bothEars.push_back(distance(ears[ear], geometry.nodes[node].position));
    const auto shared = relativeDelays(bothEars, samplesPerMetre, geometry.absoluteDelays);
    for (int ear = 0; ear < 2; ++ear) {
        const auto begin = bothEars.begin() + ear * nodeCount;
        plan.outputDelaySamples[ear].assign(shared.begin() + ear * nodeCount,
                                            shared.begin() + (ear + 1) * nodeCount);
        plan.outputGains[ear] = spreadingGains(std::vector<double>(begin, begin + nodeCount));
        applyDirectivity(plan.outputGains[ear], geometry.listenerDirectivity[ear], ears[ear],
                         geometry);
    }
    return plan;
}

} // namespace organ::sdn
