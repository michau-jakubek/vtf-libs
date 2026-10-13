#include "vtfDescriptorHeap.hpp"

namespace vtf
{

void onEnablingDescriptorHeapFeatures (add_ref<DeviceCaps> caps, uint32_t vk_api_version)
{
    UNREF(vk_api_version);

    auto bufferDeviceAddress = &VkPhysicalDeviceVulkan12Features::bufferDeviceAddress;
    caps.addUpdateFeatureIf(bufferDeviceAddress).checkSupported("bufferDeviceAddress");
    caps.addExtension(VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME);

    auto descriptorHeap = &VkPhysicalDeviceDescriptorHeapFeaturesEXT::descriptorHeap;
    caps.addUpdateFeatureIf(descriptorHeap).checkSupported("descriptorHeap");
    caps.addExtension(VK_EXT_DESCRIPTOR_HEAP_EXTENSION_NAME).checkSupported();

    auto maintenance5 = &VkPhysicalDeviceMaintenance5Features::maintenance5;
    caps.addUpdateFeatureIf(maintenance5).checkSupported("maintenance5");
    caps.addExtension(VK_KHR_MAINTENANCE_5_EXTENSION_NAME).checkSupported();

    auto runtimeDescriptorArray = &VkPhysicalDeviceVulkan12Features::runtimeDescriptorArray;
    caps.addUpdateFeatureIf(runtimeDescriptorArray).checkSupported("runtimeDescriptorArray");

    auto shaderUntypedPointers = &VkPhysicalDeviceShaderUntypedPointersFeaturesKHR::shaderUntypedPointers;
    caps.addUpdateFeatureIf(shaderUntypedPointers).checkSupported("shaderUntypedPointers");
    caps.addExtension(VK_KHR_SHADER_UNTYPED_POINTERS_EXTENSION_NAME);

    caps.addExtension(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME).checkSupported();
}

void freeHeapMappings (add_ptr<ZDescriptorHeapMappings>) {}
ZDescriptorHeapMappings::ZDescriptorHeapMappings (
	VkDescriptorMappingSourceEXT source, uint32_t descriptorSet, VkDeviceSize baseOffset)
{
	[this](add_ptr<add_ptr<ZDescriptorHeapMappings>> pp) { *pp = this; }(setter());
	setParam<VkDescriptorMappingSourceEXT>(source);
	setParam<VkDeviceSize>(baseOffset);
	setParam<uint32_t>(descriptorSet);
}
add_cref<VkDescriptorSetAndBindingMappingEXT> ZDescriptorHeapMappings::operator[] (uint32_t index) const
{
	ASSERTMSG(has_handle() && getMappingCount(),
		"Mappings must have a handle and at least one binding-mapping element");
	ASSERTMSG(index < getMappingCount(),
		"Index (", index, ") out of bounds (", getMappingCount(), ").");
	return getMappings()[index];
}
add_cptr<VkDescriptorSetAndBindingMappingEXT> ZDescriptorHeapMappings::getMappings () const
{
	//add_cref<std::vector<VkDescriptorSetAndBindingMappingEXT>> mappings =
	return getParamRef<std::vector<VkDescriptorSetAndBindingMappingEXT>>().data();
}
std::size_t ZDescriptorHeapMappings::getMappingCount () const
{
	return getParamRef<std::vector<VkDescriptorSetAndBindingMappingEXT>>().size();
}
ZBuffer ZDescriptorHeapMappings::getIndexBuffer() const
{
    return getParam<ZBuffer>();
}
void ZDescriptorHeapMappings::print (
    add_ref<std::ostream> str,
    void (*writer)(add_ref<std::ostream>,
                   add_cref<VkDescriptorSetAndBindingMappingEXT>,
                   size_t index, uint32_t indent)) const
{
    add_cref<std::vector<VkDescriptorSetAndBindingMappingEXT>> bindings =
        getParamRef<std::vector<VkDescriptorSetAndBindingMappingEXT>>();
    str << "std::vector<VkDescriptorSetAndBindingMappingEXT> bindings, size=" << bindings.size() << " {\n";
    for (size_t i = 0; i < bindings.size(); ++i)
    {
        add_cref<VkDescriptorSetAndBindingMappingEXT> b = bindings[i];
        str << "  bindings[" << i << "] {\n";
        str << "    descriptorSet:   " << b.descriptorSet << "\n";
        str << "    firstBinding:    " << b.firstBinding << "\n";
        str << "    bindingCount:    " << b.bindingCount << "\n";
        str << "    heapOffset:      " << b.sourceData.constantOffset.heapOffset << "\n";
        str << "    heapArrayStride: " << b.sourceData.constantOffset.heapArrayStride << "\n";
        if (writer) {
            (*writer)(str, b, i, 4);
        }
        str << "  };\n";
    }
    str << "};\n";
}

} // namespace vtf
