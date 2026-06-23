set(VERDIR ${CMAKE_CURRENT_LIST_DIR})

# Always start from a clean build tree: a stale cache (e.g. one committed from
# another machine, or left by a previous parent configure) makes the sub-configure fail.
file(REMOVE_RECURSE ${VERDIR}/build)

set(INCLUDES_FILE "${VERDIR}/build/framework_config.cmake")
get_target_property(GETVTFLIBSVER_INC_LIST framework INCLUDE_DIRECTORIES)
file(WRITE "${INCLUDES_FILE}" "set(IMPORTED_FRAMEWORK_INCLUDES \"${GETVTFLIBSVER_INC_LIST}\")\n")

set(CONFIG_FILE "${VERDIR}/build/parent_cache_dump.cmake")
get_directory_property(FRAMEWORK_DEFS COMPILE_DEFINITIONS)
file(WRITE "${CONFIG_FILE}" "set(FRAMEWORK_DEFS \"${FRAMEWORK_DEFS}\")\n")

set(COMP "${CMAKE_CXX_COMPILER}")
execute_process(
    COMMAND ${CMAKE_COMMAND}
            -B ${VERDIR}/build
            -S ${VERDIR}
            -DCMAKE_CXX_COMPILER=${COMP}
	OUTPUT_QUIET
	ERROR_QUIET
	RESULT_VARIABLE CONF_RESULT
)
if (NOT CONF_RESULT EQUAL 0)
	message(FATAL_ERROR "Failed to configure getvtflibsver")
endif()

execute_process(
	COMMAND ${CMAKE_COMMAND} --build ${VERDIR}/build --target getvtflibsver
	OUTPUT_QUIET
	ERROR_QUIET
	RESULT_VARIABLE BUILD_RESULT
)
if (NOT BUILD_RESULT EQUAL 0)
	message(FATAL_ERROR "Failed to build getvtflibsver")
endif()

file(GLOB_RECURSE GETVTFLIBSVER_EXECUTABLE
	"${VERDIR}/*/getvtflibsver${CMAKE_EXECUTABLE_SUFFIX}"
)
if (NOT GETVKHVER_EXECUTABLE)
	message(FATAL_ERROR "Failed to find getvtflibsver executable")
endif()

execute_process(
	COMMAND ${GETVTFLIBSVER_EXECUTABLE}
	OUTPUT_VARIABLE GETVTFLIBSVER_OUTPUT
	ERROR_QUIET
	RESULT_VARIABLE RUN_RESULT
)
if (NOT RUN_RESULT EQUAL 0)
	message(FATAL_ERROR "Failed to run getvtflibsver")
endif()
message(STATUS "Found VTF_LIBS_VERSION_COMPLETE=(${GETVTFLIBSVER_OUTPUT})")

string(REGEX MATCH "([0-9]+),([0-9]+),([0-9]+),([0-9]+)" VERSION_MATCH "${GETVTFLIBSVER_OUTPUT}")
if (VERSION_MATCH)
    string(REGEX REPLACE "([0-9]+),([0-9]+),([0-9]+),([0-9]+)" "\\1" VTF_LIBS_VERSION_VARIANT "${VERSION_MATCH}")
    string(REGEX REPLACE "([0-9]+),([0-9]+),([0-9]+),([0-9]+)" "\\2" VTF_LIBS_VERSION_MAJOR   "${VERSION_MATCH}")
    string(REGEX REPLACE "([0-9]+),([0-9]+),([0-9]+),([0-9]+)" "\\3" VTF_LIBS_VERSION_MINOR   "${VERSION_MATCH}")
    string(REGEX REPLACE "([0-9]+),([0-9]+),([0-9]+),([0-9]+)" "\\4" VTF_LIBS_VERSION_PATCH   "${VERSION_MATCH}")
else()
    message(FATAL_ERROR "Failed to parse VTF_LIBS_VERSION_COMPLETE")
endif()

add_compile_definitions(VTF_LIBS_VERSION_VARIANT=${VTF_LIBS_VERSION_VARIANT})
add_compile_definitions(VTF_LIBS_VERSION_MAJOR=${VTF_LIBS_VERSION_MAJOR})
add_compile_definitions(VTF_LIBS_VERSION_MINOR=${VTF_LIBS_VERSION_MINOR})
add_compile_definitions(VTF_LIBS_VERSION_PATCH=${VTF_LIBS_VERSION_PATCH})

set(VTF_LIBS_VERSION_VARIANT ${VTF_LIBS_VERSION_VARIANT} PARENT_SCOPE)
set(VTF_LIBS_VERSION_MAJOR   ${VTF_LIBS_VERSION_MAJOR} PARENT_SCOPE)
set(VTF_LIBS_VERSION_MINOR   ${VTF_LIBS_VERSION_MINOR} PARENT_SCOPE)
set(VTF_LIBS_VERSION_PATCH   ${VTF_LIBS_VERSION_PATCH} PARENT_SCOPE)

function(check_vtf_libs_version_greater_equal target_version result_var)
    set(current_vtf_libs_version "${VTF_LIBS_VERSION_MAJOR}.${VTF_LIBS_VERSION_MINOR}.${VTF_LIBS_VERSION_PATCH}.${VTF_LIBS_VERSION_VARIANT}")
	if (current_vtf_libs_version VERSION_GREATER_EQUAL target_version)
        set(${result_var} 1 PARENT_SCOPE)
    else()
        set(${result_var} 0 PARENT_SCOPE)
    endif()
endfunction()

