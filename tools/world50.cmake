# Extract the pinned NVIDIA distribution wheels as ZIPs. No local Toolkit
# or CUDA build customization is needed on the Windows build host.
execute_process(COMMAND py -3 "${CMAKE_SOURCE_DIR}/tools/world50_jobs.py" cancel-retired
    COMMAND_ERROR_IS_FATAL ANY)
function(world50_sdk name url sha)
    set(folder "${CMAKE_BINARY_DIR}/world50-sdk/${name}-${sha}")
    if(NOT EXISTS "${folder}/complete")
        file(MAKE_DIRECTORY "${folder}")
        file(DOWNLOAD "${url}" "${folder}/package.zip" EXPECTED_HASH "SHA256=${sha}" TLS_VERIFY ON SHOW_PROGRESS)
        file(ARCHIVE_EXTRACT INPUT "${folder}/package.zip" DESTINATION "${folder}")
        file(REMOVE "${folder}/package.zip")
        file(TOUCH "${folder}/complete")
    endif()
    set(${name} "${folder}" PARENT_SCOPE)
endfunction()
world50_sdk(W50_CUDA
    "https://files.pythonhosted.org/packages/59/df/e7c3a360be4f7b93cee39271b792669baeb3846c58a4df6dfcf187a7ffab/nvidia_cuda_runtime_cu12-12.9.79-py3-none-win_amd64.whl"
    8e018af8fa02363876860388bd10ccb89eb9ab8fb0aa749aaf58430a9f7c4891)
world50_sdk(W50_NV
    "https://files.pythonhosted.org/packages/3b/a1/7418c046b6e2c418d59e5eeb7cd032be52e438849a49be93879496402e54/nvidia_libnvcomp_cu12-6.1.0.15-py3-none-win_amd64.whl"
    7c0e5bd5314130fc50aa292fcc5a5fdc64ff4a6f6b263e6f49e54a6f497f8b6e)
set(W50_NV "${W50_NV}/nvidia/libnvcomp")
world50_sdk(W50_RTC
    "https://files.pythonhosted.org/packages/52/de/823919be3b9d0ccbf1f784035423c5f18f4267fb0123558d58b813c6ec86/nvidia_cuda_nvrtc_cu12-12.9.86-py3-none-win_amd64.whl"
    72972ebdcf504d69462d3bcd67e7b81edd25d0fb85a2c46d3ea3517666636349)
set(W50_PTX "${CMAKE_BINARY_DIR}/World50PTX.h")
add_custom_command(OUTPUT "${W50_PTX}"
    COMMAND py -3 "${CMAKE_SOURCE_DIR}/tools/world50_ptx.py"
        "${W50_RTC}/nvidia/cuda_nvrtc/bin/nvrtc64_120_0.dll"
        "${CMAKE_SOURCE_DIR}/src/core/World50.cu" "${W50_PTX}"
    DEPENDS src/core/World50.cu src/core/World50.ptx tools/world50_ptx.py VERBATIM)
set(STRATES_PTX "${CMAKE_BINARY_DIR}/World50StratesPTX.h")
add_custom_command(OUTPUT "${STRATES_PTX}"
    COMMAND py -3 "${CMAKE_SOURCE_DIR}/tools/world50_ptx.py"
        "${W50_RTC}/nvidia/cuda_nvrtc/bin/nvrtc64_120_0.dll"
        "${CMAKE_SOURCE_DIR}/tools/world50_variants/strates/World50Strates.cu" "${STRATES_PTX}"
    DEPENDS tools/world50_variants/strates/World50Strates.cu tools/world50_ptx.py VERBATIM)
add_library(World50GPU STATIC src/core/World50Gpu.cpp "${W50_PTX}" "${STRATES_PTX}")
target_compile_definitions(World50GPU PRIVATE OASIS_STRATES_CUDA=1)
target_include_directories(World50GPU PRIVATE "${CMAKE_BINARY_DIR}")
target_compile_definitions(World50GPU PUBLIC OASIS_NVCOMP=1)
target_include_directories(World50GPU PRIVATE "${W50_CUDA}" "${W50_NV}/include")
target_link_libraries(World50GPU PUBLIC "${W50_NV}/lib/nvcomp.lib" "${W50_CUDA}/nvidia/cuda_runtime/lib/x64/cuda.lib")
target_link_libraries(Core PUBLIC World50GPU)
add_library(World50Pack SHARED tools/World50Pack.cpp)
target_include_directories(World50Pack PRIVATE src/core)
target_link_libraries(World50Pack PRIVATE World50GPU)
set_target_properties(World50Pack PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_executable(World50Check tools/World50Check.cpp)
target_include_directories(World50Check PRIVATE src/core)
target_link_libraries(World50Check PRIVATE World50GPU)
set_target_properties(World50Check PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(W50_DEPLOY
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${W50_NV}/bin/nvcomp64_6.dll" "${W50_NV}/bin/nvcomp_cpu64_6.dll" "$<TARGET_FILE_DIR:OASIS>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${W50_NV}/LICENSE" "$<TARGET_FILE_DIR:OASIS>/nvcomp-LICENSE.txt")
# Adding a versioned block decoder reconfigures the game, never the launcher.
file(GLOB W50_CODECS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/core/world50_codecs/*.h"
    "${CMAKE_SOURCE_DIR}/src/core/world50_codecs/global/*.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tools/world50_jobs.py")
execute_process(COMMAND py -3 "${CMAKE_SOURCE_DIR}/tools/world50_jobs.py" codecs
    "${CMAKE_CURRENT_BINARY_DIR}/generated/World50Additional.h" COMMAND_ERROR_IS_FATAL ANY)
add_library(World50Spatial SHARED tools/World50SpatialPack.cpp)
target_include_directories(World50Spatial PRIVATE src/core)
set_target_properties(World50Spatial PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_library(World50Prisme SHARED tools/world50_variants/prisme/pack.cpp)
target_include_directories(World50Prisme PRIVATE src/core)
target_link_libraries(World50Prisme PRIVATE World50GPU)
set_target_properties(World50Prisme PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_custom_target(World50Bake
    ${W50_DEPLOY}
    COMMAND py -3 "${CMAKE_SOURCE_DIR}/tools/world50_variants/prisme/stage.py"
        "$<TARGET_FILE:World50Prisme>" "${W50_NV}/bin" "${CMAKE_SOURCE_DIR}/.oasis-local"
    COMMAND py -3 "${CMAKE_SOURCE_DIR}/tools/world50_variants/prisme/prepare.py"
        "${W50_RTC}/nvidia/cuda_nvrtc/bin/nvrtc64_120_0.dll" "${CMAKE_SOURCE_DIR}/.oasis-local/world50"
    COMMAND py -3 "${CMAKE_SOURCE_DIR}/tools/world50_variants/courbes324/prepare.py"
        "${W50_RTC}/nvidia/cuda_nvrtc/bin/nvrtc64_120_0.dll" "${CMAKE_SOURCE_DIR}/.oasis-local/world50"
    COMMAND py -3 "${CMAKE_SOURCE_DIR}/tools/world50_jobs.py" prepare "$<TARGET_FILE_DIR:OASIS>/earth" "$<TARGET_FILE:World50Spatial>"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    DEPENDS OASIS World50Spatial World50Prisme VERBATIM)
