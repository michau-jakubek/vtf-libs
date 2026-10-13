// This file is included to the compilation if DESCRIPTOR_HEAP_AVAILABLE==1
#include "vtfDSBMgr.hpp"
#include "vtfFrameworkRT.hpp"

#include <numeric>

namespace vtf
{
extern bool descriptorTypeOnList (const VkDescriptorType type, std::initializer_list<VkDescriptorType> list);
extern bool descriptorTypeOnVector (const VkDescriptorType type, add_cref<std::vector<VkDescriptorType>> list);

// The VK_EXT_descriptor_heap SPIR-V resource class the shader sees for a given descriptor type.
static VkSpirvResourceTypeFlagsEXT descriptorHeapResourceMask (VkDescriptorType type)
{
    switch (type)
    {
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
        return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
        return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_READ_ONLY_STORAGE_BUFFER_BIT_EXT
                                           | VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
        return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_ALL_EXT);
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
        return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_SAMPLED_IMAGE_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
        return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_READ_ONLY_IMAGE_BIT_EXT
                                           | VK_SPIRV_RESOURCE_TYPE_READ_WRITE_IMAGE_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
        return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_SAMPLER:
        return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT);
    case VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR:
        return VkSpirvResourceTypeFlagsEXT(VK_SPIRV_RESOURCE_TYPE_ACCELERATION_STRUCTURE_BIT_EXT);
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
    add_cref<ZDeviceInterface> di,
    ZPhysicalDevice physicalDevice,
    add_cref<VkPhysicalDeviceDescriptorHeapPropertiesEXT> dhp,
    const VkDescriptorType type,
    add_ref<VkDeviceSize> size,
    add_ref<VkDeviceSize> alignment,
    add_ref<VkDeviceSize> stride)
{
    UNREF(di); UNREF(physicalDevice);
    // some_size = VTF_CALL_CHECK(di.vkGetPhysicalDeviceDescriptorSizeEXT, *physicalDevice, type);

    switch (type)
    {
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
        size		= dhp.imageDescriptorSize;
        alignment	= std::max<VkDeviceSize>(dhp.imageDescriptorAlignment, 1u);
        break;
    case VK_DESCRIPTOR_TYPE_SAMPLER:
        size		= dhp.samplerDescriptorSize;
        alignment	= std::max<VkDeviceSize>(dhp.samplerDescriptorAlignment, 1u);
        break;
    // case VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR:
    //     size        = static_cast<VkDeviceSize>(sizeof(VkDeviceAddress));
    //     alignment	= std::max<VkDeviceSize>(dhp.bufferDescriptorAlignment, 1u);
    //     break;
    default: // uniform/storage buffer
        size		= dhp.bufferDescriptorSize;
        alignment	= std::max<VkDeviceSize>(dhp.bufferDescriptorAlignment, 1u);
        break;
    }
    ASSERTMSG(size, "descriptor size for ", LayoutManager::descriptorTypeToString(type), " must not be zero");
    stride = ROUNDUP(size, alignment);
}

static VkDeviceSize alignReferenceUp(add_ref<VkDeviceSize> reference, VkDeviceSize alignment)
{
    return (reference = ROUNDUP(reference, alignment));
}

struct DescriptorHeapPublisher : DescriptorSetBindingManager
{
    using Binding = DescriptorSetBindingManager::VkDescriptorSetLayoutBindingAndType;
    static VkDeviceSize getReservedRangeOffsetAlignment(
        ZPhysicalDevice physicalDevice, add_cref<std::vector<Binding>> bindings);
    static void makeSortedBindingList(add_cref<std::vector<Binding>> bindings,
                                        add_ref<std::vector<uint32_t>> sorted);
};
using Binding = DescriptorHeapPublisher::Binding;

VkDeviceSize DescriptorHeapPublisher::getReservedRangeOffsetAlignment(
    ZPhysicalDevice physicalDevice, add_cref<std::vector<Binding>> bindings)
{
    VkPhysicalDeviceDescriptorHeapPropertiesEXT dhp = makeVkStruct();
    deviceGetPhysicalProperties2(physicalDevice, &dhp);

    VkDeviceSize alignment = dhp.resourceHeapAlignment;

    for (add_cref<Binding> b : bindings)
    {
        switch (b.binding)
        {
        case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
        case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
        case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
        case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
        case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
            alignReferenceUp(alignment, std::max<VkDeviceSize>(dhp.imageDescriptorAlignment, 1u));
            break;
        case VK_DESCRIPTOR_TYPE_SAMPLER:
            alignReferenceUp(alignment, std::max<VkDeviceSize>(dhp.samplerDescriptorAlignment, 1u));
            break;
        default: // uniform/storage buffer, acceleration structure
            alignReferenceUp(alignment, std::max<VkDeviceSize>(dhp.bufferDescriptorAlignment, 1u));
            break;
        }
    }

    return alignment;
}

void DescriptorHeapPublisher::makeSortedBindingList(
    add_cref<std::vector<Binding>> bindings, add_ref<std::vector<uint32_t>> sorted)
{
    sorted.resize(bindings.size());
    std::iota(sorted.begin(), sorted.end(), 0);
    std::sort(sorted.begin(), sorted.end(),
        [&](uint32_t a, uint32_t b) {
            return bindings[a].binding < bindings[b].binding;
        });
}

ZDescriptorHeapMappings
DescriptorSetBindingManager::getDescriptorHeapMappings (
    VkDescriptorType                resourceType,
    add_cref<std::vector<VkDescriptorType>> otherResourceTypes,
    bool                            includeORexpect,
    uint32_t                        descriptorSet,
    VkDescriptorMappingSourceEXT    source,
    VkDeviceSize                    heapOffset,
    HeapOffsetAlign                 heapOffsetAlign,
    uint32_t                        pushOffset) const
{
    ASSERTMSG(m_extbindings.size(), "Bindings must not be empty");
    ASSERTMSG(source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT
              || source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_EXT
              || source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_ARRAY_EXT,
              "Unknown mapping source ", source);

    if ((false == includeORexpect) &&
        (VK_DESCRIPTOR_TYPE_MAX_ENUM == resourceType ||
         descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_MAX_ENUM, otherResourceTypes)))
    {
        return {};
    }

    add_cref<ZDeviceInterface> di = device.getInterface();
    ZPhysicalDevice physicalDevice = device.getParam<ZPhysicalDevice>();
    VkPhysicalDeviceDescriptorHeapPropertiesEXT dhp = makeVkStruct();
    const auto dp = deviceGetPhysicalProperties2(physicalDevice, &dhp);

    std::vector<uint32_t> sortedBindingIndices(m_extbindings.size());
    DescriptorHeapPublisher::makeSortedBindingList(m_extbindings, sortedBindingIndices);

    switch (heapOffsetAlign)
    {
    case HeapOffsetAlign::minUniformAlignment:
        alignReferenceUp(heapOffset, dp.limits.minUniformBufferOffsetAlignment);
        break;
    case HeapOffsetAlign::minStorageAlignment:
        alignReferenceUp(heapOffset, dp.limits.minStorageBufferOffsetAlignment);
        break;
    case HeapOffsetAlign::slotAlignment:
    {
        add_cref<Binding> b = m_extbindings[sortedBindingIndices[0]];
        VkDeviceSize descSize = 1u, descAlign = 1u, slotStride = 1u;
        descriptorHeapSlotMetrics(di, physicalDevice, dhp, b.descriptorType, descSize, descAlign, slotStride);
        alignReferenceUp(heapOffset, descAlign);
    }
    break;
    }

    ZDescriptorHeapMappings result(source, descriptorSet, heapOffset);
    add_ref<std::vector<VkDescriptorSetAndBindingMappingEXT>> mappings =
        result.getParamRef<std::vector<VkDescriptorSetAndBindingMappingEXT>>();
    mappings.reserve(m_extbindings.size());

    const bool enableIndexBuffer = (source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_EXT
                                    || source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_ARRAY_EXT);

    if (enableIndexBuffer)
    {
        const auto indexBufferUsage = ZBufferUsageStorageUniform + VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        const auto indexCount = (source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_ARRAY_EXT)
                                    ? getBindingCount() : getBindingCount();
        result.setParam<ZBuffer>(createBuffer<uint32_t>(device, indexCount, indexBufferUsage));
    }
    ZBuffer indexBuffer = result.getParam<ZBuffer>();
    add_ptr<uint32_t> indexBufferPtr = nullptr;
    if (enableIndexBuffer)
    {
        ZDeviceMemory mem = bufferGetMemory(indexBuffer, 0);
        VKASSERT(VTF_CALL_CHECK(di.vkMapMemory,
            *device, *mem, 0u, VK_WHOLE_SIZE, (VkMemoryMapFlags)0, reinterpret_cast<void**>(&indexBufferPtr)));
        ASSERTION(indexBufferPtr);
    }

    uint32_t slotCount = 0;
    VkDeviceSize running = heapOffset;
    for (uint32_t bindingIdx = 0; bindingIdx < std::size(m_extbindings); ++bindingIdx)
    {
        add_cref<Binding> b = m_extbindings[sortedBindingIndices[bindingIdx]];

        const bool candidate = b.descriptorType == resourceType
                               || descriptorTypeOnVector(b.descriptorType, otherResourceTypes);
        bool skip = false;
        if (includeORexpect) {
            if (false == (candidate || VK_DESCRIPTOR_TYPE_MAX_ENUM == resourceType
                          || descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_MAX_ENUM, otherResourceTypes)))
            {
                skip = true;
            }
        }
        else if (candidate) {
            skip = true;
        }

        VkDeviceSize descSize = 0u, descAlign = 1u, slotStride = 1u;
        descriptorHeapSlotMetrics(di, physicalDevice, dhp, b.descriptorType, descSize, descAlign, slotStride);
        const VkDeviceSize slotOffset = alignReferenceUp(running, descAlign);

        if (false == skip)
        {
            VkDescriptorSetAndBindingMappingEXT mapping = makeVkStruct();
            mapping.descriptorSet	= descriptorSet;
            mapping.firstBinding	= b.binding;
            mapping.bindingCount	= 1u;
            mapping.resourceMask	= descriptorHeapResourceMask(b.descriptorType);
            mapping.source			= source;

            if (source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT)
            {
                ASSERT_NOT_IMPLEMENTED();
                /*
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
                */
            }
            else if (source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_EXT)
            {
                // OVERALL USGAE
                //      uint32_t* indirectAddress = ((VkDeviceAddress*)pPushData)[pushOffset / 8]
                //      shaderIndex = (Binding - firstBinding) + arrayIndex
                //      indirectIndex = indirectAddress[(addressOffset / 4)]
                //      offset = heapOffset + (indirectIndex * heapIndexStride) + (shaderIndex * heapArrayStride)
                // For OpTypeSampledImage
                //      uint32_t* samplerIndirectAddress = ((VkDeviceAddress*)pPushData)[samplerPushOffset / 8]
                //      samplerIndirectIndex = samplerIndirectAddress[(samplerAddressOffset / 4)]
                //      offset = samplerHeapOffset + (samplerIndirectIndex * samplerHeapIndexStride)
                //                                  + (shaderIndex * samplerHeapArrayStride)
                // For OpTypeSampledImage && useCombinedImageSamplerIndex
                //      indirectIndex = indirectAddress[addressOffset / 4] & 0xFFFFF
                //      samplerIndirectIndex = indirectAddress[addressOffset / 4] >> 20) & 0xFFF

                indexBufferPtr[bindingIdx] = uint32_t(slotOffset / slotStride);
                // offset = heapOffset + (indirectIndex * heapIndexStride) + (shaderIndex * heapArrayStride)
                mapping.sourceData.indirectIndex.heapOffset = 0;
                mapping.sourceData.indirectIndex.pushOffset = pushOffset;
                mapping.sourceData.indirectIndex.addressOffset = static_cast<uint32_t>(bindingIdx * sizeof(uint32_t));
                mapping.sourceData.indirectIndex.heapIndexStride = static_cast<uint32_t>(slotStride);
                mapping.sourceData.indirectIndex.heapArrayStride = static_cast<uint32_t>(slotStride);
                mappings.push_back(mapping);
            }
            else if (source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_ARRAY_EXT)
            {
                // OVERALL USAGE
                //      uint32_t* indirectAddress = ((VkDeviceAddress*)pPushData)[pushOffset / 8]
                //      shaderIndex = (Binding - firstBinding) + arrayIndex
                //      indirectIndex = indirectAddress[(addressOffset / 4) + shaderIndex]
                //      offset = heapOffset + (indirectIndex * heapIndexStride)
                // For OpTypeSampledImage
                //      uint32_t* samplerIndirectAddress = ((VkDeviceAddress*)pPushData)[samplerPushOffset / 8]
                //      samplerIndirectIndex = samplerAddr[(samplerAddressOffset / 4) + shaderIndex]
                //      offset = samplerHeapOffset + (samplerIndirectIndex * samplerHeapIndexStride)
                // For OpTypeSampledImage && useCombinedImageSamplerIndex
                //      indirectIndex = indirectAddress[addressOffset / 4 + shaderIndex] & 0xFFFFF
                //      samplerIndirectIndex = indirectAddress[addressOffset / 4 + shaderIndex] >> 20) & 0xFFF

                for (uint32_t arrayElement = 0; arrayElement < b.descriptorCount; ++arrayElement)
                {
                    mapping.firstBinding = b.binding + arrayElement;
                    indexBufferPtr[slotCount + arrayElement] = arrayElement;
                    // offset = heapOffst + (indirectIndex * heapIndexStride)
                    mapping.sourceData.indirectIndexArray.heapOffset = static_cast<uint32_t>(slotOffset);
                    mapping.sourceData.indirectIndexArray.pushOffset = pushOffset;
                    mapping.sourceData.indirectIndexArray.addressOffset =
                        static_cast<uint32_t>((slotCount + arrayElement) * sizeof(uint32_t));
                    mapping.sourceData.indirectIndexArray.heapIndexStride = static_cast<uint32_t>(slotStride);
                    mappings.push_back(mapping);
                }
            }
            else // source == VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT
            {
                mapping.sourceData.constantOffset.heapOffset			= static_cast<uint32_t>(slotOffset);
                mapping.sourceData.constantOffset.heapArrayStride		= static_cast<uint32_t>(slotStride);
                mapping.sourceData.constantOffset.pEmbeddedSampler		= nullptr;
                mapping.sourceData.constantOffset.samplerHeapOffset		= 0u;
                mapping.sourceData.constantOffset.samplerHeapArrayStride	= 0u;
                mappings.push_back(mapping);
            }
        }

        slotCount = slotCount + b.descriptorCount;
        running += b.descriptorCount * slotStride;
    }

    if (enableIndexBuffer)
    {
        ZDeviceMemory mem = bufferGetMemory(indexBuffer, 0);
        VkMappedMemoryRange	range{};
        range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        range.memory = *mem;
        range.offset = 0u;
        range.size = VK_WHOLE_SIZE;
        VKASSERT(VTF_CALL_CHECK(di.vkFlushMappedMemoryRanges, *device, 1u, &range));
        VTF_CALL_CHECK(di.vkUnmapMemory, *device, *mem);
    }

    return result;
}

struct VarDescriptorInfo
{
    union details
    {
        VkDeviceAddressRangeEXT         buffer;
        VkImageDescriptorInfoEXT        image;
        VkTexelBufferDescriptorInfoEXT  texel;
    } detail;

    VkResourceDescriptorInfoEXT resource;
    operator VkResourceDescriptorInfoEXT() const { return resource; }

    template<class ZResource>
    void populate(add_cref<Binding>, span::span<const ZResource>, uint32_t);
    static void populate(add_cref<Binding>                       binding,
                         const uint32_t                          resourceIndex,     
                         add_ref<std::vector<VarDescriptorInfo>> resources,
                         add_cref<std::vector<ZBuffer>>          buffers,
                         add_cref<std::vector<ZBufferView>>      bufferViews,
                         add_cref<std::vector<ZImageView>>       imageViews,
                         add_cref<std::vector<std::any>>         accelerationStructures);
};

template<> void VarDescriptorInfo::populate<ZBuffer>(
    add_cref<Binding> binding,
    span::span<const ZBuffer> buffers,
    uint32_t arrayElementIndex)
{
    auto metrics = [&](add_ref<VkDeviceAddressRangeEXT> range)
    {
        if (binding.resourceCount == 1 && binding.descriptorCount > 1)
        {
            range.address = bufferGetAddress(buffers[binding.resourceIndex]) + arrayElementIndex * binding.stride;
            range.size = binding.stride;
        }
        else
        {
            range.address = bufferGetAddress(buffers[binding.resourceIndex + arrayElementIndex]);
            range.size = bufferGetSize(buffers[binding.resourceIndex + arrayElementIndex]);
        }
    };

    metrics(detail.buffer);
    resource = makeVkStruct();
    resource.type = binding.descriptorType;
    resource.data.pAddressRange = &detail.buffer;
}

template<> void VarDescriptorInfo::populate<std::any>(
    add_cref<Binding> binding,
    span::span<const std::any> tlases,
    uint32_t arrayElementIndex)
{
    auto metrics = [&](add_ref<VkDeviceAddressRangeEXT> range)
    {
        range.address = getAccelerationStructureDeviceAddress(
            tlases[binding.resourceIndex + arrayElementIndex]);
        range.size = static_cast<VkDeviceSize>(sizeof(VkDeviceSize));
    };

    metrics(detail.buffer);
    resource = makeVkStruct();
    resource.type = binding.descriptorType;
    resource.data.pAddressRange = &detail.buffer;
}

template<> void VarDescriptorInfo::populate<ZBufferView>(
    add_cref<Binding> binding,
    span::span<const ZBufferView> views,
    uint32_t arrayElementIndex)
{
    auto metrics = [&](add_ref<VkFormat> format, add_ref<VkDeviceAddressRangeEXT> range)
    {
        ZBufferView view = views[binding.resourceIndex + arrayElementIndex];
        add_cref<VkBufferViewCreateInfo> ci = view.getParamRef<VkBufferViewCreateInfo>();
        format = ci.format;
        range.size = ci.range;
        range.address = bufferGetAddress(view.getParam<ZBuffer>()) + ci.offset;
    };

    detail.texel = makeVkStruct();
    metrics(detail.texel.format, detail.texel.addressRange);

    resource = makeVkStruct();
    resource.type = binding.descriptorType;
    resource.data.pTexelBuffer = &detail.texel;
}

template<> void VarDescriptorInfo::populate<ZImageView>(
    add_cref<Binding> binding,
    span::span<const ZImageView> views,
    uint32_t arrayElementIndex)
{
    auto metrics = [&](add_ref<VkImageDescriptorInfoEXT> info)
    {
        info.pView = &views[binding.resourceIndex + arrayElementIndex].getParamRef<VkImageViewCreateInfo>();
        info.layout = binding.imageLayout;
    };

    detail.image = makeVkStruct();
    metrics(detail.image);

    resource = makeVkStruct();
    resource.type = binding.descriptorType;
    resource.data.pImage = &detail.image;
}

void VarDescriptorInfo::populate(
    add_cref<Binding>                       binding,
    const uint32_t                          resourceIndex,
    add_ref<std::vector<VarDescriptorInfo>> resources,
    add_cref<std::vector<ZBuffer>>          buffers,
    add_cref<std::vector<ZBufferView>>      bufferViews,
    add_cref<std::vector<ZImageView>>       imageViews,
    add_cref<std::vector<std::any>>         accelerationStructures)
{
    ASSERTMSG(binding.resourceIndex + binding.descriptorCount <= resources.size(),
              binding.resourceIndex, " + ", binding.descriptorCount, " <= ", resources.size());

    for (uint32_t arrayElementIndex = 0; arrayElementIndex < binding.descriptorCount; ++arrayElementIndex)
    {
        switch (binding.descriptorType)
        {
            //case VK_DESCRIPTOR_TYPE_SAMPLER:
            //case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
            case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
            case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
            case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
                resources[resourceIndex + arrayElementIndex].populate(
                    binding, span::make_span(imageViews), arrayElementIndex);
                break;
            case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
            case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
                resources[resourceIndex + arrayElementIndex].populate(
                    binding, span::make_span(bufferViews), arrayElementIndex);
                break;
            case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
            case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
                resources[resourceIndex + arrayElementIndex].populate(
                    binding, span::make_span(buffers), arrayElementIndex);
                break;
            case VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR:
                resources[resourceIndex + arrayElementIndex].populate(
                    binding, span::make_span(accelerationStructures), arrayElementIndex);
                break;
            default:
                ASSERTFALSE("Unsupported descriptor type: ",
                            DescriptorSetBindingManager::descriptorTypeToString(binding.descriptorType));
        }
    }
}

ZBuffer DescriptorSetBindingManager::createDescriptorHeap (VkDeviceSize heapOffset, HeapOffsetAlign heapOffsetAlign)
{
    ASSERTMSG(m_extbindings.size(), "Bindings must not be empty");

    add_cref<ZDeviceInterface> di = device.getInterface();
    ZPhysicalDevice physicalDevice = device.getParam<ZPhysicalDevice>();
    VkPhysicalDeviceDescriptorHeapPropertiesEXT dhp = makeVkStruct();
    const auto dp = deviceGetPhysicalProperties2(physicalDevice, &dhp);

    std::vector<uint32_t> sortedBindingIndices(m_extbindings.size());
    DescriptorHeapPublisher::makeSortedBindingList(m_extbindings, sortedBindingIndices);

    VkDeviceSize firstSortedBindingsSlotAlign = 1;
    if (HeapOffsetAlign::slotAlignment == heapOffsetAlign)
    {
        add_cref<Binding> b = m_extbindings[sortedBindingIndices[0]];
        VkDeviceSize descSize = 1u, descStride = 1u;
        descriptorHeapSlotMetrics(di, physicalDevice, dhp, b.descriptorType, descSize, firstSortedBindingsSlotAlign, descStride);
    }

    VkDeviceSize heapUserSize = heapOffset;
    switch (heapOffsetAlign)
    {
    case HeapOffsetAlign::minUniformAlignment:
        alignReferenceUp(heapUserSize, dp.limits.minUniformBufferOffsetAlignment);
        break;
    case HeapOffsetAlign::minStorageAlignment:
        alignReferenceUp(heapUserSize, dp.limits.minStorageBufferOffsetAlignment);
        break;
    case HeapOffsetAlign::slotAlignment:
        alignReferenceUp(heapUserSize, firstSortedBindingsSlotAlign);
        break;
    }

    uint32_t allDescriptorCount = 0;
    for (uint32_t sortedBindingIdx : sortedBindingIndices)
    {
        add_cref<Binding> b = m_extbindings[sortedBindingIdx];

        VkDeviceSize descSize = 0u, descAlign = 1u, slotStride = 1u;
        descriptorHeapSlotMetrics(di, physicalDevice, dhp, b.descriptorType, descSize, descAlign, slotStride);
        const VkDeviceSize slotOffset = alignReferenceUp(heapUserSize, slotStride);
        heapUserSize = slotOffset + slotStride * b.descriptorCount;
        allDescriptorCount += b.descriptorCount;
    }
    alignReferenceUp(heapUserSize, DescriptorHeapPublisher::getReservedRangeOffsetAlignment(physicalDevice, m_extbindings));
    VkDeviceSize heapSize = heapUserSize + dhp.minResourceHeapReservedRange;
    alignReferenceUp(heapSize, std::max<VkDeviceSize>(dhp.resourceHeapAlignment, 1u));
    ZBufferUsageFlags heapUsage(VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                    VK_BUFFER_USAGE_DESCRIPTOR_HEAP_BIT_EXT);
    ZBuffer heapBuffer = createBuffer(device, heapSize, heapUsage, ZMemoryPropertyHostFlags);
    ASSERTMSG(heapSize == bufferGetSize(heapBuffer), "???");

    add_ptr<std::byte> ptr = nullptr;
    ZDeviceMemory mem = bufferGetMemory(heapBuffer, 0);
    VKASSERT(VTF_CALL_CHECK(di.vkMapMemory,
                            *device, *mem, 0u, VK_WHOLE_SIZE, (VkMemoryMapFlags)0, reinterpret_cast<void**>(&ptr)));
    ASSERTION(ptr != nullptr);

    VkDeviceSize ptrOffset = heapOffset;
    std::vector<VarDescriptorInfo> populInfos(allDescriptorCount);
    std::vector<VkResourceDescriptorInfoEXT> resInfos(allDescriptorCount);
    std::vector<VkHostAddressRangeEXT> hostRanges(allDescriptorCount);

    switch (heapOffsetAlign)
    {
    case HeapOffsetAlign::minUniformAlignment:
        alignReferenceUp(ptrOffset, dp.limits.minUniformBufferOffsetAlignment);
        break;
    case HeapOffsetAlign::minStorageAlignment:
        alignReferenceUp(ptrOffset, dp.limits.minStorageBufferOffsetAlignment);
        break;
    case HeapOffsetAlign::slotAlignment:
        alignReferenceUp(ptrOffset, firstSortedBindingsSlotAlign);
        break;
    }

    for (uint32_t bindingIndex = 0, resourceIndex = 0; bindingIndex < m_extbindings.size(); ++ bindingIndex)
    {
        add_cref<Binding> b = m_extbindings[sortedBindingIndices[bindingIndex]];

        VkDeviceSize descSize = 1u, descAlign = 1u, slotStride = 1u;
        descriptorHeapSlotMetrics(di, physicalDevice, dhp, b.descriptorType, descSize, descAlign, slotStride);
        VarDescriptorInfo::populate(b, resourceIndex, populInfos,
                                    m_buffers, m_bufferViews, m_imageViews, m_tlases);
        alignReferenceUp(ptrOffset, slotStride);

        auto spanPopulInfos = span::make_span(populInfos, resourceIndex, b.descriptorCount);
        auto spanResInfos   = span::make_span(resInfos,   resourceIndex, b.descriptorCount);
        auto spanHostRanges = span::make_span(hostRanges, resourceIndex, b.descriptorCount);

        for (uint32_t descriptorIndex = 0; descriptorIndex < b.descriptorCount; ++descriptorIndex, ++resourceIndex)
        {
            spanResInfos[descriptorIndex] = spanPopulInfos[descriptorIndex];

            spanHostRanges[descriptorIndex].address = ptr + ptrOffset;
            spanHostRanges[descriptorIndex].size = descSize;
            ptrOffset += slotStride;
        }

        VKASSERT(VTF_CALL_CHECK(di.vkWriteResourceDescriptorsEXT, *device,
                                b.descriptorCount, spanResInfos.data(), spanHostRanges.data()));
    }

    {
        VkMappedMemoryRange	range{};
        range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        range.memory = *mem;
        range.offset = 0u;
        range.size = VK_WHOLE_SIZE;
        VKASSERT(VTF_CALL_CHECK(di.vkFlushMappedMemoryRanges, *device, 1u, &range));
    }
    VTF_CALL_CHECK(di.vkUnmapMemory, *device, *mem);

    const VkDeviceSize padSize = heapSize - heapUserSize;
    type_index_with_default heapBufferType =
        type_index_with_default::make<VkBindHeapInfoEXT>(static_cast<size_t>(padSize));
    heapBuffer.setParam<type_index_with_default>(heapBufferType);
    heapBuffer.setParam<ZDistType<SizeSecond, VkDeviceSize>>(heapUserSize);
    heapBuffer.setParam<ZDistType<SizeThird, VkDeviceSize>>(dhp.minResourceHeapReservedRange);

    return heapBuffer;
}

add_ref<std::ostream> operator<< (add_ref<std::ostream> str, add_cref<DescriptorSetBindingManager::HeapOffset> offset)
{
    return str << "HeapOffset{ binding: " << offset.binding
            << ", offset: " << offset.offset
            << ", type: " << DescriptorSetBindingManager::descriptorTypeToString(offset.type) << " }";
}

std::vector<DescriptorSetBindingManager::HeapOffset>
DescriptorSetBindingManager::getDescriptorHeapOffsets (uint32_t heapOffset, HeapOffsetAlign heapOffsetAlign)
{
    ASSERTMSG(m_extbindings.size(), "Bindings must not be empty");

    add_cref<ZDeviceInterface> di = device.getInterface();
    ZPhysicalDevice physicalDevice = device.getParam<ZPhysicalDevice>();
    VkPhysicalDeviceDescriptorHeapPropertiesEXT dhp = makeVkStruct();
    deviceGetPhysicalProperties2(physicalDevice, &dhp);
    const auto dp = deviceGetPhysicalProperties2(physicalDevice, &dhp);

    std::vector<uint32_t> sortedBindingIndices(m_extbindings.size());
    DescriptorHeapPublisher::makeSortedBindingList(m_extbindings, sortedBindingIndices);

    VkDeviceSize firstSortedBindingsSlotAlign = 1;
    if (HeapOffsetAlign::slotAlignment == heapOffsetAlign)
    {
        add_cref<Binding> b = m_extbindings[sortedBindingIndices[0]];
        VkDeviceSize descSize = 1u, descStride = 1u;
        descriptorHeapSlotMetrics(di, physicalDevice, dhp, b.descriptorType, descSize, firstSortedBindingsSlotAlign, descStride);
    }

    VkDeviceSize heapUserSize = heapOffset;
    switch (heapOffsetAlign)
    {
    case HeapOffsetAlign::minUniformAlignment:
        alignReferenceUp(heapUserSize, dp.limits.minUniformBufferOffsetAlignment);
        break;
    case HeapOffsetAlign::minStorageAlignment:
        alignReferenceUp(heapUserSize, dp.limits.minStorageBufferOffsetAlignment);
        break;
    case HeapOffsetAlign::slotAlignment:
        alignReferenceUp(heapUserSize, firstSortedBindingsSlotAlign);
        break;
    }

    std::vector<HeapOffset> offsets(m_extbindings.size());

    for (uint32_t sortedBindingIdx = 0; sortedBindingIdx < sortedBindingIndices.size(); ++sortedBindingIdx)
    {
        add_cref<Binding> b = m_extbindings[sortedBindingIndices[sortedBindingIdx]];

        VkDeviceSize descSize = 0u, descAlign = 1u, slotStride = 1u;
        descriptorHeapSlotMetrics(di, physicalDevice, dhp, b.descriptorType, descSize, descAlign, slotStride);
        const VkDeviceSize slotOffset = alignReferenceUp(heapUserSize, slotStride);
        heapUserSize = slotOffset + slotStride * b.descriptorCount;

        offsets[sortedBindingIdx] =
        {
            b.descriptorType,
            b.binding,
            static_cast<uint32_t>(slotOffset / slotStride)
        };
    }

    return offsets;
}

} // namespace vtf
