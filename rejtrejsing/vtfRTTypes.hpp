#ifndef __VTF_RTTYPES_HPP_INCLUDED__
#define __VTF_RTTYPES_HPP_INCLUDED__

#include "vtfZDeletable.hpp"
#include "vtfVector.hpp"
#include "vtfExtensions.hpp"
#include "vtfRTShaderCollection.hpp"
#include "vtfRTPipeline.hpp"

#include <memory>

namespace vtf
{

using ZShaderStageRayTracingFlags = ZShaderStageFlags;

struct ZAccelerationStructureGeometry : VkAccelerationStructureGeometryKHR
{
	using Geoms = add_cref<std::vector<add_cptr<ZAccelerationStructureGeometry>>>;

	ZAccelerationStructureGeometry();
	ZAccelerationStructureGeometry(ZDevice, add_cref<std::vector<Vec3>> vertices, add_cref<std::vector<uint32_t>> indices);
	add_cref<std::vector<ZBuffer>> getBuffers() const {
		return m_buffers;
	}
	VkAccelerationStructureGeometryKHR operator ()() const {
		return static_cast<add_cref<VkAccelerationStructureGeometryKHR>>(*this);
	}
	uint32_t primitiveCount() const {
		return m_primitiveCount;
	}

	// Chains a VkAccelerationStructureTrianglesOpacityMicromapEXT into this geometry's
	// triangles.pNext. The attachment is heap-allocated and shared so copies of this
	// geometry (e.g. the ones stored inside a BLAS) keep pointing at a stable address;
	// keepAlive owns the originating micromap so its handle/buffers outlive the build.
	void attachOpacityMicromap(std::shared_ptr<void> keepAlive,
							   add_cref<VkMicromapUsageEXT> usage,
							   VkMicromapEXT micromap,
							   VkDeviceAddress indexBufferDeviceAddress,
							   VkDeviceSize indexStride,
							   VkIndexType indexType = VK_INDEX_TYPE_UINT32,
							   uint32_t baseTriangle = 0u);
private:
	struct OpacityMicromapAttachment
	{
		VkMicromapUsageEXT									usage;
		VkAccelerationStructureTrianglesOpacityMicromapEXT	attach;
	};
	std::vector<ZBuffer>	m_buffers;
	uint32_t				m_primitiveCount;
	std::shared_ptr<OpacityMicromapAttachment>	m_micromap;
	std::shared_ptr<void>						m_micromapKeepAlive;
};

void freeAccelerationStructure(ZDevice, VkAccelerationStructureKHR, VkAllocationCallbacksPtr);
typedef ZDeletable<VkAccelerationStructureKHR,
	decltype(&freeAccelerationStructure), &freeAccelerationStructure,
	std::integer_sequence<int, (0 + DontDereferenceParamOffset), -1, 1>,
	ZDeletableBase, ZDevice, VkAllocationCallbacksPtr,
	ZDistType<SomeZero, ZBuffer>, // blas buffer
	ZDistType<SomeTwo, ZBuffer>, // scratch buffer
	std::vector<ZAccelerationStructureGeometry>,
	ZDistType<SizeFirst, VkDeviceSize>, // accelerationStructureSize
	ZDistType<SizeSecond, VkDeviceSize>, // updateScratchSize
	ZDistType<SizeThird, VkDeviceSize>, // buildScratchSize
	VkBool32 // alreadyBuilt
> ZBtmAccelerationStructure;

typedef ZDeletable<VkAccelerationStructureKHR,
	decltype(&freeAccelerationStructure), &freeAccelerationStructure,
	std::integer_sequence<int, (0 + DontDereferenceParamOffset), -1, 1>,
	ZDeletableBase, ZDevice, VkAllocationCallbacksPtr,
	ZDistType<SomeZero, ZBuffer>, // tlas buffer
	ZDistType<SomeOne, ZBuffer>, // instances buffer
	ZDistType<SomeTwo, ZBuffer>, // scratch buffer
	std::vector<ZBtmAccelerationStructure>,
	ZDistType<SizeFirst, VkDeviceSize>, // accelerationStructureSize
	ZDistType<SizeSecond, VkDeviceSize>, // updateScratchSize
	ZDistType<SizeThird, VkDeviceSize>, // buildScratchSize
	uint32_t // instance count
> ZTopAccelerationStructure;

void freeMicromap(ZDevice, VkMicromapEXT, VkAllocationCallbacksPtr);
typedef ZDeletable<VkMicromapEXT,
	decltype(&freeMicromap), &freeMicromap,
	std::integer_sequence<int, (0 + DontDereferenceParamOffset), -1, 1>,
	ZDeletableBase, ZDevice, VkAllocationCallbacksPtr,
	ZDistType<SomeZero, ZBuffer>, // micromap backing buffer
	ZDistType<SomeOne, ZBuffer>, // build input buffer [triangle array | opacity data | index buffer]
	ZDistType<SomeTwo, ZBuffer>, // build scratch buffer
	ZDistType<SizeFirst, VkDeviceSize>, // opacity data offset within the input buffer
	ZDistType<SizeSecond, VkDeviceSize>, // opacity index buffer offset within the input buffer
	VkMicromapUsageEXT // usage counts (count / subdivisionLevel / format)
> ZOpacityMicromap;

void onEnablingRayTracingFeatures(add_ref<DeviceCaps> caps, uint32_t vk_api_version = VK_API_VERSION_1_2);
// Enables VK_EXT_opacity_micromap on top of the ray-tracing features above.
void onEnablingOpacityMicromapFeatures(add_ref<DeviceCaps> caps);

// One opacity micromap covering triangleCount triangles, each with its own micromap
// triangle (subtriangle states packed in opacityData). mode is 2 (2-state) or 4 (4-state).
struct OpacityMicromapInfo
{
	uint32_t				triangleCount;
	uint32_t				mode;
	uint32_t				subdivisionLevel;
	std::vector<uint8_t>	opacityData; // size == triangleMicromapBytes(mode, subdivisionLevel) * triangleCount
};

// Number of subtriangles per triangle for a given subdivision level (1 << (2 * level)).
uint32_t opacityMicromapSubtriangleCount(uint32_t subdivisionLevel);
// Number of opacity-data bytes per triangle for a given mode (2 or 4) and subdivision level.
uint32_t opacityMicromapTriangleBytes(uint32_t mode, uint32_t subdivisionLevel);

ZOpacityMicromap createOpacityMicromap(ZDevice device, add_cref<OpacityMicromapInfo> info);
void commandBufferBuildMicromap(ZCommandBuffer cmd, ZOpacityMicromap micromap);

ZAccelerationStructureGeometry
makeTrianglesGeometry(
	ZDevice device,
	add_cref<std::vector<Vec3>> vertices,
	add_cref<std::vector<uint32_t>> indices
);

// Like makeTrianglesGeometry but attaches an opacity micromap. The geometry must contain
// micromap.usage.count triangles; geometry triangle t maps to micromap triangle t
// (identity opacity index buffer, indexStride == sizeof(uint32_t)). The geometry is created
// non-opaque so any-hit shaders can run for unknown subtriangles.
ZAccelerationStructureGeometry
makeTrianglesGeometryWithOpacityMicromap(
	ZDevice device,
	add_cref<std::vector<Vec3>> vertices,
	ZOpacityMicromap micromap
);

VkTransformMatrixKHR getTransformMatrix();
struct BLAS
{
	ZBtmAccelerationStructure structure;
	uint32_t instanceShaderBindingTableRecordOffset;
	uint32_t instanceCustomIndex;
	VkTransformMatrixKHR	transform;
	uint32_t				mask;
	VkGeometryInstanceFlagsKHR flags;
	BLAS(ZBtmAccelerationStructure,
		uint32_t sbtOffset = 0u,
		uint32_t instIndex = 0u,
		VkTransformMatrixKHR = getTransformMatrix(),
		uint32_t amask = 0xFF,
		VkGeometryInstanceFlagsKHR = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR);
};

ZBtmAccelerationStructure
createBtmAccelerationStructure(ZAccelerationStructureGeometry::Geoms geoms);

ZTopAccelerationStructure
createTopAccelerationStructure(ZDevice device, uint32_t maxInstances);

template<class AccStruct>
VkDeviceAddress accelerationStructureGetDeviceAddress(AccStruct str);


void commandBufferBuildAccelerationStructure(
	ZCommandBuffer cmd, ZBtmAccelerationStructure bottomAS, bool forceBuild = false);
void commandBufferBuildAccelerationStructure(
	ZCommandBuffer cmd, ZTopAccelerationStructure tlas,
	BLAS firstInstance, std::optional<std::vector<BLAS>> otherInstances = {},
	bool rebuildBlases = false);

struct SBTHandles;
struct SBTAny
{
	enum BuildMethod
	{
		NotBuiltYet,
		OneSBTinBuffer,
		ManySBTinBuffer
	};
	using Handles = std::vector<std::byte>;
protected:
	add_cref<SBTHandles>	m_handles;
	const std::size_t	m_rgenDataSize;
	const std::size_t	m_missDataSize;
	const std::size_t	m_callDataSize;
	const std::size_t	m_hitDataSize;
	Handles				m_data;
	BuildMethod			m_buildMethod;
	VkStridedDeviceAddressRegionKHR	m_rgenRegion{};
	VkStridedDeviceAddressRegionKHR m_missRegion{};
	VkStridedDeviceAddressRegionKHR m_callRegion{};
	VkStridedDeviceAddressRegionKHR m_hitRegion{};
	ZBuffer				m_sbtBuffer;
	ZBuffer				m_sbtMissBuffer;
	ZBuffer				m_sbtCallBuffer;
	ZBuffer				m_sbtHitBuffer;

	explicit SBTAny (add_cref<SBTHandles> handles,
	                 size_t rgDataSize, size_t msDataSize, size_t htDataSize, size_t clDataSize)
		: m_handles(handles)
		, m_rgenDataSize(rgDataSize)
		, m_missDataSize(msDataSize)
		, m_callDataSize(clDataSize)
		, m_hitDataSize(htDataSize)
		, m_data(rgDataSize + msDataSize + htDataSize + clDataSize)
		, m_buildMethod(NotBuiltYet)
	{
	}
	void setRegionData (uint32_t region, void_cptr data);
	bool buildOnce (ZCommandBuffer cmd, BuildMethod buildMethod = OneSBTinBuffer);
	bool buildOnce1();
	bool buildOnce ();
	void traceRays (ZCommandBuffer cmd, uint32_t width, uint32_t height, uint32_t depth = 1u);

	std::array<ZBuffer, sted_array_size<rtdetails::PipelineShaderGroupOrder::Order>>
		getBuffers (add_cref<rtdetails::PipelineShaderGroupOrder> order) const;
};
struct SBTHandles
{
	explicit SBTHandles (ZPipeline, add_cref<RTShaderCollection::SBTShaderGroup>, uint32_t debug = 0u);
	auto getPipeline() const { return m_pipeline; }
	auto getHandles	() const { return m_handles; }
	auto getCounts	() const { return m_counts; }
	auto getGroup	() const { return m_group; }
	static auto findHandle(add_cref<SBTAny::Handles> multipleHandles, add_cref<SBTAny::Handles> handle) -> std::vector<int>;
	auto findHandle(add_cref<SBTAny::Handles> handle) const -> std::vector<int>;
private:
	ZPipeline m_pipeline;
	SBTAny::Handles m_handles;
	RTShaderCollection::SBTShaderGroup m_group;
	rtdetails::ShaderCounts m_counts;
};

template<
	class RayGenData = void,
	class MissData = void,
	class HitData = void,
	class CallableData = void,
	size_t rgDataSize = rtdetails::RegionDataSize<RayGenData>,
	size_t msDataSize = rtdetails::RegionDataSize<MissData>,
	size_t htDataSize = rtdetails::RegionDataSize<HitData>,
	size_t clDataSize = rtdetails::RegionDataSize<CallableData>
>
struct SBT : protected SBTAny
{
	struct EmptyData {};
	template<class X> using ed = std::conditional_t<std::is_void_v<X>, EmptyData, X>;

	explicit SBT (add_cref<SBTHandles> handles) noexcept
		: SBTAny(handles, rgDataSize, msDataSize, htDataSize, clDataSize) {}
	using SBTAny::buildOnce1;
	using SBTAny::buildOnce;
	using SBTAny::traceRays;
	using SBTAny::getBuffers;

	void setRayGenData	(add_cref<ed<RayGenData>>	data) { setRegionData(0u, &data); }
	void setMissData	(add_cref<ed<MissData>>		data) { setRegionData(1u, &data); }
	void setHitData		(add_cref<ed<HitData>>		data) { setRegionData(2u, &data); }
	void setCallableData(add_cref<ed<CallableData>>	data) { setRegionData(3u, &data); }

	add_cref<VkStridedDeviceAddressRegionKHR> raygenRegion  () const { return m_rgenRegion; }
	add_cref<VkStridedDeviceAddressRegionKHR> missRegion    () const { return m_missRegion; }
	add_cref<VkStridedDeviceAddressRegionKHR> hitRegion     () const { return m_hitRegion; }
	add_cref<VkStridedDeviceAddressRegionKHR> callableRegion() const { return m_callRegion; }
};
template<class P, class Q, class R, class S>
inline void commandBufferTraceRays (
	ZCommandBuffer cmd,
	SBT<P, Q, R, S> & sbt,
	uint32_t width, uint32_t height, uint32_t depth = 1u)
{
	sbt.traceRays(cmd, width, height, depth);
}

} // namespace vtf

#endif // __VTF_RTTYPES_HPP_INCLUDED__
