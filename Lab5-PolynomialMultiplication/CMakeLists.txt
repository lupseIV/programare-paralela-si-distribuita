cmake_minimum_required(VERSION 3.20)
project(Lab5_PolynomialMultiplication)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

add_executable(Lab5_PolynomialMultiplication
        main.cpp
        src/Polynomial.h
        src/Multiplication.h
        src/Multiplication.cpp
        src/BigNumber.h
        src/BigNumber.cpp)

target_compile_options(Lab5_PolynomialMultiplication PRIVATE -Wall -Wextra)
target_link_libraries(Lab5_PolynomialMultiplication PRIVATE Threads::Threads)
