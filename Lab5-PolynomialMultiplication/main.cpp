#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "src/BigNumber.h"
#include "src/Multiplication.h"

namespace {

Poly randomPoly(std::size_t size, std::mt19937_64& rng) {
    std::uniform_int_distribution<Coeff> dist(-100, 100);
    Poly p(size);
    for (auto& c : p) c = dist(rng);
    return p;
}

struct Timing {
    double minMs;
    double avgMs;
};

template <typename Fn>
auto measure(unsigned runs, Fn&& fn, Timing& timing) {
    using Clock = std::chrono::steady_clock;
    decltype(fn()) result{};
    double best = 1e300, sum = 0;
    for (unsigned r = 0; r < runs; ++r) {
        const auto start = Clock::now();
        result = fn();
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        best = std::min(best, ms);
        sum += ms;
    }
    timing = {best, sum / runs};
    return result;
}

std::string paramOf(Algorithm algorithm, const ParallelConfig& config) {
    switch (algorithm) {
        case Algorithm::NaiveParallel: return std::to_string(config.nrThreads) + " threads";
        case Algorithm::KaratsubaParallel: return "depth " + std::to_string(config.parallelDepth);
        default: return "-";
    }
}

class Report {
public:
    explicit Report(const std::string& path) : csv_(path) {
        csv_ << "experiment,size,algorithm,param,min_ms,avg_ms,correct\n";
    }

    void row(std::string_view experiment, std::size_t size, std::string_view algorithm,
             const std::string& param, const Timing& t, bool correct) {
        csv_ << experiment << ',' << size << ',' << algorithm << ',' << param << ',' << t.minMs
             << ',' << t.avgMs << ',' << (correct ? "yes" : "NO") << '\n';
        std::cout << "  " << std::left << std::setw(10) << size << std::setw(15) << algorithm
                  << std::setw(12) << param << std::right << std::fixed << std::setprecision(2)
                  << std::setw(12) << t.minMs << std::setw(12) << t.avgMs << "   "
                  << (correct ? "ok" : "WRONG") << '\n';
        allCorrect_ = allCorrect_ && correct;
    }

    static void header(std::string_view title) {
        std::cout << "\n=== " << title << " ===\n"
                  << "  " << std::left << std::setw(10) << "size" << std::setw(15) << "algorithm"
                  << std::setw(12) << "param" << std::right << std::setw(12) << "min ms"
                  << std::setw(12) << "avg ms" << "   check\n";
    }

    [[nodiscard]] bool allCorrect() const { return allCorrect_; }

private:
    std::ofstream csv_;
    bool allCorrect_ = true;
};
int runBenchmark(unsigned runs) {
    const ParallelConfig config = defaultParallelConfig();
    std::cout << "hardware threads: " << std::thread::hardware_concurrency()
              << ", naive-par threads: " << config.nrThreads
              << ", karatsuba-par depth: " << config.parallelDepth << ", runs: " << runs << '\n';

    Report report("results.csv");
    std::mt19937_64 rng(42);

    // 1. The four variants on polynomials of growing size.
    Report::header("polynomials: the 4 variants");
    for (const std::size_t n : {1000u, 5000u, 20000u, 50000u, 100000u}) {
        const Poly a = randomPoly(n, rng), b = randomPoly(n, rng);
        Poly expected;
        for (const Algorithm alg : kAlgorithms) {
            Timing t{};
            const Poly r = measure(runs, [&] { return multiply(alg, a, b, config); }, t);
            if (alg == Algorithm::NaiveSequential) expected = r;
            report.row("poly", n, name(alg), paramOf(alg, config), t, r == expected);
        }
    }

    // 2. How the parallel variants scale with the amount of parallelism.
    {
        const std::size_t n = 50000;
        const Poly a = randomPoly(n, rng), b = randomPoly(n, rng);
        const Poly expected = multiplyKaratsubaSequential(a, b);

        Report::header("naive-par: number of threads (n = 50000)");
        for (const unsigned threads : {1u, 2u, 4u, 6u, 8u, 12u, 16u, 24u, 48u}) {
            const ParallelConfig c{threads, 0};
            Timing t{};
            const Poly r = measure(runs, [&] { return multiplyNaiveParallel(a, b, threads); }, t);
            report.row("naive-threads", n, "naive-par", paramOf(Algorithm::NaiveParallel, c), t,
                       r == expected);
        }

        Report::header("karatsuba-par: parallel depth (n = 50000), 3^depth tasks");
        for (const unsigned depth : {0u, 1u, 2u, 3u, 4u, 5u, 6u}) {
            const ParallelConfig c{0, depth};
            Timing t{};
            const Poly r =
                measure(runs, [&] { return multiplyKaratsubaParallel(a, b, depth); }, t);
            report.row("karatsuba-depth", n, "karatsuba-par",
                       paramOf(Algorithm::KaratsubaParallel, c), t, r == expected);
        }
    }

    // 3. Bonus: big numbers (size = number of decimal digits of each operand).
    Report::header("big numbers: the 4 variants (size = decimal digits)");
    for (const std::size_t digits : {10000u, 100000u, 400000u}) {
        const BigNumber x = BigNumber::random(digits, rng), y = BigNumber::random(digits, rng);
        BigNumber expected;
        for (const Algorithm alg : kAlgorithms) {
            Timing t{};
            const BigNumber r = measure(runs, [&] { return x.multiply(y, alg, config); }, t);
            if (alg == Algorithm::NaiveSequential) expected = r;
            report.row("bignum", digits, name(alg), paramOf(alg, config), t, r == expected);
        }
    }

    std::cout << "\nresults written to results.csv; "
              << (report.allCorrect() ? "all results correct\n" : "SOME RESULTS WRONG\n");
    return report.allCorrect() ? 0 : 1;
}

}  // namespace

int main() {
    return runBenchmark(3);
}
