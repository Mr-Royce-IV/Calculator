// calculator.cpp - Implementation of calculator.h.

#include "calculator.h"

#include <cmath>
#include <stdexcept>

namespace calc {

double add(double a, double b) { return a + b; }

double subtract(double a, double b) { return a - b; }

double multiply(double a, double b) { return a * b; }

double divide(double a, double b) {
    if (b == 0.0) {  // true for both +0.0 and -0.0
        throw std::invalid_argument("Division by zero");
    }
    return a / b;
}

double modulo(double a, double b) {
    if (b == 0.0) {
        throw std::invalid_argument("Modulo by zero");
    }
    return std::fmod(a, b);
}

double power(double base, double exponent) {
    // power(x, 0) == 1 for every x, including 0 (and NaN, as std::pow does).
    if (exponent == 0.0) {
        return 1.0;
    }
    // A NaN exponent is not validated; it falls through to std::pow (NaN).
    const bool exponentIsInteger =
        !std::isnan(exponent) && std::trunc(exponent) == exponent;
    if (base < 0.0 && !std::isnan(exponent) && !exponentIsInteger) {
        throw std::domain_error("Negative base with non-integer exponent");
    }
    if (base == 0.0 && exponent < 0.0) {
        throw std::domain_error("Zero raised to a negative power");
    }
    return std::pow(base, exponent);
}

double squareRoot(double x) {
    if (x < 0.0) {  // -0.0 is not < 0.0, so it is accepted
        throw std::domain_error("Square root of negative number");
    }
    return std::sqrt(x);
}

}  // namespace calc
