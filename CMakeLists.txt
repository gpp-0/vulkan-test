cmake_minimum_required(VERSION 3.30)

project(escher)

set(CMAKE_CXX_STANDARD 23)

add_executable(escher
    src/main.cpp
    src/util.cpp
    src/vk_util.cpp
)

target_include_directories(escher PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    $ENV{VULKAN_SDK}/Include
)

target_link_directories(escher PRIVATE
    $ENV{VULKAN_SDK}/Lib
)

target_link_libraries(escher PRIVATE
    vulkan-1
    stdc++exp
)

target_compile_options(escher PRIVATE
    -Wall
    -Wmissing-declarations
    -fdiagnostics-color=always
)

target_compile_options(escher PRIVATE
    $<$<CONFIG:Debug>:-g>
)

set_target_properties(escher PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)