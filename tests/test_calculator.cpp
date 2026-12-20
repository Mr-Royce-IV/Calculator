// test_calculator.cpp - Dependency-free tests for the console calculator.
//
// Build (MSVC):
//   cl /std:c++17 /EHsc /W4 /permissive- /Iinclude tests\test_calculator.cpp
//      src\calculator.cpp src\parser.cpp src\ui.cpp
// Build (GCC/Clang):
//   g++ -std=c++17 -Wall -Wextra -Iinclude tests/test_calculator.cpp
//      src/calculator.cpp src/parser.cpp src/ui.cpp -o test_calculator
//
// Prints each failure, then pass/fail counts. Exit code is nonzero on failure.

#include "calculator.h"
#include "parser.h"
#include "ui.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int g_passed = 0;
int g_failed = 0;

void report(bool ok, const char* file, int line, const std::string& what) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::cout << "FAIL " << file << ":" << line << ": " << what << "\n";
    }
}

std::string str(double d) {
    std::ostringstream s;
    s.precision(17);
    s << d;
    return s.str();
}

bool near(double a, double b) {
    if (std::isnan(a) || std::isnan(b)) return false;
    if (a == b) return true;  // handles infinities
    return std::fabs(a - b) <= 1e-12 * std::fmax(1.0, std::fmax(std::fabs(a), std::fabs(b)));
}

}  // namespace

#define CHECK(cond) report(static_cast<bool>(cond), __FILE__, __LINE__, #cond)

#define CHECK_EQ_STR(actual, expected)                                          \
    do {                                                                        \
        const std::string a_ = (actual);                                        \
        const std::string e_ = (expected);                                      \
        report(a_ == e_, __FILE__, __LINE__,                                    \
               std::string(#actual) + " == \"" + a_ + "\", expected \"" + e_ +  \
                   "\"");                                                       \
    } while (0)

#define CHECK_NEAR(actual, expected)                                            \
    do {                                                                        \
        double a_ = 0, e_ = (expected);                                         \
        bool threw_ = false;                                                    \
        std::string msg_;                                                       \
        try {                                                                   \
            a_ = (actual);                                                      \
        } catch (const std::exception& ex_) {                                   \
            threw_ = true;                                                      \
            msg_ = ex_.what();                                                  \
        }                                                                       \
        report(!threw_ && near(a_, e_), __FILE__, __LINE__,                     \
               std::string(#actual) +                                           \
                   (threw_ ? " threw \"" + msg_ + "\"" : " == " + str(a_)) +    \
                   ", expected " + str(e_));                                    \
    } while (0)

// Checks that expr throws exactly type T (not merely a base of it) and, if
// msg is non-null, that what() equals msg exactly.
#define CHECK_THROWS_MSG(expr, T, msg)                                          \
    do {                                                                        \
        bool ok_ = false;                                                       \
        std::string got_ = "no exception";                                      \
        const char* want_ = (msg);                                              \
        try {                                                                   \
            (void)(expr);                                                       \
        } catch (const T& ex_) {                                                \
            ok_ = (want_ == nullptr) || std::string(ex_.what()) == want_;       \
            got_ = std::string(#T " \"") + ex_.what() + "\"";                   \
        } catch (const std::exception& ex_) {                                   \
            got_ = std::string("other std::exception \"") + ex_.what() + "\"";  \
        } catch (...) {                                                         \
            got_ = "non-std exception";                                         \
        }                                                                       \
        report(ok_, __FILE__, __LINE__,                                         \
               std::string(#expr " should throw " #T) +                         \
                   (want_ ? std::string(" \"") + want_ + "\"" : "") +           \
                   ", got " + got_);                                            \
    } while (0)

#define CHECK_THROWS(expr, T) CHECK_THROWS_MSG(expr, T, nullptr)

#define CHECK_NOTHROW(expr)                                                     \
    do {                                                                        \
        bool ok_ = true;                                                        \
        std::string got_;                                                       \
        try {                                                                   \
            (void)(expr);                                                       \
        } catch (const std::exception& ex_) {                                   \
            ok_ = false;                                                        \
            got_ = ex_.what();                                                  \
        } catch (...) {                                                         \
            ok_ = false;                                                        \
            got_ = "non-std exception";                                         \
        }                                                                       \
        report(ok_, __FILE__, __LINE__,                                         \
               std::string(#expr " should not throw, got \"") + got_ + "\"");   \
    } while (0)

namespace {

const double kInf = std::numeric_limits<double>::infinity();
const double kNaN = std::numeric_limits<double>::quiet_NaN();
const double kMax = std::numeric_limits<double>::max();

bool startsWith(const std::string& s, const std::string& prefix) {
    return s.compare(0, prefix.size(), prefix) == 0;
}

// ------------------------------------------------------------ calculator.h

void testAddSubtractMultiply() {
    CHECK_NEAR(calc::add(2, 3), 5);
    CHECK_NEAR(calc::add(-2.5, 1), -1.5);
    CHECK_NEAR(calc::add(0.1, 0.2), 0.1 + 0.2);
    CHECK(calc::add(kMax, kMax) == kInf);  // overflow -> inf, no throw
    CHECK(std::isnan(calc::add(kNaN, 1)));
    CHECK_NOTHROW(calc::add(kInf, -kInf));

    CHECK_NEAR(calc::subtract(5, 3), 2);
    CHECK_NEAR(calc::subtract(3, 5), -2);
    CHECK(calc::subtract(-kMax, kMax) == -kInf);
    CHECK(std::isnan(calc::subtract(1, kNaN)));

    CHECK_NEAR(calc::multiply(4, 2.5), 10);
    CHECK_NEAR(calc::multiply(-3, 3), -9);
    CHECK_NEAR(calc::multiply(0, 123), 0);
    CHECK(calc::multiply(kMax, 2) == kInf);
    CHECK(std::isnan(calc::multiply(kNaN, 2)));
}

void testDivide() {
    CHECK_NEAR(calc::divide(10, 4), 2.5);
    CHECK_NEAR(calc::divide(-9, 3), -3);
    CHECK_NEAR(calc::divide(0, 5), 0);
    CHECK(calc::divide(kMax, 0.5) == kInf);
    CHECK(std::isnan(calc::divide(kNaN, 2)));
    CHECK_THROWS_MSG(calc::divide(1, 0.0), std::invalid_argument, "Division by zero");
    CHECK_THROWS_MSG(calc::divide(1, -0.0), std::invalid_argument, "Division by zero");
    CHECK_THROWS_MSG(calc::divide(0, 0), std::invalid_argument, "Division by zero");
}

void testModulo() {
    CHECK_NEAR(calc::modulo(7, 3), 1);
    CHECK_NEAR(calc::modulo(-7, 3), -1);
    CHECK_NEAR(calc::modulo(7, -3), 1);
    CHECK_NEAR(calc::modulo(7.5, 2), 1.5);
    CHECK_NEAR(calc::modulo(6, 3), 0);
    CHECK_THROWS_MSG(calc::modulo(1, 0.0), std::invalid_argument, "Modulo by zero");
    CHECK_THROWS_MSG(calc::modulo(1, -0.0), std::invalid_argument, "Modulo by zero");
}

void testPower() {
    CHECK_NEAR(calc::power(2, 10), 1024);
    CHECK_NEAR(calc::power(2, -1), 0.5);
    CHECK_NEAR(calc::power(-2, 3), -8);
    CHECK_NEAR(calc::power(-2, 2), 4);
    CHECK_NEAR(calc::power(4, 0.5), 2);
    CHECK_NEAR(calc::power(0, 0), 1);
    CHECK_NEAR(calc::power(5, 0), 1);
    CHECK_NEAR(calc::power(-5, 0), 1);
    CHECK_NEAR(calc::power(0, 3), 0);
    CHECK(calc::power(10, 400) == kInf);  // overflow, no throw
    CHECK_THROWS_MSG(calc::power(-8, 1.0 / 3), std::domain_error,
                     "Negative base with non-integer exponent");
    CHECK_THROWS_MSG(calc::power(-1, 0.5), std::domain_error,
                     "Negative base with non-integer exponent");
    CHECK_THROWS_MSG(calc::power(0, -1), std::domain_error,
                     "Zero raised to a negative power");
    CHECK_THROWS_MSG(calc::power(-0.0, -2), std::domain_error,
                     "Zero raised to a negative power");
    CHECK_THROWS_MSG(calc::power(0, -0.5), std::domain_error,
                     "Zero raised to a negative power");
}

void testSquareRoot() {
    CHECK_NEAR(calc::squareRoot(9), 3);
    CHECK_NEAR(calc::squareRoot(2), std::sqrt(2.0));
    CHECK_NEAR(calc::squareRoot(0), 0);
    CHECK_NOTHROW(calc::squareRoot(-0.0));
    CHECK(calc::squareRoot(-0.0) == 0.0);
    CHECK(calc::squareRoot(kInf) == kInf);
    CHECK_THROWS_MSG(calc::squareRoot(-1), std::domain_error,
                     "Square root of negative number");
    CHECK_THROWS_MSG(calc::squareRoot(-1e-300), std::domain_error,
                     "Square root of negative number");
}

// --------------------------------------------------------------- parser.h

void testTokenizer() {
    {
        std::vector<calc::Token> t = calc::Tokenizer(" 12.5+(3)").tokenize();
        CHECK(t.size() == 6);
        if (t.size() == 6) {
            CHECK(t[0].type == calc::TokenType::Number);
            CHECK(t[0].value == 12.5);
            CHECK(t[0].position == 1);
            CHECK(t[1].type == calc::TokenType::Plus);
            CHECK(t[1].position == 5);
            CHECK(t[1].value == 0.0);
            CHECK(t[2].type == calc::TokenType::LeftParen);
            CHECK(t[3].type == calc::TokenType::Number);
            CHECK(t[3].value == 3);
            CHECK(t[4].type == calc::TokenType::RightParen);
            CHECK(t[5].type == calc::TokenType::End);
            CHECK(t[5].position == 9);
        }
    }
    {
        std::vector<calc::Token> t = calc::Tokenizer("+-*/%^").tokenize();
        CHECK(t.size() == 7);
        if (t.size() == 7) {
            CHECK(t[0].type == calc::TokenType::Plus);
            CHECK(t[1].type == calc::TokenType::Minus);
            CHECK(t[2].type == calc::TokenType::Star);
            CHECK(t[3].type == calc::TokenType::Slash);
            CHECK(t[4].type == calc::TokenType::Percent);
            CHECK(t[5].type == calc::TokenType::Caret);
            CHECK(t[6].type == calc::TokenType::End);
        }
    }
    {
        std::vector<calc::Token> t = calc::Tokenizer("").tokenize();
        CHECK(t.size() == 1 && t[0].type == calc::TokenType::End && t[0].position == 0);
    }
    CHECK_THROWS(calc::Tokenizer("1.2.3").tokenize(), std::invalid_argument);
    CHECK_THROWS(calc::Tokenizer(".").tokenize(), std::invalid_argument);
    CHECK_THROWS(calc::Tokenizer("1 $").tokenize(), std::invalid_argument);
    // Message for a bad character includes the character and its position.
    try {
        calc::Tokenizer("1 $").tokenize();
    } catch (const std::invalid_argument& e) {
        const std::string m = e.what();
        CHECK(m.find('$') != std::string::npos);
        CHECK(m.find('2') != std::string::npos);
    }
}

void testParserDirect() {
    CHECK_THROWS(calc::Parser(std::vector<calc::Token>{}).parse(), std::invalid_argument);
    CHECK_THROWS(calc::Parser(std::vector<calc::Token>{{calc::TokenType::Number, 1.0, 0}})
                     .parse(),
                 std::invalid_argument);
    CHECK_NEAR(calc::Parser(std::vector<calc::Token>{{calc::TokenType::Number, 4.0, 0},
                                                    {calc::TokenType::End, 0.0, 1}})
                   .parse(),
               4);
}

void testEvaluateValid() {
    // Precedence
    CHECK_NEAR(calc::evaluate("2+3*4"), 14);
    CHECK_NEAR(calc::evaluate("(2+3)*4"), 20);
    CHECK_NEAR(calc::evaluate("2*3+4"), 10);
    CHECK_NEAR(calc::evaluate("2+3^2"), 11);
    CHECK_NEAR(calc::evaluate("2*3^2"), 18);
    CHECK_NEAR(calc::evaluate("10/4"), 2.5);
    CHECK_NEAR(calc::evaluate("7%3"), 1);
    CHECK_NEAR(calc::evaluate("-7%3"), -1);
    CHECK_NEAR(calc::evaluate("1+7%3*2"), 3);
    // Associativity
    CHECK_NEAR(calc::evaluate("10-3-2"), 5);
    CHECK_NEAR(calc::evaluate("100/10/5"), 2);
    CHECK_NEAR(calc::evaluate("20%7%4"), 2);
    CHECK_NEAR(calc::evaluate("2^3^2"), 512);
    CHECK_NEAR(calc::evaluate("2^2^3"), 256);
    // Unary
    CHECK_NEAR(calc::evaluate("-2^2"), -4);
    CHECK_NEAR(calc::evaluate("(-2)^2"), 4);
    CHECK_NEAR(calc::evaluate("2^-1"), 0.5);
    CHECK_NEAR(calc::evaluate("2^-2^2"), 0.0625);  // 2^(-(2^2))
    CHECK_NEAR(calc::evaluate("-3"), -3);
    CHECK_NEAR(calc::evaluate("+3"), 3);
    CHECK_NEAR(calc::evaluate("--3"), 3);
    CHECK_NEAR(calc::evaluate("-+-3"), 3);
    CHECK_NEAR(calc::evaluate("2--3"), 5);
    CHECK_NEAR(calc::evaluate("2*-3"), -6);
    CHECK_NEAR(calc::evaluate("-(1+2)"), -3);
    // Decimals
    CHECK_NEAR(calc::evaluate(".5"), 0.5);
    CHECK_NEAR(calc::evaluate("5."), 5);
    CHECK_NEAR(calc::evaluate("3.14"), 3.14);
    CHECK_NEAR(calc::evaluate(".5+5."), 5.5);
    CHECK_NEAR(calc::evaluate("007"), 7);
    // Parentheses
    CHECK_NEAR(calc::evaluate("((((1))))"), 1);
    CHECK_NEAR(calc::evaluate("(1+2)*(3+4)"), 21);
    CHECK_NEAR(calc::evaluate("2^(1+2)"), 8);
    // Whitespace
    CHECK_NEAR(calc::evaluate("  2 +\t3 * 4  "), 14);
    CHECK_NEAR(calc::evaluate("\r\n\v\f1+1\n"), 2);
    CHECK_NEAR(calc::evaluate("( 1 + 2 ) * 3"), 9);
    // Header example: -(1.5 + 2) * 3 ^ 2 % 5 = -3.5 * 9 % 5 = -31.5 % 5 = -1.5
    CHECK_NEAR(calc::evaluate("-(1.5 + 2) * 3 ^ 2 % 5"), -1.5);
    // Overflow -> inf, no throw
    CHECK(calc::evaluate("10^400") == kInf);
    CHECK(calc::evaluate("-10^400") == -kInf);
}

void testEvaluateMalformed() {
    const char* const bad[] = {
        "2(3)", "(1)(2)", "1.2.3", "1e3", "1+", "*2", "(1+2", "1+2)", "()",
        "", "   ", "\t\n", "1 2", "2 3 + 4", "abc", "1+x", "1,5", "#", ".",
        "1..2", "2^", "^2", "1**2", "(", ")", "1+()", "+", "-", "3!", "1=1",
        "1e", "0x10", "1/", "(2)3",
    };
    for (const char* expr : bad) {
        bool ok = false;
        std::string got = "no exception";
        try {
            calc::evaluate(expr);
        } catch (const std::invalid_argument&) {
            ok = true;
        } catch (const std::exception& e) {
            got = std::string("other exception: ") + e.what();
        }
        report(ok, __FILE__, __LINE__,
               std::string("evaluate(\"") + expr + "\") should throw std::invalid_argument, got " + got);
    }
    // Math errors propagate unchanged.
    CHECK_THROWS_MSG(calc::evaluate("1/0"), std::invalid_argument, "Division by zero");
    CHECK_THROWS_MSG(calc::evaluate("1/(2-2)"), std::invalid_argument, "Division by zero");
    CHECK_THROWS_MSG(calc::evaluate("1/-0"), std::invalid_argument, "Division by zero");
    CHECK_THROWS_MSG(calc::evaluate("5%0"), std::invalid_argument, "Modulo by zero");
    CHECK_THROWS_MSG(calc::evaluate("(-8)^0.5"), std::domain_error,
                     "Negative base with non-integer exponent");
    CHECK_THROWS_MSG(calc::evaluate("0^-1"), std::domain_error,
                     "Zero raised to a negative power");
}

// Nesting-depth limit (parser.h): at most 256 levels open at once; '(' groups,
// prefix '-'/'+' and '^' exponents each count one level and add up. Opening
// level 257 throws invalid_argument("Expression nested too deeply at position N").

std::string repeat(const std::string& s, size_t n) {
    std::string out;
    out.reserve(s.size() * n);
    for (size_t i = 0; i < n; ++i) out += s;
    return out;
}

std::string parens(size_t n) { return repeat("(", n) + "1" + repeat(")", n); }
std::string powers(size_t n) { return repeat("1^", n) + "1"; }  // n carets
std::string deepMsg(size_t pos) {
    return "Expression nested too deeply at position " + std::to_string(pos);
}

std::string errorOf(const std::string& expr) {
    try {
        calc::evaluate(expr);
    } catch (const std::exception& e) {
        return e.what();
    }
    return "no exception";
}

void testNestingDepthLimit() {
    // 1. Parentheses.
    CHECK_NEAR(calc::evaluate(parens(256)), 1);
    CHECK_THROWS_MSG(calc::evaluate(parens(257)), std::invalid_argument, deepMsg(256).c_str());

    // 2. Prefix unary operators.
    CHECK_NEAR(calc::evaluate(repeat("-", 256) + "1"), 1);
    CHECK_THROWS_MSG(calc::evaluate(repeat("-", 257) + "1"), std::invalid_argument,
                     deepMsg(256).c_str());
    CHECK_NEAR(calc::evaluate(repeat("+", 256) + "1"), 1);
    CHECK_THROWS_MSG(calc::evaluate(repeat("+", 257) + "1"), std::invalid_argument,
                     deepMsg(256).c_str());
    CHECK_NEAR(calc::evaluate(repeat("-+", 128) + "1"), 1);  // 128 minuses
    CHECK_THROWS_MSG(calc::evaluate(repeat("-+", 128) + "-1"), std::invalid_argument,
                     deepMsg(256).c_str());

    // 3. Right-associative power chain: caret k (1-based) is at position 2k-1.
    CHECK_NEAR(calc::evaluate(powers(256)), 1);
    CHECK_THROWS_MSG(calc::evaluate(powers(257)), std::invalid_argument, deepMsg(513).c_str());

    // 4. Very deep inputs fail cleanly (no stack overflow), at the first excess level.
    CHECK_THROWS_MSG(calc::evaluate(parens(100000)), std::invalid_argument, deepMsg(256).c_str());
    CHECK_THROWS_MSG(calc::evaluate(repeat("-", 100000) + "1"), std::invalid_argument,
                     deepMsg(256).c_str());
    CHECK_THROWS_MSG(calc::evaluate(powers(100000)), std::invalid_argument, deepMsg(513).c_str());

    // 5. Mixed constructs add up: "-(" is 2 levels.
    {
        const std::string mixed = repeat("-(", 128) + "1" + repeat(")", 128);
        CHECK_NEAR(calc::evaluate(mixed), 1);  // 128 negations
        CHECK_THROWS_MSG(calc::evaluate("-" + mixed), std::invalid_argument, deepMsg(256).c_str());
        // Power exponent inside parens: 255 parens + 1 caret = 256 levels.
        CHECK_NEAR(calc::evaluate(repeat("(", 255) + "2^3" + repeat(")", 255)), 8);
        // "2^" + 255 parens + unary '-' = 257 levels; the '-' at position 257 opens 257.
        CHECK_THROWS_MSG(calc::evaluate("2^" + repeat("(", 255) + "-1" + repeat(")", 255)),
                         std::invalid_argument, deepMsg(257).c_str());
        // Levels are "open at once", not cumulative: many sibling groups are fine.
        CHECK_NEAR(calc::evaluate(repeat(parens(200) + "+", 10) + "0"), 10);
        CHECK_NEAR(calc::evaluate(repeat("-1+", 300) + "0"), -300);
    }

    // 6. Recovery after a depth error.
    CHECK_THROWS(calc::evaluate(parens(257)), std::invalid_argument);
    CHECK_NEAR(calc::evaluate("2+3*4"), 14);
    CHECK_NEAR(calc::evaluate(parens(256)), 1);
    CHECK_NEAR(calc::evaluate(repeat("-", 256) + "1"), 1);
    CHECK_NEAR(calc::evaluate(powers(256)), 1);

    // 7. Parser used directly: the same Parser reports the same error twice.
    {
        calc::Parser p(calc::Tokenizer(parens(257)).tokenize());
        CHECK_THROWS_MSG(p.parse(), std::invalid_argument, deepMsg(256).c_str());
        CHECK_THROWS_MSG(p.parse(), std::invalid_argument, deepMsg(256).c_str());
        calc::Parser ok(calc::Tokenizer(parens(256)).tokenize());
        CHECK_NEAR(ok.parse(), 1);
        CHECK_NEAR(ok.parse(), 1);
    }

    // 8. Earlier errors win over the depth limit.
    {
        const std::string inner = errorOf(repeat("(", 100) + "1+" + repeat(")", 100));
        CHECK(inner.find("nested too deeply") == std::string::npos);
        CHECK(inner != "no exception");
        CHECK(inner.find("102") != std::string::npos);  // the ')' after "1+"
        CHECK_THROWS(calc::evaluate(repeat("(", 100) + "1+" + repeat(")", 100)),
                     std::invalid_argument);
        // Syntax error before the deep part.
        const std::string early = errorOf("1 2" + parens(300));
        CHECK(early.find("nested too deeply") == std::string::npos);
        // Tokenizer errors are reported before parsing starts.
        const std::string tok = errorOf(repeat("(", 300) + "$");
        CHECK(tok.find('$') != std::string::npos);
        CHECK(tok.find("nested too deeply") == std::string::npos);
        // Math errors at depth 256 still propagate unchanged.
        CHECK_THROWS_MSG(calc::evaluate(repeat("(", 255) + "1/0" + repeat(")", 255)),
                         std::invalid_argument, "Division by zero");
    }

    // 9. Through the UI layer.
    CHECK_EQ_STR(calc::processLine(parens(257)),
                 "Error: Expression nested too deeply at position 256");
    CHECK_EQ_STR(calc::processLine(repeat("-", 257) + "1"),
                 "Error: Expression nested too deeply at position 256");
    CHECK_EQ_STR(calc::processLine(parens(256)), "1");
}

// ------------------------------------------------------------------- ui.h

void testFormatResult() {
    CHECK_EQ_STR(calc::formatResult(14), "14");
    CHECK_EQ_STR(calc::formatResult(2.5), "2.5");
    CHECK_EQ_STR(calc::formatResult(-2.5), "-2.5");
    CHECK_EQ_STR(calc::formatResult(1e20), "1e+20");
    CHECK_EQ_STR(calc::formatResult(1.0 / 3), "0.333333333333");
    CHECK_EQ_STR(calc::formatResult(0.0), "0");
    CHECK_EQ_STR(calc::formatResult(-0.0), "0");
    CHECK_EQ_STR(calc::formatResult(kInf), "inf");
    CHECK_EQ_STR(calc::formatResult(-kInf), "-inf");
    CHECK_EQ_STR(calc::formatResult(kNaN), "nan");
    CHECK_EQ_STR(calc::formatResult(-kNaN), "nan");
    CHECK_EQ_STR(calc::formatResult(0.1 + 0.2), "0.3");
    CHECK_EQ_STR(calc::formatResult(123456789012.0), "123456789012");
    CHECK_EQ_STR(calc::formatResult(1e-5), "1e-05");
    CHECK_EQ_STR(calc::formatResult(1024), "1024");
}

void testIsExitCommand() {
    CHECK(calc::isExitCommand("quit"));
    CHECK(calc::isExitCommand("exit"));
    CHECK(calc::isExitCommand("QUIT"));
    CHECK(calc::isExitCommand("Exit"));
    CHECK(calc::isExitCommand("  QUIT "));
    CHECK(calc::isExitCommand("\texit\r"));
    CHECK(calc::isExitCommand("qUiT\n"));
    CHECK(!calc::isExitCommand(""));
    CHECK(!calc::isExitCommand("   "));
    CHECK(!calc::isExitCommand("q"));
    CHECK(!calc::isExitCommand("quitt"));
    CHECK(!calc::isExitCommand("qu it"));
    CHECK(!calc::isExitCommand("quit now"));
    CHECK(!calc::isExitCommand("exit()"));
    CHECK(!calc::isExitCommand("1+1"));
}

void testProcessLine() {
    CHECK_EQ_STR(calc::processLine("2+3*4"), "14");
    CHECK_EQ_STR(calc::processLine("10/4"), "2.5");
    CHECK_EQ_STR(calc::processLine("1/3"), "0.333333333333");
    CHECK_EQ_STR(calc::processLine("-0"), "0");
    CHECK_EQ_STR(calc::processLine("0*-1"), "0");
    CHECK_EQ_STR(calc::processLine("10^400"), "inf");
    CHECK_EQ_STR(calc::processLine("1/0"), "Error: Division by zero");
    CHECK_EQ_STR(calc::processLine("5%0"), "Error: Modulo by zero");
    CHECK_EQ_STR(calc::processLine("(-1)^0.5"), "Error: Negative base with non-integer exponent");
    CHECK_EQ_STR(calc::processLine("0^-2"), "Error: Zero raised to a negative power");
    CHECK(startsWith(calc::processLine("1+"), "Error: "));
    CHECK(startsWith(calc::processLine("abc"), "Error: "));
    CHECK(startsWith(calc::processLine("1.2.3"), "Error: "));
    CHECK(startsWith(calc::processLine(""), "Error: "));
    CHECK(calc::processLine("1+").size() > std::string("Error: ").size());
    CHECK_NOTHROW(calc::processLine("((((("));
}

std::string runReplOn(const std::string& input) {
    std::istringstream in(input);
    std::ostringstream out;
    calc::runRepl(in, out);
    return out.str();
}

void testRunRepl() {
    // Header example session.
    CHECK_EQ_STR(runReplOn("2+3*4\n1/0\nquit\n"),
                 "> 14\n> Error: Division by zero\n> ");
    // EOF without exit command writes "\n".
    CHECK_EQ_STR(runReplOn(""), "> \n");
    CHECK_EQ_STR(runReplOn("1+1\n"), "> 2\n> \n");
    CHECK_EQ_STR(runReplOn("1+1"), "> 2\n> \n");  // last line without newline
    // Blank lines are skipped (only a new prompt is written).
    CHECK_EQ_STR(runReplOn("\n   \n\t\n2*3\nexit\n"), "> > > > 6\n> ");
    // Exit command is trimmed / case-insensitive; nothing after it is read.
    CHECK_EQ_STR(runReplOn("  EXIT  \n1+1\n"), "> ");
    // Errors do not terminate the loop.
    {
        const std::string out = runReplOn("1+\n2\n");
        CHECK(startsWith(out, "> Error: "));
        const std::string tail = "\n> 2\n> \n";
        CHECK(out.size() >= tail.size() &&
              out.compare(out.size() - tail.size(), tail.size(), tail) == 0);
    }
    // Windows line endings: "\r" is whitespace for the parser and isExitCommand.
    CHECK_EQ_STR(runReplOn("1+2\r\nquit\r\n"), "> 3\n> ");
}

}  // namespace

int main() {
    testAddSubtractMultiply();
    testDivide();
    testModulo();
    testPower();
    testSquareRoot();
    testTokenizer();
    testParserDirect();
    testEvaluateValid();
    testEvaluateMalformed();
    testNestingDepthLimit();
    testFormatResult();
    testIsExitCommand();
    testProcessLine();
    testRunRepl();

    std::cout << "\n" << g_passed << " passed, " << g_failed << " failed, "
              << (g_passed + g_failed) << " total\n";
    return g_failed == 0 ? 0 : 1;
}
