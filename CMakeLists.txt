cmake_minimum_required(VERSION 3.20)
project(TickForge VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TICKFORGE_SANITIZE "Enable address and undefined behavior checks" OFF)
if(TICKFORGE_SANITIZE)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" OR MSVC)
        message(FATAL_ERROR "Sanitizer build requires GCC or Clang")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

function(tickforge_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
endfunction()

add_library(tickforge
    src/order.cpp src/order_book.cpp src/matching_engine.cpp src/trade.cpp
    src/portfolio.cpp src/risk_manager.cpp src/exchange.cpp
    src/strategy.cpp src/market_data.cpp src/backtest.cpp src/performance.cpp)
target_compile_features(tickforge PUBLIC cxx_std_17)
target_include_directories(tickforge PUBLIC include)
tickforge_warnings(tickforge)

add_executable(tickforge_cli app/main.cpp)
target_link_libraries(tickforge_cli PRIVATE tickforge)
tickforge_warnings(tickforge_cli)

include(CTest)
if(BUILD_TESTING)
    find_package(GTest 1.12 QUIET CONFIG)
    if(NOT GTest_FOUND)
        include(FetchContent)
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        FetchContent_Declare(googletest
            URL https://codeload.github.com/google/googletest/tar.gz/refs/tags/v1.17.0
            URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
            TLS_VERIFY ON)
        FetchContent_MakeAvailable(googletest)
    endif()
    add_executable(tickforge_tests tests/exchange_test.cpp tests/portfolio_test.cpp
        tests/backtest_test.cpp tests/reference_test.cpp)
    target_link_libraries(tickforge_tests PRIVATE tickforge GTest::gtest_main)
    tickforge_warnings(tickforge_tests)
    include(GoogleTest)
    gtest_discover_tests(tickforge_tests)
endif()
