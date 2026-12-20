# Console Calculator

A C++17 console calculator that evaluates infix expressions with
`+ - * / % ^`, unary `+`/`-`, and parentheses.

## Build

With g++:

    g++ -std=c++17 -Iinclude src/*.cpp -o calculator

With CMake:

    cmake -S . -B build
    cmake --build build

With MSVC (from a Developer Command Prompt):

    cl /std:c++17 /EHsc /Iinclude src\*.cpp /Fe:calculator.exe

## Use

    > 2+3*4
    14
    > 1/0
    Error: Division by zero
    > quit
