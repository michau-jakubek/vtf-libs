#include "vtfDSBMgr.hpp"
#include "vtfTemplateUtils.hpp"

namespace vtf
{

using DescBuffProps = VkPhysicalDeviceDescriptorBufferPropertiesEXT;

size_t getDescriptorBufferBindingSize (add_cref<DescBuffProps> p)
{
    return std::max({ p.samplerDescriptorSize
        , p.combinedImageSamplerDescriptorSize
        , p.sampledImageDescriptorSize
        , p.storageImageDescriptorSize
        , p.uniformTexelBufferDescriptorSize
        , p.robustUniformTexelBufferDescriptorSize
        , p.storageTexelBufferDescriptorSize
        , p.robustStorageTexelBufferDescriptorSize
        , p.uniformBufferDescriptorSize
        , p.robustUniformBufferDescriptorSize
        , p.storageBufferDescriptorSize
        , p.robustStorageBufferDescriptorSize
        , p.inputAttachmentDescriptorSize
        , p.accelerationStructureDescriptorSize
    });
}

VkDeviceSize getTypedDescriptorSize(add_cref<DescBuffProps> p, VkDescriptorType type)
{
    switch (type)
    {
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
        return p.combinedImageSamplerDescriptorSize;
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
        return p.sampledImageDescriptorSize;
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
        return p.storageImageDescriptorSize;
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
        return p.uniformTexelBufferDescriptorSize;
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
        return p.storageTexelBufferDescriptorSize;
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
        return p.uniformBufferDescriptorSize;
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
        return p.storageBufferDescriptorSize;
    case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
        return p.inputAttachmentDescriptorSize;
    case VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR:
        return p.accelerationStructureDescriptorSize;
    default:
        break;
    }
    ASSERTFALSE("Unsupported descriptor type ", LayoutManager::descriptorTypeToString(type));
    return 0;
}

bool DescriptorSetBindingManager::containsSamplers () const
{
    for (add_cref<VkDescriptorSetLayoutBindingAndType> b : m_extbindings)
    {
        if (b.descriptorType == VK_DESCRIPTOR_TYPE_SAMPLER ||
            b.descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)
        {
            return true;
        }
    }
    return false;
}

struct DescriptorBufferManager : public DescriptorSetBindingManager
{
    static void BakeBufferDescriptors(
        add_cref<ExtBinding>        b,
        span::span<ZBuffer>         buffers,
        add_cref<ZDeviceInterface>  di,
        VkDevice                    device,
        VkDescriptorSetLayout       dsLayout,
        VkDeviceSize                layoutSize,
        add_cref<DescBuffProps>     dbp,
        add_ptr<uint8_t>            data)
    {
        VkDeviceSize descriptorOffset = 0u;
        VTF_CALL_CHECK(di.vkGetDescriptorSetLayoutBindingOffsetEXT, device, dsLayout, b.binding, &descriptorOffset);

        VkDeviceSize                size        = 0u;
        VkDescriptorGetInfoEXT		getInfo     = makeVkStruct();
        VkDescriptorAddressInfoEXT	addressInfo	= makeVkStruct();
        if (b.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
        {
            getInfo.data.pUniformBuffer = &addressInfo;
            size = dbp.uniformBufferDescriptorSize;
        }
        else
        {
            getInfo.data.pStorageBuffer = &addressInfo;
            size = dbp.storageBufferDescriptorSize;
        }
        getInfo.type = b.descriptorType;

        if (b.descriptorCount == 1u)
        {
            addressInfo.address = bufferGetAddress(buffers[0], b.binding, b.descriptorType);
            addressInfo.format  = buffers[0].getParam<VkFormat>();
            addressInfo.range   = bufferGetSize(buffers[0]);
            ASSERTMSG((descriptorOffset + size) <= layoutSize, "???");
            VTF_CALL_CHECK(di.vkGetDescriptorEXT, device, &getInfo, size, (data + descriptorOffset));
        }
        else
        {
            if (b.resourceCount == 1u)
            {                
                VkDeviceAddress baseAddress = bufferGetAddress(buffers[0], b.binding, b.descriptorType);
                addressInfo.format  = buffers[0].getParam<VkFormat>();
                addressInfo.range = b.stride;

                for (uint32_t i = 0u; i < b.descriptorCount; ++i)
                {
                    addressInfo.address = baseAddress + i * b.stride;
                    ASSERTMSG((descriptorOffset + size) <= layoutSize, "???");
                    VTF_CALL_CHECK(di.vkGetDescriptorEXT, device, &getInfo, size, (data + descriptorOffset));
                    descriptorOffset += size;
                }
            }
            else
            {
                for (uint32_t i = 0u; i < b.resourceCount; ++i)
                {
                    addressInfo.address = bufferGetAddress(buffers[i], b.binding, b.descriptorType);
                    addressInfo.format  = buffers[i].getParam<VkFormat>();
                    addressInfo.range   = bufferGetSize(buffers[i]);

                    ASSERTMSG((descriptorOffset + size) <= layoutSize, "???");
                    VTF_CALL_CHECK(di.vkGetDescriptorEXT, device, &getInfo, size, (data + descriptorOffset));
                    descriptorOffset += size;
                }
            }
        }
    }

    static void BakeImageDescriptors(
        add_cref<ExtBinding>        b,
        span::span<ZImageView>      views,
        add_cref<ZDeviceInterface>  di,
        VkDevice                    device,
        VkDescriptorSetLayout       dsLayout,
        VkDeviceSize                layoutSize,
        add_cref<DescBuffProps>     dbp,
        add_ptr<uint8_t>            data)
    {
        VkDeviceSize descriptorOffset = 0u;
        VTF_CALL_CHECK(di.vkGetDescriptorSetLayoutBindingOffsetEXT, device, dsLayout, b.binding, &descriptorOffset);

        const VkDeviceSize          size = getTypedDescriptorSize(dbp, b.descriptorType);
        VkDescriptorImageInfo		imageInfo{};
        VkDescriptorGetInfoEXT		getInfo = makeVkStruct();

        ASSERTMSG(views.count == b.descriptorCount, views.count, " <> ", b.descriptorCount);
        static_assert(std::is_union_v<decltype(getInfo.data)>, "???");
        getInfo.type = b.descriptorType;
        getInfo.data.pStorageImage = &imageInfo;

        for (uint32_t arrayElement = 0; arrayElement < b.descriptorCount; ++arrayElement)
        {
            imageInfo.imageView = b.isNull ? VK_NULL_HANDLE : *views[arrayElement];
            imageInfo.imageLayout = b.imageLayout;

            ASSERTMSG((descriptorOffset + size) <= layoutSize, "???");
            VTF_CALL_CHECK(di.vkGetDescriptorEXT, device, &getInfo, size, (data + descriptorOffset));
            descriptorOffset += size;
        }
    }
};

ZBuffer DescriptorSetBindingManager::createDescriptorBuffer (ZDescriptorSetLayout dsLayout)
{
    ASSERTMSG(dsLayout.getParam<VkDescriptorSetLayoutCreateFlags>()
                & VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT,
              "Cannot create descriptor buffer when layout wasn't created with "
              "VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT");

    const uint32_t myID = getIdentifier();
    const uint32_t dsLayoutID = dsLayout.getParam<ZDistType<LayoutIdentifier, uint32_t>>();
    ASSERTMSG(myID == dsLayoutID,
              "Cannot create descriptor buffer for layout of DescriptorSetBindingManager ",
              dsLayoutID, " from DescriptorSetBindingManager ", myID);

    add_cref<ZDeviceInterface> di = device.getInterface();
    ASSERTMSG(di.vkGetDescriptorEXT, "vkGetDescriptorEXT() must not be null");

    VkPhysicalDeviceDescriptorBufferPropertiesEXT dbp = makeVkStruct();
    deviceGetPhysicalProperties2(device.getParam<ZPhysicalDevice>(), &dbp);

    VkDeviceSize layoutSize = 0u;
    VTF_CALL_CHECK(di.vkGetDescriptorSetLayoutSizeEXT, *device, *dsLayout, &layoutSize);
    ASSERTMSG(layoutSize, "vkGetDescriptorSetLayoutSizeEXT - layout size must not be zero");
    layoutSize = ROUNDUP(layoutSize, dbp.descriptorBufferOffsetAlignment);

    ZBufferUsageFlags usage(VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                            VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT,
                            containsSamplers()
                                ? VK_BUFFER_USAGE_SAMPLER_DESCRIPTOR_BUFFER_BIT_EXT
                                : VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT);
    ZBuffer descBuffer = createBuffer(device, layoutSize, usage, ZMemoryPropertyHostFlags);

    uint8_t* data = nullptr;
    ZDeviceMemory memory = bufferGetMemory(descBuffer, 0);
    VKASSERT(VTF_CALL_CHECK(di.vkMapMemory,
                            *device, *memory, 0u, layoutSize, (VkMemoryMapFlags)0, reinterpret_cast<void**>(&data)));
    std::fill_n(data, layoutSize, '\0');

    for (add_cref<ExtBinding> b : m_extbindings)
    {
        ASSERTMSG(b.descriptorType != VK_DESCRIPTOR_TYPE_MUTABLE_EXT,
                  "In the descriptor-buffer model, none of the binding can be MUTABLE_EXT");

        VkDescriptorGetInfoEXT		getInfo				= makeVkStruct();
        VkDescriptorImageInfo		imageInfo			{};
        VkDeviceSize				descriptorOffset	= 0;
        size_t						writeDescriptorSize	= 0;
        bool                        alreadyWritten      = false;

        getInfo.type = b.descriptorType;
        VTF_CALL_CHECK(di.vkGetDescriptorSetLayoutBindingOffsetEXT, *device, *dsLayout, b.binding, &descriptorOffset);

        switch (b.descriptorType)
        {
        case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
        case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
        {
            DescriptorBufferManager::BakeBufferDescriptors(
                b, span::make_span(m_buffers, b.resourceIndex, b.resourceCount),
                di, *device, *dsLayout, layoutSize, dbp, data);
            alreadyWritten = true;
        }
        break;
        case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
        case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
        case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
        {
            DescriptorBufferManager::BakeImageDescriptors(
                b, span::make_span(m_imageViews, b.resourceIndex, b.resourceCount),
                di, *device, *dsLayout, layoutSize, dbp, data);
            alreadyWritten = true;
        }
        break;
        case VK_DESCRIPTOR_TYPE_SAMPLER:
        {
            //getInfo.data.pSampler = b.isNull ? nullptr : b.sampler.ptr();
            //writeDescriptorSize = dbp.samplerDescriptorSize;
            ASSERT_NOT_IMPLEMENTED();
        }
        break;
        case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
        {
            if (false == b.isNull)
            {
                ZImageView	view = m_imageViews[b.resourceIndex];
                ZSampler	samp = m_samplers[b.resourceIndex >> 16];
                if (dbp.combinedImageSamplerDescriptorSingleArray)
                {
                    // TODO
                }
                imageInfo.sampler = *samp;
                imageInfo.imageView = *view;
                imageInfo.imageLayout = b.imageLayout;
            }
            getInfo.data.pCombinedImageSampler = &imageInfo;
            writeDescriptorSize = dbp.combinedImageSamplerDescriptorSize;
        }
        break;
        default:
            ASSERTFALSE("Unsupported descryptor type: ",
                        descriptorTypeToString(b.descriptorType));
        }

        if (false == alreadyWritten)
        {
            ASSERTMSG((descriptorOffset + writeDescriptorSize) <= layoutSize, "");
            VTF_CALL_CHECK(di.vkGetDescriptorEXT, *device, &getInfo, writeDescriptorSize, (data + descriptorOffset));
        }
    }

    VTF_CALL_CHECK(di.vkUnmapMemory, *device, *memory);

    return descBuffer;
}

} // namespace vtf
