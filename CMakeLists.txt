cmake_minimum_required(VERSION 3.21)

project(LinkSprintMod
    VERSION 1.0.0
    DESCRIPTION "Customizable sprint + FOV mod for Ship of Harkinian (SoH Mod Loader)"
    LANGUAGES CXX
)

if(NOT WIN32)
    message(FATAL_ERROR "This project targets Windows only.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Configure this project with a 64-bit generator (x64).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(link_sprint_plugin SHARED
    src/link_sprint_plugin.cpp
    src/build_profiles.cpp
    src/inline_hook.cpp
    src/sprint_config.cpp
)
set_target_properties(link_sprint_plugin PROPERTIES
    OUTPUT_NAME "50_LinkSprint"
    PREFIX ""
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/package/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/package/plugins"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/package/plugins"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/package/plugins"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
)
target_include_directories(link_sprint_plugin PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_definitions(link_sprint_plugin PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)
target_compile_options(link_sprint_plugin PRIVATE /W4 /EHsc /permissive-)
target_link_libraries(link_sprint_plugin PRIVATE user32)

enable_testing()
add_executable(test_link_sprint
    tests/test_link_sprint.cpp
    src/build_profiles.cpp
    src/inline_hook.cpp
    src/sprint_config.cpp
)
target_include_directories(test_link_sprint PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_definitions(test_link_sprint PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)
target_compile_options(test_link_sprint PRIVATE /W4 /EHsc /permissive-)
add_test(NAME LinkSprintTests COMMAND test_link_sprint)
