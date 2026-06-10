# vtf-libs: the VTF framework libraries.
# Builds standalone (just the libraries) or is pulled in by vtf-app via
# add_subdirectory(${VTF_LIBS_DIR}) with VTF_LIBS_AS_SUBPROJECT set.

cmake_minimum_required(VERSION 3.10.2)

project(vtf-libs CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/VtfCommon.cmake)

add_subdirectory(pdriver)
include_directories(pdriver)

add_subdirectory(external)
include_directories(
	external/stb
	external/stl_reader
	external/glm
	external/tinygltf
	)

add_subdirectory(driver)
include_directories(driver)

add_subdirectory(console)
include_directories(console)
add_dependencies(console external)

if(OFFLINE_SHADER_COMPILER)
	add_definitions(-DOFFLINE_SHADER_COMPILER=1)
	message(STATUS "Define preprocessor constant: OFFLINE_SHADER_COMPILER=1")
else()
	message(STATUS "OFFLINE_SHADER_COMPILER is OFF")
endif()
add_subdirectory(compiler)
include_directories(compiler)

if(RENDERDOC_APP_HEADER)
	if(RENDERDOC_LIB)
		add_definitions(-DRENDERDOC_LIB="${RENDERDOC_LIB}")
		message(STATUS "Define preprocessor constant: RENDERDOC_LIB=\"${RENDERDOC_LIB}\"")
	else()
		if(${SYSTEM_OS_WINDOWS})
			add_definitions(-DRENDERDOC_LIB=renderdoc.dll)
			message(STATUS "Define preprocessor constant: RENDERDOC_LIB=renderdoc.dll")
		else()
			add_definitions(-DRENDERDOC_LIB=renderdoc.so)
			message(STATUS "Define preprocessor constant: RENDERDOC_LIB=renderdoc.so")
		endif()
	endif()
	add_definitions(-DRENDERDOC_APP_HEADER="${RENDERDOC_APP_HEADER}")
	message(STATUS "Define preprocessor constant: RENDERDOC_APP_HEADER=\"${RENDERDOC_APP_HEADER}\"")
else()
	message(STATUS "RENDERDOC_APP_HEADER is OFF")
endif()
add_subdirectory(renderdoc)
include_directories(renderdoc)

add_subdirectory(framework)
include_directories(framework)
add_dependencies(framework external compiler)

add_subdirectory(rejtrejsing)
include_directories(rejtrejsing)
add_dependencies(rejtrejsing external compiler)

# Header search paths the consumer (vtf-app) needs to compile against these libs.
# Replaces the global include_directories() the old monolithic root provided.
set(_vtf_libs_includes
	${CMAKE_CURRENT_SOURCE_DIR}/pdriver
	${CMAKE_CURRENT_SOURCE_DIR}/external/stb
	${CMAKE_CURRENT_SOURCE_DIR}/external/stl_reader
	${CMAKE_CURRENT_SOURCE_DIR}/external/glm
	${CMAKE_CURRENT_SOURCE_DIR}/external/tinygltf
	${CMAKE_CURRENT_SOURCE_DIR}/driver
	${CMAKE_CURRENT_SOURCE_DIR}/console
	${CMAKE_CURRENT_SOURCE_DIR}/compiler
	${CMAKE_CURRENT_SOURCE_DIR}/renderdoc
	${CMAKE_CURRENT_SOURCE_DIR}/framework
	${CMAKE_CURRENT_SOURCE_DIR}/rejtrejsing
	)
if(VTF_LIBS_AS_SUBPROJECT)
	set(VTF_LIBS_INCLUDE_DIRS ${_vtf_libs_includes} PARENT_SCOPE)
else()
	set(VTF_LIBS_INCLUDE_DIRS ${_vtf_libs_includes} CACHE INTERNAL "vtf-libs include directories")
endif()
