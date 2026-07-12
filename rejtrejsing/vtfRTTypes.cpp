#include "vtfRTTypes.hpp"
#include "vtfCUtils.hpp"
#include "vtfZBuffer.hpp"
#include "vtfZBarriers2.hpp"
#include "vtfZCommandBuffer.hpp"
#include "vtfTemplateUtils.hpp"
#include "vtfRTPipeline.hpp"
#include "vtfBacktrace.hpp"
#include "vulkan/vulkan_to_string.hpp"

#include <cstring>
#include <map>
#include <numeric>

namespace vtf
{

void freeAccelerationStructure(ZDevice dev, VkAccelerationStructureKHR str, VkAllocationCallbacksPtr cbs)
{
	add_cref<ZDeviceInterface> di = dev.getInterface();
	VTF_CALL_CHECK(di.vkDestroyAccelerationStructureKHR, *dev, str, cbs);
}

void onEnablingRayTracingFeatures(add_ref<DeviceCaps> caps, uint32_t vk_api_version)
{
	auto rayTracingPipeline = &VkPhysicalDeviceRayTracingPipelineFeaturesKHR::rayTracingPipeline;
	caps.addUpdateFeatureIf(rayTracingPipeline).checkSupported("rayTracingPipeline");
	caps.addExtension(VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME).checkSupported();

	auto accelerationStructure = &VkPhysicalDeviceAccelerationStructureFeaturesKHR::accelerationStructure;
	caps.addUpdateFeatureIf(accelerationStructure).checkSupported("accelerationStructure");
	caps.addExtension(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME).checkSupported();

	if (vk_api_version < VK_API_VERSION_1_2)
	{
		auto bufferDeviceAddress = &VkPhysicalDeviceBufferDeviceAddressFeaturesEXT::bufferDeviceAddress;
		caps.addUpdateFeatureIf(bufferDeviceAddress).checkSupported("bufferDeviceAddress");
		caps.addExtension(VK_EXT_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME).checkSupported();

		caps.addUpdateFeature<VkPhysicalDeviceDescriptorIndexingFeatures>();
	}
	else
	{
		auto bufferDeviceAddress = &VkPhysicalDeviceVulkan12Features::bufferDeviceAddress;
		caps.addUpdateFeatureIf(bufferDeviceAddress).checkSupported("bufferDeviceAddress");
		// Validation Error : [VUID - VkDeviceCreateInfo - pNext - 04748] | MessageID = 0x78c434d4
		// vkCreateDevice() : pCreateInfo->pNext chain includes VkPhysicalDeviceVulkan12Features with
		// bufferDeviceAddress set to VK_TRUE and ppEnabledExtensionNames contains VK_EXT_buffer_device_address.
		// The Vulkan spec states : If the pNext chain includes a VkPhysicalDeviceVulkan12Features structure
		// and VkPhysicalDeviceVulkan12Features::bufferDeviceAddress is VK_TRUE, ppEnabledExtensionNames must
		// not contain VK_EXT_buffer_device_address.

		auto descriptorIndexing = &VkPhysicalDeviceVulkan12Features::descriptorIndexing;
		caps.addUpdateFeatureIf(descriptorIndexing).checkSupported("descriptorIndexing");
	}

	caps.addExtension(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME).checkSupported();

	caps.addUpdateFeatureIf(&VkPhysicalDeviceSynchronization2FeaturesKHR::synchronization2)
		.checkSupported("synchronization2");
	caps.addExtension(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME).checkSupported();

	caps.addExtension(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);// .checkSupported();
	caps.addExtension(VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME).checkSupported();
	caps.addExtension(VK_KHR_SPIRV_1_4_EXTENSION_NAME).checkSupported();
}

ZAccelerationStructureGeometry::ZAccelerationStructureGeometry()
	: VkAccelerationStructureGeometryKHR
	{
		VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR,
		nullptr,
		VK_GEOMETRY_TYPE_MAX_ENUM_KHR,	// geometryType
		{ // VkAccelerationStructureGeometryTrianglesDataKHR    triangles;
		  // VkAccelerationStructureGeometryAabbsDataKHR        aabbs;
		  // VkAccelerationStructureGeometryInstancesDataKHR    instances;
		}, // VkAccelerationStructureGeometryDataKHR geometry
		VK_GEOMETRY_OPAQUE_BIT_KHR
	}
	, m_buffers()
	, m_primitiveCount()
{
}

ZAccelerationStructureGeometry::ZAccelerationStructureGeometry(ZDevice device,
	add_cref<std::vector<Vec3>> vertices, add_cref<std::vector<uint32_t>> indices)
	: ZAccelerationStructureGeometry()
{
	const uint32_t vertexCount = data_count(vertices);
	ASSERTMSG(vertexCount && ((vertexCount % 3u) == 0u), "Vertex count must be a multiplication of 3");

	ZBuffer vertexBuffer = createBuffer<Vec3>(device, vertexCount,
		ZBufferUsageFlags(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
							VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
							VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR));
	bufferWrite(vertexBuffer, vertices);

	this->geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
	add_ref<VkAccelerationStructureGeometryTrianglesDataKHR> triangles = geometry.triangles;
	triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
	triangles.indexType = VK_INDEX_TYPE_NONE_KHR;
	triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
	triangles.vertexData.deviceAddress = bufferGetAddress(vertexBuffer);
	triangles.vertexStride = sizeof(Vec3);
	triangles.maxVertex = vertexCount - 1u;
	m_buffers.emplace_back(vertexBuffer);
	m_primitiveCount = vertexCount / 3u;

	if (const uint32_t indexCount = data_count(indices); indexCount)
	{
		uint32_t maxIndex = 0u;

		ASSERTMSG(((indexCount % 3u) == 0u), "Index count must be a multiplication of 3");
		for (uint32_t i = 0u; i < indexCount; ++i)
		{
			ASSERTMSG(indices[i] < vertexCount, "Index (", i, ") exceeds vertex count (", vertexCount, ")");
			maxIndex = std::max(indices[i], maxIndex);
		}

		ZBuffer indexBuffer = createBuffer<uint32_t>(device, indexCount,
			ZBufferUsageFlags(VK_BUFFER_USAGE_INDEX_BUFFER_BIT,	VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
								VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
								VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR));
		bufferWrite(indexBuffer, indices);

		triangles.indexType = VK_INDEX_TYPE_UINT32;
		triangles.indexData.deviceAddress = bufferGetAddress(indexBuffer);
		triangles.maxVertex = maxIndex;
		m_buffers.emplace_back(indexBuffer);
		m_primitiveCount = indexCount / 3u;
	}
}

ZAccelerationStructureGeometry makeTrianglesGeometry(
	ZDevice device,
	add_cref<std::vector<Vec3>> vertices,
	add_cref<std::vector<uint32_t>> indices)
{
	return ZAccelerationStructureGeometry(device, vertices, indices);
}

void onEnablingOpacityMicromapFeatures(add_ref<DeviceCaps> caps)
{
	caps.addUpdateFeatureIf(&VkPhysicalDeviceOpacityMicromapFeaturesEXT::micromap)
		.checkSupported("micromap");
	caps.addExtension(VK_EXT_OPACITY_MICROMAP_EXTENSION_NAME).checkSupported();
}

void freeMicromap(ZDevice dev, VkMicromapEXT micromap, VkAllocationCallbacksPtr cbs)
{
	add_cref<ZDeviceInterface> di = dev.getInterface();
	VTF_CALL_CHECK(di.vkDestroyMicromapEXT, *dev, micromap, cbs);
}

uint32_t opacityMicromapSubtriangleCount(uint32_t subdivisionLevel)
{
	return 1u << (2u * subdivisionLevel);
}

uint32_t opacityMicromapTriangleBytes(uint32_t mode, uint32_t subdivisionLevel)
{
	const uint32_t numSubtriangles = opacityMicromapSubtriangleCount(subdivisionLevel);
	return (mode == 2u) ? ((numSubtriangles + 7u) / 8u) : ((numSubtriangles + 3u) / 4u);
}

ZOpacityMicromap createOpacityMicromap(ZDevice device, add_cref<OpacityMicromapInfo> info)
{
	ASSERTMSG(info.mode == 2u || info.mode == 4u, "Opacity micromap mode must be 2 or 4");
	ASSERTMSG(info.triangleCount, "Triangle count must not be zero");

	add_cref<ZDeviceInterface> di = device.getInterface();
	const VkAllocationCallbacksPtr callbacks = device.getParam<VkAllocationCallbacksPtr>();

	const uint32_t triangleCount = info.triangleCount;
	const uint32_t triangleBytes = opacityMicromapTriangleBytes(info.mode, info.subdivisionLevel);
	const VkOpacityMicromapFormatEXT format = (info.mode == 2u)
		? VK_OPACITY_MICROMAP_FORMAT_2_STATE_EXT
		: VK_OPACITY_MICROMAP_FORMAT_4_STATE_EXT;

	ASSERTMSG(info.opacityData.size() == size_t(triangleBytes) * triangleCount,
		"Opacity data size mismatch, expected ", size_t(triangleBytes) * triangleCount,
		" got ", info.opacityData.size());

	// Input buffer layout: [triangle array][opacity data][opacity index buffer], each 256-aligned.
	const VkDeviceSize alignment			= 256u;
	const VkDeviceSize triangleArrayOffset	= 0u;
	const VkDeviceSize triangleArraySize	= VkDeviceSize(sizeof(VkMicromapTriangleEXT)) * triangleCount;
	const VkDeviceSize dataOffset			= ROUNDUP(triangleArraySize, alignment);
	const VkDeviceSize dataSize				= VkDeviceSize(triangleBytes) * triangleCount;
	const VkDeviceSize indexOffset			= ROUNDUP(dataOffset + dataSize, alignment);
	const VkDeviceSize indexSize			= VkDeviceSize(sizeof(uint32_t)) * triangleCount;
	const VkDeviceSize inputSize			= indexOffset + indexSize;

	ZBuffer inputBuffer = createBuffer<uint8_t>(device, uint32_t(inputSize),
		ZBufferUsageFlags(VK_BUFFER_USAGE_MICROMAP_BUILD_INPUT_READ_ONLY_BIT_EXT,
							VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
							VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT),
		ZMemoryPropertyHostFlags);

	std::vector<uint8_t> host(size_t(inputSize), uint8_t(0));
	for (uint32_t i = 0u; i < triangleCount; ++i)
	{
		VkMicromapTriangleEXT tri{};
		tri.dataOffset			= triangleBytes * i;
		tri.subdivisionLevel	= uint16_t(info.subdivisionLevel);
		tri.format				= uint16_t(format);
		std::memcpy(&host[size_t(triangleArrayOffset) + i * sizeof(VkMicromapTriangleEXT)], &tri, sizeof(tri));
	}
	std::memcpy(&host[size_t(dataOffset)], info.opacityData.data(), info.opacityData.size());
	for (uint32_t i = 0u; i < triangleCount; ++i)
	{
		std::memcpy(&host[size_t(indexOffset) + i * sizeof(uint32_t)], &i, sizeof(uint32_t));
	}
	bufferWrite(inputBuffer, host);

	VkMicromapUsageEXT usage{};
	usage.count				= triangleCount;
	usage.subdivisionLevel	= info.subdivisionLevel;
	usage.format			= uint32_t(format);

	VkMicromapBuildInfoEXT buildInfo{};
	buildInfo.sType					= VK_STRUCTURE_TYPE_MICROMAP_BUILD_INFO_EXT;
	buildInfo.type					= VK_MICROMAP_TYPE_OPACITY_MICROMAP_EXT;
	buildInfo.flags					= 0u;
	buildInfo.mode					= VK_BUILD_MICROMAP_MODE_BUILD_EXT;
	buildInfo.dstMicromap			= VK_NULL_HANDLE;
	buildInfo.usageCountsCount		= 1u;
	buildInfo.pUsageCounts			= &usage;
	buildInfo.ppUsageCounts			= nullptr;
	buildInfo.triangleArrayStride	= sizeof(VkMicromapTriangleEXT);

	VkMicromapBuildSizesInfoEXT sizeInfo{};
	sizeInfo.sType = VK_STRUCTURE_TYPE_MICROMAP_BUILD_SIZES_INFO_EXT;

	VTF_CALL_CHECK(di.vkGetMicromapBuildSizesEXT,
		*device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &buildInfo, &sizeInfo);

	ZBuffer backingBuffer = createBuffer(device, sizeInfo.micromapSize,
		ZBufferUsageFlags(VK_BUFFER_USAGE_MICROMAP_STORAGE_BIT_EXT, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT),
		ZMemoryPropertyDeviceFlags);
	ZBuffer scratchBuffer = createBuffer(device, sizeInfo.buildScratchSize,
		ZBufferUsageFlags(VK_BUFFER_USAGE_MICROMAP_STORAGE_BIT_EXT, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT),
		ZMemoryPropertyDeviceFlags);

	ZOpacityMicromap micromap(VK_NULL_HANDLE, device, callbacks,
		backingBuffer, inputBuffer, scratchBuffer, dataOffset, indexOffset, usage);

	VkMicromapCreateInfoEXT createInfo{};
	createInfo.sType	= VK_STRUCTURE_TYPE_MICROMAP_CREATE_INFO_EXT;
	createInfo.buffer	= *backingBuffer;
	createInfo.offset	= 0u;
	createInfo.size		= sizeInfo.micromapSize;
	createInfo.type		= VK_MICROMAP_TYPE_OPACITY_MICROMAP_EXT;

	VKASSERT(VTF_CALL_CHECK(di.vkCreateMicromapEXT, *device, &createInfo, callbacks, micromap.setter()));

	return micromap;
}

void commandBufferBuildMicromap(ZCommandBuffer cmd, ZOpacityMicromap micromap)
{
	ZDevice device = cmd.getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();

	ZBuffer inputBuffer = micromap.getParam<ZDistType<SomeOne, ZBuffer>>();
	ZBuffer scratchBuffer = micromap.getParam<ZDistType<SomeTwo, ZBuffer>>();
	const VkDeviceSize dataOffset = micromap.getParam<ZDistType<SizeFirst, VkDeviceSize>>().get();
	add_ref<VkMicromapUsageEXT> usage = micromap.getParamRef<VkMicromapUsageEXT>();

	VkMicromapBuildInfoEXT buildInfo{};
	buildInfo.sType					= VK_STRUCTURE_TYPE_MICROMAP_BUILD_INFO_EXT;
	buildInfo.type					= VK_MICROMAP_TYPE_OPACITY_MICROMAP_EXT;
	buildInfo.mode					= VK_BUILD_MICROMAP_MODE_BUILD_EXT;
	buildInfo.dstMicromap			= *micromap;
	buildInfo.usageCountsCount		= 1u;
	buildInfo.pUsageCounts			= &usage;
	buildInfo.data.deviceAddress			= bufferGetAddress(inputBuffer) + dataOffset;
	buildInfo.scratchData.deviceAddress		= bufferGetAddress(scratchBuffer);
	buildInfo.triangleArray.deviceAddress	= bufferGetAddress(inputBuffer); // triangle array at offset 0
	buildInfo.triangleArrayStride			= sizeof(VkMicromapTriangleEXT);

	VTF_CALL_CHECK(di.vkCmdBuildMicromapsEXT, *cmd, 1u, &buildInfo);

	VkMemoryBarrier2 barrier{};
	barrier.sType			= VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
	barrier.srcStageMask	= VK_PIPELINE_STAGE_2_MICROMAP_BUILD_BIT_EXT;
	barrier.srcAccessMask	= VK_ACCESS_2_MICROMAP_WRITE_BIT_EXT;
	barrier.dstStageMask	= VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
	barrier.dstAccessMask	= VK_ACCESS_2_MICROMAP_READ_BIT_EXT;

	VkDependencyInfo dependency{};
	dependency.sType				= VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
	dependency.memoryBarrierCount	= 1u;
	dependency.pMemoryBarriers		= &barrier;

	VTF_CALL_CHECK(di.vkCmdPipelineBarrier2KHR, *cmd, &dependency);
}

void ZAccelerationStructureGeometry::attachOpacityMicromap(
	std::shared_ptr<void> keepAlive,
	add_cref<VkMicromapUsageEXT> usage,
	VkMicromapEXT micromap,
	VkDeviceAddress indexBufferDeviceAddress,
	VkDeviceSize indexStride,
	VkIndexType indexType,
	uint32_t baseTriangle)
{
	m_micromapKeepAlive = keepAlive;
	m_micromap = std::make_shared<OpacityMicromapAttachment>();
	m_micromap->usage = usage;

	add_ref<VkAccelerationStructureTrianglesOpacityMicromapEXT> a = m_micromap->attach;
	a = VkAccelerationStructureTrianglesOpacityMicromapEXT{};
	a.sType				= VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_TRIANGLES_OPACITY_MICROMAP_EXT;
	a.pNext				= nullptr;
	a.indexType			= indexType;
	a.indexBuffer.deviceAddress = indexBufferDeviceAddress;
	a.indexStride		= indexStride;
	a.baseTriangle		= baseTriangle;
	a.usageCountsCount	= 1u;
	a.pUsageCounts		= &m_micromap->usage;
	a.ppUsageCounts		= nullptr;
	a.micromap			= micromap;

	this->geometry.triangles.pNext = &m_micromap->attach;
}

ZAccelerationStructureGeometry makeTrianglesGeometryWithOpacityMicromap(
	ZDevice device,
	add_cref<std::vector<Vec3>> vertices,
	ZOpacityMicromap micromap)
{
	ZAccelerationStructureGeometry geom(device, vertices, {});
	geom.flags = VkGeometryFlagsKHR(0); // non-opaque so any-hit may run for unknown subtriangles

	ZBuffer inputBuffer = micromap.getParam<ZDistType<SomeOne, ZBuffer>>();
	const VkDeviceSize indexOffset = micromap.getParam<ZDistType<SizeSecond, VkDeviceSize>>().get();

	geom.attachOpacityMicromap(
		std::make_shared<ZOpacityMicromap>(micromap),
		micromap.getParamRef<VkMicromapUsageEXT>(),
		*micromap,
		bufferGetAddress(inputBuffer) + indexOffset,
		VkDeviceSize(sizeof(uint32_t)));

	return geom;
}

VkAccelerationStructureBuildGeometryInfoKHR
buildGeometryInfo(add_cref<std::vector<ZAccelerationStructureGeometry>> geoms,
					add_ref<std::vector<VkAccelerationStructureGeometryKHR>> aux)
{
	aux.resize(geoms.size());
	for (auto begin = geoms.begin(), g = begin; g != geoms.end(); ++g)
	{
		aux[make_unsigned(std::distance(begin, g))] = g->operator()();
	}

	VkAccelerationStructureBuildGeometryInfoKHR buildInfo{};
	buildInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
	buildInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
	buildInfo.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
	buildInfo.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
	buildInfo.geometryCount = data_count(geoms);
	buildInfo.pGeometries = aux.data();

	return buildInfo;
}

template<class AccStruct>
VkDeviceAddress accelerationStructureGetDeviceAddress(AccStruct str)
{
	ZDevice device = str.template getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();

	VkAccelerationStructureDeviceAddressInfoKHR addressInfo{};
	addressInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
	addressInfo.accelerationStructure = *str;

	return VTF_CALL_CHECK(di.vkGetAccelerationStructureDeviceAddressKHR, *device, &addressInfo);
}
template VkDeviceAddress accelerationStructureGetDeviceAddress<ZBtmAccelerationStructure>(ZBtmAccelerationStructure);
template VkDeviceAddress accelerationStructureGetDeviceAddress<ZTopAccelerationStructure>(ZTopAccelerationStructure);

ZBtmAccelerationStructure
createBtmAccelerationStructure(ZAccelerationStructureGeometry::Geoms geoms)
{
	ASSERTMSG(geoms.size(), "Geometries list must not be empty");

	ZDevice device = geoms[0]->getBuffers()[0].getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();
	const VkAllocationCallbacksPtr callbacks = device.getParam<VkAllocationCallbacksPtr>();

	ZBtmAccelerationStructure blas(VK_NULL_HANDLE, device, callbacks,
									{/*blasBuffer*/}, {/*scratchBuffer*/}, {/*geoms*/},
									0u, 0u, 0u, VK_FALSE);
	add_ref<std::vector<ZAccelerationStructureGeometry>> blasGeoms =
		blas.getParamRef<std::vector<ZAccelerationStructureGeometry>>();
	blasGeoms.resize(geoms.size());

	std::vector<uint32_t> primitiveCounts(geoms.size());
	//std::vector<VkAccelerationStructureGeometryKHR> gs(geoms.size());
	for (auto begin = geoms.begin(), g = begin; g != geoms.end(); ++g)
	{
		const auto idx = make_unsigned(std::distance(begin, g));
		primitiveCounts[idx] = (*g)->primitiveCount();
		blasGeoms[idx] = *(*g);
	}

	std::vector<VkAccelerationStructureGeometryKHR> auxGeoms;
	const VkAccelerationStructureBuildGeometryInfoKHR buildInfo = buildGeometryInfo(blasGeoms, auxGeoms);
	
	VkAccelerationStructureBuildSizesInfoKHR sizeInfo{};
	sizeInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;

	VTF_CALL_CHECK(di.vkGetAccelerationStructureBuildSizesKHR,
		*device,
		VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
		&buildInfo,
		primitiveCounts.data(),
		&sizeInfo
	);

	blas.setParam<ZDistType<SizeFirst, VkDeviceSize>>(sizeInfo.accelerationStructureSize);
	blas.setParam<ZDistType<SizeSecond, VkDeviceSize>>(sizeInfo.updateScratchSize);
	blas.setParam<ZDistType<SizeThird, VkDeviceSize>>(sizeInfo.buildScratchSize);

	const ZBufferUsageFlags blasUsage(VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
										VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
	ZBuffer blasBuffer = createBuffer(device, sizeInfo.accelerationStructureSize, blasUsage, ZMemoryPropertyDeviceFlags);
	blas.setParam<ZDistType<SomeZero, ZBuffer>>(blasBuffer);

	VkAccelerationStructureCreateInfoKHR createInfo{};
	createInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
	createInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
	createInfo.size = sizeInfo.accelerationStructureSize;
	createInfo.buffer = *blasBuffer;

	VKASSERT(VTF_CALL_CHECK(di.vkCreateAccelerationStructureKHR, *device, &createInfo, callbacks, blas.setter()));

	return blas;
}

VkTransformMatrixKHR getTransformMatrix()
{
	const VkTransformMatrixKHR identityMatrix{
	{
		{ 1.0f, 0.0f, 0.0f, 0.0f },
		{ 0.0f, 1.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 1.0f, 0.0f }
	} };
	return identityMatrix;
}

BLAS::BLAS(
	ZBtmAccelerationStructure str,
	uint32_t sbtOffset,
	uint32_t instIndex,
	VkTransformMatrixKHR mtx,
	uint32_t amask,
	VkGeometryInstanceFlagsKHR aflags
)		: structure(str)
		, instanceShaderBindingTableRecordOffset(sbtOffset)
		, instanceCustomIndex(instIndex)
		, transform(mtx)
		, mask(amask)
		, flags(aflags)
{
}

[[maybe_unused]] static std::vector<ZBtmAccelerationStructure>
distinctBottomsByHandle(BLAS btm, std::optional<std::vector<BLAS>> otherBtms)
{
	const uint32_t btmCount = 1u + (otherBtms.has_value() ? data_count(*otherBtms) : 0u);
	std::vector<ZBtmAccelerationStructure> bottoms;
	bottoms.reserve(btmCount);
	std::map<VkAccelerationStructureKHR, ZBtmAccelerationStructure> map{};
	map[btm.structure.handle()] = btm.structure;
	if (btmCount > 1u)
	{
		for (add_cref<BLAS> b : *otherBtms)
			map[b.structure.handle()] = b.structure;
	}
	for (add_cref<std::pair<const VkAccelerationStructureKHR, ZBtmAccelerationStructure>> i : map)
		bottoms.emplace_back(i.second);
	bottoms.shrink_to_fit();
	return bottoms;
}

ZTopAccelerationStructure
createTopAccelerationStructure(ZDevice device, uint32_t maxInstances)
{
	add_cref<ZDeviceInterface> di = device.getInterface();
	const VkAllocationCallbacksPtr callbacks = device.getParam<VkAllocationCallbacksPtr>();

	ZBuffer instancesBuffer = createBuffer<VkAccelerationStructureInstanceKHR>(device, maxInstances,
										ZBufferUsageFlags(VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
											VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR),
										ZMemoryPropertyHostFlags);

	VkAccelerationStructureGeometryKHR tlasGeom{};
	tlasGeom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
	tlasGeom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
	tlasGeom.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
	tlasGeom.geometry.instances.arrayOfPointers = VK_FALSE;
	tlasGeom.geometry.instances.data.deviceAddress = bufferGetAddress(instancesBuffer);

	VkAccelerationStructureBuildGeometryInfoKHR buildInfo{};
	buildInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
	buildInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
	buildInfo.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
	buildInfo.geometryCount = 1u;
	buildInfo.pGeometries = &tlasGeom;

	VkAccelerationStructureBuildSizesInfoKHR sizeInfo{};
	sizeInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;

	VTF_CALL_CHECK(di.vkGetAccelerationStructureBuildSizesKHR,
		*device,
		VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
		&buildInfo,
		&maxInstances,
		&sizeInfo
	);

	ZBuffer scratchBuffer = createBuffer(device, sizeInfo.buildScratchSize,
		ZBufferUsageFlags(VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
			VK_BUFFER_USAGE_STORAGE_BUFFER_BIT));

	ZBuffer tlasBuffer = createBuffer(device, sizeInfo.accelerationStructureSize,
		ZBufferUsageFlags(VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
			VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR),
		ZMemoryPropertyDeviceFlags);

	VkAccelerationStructureCreateInfoKHR createInfo{};
	createInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
	createInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
	createInfo.size = sizeInfo.accelerationStructureSize;
	createInfo.buffer = *tlasBuffer;

	ZTopAccelerationStructure tlas(VK_NULL_HANDLE, device, callbacks,
		tlasBuffer, instancesBuffer, scratchBuffer,
		{}, sizeInfo.accelerationStructureSize, sizeInfo.updateScratchSize, sizeInfo.buildScratchSize, maxInstances);


	VKASSERT(VTF_CALL_CHECK(di.vkCreateAccelerationStructureKHR, *device, &createInfo, callbacks, tlas.setter()));

	return tlas;
}

void commandBufferBuildAccelerationStructure(
	ZCommandBuffer cmd, ZBtmAccelerationStructure blas, bool forceBuild)
{
	if (false == forceBuild && blas.getParam<VkBool32>())
	{
		return;
	}

	ZDevice device = cmd.getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();
	//const VkAllocationCallbacksPtr callbacks = device.getParam<VkAllocationCallbacksPtr>();

	add_ref<std::vector<ZAccelerationStructureGeometry>> blasGeoms =
		blas.getParamRef<std::vector<ZAccelerationStructureGeometry>>();

	std::vector<VkAccelerationStructureGeometryKHR> aux;
	VkAccelerationStructureBuildGeometryInfoKHR buildInfo = buildGeometryInfo(blasGeoms, aux);

	std::vector<VkAccelerationStructureBuildRangeInfoKHR> rangeInfos(blasGeoms.size());
	std::vector<add_cptr<VkAccelerationStructureBuildRangeInfoKHR>> rangeInfosPtrs(blasGeoms.size());
	std::vector<uint32_t> primitiveCounts(blasGeoms.size());

	for (auto begin = blasGeoms.begin(), geom = begin; geom != blasGeoms.end(); ++geom)
	{
		const auto idx = make_unsigned(std::distance(begin, geom));
		primitiveCounts[idx] = geom->primitiveCount();

		rangeInfos[idx].firstVertex = 0u;
		rangeInfos[idx].primitiveCount = geom->primitiveCount();
		rangeInfos[idx].primitiveOffset = 0u;
		rangeInfos[idx].transformOffset = 0u;
		rangeInfosPtrs[idx] = &rangeInfos[idx];
	}

	const VkDeviceSize buildScratchSize = blas.getParam<ZDistType<SizeThird, VkDeviceSize>>().get();
	ZBuffer scratchBuffer = createBuffer(device, buildScratchSize,
							ZBufferUsageFlags(VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
												VK_BUFFER_USAGE_STORAGE_BUFFER_BIT));
	blas.setParam<ZDistType<SomeTwo, ZBuffer>>(scratchBuffer);
	buildInfo.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
	buildInfo.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
	buildInfo.dstAccelerationStructure = *blas;
	buildInfo.scratchData.deviceAddress = bufferGetAddress(scratchBuffer);

	VTF_CALL_CHECK(di.vkCmdBuildAccelerationStructuresKHR, *cmd, 1u, &buildInfo, rangeInfosPtrs.data());

	using A = ZBarrierConstants::Access;
	using S = ZBarrierConstants::Stage;
	ZMemoryBarrier2 barrier(
		A::ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
		S::ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
		A::ACCELERATION_STRUCTURE_READ_BIT_KHR,
		S::ACCELERATION_STRUCTURE_BUILD_BIT_KHR);
	commandBufferPipelineBarriers2(cmd, barrier);

	blas.setParam<VkBool32>(VK_TRUE); // already built
}

void commandBufferBuildAccelerationStructure(
	ZCommandBuffer cmd,	ZTopAccelerationStructure tlas,
	BLAS firstInstance,	std::optional<std::vector<BLAS>> otherInstances, bool rebuildBlases)
{
	const uint32_t declaredInstanceCount = tlas.getParam<uint32_t>();
	const uint32_t instanceCount = 1u + (otherInstances.has_value() ? data_count(*otherInstances) : 0u);
	ASSERTMSG(instanceCount <= declaredInstanceCount, "Build instance count (", instanceCount,
		") exceeds declared TLAS instance count (", declaredInstanceCount, ")");

	ZDevice device = cmd.getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();
	ZBuffer instancesBuffer = tlas.getParam<ZDistType<SomeOne, ZBuffer>>();
	ZBuffer scratchBuffer = tlas.getParam<ZDistType<SomeTwo, ZBuffer>>();

	std::vector<ZBtmAccelerationStructure> builtBlases;
	for (uint32_t b = 0u; b < instanceCount; ++b)
	{
		bool alreadyBuilt = false;
		add_ref<BLAS> blas = (0u == b) ? firstInstance : (*otherInstances)[b - 1u];
		for (add_cref<ZBtmAccelerationStructure> builtBlas : builtBlases)
		{
			if (builtBlas == blas.structure)
			{
				alreadyBuilt = true;
				break;
			}
		}
		if (alreadyBuilt)
		{
			continue;
		}
		commandBufferBuildAccelerationStructure(cmd, blas.structure, rebuildBlases);
		builtBlases.push_back(blas.structure);
	}

	for (uint32_t b = 0u; b < instanceCount; ++b)
	{
		add_ref<BLAS> blas = (0u == b) ? firstInstance : (*otherInstances)[b - 1u];

		VkAccelerationStructureInstanceKHR i{};
		i.mask = blas.mask;
		i.flags = blas.flags;
		i.transform = blas.transform;
		i.instanceCustomIndex = blas.instanceCustomIndex;
		i.instanceShaderBindingTableRecordOffset = blas.instanceShaderBindingTableRecordOffset;
		i.accelerationStructureReference = accelerationStructureGetDeviceAddress(blas.structure);
		bufferWrite(instancesBuffer, i, b);
	}

	VkAccelerationStructureGeometryKHR geom{};
	geom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
	geom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
	geom.geometry.instances.sType =
		VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
	geom.geometry.instances.arrayOfPointers = VK_FALSE;
	geom.geometry.instances.data.deviceAddress = bufferGetAddress(instancesBuffer);

	VkAccelerationStructureBuildGeometryInfoKHR buildInfo{};
	buildInfo.sType =
		VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
	buildInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
	buildInfo.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
	buildInfo.geometryCount = 1u;
	buildInfo.pGeometries = &geom;
	buildInfo.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
	buildInfo.dstAccelerationStructure = *tlas;
	buildInfo.scratchData.deviceAddress = bufferGetAddress(scratchBuffer);

	VkAccelerationStructureBuildRangeInfoKHR range{};
	range.primitiveCount = instanceCount;

	using A = ZBarrierConstants::Access;
	using S = ZBarrierConstants::Stage;

	ZBufferMemoryBarrier2 bufferBarrier(instancesBuffer,
		A::HOST_WRITE_BIT,
		S::HOST_BIT,
		A::ACCELERATION_STRUCTURE_READ_BIT_KHR,
		S::ACCELERATION_STRUCTURE_BUILD_BIT_KHR);
	commandBufferPipelineBarriers2(cmd, bufferBarrier);

	const VkAccelerationStructureBuildRangeInfoKHR* pRanges[] = { &range };
	VTF_CALL_CHECK(di.vkCmdBuildAccelerationStructuresKHR, *cmd, 1u, &buildInfo, pRanges);

	ZMemoryBarrier2 buildBarrier(
		A::ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
		S::ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
		A::ACCELERATION_STRUCTURE_READ_BIT_KHR,
		S::RAY_TRACING_SHADER_BIT_KHR);
	commandBufferPipelineBarriers2(cmd, buildBarrier);
}

#define COLLECTION_INDEX		0
// combined hi=hitGroupIndex & low=logicalGroupIndex
#define SBT_SHADER_GROUP_INDEX	1
#define PIPELINE_GROUP_INDEX	2
#define PIPELINE_SHADER_INDEX	3
using tuple4 = std::tuple<uint32_t, uint32_t, uint32_t, uint32_t>;
using tuple3 = std::tuple<uint32_t, uint32_t, uint32_t>;
using SBTShaderGroup = RTShaderCollection::SBTShaderGroup;

extern SBTShaderGroup combineGroups(
	add_cref<SBTShaderGroup> logicalGroup,
	add_cref<SBTShaderGroup> hitGroup);

extern std::pair<SBTShaderGroup, SBTShaderGroup>
decombineGroup(add_cref<SBTShaderGroup> combinedGroup);

extern void advance(add_ref<uint32_t> val, uint32_t n = 1u);
extern void retreat(add_ref<uint32_t> val, uint32_t n = 1u);

extern rtdetails::ShaderCounts countShaders (span::span<const ZShaderModule> shaders);
extern uint32_t shaderGetLogicalGroup (add_cref<ZShaderModule> module);
extern uint32_t shaderGetHitGroup (add_cref<ZShaderModule> module);
extern uint32_t shaderGetPipelineFirstGroup (add_cref<ZShaderModule> module);
extern std::pair<uint32_t, uint32_t> shaderGetPipelineGroup (add_cref<ZShaderModule> module);

SBTHandles::SBTHandles (ZPipeline pipeline, add_cref<RTShaderCollection::SBTShaderGroup> group, uint32_t debug)
	: m_pipeline(pipeline)
	, m_handles()
	, m_group(group)
	, m_counts()
{
	ZDevice device = pipeline.getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();
	const VkPhysicalDeviceRayTracingPipelinePropertiesKHR props = getRTpipelineProperties(device);

	uint32_t firstGroup = INVALID_UINT32;
	std::tie(firstGroup, m_counts) = pipelineGetGroupsInfo(pipeline, group);

	const uint32_t batchGroupCount = m_counts.batchCount();
	m_handles.resize(batchGroupCount * (ROUNDUP(props.shaderGroupHandleSize, props.shaderGroupHandleAlignment)));
	if (debug)
	{
		ASSERTION(props.shaderGroupHandleSize % sizeof(uint32_t) == 0);
		auto ints = makeStdBeginEnd<int>(m_handles.data(), m_handles.size() / sizeof(uint32_t));
		std::iota(ints.first, ints.second, uint32_t(debug));
	}
	else
	{
		VKASSERT(VTF_CALL_CHECK(di.vkGetRayTracingShaderGroupHandlesKHR,
			*device,
			*pipeline,
			firstGroup,
			batchGroupCount,
			m_handles.size(),
			m_handles.data()
		));
	}
}

std::vector<int> SBTHandles::findHandle(
	add_cref<SBTAny::Handles> multipleHandles, add_cref<SBTAny::Handles> handle)
{
	ASSERTION(handle.size());
	if (multipleHandles.size() % handle.size() != 0) {
		return { -2 };
	}
	std::vector<int> occurences;
	for (uint32_t i = 0u; i < multipleHandles.size(); i += data_count(handle)) {
		if (std::equal(handle.begin(), handle.end(), multipleHandles.begin() + i)) {
			occurences.push_back(int(i / handle.size()));
		}
	}
	return occurences;
}

std::vector<int> SBTHandles::findHandle(add_cref<SBTAny::Handles> handle) const
{
	return findHandle(m_handles, handle);
}

void SBTAny::setRegionData (uint32_t region, void_cptr data)
{
	const std::pair<std::size_t, std::size_t> dataOffsetsAndSizes[]{
		{ 0u, m_rgenDataSize },
		{ m_rgenDataSize, m_missDataSize },
		{ m_missDataSize, m_hitDataSize },
		{ m_hitDataSize, m_callDataSize }
	};
	std::copy_n(static_cast<add_cptr<std::byte>>(data), dataOffsetsAndSizes[region].second,
		std::next(m_data.begin(), std::vector<std::byte>::difference_type(dataOffsetsAndSizes[region].first)));
}

bool SBTAny::buildOnce (ZCommandBuffer cmd, BuildMethod buildMethod)
{
	ASSERTION(NotBuiltYet != buildMethod);
	const bool res = ManySBTinBuffer == buildMethod ? buildOnce1() : buildOnce();
	ZBufferMemoryBarrier barrier(m_sbtBuffer, VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
	commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_HOST_BIT,
										VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR, barrier);
	return res;
}

bool SBTAny::buildOnce ()
{
	if (m_sbtBuffer.has_handle()) {
		return false;
	}

	ZDevice device = m_handles.getPipeline().getParam<ZDevice>();
	const VkPhysicalDeviceRayTracingPipelinePropertiesKHR props = getRTpipelineProperties(device);

	const uint32_t		handleSize		= props.shaderGroupHandleSize;
	const uint32_t		alignHandleSize	= ROUNDUP(props.shaderGroupHandleSize, props.shaderGroupHandleAlignment);
	const uint32_t		baseAlignment	= props.shaderGroupBaseAlignment;
	const uint32_t		rgenDataSize	= uint32_t(m_rgenDataSize);
	const uint32_t		missDataSize	= uint32_t(m_missDataSize);
	const uint32_t		hitDataSize		= uint32_t(m_hitDataSize);
	const uint32_t		callDataSize	= uint32_t(m_callDataSize);
	const uint32_t		userDataSize	= std::max({ rgenDataSize, missDataSize,
													hitDataSize, callDataSize }) * 0;
	const uint32_t		recordSize = ROUNDUP(alignHandleSize + userDataSize, baseAlignment);

	const VkDeviceSize	sbtSize = m_handles.getCounts().batchCount() * recordSize;
	m_sbtBuffer = createBuffer(
		device,
		sbtSize,
		ZBufferUsageFlags(
			VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
			VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR,
			VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
			VK_BUFFER_USAGE_TRANSFER_DST_BIT
		),
		ZMemoryPropertyHostFlags
	);
	const VkDeviceAddress sbtAddr = bufferGetAddress(m_sbtBuffer);

	const auto order = pipelineGetOrder(m_handles.getPipeline());
	SBTAny::Handles testHandle(alignHandleSize);
	add_cref<SBTAny::Handles> handles(m_handles.getHandles());

	const auto indexToStage = [](const uint32_t index, const uint32_t = 0u) {
		switch (index)
		{
		case 0: return VK_SHADER_STAGE_RAYGEN_BIT_KHR;
		case 1: return VK_SHADER_STAGE_MISS_BIT_KHR;
		case 2: return VK_SHADER_STAGE_CALLABLE_BIT_KHR;
		case 3: return VK_SHADER_STAGE_ANY_HIT_BIT_KHR;
		default:
			ASSERTFALSE("Index of bounds: ", index);
			return VK_SHADER_STAGE_FLAG_BITS_MAX_ENUM;
		}
	};
	using NewOrder = std::array<uint32_t, STED_ARRAY_SIZE(order.getOrder())>;
	const NewOrder newOrder = [&] {
		NewOrder tmp{ 0, 1, 2, 3 };
		order.apply(std::begin(tmp), std::end(tmp), indexToStage,
			rtdetails::PipelineShaderGroupOrder::HitShadersOrder(), false);
		return tmp;
		}();
	add_ptr<VkStridedDeviceAddressRegionKHR> const regions[STED_ARRAY_SIZE(newOrder)]
	{
		&m_rgenRegion,
		&m_missRegion,
		&m_callRegion,
		&m_hitRegion
	};
	uint32_t const handleInfos[STED_ARRAY_SIZE(newOrder)]
	{
		m_handles.getCounts().rgCount,
		m_handles.getCounts().missCount,
		m_handles.getCounts().callCount,
		m_handles.getCounts().hitCount()
	};

	//const std::pair<uint32_t, uint32_t> dataOffsetsAndSizes[]{
	//	{ 0u, rgenDataSize },
	//	{ rgenDataSize, missDataSize },
	//	{ missDataSize, callDataSize },
	//	{ callDataSize, hitDataSize }
	//};

	for (uint32_t i = 0u; i < ARRAY_LENGTH(handleInfos); ++i)
	{
		const auto currentStage = indexToStage(newOrder[i]);
		UNREF(currentStage);

		uint32_t handleIndex = 0u;
		for (uint32_t j = 0u; j < i; ++j)
			handleIndex += handleInfos[newOrder[j]];

		const uint32_t handleCount = handleInfos[newOrder[i]];
		if (handleCount == 0u) {
			regions[newOrder[i]]->deviceAddress = 0u;
			regions[newOrder[i]]->stride = 0u;
			regions[newOrder[i]]->size = 0u;
			continue;
		}

		{
			std::copy_n(handles.begin() + handleIndex * handleSize, handleSize, testHandle.begin());
			bool handleEmpty = std::all_of(testHandle.begin(), testHandle.end(),
				[](add_cref<std::byte> b) { return b == std::byte(0); });
			UNREF(handleEmpty);
		}

		// Agnostic Buffer Copy? :)
		for (uint32_t k = 0; k < handleCount; ++k) {
			const uint32_t currentHandle = handleIndex + k;
			bufferWrite(
				m_sbtBuffer,		// destination
				handles,					// source
				currentHandle * recordSize,	// dstIndex
				currentHandle * handleSize,	// srcIndex
				handleSize	// count
			);
		}

		//bufferWrite(
		//	m_impl->m_sbtBuffer,
		//	m_impl->m_userData,
		//	handleIndex* recordSize + handleSize,
		//	dataOffsetsAndSizes[handleIndex].first,
		//	dataOffsetsAndSizes[handleIndex].second
		//);

		regions[newOrder[i]]->deviceAddress = sbtAddr + handleIndex * recordSize;
		regions[newOrder[i]]->size = handleCount * recordSize;
		regions[newOrder[i]]->stride = recordSize;
	}

	return (false == m_sbtBuffer.has_handle());
}

bool SBTAny::buildOnce1 ()
{
	if (m_sbtBuffer.has_handle()) {
		return false;
	}

	ZDevice device = m_handles.getPipeline().getParam<ZDevice>();
	const VkPhysicalDeviceRayTracingPipelinePropertiesKHR props = getRTpipelineProperties(device);

	const uint32_t		rgenDataSize = uint32_t(m_rgenDataSize);
	const uint32_t		missDataSize = uint32_t(m_missDataSize);
	const uint32_t		hitDataSize = uint32_t(m_hitDataSize);
	const uint32_t		callDataSize = uint32_t(m_callDataSize);
	const uint32_t		handleSize = props.shaderGroupHandleSize;
	const uint32_t		baseAlignment = props.shaderGroupBaseAlignment;
	const uint32_t		userDataSize = std::max({ rgenDataSize, missDataSize,
													hitDataSize, callDataSize }) * 0;
	const uint32_t		recordSize = ROUNDUP(handleSize + userDataSize, baseAlignment);

	//const VkDeviceSize	sbtSize = m_handles.getCounts().batchCount() * recordSize;
	const VkDeviceSize rgenSbtSize = m_handles.getCounts().rgCount * recordSize;
	const VkDeviceSize missSbtSize = m_handles.getCounts().missCount * recordSize;
	const VkDeviceSize callSbtSize = m_handles.getCounts().callCount * recordSize;
	const VkDeviceSize hitSbtSize = m_handles.getCounts().hitCount() * recordSize;
	const VkDeviceSize sbtSizes[]{ rgenSbtSize, missSbtSize, callSbtSize, hitSbtSize };
	add_ptr<ZBuffer> sbtBuffers[]{ &m_sbtBuffer, &m_sbtMissBuffer, &m_sbtCallBuffer, &m_sbtHitBuffer };
	VkDeviceAddress sbtAddresses[4];
	for (uint32_t i = 0u; i < 4; ++i)
	{
		if (const auto size = sbtSizes[i]; size != 0u)
		{
			*sbtBuffers[i] = createBuffer(
				device,
				size,
				ZBufferUsageFlags(
					VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
					VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR,
					VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
					VK_BUFFER_USAGE_TRANSFER_DST_BIT
				),
				ZMemoryPropertyHostFlags
			);
			sbtAddresses[i] = bufferGetAddress(*sbtBuffers[i]);
		}
		else
		{
			sbtAddresses[i] = 0;
		}
	}

	const auto order = pipelineGetOrder(m_handles.getPipeline());
	SBTAny::Handles testHandle(handleSize);
	add_cref<SBTAny::Handles> handles(m_handles.getHandles());

	const auto indexToStage = [](const uint32_t index, const uint32_t = 0u) {
		switch (index)
		{
		case 0: return VK_SHADER_STAGE_RAYGEN_BIT_KHR;
		case 1: return VK_SHADER_STAGE_MISS_BIT_KHR;
		case 2: return VK_SHADER_STAGE_CALLABLE_BIT_KHR;
		case 3: return VK_SHADER_STAGE_ANY_HIT_BIT_KHR;
		default:
			ASSERTFALSE("Index of bounds: ", index);
			return VK_SHADER_STAGE_FLAG_BITS_MAX_ENUM;
		}
		};
	using NewOrder = std::array<uint32_t, STED_ARRAY_SIZE(order.getOrder())>;
	const NewOrder newOrder = [&] {
		NewOrder tmp{ 0, 1, 2, 3 };
		order.apply(std::begin(tmp), std::end(tmp), indexToStage,
			rtdetails::PipelineShaderGroupOrder::HitShadersOrder(), false);
		return tmp;
		}();
	add_ptr<VkStridedDeviceAddressRegionKHR> const regions[STED_ARRAY_SIZE(newOrder)]
	{
		&m_rgenRegion,
		&m_missRegion,
		&m_callRegion,
		&m_hitRegion
	};
	uint32_t const handleInfos[STED_ARRAY_SIZE(newOrder)]
	{
		m_handles.getCounts().rgCount,
		m_handles.getCounts().missCount,
		m_handles.getCounts().callCount,
		m_handles.getCounts().hitCount()
	};

	//const std::pair<uint32_t, uint32_t> dataOffsetsAndSizes[]{
	//	{ 0u, rgenDataSize },
	//	{ rgenDataSize, missDataSize },
	//	{ missDataSize, callDataSize },
	//	{ callDataSize, hitDataSize }
	//};
	for (uint32_t i = 0u; i < ARRAY_LENGTH(handleInfos); ++i)
	{
		const auto currentStage = indexToStage(newOrder[i]);
		UNREF(currentStage);

		uint32_t handleIndex = 0u;
		for (uint32_t j = 0u; j < i; ++j)
			handleIndex += handleInfos[newOrder[j]];

		const uint32_t handleCount = handleInfos[newOrder[i]];
		if (handleCount == 0u) {
			continue;
		}

		ZBuffer sbtBuffer = *sbtBuffers[newOrder[i]];

		{
			std::copy_n(handles.begin() + handleIndex * handleSize, handleSize, testHandle.begin());
			bool handleEmpty = std::all_of(testHandle.begin(), testHandle.end(),
				[](add_cref<std::byte> b) { return b == std::byte(0); });
			UNREF(handleEmpty);
		}

		// Agnostic Buffer Copy? :)
		for (uint32_t k = 0; k < handleCount; ++k) {
			const uint32_t currentHandle = handleIndex + k;
			bufferWrite(
				sbtBuffer,		// destination
				handles,					// source
				k * recordSize,	// dstIndex
				currentHandle * handleSize,	// srcIndex
				handleSize	// count
			);
		}

		//bufferWrite(
		//	m_impl->m_sbtBuffer,
		//	m_impl->m_userData,
		//	handleIndex* recordSize + handleSize,
		//	dataOffsetsAndSizes[handleIndex].first,
		//	dataOffsetsAndSizes[handleIndex].second
		//);

		regions[newOrder[i]]->deviceAddress = sbtAddresses[newOrder[i]];
		regions[newOrder[i]]->size = handleCount * recordSize;
		regions[newOrder[i]]->stride = recordSize;
	}

	return (false == m_sbtBuffer.has_handle());
}

std::array<ZBuffer, sted_array_size<rtdetails::PipelineShaderGroupOrder::Order>>
SBTAny::getBuffers (add_cref<rtdetails::PipelineShaderGroupOrder> order) const
{
	rtdetails::PipelineShaderGroupOrder::Order stages{
		VK_SHADER_STAGE_RAYGEN_BIT_KHR,
		VK_SHADER_STAGE_MISS_BIT_KHR,
		VK_SHADER_STAGE_CALLABLE_BIT_KHR,
		VK_SHADER_STAGE_ANY_HIT_BIT_KHR
	};
	std::array<ZBuffer, STED_ARRAY_SIZE(stages)> buffers
		{ m_sbtBuffer, m_sbtMissBuffer,	m_sbtCallBuffer, m_sbtHitBuffer };
	rtdetails::PipelineShaderGroupOrder bufferOrder(stages);
	order.apply(buffers.begin(), buffers.end(), bufferOrder);
	return buffers;
}

void SBTAny::traceRays(
	ZCommandBuffer cmd,
	uint32_t width, uint32_t height, uint32_t depth)
{
	ZDevice device = cmd.getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();

	buildOnce(cmd);

	if (getGlobalAppFlags().verbose) {
		const auto      counts          = m_handles.getCounts();
		const auto      props           = getRTpipelineProperties(device);
		const uint32_t  handleSize      = props.shaderGroupHandleSize;
		const uint32_t  alignHandleSize = ROUNDUP(props.shaderGroupHandleSize, props.shaderGroupHandleAlignment);
		const uint32_t  baseAlignment   = props.shaderGroupBaseAlignment;
		const uint32_t  rgenDataSize    = uint32_t(m_rgenDataSize);
		const uint32_t  missDataSize    = uint32_t(m_missDataSize);
		const uint32_t  hitDataSize     = uint32_t(m_hitDataSize);
		const uint32_t  callDataSize    = uint32_t(m_callDataSize);
		const uint32_t  userDataSize    = std::max({ rgenDataSize, missDataSize, hitDataSize, callDataSize }) * 0;
		const uint32_t	recordSize      = ROUNDUP(alignHandleSize + userDataSize, baseAlignment);

		const VkDeviceSize	sbtSize = counts.batchCount() * recordSize;
		SBTAny::Handles	sbtData(sbtSize);
		bufferRead(m_sbtBuffer, sbtData);

		ZPipeline pipeline = m_handles.getPipeline();
		const auto pipelineGroupCount = pipeline.getParam<ZDistType<Count, uint32_t>>().get();
		SBTAny::Handles pipelineGroupHandles(pipelineGroupCount * handleSize);
		VKASSERT(VTF_CALL_CHECK(di.vkGetRayTracingShaderGroupHandlesKHR,
			*device,
			*pipeline,
			0u,
			pipelineGroupCount,
			pipelineGroupHandles.size(),
			pipelineGroupHandles.data()
		));

		auto writePipelineGroups = [&](
			add_ref<std::ostream> str, uint32_t indent, VkShaderStageFlagBits stage,
			VkDeviceAddress a, VkDeviceAddress baseAddr = 0) -> void
		{
			uint32_t groupCount = 0u;
			switch (stage)
			{
			case VK_SHADER_STAGE_RAYGEN_BIT_KHR:
				groupCount = counts.rgCount;
				break;
			case VK_SHADER_STAGE_MISS_BIT_KHR:
				groupCount = counts.missCount;
				break;
			case VK_SHADER_STAGE_CALLABLE_BIT_KHR:
				groupCount = counts.callCount;
				break;
			case VK_SHADER_STAGE_ANY_HIT_BIT_KHR:
				groupCount = counts.hitCount();
				break;
			default: break;
			};
			if (groupCount)
			{
				using DT = std::iterator_traits<std::decay_t<decltype(sbtData.begin())>>::difference_type;
				str << std::string(indent, ' ') << "groups         = ";
				for (uint32_t gr = 0u; gr < groupCount; ++gr)
				{
					if (gr) str << ", ";
					str << '{';
					const SBTAny::Handles handle(std::next(sbtData.begin(), DT(a - baseAddr)),
													std::next(sbtData.begin(), DT((a - baseAddr) + handleSize)));
					const auto occurences = SBTHandles::findHandle(pipelineGroupHandles, handle);
					for (uint32_t oi = 0u; oi < occurences.size(); ++oi)
					{
						if (oi) str << ", ";
						str << occurences[oi];
					}
					str << '}';
				}
				str << std::endl;
			}
		};

		auto writeAddress = [](VkDeviceAddress a, VkDeviceAddress baseAddr = 0) -> std::string {
			if (a == 0 && baseAddr != 0)
				std::cout << "<unavailable>";
			else
				std::cout << "0x" << std::hex << a << std::dec << " (" << a << ")";
			return std::string();
		};
		add_ref<std::ostream> str = std::cout;
		const VkDeviceAddress baseAddr = bufferGetAddress(m_sbtBuffer);
		str << "[APP] call " << __func__ << "(\n"
			<< "    cmd = " << cmd << ",\n"
			<< "    raygenRegion: {" << std::endl
			<< "       .deviceAddress = " << writeAddress(m_rgenRegion.deviceAddress) << std::endl
			<< "       .size          = " << writeAddress(m_rgenRegion.size) << std::endl
			<< "       .stride        = " << writeAddress(m_rgenRegion.stride) << std::endl
			<< "       offset         = " << writeAddress(m_rgenRegion.deviceAddress, baseAddr) << std::endl;
		writePipelineGroups(str, 7, VK_SHADER_STAGE_RAYGEN_BIT_KHR, m_rgenRegion.deviceAddress, baseAddr);
		str << "    }," << std::endl;
		str << "    missRegion: {" << std::endl
			<< "       .deviceAddress = " << writeAddress(m_missRegion.deviceAddress) << std::endl
			<< "       .size          = " << writeAddress(m_missRegion.size) << std::endl
			<< "       .stride        = " << writeAddress(m_missRegion.stride) << std::endl
			<< "       offset         = " << writeAddress(m_missRegion.deviceAddress, baseAddr) << std::endl;
		writePipelineGroups(str, 7, VK_SHADER_STAGE_MISS_BIT_KHR, m_missRegion.deviceAddress, baseAddr);
		str << "    }," << std::endl;
		str << "    hitRegion: {" << std::endl
			<< "       .deviceAddress = " << writeAddress(m_hitRegion.deviceAddress) << std::endl
			<< "       .size          = " << writeAddress(m_hitRegion.size) << std::endl
			<< "       .stride        = " << writeAddress(m_hitRegion.stride) << std::endl
			<< "       offset         = " << writeAddress(m_hitRegion.deviceAddress, baseAddr) << std::endl;
		writePipelineGroups(str, 7, VK_SHADER_STAGE_ANY_HIT_BIT_KHR, m_hitRegion.deviceAddress, baseAddr);
		str << "    }," << std::endl;
		str << "    callableRegion: {" << std::endl
			<< "       .deviceAddress = " << writeAddress(m_callRegion.deviceAddress) << std::endl
			<< "       .size          = " << writeAddress(m_callRegion.size) << std::endl
			<< "       .stride        = " << writeAddress(m_callRegion.stride) << std::endl
			<< "       offset         = " << writeAddress(m_callRegion.deviceAddress, baseAddr) << std::endl;
		writePipelineGroups(str, 7, VK_SHADER_STAGE_CALLABLE_BIT_KHR, m_callRegion.deviceAddress, baseAddr);
		str << "    }," << std::endl;
		str << "    width = " << width << ", height = " << height << ", depth = " << depth << ");\n";
		str << "  SBT base address = " << writeAddress(baseAddr) << std::endl;
	}

	VTF_CALL_CHECK(di.vkCmdTraceRaysKHR, *cmd,
		&m_rgenRegion, &m_missRegion, &m_hitRegion, &m_callRegion,
		width, height, depth);
}

} // namespace vtf

