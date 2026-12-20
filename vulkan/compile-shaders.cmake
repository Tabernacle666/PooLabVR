# Optional regeneration. The Windows build uses the checked-in SPIR-V.
find_program(COMPILER NAMES glslang glslangValidator HINTS "$ENV{VULKAN_SDK}/Bin" REQUIRED)
foreach(name live panel gallery)
    foreach(stage vert frag)
        set(id ${name}_${stage})
        execute_process(COMMAND "${COMPILER}" -V --target-env vulkan1.1 -g0 --vn ${id} ${name}.${stage} -o ${id}.inc
                        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}" COMMAND_ERROR_IS_FATAL ANY)
        set(file "${CMAKE_CURRENT_LIST_DIR}/${id}.inc")
        file(READ "${file}" source)
        string(REGEX REPLACE "[ \t]+\n" "\n" source "${source}")
        file(WRITE "${file}" "${source}")
    endforeach()
endforeach()
