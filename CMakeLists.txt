cmake_minimum_required(VERSION 3.24)
project(Coeur LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CONFIGURATION_TYPES Release CACHE STRING "" FORCE)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
include(FetchContent)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
set(BUILD_LOADER ON CACHE BOOL "" FORCE)
set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)
FetchContent_Declare(meshoptimizer
    URL https://codeload.github.com/zeux/meshoptimizer/zip/9e1f07b159d3cb777f1c67ed31fc11fd117986f4
    URL_HASH SHA256=0a26e578edbe4c392fdc7c41033d50cde2abbf8f598888b1abef6a6333418f49)
FetchContent_Declare(openxr
    URL https://codeload.github.com/KhronosGroup/OpenXR-SDK/zip/release-1.1.63
    URL_HASH SHA256=3c3c040cc13bfc47b476c00204bd8b17fa8faf140048ad2590d5f48a17cb09e4)
option(TORQUE_VK_XR "Run Maree on the active OpenXR runtime" OFF)
option(TORQUE_VK_PROBE "Measure MG2 indexed Vulkan batches without a headset" OFF)
if(TORQUE_VK_PROBE OR TORQUE_VK_XR)
    FetchContent_MakeAvailable(meshoptimizer)
    find_path(VK_HEADERS vulkan/vulkan_core.h HINTS "$ENV{VULKAN_SDK}/Include")
    if(NOT EXISTS "${VK_HEADERS}/vulkan/vulkan_core.h")
        FetchContent_Declare(vkheaders
            GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
            GIT_TAG v1.4.372
            GIT_SHALLOW TRUE
            SOURCE_SUBDIR include)
        FetchContent_MakeAvailable(vkheaders)
        set(VK_HEADERS "${vkheaders_SOURCE_DIR}/include")
    endif()
    FetchContent_Declare(volk
        GIT_REPOSITORY https://github.com/zeux/volk.git
        GIT_TAG vulkan-sdk-1.4.370.0
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR unused)
    FetchContent_MakeAvailable(volk)
    if(TORQUE_VK_XR)
        FetchContent_MakeAvailable(openxr)
        set(vk_target TorqueVkXR)
        add_executable(TorqueVkXR vulkan/GameXR.cpp)
        target_compile_definitions(TorqueVkXR PRIVATE XR_USE_GRAPHICS_API_VULKAN)
        target_link_libraries(TorqueVkXR PRIVATE openxr_loader)
        if(WIN32)
            target_link_libraries(TorqueVkXR PRIVATE winmm sapi ole32 user32)
        endif()
        if(OASIS_LAUNCHER)
            set_target_properties(TorqueVkXR PROPERTIES OUTPUT_NAME OASIS
                RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/build/bin/Release")
        endif()
    else()
        set(vk_target TorqueVkProbe)
        add_executable(TorqueVkProbe tests/measure.cpp)
        target_compile_definitions(TorqueVkProbe PRIVATE TORQUE_VK_PROBE)
    endif()
    target_sources(${vk_target} PRIVATE mg2/Mg2Catalog.cpp mg2/Mg2Cuts.cpp "${volk_SOURCE_DIR}/volk.c")
    target_include_directories(${vk_target} PRIVATE "${volk_SOURCE_DIR}" "${VK_HEADERS}")
    target_compile_definitions(${vk_target} PRIVATE NOMINMAX VK_NO_PROTOTYPES)
    if(MSVC)
        target_compile_options(${vk_target} PRIVATE /EHsc /utf-8 /bigobj)
    endif()
    target_link_libraries(${vk_target} PRIVATE meshoptimizer ${CMAKE_DL_LIBS})
    return()
endif()
FetchContent_Declare(nvapi
    URL https://codeload.github.com/NVIDIA/nvapi/zip/51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e
    URL_HASH SHA256=7f3b786c35734df2572ef92f1346a5459c180446b32850026e0208a5eefa6cd5)
FetchContent_Declare(agility
    URL https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.d3d12/1.620.2/microsoft.direct3d.d3d12.1.620.2.nupkg
    URL_HASH SHA256=70489669c2bbeaf318b62d72b0ac3e753d521387bfc848c9763791c4e920bfcc)
FetchContent_Declare(dxc
    URL https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.dxc/1.9.2607.13/microsoft.direct3d.dxc.1.9.2607.13.nupkg
    URL_HASH SHA256=5d6acd23089b2979a3c1d39b7e31227da989a47b5d9f3db57111ad4717ea537e)
FetchContent_MakeAvailable(meshoptimizer openxr nvapi agility dxc)
set(agility_dir "${agility_SOURCE_DIR}/build/native")
set(compiler "${dxc_SOURCE_DIR}/build/native/bin/x64/dxc.exe")
set(output "${CMAKE_BINARY_DIR}/bin")
file(MAKE_DIRECTORY "${output}/shaders" "${output}/D3D12")
configure_file("${agility_dir}/bin/x64/D3D12Core.dll" "${output}/D3D12/D3D12Core.dll" COPYONLY)
file(STRINGS shaders/entries entries)
foreach(line IN LISTS entries)
    string(REPLACE " " ";" fields "${line}")
    list(GET fields 0 source)
    list(GET fields 1 entry)
    list(GET fields 2 profile)
    set(binary "${output}/shaders/${entry}.cso")
    add_custom_command(OUTPUT "${binary}"
        COMMAND "${compiler}" -I "${nvapi_SOURCE_DIR}" -E ${entry} -T ${profile} -HV 2021 -O3 -Zpr -Qstrip_debug -Qstrip_reflect -Fo "${binary}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${source}"
        DEPENDS shaders/${source} shaders/mg2_ray.hlsl shaders/mg2_pose.hlsli shaders/mg2_fog.hlsli shaders/entries "${compiler}"
        VERBATIM)
    list(APPEND programs "${binary}")
endforeach()
add_custom_target(shaders DEPENDS ${programs})
add_executable(Coeur main.cpp mg2/Mg2Catalog.cpp mg2/Mg2Cuts.cpp mg2/Mg2Acceleration.cpp mg2/Mg2Ptlas.cpp mg2/Mg2Gpu.cpp)
add_dependencies(Coeur shaders)
set_target_properties(Coeur PROPERTIES RUNTIME_OUTPUT_DIRECTORY_RELEASE "${output}")
target_compile_definitions(Coeur PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN XR_USE_PLATFORM_WIN32 XR_USE_GRAPHICS_API_D3D12)
target_compile_options(Coeur PRIVATE /EHsc /utf-8 /bigobj /MP)
target_include_directories(Coeur BEFORE PRIVATE "${agility_dir}/include" "${nvapi_SOURCE_DIR}")
target_link_libraries(Coeur PRIVATE meshoptimizer openxr_loader "${nvapi_SOURCE_DIR}/amd64/nvapi64.lib" d3d12 dxgi dxguid user32 gdi32 winmm sapi ole32)

add_executable(MareeLogic EXCLUDE_FROM_ALL tests/logic.cpp)
add_executable(MareeMeasure EXCLUDE_FROM_ALL tests/measure.cpp mg2/Mg2Catalog.cpp mg2/Mg2Cuts.cpp)
target_link_libraries(MareeMeasure PRIVATE meshoptimizer)
foreach(program MareeLogic MareeMeasure)
    target_compile_options(${program} PRIVATE /EHsc /utf-8 /bigobj)
endforeach()
