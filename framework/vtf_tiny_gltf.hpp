#ifndef __VTF_TINY_GLTF_HPP_INCLUDED__

#if DETECTED_COMPILER == DETECTED_COMPILER_MSVC
#include "tiny_gltf.h"
#elif DETECTED_COMPILER == DETECTED_COMPILER_GNU
_Pragma("GCC diagnostic push")
_Pragma("GCC diagnostic ignored \"-Wpragmas\"")
_Pragma("GCC diagnostic ignored \"-Wconversion\"")
_Pragma("GCC diagnostic ignored \"-Wsign-conversion\"")
_Pragma("GCC diagnostic ignored \"-Wimplicit-int-conversion\"")
#include "tiny_gltf.h"
_Pragma("GCC diagnostic pop")
#elif DETECTED_COMPILER == DETECTED_COMPILER_CLANG
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wimplicit-int-conversion"
#include "tiny_gltf.h"
#pragma clang diagnostic pop
#else
#error Unknown compiler. Expected MSVC, GNU or CLANG
#endif

#endif //  __VTF_TINY_GLTF_HPP_INCLUDED__
