#pragma once

#include <random>
#include <string>
#include <string_view>

#include "Multiplication.h"

class BigNumber {
public:
    static constexpr Coeff kBase = 10000;
    static constexpr int kBaseDigits = 4;

    BigNumber() = default;
    explicit BigNumber(std::string_view decimal);

    static BigNumber random(std::size_t decimalDigits, std::mt19937_64& rng);

    [[nodiscard]] std::string toString() const;
    [[nodiscard]] std::size_t partCount() const { return parts_.size(); }

    [[nodiscard]] BigNumber multiply(const BigNumber& other, Algorithm algorithm,
                                     const ParallelConfig& config) const;

    bool operator==(const BigNumber&) const = default;

private:
    explicit BigNumber(Poly parts);
    void normalize();  // carry propagation + strip leading zero parts

    Poly parts_;  // empty == 0
};
