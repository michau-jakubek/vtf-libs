#ifndef __ZTEXELBUFFER_INL_INCLUDED__
#define __ZTEXELBUFFER_INL_INCLUDED__

template<VkFormat VulkanFormat> struct ZTexelBuffer;

template<> struct ZTexelBuffer<VK_FORMAT_UNDEFINED>
{
    ZBuffer buffer;
    [[nodiscard]] static ZBuffer allocate(ZDevice device, VkFormat format, bool storage, uint32_t elems,
                                          ZBufferUsageFlags addUsageFlags, ZBufferCreateFlags, ZMemoryPropertyFlags);
    [[nodiscard]] static ZBufferView createView (ZBuffer buffer, VkFormat format,
                                                VkDeviceSize offset = 0, VkDeviceSize range = VK_WHOLE_SIZE,
                                                VkBufferViewCreateFlags flags = VkBufferViewCreateFlags(0));
    static std::pair<VkDeviceSize, VkDeviceSize>
        calcBufferSize (ZDevice device, VkFormat format, uint32_t elemCount, uint32_t bufferCount);
};

template<VkFormat VulkanFormat> struct ZTexelBuffer
{
    static_assert(VulkanFormat != VK_FORMAT_UNDEFINED, "???");
    static constexpr VkFormat TexelFormat = VulkanFormat;
    using CXXType = vk_format_to_type<VulkanFormat>;
    ZBuffer buffer;
    VkFormat format;
    uint32_t elements;
    ZBufferUsageFlags bufferUsageFlags;
    ZBufferCreateFlags bufferCreateFlags;
    ZMemoryPropertyFlags memoryProps;
    bool storageORuniform;

    ZTexelBuffer (bool storage, uint32_t elems, ZBufferUsageFlags addUsageFlags = {},
                  ZBufferCreateFlags createFlags = {}, ZMemoryPropertyFlags props = ZMemoryPropertyHostFlags)
        : format            (VulkanFormat)
        , elements          (elems)
        , bufferUsageFlags  (addUsageFlags)
        , bufferCreateFlags (createFlags)
        , memoryProps       (props)
        , storageORuniform  (storage)
    {
    }
    ZTexelBuffer (ZDevice device, bool storage, uint32_t elems, ZBufferUsageFlags addUsageFlags = {},
                  ZBufferCreateFlags createFlags = {}, ZMemoryPropertyFlags props = ZMemoryPropertyHostFlags)
        : ZTexelBuffer(storage, elems, addUsageFlags, createFlags, props)
    {
        buffer = ZTexelBuffer<VK_FORMAT_UNDEFINED>::allocate(device, VulkanFormat, storage, elems,
                                                             addUsageFlags, createFlags, props);
    }
    ZBufferView createView (VkDeviceSize offset = 0, VkDeviceSize range = VK_WHOLE_SIZE,
                           VkBufferViewCreateFlags flags = VkBufferViewCreateFlags(0)) const
    {
        return ZTexelBuffer<VK_FORMAT_UNDEFINED>::createView(buffer, VulkanFormat, offset, range, flags);
    }
    bool sameAs(add_cref<ZTexelBuffer<VulkanFormat>> other) const
    {
        return elements == other.elements
            && memoryProps == other.memoryProps
            && storageORuniform == other.storageORuniform
            && (bufferUsageFlags == other.bufferUsageFlags)
            && (bufferCreateFlags == other.bufferCreateFlags);
    }
};

#endif // __ZTEXELBUFFER_INL_INCLUDED__
