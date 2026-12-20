// ui.cpp - Implementation of ui.h.

#include "ui.h"

#include "parser.h"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace calc {

namespace {

const char* const kWhitespace = " \t\r\n\v\f";

bool isBlank(const std::string& line) {
    return line.find_first_not_of(kWhitespace) == std::string::npos;
}

}  // namespace

std::string formatResult(double value) {
    if (std::isnan(value)) {
        return "nan";
    }
    if (std::isinf(value)) {
        return value > 0 ? "inf" : "-inf";
    }
    if (value == 0.0) {  // also catches -0.0
        return "0";
    }
    std::ostringstream stream;
    stream << std::setprecision(12) << value;
    return stream.str();
}

bool isExitCommand(const std::string& line) {
    const std::size_t first = line.find_first_not_of(kWhitespace);
    if (first == std::string::npos) {
        return false;
    }
    const std::size_t last = line.find_last_not_of(kWhitespace);
    std::string word = line.substr(first, last - first + 1);
    for (char& c : word) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return word == "quit" || word == "exit";
}

std::string processLine(const std::string& line) {
    try {
        return formatResult(evaluate(line));
    } catch (const std::exception& e) {
        return std::string("Error: ") + e.what();
    }
}

void runRepl(std::istream& in, std::ostream& out) {
    std::string line;
    while (true) {
        out << "> " << std::flush;
        if (!std::getline(in, line)) {
            out << "\n";
            return;
        }
        if (isBlank(line)) {
            continue;
        }
        if (isExitCommand(line)) {
            return;
        }
        out << processLine(line) << "\n";
    }
}

}  // namespace calc
