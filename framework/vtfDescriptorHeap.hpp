#ifndef __VTF_DESCRIPTOR_HEAP_HPP_INCLUDED__
#define __VTF_DESCRIPTOR_HEAP_HPP_INCLUDED__

#include "vtfZDeletable.hpp"
#include "vtfExtensions.hpp"

namespace vtf
{

void onEnablingDescriptorHeapFeatures (add_ref<DeviceCaps> caps, uint32_t vk_api_version = VK_API_VERSION_1_2);

void freeHeapMappings (add_ptr<struct ZDescriptorHeapMappings>);
struct ZDescriptorHeapMappings : public
	ZDeletable<add_ptr<ZDescriptorHeapMappings>,
	decltype(&freeHeapMappings), &freeHeapMappings,
	swizzle_one_param, ZDeletableBase,
	std::vector<VkDescriptorSetAndBindingMappingEXT>,
	VkDescriptorMappingSourceEXT, uint32_t /*descriptorSet*/,
    VkDeviceSize /*baseOffset*/, ZBuffer /*indexBuffer*/>
{
	ZDescriptorHeapMappings(
		VkDescriptorMappingSourceEXT source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT,
		uint32_t descriptorSet = 0,
		VkDeviceSize baseOffset = 0);
	add_cref<VkDescriptorSetAndBindingMappingEXT> operator[](uint32_t) const;
	add_cptr<VkDescriptorSetAndBindingMappingEXT> getMappings() const;
	std::size_t getMappingCount() const;
    ZBuffer getIndexBuffer() const;
	void print(add_ref<std::ostream>,
		void (*writer)(add_ref<std::ostream>,
			add_cref<VkDescriptorSetAndBindingMappingEXT>,
			size_t index, uint32_t indent) = nullptr) const;
};

} // namespace vtf

#endif // __VTF_DESCRIPTOR_HEAP_HPP_INCLUDED__
