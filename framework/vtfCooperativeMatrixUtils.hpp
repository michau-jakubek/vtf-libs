#ifndef __VTF_COOPERATIVE_MATRIX_UTILS_HPP_INCLUDED__
#define __VTF_COOPERATIVE_MATRIX_UTILS_HPP_INCLUDED__

#include "vtfZDeletable.hpp"
#include "vtfVkUtils.hpp"
#include "vtfFloat16.hpp"

namespace vtf
{

// Similar implementation in vtfFormat.hpp -> ctype_to_vk_component_type
// template<class X> constexpr VkComponentTypeKHR CTypeToVkComponentType() = delete;
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<double>() { return VK_COMPONENT_TYPE_FLOAT64_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<float>() { return VK_COMPONENT_TYPE_FLOAT32_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<Float16>() { return VK_COMPONENT_TYPE_FLOAT16_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<uint64_t>() { return VK_COMPONENT_TYPE_UINT64_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<int64_t>() { return VK_COMPONENT_TYPE_SINT64_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<uint32_t>() { return VK_COMPONENT_TYPE_UINT32_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<int32_t>() { return VK_COMPONENT_TYPE_SINT32_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<uint16_t>() { return VK_COMPONENT_TYPE_UINT16_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<int16_t>() { return VK_COMPONENT_TYPE_SINT16_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<uint8_t>() { return VK_COMPONENT_TYPE_UINT8_KHR; }
// template <> constexpr VkComponentTypeKHR CTypeToVkComponentType<int8_t>() { return VK_COMPONENT_TYPE_SINT8_KHR; }

inline constexpr bool isFloatComponentType(VkComponentTypeKHR type) noexcept
{
    switch (type) {
    case VK_COMPONENT_TYPE_FLOAT64_KHR:
    case VK_COMPONENT_TYPE_FLOAT32_KHR:
    case VK_COMPONENT_TYPE_FLOAT16_KHR:
        return true;
    default:
        return false;
    }
}
inline constexpr bool isUintComponentType(VkComponentTypeKHR type) noexcept
{
    switch (type) {
    case VK_COMPONENT_TYPE_UINT64_KHR:
    case VK_COMPONENT_TYPE_UINT32_KHR:
    case VK_COMPONENT_TYPE_UINT16_KHR:
    case VK_COMPONENT_TYPE_UINT8_KHR:
        return true;
    default:
        return false;
    }
}
inline constexpr bool isSintComponentType(VkComponentTypeKHR type) noexcept
{
    switch (type) {
    case VK_COMPONENT_TYPE_SINT64_KHR:
    case VK_COMPONENT_TYPE_SINT32_KHR:
    case VK_COMPONENT_TYPE_SINT16_KHR:
    case VK_COMPONENT_TYPE_SINT8_KHR:
        return true;
    default:
        return false;
    }
}
inline constexpr bool isIntegerComponentType(VkComponentTypeKHR type)
{
    return isUintComponentType(type) || isSintComponentType(type);
}

const char* VkComponentTypeToString(VkComponentTypeKHR type);
const char* VkScopeToString(VkScopeKHR scope);

std::vector<VkCooperativeMatrixPropertiesKHR> getCooperativeMatrixProperties(ZDevice device);
// If not found returns INVALID_SIZE_T, otherwise an index from getCooperativeMatrixProperties().
size_t findMatrixProperties(
    add_cref<VkCooperativeMatrixPropertiesKHR> props, bool ignoreSizes,
    add_cref<std::vector<VkCooperativeMatrixPropertiesKHR>> list);

void printVkCooperativeMatrixPropertiesKHR(
    add_cref<VkCooperativeMatrixPropertiesKHR> p,
    add_ref<std::ostream> str,
    add_cref<std::string> header = {},
    uint32_t index = INVALID_UINT32);
void printCooperativeMatrixPropertyList(
    ZDevice device,
    add_ref<std::ostream> str,
    add_cref<std::string> header = {},
    bool includeIndex = true);

inline constexpr bool anyComponentOf(
    add_cref<VkCooperativeMatrixPropertiesKHR> conf, VkComponentTypeKHR comp) noexcept
{
    return (conf.AType == comp || conf.BType == comp || conf.CType == comp || conf.ResultType == comp);
}

inline constexpr bool anyComponentOf(
    add_cref<VkCooperativeMatrixPropertiesKHR> conf, std::initializer_list<VkComponentTypeKHR> list) noexcept
{
    for (const auto c : list)
    {
        if (anyComponentOf(conf, c))
            return true;
    }
    return false;
}

template<size_t N> inline constexpr bool anyComponentOf(
    add_cref<VkCooperativeMatrixPropertiesKHR> conf, const VkComponentTypeKHR (& list)[N])
{
    for (const auto c : list)
    {
        if (anyComponentOf(conf, c))
            return true;
    }
    return false;
}

} // namespace vtf

#endif // __VTF_COOPERATIVE_MATRIX_UTILS_HPP_INCLUDED__
