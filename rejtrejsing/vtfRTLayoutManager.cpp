#include "vtfRTLayoutManager.hpp"

namespace vtf
{

uint32_t RTLayoutManager::addBinding (
	uint32_t suggestedBinding, ZTopAccelerationStructure tlas,
	ZShaderStageRayTracingFlags stages, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(tlas.has_handle(), "Acceleration structure must have a handle");
	auto index = std::type_index(typeid(typename add_extent<ZTopAccelerationStructure>::type));
    uint32_t binding = addBinding_(suggestedBinding, index,
        {/*buffer*/ }, {/*bufferViews*/}, {/*view*/ }, {/*sampler*/ },
		VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, false, stages(), bindingFlags);

	add_ref<ExtBinding> bindingEx = m_extbindings.back();
	bindingEx.resourceIndex = data_count(m_tlases);
	bindingEx.resourceCount = 1;
	m_tlases.emplace_back(tlas);

	return binding;
}

uint32_t RTLayoutManager::addBinding (ZTopAccelerationStructure tlas,
	ZShaderStageRayTracingFlags stages, VkDescriptorBindingFlags bindingFlags)
{
	return addBinding(INVALID_UINT32, tlas, stages, bindingFlags);
}

bool RTLayoutManager::isDescryptorTypeSupported(VkDescriptorType type) const
{
	if (VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR == type)
		return true;
	return DescriptorSetBindingManager::isDescryptorTypeSupported(type);
}

void RTLayoutManager::updateDescriptorSet (ZDescriptorSet descriptorSet)
{
	add_cref<ZDeviceInterface> di = device.getInterface();
	DescriptorSetBindingManager::updateDescriptorSet(descriptorSet);

	for (add_cref<ExtBinding> b : m_extbindings)
	{
		if (b.descriptorType != VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR) {
			continue;
		}
		ASSERTMSG(b.descriptorCount == 1, "Multiple acceleration structures not implemented yet");

		VkWriteDescriptorSetAccelerationStructureKHR asInfo{};
		asInfo.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
		asInfo.accelerationStructureCount = 1u;
		asInfo.pAccelerationStructures =
			std::any_cast<ZTopAccelerationStructure>(m_tlases[b.resourceIndex]).ptr();

		VkWriteDescriptorSet write{};
		write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		write.dstSet = *descriptorSet;
		write.dstBinding = b.binding;
		write.dstArrayElement = 0u;
		write.descriptorCount = 1;
		write.descriptorType = b.descriptorType;
		write.pNext = &asInfo;

		VTF_CALL_CHECK(di.vkUpdateDescriptorSets,
			*device,
			1u,		// descriptorWriteCount
			&write,	// pDescriptorWrites
			0u,		// copyCount,
			nullptr	// copyParams
		);
	}
}

} // namespace vtf
