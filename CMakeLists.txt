cmake_minimum_required(VERSION 3.25)

project(GraphicsEngineeringLab
    VERSION 0.1.0
    DESCRIPTION "DirectX 12 Graphics Engineering Lab"
    LANGUAGES CXX
)

# 1. Reusable Math Library Target
add_library(MathLib STATIC
    src/math/Vec3.cpp
)

target_compile_features(MathLib PUBLIC cxx_std_20)
set_target_properties(MathLib PROPERTIES CXX_EXTENSIONS OFF)

target_include_directories(MathLib PUBLIC
    "${CMAKE_SOURCE_DIR}/src"
)

target_compile_options(MathLib PRIVATE
    /W4
    /permissive-
    /Zc:__cplusplus
)

# 2. Main Win32 GUI Application Target
add_executable(GraphicsLab WIN32
    src/main.cpp
    src/Diagnostics.cpp
)

set_target_properties(GraphicsLab PROPERTIES CXX_EXTENSIONS OFF)

target_compile_definitions(GraphicsLab PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    $<$<CONFIG:Debug>:_DEBUG>
    APP_BUILD_CONFIG=L"$<CONFIG>"
)

target_compile_options(GraphicsLab PRIVATE
    /W4
    /permissive-
    /Zc:__cplusplus
)

target_link_libraries(GraphicsLab PRIVATE
    MathLib
    user32.lib
)


# 3. Console Unit Test Target
add_executable(MathTests
    tests/MathTests.cpp
)

set_target_properties(MathTests PROPERTIES CXX_EXTENSIONS OFF)

# BUILD-004 & BUILD-006: Add /Zc:__cplusplus and remove /MP
target_compile_options(MathTests PRIVATE
    /W4
    /permissive-
    /Zc:__cplusplus
)

target_link_libraries(MathTests PRIVATE
    MathLib
)

# Enable CTest and register MathTests
enable_testing()
add_test(NAME Vec3Tests COMMAND MathTests)
