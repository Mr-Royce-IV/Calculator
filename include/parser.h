// parser.h - Tokenizer and recursive-descent parser/evaluator for infix
// arithmetic expressions. Implementation lives in src/parser.cpp.
//
// Supported syntax:
//   - Numbers: decimal literals made of digits with at most one '.', and at
//     least one digit: "42", "3.14", ".5", "5." are valid. Scientific notation
//     ("1e3"), signs inside the literal, and multiple dots ("1.2.3") are not.
//     A leading '-' or '+' is parsed as a unary operator, not part of the number.
//   - Binary operators: + - * / % ^
//   - Unary operators: prefix '-' (negation) and prefix '+' (identity); they may
//     be repeated ("--3" == 3, "-+-3" == 3).
//   - Parentheses: ( )
//   - Whitespace (space, tab, \r, \n, \v, \f) may appear between any tokens and
//     is ignored. Whitespace inside a number splits it into two numbers, which
//     is a syntax error ("1 2" is malformed).
//
// Grammar (precedence low -> high), implemented by Parser:
//   expression := term   ( ('+' | '-') term )*          left-associative
//   term       := unary  ( ('*' | '/' | '%') unary )*   left-associative
//   unary      := ('-' | '+') unary | power
//   power      := primary ( '^' unary )?                right-associative
//   primary    := NUMBER | '(' expression ')'
//
// Consequences of the grammar (tests may rely on these):
//   "2+3*4"   == 14         "(2+3)*4" == 20
//   "2^3^2"   == 512        (right-associative: 2^(3^2))
//   "-2^2"    == -4         (exponent binds tighter than unary minus)
//   "2^-1"    == 0.5        (unary minus allowed in the exponent)
//   "7%3"     == 1          "-7%3" == -1 (fmod semantics, see calculator.h)
//   "10/4"    == 2.5
//   Implicit multiplication is NOT supported: "2(3)" and "(1)(2)" are malformed.
//
// Nesting-depth limit:
//   At most 256 nesting levels may be open at once. Each '(' group, each
//   prefix '-' or '+', and each '^' exponent counts as one level; mixed
//   constructs add up (so "-(" counts as 2). Expressions with up to 256
//   levels evaluate normally. Opening level 257 makes parse()/evaluate() throw
//   std::invalid_argument("Expression nested too deeply at position N"), where
//   N is the 0-based position of the token that opens level 257. The limit is
//   an implementation constant and is not declared in this header.
//
// Arithmetic is performed with the functions in calculator.h, so math errors
// propagate from there unchanged (see evaluate()).

#pragma once
#ifndef CALC_PARSER_H
#define CALC_PARSER_H

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace calc {

/// Kinds of lexical tokens.
enum class TokenType {
    Number,      ///< numeric literal; Token::value holds its value
    Plus,        ///< '+'
    Minus,       ///< '-'
    Star,        ///< '*'
    Slash,       ///< '/'
    Percent,     ///< '%'
    Caret,       ///< '^'
    LeftParen,   ///< '('
    RightParen,  ///< ')'
    End          ///< end of input; always the last token produced
};

/// A single lexical token.
struct Token {
    TokenType type;       ///< token kind
    double value;         ///< numeric value when type == Number; 0.0 otherwise
    std::size_t position; ///< 0-based index of the token's first character in
                          ///< the source string (for End: the string's length)
};

/// Converts an expression string into a sequence of tokens.
class Tokenizer {
public:
    /// Stores a copy of the source text. Does not tokenize yet; never throws
    /// (other than std::bad_alloc).
    explicit Tokenizer(const std::string& source);

    /// Tokenizes the whole source. The returned vector always ends with exactly
    /// one Token of type End. Whitespace is skipped.
    /// @throws std::invalid_argument on an unexpected character (message
    ///         includes the character and its 0-based position), or on a
    ///         malformed number such as "1.2.3" or a lone ".".
    std::vector<Token> tokenize();

private:
    /// Reads a numeric literal starting at pos_; advances pos_ past it.
    /// @throws std::invalid_argument if the literal is malformed.
    Token readNumber();

    /// Advances pos_ past any whitespace characters.
    void skipWhitespace();

    std::string source_;
    std::size_t pos_;
};

/// Recursive-descent parser that evaluates a token sequence as it parses,
/// following the grammar at the top of this file. One Parser evaluates one
/// expression.
class Parser {
public:
    /// Takes ownership of the tokens. The vector must end with an End token
    /// (as produced by Tokenizer::tokenize()); if it is empty or does not end
    /// with End, parse() throws std::invalid_argument.
    explicit Parser(std::vector<Token> tokens);

    /// Parses and evaluates the full token sequence and returns the result.
    /// @throws std::invalid_argument if the tokens do not form exactly one
    ///         complete expression: empty input, missing operand ("1+", "*2"),
    ///         unbalanced parentheses ("(1+2", "1+2)"), empty parentheses
    ///         ("()"), adjacent numbers ("1 2"), or trailing tokens.
    /// @throws std::invalid_argument with the message
    ///         "Expression nested too deeply at position N" if more than 256
    ///         nesting levels are open at once (see "Nesting-depth limit" at
    ///         the top of this file); N is the 0-based position of the token
    ///         that opens level 257.
    /// @throws std::invalid_argument / std::domain_error propagated unchanged
    ///         from calculator.h operations (e.g. division by zero).
    double parse();

private:
    /// expression := term ( ('+' | '-') term )*
    double parseExpression();
    /// term := unary ( ('*' | '/' | '%') unary )*
    double parseTerm();
    /// unary := ('-' | '+') unary | power
    double parseUnary();
    /// power := primary ( '^' unary )?
    double parsePower();
    /// primary := NUMBER | '(' expression ')'
    double parsePrimary();

    /// Returns the current token without consuming it.
    const Token& peek() const;
    /// Consumes and returns the current token. Never advances past End.
    const Token& advance();
    /// If the current token has the given type, consumes it and returns true;
    /// otherwise returns false and consumes nothing.
    bool match(TokenType type);
    /// Consumes a token of the given type.
    /// @throws std::invalid_argument with `message` if the current token is of
    ///         a different type.
    void expect(TokenType type, const std::string& message);

    std::vector<Token> tokens_;
    std::size_t current_;
    std::size_t depth_ = 0;  ///< current nesting depth during parse(); see the limit documented on parse()
};

/// Evaluates an infix arithmetic expression and returns its value.
/// Equivalent to Parser(Tokenizer(expression).tokenize()).parse().
///
/// @param expression  the expression text, e.g. "-(1.5 + 2) * 3 ^ 2 % 5".
/// @return the numeric result (may be +/-inf on overflow; never throws for
///         overflow).
/// @throws std::invalid_argument if the expression is malformed (bad
///         characters, malformed numbers, syntax errors, empty or
///         whitespace-only input).
/// @throws std::invalid_argument("Expression nested too deeply at position N")
///         if more than 256 nesting levels are open at once (see
///         "Nesting-depth limit" at the top of this file).
/// @throws std::invalid_argument on division or modulo by zero (from
///         calc::divide / calc::modulo).
/// @throws std::domain_error on an undefined power (negative base with
///         non-integer exponent, or zero to a negative power), from calc::power.
double evaluate(const std::string& expression);

}  // namespace calc

#endif  // CALC_PARSER_H
