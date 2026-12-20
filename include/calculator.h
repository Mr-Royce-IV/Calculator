// calculator.h - Basic arithmetic operations for the console calculator.
//
// Project layout:
//   include/calculator.h   - this file (basic operations)
//   include/parser.h       - infix expression tokenizer/parser/evaluator
//   include/ui.h           - read-eval-print loop (REPL)
//   src/main.cpp           - program entry point (calls calc::runRepl(std::cin, std::cout))
//   src/calculator.cpp     - implementation of this header
//   src/parser.cpp         - implementation of parser.h
//   src/ui.cpp             - implementation of ui.h
//
// Standard: C++17. All declarations live in namespace calc.
//
// General contract for every function in this header:
//   - Inputs and results are IEEE-754 doubles.
//   - Functions do NOT throw on overflow; results may be +/-inf as produced by
//     ordinary double arithmetic. Exceptions are thrown ONLY in the cases
//     documented for each function.
//   - NaN inputs are not validated; behaviour with NaN arguments follows
//     ordinary double arithmetic (the result is NaN) unless documented otherwise.

#pragma once
#ifndef CALC_CALCULATOR_H
#define CALC_CALCULATOR_H

#include <stdexcept>  // std::invalid_argument, std::domain_error (thrown below)

namespace calc {

/// Returns a + b.
/// Never throws.
double add(double a, double b);

/// Returns a - b.
/// Never throws.
double subtract(double a, double b);

/// Returns a * b.
/// Never throws.
double multiply(double a, double b);

/// Returns a / b.
/// @throws std::invalid_argument if b == 0.0 (including -0.0), with the
///         message "Division by zero".
double divide(double a, double b);

/// Returns the floating-point remainder of a / b with std::fmod semantics:
/// the result has the same sign as a and |result| < |b|.
/// Examples: modulo(7, 3) == 1, modulo(-7, 3) == -1, modulo(7.5, 2) == 1.5.
/// @throws std::invalid_argument if b == 0.0 (including -0.0), with the
///         message "Modulo by zero".
double modulo(double a, double b);

/// Returns base raised to exponent (std::pow semantics). power(x, 0) == 1 for
/// every x, including 0.
/// @throws std::domain_error if base < 0 and exponent is not an integer
///         (the real result is undefined), with the message
///         "Negative base with non-integer exponent".
/// @throws std::domain_error if base == 0 and exponent < 0 (division by zero),
///         with the message "Zero raised to a negative power".
double power(double base, double exponent);

/// Returns the non-negative square root of x. squareRoot(-0.0) returns -0.0
/// or 0.0 (both compare equal to 0) and does not throw.
/// @throws std::domain_error if x < 0, with the message
///         "Square root of negative number".
double squareRoot(double x);

}  // namespace calc

#endif  // CALC_CALCULATOR_H
