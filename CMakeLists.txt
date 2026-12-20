cmake_minimum_required(VERSION 3.10)
project(calculator CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(calculator
    src/main.cpp
    src/calculator.cpp
    src/parser.cpp
    src/ui.cpp
)

target_include_directories(calculator PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(MSVC)
    target_compile_options(calculator PRIVATE /W4 /EHsc)
else()
    target_compile_options(calculator PRIVATE -Wall -Wextra -pedantic)
endif()

# Unit tests: build with the normal build, run with `ctest`.
enable_testing()
add_executable(test_calculator
    tests/test_calculator.cpp
    src/calculator.cpp
    src/parser.cpp
    src/ui.cpp
)
target_include_directories(test_calculator PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(MSVC)
    target_compile_options(test_calculator PRIVATE /W4 /EHsc)
else()
    target_compile_options(test_calculator PRIVATE -Wall -Wextra -pedantic)
endif()
add_test(NAME test_calculator COMMAND test_calculator)

# Browser-based clickable calculator (POSIX only): run calculator_gui [port],
# then open http://localhost:8080. See gui/README.md.
if(UNIX)
    add_executable(calculator_gui
        gui/gui_server.cpp
        src/calculator.cpp
        src/parser.cpp
        src/ui.cpp
    )
    target_include_directories(calculator_gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(calculator_gui PRIVATE -Wall -Wextra -pedantic)
endif()
