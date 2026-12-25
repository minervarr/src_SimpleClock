cmake_minimum_required(VERSION 3.22.1)
project(simple_clock_android C CXX)

# ---- Shared first-party libraries: ONE checkout of each, as SIBLING repositories of src-simple-clock
# (../src-vulkan-canvas-engine, ../src-vulkan-font-engine, ../src-vulkan-compute-engine), never a per-app copy.
# Override any of them with -DVK_CANVAS_DIR=... -DFONT_ENGINE_DIR=... -DVKC_DIR=...
get_filename_component(MINERVARR_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(VK_CANVAS_DIR   "${MINERVARR_ROOT}/src-vulkan-canvas-engine"   CACHE PATH "src-vulkan-canvas-engine checkout (shared)")
set(FONT_ENGINE_DIR "${MINERVARR_ROOT}/src-vulkan-font-engine" CACHE PATH "src-vulkan-font-engine checkout (shared)")
set(VKC_DIR         "${MINERVARR_ROOT}/src-vulkan-compute-engine"         CACHE PATH "src-vulkan-compute-engine checkout (shared, optional)")

# Reached from app/build.gradle's externalNativeBuild.cmake.path. This is a separate
# top-level project from the repo root's CMakeLists.txt (which builds only core/ and
# its desktop tests). CMAKE_SOURCE_DIR is android/, so every path is anchored on
# REPO_ROOT (BUILD.md pitfall 2).
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(NATIVE_APP_GLUE ${ANDROID_NDK}/sources/android/native_app_glue)
set(VKC ${VK_CANVAS_DIR})
# The font engine is its own submodule (framework/vulkan_font_engine), no longer
# nested in vk_canvas. vk_canvas finds it through FONT_ENGINE_DIR (cmake/VceFontEngine.cmake).

# ── audio_engine ── ae_core headers plus, from M2, the FLAC and MP3 decoders
# (ADR-011). ae_mp3 needs `python3 initialize_files.py` in framework/audio_engine
# first (BUILD.md); without it the target is silently absent, hence the guard.
set(AUDIO_ENGINE_BUILD_DECODERS ON CACHE BOOL "" FORCE)
add_subdirectory(${REPO_ROOT}/framework/audio_engine ${CMAKE_BINARY_DIR}/audio_engine)
if(NOT TARGET ae_flac)
    message(FATAL_ERROR "ae_flac is missing: run `git submodule update --init --recursive`")
endif()
if(NOT TARGET ae_mp3)
    message(FATAL_ERROR "ae_mp3 is missing: run `python3 initialize_files.py` in "
                        "framework/audio_engine (BUILD.md, One-time setup)")
endif()

# ── archive_engine ── only the fs module (listDir, all-files access). ARCHIVE is
# forced OFF because it downloads libarchive at configure time (BUILD.md pitfall 9).
set(ARC_BUILD_ARCHIVE OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_NET     OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_TAG     OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_FS      ON  CACHE BOOL "" FORCE)
add_subdirectory(${REPO_ROOT}/framework/archive_engine/core ${CMAKE_BINARY_DIR}/archive_engine)

# ── vk_canvas ──
add_subdirectory(${VKC}/core ${CMAKE_BINARY_DIR}/vk_canvas_core)

# ── app_shell ── (lives inside vk_canvas). The app name is the logcat tag.
set(APP_SHELL_APP_NAME "simple_clock" CACHE STRING "" FORCE)
set(APP_SHELL_NATIVE_APP_GLUE_DIR ${NATIVE_APP_GLUE} CACHE PATH "" FORCE)
add_subdirectory(${VKC}/app_shell ${CMAKE_BINARY_DIR}/app_shell)
# ui_metrics.cc includes ui_min_text_size.gen.h; see generated/ for the stand-in.
target_include_directories(app_shell PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/generated)

# ── our pure core ──
add_subdirectory(${REPO_ROOT}/core ${CMAKE_BINARY_DIR}/clock_core)

# ── shaders → APK assets ── VceShaders.cmake defaults slangc to a Windows SDK path,
# so the one on PATH is found and forced first (BUILD.md pitfall 5).
find_program(SLANGC slangc REQUIRED)
set(VCE_SLANGC ${SLANGC} CACHE FILEPATH "" FORCE)
set(SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/app/src/main/assets/shaders)
include(${VKC}/cmake/VceShaders.cmake)

# Every canvas shader (overlay/image/shape/composite + tiling/coverage) is in
# vk_canvas/shaders_src; the font engine owns only the text ones (text_*, glyph_*).
vce_compile_slang(clock_font_shaders ${SHADER_DIR}
    ${FONT_ENGINE_DIR}/shaders_src text_vert text_frag glyph_area glyph_resolve)
vce_compile_slang_stage(clock_vk_canvas_compute_shaders ${SHADER_DIR}
    ${VKC}/shaders_src compute tiling coverage)
vce_compile_slang(clock_vk_canvas_shaders ${SHADER_DIR}
    ${VKC}/shaders_src composite_vert composite_frag overlay_vert overlay_frag
    image_vert image_frag shape_vert shape_frag)

# ── the app ──
# GLOB is acceptable: these directories are small and owned by this repo (BUILD.md).
file(GLOB GUI_SRC ${REPO_ROOT}/gui/src/*.cc ${REPO_ROOT}/gui/src/screens/*.cc)
file(GLOB PLAT_SRC ${CMAKE_CURRENT_LIST_DIR}/platform/*.cc)
add_library(simple_clock SHARED
    src/main.cc
    ${GUI_SRC}
    ${PLAT_SRC}
    ${VKC}/platform/android/android_platform.cc
    ${NATIVE_APP_GLUE}/android_native_app_glue.c)
target_include_directories(simple_clock PRIVATE
    ${NATIVE_APP_GLUE}
    ${VKC}/platform/android
    ${REPO_ROOT}/gui/src
    ${CMAKE_CURRENT_LIST_DIR}/platform
    ${REPO_ROOT}/framework/audio_engine
    ${CMAKE_CURRENT_SOURCE_DIR}/generated)
target_link_libraries(simple_clock
    app_shell app_shell_android clock_core vk_canvas_engine vk_canvas_text ae_core
    ae_flac ae_mp3 arc_fs
    aaudio android log)
add_dependencies(simple_clock
    clock_font_shaders clock_vk_canvas_compute_shaders clock_vk_canvas_shaders)
# Keep native_app_glue's ANativeActivity_onCreate alive against linker GC; without it
# the activity opens to a black screen and exits (BUILD.md pitfall 3).
target_link_options(simple_clock PRIVATE -u ANativeActivity_onCreate)

# ── fonts: allowlist copy of the two faces into APK assets (ADR-008) ──
# The fonts submodule is ~123 MiB; only these two files ship.
set(FONT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/app/src/main/assets/fonts)
foreach(f newcomputermodern/NewCM10-Regular.otf newcomputermodern/NewCMMono10-Regular.otf)
    get_filename_component(n ${f} NAME)
    add_custom_command(TARGET simple_clock POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${FONT_DIR}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${REPO_ROOT}/assets/fonts/${f} ${FONT_DIR}/${n})
endforeach()
