#include "Multiplication.h"

#include <algorithm>
#include <future>
#include <thread>
#include <vector>

std::string_view name(Algorithm algorithm) {
    switch (algorithm) {
        case Algorithm::NaiveSequential: return "naive-seq";
        case Algorithm::NaiveParallel: return "naive-par";
        case Algorithm::KaratsubaSequential: return "karatsuba-seq";
        case Algorithm::KaratsubaParallel: return "karatsuba-par";
    }
    return "?";
}

namespace {

// Adds into c[kBegin, kEnd) every product a[i] * b[j] with kBegin <= i + j < kEnd.
// Iterating i outside and j inside keeps both b and c accessed sequentially.
void accumulateRange(std::span<const Coeff> a, std::span<const Coeff> b, Coeff* c,
                     std::size_t kBegin, std::size_t kEnd) {
    for (std::size_t i = 0; i < a.size() && i < kEnd; ++i) {
        const std::size_t jBegin = kBegin > i ? kBegin - i : 0;
        const std::size_t jEnd = std::min(b.size(), kEnd - i);
        const Coeff ai = a[i];
        Coeff* ci = c + i;
        for (std::size_t j = jBegin; j < jEnd; ++j) ci[j] += ai * b[j];
    }
}

// Number of products a[i] * b[j] with i + j == k.
std::size_t termsOf(std::size_t k, std::size_t n, std::size_t m) {
    const std::size_t lo = k + 1 > m ? k + 1 - m : 0;
    const std::size_t hi = std::min(k, n - 1);
    return hi - lo + 1;
}

// Equal-length operands (|a| == |b| == n), result has 2n - 1 coefficients.
Poly karatsuba(std::span<const Coeff> a, std::span<const Coeff> b, unsigned parallelDepth) {
    const std::size_t n = a.size();
    if (n <= kKaratsubaThreshold) return multiplyNaiveSequential(a, b);

    // a = a0 + a1 * x^m, b = b0 + b1 * x^m
    const std::size_t m = n / 2;
    const auto a0 = a.first(m), a1 = a.subspan(m);
    const auto b0 = b.first(m), b1 = b.subspan(m);

    Poly sa(a1.begin(), a1.end()), sb(b1.begin(), b1.end());
    for (std::size_t i = 0; i < m; ++i) {
        sa[i] += a0[i];
        sb[i] += b0[i];
    }

    Poly z0, z1, z2;
    if (parallelDepth > 0) {
        auto f0 = std::async(std::launch::async, karatsuba, a0, b0, parallelDepth - 1);
        auto f2 = std::async(std::launch::async, karatsuba, a1, b1, parallelDepth - 1);
        z1 = karatsuba(sa, sb, parallelDepth - 1);
        z0 = f0.get();
        z2 = f2.get();
    } else {
        z0 = karatsuba(a0, b0, 0);
        z2 = karatsuba(a1, b1, 0);
        z1 = karatsuba(sa, sb, 0);
    }

    // a*b = z0 + (z1 - z0 - z2) x^m + z2 x^2m
    Poly result(2 * n - 1, 0);
    for (std::size_t i = 0; i < z0.size(); ++i) {
        result[i] += z0[i];
        z1[i] -= z0[i];
    }
    for (std::size_t i = 0; i < z2.size(); ++i) {
        result[i + 2 * m] += z2[i];
        z1[i] -= z2[i];
    }
    for (std::size_t i = 0; i < z1.size(); ++i) result[i + m] += z1[i];
    return result;
}

Poly karatsubaTop(std::span<const Coeff> a, std::span<const Coeff> b, unsigned parallelDepth) {
    if (a.empty() || b.empty()) return {};
    const std::size_t n = std::max(a.size(), b.size());
    Poly pa(a.begin(), a.end()), pb(b.begin(), b.end());
    pa.resize(n, 0);
    pb.resize(n, 0);
    Poly result = karatsuba(pa, pb, parallelDepth);
    result.resize(a.size() + b.size() - 1);
    return result;
}

}  // namespace

Poly multiplyNaiveSequential(std::span<const Coeff> a, std::span<const Coeff> b) {
    if (a.empty() || b.empty()) return {};
    Poly c(a.size() + b.size() - 1, 0);
    accumulateRange(a, b, c.data(), 0, c.size());
    return c;
}

Poly multiplyNaiveParallel(std::span<const Coeff> a, std::span<const Coeff> b, unsigned nrThreads) {
    if (a.empty() || b.empty()) return {};
    const std::size_t resultSize = a.size() + b.size() - 1;
    Poly c(resultSize, 0);
    nrThreads = std::max(1u, nrThreads);

    // Coefficients in the middle of c have many more terms than the ones at the ends, so cutting c
    // into equal-length ranges would give the middle threads most of the work. Instead cut where
    // the running number of products reaches total * t / nrThreads.
    const std::size_t total = a.size() * b.size();
    std::vector<std::size_t> cuts{0};
    std::size_t done = 0;
    for (std::size_t k = 0; k < resultSize && cuts.size() < nrThreads; ++k) {
        done += termsOf(k, a.size(), b.size());
        if (done * nrThreads >= total * cuts.size()) cuts.push_back(k + 1);
    }
    cuts.push_back(resultSize);

    // Ranges are disjoint and a, b are read-only, so no locking is needed; join() is the only
    // synchronization
    std::vector<std::thread> threads;
    for (std::size_t t = 0; t + 1 < cuts.size(); ++t) {
        if (cuts[t] == cuts[t + 1]) continue;
        threads.emplace_back(accumulateRange, a, b, c.data(), cuts[t], cuts[t + 1]);
    }
    for (auto& th : threads) th.join();
    return c;
}

Poly multiplyKaratsubaSequential(std::span<const Coeff> a, std::span<const Coeff> b) {
    return karatsubaTop(a, b, 0);
}

Poly multiplyKaratsubaParallel(std::span<const Coeff> a, std::span<const Coeff> b,
                               unsigned parallelDepth) {
    return karatsubaTop(a, b, parallelDepth);
}

ParallelConfig defaultParallelConfig() {
    const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
    unsigned depth = 0;
    for (unsigned leaves = 1; leaves < hw; leaves *= 3) ++depth;
    return {hw, depth};
}

Poly multiply(Algorithm algorithm, std::span<const Coeff> a, std::span<const Coeff> b,
              const ParallelConfig& config) {
    switch (algorithm) {
        case Algorithm::NaiveSequential: return multiplyNaiveSequential(a, b);
        case Algorithm::NaiveParallel: return multiplyNaiveParallel(a, b, config.nrThreads);
        case Algorithm::KaratsubaSequential: return multiplyKaratsubaSequential(a, b);
        case Algorithm::KaratsubaParallel:
            return multiplyKaratsubaParallel(a, b, config.parallelDepth);
    }
    return {};
}
