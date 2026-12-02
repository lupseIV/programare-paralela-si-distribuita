#pragma once

#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

using Coeff = std::int64_t;

// p[i] is the coefficient of x^i. A polynomial of degree d has d + 1 coefficients.
using Poly = std::vector<Coeff>;

inline std::string toString(const Poly& p) {
    std::ostringstream out;
    bool first = true;
    for (std::size_t i = p.size(); i-- > 0;) {
        const Coeff c = p[i];
        if (c == 0) continue;
        if (!first) out << (c < 0 ? " - " : " + ");
        else if (c < 0) out << "-";
        const Coeff abs = c < 0 ? -c : c;
        if (abs != 1 || i == 0) out << abs;
        if (i >= 1) out << "x";
        if (i >= 2) out << "^" << i;
        first = false;
    }
    return first ? "0" : out.str();
}
