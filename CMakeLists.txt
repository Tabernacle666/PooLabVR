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
FetchContent_Declare(meshoptimizer URL https://github.com/zeux/meshoptimizer/archive/a225a5772c29aef9fc8c182791dcaba048817cf9.zip DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_GLTFPACK OFF CACHE BOOL "" FORCE)
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_Declare(oasis_json URL https://github.com/nlohmann/json/archive/55f93686c01528224f448c19128836e7df245f72.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(openxr cgltf meshoptimizer oasis_json)

add_executable(OASISForestBake src/forest/ForestBake.cpp src/forest/ForestCanopy.cpp)
target_include_directories(OASISForestBake PRIVATE src/core "${cgltf_SOURCE_DIR}")
target_link_libraries(OASISForestBake PRIVATE meshoptimizer windowscodecs ole32)
target_compile_definitions(OASISForestBake PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
set(FOREST_ASSETS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/forest/tree_fir01.glb"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/forest/tree_spruce01.glb"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/forest/tree_maple01.glb")
set(FOREST_CACHE "${CMAKE_CURRENT_BINARY_DIR}/forest.clod")
add_custom_command(OUTPUT "${FOREST_CACHE}"
    COMMAND $<TARGET_FILE:OASISForestBake> "${FOREST_CACHE}" ${FOREST_ASSETS}
    DEPENDS OASISForestBake ${FOREST_ASSETS}
    VERBATIM)
add_custom_target(OASISForestData DEPENDS "${FOREST_CACHE}")

add_executable(OASIS WIN32
    src/app/main.cpp src/app/AppSession.cpp src/app/VrInputMapping.cpp
    src/app/vehicle/VulkanBike.cpp src/app/vehicle/VehicleEngineAudio.cpp src/app/vehicle/VehicleEngineDsp.cpp
    src/app/shuttle/VulkanShuttle.cpp src/app/shuttle/ShuttlePilot.cpp src/app/shuttle/ShuttleWake.cpp
    src/app/shuttle/ShuttleAudio.cpp src/app/shuttle/AudioClip.cpp src/app/shuttle/FeedbackProfiles.cpp
    src/core/shuttle/PropulsionVaisseau.cpp
    src/core/InputMapping.cpp src/core/InputSystem.cpp
    src/core/building/BuildingPlan.cpp src/core/building/BuildingGeometry.cpp
    src/core/XR.cpp src/core/VulkanRenderer.cpp src/core/VulkanScreenshot.cpp src/core/ForestTelemetry.cpp src/forest/ForestCanopy.cpp src/forest/ForestRenderer.cpp src/forest/ForestClas.cpp src/forest/ForestClasAllocator.cpp src/forest/ForestClasSparse.cpp src/forest/ForestBlas.cpp src/forest/ForestTlas.cpp src/forest/ForestHitStreaming.cpp)
target_include_directories(OASIS PRIVATE src/app src/app/vehicle src/core src/forest "${cgltf_SOURCE_DIR}")
target_compile_definitions(OASIS PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _WIN32_WINNT=0x0A00 KHRONOS_STATIC)
target_compile_options(OASIS PRIVATE /W4 /utf-8 /permissive- /EHsc)
target_link_libraries(OASIS PRIVATE openxr_loader Vulkan::Vulkan nlohmann_json::nlohmann_json user32 windowscodecs ole32 xaudio2)
set_target_properties(OASIS PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(CAMPUS_MODELS "${CMAKE_CURRENT_BINARY_DIR}/campus-models")
file(MAKE_DIRECTORY "${CAMPUS_MODELS}")
foreach(package PATCH-003-lampadaire PATCH-002-borne-fontaine PATCH-013-xl500r-1982 PATCH-014-atc250es-1985)
    set(archive "${CMAKE_CURRENT_SOURCE_DIR}/assets/campus/${package}.zip")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${archive}")
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${CAMPUS_MODELS}" PATTERNS "*.glb")
endforeach()

set(Z31_ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/assets/campus/vaisseau2_z31_OASIS_assetpack.zip")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${Z31_ARCHIVE}")
file(ARCHIVE_EXTRACT INPUT "${Z31_ARCHIVE}" DESTINATION "${CAMPUS_MODELS}" PATTERNS "assets/vaisseau2_z31.glb")

set(SPV_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(SPV_FILES)
foreach(shader basic.vert basic.frag firefly.frag forest_select.comp forest_partition_setup.comp forest_partition_aggregate.comp forest_clas_allocate.comp forest_assign_blas.comp forest_ptlas_finalize.comp forest_ray.vert forest_ray.frag forest_hit_propagate.comp forest_hit_resolve.comp)
    add_custom_command(OUTPUT "${SPV_DIR}/${shader}.spv"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${SPV_DIR}"
        COMMAND "${Vulkan_GLSLC_EXECUTABLE}" --target-env=vulkan1.2 -O "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}" -o "${SPV_DIR}/${shader}.spv"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/forest_io.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/forest_partitions.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/forest_hits.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/world_light.glsl"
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
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/buildings/oasis" "$<TARGET_FILE_DIR:OASIS>/buildings/oasis"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/office1994/CRT14_Vista_Ivoire.glb"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/office1994/chair_ergonomic01.glb"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/office1994/armchair_lounge02.glb"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/office1994/coffee_table_round01.glb" "$<TARGET_FILE_DIR:OASIS>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CAMPUS_MODELS}/lampadaire_ambre01.glb" "${CAMPUS_MODELS}/borne_fontaine_rouge01.glb" "${CAMPUS_MODELS}/xl500r-1982.glb" "${CAMPUS_MODELS}/atc250es-1985.glb" "$<TARGET_FILE_DIR:OASIS>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CAMPUS_MODELS}/assets/vaisseau2_z31.glb"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/navette_organes.glb" "$<TARGET_FILE_DIR:OASIS>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FOREST_CACHE}" "$<TARGET_FILE_DIR:OASIS>/forest.clod"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:OASIS>/forest"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${FOREST_ASSETS} "$<TARGET_FILE_DIR:OASIS>/forest"
    DEPENDS OASIS OASISShaders OASISForestData
    VERBATIM)
