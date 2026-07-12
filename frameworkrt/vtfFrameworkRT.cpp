#include "vtfFrameworkRT.hpp"
#include "vtfRTTypes.hpp"

namespace vtf
{

VkDeviceAddress getAccelerationStructureDeviceAddress (add_cref<std::any> accelerationStructure)
{
	if (accelerationStructure.type() == typeid(ZTopAccelerationStructure))
		return accelerationStructureGetDeviceAddress<ZTopAccelerationStructure>(
			std::any_cast<ZTopAccelerationStructure>(accelerationStructure));

	else if (accelerationStructure.type() == typeid(ZBtmAccelerationStructure))
		return accelerationStructureGetDeviceAddress<ZBtmAccelerationStructure>(
			std::any_cast<ZBtmAccelerationStructure>(accelerationStructure));

	else
	{
		ASSERTFALSE("std::any accelerationStructure is not "
			"ZTopAccelerationStructure nor ZBtmAccelerationStructure");
	}

	return 0;
}

} // namespace vtf
