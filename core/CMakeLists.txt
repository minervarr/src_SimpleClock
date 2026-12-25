# clock_core: pure C++17, no OS/NDK/JNI/Vulkan headers (CLAUDE.md rule 1).
# Built both by the desktop root CMakeLists and by android/CMakeLists.txt.
file(GLOB CLOCK_CORE_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cc)
add_library(clock_core STATIC ${CLOCK_CORE_SRC})
target_include_directories(clock_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(clock_core PUBLIC cxx_std_17)
