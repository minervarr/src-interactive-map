# Equal Earth Atlas - root build.
#
# The canvas framework is the SUBMODULE src_VkCanvasLbLaw (which itself bundles the font engine as its submodule
# src_VulkanFontEngine). After cloning: git submodule update --init --recursive
#
#   cmake -S . -B build -G Ninja -DVCE_SLANGC=/usr/bin/slangc
#   cmake --build build                 # builds interactive_core + shaders + assets
#
# The windowed program (src/main.cc, Wayland) needs the Linux window glue, which is NOT part of this repository
# (it is per platform): pass -DIM_GLUE_LINUX_DIR=<dir with the wayland glue CMakeLists> (working copy:
# test_VkCanvasLbLaw/glue/linux; recipe: doc_VkCanvasLbLaw/recipes/RECIPE_LINUX_WAYLAND.tex). Without it only the
# platform independent part is built. test_InteractiveMap supplies it for development.

cmake_minimum_required(VERSION 3.22)
project(equal_earth_atlas CXX C)

# ---- Bundled first-party library (submodule, named like its repository). Override with -DVK_CANVAS_DIR=...
set(VK_CANVAS_DIR "${CMAKE_CURRENT_LIST_DIR}/src_VkCanvasLbLaw" CACHE PATH "src_VkCanvasLbLaw (submodule)")
if(NOT EXISTS "${VK_CANVAS_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "src_VkCanvasLbLaw is empty: run  git submodule update --init --recursive")
endif()
set(IM_GLUE_LINUX_DIR "" CACHE PATH "Linux Wayland glue (platform repo / test_VkCanvasLbLaw/glue/linux); empty = no windowed program")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(VCE_ENGINE_DIR ${VK_CANVAS_DIR})

# VceShaders.cmake defaults slangc to a Windows SDK path when VULKAN_SDK is
# unset. On Linux, resolve it from PATH instead so a plain `cmake -S . -B build`
# works; an explicit -DVCE_SLANGC still wins.
if(NOT VCE_SLANGC OR VCE_SLANGC MATCHES "^C:/VulkanSDK")
    find_program(VCE_SLANGC_FROM_PATH NAMES slangc)
    if(VCE_SLANGC_FROM_PATH)
        set(VCE_SLANGC ${VCE_SLANGC_FROM_PATH} CACHE FILEPATH
            "Path to the Slang compiler (slangc)" FORCE)
    endif()
endif()

# The canvas engine (vk_canvas_engine, vk_canvas_text, ...) and, through it, the font engine
# (FONT_ENGINE_DIR defaults to src_VkCanvasLbLaw/src_VulkanFontEngine).
add_subdirectory(${VCE_ENGINE_DIR} ${CMAKE_BINARY_DIR}/vk_canvas_core)
# app_shell: only its pure FrameScheduler (render on demand) is used here.
add_subdirectory(${VCE_ENGINE_DIR}/app_shell ${CMAKE_BINARY_DIR}/app_shell EXCLUDE_FROM_ALL)
if(IM_GLUE_LINUX_DIR)
    add_subdirectory(${IM_GLUE_LINUX_DIR} ${CMAKE_BINARY_DIR}/linux_glue)   # vk_canvas_wayland
endif()

# Shaders compile into <build>/assets/shaders. FileAssetReader resolves assets
# relative to the executable's own directory (/proc/self/exe), so the exe must
# sit at the build root — see RUNTIME_OUTPUT_DIRECTORY below.
include(${VCE_ENGINE_DIR}/cmake/VceShaders.cmake)

# Only the text shaders live in the font engine (the MTSDF/MSDF ones are gone).
vce_compile_slang(compile_font_shaders
    ${CMAKE_BINARY_DIR}/assets/shaders
    ${FONT_ENGINE_DIR}/shaders_src
    text_vert
    text_frag
    glyph_area
    glyph_resolve
)

vce_compile_slang(compile_shaders
    ${CMAKE_BINARY_DIR}/assets/shaders
    ${VCE_ENGINE_DIR}/shaders_src
    composite_vert
    composite_frag
    overlay_vert
    overlay_frag
    image_vert
    image_frag
    shape_vert
    shape_frag
)

# tiling and coverage are compute shaders: they need an explicit stage.
vce_compile_slang_stage(compile_compute_shaders
    ${CMAKE_BINARY_DIR}/assets/shaders
    ${VCE_ENGINE_DIR}/shaders_src
    compute
    tiling
    coverage
)

add_library(interactive_core STATIC
    src/app.cc
    src/data.cc
    src/format.cc
    src/indicators.cc
    src/json.cc
    src/ui.cc
    src/world.cc
)
target_include_directories(interactive_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(interactive_core PUBLIC vk_canvas_engine vk_canvas_text)

# Pinned data is read through FileAssetReader, i.e. <exe_dir>/assets/. Copy it
# there at configure time; data/raw/ stays the source of truth.
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/data/raw/ne_110m_admin_0_countries.geojson
     DESTINATION ${CMAKE_BINARY_DIR}/assets/data)
file(GLOB WB_RAW ${CMAKE_CURRENT_SOURCE_DIR}/data/raw/wb_*.json)
file(COPY ${WB_RAW} DESTINATION ${CMAKE_BINARY_DIR}/assets/data)
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts
     DESTINATION ${CMAKE_BINARY_DIR}/assets)

if(TARGET vk_canvas_wayland)
add_executable(interactive_map
    src/main.cc
)

target_link_libraries(interactive_map PRIVATE vk_canvas_wayland interactive_core app_shell)
add_dependencies(interactive_map compile_font_shaders compile_shaders compile_compute_shaders)

set_target_properties(interactive_map PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)

if(NOT MSVC)
    target_compile_options(interactive_map PRIVATE -Wall -Wextra)
endif()
endif()
