cmake_minimum_required(VERSION 3.19)
project(ReactorSimulatorGame)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- CPM.cmake: source-based dependency management (replaces vcpkg) ---
# Every dependency is fetched by git tag and compiled from source under the
# active compiler. One toolchain serves both the desktop build and the future
# Emscripten/WASM web build (MSVC/vcpkg binaries cannot target WASM).
set(CPM_PATH "${CMAKE_BINARY_DIR}/CPM.cmake")
if(NOT EXISTS ${CPM_PATH})
    file(DOWNLOAD
            https://github.com/cpm-cmake/CPM.cmake/releases/latest/download/CPM.cmake
            ${CPM_PATH})
endif()
include(${CPM_PATH})

# raylib bundles its own glfw/stb/miniaudio/etc, so no separate deps are needed.
CPMAddPackage(
        NAME raylib
        GITHUB_REPOSITORY raysan5/raylib
        GIT_TAG 5.5
        OPTIONS
        "BUILD_EXAMPLES OFF"
)

# Reusable function for raylib projects
function(add_raylib_executable TARGET_NAME)
    cmake_parse_arguments(ARG "" "RESOURCES" "SOURCES" ${ARGN})

    # Create executable
    add_executable(${TARGET_NAME} ${ARG_SOURCES})

    # Include project root
    target_include_directories(${TARGET_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

    # Link raylib
    target_link_libraries(${TARGET_NAME} PRIVATE raylib)

    # Windows-specific libraries
    if (WIN32)
        target_link_libraries(${TARGET_NAME} PRIVATE winmm)
    endif()

    # Handle resources if specified
    if (ARG_RESOURCES)
        set(RELEASE_RESOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/bin/${TARGET_NAME}_${PROJECT_VERSION}/Resources/")
        set(DEBUG_RESOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/Resources/")

        target_compile_definitions(
                ${TARGET_NAME}
                PUBLIC
                RESOURCES_PATH=$<IF:$<CONFIG:Release>,"./Resources/","${DEBUG_RESOURCE_DIR}">
        )

        add_custom_command(
                TARGET ${TARGET_NAME}
                POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_RESOURCES}"
                $<IF:$<CONFIG:Release>,"${RELEASE_RESOURCE_DIR}","${DEBUG_RESOURCE_DIR}">
        )
    endif()
endfunction()

# Collect all source files. CONFIGURE_DEPENDS makes the build system re-glob
# on every build invocation, so newly added .cpp / .h files under Classes/
# are picked up without a manual `Reload CMake Project` in CLion.
file(GLOB_RECURSE CLASS_SOURCES CONFIGURE_DEPENDS "Classes/*.cpp")
file(GLOB_RECURSE CLASS_HEADERS CONFIGURE_DEPENDS "Classes/*.h")

# Add the main executable
add_raylib_executable(ReactorSim
        SOURCES
        main.cpp
        ${CLASS_SOURCES}
        ${CLASS_HEADERS}
        RESOURCES
        Resources
)

# Add the project root to the include directories for cleaner include paths.
target_include_directories(ReactorSim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Debug-only: enable the DebugOverlay (F3 toggles hitbox outlines + coord HUD).
# Release builds get inline no-op stubs — zero overhead, zero binary cost.
target_compile_definitions(ReactorSim PRIVATE $<$<CONFIG:Debug>:REACTOR_DEBUG>)

# --- Dear ImGui + ImPlot debug tooling (Debug builds only) ---
# Release links none of this. All three are pure source with no upstream CMake
# target we want, so we fetch the sources (DOWNLOAD_ONLY) and define our own
# static libs — compiled with the same compiler as everything else, so there is
# no ABI mismatch (the original vcpkg-MSVC vs mingw link failure is gone).
#
# Version lock: rlImGui is hard-coupled to a specific imgui API. Commit dc7479b
# (2025-07-18) migrates rlImGui to imgui 1.92's new texture system; ceceffd is the
# last pre-1.92 commit and pairs with imgui v1.91.9 (+ implot v0.16). Bump these
# three only in lockstep.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    CPMAddPackage(NAME imgui   GITHUB_REPOSITORY ocornut/imgui        GIT_TAG v1.91.9 DOWNLOAD_ONLY YES)
    CPMAddPackage(NAME implot  GITHUB_REPOSITORY epezent/implot       GIT_TAG v0.16   DOWNLOAD_ONLY YES)
    CPMAddPackage(NAME rlimgui GITHUB_REPOSITORY raylib-extras/rlImGui
            GIT_TAG ceceffd5e8148d4781f5f58cffe1641cf50f8f68 DOWNLOAD_ONLY YES)

    add_library(imgui STATIC
            ${imgui_SOURCE_DIR}/imgui.cpp
            ${imgui_SOURCE_DIR}/imgui_draw.cpp
            ${imgui_SOURCE_DIR}/imgui_tables.cpp
            ${imgui_SOURCE_DIR}/imgui_widgets.cpp
            ${imgui_SOURCE_DIR}/imgui_demo.cpp
    )
    target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR})

    add_library(implot STATIC
            ${implot_SOURCE_DIR}/implot.cpp
            ${implot_SOURCE_DIR}/implot_items.cpp
            ${implot_SOURCE_DIR}/implot_demo.cpp
    )
    target_include_directories(implot PUBLIC ${implot_SOURCE_DIR})
    target_link_libraries(implot PUBLIC imgui)

    add_library(rlimgui STATIC ${rlimgui_SOURCE_DIR}/rlImGui.cpp)
    target_include_directories(rlimgui PUBLIC ${rlimgui_SOURCE_DIR})
    target_link_libraries(rlimgui PUBLIC imgui raylib)

    target_link_libraries(ReactorSim PRIVATE imgui implot rlimgui)
endif()