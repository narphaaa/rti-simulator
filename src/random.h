// ============================================================================
// random.h - Repeatable Random Numbers
// ============================================================================
// std::mt19937_64 produces the same numbers everywhere, but the standard
// distributions built on top of it don't: std::normal_distribution gives
// different values on Linux, macOS and Windows for the same seed. doing the
// last step by hand means a seed reproduces the same experiment on any
// machine, and in the browser.
// ============================================================================

#ifndef RANDOM_H
#define RANDOM_H

#include <cmath>
#include <cstdint>
#include <random>

class Random {
public:
    explicit Random(std::uint64_t seed) : engine_(seed) {}

    // uniform in [low, high), using the top 53 bits (a double's precision)
    double uniform(double low = 0.0, double high = 1.0) {
        return low + (high - low) * static_cast<double>(engine_() >> 11) * 0x1.0p-53;
    }

    // gaussian with mean 0, from the Box-Muller transform
    double normal(double stddev) {
        const double radius = std::sqrt(-2.0 * std::log(1.0 - uniform()));
        return stddev * radius * std::cos(6.283185307179586 * uniform());
    }

private:
    std::mt19937_64 engine_;
};

#endif // RANDOM_H
