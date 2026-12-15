#pragma once
// Undirected connection graph of the scattering delay network (SDN).
// Topology only: no positions, no delays and no signal processing.
//
// Every undirected connection (edge) owns two directional delay lines:
// line 2 * e carries waves from edge.first to edge.second, line 2 * e + 1 the
// reverse direction, so reverseLine(line) == line ^ 1.
// Each node numbers its connections as ports. For a given port the incoming
// and outgoing lines lead to the same neighbour:
// outgoingLine(node, port) == reverseLine(incomingLine(node, port)).
#include <string>
#include <vector>

namespace organ::sdn {

struct SdnEdge {
    int first = 0, second = 0;
};

struct SdnTopologyLimits {
    int minimumNodeCount = 2;
    int maximumNodeCount = 64;
    // A node of degree one reflects its only wave back unchanged; degree two
    // only swaps two waves. Two is accepted, diffusion needs three or more.
    int minimumDegree = 2;
    int maximumDegree = 8;
};

class SdnTopology {
public:
    // Validate and build. On failure, returns false, leaves `topology` unchanged
    // and describes the first problem found in `error`.
    static bool build(int nodeCount, const std::vector<SdnEdge> &edges, SdnTopology &topology,
                      std::string &error, const SdnTopologyLimits &limits = {});
    // Breadth-first connectivity test. Out-of-range endpoints make it false.
    static bool isConnected(int nodeCount, const std::vector<SdnEdge> &edges);

    int nodeCount() const noexcept { return nodeCount_; }
    int edgeCount() const noexcept { return int(edges_.size()); }
    int lineCount() const noexcept { return 2 * int(edges_.size()); }
    const std::vector<SdnEdge> &edges() const noexcept { return edges_; }
    int degree(int node) const noexcept { return portOffset_[node + 1] - portOffset_[node]; }
    int maximumDegree() const noexcept { return maximumDegree_; }
    bool fullyConnected() const noexcept {
        return edgeCount() == nodeCount_ * (nodeCount_ - 1) / 2;
    }

    static int reverseLine(int line) noexcept { return line ^ 1; }
    static int lineEdge(int line) noexcept { return line >> 1; }
    int lineSource(int line) const noexcept {
        const auto &edge = edges_[line >> 1];
        return line & 1 ? edge.second : edge.first;
    }
    int lineTarget(int line) const noexcept {
        const auto &edge = edges_[line >> 1];
        return line & 1 ? edge.first : edge.second;
    }

    int incomingLine(int node, int port) const noexcept {
        return incoming_[portOffset_[node] + port];
    }
    int outgoingLine(int node, int port) const noexcept {
        return outgoing_[portOffset_[node] + port];
    }
    int neighbour(int node, int port) const noexcept {
        return neighbours_[portOffset_[node] + port];
    }
    // Flat port index, for per-port arrays sized portTotal().
    int portBase(int node) const noexcept { return portOffset_[node]; }
    int portTotal() const noexcept { return portOffset_.empty() ? 0 : portOffset_.back(); }

private:
    int nodeCount_ = 0, maximumDegree_ = 0;
    std::vector<SdnEdge> edges_;
    std::vector<int> portOffset_, incoming_, outgoing_, neighbours_;
};

} // namespace organ::sdn
