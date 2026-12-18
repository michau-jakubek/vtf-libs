# In general: CMAKE_PREFIX_PATH
# Sometime find_package() / find_library() found a desired library
# in the system directory or CMAKE_PREFIX_PATH was overwritten.
# In the above case try:
# -DCMAKE_FIND_USE_SYSTEM_ENVIRONMENT_PATH=OFF / -DCMAKE_FIND_USE_CMAKE_SYSTEM_PATH=OFF (CMake 3.16+):
#    disables default system/environment paths while looking for (find_*).
# -DCMAKE_FIND_PACKAGE_PREFER_CONFIG=ON:
#    enforces prefering of *Config.cmake / *-config.cmake files from an installation
#    instead of older modules Find<Pkg>.cmake, which tend to be more inclined to look
#    into system paths.
# -D<PACKAGE_NAME>_ROOT="/path/to/installation" (e.g. DFMT_ROOT="/opt/my-fmt") —
#    points to the localization of a given package.

# -DCMAKE_PREFIX_PATH DOES NOT WORK !!!
# -Dglslang_DIR=$HOME/out/lib/cmake/glslang/
# $ ls ~/out/lib/cmake/glslang
# glslang-config.cmake  glslang-config-version.cmake  glslang-targets.cmake  glslang-targets-debug.cmake

set(compiler_files
	vtfOfflineCompiler.cpp
	vtfOfflineCompiler.hpp)

if(OFFLINE_SHADER_COMPILER)
	set(compiler_files
		vtfOfflineCompilerX.cpp
		vtfOfflineCompiler.hpp)
	find_package(glslang CONFIG )
	set(compiler_libs glslang::glslang)
	# SPIRV SPIRV-Tools-opt OGLCompiler OSDependent)
    get_target_property(_glslang_loc glslang::glslang IMPORTED_LOCATION)
    if(NOT _glslang_loc)
        get_target_property(_glslang_loc glslang::glslang IMPORTED_LOCATION_RELEASE)
    endif()
    #message(STATUS "glslang::glslang location: ${_glslang_loc}")
    message(STATUS "glslang::glslang location: ${glslang_DIR}")
    #get_target_property(_glslang_inc glslang::glslang INTERFACE_INCLUDE_DIRECTORIES)
    #message(STATUS "glslang::glslang includes: ${_glslang_inc}")
else()
	set(compiler_libs)
endif()
add_library(compiler STATIC ${compiler_files})
target_link_libraries(compiler ${compiler_libs})
target_include_directories(compiler PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../framework)
