#include <iostream>
#include <cstdint>
#if VTF_SAFETY_CRITICAL
  #include "vulkan/vulkan_sc_core.h"
#else
  #include "vulkan/vulkan_core.h"
#endif
#include "vtf_libs_version.hpp"

int main()
{
	std::cout
		<< VK_API_VERSION_VARIANT(VTF_LIBS_VERSION_COMPLETE) << ','
		<< VK_API_VERSION_MAJOR(VTF_LIBS_VERSION_COMPLETE) << ','
		<< VK_API_VERSION_MINOR(VTF_LIBS_VERSION_COMPLETE) << ','
		<< VK_API_VERSION_PATCH(VTF_LIBS_VERSION_COMPLETE);

	return 0;
}
