# Shared toolchain / dependency setup for both vtf-libs and vtf-app.
# Included from each package's top-level CMakeLists.txt. Paths resolve relative to
# this file (vtf-libs/cmake), so the consumer does not need to know the libs layout.
include_guard(GLOBAL)

if(${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
    message(STATUS "OS is ${CMAKE_SYSTEM_NAME}")
    set(SYSTEM_OS_LINUX 1)
    set(SYSTEM_OS_WINDOWS 0)
elseif (${CMAKE_SYSTEM_NAME} STREQUAL "Windows")
    message(STATUS "OS is ${CMAKE_SYSTEM_NAME}")
    set(SYSTEM_OS_LINUX 0)
    set(SYSTEM_OS_WINDOWS 1)
endif()
add_definitions(-DSYSTEM_OS_LINUX=${SYSTEM_OS_LINUX})
add_definitions(-DSYSTEM_OS_WINDOWS=${SYSTEM_OS_WINDOWS})
message(STATUS "Define preprocessor constant: SYSTEM_OS_LINUX=${SYSTEM_OS_LINUX}")
message(STATUS "Define preprocessor constant: SYSTEM_OS_WINDOWS=${SYSTEM_OS_WINDOWS}")

set(CMAKE_CXX_STANDARD 17)

if (NOT WIN32)
	set(FPIC_FLAG "-fPIC")
endif()

set(DETECTED_COMPILER_CLANG 1)
set(DETECTED_COMPILER_GNU   2)
set(DETECTED_COMPILER_MSVC  3)

if (CHECK_MEMORY_LEAKS)
	add_definitions(-DCHECK_MEMORY_LEAKS=1)
endif()

add_definitions(-DDETECTED_COMPILER_CLANG=${DETECTED_COMPILER_CLANG})
add_definitions(-DDETECTED_COMPILER_GNU=${DETECTED_COMPILER_GNU})
add_definitions(-DDETECTED_COMPILER_MSVC=${DETECTED_COMPILER_MSVC})

if     (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
	add_definitions(-DDETECTED_COMPILER=${DETECTED_COMPILER_CLANG})
	set(DETECTED_COMPILER 1)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU")
	add_definitions(-DDETECTED_COMPILER=${DETECTED_COMPILER_GNU})
	set(DETECTED_COMPILER 2)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
	add_definitions(-DDETECTED_COMPILER=${DETECTED_COMPILER_MSVC})
	set(DETECTED_COMPILER 3)
else   ()
	add_definitions(-DDETECTED_COMPILER=0)
	set(DETECTED_COMPILER 0)
endif  ()
message(STATUS "Define preprocessor constant: DETECTED_COMPILER=${DETECTED_COMPILER}")

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/Modules)

string(TOUPPER ${CMAKE_GENERATOR} UPPER_CASE_CMAKE_GENERATOR)
string(REGEX MATCH "VISUAL" CURRENT_GENERATOR ${UPPER_CASE_CMAKE_GENERATOR})
if ("${CURRENT_GENERATOR}" STREQUAL "VISUAL")
    # Globally disable terribly onerous warning C26812: Prefer 'enum class' over 'enum' (Enum.3)
	# Warning C4127 - conditional expression is constant
	set(COMMON_BUILD_OPTIONS "/std:c++17 /W4 /GR /wd26812 /MP")
    set(ADDITIONAL_DEBUG_BUILD_OPTIONS "")
    set(ADDITIONAL_RELEASE_BUILD_OPTIONS "")
    set(ADDITIONAL_LIBS "")
else ()
    set(COMMON_BUILD_OPTIONS "-std=c++17 -Wall -Wextra -Wno-long-long -Wconversion -Wno-overloaded-virtual -Wpedantic ${FPIC_FLAG}")
    set(ADDITIONAL_DEBUG_BUILD_OPTIONS "-ggdb -O0")
    set(ADDITIONAL_RELEASE_BUILD_OPTIONS "-O2")
    if (${SYSTEM_OS_LINUX} EQUAL 0)
        set(ADDITIONAL_LIBS "-pthread")
    else ()
        set(ADDITIONAL_LIBS "-pthread -ldl -lm -lstdc++fs -lX11")
    endif ()
endif()

string(TOUPPER "${CMAKE_BUILD_TYPE}" THIS_BUILD_TYPE)
if("${THIS_BUILD_TYPE}" STREQUAL "DEBUG")
    message(STATUS "Setup enabled for debugging")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${COMMON_BUILD_OPTIONS} ${ADDITIONAL_DEBUG_BUILD_OPTIONS}")
else()
    message(STATUS "Setup enabled for release version")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${COMMON_BUILD_OPTIONS} ${ADDITIONAL_RELEASE_BUILD_OPTIONS}")
endif()

# Cached variables only for Cmake-GUI
set(VULKAN_INCLUDE_DIR "" CACHE STRING "Directory with Vulkan includes")
set(VULKAN_LIB_PATH    "" CACHE STRING "Full path to Vulkan link library (reserved; Vulkan is resolved via find_package)")
set(GLFW3_INCLUDE_DIR  "" CACHE STRING "Directory with GLFW v3 includes")
set(GLFW3_LIB_PATH     "" CACHE STRING "Full path to GLFW v3 link library")

set(PROJECT_MODULES_PATH "${CMAKE_CURRENT_LIST_DIR}")
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${PROJECT_MODULES_PATH})
find_package(Git REQUIRED)
find_package(Python REQUIRED)
find_package(LookForDependencies REQUIRED)
message(STATUS "Found Python interpreter: " ${Python_EXECUTABLE})

message(STATUS "Looking for VULKAN_SDK (maybe environment) variable")
if (NOT VULKAN_SDK)
	set (VULKAN_SDK $ENV{VULKAN_SDK})
endif()
if (VULKAN_SDK)
	set (CMAKE_PREFIX_PATH "${VULKAN_SDK};${CMAKE_PREFIX_PATH}")
	find_package(Vulkan REQUIRED)
	get_target_property(VULKAN_INCLUDE_DIR Vulkan::Vulkan INTERFACE_INCLUDE_DIRECTORIES)
	message(STATUS "Found Vulkan SDK in ${VULKAN_SDK}")
	message(STATUS "Set VULKAN_INCLUDE_DIR to ${VULKAN_INCLUDE_DIR}")
endif()

include(${CMAKE_CURRENT_LIST_DIR}/glfw_paths.cmake)

if(NOT EXISTS "${VULKAN_INCLUDE_DIR}" OR NOT EXISTS "${GLFW3_INCLUDE_DIR}" OR NOT EXISTS "${GLFW3_LIB_PATH}")
message(FATAL_ERROR "--- Some of the following do not exist: ---\n"
		"VULKAN_INCLUDE_DIR=${VULKAN_INCLUDE_DIR}\n"
		"GLFW3_INCLUDE_DIR=${GLFW3_INCLUDE_DIR}\n"
		"GLFW3_LIB_PATH=${GLFW3_LIB_PATH}\n"
		"--- Try also: ---\n"
		"VULKAN_SDK=<Vulkan SDK path>\n"
		"LOOK_FOR_GLFW3=<GLFW3 path> [HINT_FOR_GLFW3=[subdir[, ...]]]\n")
endif()

include_directories(${VULKAN_INCLUDE_DIR})
include_directories(${GLFW3_INCLUDE_DIR})

get_filename_component(ABS_GLFW3_LIB_PATH ${GLFW3_LIB_PATH} REALPATH BASE_DIR "${CMAKE_BINARY_DIR}")
set(COMMON_LIBS ${ADDITIONAL_LIBS} ${ABS_GLFW3_LIB_PATH})

if ("${VULKAN_DRIVER}" STREQUAL "")
	if (WIN32)
		set(VULKAN_DRIVER "vulkan-1.dll")
	else()
		set(VULKAN_DRIVER "libvulkan.so")
	endif()
endif()

if (VTF_SAFETY_CRITICAL)
	add_definitions(-DVTF_SAFETY_CRITICAL=1)
	message(STATUS "Define preprocessor constant: VTF_SAFETY_CRITICAL=1")
else()
	add_definitions(-DVTF_SAFETY_CRITICAL=0)
	message(STATUS "Define preprocessor constant: VTF_SAFETY_CRITICAL=0")
endif()

# Since 1.0.1 version
set(VTF_LIBS_VERSION_ENABLED 1)
add_compile_definitions(VTF_LIBS_VERSION_ENABLED)

if(VTF_AS_DLL)
	add_definitions(-DVTF_AS_DLL=1)
	message(STATUS "Define preprocessor constant: VTF_AS_DLL=1")
else()
	add_definitions(-DVTF_AS_DLL=0)
	message(STATUS "Define preprocessor constant: VTF_AS_DLL=0")
endif()

# Detects the Vulkan header version and defines VULKAN_HEADER_VERSION_*,
# VK_VERSION_1_4_AVAILABLE and DESCRIPTOR_HEAP_AVAILABLE. Folded into the shared
# setup so both the libraries (framework) and the executable (tests) see them.
include(${CMAKE_CURRENT_LIST_DIR}/../getvkhver/getvkhver.cmake)

