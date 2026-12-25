cmake_minimum_required(VERSION 3.22)
project(simple_clock_desktop CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Desktop builds only core/ (its tests are in test-simple-clock). The framework is Android-only for this app,
# so it is deliberately never referenced here (ROADMAP M0.2).
add_subdirectory(core)

# The tests live in the sibling repository test-simple-clock (cmake -S ../test-simple-clock).
