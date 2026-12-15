#include "FastTanh.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
int main() {
    double error = 0, previous = -1;
    for (int i = 0; i <= 400000; ++i) {
        double x = -20. + i * .0001, y = organ::fastTanh(x);
        if (!std::isfinite(y) || std::abs(y) > 1 || y < previous - 1e-14 ||
            y != -organ::fastTanh(-x))
            return 1;
        previous = y;
        error = std::max(error, std::abs(y - std::tanh(x)));
    }
    if (error > 3.5e-8 || !std::isnan(organ::fastTanh(std::numeric_limits<double>::quiet_NaN())) ||
        !std::signbit(organ::fastTanh(-0.)))
        return 2;
    std::cout << "Maximum absolute error: " << error << '\n';
}
