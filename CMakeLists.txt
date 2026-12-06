cmake_minimum_required(VERSION 3.20)

# GLFW 3.4 (min 3.4) and GLM 1.0.1 (policy 3.2) predate CMake 4; 3.10 also silences the < 3.10 deprecation notice.
set(CMAKE_POLICY_VERSION_MINIMUM 3.10 CACHE STRING "Minimum policy version for fetched dependencies")

project(lanterns LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

include(FetchContent)

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/releases/download/3.4/glfw-3.4.zip
    SYSTEM)

set(GLM_BUILD_TESTS   OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glm
    URL https://github.com/g-truc/glm/archive/refs/tags/1.0.1.tar.gz
    SYSTEM)

FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.9b.tar.gz)

FetchContent_Declare(stb
    URL https://raw.githubusercontent.com/nothings/stb/9600522de53973336fa033a289858a4354cbb04c/stb_image_write.h
    DOWNLOAD_NO_EXTRACT TRUE)

FetchContent_MakeAvailable(glfw glm imgui stb)

add_subdirectory(external/glad)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)
# Item hooks for --ui-test (src/ui/UiTest.cpp); inert until the test turns them on.
target_compile_definitions(imgui PUBLIC IMGUI_ENABLE_TEST_ENGINE)

add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${stb_SOURCE_DIR})

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
add_executable(lanterns
    src/main.cpp
    src/App.cpp
    src/DemoDirector.cpp
    src/fx/FireEmitter.cpp
    src/fx/LodManager.cpp
    src/fx/ParticleSystem.cpp
    src/fx/SmokeEmitter.cpp
    src/gfx/GLCheck.cpp
    src/gfx/Shader.cpp
    src/gfx/Mesh.cpp
    src/gfx/Camera.cpp
    src/gfx/Framebuffer.cpp
    src/gfx/GpuTimer.cpp
    src/gfx/Screenshot.cpp
    src/render/DebugGridRenderer.cpp
    src/render/DebugLines.cpp
    src/render/FlowDebug.cpp
    src/render/LanternRenderer.cpp
    src/render/LanternTrails.cpp
    src/render/LightManager.cpp
    src/render/ParticleRenderer.cpp
    src/render/PlanarReflection.cpp
    src/render/PostProcess.cpp
    src/render/Renderer.cpp
    src/render/ShorelineRenderer.cpp
    src/render/SkyRenderer.cpp
    src/render/WaterRenderer.cpp
    src/render/WaveCheck.cpp
    src/sim/Flicker.cpp
    src/sim/FlowField.cpp
    src/sim/LanternSim.cpp
    src/sim/Noise.cpp
    src/sim/RippleSim.cpp
    src/sim/SpatialHash.cpp
    src/sim/WaveModel.cpp
    src/ui/DebugUI.cpp
    src/ui/UiTest.cpp)

target_include_directories(lanterns PRIVATE src)
find_package(Threads REQUIRED)
target_link_libraries(lanterns PRIVATE glad glm::glm imgui stb Threads::Threads) # imgui brings glfw
target_compile_definitions(lanterns PRIVATE
    GLFW_INCLUDE_NONE
    SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders"
    SCREENSHOT_DIR="${CMAKE_SOURCE_DIR}/docs/screenshots"
    UI_FONT_PATH="${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(lanterns PRIVATE -Wall -Wextra -Wpedantic)
elseif(MSVC)
    target_compile_options(lanterns PRIVATE /W4)
endif()

# Put the executable at build/lanterns regardless of generator.
set_target_properties(lanterns PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# ---------------------------------------------------------------------------
# Tests (ctest). The check modes compare the GPU result against an independent CPU model and exit
# non-zero on failure, so they need a GPU and a window session; screenshots go to the build tree.
# ---------------------------------------------------------------------------
enable_testing()
set(LANTERNS_TEST_ARGS --window 640x360 --no-ui)
add_test(NAME wave_check
    COMMAND lanterns --screenshot ${CMAKE_BINARY_DIR}/test_wave.png ${LANTERNS_TEST_ARGS} --frames 60 --wave-check)
add_test(NAME flow_check
    COMMAND lanterns --screenshot ${CMAKE_BINARY_DIR}/test_flow.png ${LANTERNS_TEST_ARGS} --frames 60 --flow-check)
add_test(NAME ripple_check
    COMMAND lanterns --screenshot ${CMAKE_BINARY_DIR}/test_ripple.png ${LANTERNS_TEST_ARGS}
            --frames 300 --camera reference --splat --ripple-check)
# Clicks, drags and types into every panel control and fails if one changes nothing.
add_test(NAME ui_controls COMMAND lanterns --ui-test --window 960x600 --camera lantern)
# Invalid command lines must be rejected with a message instead of being clamped or ignored.
foreach(bad "--ui-test;--no-ui" "--lights;17" "--lanterns;0" "--window;640" "--camera;sideways" "--frames;-5" "--bogus")
    string(REPLACE ";" "_" name "${bad}")
    add_test(NAME cli_rejects${name} COMMAND lanterns ${bad})
    set_tests_properties(cli_rejects${name} PROPERTIES PASS_REGULAR_EXPRESSION "Invalid argument|Unknown camera")
endforeach()
