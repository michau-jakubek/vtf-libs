#include "vtfVkUtils.hpp"
#include "vtfZUtils.hpp"
#include "vtfFormatUtils.hpp"
#include "vtfPlatformDriver.hpp"
#include "vtfVulkanDriver.hpp"
#include "vulkan/vulkan_to_string.hpp"

#include <functional>
#include <inttypes.h>

#define MKN(enumConstant) #enumConstant
#define MKP(enumConstant) { enumConstant, MKN(enumConstant) }
#define MKPT(enumType, enumConstant, enumName) { enumType(enumConstant), enumName }
#define MK_CASE_RETURN_STRING(enumConstant) case enumConstant: return MKN(enumConstant)

namespace vtf
{

// Unfortunately not thread-safe
std::string vkResultToString (VkResult res)
{
	return vk::to_string(static_cast<vk::Result>(res));
}

std::ostream& operator<<(std::ostream& str, add_cref<ZDistType<QueueFlags, VkQueueFlags>> flags)
{
	return str << vk::to_string(static_cast<vk::QueueFlags>(flags.get()));
}

std::ostream& operator<< (std::ostream& str, add_cref<ZDeviceQueueCreateInfo> props)
{
	str << "VkQueueFamilyProperties[" << props.queueFamilyIndex << "] {\n"
		<< "\tqueueFlags:     " << ZDistType<QueueFlags, VkQueueFlags>(props.queueFlags) << '\n'
		<< "\tqueueCount:     " << props.queueCount << '\n'
		<< "\tsurfaceSupport: " << std::boolalpha << props.surfaceSupport << std::endl;
	return str;
}

std::ostream& operator<< (std::ostream& str, add_cref<VkPrimitiveTopology> topo)
{
	return str << vk::to_string(static_cast<vk::PrimitiveTopology>(topo));
}

std::ostream& operator<< (std::ostream& str, add_cref<VkShaderStageFlagBits> stage)
{
	return str << vk::to_string(static_cast<vk::ShaderStageFlagBits>(stage));
}

strings enumerateInstanceLayers ()
{
	strings propNames;
	uint32_t propertyCount = 0;

	const PFN_vkEnumerateInstanceLayerProperties proc =
		getDriverEnumerateInstanceLayerPropertiesProcAddr();
	ASSERTMSG(proc, "Unable to get vkEnumerateInstanceLayerProperties()");
	VKASSERT((*proc)(&propertyCount, nullptr));

	if (propertyCount)
	{
		propNames.resize(propertyCount);
		std::vector<VkLayerProperties> props(propertyCount);
		VKASSERT((*proc)(&propertyCount, props.data()));
		std::transform(props.begin(), props.end(), propNames.begin(),
					   [](VkLayerProperties& p){return std::string(p.layerName);});
	}

	return propNames;
}

strings enumerateInstanceExtensions (const char* layerName)
{
	strings extensions;
	uint32_t extensionCount = 0;
	const PFN_vkEnumerateInstanceExtensionProperties proc =
		getDriverEnumerateInstanceExtensionPropertiesProcAddr();
	ASSERTMSG((proc != nullptr), "Unable to get vkEnumerateInstanceExtensionProperties()");
	VKASSERTMSG((*proc)(layerName, &extensionCount, nullptr),
		"pLayerName = ", (layerName ? layerName : "nullptr"), ", pPropertyCount = 0");

	if (extensionCount)
	{
		extensions.resize(extensionCount);
		std::vector<VkExtensionProperties> props(extensionCount);
		VKASSERTMSG((*proc)(layerName, &extensionCount, props.data()),
			"pLayerName = ", (layerName ? layerName : "nullptr"), ", pPropertyCount = ", extensionCount);
		std::transform(props.begin(), props.end(), extensions.begin(),
					   [](VkExtensionProperties& p){return std::string(p.extensionName);});
	}

	return extensions;
}

strings enumerateInstanceExtensions (const strings& layerNames)
{
	strings extensions	= enumerateInstanceExtensions(nullptr);
	for (const auto& layerName : layerNames)
	{
		mergeStringsDistinct(extensions, enumerateInstanceExtensions(layerName.c_str()));
	}
	return extensions;
}

static strings enumerateDeviceExtensions (VkInstance instance, VkPhysicalDevice device, const char* layerName)
{
	strings		extensions;
	uint32_t	extensionCount = 0;

	auto vkEnumerateDeviceExtensionProperties = DriverInitializer::getPlatformInstanceProc(
		PFN_vkEnumerateDeviceExtensionProperties(), PFN_vkGetInstanceProcAddr(),
			instance, "vkEnumerateDeviceExtensionProperties");
	VKASSERT(VTF_CALL_CHECK(vkEnumerateDeviceExtensionProperties, device, layerName, &extensionCount, nullptr));

	if (extensionCount)
	{
		extensions.resize(extensionCount);
		std::vector<VkExtensionProperties> props(extensionCount);
		VKASSERT(VTF_CALL_CHECK(vkEnumerateDeviceExtensionProperties, device, layerName, &extensionCount, props.data()));
		std::transform(props.begin(), props.end(), extensions.begin(),
					   [](VkExtensionProperties& p){return std::string(p.extensionName);});
	}

	return extensions;
}

strings enumerateDeviceExtensions (VkInstance instance, VkPhysicalDevice device, add_cref<strings> layerNames)
{
	strings extensions = enumerateDeviceExtensions(instance, device, nullptr);
	for (const auto& layerName : layerNames)
	{
		mergeStringsDistinct(extensions, enumerateDeviceExtensions(instance, device, layerName.c_str()));
	}
	return extensions;
}

add_ref<std::ostream> printPhysicalDeviceFeatures (
	add_cref<VkPhysicalDeviceFeatures> features,
	add_ref<std::ostream> str,
	uint32_t indent)
{
	const std::string si(indent, ' ');
	if (features.robustBufferAccess)						str << si << "robustBufferAccess: true" << std::endl;
	if (features.fullDrawIndexUint32)						str << si << "fullDrawIndexUint32: true" << std::endl;
	if (features.imageCubeArray)							str << si << "imageCubeArray: true" << std::endl;
	if (features.independentBlend)							str << si << "independentBlend: true" << std::endl;
	if (features.geometryShader)							str << si << "geometryShader: true" << std::endl;
	if (features.tessellationShader)						str << si << "tessellationShader: true" << std::endl;
	if (features.sampleRateShading)							str << si << "sampleRateShading: true" << std::endl;
	if (features.dualSrcBlend)								str << si << "dualSrcBlend: true" << std::endl;
	if (features.logicOp)									str << si << "logicOp: true" << std::endl;
	if (features.multiDrawIndirect)							str << si << "multiDrawIndirect: true" << std::endl;
	if (features.drawIndirectFirstInstance)					str << si << "drawIndirectFirstInstance: true" << std::endl;
	if (features.depthClamp)								str << si << "depthClamp: true" << std::endl;
	if (features.depthBiasClamp)							str << si << "depthBiasClamp: true" << std::endl;
	if (features.fillModeNonSolid)							str << si << "fillModeNonSolid: true" << std::endl;
	if (features.depthBounds)								str << si << "depthBounds: true" << std::endl;
	if (features.wideLines)									str << si << "wideLines: true" << std::endl;
	if (features.largePoints)								str << si << "largePoints: true" << std::endl;
	if (features.alphaToOne)								str << si << "alphaToOne: true" << std::endl;
	if (features.multiViewport)								str << si << "multiViewport: true" << std::endl;
	if (features.samplerAnisotropy)							str << si << "samplerAnisotropy: true" << std::endl;
	if (features.textureCompressionETC2)					str << si << "textureCompressionETC2: true" << std::endl;
	if (features.textureCompressionASTC_LDR)				str << si << "textureCompressionASTC_LDR: true" << std::endl;
	if (features.textureCompressionBC)						str << si << "textureCompressionBC: true" << std::endl;
	if (features.occlusionQueryPrecise)						str << si << "occlusionQueryPrecise: true" << std::endl;
	if (features.pipelineStatisticsQuery)					str << si << "pipelineStatisticsQuery: true" << std::endl;
	if (features.vertexPipelineStoresAndAtomics)			str << si << "vertexPipelineStoresAndAtomics: true" << std::endl;
	if (features.fragmentStoresAndAtomics)					str << si << "fragmentStoresAndAtomics: true" << std::endl;
	if (features.shaderTessellationAndGeometryPointSize)	str << si << "shaderTessellationAndGeometryPointSize: true" << std::endl;
	if (features.shaderImageGatherExtended)					str << si << "shaderImageGatherExtended: true" << std::endl;
	if (features.shaderStorageImageExtendedFormats)			str << si << "shaderStorageImageExtendedFormats: true" << std::endl;
	if (features.shaderStorageImageMultisample)				str << si << "shaderStorageImageMultisample: true" << std::endl;
	if (features.shaderStorageImageReadWithoutFormat)		str << si << "shaderStorageImageReadWithoutFormat: true" << std::endl;
	if (features.shaderStorageImageWriteWithoutFormat)		str << si << "shaderStorageImageWriteWithoutFormat: true" << std::endl;
	if (features.shaderUniformBufferArrayDynamicIndexing)	str << si << "shaderUniformBufferArrayDynamicIndexing: true" << std::endl;
	if (features.shaderSampledImageArrayDynamicIndexing)	str << si << "shaderSampledImageArrayDynamicIndexing: true" << std::endl;
	if (features.shaderStorageBufferArrayDynamicIndexing)	str << si << "shaderStorageBufferArrayDynamicIndexing: true" << std::endl;
	if (features.shaderStorageImageArrayDynamicIndexing)	str << si << "shaderStorageImageArrayDynamicIndexing: true" << std::endl;
	if (features.shaderClipDistance)						str << si << "shaderClipDistance: true" << std::endl;
	if (features.shaderCullDistance)						str << si << "shaderCullDistance: true" << std::endl;
	if (features.shaderFloat64)								str << si << "shaderFloat64: true" << std::endl;
	if (features.shaderInt64)								str << si << "shaderInt64: true" << std::endl;
	if (features.shaderInt16)								str << si << "shaderInt16: true" << std::endl;
	if (features.shaderResourceResidency)					str << si << "shaderResourceResidency: true" << std::endl;
	if (features.shaderResourceMinLod)						str << si << "shaderResourceMinLod: true" << std::endl;
	if (features.sparseBinding)								str << si << "sparseBinding: true" << std::endl;
	if (features.sparseResidencyBuffer)						str << si << "sparseResidencyBuffer: true" << std::endl;
	if (features.sparseResidencyImage2D)					str << si << "sparseResidencyImage2D: true" << std::endl;
	if (features.sparseResidencyImage3D)					str << si << "sparseResidencyImage3D: true" << std::endl;
	if (features.sparseResidency2Samples)					str << si << "sparseResidency2Samples: true" << std::endl;
	if (features.sparseResidency4Samples)					str << si << "sparseResidency4Samples: true" << std::endl;
	if (features.sparseResidency8Samples)					str << si << "sparseResidency8Samples: true" << std::endl;
	if (features.sparseResidency16Samples)					str << si << "sparseResidency16Samples: true" << std::endl;
	if (features.sparseResidencyAliased)					str << si << "sparseResidencyAliased: true" << std::endl;
	if (features.variableMultisampleRate)					str << si << "variableMultisampleRate: true" << std::endl;
	if (features.inheritedQueries)							str << si << "inheritedQueries: true" << std::endl;
	return str;
}

add_ref<std::ostream> printPhysicalDevice(
	ZDevice device,
	add_ref<std::ostream> str,
	uint32_t deviceIndex)
{
	const auto deviceProps = deviceGetPhysicalProperties(device);
	if (deviceProps.apiVersion >= VK_VERSION_1_2)
	{
		const Version apiVersion = Version::fromUint(deviceProps.apiVersion);
		VkPhysicalDeviceDriverProperties driverProps{};
		driverProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
		deviceGetPhysicalProperties2(device.getParam<ZPhysicalDevice>(), &driverProps);
		str << "Name: \"" << deviceProps.deviceName << "\" "
			<< ", Vendor: " << std::hex << deviceProps.vendorID << std::dec
			<< ", DeviceID: " << std::hex << deviceProps.deviceID << std::dec << ' '
			<< vk::to_string(static_cast<vk::PhysicalDeviceType>(deviceProps.deviceType)) << '\n'
			<< "  " << " API: " << apiVersion
			<< ", Driver: " << driverProps.driverName << ' ' << driverProps.driverInfo << ' '
			<< vk::to_string(static_cast<vk::DriverId>(driverProps.driverID)) << std::endl;
		return str;
	}
	return printPhysicalDevice(deviceProps, str, deviceIndex);
}

add_ref<std::ostream> printPhysicalDevice (
    add_cref<VkPhysicalDeviceProperties> props,
    add_ref<std::ostream>                str,
    uint32_t                             deviceIndex)
{
    const Version apiVersion = Version::fromUint(props.apiVersion);
    const uint32_t driverMajorVersion = (props.driverVersion >> 22) & 0x7F;
    const uint32_t driverMinorVersion = (props.driverVersion >> 12) & 0x3FF;
    const uint32_t driverPatchVersion = props.driverVersion & 0xFFF;
	
	const auto gpuType = [&] {
		switch (props.deviceType)
		{
		case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
			return "(Intergated GPU)";
		case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
			return "(Discrete GPU)";
		case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
			return "(Virtual GPU)";
		case VK_PHYSICAL_DEVICE_TYPE_CPU:
			return "(GPU CPU)";
		default:
			break;
		}
		return "(Unknow GPU type)";
	}();

    if (deviceIndex != INVALID_UINT32)
    {
        str << deviceIndex << ") ";
    }
    str << "Name: \"" << props.deviceName
        << "\"  Vendor: " << std::hex << props.vendorID
        << "  Device: " << std::hex << props.deviceID << ' ' << gpuType << std::endl;
    str << std::dec << "  " << " API: " << apiVersion;
	str << ", Driver version: (" << driverMajorVersion << ", "
		<< driverMinorVersion << ", " << driverPatchVersion << ")\n\n";
    return str;
}

uint32_t computeMipLevelCount (uint32_t width, uint32_t height)
{
	if (width == 0u || height == 0) return 0u;
	return static_cast<uint32_t>(std::min(std::floor(std::log2(width)), std::floor(std::log2(height)))) + 1;
}

std::pair<uint32_t,uint32_t> computeMipLevelWidthAndHeight (uint32_t width, uint32_t height, uint32_t level)
{
	uint32_t nextLevel = 0;
	while (width >= 1 && height >= 1 && nextLevel < level)
	{
		height = height / 2;
		width  = width  / 2;
		nextLevel = nextLevel + 1;
	}
	return { width, height };
}

VkDeviceSize computeMipLevelsPixelCount (uint32_t width, uint32_t height, uint32_t levelCount)
{
	ASSERTION(width >= 1 && height >= 1);
	VkDeviceSize count = 0;
	auto iLevelCount = make_signed(levelCount);
	while (width >= 1 && height >= 1 && --iLevelCount >= 0)
	{
		count += width * height;
		height /= 2;
		width /= 2;
	}
	return count;
}

std::pair<VkDeviceSize, VkDeviceSize>
computeMipLevelsOffsetAndSize (VkFormat format, uint32_t level0Width, uint32_t level0Height,
							   uint32_t baseMipLevel, uint32_t mipLevelCount)
{
	const uint32_t		pixelWidth	= formatGetInfo(format).pixelByteSize;
	const VkDeviceSize	offset		= computeMipLevelsPixelCount(level0Width, level0Height, baseMipLevel) * pixelWidth;
	std::tie(level0Width,level0Height) = computeMipLevelWidthAndHeight(level0Width, level0Height, baseMipLevel);
	const VkDeviceSize	size		= computeMipLevelsPixelCount(level0Width, level0Height, mipLevelCount) * pixelWidth;
	return { offset, size };
}

uint32_t computePixelByteSize (VkFormat format)
{
	const ZFormatInfo info = formatGetInfo(format);
	return info.pixelByteSize;
}

uint32_t computePixelChannelCount (VkFormat format)
{
	const ZFormatInfo info = formatGetInfo(format);
	return info.componentCount;
}

uint32_t sampleFlagsToSampleCount (VkSampleCountFlags flags)
{
	struct
	{
		VkSampleCountFlagBits	bits;
		uint32_t				mask;
	}
	inf[] =
	{
		{ VK_SAMPLE_COUNT_1_BIT,	0x00000001 },
		{ VK_SAMPLE_COUNT_2_BIT,	0x00000002 },
		{ VK_SAMPLE_COUNT_4_BIT,	0x00000004 },
		{ VK_SAMPLE_COUNT_8_BIT,	0x00000008 },
		{ VK_SAMPLE_COUNT_16_BIT,	0x00000010 },
		{ VK_SAMPLE_COUNT_32_BIT,	0x00000020 },
		{ VK_SAMPLE_COUNT_64_BIT,	0x00000040 },
	};
	uint32_t count = 0;
	for (auto i : inf)
	{
		if (flags & i.bits)
			count |= i.mask;
	}
	ASSERTION(count > 0);
	return count;
}

VkExtent2D makeExtent2D (uint32_t width, uint32_t height)
{
	return { width, height };
}

VkExtent2D makeExtent2D (add_cref<VkExtent3D> extent3D)
{
	return { extent3D.width, extent3D.height };
}

VkRect2D makeRect2D (uint32_t width, uint32_t height, int32_t Xoffset, int32_t Yoffset)
{
	VkRect2D rect;
	rect.extent = { width, height };
	rect.offset = { Xoffset, Yoffset };
	return rect;
}

VkRect2D makeRect2D (add_cref<VkExtent2D> extent2D, add_cref<VkOffset2D> offset2D)
{
	VkRect2D rect;
	rect.extent	= extent2D;
	rect.offset	= offset2D;
	return rect;
}

VkExtent3D makeExtent3D (uint32_t width, uint32_t height, uint32_t depth)
{
	VkExtent3D extent{};
	extent.width	= width;
	extent.height	= height;
	extent.depth	= depth;
	return extent;
}

VkOffset2D makeOffset2D (int32_t x, int32_t y)
{
	VkOffset2D offset{};
	offset.x = x;
	offset.y = y;
	return offset;
}

VkOffset3D makeOffset3D (int32_t x, int32_t y, int32_t z)
{
	VkOffset3D offset{};
	offset.x = x;
	offset.y = y;
	offset.z = z;
	return offset;
}

VkViewport makeViewport (uint32_t width, uint32_t height, uint32_t x, uint32_t y, float minDepth, float maxDepth)
{
	VkViewport port;
	port.width		= static_cast<float>(width);
	port.height		= static_cast<float>(height);
	port.x			= static_cast<float>(x);
	port.y			= static_cast<float>(y);
	port.minDepth	= minDepth;
	port.maxDepth	= maxDepth;
	return port;
}

VkViewport makeViewport (add_cref<VkExtent2D> extent, float minDepth, float maxDepth)
{
	VkViewport port;
	port.width = static_cast<float>(extent.width);
	port.height = static_cast<float>(extent.height);
	port.x = 0.0f;
	port.y = 0.0f;
	port.minDepth = minDepth;
	port.maxDepth = maxDepth;
	return port;
}

VkRect2D clampScissorToViewport (add_cref<VkViewport> viewport, add_ref<VkRect2D> inOutScissor)
//(VkViewport viewport, VkRect2D inOutScissor)
{
	if (static_cast<decltype(viewport.x)>(inOutScissor.offset.x) < viewport.x)
		inOutScissor.offset.x = static_cast<decltype(inOutScissor.offset.x)>(viewport.x);

	if (static_cast<decltype(viewport.y)>(inOutScissor.offset.y) < viewport.y)
		inOutScissor.offset.y = static_cast<decltype(inOutScissor.offset.y)>(viewport.y);

//	if ((inOutScissor.offset.x + make_signed(inOutScissor.extent.width)) > viewport.width)
//		inOutScissor.extent.width = viewport.width - inOutScissor.extent.width;
//	if ((inOutScissor.offset.y + make_signed(inOutScissor.extent.height)) > viewport.height)
//		inOutScissor.extent.height = viewport.height - inOutScissor.extent.height;
	return inOutScissor;
}

// TODO add from table
// https://registry.khronos.org/vulkan/specs/1.3-extensions/html/vkspec.html#synchronization-access-types

template<> VkClearColorValue makeClearColorValue<uint32_t> (add_cref<UVec4> color)
{
	VkClearColorValue c;
	c.uint32[0] = color[0];
	c.uint32[1] = color[1];
	c.uint32[2] = color[2];
	c.uint32[3] = color[3];
	return c;
}

template<> VkClearColorValue makeClearColorValue<int32_t> (add_cref<IVec4> color)
{
	VkClearColorValue c;
	c.int32[0] = color[0];
	c.int32[1] = color[1];
	c.int32[2] = color[2];
	c.int32[3] = color[3];
	return c;
}

template<> VkClearColorValue makeClearColorValue<float> (add_cref<Vec4> color)
{
	VkClearColorValue c;
	c.float32[0] = color[0];
	c.float32[1] = color[1];
	c.float32[2] = color[2];
	c.float32[3] = color[3];
	return c;
}

VkColorBlendEquationEXT makeColorBlendEquationExt (add_cref<VkPipelineColorBlendAttachmentState> state)
{
	VkColorBlendEquationEXT eq{};
	eq.srcColorBlendFactor	= state.srcColorBlendFactor;
	eq.dstColorBlendFactor	= state.dstColorBlendFactor;
	eq.colorBlendOp			= state.colorBlendOp;
	eq.srcAlphaBlendFactor	= state.srcAlphaBlendFactor;
	eq.dstAlphaBlendFactor	= state.dstAlphaBlendFactor;
	eq.alphaBlendOp = state.alphaBlendOp;
	return eq;
}

} // namespace vtf
