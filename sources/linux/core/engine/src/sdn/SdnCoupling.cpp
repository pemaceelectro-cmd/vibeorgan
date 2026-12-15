#include "SdnCoupling.h"
#include <algorithm>
#include <cmath>

namespace organ::sdn {

double sdnOpeningExitProbability(const SdnGeometry &geometry, const SdnTopology &topology,
                                 const SdnCoupling &coupling, int node, int opening) {
    double norm = 0, through = 0;
    for (int port = 0; port < topology.degree(node); ++port) {
        const double v = coupling.weight(topology, node, port);
        norm += v * v;
        if (connectionOpening(geometry, node, topology.neighbour(node, port)) == opening)
            through += v * v;
    }
    return norm > 0 ? 4 * through / (norm * norm) : 0.;
}

SdnCoupling computeSdnCoupling(const SdnGeometry &geometry, const SdnTopology &topology,
                               bool apertureWeights) {
    SdnCoupling coupling;
    const int nodeCount = topology.nodeCount();
    coupling.nodeGroup.assign(nodeCount, 0);
    if (geometry.volumes.empty()) {
        coupling.groupVolume = {-1};
        return coupling;
    }
    std::vector<int> groupOf(geometry.volumes.size(), -1);
    for (int node = 0; node < nodeCount; ++node) {
        const int volume = geometry.nodes[node].volume;
        if (groupOf[volume] < 0) {
            groupOf[volume] = 0; // marked; numbered below in volume order
        }
    }
    for (int volume = 0; volume < int(geometry.volumes.size()); ++volume)
        if (groupOf[volume] >= 0) {
            groupOf[volume] = coupling.groupCount();
            coupling.groupVolume.push_back(volume);
        }
    for (int node = 0; node < nodeCount; ++node)
        coupling.nodeGroup[node] = groupOf[geometry.nodes[node].volume];
    if (!apertureWeights || coupling.groupCount() < 2)
        return coupling;

    // Opening of every port (-1 inside a volume).
    const int ports = topology.portTotal();
    std::vector<int> portOpening(ports, -1);
    bool crossing = false;
    for (int node = 0; node < nodeCount; ++node)
        for (int port = 0; port < topology.degree(node); ++port) {
            const int opening = connectionOpening(geometry, node, topology.neighbour(node, port));
            portOpening[topology.portBase(node) + port] = opening;
            crossing |= opening >= 0;
        }
    if (!crossing)
        return coupling;

    // One unknown per (opening, side): side 0 is the opening's first volume.
    const int openings = int(geometry.openings.size());
    std::vector<double> x(2 * std::size_t(openings), 1.);
    coupling.portWeight.assign(ports, 1.);
    auto apply = [&] {
        for (int node = 0; node < nodeCount; ++node)
            for (int port = 0; port < topology.degree(node); ++port) {
                const int index = topology.portBase(node) + port;
                const int opening = portOpening[index];
                if (opening < 0)
                    continue;
                const int side =
                    geometry.openings[opening].firstVolume == geometry.nodes[node].volume ? 0 : 1;
                coupling.portWeight[index] = std::sqrt(x[2 * std::size_t(opening) + side]);
            }
    };
    // Mean exit probability through `opening` over the nodes of `volume`.
    auto meanExit = [&](int opening, int volume) {
        double sum = 0;
        int members = 0;
        for (int node = 0; node < nodeCount; ++node)
            if (geometry.nodes[node].volume == volume) {
                sum += sdnOpeningExitProbability(geometry, topology, coupling, node, opening);
                ++members;
            }
        return members ? sum / members : 0.;
    };
    // Gauss-Seidel over the openings: each weight changes the norms that the
    // other openings of the same nodes see.
    for (int sweep = 0; sweep < 12; ++sweep)
        for (int opening = 0; opening < openings; ++opening)
            for (int side = 0; side < 2; ++side) {
                const auto &o = geometry.openings[opening];
                const int volume = side == 0 ? o.firstVolume : o.secondVolume;
                const double target = openingArea(o) / volumeSurface(geometry.volumes[volume]);
                double &weight = x[2 * std::size_t(opening) + side];
                // The exit probability rises with the weight below 1 (each node
                // keeps at least one inside port); bisect on a log scale.
                weight = 1;
                apply();
                if (meanExit(opening, volume) <= target)
                    continue;
                double low = std::log(sdnMinimumApertureWeight), high = 0;
                for (int iteration = 0; iteration < 40; ++iteration) {
                    const double middle = .5 * (low + high);
                    weight = std::exp(middle);
                    apply();
                    (meanExit(opening, volume) > target ? high : low) = middle;
                }
                weight = std::exp(.5 * (low + high));
                apply();
            }
    return coupling;
}

} // namespace organ::sdn
