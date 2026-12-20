// main.cpp - Program entry point for the console calculator.

#include "ui.h"

#include <iostream>

int main() {
    std::cout << "Console Calculator\n"
                 "Operators: + - * / % ^ and parentheses. "
                 "Type 'quit' or 'exit' to leave.\n";
    calc::runRepl(std::cin, std::cout);
    return 0;
}
