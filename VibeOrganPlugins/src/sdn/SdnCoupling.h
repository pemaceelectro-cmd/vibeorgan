#pragma once
// Coupled volumes in the scattering delay network (after the coupled-volume
// SDN of Atalay et al., IEEE/ACM TASLP 2022): every opening between two
// volumes gets its own port weight, derived from its area.
//
// A node scatters with S = 2 v v^T / |v|^2 - I, where v holds one weight per
// port (the square root of a relative admittance). S is a Householder
// reflection, hence orthogonal: the junction stays lossless. With all weights
// equal to one it is the classic S = (2 / k) 1 1^T - I.
//
// Ports inside a volume keep the weight 1. The ports of a volume that cross an
// opening O share one weight x, chosen so that a wave arriving at a node of
// that volume from inside leaves through O with the probability a sound ray of
// statistical room acoustics has of hitting the opening: area(O) / surface of
// the volume. In the incoherent energy model a wave arriving on an inside port
// leaves through a port of weight x with probability 4 x / |v|^2; the average
// over the nodes of the volume is solved for x. The connection graph is the
// widest coupling: x never exceeds 1.
#include "SdnGeometry.h"
#include "SdnTopology.h"
#include <vector>

namespace organ::sdn {

struct SdnCoupling {
    // One weight per flat port (SdnTopology::portBase); empty when every
    // weight is 1 (no volume, or a single volume, or weighting disabled).
    std::vector<double> portWeight;
    // Group of every node: one group per volume holding nodes, in volume
    // order; a single group without volumes.
    std::vector<int> nodeGroup;
    std::vector<int> groupVolume; // volume index of each group (-1 without volumes)
    int groupCount() const noexcept { return int(groupVolume.size()); }
    double weight(const SdnTopology &topology, int node, int port) const noexcept {
        return portWeight.empty() ? 1. : portWeight[topology.portBase(node) + port];
    }
};

inline constexpr double sdnMinimumApertureWeight = 1e-3;

// The geometry and topology must be valid (validateGeometry).
SdnCoupling computeSdnCoupling(const SdnGeometry &geometry, const SdnTopology &topology,
                               bool apertureWeights);

// Probability that a wave arriving at `node` on a port of weight 1 leaves
// through the ports of opening `opening` (incoherent energy model).
double sdnOpeningExitProbability(const SdnGeometry &geometry, const SdnTopology &topology,
                                 const SdnCoupling &coupling, int node, int opening);

} // namespace organ::sdn
