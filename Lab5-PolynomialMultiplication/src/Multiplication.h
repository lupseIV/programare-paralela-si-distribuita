#pragma once

#include <span>
#include <string_view>

#include "Polynomial.h"

enum class Algorithm { NaiveSequential, NaiveParallel, KaratsubaSequential, KaratsubaParallel };

constexpr Algorithm kAlgorithms[] = {Algorithm::NaiveSequential, Algorithm::NaiveParallel,
                                     Algorithm::KaratsubaSequential, Algorithm::KaratsubaParallel};

std::string_view name(Algorithm algorithm);

// Below this size Karatsuba falls back to the O(n^2) product (recursion is not worth it).
inline constexpr std::size_t kKaratsubaThreshold = 32;

// Regular O(n*m) product: c[i + j] += a[i] * b[j].
Poly multiplyNaiveSequential(std::span<const Coeff> a, std::span<const Coeff> b);

// Regular product; the coefficients of the result are split into nrThreads contiguous ranges with
// (about) the same number of multiplications. Each thread writes only its own range.
Poly multiplyNaiveParallel(std::span<const Coeff> a, std::span<const Coeff> b, unsigned nrThreads);

// Karatsuba, O(n^log2(3)) ~ O(n^1.585).
Poly multiplyKaratsubaSequential(std::span<const Coeff> a, std::span<const Coeff> b);

// Karatsuba; in the top `parallelDepth` levels of the recursion two of the three sub-products run on
// new threads (std::async) while the current thread computes the third.
Poly multiplyKaratsubaParallel(std::span<const Coeff> a, std::span<const Coeff> b,
                               unsigned parallelDepth);

struct ParallelConfig {
    unsigned nrThreads;      // naive parallel
    unsigned parallelDepth;  // Karatsuba parallel
};

// Default config for this machine: as many threads as hardware threads, and the smallest Karatsuba
// depth whose 3^depth leaf tasks cover all hardware threads.
ParallelConfig defaultParallelConfig();

Poly multiply(Algorithm algorithm, std::span<const Coeff> a, std::span<const Coeff> b,
              const ParallelConfig& config);
