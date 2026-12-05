cmake_minimum_required(VERSION 3.30)
project(OASIS LANGUAGES C CXX)
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Windows MSVC x64 required")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
find_package(Vulkan REQUIRED COMPONENTS glslc)
include(FetchContent)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SDK_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SPECIFICATION OFF CACHE BOOL "" FORCE)
set(BUILD_LOADER ON CACHE BOOL "" FORCE)
set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "" FORCE)
FetchContent_Declare(openxr URL https://github.com/KhronosGroup/OpenXR-SDK/archive/refs/tags/release-1.1.63.zip DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(cgltf URL https://github.com/jkuhlmann/cgltf/archive/refs/tags/v1.15.zip DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(openxr cgltf)

add_executable(OASIS WIN32
    src/app/main.cpp src/app/AppSession.cpp src/app/VrInputMapping.cpp
    src/core/InputMapping.cpp src/core/InputSystem.cpp
    src/core/XR.cpp src/core/VulkanRenderer.cpp)
target_include_directories(OASIS PRIVATE src/app src/core "${cgltf_SOURCE_DIR}")
target_compile_definitions(OASIS PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _WIN32_WINNT=0x0A00 KHRONOS_STATIC)
target_compile_options(OASIS PRIVATE /W4 /utf-8 /permissive- /EHsc)
target_link_libraries(OASIS PRIVATE openxr_loader Vulkan::Vulkan user32)
set_target_properties(OASIS PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(SPV_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(SPV_FILES)
foreach(shader basic.vert basic.frag)
    add_custom_command(OUTPUT "${SPV_DIR}/${shader}.spv"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${SPV_DIR}"
        COMMAND "${Vulkan_GLSLC_EXECUTABLE}" --target-env=vulkan1.0 -O "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}" -o "${SPV_DIR}/${shader}.spv"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}"
        VERBATIM)
    list(APPEND SPV_FILES "${SPV_DIR}/${shader}.spv")
endforeach()
add_custom_target(OASISShaders DEPENDS ${SPV_FILES})
add_dependencies(OASIS OASISShaders)
add_custom_target(OASISPackage ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:OASIS>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SPV_FILES} "$<TARGET_FILE_DIR:OASIS>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/phosphor_orbit.glb"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/glove_left.glb"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/glove_right.glb"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/app/input.ini"
        "$<TARGET_FILE_DIR:OASIS>"
    DEPENDS OASIS OASISShaders
    VERBATIM)
