#pragma once
// Lossless scattering at an SDN node and energy-normalised injection.
//
// A node with k connections scatters its k incoming waves with the Householder
// matrix S = (2 / k) 1 1^T - I. S is symmetric and orthogonal (S^T S = I) for
// every k >= 1, so the outgoing energy equals the incoming energy. It is
// evaluated in O(k): out_i = (2 / k) sum(in) - in_i, where (2 / k) sum(in) is
// the node pressure.
//
// A source sample u entering a node is spread over its k incoming waves with
// weight 1 / sqrt(k): the injection vector has unit norm, so the injected
// energy is u^2 whatever the node degree.
#include <cmath>
#include <vector>

namespace organ::sdn {

inline double householderNodePressure(const double *incoming, int degree) noexcept {
    double sum = 0;
    for (int port = 0; port < degree; ++port)
        sum += incoming[port];
    return 2 * sum / degree;
}

// Returns the node pressure. `outgoing` may alias `incoming`.
inline double householderScatter(const double *incoming, double *outgoing, int degree) noexcept {
    const double pressure = householderNodePressure(incoming, degree);
    for (int port = 0; port < degree; ++port)
        outgoing[port] = pressure - incoming[port];
    return pressure;
}

inline double injectionPortGain(int degree) noexcept {
    return 1 / std::sqrt(double(degree));
}

// Dense row-major matrix, for tests and diagnostics only.
inline std::vector<double> householderMatrix(int degree) {
    std::vector<double> matrix(std::size_t(degree) * degree);
    for (int row = 0; row < degree; ++row)
        for (int column = 0; column < degree; ++column)
            matrix[std::size_t(row) * degree + column] = 2. / degree - (row == column ? 1 : 0);
    return matrix;
}

} // namespace organ::sdn
