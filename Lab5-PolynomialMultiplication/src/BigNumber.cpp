#include "BigNumber.h"

#include <algorithm>
#include <stdexcept>

BigNumber::BigNumber(std::string_view decimal) {
    for (char ch : decimal)
        if (ch < '0' || ch > '9') throw std::invalid_argument("BigNumber: not a decimal number");

    // Cut the string into groups of 4 digits from the right.
    for (std::size_t end = decimal.size(); end > 0;) {
        const std::size_t begin = end >= kBaseDigits ? end - kBaseDigits : 0;
        Coeff part = 0;
        for (std::size_t i = begin; i < end; ++i) part = part * 10 + (decimal[i] - '0');
        parts_.push_back(part);
        end = begin;
    }
    normalize();
}

BigNumber::BigNumber(Poly parts) : parts_(std::move(parts)) { normalize(); }

BigNumber BigNumber::random(std::size_t decimalDigits, std::mt19937_64& rng) {
    std::uniform_int_distribution<int> digit(0, 9);
    std::string s(decimalDigits, '0');
    for (auto& ch : s) ch = static_cast<char>('0' + digit(rng));
    if (!s.empty()) s[0] = static_cast<char>('1' + digit(rng) % 9);  // exactly decimalDigits
    return BigNumber(s);
}

std::string BigNumber::toString() const {
    if (parts_.empty()) return "0";
    std::string s = std::to_string(parts_.back());
    for (std::size_t i = parts_.size() - 1; i-- > 0;) {
        const std::string digits = std::to_string(parts_[i]);
        s.append(kBaseDigits - digits.size(), '0');
        s += digits;
    }
    return s;
}

BigNumber BigNumber::multiply(const BigNumber& other, Algorithm algorithm,
                              const ParallelConfig& config) const {
    return BigNumber(::multiply(algorithm, parts_, other.parts_, config));
}

void BigNumber::normalize() {
    Coeff carry = 0;
    for (auto& part : parts_) {
        carry += part;
        part = carry % kBase;
        carry /= kBase;
    }
    while (carry > 0) {
        parts_.push_back(carry % kBase);
        carry /= kBase;
    }
    while (!parts_.empty() && parts_.back() == 0) parts_.pop_back();
}
