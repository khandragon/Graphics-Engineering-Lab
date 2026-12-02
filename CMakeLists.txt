cmake_minimum_required(VERSION 3.23)

project(GraphicsEngineeringLab
    VERSION 0.1.0
    DESCRIPTION "DirectX 12 Graphics Engineering Lab"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Reusable math library for vector/matrix operations
add_library(MathLib STATIC
    src/math/Vec3.cpp
)

# PUBLIC ensures any target linking MathLib automatically gets this include path
target_include_directories(MathLib PUBLIC
    "${CMAKE_SOURCE_DIR}/src"
)

# Force Win32 GUI subsystem so you use WinMain (or keep console for debug logs)
add_executable(GraphicsLab WIN32
    src/main.cpp
    src/Diagnostics.cpp
)

# Core Windows & DirectX 12 definitions
target_compile_definitions(GraphicsLab PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    $<$<CONFIG:Debug>:_DEBUG>
)

# Strict MSVC warnings + multi-processor compilation
target_compile_options(GraphicsLab PRIVATE
    /W4
    /permissive-
    /MP
)

# Link native Windows SDK DirectX 12 libraries
target_link_libraries(GraphicsLab PRIVATE
    d3d12.lib
    dxgi.lib
    dxguid.lib
    user32.lib
)

# Copy HLSL shaders and assets next to the executable on every build
add_custom_command(TARGET GraphicsLab POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/shaders"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/shaders"
    "$<TARGET_FILE_DIR:GraphicsLab>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/assets"
    "$<TARGET_FILE_DIR:GraphicsLab>/assets"
    COMMENT "Copying HLSL shaders and assets to executable folder..."
)

# Unit tests for the Math library
add_executable(MathTests
    tests/MathTests.cpp
)

target_compile_options(MathTests PRIVATE
    /W4
    /permissive-
    /MP
)

target_link_libraries(MathTests PRIVATE
    MathLib
)

# Optional: Enable CTest for your tests/ directory
enable_testing()
add_test(NAME Vec3Tests COMMAND MathTests)
