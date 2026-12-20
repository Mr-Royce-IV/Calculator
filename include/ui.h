// ui.h - Console read-eval-print loop for the calculator.
// Implementation lives in src/ui.cpp; src/main.cpp calls
// calc::runRepl(std::cin, std::cout).

#pragma once
#ifndef CALC_UI_H
#define CALC_UI_H

#include <iosfwd>
#include <string>

namespace calc {

/// Formats a result for display.
/// Uses std::ostringstream with std::setprecision(12) and the default
/// floatfield (i.e. like "%.12g"): 14 -> "14", 2.5 -> "2.5",
/// 1.0/3 -> "0.333333333333", 1e20 -> "1e+20".
/// Negative zero is printed as "0". Infinity is printed as "inf" or "-inf",
/// NaN as "nan".
/// Never throws (other than std::bad_alloc).
std::string formatResult(double value);

/// Returns true if `line`, after trimming leading/trailing whitespace, equals
/// "quit" or "exit" (case-insensitive, e.g. "  QUIT " -> true).
/// Never throws.
bool isExitCommand(const std::string& line);

/// Evaluates one input line and returns the text to print (without a
/// trailing newline):
///   - on success: formatResult(calc::evaluate(line))
///   - if evaluate throws std::exception e: "Error: " + e.what()
/// Must not be called with an exit command or a blank line (runRepl filters
/// those); if called with a blank line it returns the error text produced by
/// evaluate. Never throws (other than std::bad_alloc).
std::string processLine(const std::string& line);

/// Runs the interactive loop until end of input or an exit command.
///
/// Behaviour, in order, for each iteration:
///   1. Writes the prompt "> " (no newline) to `out` and flushes.
///   2. Reads one line from `in` with std::getline. If that fails (EOF or
///      stream error), writes "\n" to `out` and returns.
///   3. If the line is blank (empty or whitespace only), does nothing and
///      continues with the next iteration.
///   4. If isExitCommand(line), returns immediately without further output.
///   5. Otherwise writes processLine(line) followed by "\n" to `out`.
///
/// Errors in expressions never terminate the loop; they are reported as
/// "Error: <message>" lines. runRepl itself does not throw except for
/// exceptions raised by the streams (if the caller enabled stream exceptions)
/// or std::bad_alloc.
///
/// Example session (input lines shown after the prompt):
///   > 2+3*4
///   14
///   > 1/0
///   Error: Division by zero
///   > quit
void runRepl(std::istream& in, std::ostream& out);

}  // namespace calc

#endif  // CALC_UI_H
