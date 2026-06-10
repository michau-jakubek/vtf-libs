// This file is included to the compilation if DESCRIPTOR_HEAP_AVAILABLE==1
#include "vtfDSBMgr.hpp"

namespace vtf
{
extern bool descriptorTypeOnList (const VkDescriptorType type, std::initializer_list<VkDescriptorType> list);

// The VK_EXT_descriptor_heap SPIR-V resource class the shader sees for a given descriptor type.
static VkSpirvResourceTypeFlagsEXT descriptorHeapResourceMask (VkDescriptorType type)
{
    switch (type)
    {
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:				return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:				return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_READ_ONLY_STORAGE_BUFFER_BIT_EXT
                                                                                          | VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:				return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_SAMPLED_IMAGE_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:				return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_READ_ONLY_IMAGE_BIT_EXT
                                                                                          | VK_SPIRV_RESOURCE_TYPE_READ_WRITE_IMAGE_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:		return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_SAMPLER:					return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR:	return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_ACCELERATION_STRUCTURE_BIT_EXT);
    default:
        ASSERTFALSE("getDescriptorHeapMappings() does not support descriptor type ",
                    vk::to_string(static_cast<vk::DescriptorType>(type)));
        return VkSpirvResourceTypeFlagsEXT(0);
    }
}

// Per-descriptor-type slot size/alignment in the resource heap. Buffers and acceleration structures
// are address-sized; sampled/storage/combined images use the image descriptor size; samplers belong
// to a separate sampler heap (sized here only so a mixed layout keeps non-overlapping offsets).
static void descriptorHeapSlotMetrics (
    add_cref<VkPhysicalDeviceDescriptorHeapPropertiesEXT> dhp,
    VkDescriptorType type,
    add_ref<VkDeviceSize> size,
    add_ref<VkDeviceSize> alignment)
{
    switch (type)
    {
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
        size		= dhp.imageDescriptorSize;
        alignment	= dhp.imageDescriptorAlignment;
        break;
    case VK_DESCRIPTOR_TYPE_SAMPLER:
        size		= dhp.samplerDescriptorSize;
        alignment	= dhp.samplerDescriptorAlignment;
        break;
    default: // uniform/storage buffer, acceleration structure
        size		= dhp.bufferDescriptorSize;
        alignment	= dhp.bufferDescriptorAlignment;
        break;
    }
    ASSERTMSG(size, "descriptor size for ", vk::to_string(static_cast<vk::DescriptorType>(type)), " must not be zero");
    alignment = std::max<VkDeviceSize>(alignment, 1u);
}

// Physical byte offset at which createDescriptorHeap() stores the descriptor for binding 'heapIndex',
// derived from how the mapping tells the shader to find it (placement is identity: index == heapIndex).
static VkDeviceSize descriptorHeapSlotOffset (add_cref<VkDescriptorSetAndBindingMappingEXT> m, uint32_t heapIndex)
{
    switch (m.source)
    {
    case VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT:
        return static_cast<VkDeviceSize>(m.sourceData.constantOffset.heapOffset);
    case VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT:
        return static_cast<VkDeviceSize>(m.sourceData.pushIndex.heapOffset)
               + static_cast<VkDeviceSize>(heapIndex) * m.sourceData.pushIndex.heapIndexStride;
    default:
        ASSERTFALSE("createDescriptorHeap() supports HEAP_WITH_CONSTANT_OFFSET / HEAP_WITH_PUSH_INDEX sources only");
        return 0;
    }
}

DescriptorHeapMappings DescriptorSetBindingManager::getDescriptorHeapMappings (uint32_t descriptorSet, VkDescriptorMappingSourceEXT source) const
{
    ASSERTMSG(source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT
                  || source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT,
              "getDescriptorHeapMappings() supports HEAP_WITH_CONSTANT_OFFSET / HEAP_WITH_PUSH_INDEX sources only");

    VkPhysicalDeviceDescriptorHeapPropertiesEXT dhp = makeVkStruct();
    deviceGetPhysicalProperties2(device.getParam<ZPhysicalDevice>(), &dhp);

    const VkDeviceSize baseOffset = ROUNDUP(dhp.minResourceHeapReservedRange, std::max<VkDeviceSize>(dhp.resourceHeapAlignment, 1u));

    DescriptorHeapMappings mappings;
    mappings.reserve(m_extbindings.size());

    VkDeviceSize running = baseOffset;
    uint32_t index = 0u;
    for (add_cref<VkDescriptorSetLayoutBindingAndType> b : m_extbindings)
    {
        const VkSpirvResourceTypeFlagsEXT resourceMask = descriptorHeapResourceMask(b.descriptorType);

        VkDeviceSize descSize = 0u, descAlign = 1u;
        descriptorHeapSlotMetrics(dhp, b.descriptorType, descSize, descAlign);
        const VkDeviceSize slotStride = ROUNDUP(descSize, descAlign);
        const VkDeviceSize slotOffset = ROUNDUP(running, descAlign);
        running = slotOffset + slotStride;

        VkDescriptorSetAndBindingMappingEXT mapping = makeVkStruct();
        mapping.descriptorSet	= descriptorSet;
        mapping.firstBinding	= b.binding;
        mapping.bindingCount	= 1u;
        mapping.resourceMask	= resourceMask;
        mapping.source			= source;

        if (source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT)
        {
            // Push-index addresses one uniform-stride slot array (slot = heapOffset + pushedIndex*stride),
            // which only holds for a homogeneous descriptor size; mixed sizes need constant-offset mappings.
            ASSERTMSG(descriptorTypeOnList(b.descriptorType, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER}),
                      "HEAP_WITH_PUSH_INDEX currently supports buffer bindings only, got ",
                      vk::to_string(static_cast<vk::DescriptorType>(b.descriptorType)));
            mapping.sourceData.pushIndex.heapOffset					= static_cast<uint32_t>(baseOffset);
            mapping.sourceData.pushIndex.pushOffset					= index * static_cast<uint32_t>(sizeof(uint32_t));
            mapping.sourceData.pushIndex.heapIndexStride			= static_cast<uint32_t>(slotStride);
            mapping.sourceData.pushIndex.heapArrayStride			= 0u;
            mapping.sourceData.pushIndex.pEmbeddedSampler			= nullptr;
            mapping.sourceData.pushIndex.useCombinedImageSamplerIndex = VK_FALSE;
            mapping.sourceData.pushIndex.samplerHeapOffset			= 0u;
            mapping.sourceData.pushIndex.samplerPushOffset			= 0u;
            mapping.sourceData.pushIndex.samplerHeapIndexStride		= 0u;
            mapping.sourceData.pushIndex.samplerHeapArrayStride		= 0u;
        }
        else
        {
            mapping.sourceData.constantOffset.heapOffset			= static_cast<uint32_t>(slotOffset);
            mapping.sourceData.constantOffset.heapArrayStride		= 0u;
            mapping.sourceData.constantOffset.pEmbeddedSampler		= nullptr;
            mapping.sourceData.constantOffset.samplerHeapOffset		= 0u;
            mapping.sourceData.constantOffset.samplerHeapArrayStride	= 0u;
        }
        mappings.push_back(mapping);

        index += 1u;
    }

    return mappings;
}

ZBuffer DescriptorSetBindingManager::createDescriptorHeap (add_cref<DescriptorHeapMappings> mappings)
{
    assertDoubledBindings();

    add_cref<ZDeviceInterface> di = device.getInterface();
    ASSERTMSG(di.vkWriteResourceDescriptorsEXT, "vkWriteResourceDescriptorsEXT() must not be null");
    ASSERTMSG(mappings.size() == m_extbindings.size(),
              "createDescriptorHeap() expects one mapping per binding, got ", mappings.size(), " for ", m_extbindings.size());

    VkPhysicalDeviceDescriptorHeapPropertiesEXT dhp = makeVkStruct();
    deviceGetPhysicalProperties2(device.getParam<ZPhysicalDevice>(), &dhp);

    VkDeviceSize heapEnd = ROUNDUP(dhp.minResourceHeapReservedRange, std::max<VkDeviceSize>(dhp.resourceHeapAlignment, 1u));
    {
        uint32_t i = 0u;
        for (add_cref<VkDescriptorSetLayoutBindingAndType> b : m_extbindings)
        {
            VkDeviceSize descSize = 0u, descAlign = 1u;
            descriptorHeapSlotMetrics(dhp, b.descriptorType, descSize, descAlign);
            heapEnd = std::max(heapEnd, descriptorHeapSlotOffset(mappings[i], i) + ROUNDUP(descSize, descAlign));
            i += 1u;
        }
    }
    const VkDeviceSize heapSize = ROUNDUP(heapEnd, std::max<VkDeviceSize>(dhp.resourceHeapAlignment, 1u));

    ZBufferUsageFlags usage(VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                            VK_BUFFER_USAGE_DESCRIPTOR_HEAP_BIT_EXT);
    ZBuffer heapBuffer = createBuffer(device, heapSize, usage, ZMemoryPropertyHostFlags);

    uint8_t* data = nullptr;
    ZDeviceMemory memory = bufferGetMemory(heapBuffer, 0);
    VKASSERT(VTF_CALL_CHECK(di.vkMapMemory,
                            *device, *memory, 0u, heapSize, (VkMemoryMapFlags)0, reinterpret_cast<void**>(&data)));
    std::fill_n(data, heapSize, '\0');

    uint32_t index = 0u;
    for (add_cref<VkDescriptorSetLayoutBindingAndType> b : m_extbindings)
    {
        add_cref<VkDescriptorSetAndBindingMappingEXT> mapping = mappings.at(index);
        ASSERTMSG(mapping.firstBinding == b.binding,
                  "createDescriptorHeap() mapping/binding mismatch: ", mapping.firstBinding, " vs ", b.binding);
        const VkDeviceSize slotOffset = descriptorHeapSlotOffset(mapping, index);
        index += 1u;

        VkDeviceSize descSize = 0u, descAlign = 1u;
        descriptorHeapSlotMetrics(dhp, b.descriptorType, descSize, descAlign);

        VkResourceDescriptorInfoEXT	resourceInfo	= makeVkStruct();
        resourceInfo.type = b.descriptorType;

        VkDeviceAddressRangeEXT		addressRange{};
        VkImageDescriptorInfoEXT	imageInfo		= makeVkStruct();
        VkImageViewCreateInfo		viewInfo{};

        switch (b.descriptorType)
        {
        case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
        case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
            if (false == b.isNull)
            {
                ZBuffer buffer = b.buffer;
                addressRange.address = bufferGetAddress(buffer, b.binding, b.descriptorType);
                addressRange.size = bufferGetSize(buffer);
            }
            resourceInfo.data.pAddressRange = &addressRange;
            break;
        case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
        case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
            if (false == b.isNull)
            {
                ZImageView view = b.view;
                viewInfo = view.getParamRef<VkImageViewCreateInfo>();
                imageInfo.pView = &viewInfo;
            }
            imageInfo.layout = b.imageLayout;
            resourceInfo.data.pImage = &imageInfo;
            break;
        default:
            ASSERTFALSE("createDescriptorHeap() does not yet write ",
                        vk::to_string(static_cast<vk::DescriptorType>(b.descriptorType)),
                        " descriptors (sampler / combined-image-sampler require a sampler heap, "
                        "acceleration structure requires its address range)");
        }

        VkHostAddressRangeEXT dst{};
        dst.address = data + slotOffset;
        dst.size = static_cast<size_t>(descSize);

        ASSERTMSG((slotOffset + descSize) <= heapSize, "");
        VKASSERT(VTF_CALL_CHECK(di.vkWriteResourceDescriptorsEXT, *device, 1u, &resourceInfo, &dst));
    }

    VTF_CALL_CHECK(di.vkUnmapMemory, *device, *memory);

    return heapBuffer;
}

} // namespace vtf
