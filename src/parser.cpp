// parser.cpp - Implementation of parser.h.

#include "parser.h"

#include "calculator.h"

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace calc {

namespace {

bool isWhitespace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' ||
           c == '\f';
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Human-readable description of a token, used in error messages.
std::string describe(const Token& token) {
    switch (token.type) {
        case TokenType::Number:     return "number";
        case TokenType::Plus:       return "'+'";
        case TokenType::Minus:      return "'-'";
        case TokenType::Star:       return "'*'";
        case TokenType::Slash:      return "'/'";
        case TokenType::Percent:    return "'%'";
        case TokenType::Caret:      return "'^'";
        case TokenType::LeftParen:  return "'('";
        case TokenType::RightParen: return "')'";
        case TokenType::End:        return "end of input";
    }
    return "token";
}

// Maximum number of nested '(' groups, unary '-'/'+' operators and '^'
// exponents open at once. Bounds recursion so deep input cannot overflow
// the stack.
constexpr std::size_t kMaxNestingDepth = 256;

// RAII guard: enters one nesting level in `depth` for the token `opener`,
// throwing std::invalid_argument if that would exceed kMaxNestingDepth. The
// check happens before the increment, so a throw leaves `depth` unchanged;
// the destructor leaves the level, including during exception unwinding.
class DepthGuard {
public:
    DepthGuard(std::size_t& depth, const Token& opener) : depth_(depth) {
        if (depth_ >= kMaxNestingDepth) {
            throw std::invalid_argument(
                "Expression nested too deeply at position " +
                std::to_string(opener.position));
        }
        ++depth_;
    }
    ~DepthGuard() { --depth_; }
    DepthGuard(const DepthGuard&) = delete;
    DepthGuard& operator=(const DepthGuard&) = delete;

private:
    std::size_t& depth_;
};

std::string unexpected(const Token& token) {
    if (token.type == TokenType::End) {
        return "Unexpected end of input";
    }
    return "Unexpected " + describe(token) + " at position " +
           std::to_string(token.position);
}

}  // namespace

// ---------------------------------------------------------------- Tokenizer

Tokenizer::Tokenizer(const std::string& source) : source_(source), pos_(0) {}

void Tokenizer::skipWhitespace() {
    while (pos_ < source_.size() && isWhitespace(source_[pos_])) {
        ++pos_;
    }
}

Token Tokenizer::readNumber() {
    const std::size_t start = pos_;
    std::size_t digits = 0;
    std::size_t dots = 0;
    while (pos_ < source_.size() &&
           (isDigit(source_[pos_]) || source_[pos_] == '.')) {
        if (source_[pos_] == '.') {
            ++dots;
        } else {
            ++digits;
        }
        ++pos_;
    }
    const std::string text = source_.substr(start, pos_ - start);
    if (digits == 0 || dots > 1) {
        throw std::invalid_argument("Malformed number '" + text +
                                    "' at position " + std::to_string(start));
    }
    // text is digits with at most one '.', so strtod consumes all of it
    // (".5" and "5." are both accepted by strtod). It is locale-independent
    // for the "C" locale used by default.
    const double value = std::strtod(text.c_str(), nullptr);
    return Token{TokenType::Number, value, start};
}

std::vector<Token> Tokenizer::tokenize() {
    std::vector<Token> tokens;
    pos_ = 0;
    while (true) {
        skipWhitespace();
        if (pos_ >= source_.size()) {
            break;
        }
        const char c = source_[pos_];
        if (isDigit(c) || c == '.') {
            tokens.push_back(readNumber());
            continue;
        }
        TokenType type;
        switch (c) {
            case '+': type = TokenType::Plus; break;
            case '-': type = TokenType::Minus; break;
            case '*': type = TokenType::Star; break;
            case '/': type = TokenType::Slash; break;
            case '%': type = TokenType::Percent; break;
            case '^': type = TokenType::Caret; break;
            case '(': type = TokenType::LeftParen; break;
            case ')': type = TokenType::RightParen; break;
            default:
                throw std::invalid_argument(std::string("Unexpected character '") +
                                            c + "' at position " +
                                            std::to_string(pos_));
        }
        tokens.push_back(Token{type, 0.0, pos_});
        ++pos_;
    }
    tokens.push_back(Token{TokenType::End, 0.0, source_.size()});
    return tokens;
}

// ------------------------------------------------------------------- Parser

Parser::Parser(std::vector<Token> tokens)
    : tokens_(std::move(tokens)), current_(0) {}

double Parser::parse() {
    if (tokens_.empty() || tokens_.back().type != TokenType::End) {
        throw std::invalid_argument("Token sequence must end with an End token");
    }
    current_ = 0;
    depth_ = 0;
    if (peek().type == TokenType::End) {
        throw std::invalid_argument("Empty expression");
    }
    const double result = parseExpression();
    if (peek().type != TokenType::End) {
        expect(TokenType::End, unexpected(peek()));
    }
    return result;
}

double Parser::parseExpression() {
    double value = parseTerm();
    while (true) {
        if (match(TokenType::Plus)) {
            value = add(value, parseTerm());
        } else if (match(TokenType::Minus)) {
            value = subtract(value, parseTerm());
        } else {
            return value;
        }
    }
}

double Parser::parseTerm() {
    double value = parseUnary();
    while (true) {
        if (match(TokenType::Star)) {
            value = multiply(value, parseUnary());
        } else if (match(TokenType::Slash)) {
            value = divide(value, parseUnary());
        } else if (match(TokenType::Percent)) {
            value = modulo(value, parseUnary());
        } else {
            return value;
        }
    }
}

double Parser::parseUnary() {
    const Token& token = peek();
    if (match(TokenType::Minus)) {
        const DepthGuard guard(depth_, token);
        return -parseUnary();
    }
    if (match(TokenType::Plus)) {
        const DepthGuard guard(depth_, token);
        return parseUnary();
    }
    return parsePower();
}

double Parser::parsePower() {
    const double base = parsePrimary();
    const Token& caret = peek();
    if (match(TokenType::Caret)) {
        const DepthGuard guard(depth_, caret);
        // Right-associative: the exponent is a full unary, which itself may
        // contain another '^'.
        const double exponent = parseUnary();
        return power(base, exponent);
    }
    return base;
}

double Parser::parsePrimary() {
    const Token& token = peek();
    if (token.type == TokenType::Number) {
        advance();
        return token.value;
    }
    if (token.type == TokenType::LeftParen) {
        const DepthGuard guard(depth_, token);
        advance();
        if (peek().type == TokenType::RightParen) {
            throw std::invalid_argument("Empty parentheses at position " +
                                        std::to_string(token.position));
        }
        const double value = parseExpression();
        if (peek().type != TokenType::RightParen) {
            const std::string message =
                peek().type == TokenType::End
                    ? "Missing ')' for '(' at position " +
                          std::to_string(token.position)
                    : unexpected(peek()) + ", expected ')'";
            expect(TokenType::RightParen, message);
        } else {
            advance();
        }
        return value;
    }
    throw std::invalid_argument(unexpected(token));
}

const Token& Parser::peek() const { return tokens_[current_]; }

const Token& Parser::advance() {
    const Token& token = tokens_[current_];
    if (token.type != TokenType::End) {
        ++current_;
    }
    return token;
}

bool Parser::match(TokenType type) {
    if (peek().type == type) {
        advance();
        return true;
    }
    return false;
}

void Parser::expect(TokenType type, const std::string& message) {
    if (peek().type != type) {
        throw std::invalid_argument(message);
    }
    advance();
}

// ----------------------------------------------------------------- evaluate

double evaluate(const std::string& expression) {
    return Parser(Tokenizer(expression).tokenize()).parse();
}

}  // namespace calc
