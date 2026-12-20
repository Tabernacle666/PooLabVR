cmake_minimum_required(VERSION 3.21)
project(FairladyLab VERSION 0.10.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/W4 /permissive- /EHsc /utf-8)
    add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
endif()
add_library(FairladyCore STATIC
    src/PowertrainSimulation.cpp src/ProceduralAudioDSP.cpp src/UserLibrary.cpp
    src/Bank.cpp src/Studio.cpp src/StudioFile.cpp oasis/VehicleEngineDsp.cpp)
if(WIN32)
    add_executable(FairladyLab WIN32 src/main.cpp src/FairladyApp.cpp src/StudioView.cpp
        src/GamepadInput.cpp src/XAudioOutput.cpp)
    target_link_libraries(FairladyLab PRIVATE FairladyCore d3d11 dxgi d2d1 dwrite
        windowscodecs xinput xaudio2 shell32 ole32)
    add_custom_target(FairladyAssets
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets"
        VERBATIM)
    add_dependencies(FairladyLab FairladyAssets)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT FairladyLab)
endif()
enable_testing()
foreach(test core_smoke bank_check z31_july devil_check studio_check)
    add_executable(${test} tests/${test}.cpp)
    target_link_libraries(${test} PRIVATE FairladyCore)
    add_test(NAME ${test} COMMAND ${test})
endforeach()
add_test(NAME original_signals COMMAND bank_check --reference)
