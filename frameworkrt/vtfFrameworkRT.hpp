#ifndef __VTF_FRAMEWORK_RT_HPP_INCLUDED__
#define __VTF_FRAMEWORK_RT_HPP_INCLUDED__

#include "vtfVkUtils.hpp"

namespace vtf
{

VkDeviceAddress getAccelerationStructureDeviceAddress (add_cref<std::any> accelerationStructure);

} // namespace vtf

#endif // __VTF_FRAMEWORK_RT_HPP_INCLUDED__
