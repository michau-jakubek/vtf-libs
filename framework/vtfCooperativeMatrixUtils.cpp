#include "vtfCooperativeMatrixUtils.hpp"

namespace vtf
{

const char* VkComponentTypeToString(VkComponentTypeKHR type) {
    static std::pair<VkComponentTypeKHR, const char*> names[]
        {
         { VK_COMPONENT_TYPE_FLOAT16_KHR,        STRINGIZE(FLOAT16_KHR) },
          { VK_COMPONENT_TYPE_FLOAT32_KHR,        STRINGIZE(FLOAT32_KHR) },
           { VK_COMPONENT_TYPE_FLOAT64_KHR,        STRINGIZE(FLOAT64_KHR) },
            { VK_COMPONENT_TYPE_SINT8_KHR,          STRINGIZE(SINT8_KHR) },
             { VK_COMPONENT_TYPE_SINT16_KHR,         STRINGIZE(SINT16_KHR) },
              { VK_COMPONENT_TYPE_SINT32_KHR,         STRINGIZE(SINT32_KHR) },
               { VK_COMPONENT_TYPE_SINT64_KHR,         STRINGIZE(SINT64_KHR) },
                { VK_COMPONENT_TYPE_UINT8_KHR,          STRINGIZE(UINT8_KHR) },
                 { VK_COMPONENT_TYPE_UINT16_KHR,         STRINGIZE(UINT16_KHR) },
                  { VK_COMPONENT_TYPE_UINT32_KHR,         STRINGIZE(UINT32_KHR) },
                   { VK_COMPONENT_TYPE_UINT64_KHR,         STRINGIZE(UINT64_KHR) },
                    { VK_COMPONENT_TYPE_BFLOAT16_KHR,       STRINGIZE(BFLOAT16_KHR) },
                     { VK_COMPONENT_TYPE_SINT8_PACKED_NV,    STRINGIZE(SINT8_PACKED_NV) },
                      { VK_COMPONENT_TYPE_UINT8_PACKED_NV,    STRINGIZE(UINT8_PACKED_NV) },
                       { VK_COMPONENT_TYPE_FLOAT_E4M3_NV,      STRINGIZE(FLOAT_E4M3_NV) },
                        { VK_COMPONENT_TYPE_FLOAT_E5M2_NV,      STRINGIZE(FLOAT_E5M2_NV) },
                         };
    for (const auto& n : names)
    {
        if (n.first == type)
            return n.second;
    }
    return "unknown";
}

const char* VkScopeToString(VkScopeKHR scope)
{
    static std::pair<VkScopeKHR, const char*> scopes[]
        {
         { VK_SCOPE_DEVICE_KHR,          STRINGIZE(DEVICE_KHR) },
          { VK_SCOPE_WORKGROUP_KHR,       STRINGIZE(WORKGROUP_KHR) },
           { VK_SCOPE_SUBGROUP_KHR,        STRINGIZE(SUBGROUP_KHR) },
            { VK_SCOPE_QUEUE_FAMILY_KHR,    STRINGIZE(QUEUE_FAMILY_KHR) },
             };
    for (const auto& s : scopes)
    {
        if (s.first == scope)
            return s.second;
    }
    return "unknown";
}

void printVkCooperativeMatrixPropertiesKHR(
    add_cref<VkCooperativeMatrixPropertiesKHR> p,
    add_ref<std::ostream> str, add_cref<std::string> header, uint32_t index)
{
    if (!header.empty()) str << header;
    if (index != INVALID_UINT32) str << index << ": ";
    str << "ABCR: ";
    str << VkComponentTypeToString(p.AType) << ", ";
    str << VkComponentTypeToString(p.BType) << ", ";
    str << VkComponentTypeToString(p.CType) << ", ";
    str << VkComponentTypeToString(p.ResultType) << ", ";
    str << VkScopeToString(p.scope) << ", ";
    str << "MKN: " << p.MSize << ',' << p.KSize << ',' << p.NSize;
}

void printCooperativeMatrixPropertyList(
    ZDevice device, add_ref<std::ostream> str, add_cref<std::string> header, bool includeIndex)
{
    std::string emptyString;
    if (!header.empty()) str << header;
    const auto list = getCooperativeMatrixProperties(device);
    for (uint32_t i = 0; i < std::size(list); ++i) {
        printVkCooperativeMatrixPropertiesKHR(list.at(i), str, emptyString,
                                              (includeIndex ? i : INVALID_UINT32));
        str << std::endl;
    }
}

std::vector<VkCooperativeMatrixPropertiesKHR> getCooperativeMatrixProperties(ZDevice device)
{
    add_cref<ZDeviceInterface> di = device.getInterface();
    const VkPhysicalDevice physDevice = *device.getParam<ZPhysicalDevice>();
    uint32_t propertyCount = 0;
    VKASSERT(VTF_CALL_CHECK(di.vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR,
                            physDevice, &propertyCount, nullptr));
    ASSERTMSG(propertyCount != 0, "Property count must not be zero");
    std::vector<VkCooperativeMatrixPropertiesKHR> props(propertyCount);
    for (add_ref<VkCooperativeMatrixPropertiesKHR> p : props)
        p.sType = VK_STRUCTURE_TYPE_COOPERATIVE_MATRIX_PROPERTIES_KHR;
    VKASSERT(VTF_CALL_CHECK(di.vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR,
                            physDevice, &propertyCount, props.data()));
    return props;
}

size_t findMatrixProperties(
    add_cref<VkCooperativeMatrixPropertiesKHR> props, bool ignoreSizes,
    add_cref<std::vector<VkCooperativeMatrixPropertiesKHR>> list)
{
    auto sizeMatches = [&](add_cref<VkCooperativeMatrixPropertiesKHR> p)
    {
        if (ignoreSizes) return true;
        return p.MSize == props.MSize
               && p.NSize == props.NSize
               && p.KSize == props.KSize;
    };

    for (size_t i = 0; i < list.size(); ++i)
    {
        add_cref<VkCooperativeMatrixPropertiesKHR> p(list.at(i));

        if (sizeMatches(p)
            && p.AType == props.AType
            && p.BType == props.BType
            && p.CType == props.CType
            && p.ResultType == props.ResultType
            && p.scope == props.scope)
        {
            return i;
        }
    }
    return INVALID_SIZE_T;
}

} // namespace vtf
