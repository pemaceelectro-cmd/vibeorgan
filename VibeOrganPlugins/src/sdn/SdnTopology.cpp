#include "SdnTopology.h"
#include <algorithm>
#include <set>
#include <utility>

namespace organ::sdn {

bool SdnTopology::isConnected(int nodeCount, const std::vector<SdnEdge> &edges) {
    if (nodeCount <= 0)
        return false;
    std::vector<std::vector<int>> adjacency(nodeCount);
    for (const auto &edge : edges) {
        if (edge.first < 0 || edge.second < 0 || edge.first >= nodeCount ||
            edge.second >= nodeCount)
            return false;
        adjacency[edge.first].push_back(edge.second);
        adjacency[edge.second].push_back(edge.first);
    }
    std::vector<char> visited(nodeCount, 0);
    std::vector<int> queue{0};
    visited[0] = 1;
    for (std::size_t head = 0; head < queue.size(); ++head)
        for (int next : adjacency[queue[head]])
            if (!visited[next]) {
                visited[next] = 1;
                queue.push_back(next);
            }
    return int(queue.size()) == nodeCount;
}

bool SdnTopology::build(int nodeCount, const std::vector<SdnEdge> &edges, SdnTopology &topology,
                        std::string &error, const SdnTopologyLimits &limits) {
    if (nodeCount < limits.minimumNodeCount || nodeCount > limits.maximumNodeCount) {
        error = "SDN node count " + std::to_string(nodeCount) + " is outside " +
                std::to_string(limits.minimumNodeCount) + ".." +
                std::to_string(limits.maximumNodeCount);
        return false;
    }
    std::set<std::pair<int, int>> seen;
    std::vector<int> degrees(nodeCount, 0);
    for (const auto &edge : edges) {
        if (edge.first < 0 || edge.second < 0 || edge.first >= nodeCount ||
            edge.second >= nodeCount) {
            error = "SDN connection " + std::to_string(edge.first) + "-" +
                    std::to_string(edge.second) + " names a missing node";
            return false;
        }
        if (edge.first == edge.second) {
            error = "SDN connection " + std::to_string(edge.first) + " connects a node to itself";
            return false;
        }
        const auto key = std::minmax(edge.first, edge.second);
        if (!seen.insert(key).second) {
            error = "SDN connection " + std::to_string(key.first) + "-" +
                    std::to_string(key.second) + " is duplicated";
            return false;
        }
        ++degrees[edge.first];
        ++degrees[edge.second];
    }
    for (int node = 0; node < nodeCount; ++node)
        if (degrees[node] < limits.minimumDegree || degrees[node] > limits.maximumDegree) {
            error = "SDN node " + std::to_string(node) + " has " + std::to_string(degrees[node]) +
                    " connections, outside " + std::to_string(limits.minimumDegree) + ".." +
                    std::to_string(limits.maximumDegree);
            return false;
        }
    if (!isConnected(nodeCount, edges)) {
        error = "SDN graph is not connected";
        return false;
    }

    SdnTopology built;
    built.nodeCount_ = nodeCount;
    built.edges_ = edges;
    built.portOffset_.assign(nodeCount + 1, 0);
    for (int node = 0; node < nodeCount; ++node)
        built.portOffset_[node + 1] = built.portOffset_[node] + degrees[node];
    const int total = built.portOffset_.back();
    built.incoming_.assign(total, -1);
    built.outgoing_.assign(total, -1);
    built.neighbours_.assign(total, -1);
    std::vector<int> fill(nodeCount, 0);
    // Ports follow the edge order, which keeps the layout deterministic.
    for (int e = 0; e < int(edges.size()); ++e) {
        const int a = edges[e].first, b = edges[e].second;
        const int forward = 2 * e, backward = 2 * e + 1;
        const int portA = built.portOffset_[a] + fill[a]++;
        built.outgoing_[portA] = forward;
        built.incoming_[portA] = backward;
        built.neighbours_[portA] = b;
        const int portB = built.portOffset_[b] + fill[b]++;
        built.outgoing_[portB] = backward;
        built.incoming_[portB] = forward;
        built.neighbours_[portB] = a;
    }
    built.maximumDegree_ = *std::max_element(degrees.begin(), degrees.end());
    topology = std::move(built);
    return true;
}

} // namespace organ::sdn
