#include "vtfDSBMgr.hpp"
#include "vtfZUtils.hpp"
#include "vtfZImage.hpp"
#include "vtfZBuffer.hpp"
#include "vtfCUtils.hpp"
#include "vtfStructUtils.hpp"
#include "vtfTemplateUtils.hpp"
#include "vtfZCommandBuffer.hpp"
#include "vtfCopyUtils.hpp"

#include <vulkan/vulkan_to_string.hpp>
#include <iostream>

[[maybe_unused]] static std::pair<VkDescriptorType, VkBufferUsageFlagBits>
const DescriptorTypeToBufferUsage[]
{
	{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,			VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT	},
	{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,			VK_BUFFER_USAGE_STORAGE_BUFFER_BIT	},
	{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,				VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT	},
	{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,	VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT	},
	{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,				VK_BUFFER_USAGE_STORAGE_BUFFER_BIT	},
	{ VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,			VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT	},
};

namespace vtf
{

uint32_t DescriptorSetBindingManager::m_counter;

DescriptorSetBindingManager::DescriptorSetBindingManager (ZDevice device_)
	: device		(device_)
	, queue			()
	, cmdPool		()
	, m_extbindings	()
	, m_identifier	(m_counter++)
{
	ASSERTMSG(device.has_handle(), "Device must have a handle");
	m_extbindings.reserve(maxBindingCount);
}

DescriptorSetBindingManager::DescriptorSetBindingManager (ZDevice device_, ZQueue queue_)
	: device		(device_)
	, queue			(queue_)
	, cmdPool		(device && queue ? createCommandPool(device, queue) : ZCommandPool())
	, m_extbindings	()
	, m_identifier	(m_counter++)
{
	ASSERTMSG(device.has_handle(), "Device must have a handle");
	ASSERTMSG(queue.has_handle(), "Queue must have a handle");
	m_extbindings.reserve(maxBindingCount);
}

DescriptorSetBindingManager::DescriptorSetBindingManager(ZDevice device_, ZCommandPool cmdPool_)
	: device		(device_)
	, queue			(cmdPool_.getParam<ZQueue>())
	, cmdPool		(cmdPool_)
	, m_extbindings	()
	, m_identifier	(m_counter++)
{
	m_extbindings.reserve(maxBindingCount);
	ASSERTMSG(device.has_handle(), "Device must have a handle");
	ASSERTMSG(cmdPool.has_handle(), "ZCommandPool must have a handle");
	ASSERTMSG(queue.has_handle(), "Queue must have a handle");
}

// TODO: move below to template utils file
template<template<class, class...> class Container, class value_type, class... Aux>
uint32_t index_of (Container<value_type, Aux...> const& cntr, value_type const& value)
{
	if (auto first = std::find(cntr.begin(), cntr.end(), value); cntr.end() != first)
		return static_cast<uint32_t>(std::distance(cntr.begin(), first));
	return INVALID_UINT32;
}

template<class X> void vector_from_initializer_list (std::initializer_list<X> src, add_ref<std::vector<X>> dst)
{
	dst.clear();
	dst.reserve(src.size());
	for (add_cref<X> x : src)
		dst.emplace_back(x);
}
// TODO merge together vector_from_initializer_list and vector_from_initializer_unique_list 
template<class X> void vector_from_initializer_unique_list (std::initializer_list<X> src, add_ref<std::vector<X>> dst)
{
	std::set<X> unique_list;
	for (add_cref<X> x : src)
		unique_list.insert(x);
	dst.clear();
	dst.reserve(unique_list.size());
	for (add_cref<X> x : unique_list)
		dst.emplace_back(x);
}

bool descriptorTypeOnVector (const VkDescriptorType type, add_cref<std::vector<VkDescriptorType>> list)
{
    // TODO: ASSERTMSG(list.size(), "Mutable type list must not be empty");
	return list.end() != std::find(list.begin(), list.end(), type);
}

bool descriptorTypeOnList (const VkDescriptorType type, std::initializer_list<VkDescriptorType> list)
{
    // TODO: ASSERTMSG(list.size(), "Mutable type list must not be empty");
	return list.end() != std::find(list.begin(), list.end(), type);
}

uint32_t DescriptorSetBindingManager::nextBinding (uint32_t suggestedBinding, bool throwIfExists) const
{
	std::vector<uint32_t> bindings(m_extbindings.size());
	std::transform(m_extbindings.begin(), m_extbindings.end(), bindings.begin(),
		[](add_cref<ExtBinding> binding) { return binding.binding; });
	std::sort(bindings.begin(), bindings.end());
	if (INVALID_UINT32 == suggestedBinding)
	{
		if (bindings.empty())
			return 0u;
		else if (bindings[0] > 0u)
			return 0u;
		else
		{
			for (uint32_t b = 1; b < bindings.size(); ++b)
			{
				if (bindings[b] - bindings[b - 1] > 1)
					return bindings[b - 1] + 1;
			}
			return bindings.back() + 1;
		}
	}
	else if (const auto binding = std::find(bindings.begin(), bindings.end(), suggestedBinding);
		binding != bindings.end())
	{
		if (throwIfExists)
		{
			add_cref<ExtBinding> b = verifyGetExtBinding(suggestedBinding);
			ASSERTFALSE("Suggested binding (", suggestedBinding,
				") is already accomodated by ", descriptorTypeToString(b.descriptorType));
		}
		else
			return INVALID_UINT32;
	}
	return suggestedBinding;
}

uint32_t DescriptorSetBindingManager::getBindingCount() const
{
	return data_count(m_extbindings);
}

uint32_t DescriptorSetBindingManager::getDescriptorCount () const
{
    uint32_t descriptorCount = 0;
    for (add_cref<ExtBinding> b : m_extbindings)
        descriptorCount = descriptorCount + b.descriptorCount;
    return descriptorCount;
}

uint32_t DescriptorSetBindingManager::addBinding_ (
    uint32_t suggestedBinding, std::type_index index,
    add_cref<std::vector<ZBuffer>> buffers, add_cref<std::vector<ZBufferView>> bviews,
	add_cref<std::vector<ZImageView>> iviews, add_cref<std::vector<ZSampler>> samplers,
	VkDescriptorType type, bool isNull, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags,
	VkImageLayout imageLayout, std::initializer_list<VkDescriptorType> mutableTypes,
    uint32_t descriptorCount, uint32_t stride, bool isArray)
{
	if (VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT == type)
	{
		stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	}

	VkDescriptorSetLayoutBindingAndType b{};
	const uint32_t binding = nextBinding(suggestedBinding, true);
	b.binding				= binding;
	b.descriptorCount		= descriptorCount;
	b.descriptorType		= type;
	b.pImmutableSamplers	= nullptr;
	b.stageFlags			= stageFlags;
	b.index					= index;
	b.isNull				= isNull;
	b.imageLayout			= imageLayout;
	b.bindingFlags			= bindingFlags;
    b.isArray               = isArray;

	if (VK_DESCRIPTOR_TYPE_MUTABLE_EXT == type)
	{
		ASSERTMSG(mutableTypes.size(),
			"If VK_DESCRIPTOR_TYPE_MUTABLE_EXT then mutableTypes must not be empty");
		vector_from_initializer_unique_list(mutableTypes, b.mutableTypes);

		if (descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, mutableTypes)
			|| descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, mutableTypes))
		{
			b.resourceCount = 1;
			b.mutableBufferIndex = data_count(m_buffers);
			m_buffers.resize(m_buffers.size() + 1);
		}
		if (descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, mutableTypes)
			|| descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, mutableTypes))
		{
			b.resourceCount = 1;
			b.mutableTexelIndex = data_count(m_buffers);
			m_bufferViews.resize(m_bufferViews.size() + 1);
		}
		if (descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, mutableTypes)
			|| descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mutableTypes)
			|| descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, mutableTypes))
		{
			b.resourceCount = 1;
			b.mutableImageIndex = data_count(m_imageViews);
			m_imageViews.resize(m_imageViews.size() + 1);
		}
		if (descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, mutableTypes)
			|| descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, mutableTypes))
		{
			ASSERTFALSE("Mutable descriptors for COMPINED_IMAGE_SAMPLER and SAMPLE not implemented");
		}
	}
	else
	{
		if (descriptorTypeOnList(type, { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER }))
		{
			b.stride = stride;
			const auto resCount = data_count(buffers);
			b.resourceIndex = data_count(m_buffers);
			if (b.stride) {
				ASSERTMSG(resCount == 1, descriptorTypeToString(type),
					": If stride is ", b.stride, " then resCount (", resCount, ") must be 1");
				b.resourceCount = 1u;
			}
			else b.resourceCount = resCount;
			m_buffers.insert(m_buffers.end(), buffers.begin(), buffers.end());
		}
		if (descriptorTypeOnList(type, { VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER }))
		{
			b.resourceCount = data_count(bviews);
			b.resourceIndex = data_count(m_bufferViews);
			m_bufferViews.insert(m_bufferViews.end(), bviews.begin(), bviews.end());
		}
		if (descriptorTypeOnList(type,
			{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT }))
		{
			b.resourceCount = data_count(iviews);
			b.resourceIndex = data_count(m_imageViews);
			m_imageViews.insert(m_imageViews.end(), iviews.begin(), iviews.end());
		}
		if (VK_DESCRIPTOR_TYPE_SAMPLER == type)
		{
			b.resourceCount = data_count(samplers);
			b.resourceIndex = data_count(m_samplers);
			m_samplers.insert(m_samplers.end(), samplers.begin(), samplers.end());
		}
		if (VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER == type)
		{
			b.resourceCount = data_count(iviews);
			b.resourceIndex = data_count(m_imageViews);
			const uint32_t samplerCount = data_count(samplers);
			const uint32_t samplerIndex = data_count(m_samplers);
			b.resourceCount = b.resourceCount | (samplerCount << 16);
			b.resourceIndex = b.resourceIndex | (samplerIndex << 16);
			m_imageViews.insert(m_imageViews.end(), iviews.begin(), iviews.end());
			m_samplers.insert(m_samplers.end(), samplers.begin(), samplers.end());
		}
	}

	m_extbindings.emplace_back(b);
	return binding;
}

uint32_t DescriptorSetBindingManager::addBinding (
	ZBuffer buffer, VkDescriptorType type,
	VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	return addBinding(INVALID_UINT32, buffer, type, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (
	uint32_t suggestedBinding, ZBuffer buffer, VkDescriptorType type,
	VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(descriptorTypeOnList(type, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER }),
		"Invalid descriptor type ", descriptorTypeToString(type));
	ASSERTMSG(buffer.has_handle(), "Buffer must have a handle");
	auto index = std::type_index(typeid(typename add_extent<ZBuffer>::type));
    return addBinding_(suggestedBinding, index, {buffer},
                       {/*bufferViews*/}, {/*view*/}, {/*sampler*/},
						type, false, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (
    ZBufferView view, VkDescriptorType type,
    VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
    return addBinding(INVALID_UINT32, view, type, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (
    uint32_t suggestedBinding, ZBufferView view, VkDescriptorType type,
    VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(descriptorTypeOnList(type,
		{ VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER }),
		"Invalid descriptor type ", descriptorTypeToString(type));
	ASSERTMSG(view.has_handle(), "BufferView must have a handle");
    auto index = std::type_index(typeid(typename add_extent<ZBufferView>::type));
    return addBinding_(suggestedBinding, index, {/*buffers*/},
                       {view}, {/*view*/}, {/*sampler*/},
                       type, false, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addArrayBinding(
	add_cref<std::vector<ZBuffer>> buffers, VkDescriptorType type,
	VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	return addArrayBinding(INVALID_UINT32, buffers, type, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addArrayBinding (
	uint32_t suggestedBinding, add_cref<std::vector<ZBuffer>> buffers,
	VkDescriptorType type, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(descriptorTypeOnList(type, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER }),
		"Invalid descriptor type ", descriptorTypeToString(type));
    const uint32_t elemCount = data_count(buffers);
    ASSERTMSG(elemCount != 0u, "Buffers must not be empty");
    std::for_each(buffers.begin(), buffers.end(), [](auto buffer) {
        ASSERTMSG(buffer.has_handle(), "All buffers must have a handle"); });
    const uint32_t stride = 0u;
    auto index = std::type_index(typeid(typename add_extent<ZBuffer>::type));
    return addBinding_ (suggestedBinding, index, buffers, {/*bufferViews*/}, {/*view*/ }, {/*sampler*/ },
                       type, false, stageFlags, bindingFlags, VK_IMAGE_LAYOUT_UNDEFINED,
                       {/*mutableTypes*/},	elemCount, stride, true);
}

uint32_t DescriptorSetBindingManager::addArrayBinding(
	add_cref<std::vector<ZImageView>> views, VkDescriptorType type,
	VkImageLayout layout, VkShaderStageFlags stages, VkDescriptorBindingFlags bindingFlags)
{
	return addArrayBinding(INVALID_UINT32, views, type, layout, stages, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addArrayBinding(
	uint32_t suggestedBinding, add_cref<std::vector<ZImageView>> views, VkDescriptorType type,
	VkImageLayout layout, VkShaderStageFlags stages, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(views.size(), "View list must not be empty");
	ASSERTMSG(descriptorTypeOnList(type, {
		VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
		VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
		VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT }),
		"Invalid descriptor type ", descriptorTypeToString(type));
	auto index = std::type_index(typeid(typename add_extent<ZImageView>::type));
	return addBinding_(suggestedBinding, index, {/*buffer*/ }, {/*bufferViews*/ }, views, {/*sampler*/ },
		type, false, stages, bindingFlags, layout, {}, data_count(views), 0, true);
}

void DescriptorSetBindingManager::changeImageBindingLayout(
	uint32_t binding, ZCommandBuffer cmd, VkImageLayout targetLayout)
{
	add_cref<ExtBinding> b = verifyGetExtBinding(binding);
	ASSERTMSG(descriptorTypeOnList(
		b.descriptorType, {
		VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
		VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
		VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT }),
		"type ", descriptorTypeToString(b.descriptorType));
	std::vector<ZImageMemoryBarrier> barriers;
	barriers.reserve(b.descriptorCount);
	for (uint32_t i = 0; i < b.descriptorCount; ++i)
		barriers.emplace_back(m_imageViews[b.resourceIndex + i].getParam<ZImage>(),
			VK_ACCESS_NONE, VK_ACCESS_NONE, targetLayout);
	commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
									VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, barriers);
}

uint32_t DescriptorSetBindingManager::addArrayBinding (
    add_cref<std::vector<ZBufferView>> bufferViews, VkDescriptorType type,
    VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(descriptorTypeOnList(type,
		{ VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER }),
		"Invalid descriptor type ", descriptorTypeToString(type));
    const uint32_t elemCount = data_count(bufferViews);
    ASSERTMSG(elemCount != 0u, "Buffers must not be empty");
    std::for_each(bufferViews.begin(), bufferViews.end(), [](auto buffer) {
        ASSERTMSG(buffer.has_handle(), "All buffers must have a handle"); });
    const uint32_t stride = 0u;
    const bool isNull = false;
    const bool isArray = true;
    auto index = std::type_index(typeid(typename add_extent<ZBuffer>::type));
    return addBinding_ (INVALID_UINT32, index, {/*buffers*/}, {bufferViews}, {/*view*/ }, {/*sampler*/ },
                       type, isNull, stageFlags, bindingFlags, VK_IMAGE_LAYOUT_UNDEFINED,
                       {/*mutableTypes*/},	elemCount, stride, isArray);
}

uint32_t DescriptorSetBindingManager::addArrayBinding(
	ZBuffer buffer, VkDescriptorType type, uint32_t elemCount, uint32_t stride,
	VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	return addArrayBinding(INVALID_UINT32, buffer, type,
							elemCount, stride, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addArrayBinding(
	uint32_t suggestedBinding, ZBuffer buffer, VkDescriptorType type,
	uint32_t elemCount, uint32_t stride, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
    ASSERTMSG(descriptorTypeOnList(type, { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER }),
              descriptorTypeToString(type), " not supported in ", __func__, "()");
    const auto minBufferOffsetAlignment = type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
        ? deviceGetPhysicalLimits(buffer.getParam<ZDevice>()).minStorageBufferOffsetAlignment
        : deviceGetPhysicalLimits(buffer.getParam<ZDevice>()).minUniformBufferOffsetAlignment;

    ASSERTMSG(elemCount, "elemCount must be greater thn 0");
	ASSERTMSG(buffer.has_handle(), "Buffer must have a handle");

    const VkDeviceSize bufferSize = bufferGetSize(buffer);
    if (stride == 0u) { stride = uint32_t(bufferSize / elemCount); }

    ASSERTMSG(stride && ((stride % minBufferOffsetAlignment) == 0u),
		"Stride (", stride, ") is not multiplication of "
        "minStorageBufferOffsetAlignment (", minBufferOffsetAlignment, ")");

	const VkDeviceSize requiredSize = elemCount * stride;
	ASSERTMSG(bufferSize >= requiredSize, "Insufficient buffer memory: "
		"bufferSize (", bufferSize, ") < elemCount(", elemCount, ") * stride (", stride, ") "
		" = ", requiredSize);

	auto index = std::type_index(typeid(typename add_extent<ZBuffer>::type));
    return addBinding_ (suggestedBinding, index, {buffer}, {/*bufferViews*/}, {/*view*/ }, {/*sampler*/ },
                        type, false, stageFlags, bindingFlags, VK_IMAGE_LAYOUT_UNDEFINED,
                        {/*mutableTypes*/},	elemCount, stride, true);
}

uint32_t DescriptorSetBindingManager::addBinding (
	ZImageView view, VkDescriptorType type,
	VkImageLayout imageLayout, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	return addBinding(INVALID_UINT32, view, type, imageLayout, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (
	uint32_t suggestedBinding, ZImageView view, VkDescriptorType type,
	VkImageLayout imageLayout, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(view.has_handle(), "View must have a handle");
	ASSERTMSG(descriptorTypeOnList(type, {
		VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
		VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
		VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT }),
		"Invalid descriptor type ", descriptorTypeToString(type));
	auto index = std::type_index(typeid(typename add_extent<ZImageView>::type));
	return addBinding_(suggestedBinding, index, {/*buffer*/ }, {/*bufferViews*/ }, { view }, {/*sampler*/ },
						type, false, stageFlags, bindingFlags, imageLayout);
}

uint32_t DescriptorSetBindingManager::addBinding (
	ZSampler sampler, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	return addBinding(INVALID_UINT32, sampler, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (uint32_t suggestedBinding,
	ZSampler sampler, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(sampler.has_handle(), "Sampler must have a handle");
	auto index = std::type_index(typeid(typename add_extent<ZSampler>::type));
	return addBinding_(suggestedBinding, index,
						{/*buffer*/ }, {/*bufferViews*/ }, {/*view*/ }, { sampler },
						VK_DESCRIPTOR_TYPE_SAMPLER, false, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (
	ZImageView view, ZSampler sampler, VkDescriptorType type,
	VkImageLayout imageLayout, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	return addBinding(INVALID_UINT32, view, sampler, type, imageLayout, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (
	uint32_t suggestedBinding, ZImageView view, ZSampler sampler, VkDescriptorType type,
	VkImageLayout imageLayout, VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	ASSERTMSG(descriptorTypeOnList(type, {
		VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,
		VK_DESCRIPTOR_TYPE_SAMPLER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER }),
		"Invalid descriptor type ", descriptorTypeToString(type));
	ASSERTMSG(type != VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER || (view.has_handle() && sampler.has_handle()),
		"Both view and sampler must have a handle");
	ASSERTMSG(type != VK_DESCRIPTOR_TYPE_SAMPLER || view.has_handle(), "View must have a handle");
	ASSERTMSG(false == descriptorTypeOnList(type, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
		VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT }) || view.has_handle(),
		"View must have a handle");

	auto index = std::type_index(typeid(typename add_extent<std::pair<ZImageView, ZSampler>>::type));
	return addBinding_(suggestedBinding, index,
						{/*buffer*/ }, {/*bufferViews*/ }, { view }, { sampler },
						type, false, stageFlags, bindingFlags, imageLayout);
}

uint32_t DescriptorSetBindingManager::addBinding (
	VkDescriptorType type, VkImageLayout imageLayout, VkShaderStageFlags stageFlags,
	std::initializer_list<VkDescriptorType> mutableTypes, VkDescriptorBindingFlags bindingFlags)
{
	return addBinding(INVALID_UINT32, type, imageLayout, stageFlags, mutableTypes, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (uint32_t suggestedBinding,
	VkDescriptorType type, VkImageLayout imageLayout, VkShaderStageFlags stageFlags,
	std::initializer_list<VkDescriptorType> mutableTypes, VkDescriptorBindingFlags bindingFlags)
{
	auto index = std::type_index(typeid(typename add_extent<VkDescriptorType>::type));
    return addBinding_(suggestedBinding, index, {/*buffer*/}, {/*bufferViews*/}, {/*view*/}, {/*sampler*/},
						type, false, stageFlags, bindingFlags, imageLayout, mutableTypes);
}

uint32_t DescriptorSetBindingManager::addBinding(
	std::nullptr_t nullValue, VkDescriptorType type,
	VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	return addBinding(INVALID_UINT32, nullValue, type, stageFlags, bindingFlags);
}

uint32_t DescriptorSetBindingManager::addBinding (
	uint32_t suggestedBinding, std::nullptr_t, VkDescriptorType type,
	VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
	auto index = std::type_index(typeid(typename add_extent<VkDescriptorType>::type));
    return addBinding_(suggestedBinding, index, {/*buffer*/}, {/*bufferViews*/}, {/*view*/}, {/*sampler*/},
						type, true, stageFlags, bindingFlags);
}

ZDescriptorSetLayout DescriptorSetBindingManager::getDescriptorSetLayout (ZPipelineLayout layout, uint32_t index)
{
	add_ref<std::vector<ZDescriptorSetLayout>> dsLayouts
			= layout.getParamRef<std::vector<ZDescriptorSetLayout>>();
	return dsLayouts[index];
}

ZDescriptorSetLayout DescriptorSetBindingManager::createDescriptorSetLayout (
	bool								performUpdateDescriptorSet,
	VkDescriptorSetLayoutCreateFlags	layoutCreateFlags,
	VkDescriptorPoolCreateFlags			poolCreateFlags)
{
	add_cref<ZDeviceInterface>					di					= device.getInterface();
	VkAllocationCallbacksPtr					callbacks			= device.getParam<VkAllocationCallbacksPtr>();
	ZDescriptorPool								descriptorPool		(VK_NULL_HANDLE, device, callbacks);
	ZDescriptorSetLayout						descriptorSetLayout	(VK_NULL_HANDLE, device, callbacks, layoutCreateFlags, ZDescriptorSet(), getIdentifier());
	std::vector<VkDescriptorSetLayoutBinding>	bindings			(m_extbindings.size());
	const bool									descriptorBuffer	= layoutCreateFlags & VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT;
	std::vector<VkDescriptorBindingFlags>		bindingsFlags		(m_extbindings.size());

	std::vector<VkMutableDescriptorTypeListEXT> mutableBindingLists	(m_extbindings.size());
	uint32_t									mutableBindingCount	= 0u;

	if (descriptorBuffer)
	{
		for (auto begin = m_extbindings.begin(), b = begin; b != m_extbindings.end(); ++b)
		{
			const auto ii = make_unsigned(std::distance(begin, b));
			bindings[ii] = *b;
			bindingsFlags[ii] = b->bindingFlags;
		}
	}
	else
	// build descriptor pool
	{
		std::vector<VkDescriptorPoolSize>		poolSizes;
		std::map<VkDescriptorType, uint32_t>	typesNsizes;

		for (uint32_t ii = 0u; ii < data_count(m_extbindings); ++ii)
		{
			add_cref<ExtBinding> b = m_extbindings[ii];
			typesNsizes[b.descriptorType] += b.descriptorCount;
			bindings[ii] = b;
			bindingsFlags[ii] = b.bindingFlags;

			mutableBindingCount += (b.descriptorType == VK_DESCRIPTOR_TYPE_MUTABLE_EXT);
			mutableBindingLists[ii].descriptorTypeCount = data_count(b.mutableTypes);
			mutableBindingLists[ii].pDescriptorTypes = data_or_null(b.mutableTypes);
		}

		for (const auto& typeNsize : typesNsizes)
			poolSizes.push_back({ typeNsize.first, typeNsize.second });

		VkDescriptorPoolCreateInfo		poolCreateInfo = makeVkStruct();
		poolCreateInfo.flags = poolCreateFlags;
		poolCreateInfo.maxSets = 1u;
		poolCreateInfo.poolSizeCount = data_count(poolSizes);
		poolCreateInfo.pPoolSizes = data_or_null(poolSizes);
		VKASSERTMSG(VTF_CALL_CHECK(di.vkCreateDescriptorPool,
						*device, &poolCreateInfo, callbacks, descriptorPool.setter()),
						"Unable to create descriptor pool");
	}

	void_ptr descriptorSetLayoutPNext = nullptr;
	add_ptr<void_ptr> pDescriptorSetLayoutPNext = &descriptorSetLayoutPNext;

	const bool anyNonZeroBindingFlag = std::any_of(bindingsFlags.begin(), bindingsFlags.end(),
										[](add_cref<VkDescriptorBindingFlags> bindingFlag) { return bindingFlag != 0u; });
	VkDescriptorSetLayoutBindingFlagsCreateInfo bindingFlagsCI = makeVkStruct();
	if (anyNonZeroBindingFlag)
	{
		bindingFlagsCI.bindingCount = data_count(m_extbindings);
		bindingFlagsCI.pBindingFlags = bindingsFlags.data();
		bindingFlagsCI.pNext = *pDescriptorSetLayoutPNext;
		*pDescriptorSetLayoutPNext = &bindingFlagsCI;
	}

	VkMutableDescriptorTypeCreateInfoEXT mutableTypesCI = makeVkStruct();
	if (mutableBindingCount)
	{
		mutableTypesCI.pMutableDescriptorTypeLists = data_or_null(mutableBindingLists);
		mutableTypesCI.mutableDescriptorTypeListCount = data_count(mutableBindingLists);
		mutableTypesCI.pNext = *pDescriptorSetLayoutPNext;
		*pDescriptorSetLayoutPNext = &mutableTypesCI;
	}

	VkDescriptorSetLayoutCreateInfo		setLayoutCreateInfo = makeVkStruct(*pDescriptorSetLayoutPNext);
	setLayoutCreateInfo.flags			= layoutCreateFlags;
	setLayoutCreateInfo.bindingCount	= data_count(bindings);
	setLayoutCreateInfo.pBindings		= data_or_null(bindings);
	VKASSERTMSG(VTF_CALL_CHECK(di.vkCreateDescriptorSetLayout,
				*device, &setLayoutCreateInfo, callbacks, descriptorSetLayout.setter()),
				"Failed to create descriptor set layout");

	if (false == descriptorBuffer)
	{
		void_ptr allocNext = nullptr;
		std::vector<uint32_t> descriptorCounts(data_count(m_extbindings));
		VkDescriptorSetVariableDescriptorCountAllocateInfo variableInfo{};
		if (anyNonZeroBindingFlag)
		{
			variableInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_VARIABLE_DESCRIPTOR_COUNT_ALLOCATE_INFO;
			variableInfo.pDescriptorCounts = descriptorCounts.data();
			variableInfo.descriptorSetCount = 1u;
			allocNext = &variableInfo;
			// VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT
			for (uint32_t ii = 0u; ii < data_count(m_extbindings); ++ii)
			{
				add_cref<ExtBinding> b = m_extbindings[ii];
				descriptorCounts[ii] = b.descriptorCount;
			}
		}

		ZDescriptorSet					descriptorSet(VK_NULL_HANDLE, device, descriptorPool);
		VkDescriptorSetAllocateInfo		allocInfo = makeVkStruct(allocNext);
		allocInfo.descriptorPool		= *descriptorPool;
		allocInfo.descriptorSetCount	= 1u;
		allocInfo.pSetLayouts			= descriptorSetLayout.ptr();
		VKASSERTMSG(VTF_CALL_CHECK(di.vkAllocateDescriptorSets,
					*device, &allocInfo, descriptorSet.setter()),
					"Failed to allocate descriptor set");

		if (performUpdateDescriptorSet)
		{
			updateDescriptorSet(descriptorSet);
		}

		descriptorSetLayout.setParam<ZDescriptorSet>(descriptorSet);
	}

	return descriptorSetLayout;
}

void DescriptorSetBindingManager::updateDescriptorSet (
    ZDescriptorSet ds, uint32_t binding, ZBuffer buffer,
    std::optional<VkDescriptorType> mutableVariant)
{
    std::vector<ZBuffer> buffers { buffer };
    updateDescriptorSet(ds, binding, span::make_span(buffers), mutableVariant);
}

void DescriptorSetBindingManager::updateDescriptorSet (
    ZDescriptorSet ds, uint32_t binding,
    const span::span<ZBuffer> buffers,
	std::optional<VkDescriptorType> mutableVariant)
{
    if (buffers.empty()) return;

	add_ref<ExtBinding> b = verifyGetExtBinding(binding);
	VkDescriptorType thisDescriptorType = b.descriptorType;
    if (VK_DESCRIPTOR_TYPE_MUTABLE_EXT == b.descriptorType)
    {
        ASSERTMSG(buffers.size() == 1u,
            __func__, "() for more (", buffers.size(), ") than one MUTABLE_EXT "
                  "descriptors (buffers) not implemented yet.");
        ASSERTMSG(descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, b.mutableTypes)
            || descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, b.mutableTypes), "???");
		ASSERTMSG(mutableVariant, "For VK_DESCRIPTOR_TYPE_MUTABLE_EXT mutableVariant must not be empty");
		thisDescriptorType = *mutableVariant;
		b.mutableType = thisDescriptorType;
    }
    else
    {
        ASSERTMSG(descriptorTypeOnList(
            b.descriptorType, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER }),
                  "Cannot update ", descriptorTypeToString(b.descriptorType),
                  " with ZBuffer at binding ", binding);
    }

	std::vector<VkDescriptorBufferInfo>	bufferInfos(b.descriptorCount);

	VkWriteDescriptorSet	writeParams = makeVkStruct();
	writeParams.dstSet			= *ds;
	writeParams.dstBinding		= b.binding;
	writeParams.dstArrayElement	= 0u;
	writeParams.descriptorCount = b.descriptorCount;
	writeParams.descriptorType	= thisDescriptorType;
	writeParams.pBufferInfo		= bufferInfos.data();

    if (b.stride)
    {
        ASSERTMSG(buffers.size() > 0u, "Missing buffer at binding ", binding);

        const VkDeviceSize arrayElementSize = b.stride;

        for (uint32_t arrayElement = 0u; arrayElement < b.descriptorCount; ++arrayElement)
        {
            bufferInfos[arrayElement].buffer = b.isNull ? VK_NULL_HANDLE : *buffers[0];
            bufferInfos[arrayElement].offset = b.isNull ? 0u : (arrayElement * arrayElementSize);
            bufferInfos[arrayElement].range  = b.isNull ? 0u : arrayElementSize;
            if (b.descriptorCount > 1u && arrayElement == (b.descriptorCount - 1u) && (false == b.isNull))
            {
                bufferInfos[arrayElement].range += (bufferGetSize(buffers[0]) % b.stride);
            }
        }
    }
    else
    {
        ASSERTMSG(buffers.size() == b.descriptorCount,
                  "Buffer count ", buffers.size(),
                  " must match descriptorCount ", b.descriptorCount, " at binding ", binding);

        for (uint32_t arrayElement = 0u; arrayElement < b.descriptorCount; ++arrayElement)
        {
            bufferInfos[arrayElement].buffer = b.isNull ? VK_NULL_HANDLE : *buffers[arrayElement];
            bufferInfos[arrayElement].offset = 0u;
            bufferInfos[arrayElement].range  = VK_WHOLE_SIZE;

			if (VK_DESCRIPTOR_TYPE_MUTABLE_EXT == b.descriptorType)
			{
				m_buffers[b.mutableBufferIndex + arrayElement] = buffers[arrayElement];
			}
        }
    }

	add_cref<ZDeviceInterface> di = device.getInterface();
	VTF_CALL_CHECK(di.vkUpdateDescriptorSets,
		*device,
		1u,				// descriptorWriteCount
		&writeParams,	// pDescriptorWrites
		0u,				// copyCount,
		nullptr			// copyParams
	);
}
void DescriptorSetBindingManager::updateDescriptorSet (
    ZDescriptorSet ds, uint32_t binding,
    const span::span<ZBufferView> views,
    std::optional<VkDescriptorType> mutableVariant)
{
    if (views.empty()) return;

    add_ref<ExtBinding> b = verifyGetExtBinding(binding);
	VkDescriptorType thisDescriptorType = b.descriptorType;
    if (VK_DESCRIPTOR_TYPE_MUTABLE_EXT == b.descriptorType)
    {
        ASSERTMSG(descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, b.mutableTypes)
                      || descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, b.mutableTypes), "???");
		ASSERTMSG(mutableVariant, "For VK_DESCRIPTOR_TYPE_MUTABLE_EXT mutableVariant must not be empty");
		ASSERTMSG(views.size() == 1, "Mutable VkBufferViews ", views.count, " not supported");
		thisDescriptorType = *mutableVariant;
		b.mutableType = thisDescriptorType;
    }
    else
    {
        ASSERTMSG(descriptorTypeOnList(b.descriptorType,
                 { VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER }),
                  "Cannot update ", descriptorTypeToString(b.descriptorType),
                  " with ZBufferView at binding ", binding);
    }

	const auto viewCount = std::min((uint32_t)views.count, b.descriptorCount);
	std::vector<VkBufferView> texelBufferViews(viewCount);
	for (uint32_t arrayElement = 0u; arrayElement < viewCount; ++arrayElement)
	{
		ZBufferView view = views[arrayElement];
		texelBufferViews[arrayElement] = *view;
		if (VK_DESCRIPTOR_TYPE_MUTABLE_EXT == b.descriptorType)
		{
			m_bufferViews[b.mutableTexelIndex + arrayElement] = view;
		}
	}
	for (uint32_t arrayElement = 0u; arrayElement < viewCount; ++arrayElement)
	{
		for (uint32_t next = arrayElement + 1; next < viewCount; ++next)
			ASSERTMSG(texelBufferViews[arrayElement] != texelBufferViews[next],
				"Two array elements with the same value");
	}

	VkWriteDescriptorSet w = makeVkStruct();
	w.dstSet			= *ds;
	w.dstBinding		= b.binding;
	w.dstArrayElement	= 0;
	w.descriptorCount	= b.descriptorCount;
	w.descriptorType	= thisDescriptorType;
	w.pTexelBufferView	= texelBufferViews.data();

    add_cref<ZDeviceInterface> di = device.getInterface();
    VTF_CALL_CHECK(di.vkUpdateDescriptorSets,
                   *device,
                   1u,  // descriptorWriteCount
                   &w,       // pDescriptorWrites
                   0u,                  // copyCount,
                   nullptr              // copyParams
                   );
}

void DescriptorSetBindingManager::updateDescriptorSet (
	ZDescriptorSet ds, uint32_t binding,
	const span::span<ZImageView> views,
	VkImageLayout imageLayout, std::optional<VkDescriptorType> mutableVariant)
{
	UNREF(mutableVariant);
	if (views.empty()) return;

	add_ref<ExtBinding> b = verifyGetExtBinding(binding);
	VkDescriptorType thisDescriptorType = b.descriptorType;
	if (VK_DESCRIPTOR_TYPE_MUTABLE_EXT == b.descriptorType)
	{
		ASSERTMSG(mutableVariant, "For VK_DESCRIPTOR_TYPE_MUTABLE_EXT mutableVariant must not be empty");
		ASSERTMSG(descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, b.mutableTypes)
			|| descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, b.mutableTypes)
			|| descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, b.mutableTypes), "???");
		ASSERTMSG(views.size() == 1, "Mutable VkImageViews ", views.size(), " not supported");
		thisDescriptorType = *mutableVariant;
		b.mutableType = thisDescriptorType;
	}
	else
	{
		ASSERTMSG(descriptorTypeOnList(b.descriptorType, {
			VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
			VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
			VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT }), "???");
	}

	const auto viewCount = std::min((uint32_t)views.size(), b.descriptorCount);
	std::vector<VkDescriptorImageInfo>	imageInfos(viewCount);
	for (uint32_t arrayElement = 0; arrayElement < viewCount; ++arrayElement)
	{
		ZImageView view = views[arrayElement];
		add_ref<VkDescriptorImageInfo> imageInfo(imageInfos[arrayElement]);
		ASSERTMSG(false == b.isNull || view.has_handle(), 
			"View ", arrayElement, ", binding ", b.binding,
			" ", descriptorTypeToString(b.descriptorType), " must have a handle");
		imageInfo.imageLayout = (VK_IMAGE_LAYOUT_UNDEFINED == imageLayout)
			? b.imageLayout
			: (VK_IMAGE_LAYOUT_MAX_ENUM == imageLayout)
			? imageGetLayout(imageViewGetImage(view))
			: imageLayout;
		imageInfo.imageView = b.isNull ? VK_NULL_HANDLE : *view;
		imageInfo.sampler = VK_NULL_HANDLE;

		if (VK_DESCRIPTOR_TYPE_MUTABLE_EXT == b.descriptorType)
		{
			m_imageViews[b.mutableImageIndex + arrayElement] = view;
		}
	}

	VkWriteDescriptorSet	writeParams = makeVkStruct();
	writeParams.dstSet			= *ds;
	writeParams.dstBinding		= b.binding;
	writeParams.dstArrayElement	= 0u;
	writeParams.descriptorCount	= viewCount;
	writeParams.descriptorType	= thisDescriptorType;
	writeParams.pImageInfo		= imageInfos.data();

	add_cref<ZDeviceInterface> di = device.getInterface();
	VTF_CALL_CHECK(di.vkUpdateDescriptorSets,
						*device,
						1u,				// descriptorWriteCount
						&writeParams,	// pDescriptorWrites
						0u,				// copyCount,
						nullptr			// copyParams
					);
}
void DescriptorSetBindingManager::updateDescriptorSet (
	ZDescriptorSet ds, uint32_t binding, const span::span<ZSampler> samplers)
{
	add_ref<ExtBinding> b = verifyGetExtBinding(binding);
	ASSERTMSG(VK_DESCRIPTOR_TYPE_MUTABLE_EXT != b.binding
		? VK_DESCRIPTOR_TYPE_SAMPLER == b.descriptorType
		: descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_SAMPLER, b.mutableTypes), "???");

	const auto descriptorCount = std::min(b.descriptorCount, uint32_t(samplers.count));
	std::vector<VkDescriptorImageInfo> samplerInfos(descriptorCount);
	for (uint32_t arrayElement = 0; arrayElement < descriptorCount; ++arrayElement)
	{
		samplerInfos[arrayElement].imageLayout	= b.imageLayout;
		samplerInfos[arrayElement].sampler		= b.isNull ? VK_NULL_HANDLE : *samplers[arrayElement];
		samplerInfos[arrayElement].imageView		= VK_NULL_HANDLE;
	}

	VkWriteDescriptorSet	writeParams = makeVkStruct();
	writeParams.dstSet				= *ds;
	writeParams.dstBinding			= b.binding;
	writeParams.dstArrayElement		= 0u;
	writeParams.descriptorCount		= descriptorCount;
	writeParams.descriptorType		= b.descriptorType;
	writeParams.pImageInfo			= samplerInfos.data();

	add_cref<ZDeviceInterface> di = device.getInterface();
	VTF_CALL_CHECK(di.vkUpdateDescriptorSets,
							*device,
							1u,				// descriptorWriteCount
							&writeParams,	// pDescriptorWrites
							0u,				// copyCount,
							nullptr			// copyParams
							);
}
void DescriptorSetBindingManager::updateDescriptorSet (
	ZDescriptorSet ds, uint32_t binding, ZImageView view,
	ZSampler sampler, VkImageLayout imageLayout)
{
	add_ref<ExtBinding> b = verifyGetExtBinding(binding);
	ASSERTMSG(VK_DESCRIPTOR_TYPE_MUTABLE_EXT != b.binding
		? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER == b.descriptorType
		: descriptorTypeOnVector(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, b.mutableTypes), "???");
	ASSERTMSG(view.has_handle() && sampler.has_handle(), "View and Sampler must have a handle");

	VkDescriptorImageInfo	imageInfo{};
	imageInfo.imageLayout	= (VK_IMAGE_LAYOUT_UNDEFINED == imageLayout)
								? b.imageLayout
								: (VK_IMAGE_LAYOUT_MAX_ENUM == imageLayout)
									? imageGetLayout(imageViewGetImage(view))
									: imageLayout;
	imageInfo.imageView = b.isNull ? VK_NULL_HANDLE : *view;
	imageInfo.sampler	= b.isNull ? VK_NULL_HANDLE : *sampler;

	VkWriteDescriptorSet	writeParams = makeVkStruct();
	writeParams.dstSet				= *ds;
	writeParams.dstBinding			= b.binding;
	writeParams.dstArrayElement		= 0u;
	writeParams.descriptorCount		= 1u;
	writeParams.descriptorType		= b.descriptorType;
	writeParams.pImageInfo			= &imageInfo;

	add_cref<ZDeviceInterface> di = device.getInterface();
	VTF_CALL_CHECK(di.vkUpdateDescriptorSets,
							*device,
							1u,				// descriptorWriteCount
							&writeParams,	// pDescriptorWrites
							0u,				// copyCount,
							nullptr			// copyParams
							);
}
bool DescriptorSetBindingManager::isDescryptorTypeSupported(VkDescriptorType type) const
{
	switch (type)
	{
	case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
	case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
	case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
	case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
	case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
	case VK_DESCRIPTOR_TYPE_SAMPLER:
	case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
	case VK_DESCRIPTOR_TYPE_MUTABLE_EXT:
		return true;
	default:
		return false;
	}
}
void DescriptorSetBindingManager::updateDescriptorSet (ZDescriptorSet descriptorSet)
{
	for (add_cref<ExtBinding> b : m_extbindings)
	{
		if (b.descriptorType == VK_DESCRIPTOR_TYPE_MUTABLE_EXT) continue;

		switch (b.descriptorType)
		{
		case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
		case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
		case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
			updateDescriptorSet(descriptorSet, b.binding,
								span::make_span(m_imageViews, b.resourceIndex, b.resourceCount),
								b.imageLayout);
			break;
		case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
		case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
            updateDescriptorSet(descriptorSet, b.binding,
                                span::make_span(m_buffers, b.resourceIndex, b.resourceCount));
			break;
        case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
        case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
            updateDescriptorSet(descriptorSet, b.binding,
                                span::make_span(m_bufferViews, b.resourceIndex, b.resourceCount));
            break;
		case VK_DESCRIPTOR_TYPE_SAMPLER:
			updateDescriptorSet(descriptorSet, b.binding,
				span::make_span(m_samplers, b.resourceIndex, b.resourceCount));
			break;
		case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
			{
				const uint32_t viewIndex = b.resourceIndex & 0xFFFF;
				const uint32_t sampIndex = b.resourceIndex >> 16;
				updateDescriptorSet(descriptorSet, b.binding,
					m_imageViews[viewIndex], m_samplers[sampIndex], b.imageLayout);
			}
			break;
		default:
			ASSERTMSG(isDescryptorTypeSupported(b.descriptorType),
                      "Unsupported descryptor type: ", descriptorTypeToString(b.descriptorType));
		}
	}
}
void assertPushConstantSizeMax (ZDevice dev, const uint32_t size)
{
	const uint32_t maxPushConstantsSize = deviceGetPhysicalLimits(dev).maxPushConstantsSize;
	ASSERTMSG(size < maxPushConstantsSize, "Push constant size exceeds device limits");
}
ZPipelineLayout DescriptorSetBindingManager::createPipelineLayout ()
{
	return createPipelineLayout_(ZPushConstants(), {});
}
ZPipelineLayout	DescriptorSetBindingManager::createPipelineLayout (add_cref<ZPushConstants> pushConstants)
{
	return createPipelineLayout_(pushConstants, {});
}
ZPipelineLayout DescriptorSetBindingManager::createPipelineLayout (
	std::initializer_list<ZDescriptorSetLayout>	dsLayouts,
	add_cref<ZPushConstants>					pushConstants)
{
	return createPipelineLayout_(pushConstants, dsLayouts);
}
ZPipelineLayout DescriptorSetBindingManager::createPipelineLayout_ (add_cref<ZPushConstants> pushConstants,
													  std::initializer_list<ZDescriptorSetLayout> dsLayouts)
{
	assertPushConstantSizeMax(device, pushConstants.size());

	const VkPipelineLayoutCreateFlags flags		(0);
	VkAllocationCallbacksPtr	callbacks		= device.getParam<VkAllocationCallbacksPtr>();
	ZPipelineLayout				pipelineLayout	(VK_NULL_HANDLE, device, callbacks,
												 flags,
												 std::vector<ZDescriptorSetLayout>(dsLayouts.size()),
												 pushConstants.ranges(),
												 pushConstants.types(), false);

	add_ref<std::vector<ZDescriptorSetLayout>>	zLayouts	= pipelineLayout.getParamRef<std::vector<ZDescriptorSetLayout>>();
	std::vector<VkDescriptorSetLayout>			vkLayouts	(dsLayouts.size());
	bool							enableDescriptorBuffer	= false;

	for (auto i = dsLayouts.begin(); i != dsLayouts.end(); ++i)
	{
		const auto j = make_unsigned(std::distance(dsLayouts.begin(), i));
		const bool descriptorBufferEnabled =
			(i->getParam<VkDescriptorSetLayoutCreateFlags>() & VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT);
		if (enableDescriptorBuffer)
		{
			ASSERTMSG(descriptorBufferEnabled, "All descriptor set layouts must have VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT flag");
		}
		else if (descriptorBufferEnabled)
		{
			enableDescriptorBuffer = true;
		}
		zLayouts[j] = *i;
		vkLayouts[j] = **i;
	}

	add_cref<std::vector<VkPushConstantRange>> ranges =
		pipelineLayout.getParamRef<std::vector<VkPushConstantRange>>();

	VkPipelineLayoutCreateInfo pipelineLayoutInfo = makeVkStruct();
	pipelineLayoutInfo.flags					= flags;
	pipelineLayoutInfo.setLayoutCount			= data_count(vkLayouts);
	pipelineLayoutInfo.pSetLayouts				= data_or_null(vkLayouts);
	pipelineLayoutInfo.pushConstantRangeCount	= data_count(ranges);
	pipelineLayoutInfo.pPushConstantRanges		= data_or_null(ranges);

	add_cref<ZDeviceInterface> di = device.getInterface();
	VKASSERTMSG(VTF_CALL_CHECK(di.vkCreatePipelineLayout,
									*device, &pipelineLayoutInfo, callbacks, pipelineLayout.setter()),
									"failed to create pipeline layout!");

	pipelineLayout.getParamRef<bool>() = enableDescriptorBuffer;

	return pipelineLayout;
}
ZDescriptorSet DescriptorSetBindingManager::getDescriptorSet (ZDescriptorSetLayout layout)
{
	ZDescriptorSet ds = layout.getParam<ZDescriptorSet>();
	ASSERTION(ds.has_handle());
	return ds;
}
DescriptorSetBindingManager::ExtBinding& DescriptorSetBindingManager::verifyGetExtBinding (uint32_t binding)
{
	auto ptr = std::find_if(m_extbindings.begin(), m_extbindings.end(), [&](const auto& b) { return b.binding == binding; });
	ASSERTMSG(ptr != m_extbindings.end(), "Binding ", binding, " not found");
	return *ptr;
}
const DescriptorSetBindingManager::ExtBinding& DescriptorSetBindingManager::verifyGetExtBinding (uint32_t binding) const
{
	auto ptr = std::find_if(m_extbindings.begin(), m_extbindings.end(), [&](const auto& b){ return b.binding == binding; });
	ASSERTMSG(ptr != m_extbindings.end(), "Binding ", binding, " not found");
	return *ptr;
}
const DescriptorSetBindingManager::ExtBinding& DescriptorSetBindingManager::verifyGetExtBinding (std::type_index index, uint32_t binding) const
{
	const collection_element_t<decltype(m_extbindings)>& b = verifyGetExtBinding(binding);
    ASSERTMSG(b.index == index, "Mismatch binding ", descriptorTypeToString(b.descriptorType), ':', binding,
              ", expected ", b.index.name(), ", got ", index.name());
	return b;
}
uint32_t DescriptorSetBindingManager::getBindingArrayElementCount (uint32_t binding) const
{
	add_cref<ExtBinding> b = verifyGetExtBinding(binding);
	return b.descriptorCount;
}
uint32_t DescriptorSetBindingManager::getBindingElementCount (uint32_t binding, uint32_t arrayElement) const // TODO
{
    // TODO: Handle arrayElement for buffer array is missing.
    UNREF(arrayElement);
	add_cref<ExtBinding> b = verifyGetExtBinding(binding);
    const bool isBuffer = descriptorTypeOnList(b.descriptorType,
                            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER });
    const bool isTexel= descriptorTypeOnList(b.descriptorType,
                            { VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER });

    if (isBuffer)
	{
        ZBuffer buffer = m_buffers[b.resourceIndex];
        std::size_t elementSize = buffer.getParam<type_index_with_default>().typeSize();
        if (0u == elementSize)
        {
            const VkFormat format = buffer.getParam<VkFormat>();
            ASSERTMSG(VK_FORMAT_UNDEFINED != format, "Unknown buffer format");
            elementSize = formatGetInfo(format).pixelByteSize;
        }
		const VkDeviceSize size = bufferGetSize(buffer);
        return uint32_t(size / elementSize);
	}
    else if (isTexel)
    {
        ZBufferView view = m_bufferViews[b.resourceIndex];
        ZBuffer buff = view.getParam<ZBuffer>();
        const VkFormat viewFormat = view.getParamRef<VkBufferViewCreateInfo>().format;
        const VkFormat buffFormat = buff.getParam<VkFormat>();
        ASSERTMSG(viewFormat == buffFormat, "Different data format: ",
                  formatGetString(viewFormat), " and ", formatGetString(buffFormat));
        const auto viewSize = view.getParamRef<VkBufferViewCreateInfo>().range;
        const auto pixelSize = formatGetInfo(viewFormat).pixelByteSize;
        return (uint32_t)(viewSize / pixelSize);
    }
	ASSERTFALSE("Unsupported descryptor type: ",
                descriptorTypeToString(b.descriptorType));
	return 0u;
}

extern VkDeviceSize bufferWriteData(
	ZBuffer buffer, add_cptr<uint8_t> src, add_cref<VkBufferCopy> copy, bool flush = true);
const DescriptorSetBindingManager::BindingRW DescriptorSetBindingManager::BindingRW::Default;

VkDeviceSize DescriptorSetBindingManager::writeResource_ (
	uint32_t binding, ZImageView view,
	std::type_index /*dataIndex*/, std::type_index resIndex,
	add_cptr<uint8_t> data, size_t elemCount, size_t elemSize, add_cref<BindingRW> rwInfo) const
{
	auto indexI = std::type_index(typeid(typename add_extent<ZImageView>::type));
	auto indexS = std::type_index(typeid(typename add_extent<std::pair<ZImageView, ZSampler>>::type));
	ASSERTMSG(resIndex == indexI || resIndex == indexS,
		"Provided resource is not an image view nor combined image sampler");

	add_cref<ExtBinding> b = verifyGetExtBinding(binding);

	ZImage image = imageViewGetImage(view);
	add_cref<VkImageCreateInfo> imageInfo = image.getParamRef<VkImageCreateInfo>();
	add_cref<VkImageViewCreateInfo> viewInfo = view.getParamRef<VkImageViewCreateInfo>();
	ASSERTMSG(imageInfo.imageType == VK_IMAGE_TYPE_2D, "Only VK_IMAGE_TYPE_2D images are supported");
	ASSERTMSG(rwInfo.viewLevel < viewInfo.subresourceRange.levelCount, rwInfo.viewLevel, " < ", viewInfo.subresourceRange.levelCount);
	ASSERTMSG(rwInfo.viewLayer < viewInfo.subresourceRange.layerCount, rwInfo.viewLayer, " < ", viewInfo.subresourceRange.layerCount);
	
	const VkImageLayout savedImageLayout = imageInfo.initialLayout == VK_IMAGE_LAYOUT_UNDEFINED
											? rwInfo.imageFinalLayout : imageInfo.initialLayout;

	const auto formatInfo = formatGetInfo(imageInfo.format);
	const uint32_t pixelSize = formatInfo.pixelByteSize;
	ASSERTMSG(pixelSize <= elemSize,
		"Incopatible type sizes: pixelSize = ", pixelSize, " and elemSize = ", elemSize);

	VkExtent2D mipExtent{};
	std::tie(mipExtent.width, mipExtent.height) = computeMipLevelWidthAndHeight(
								imageInfo.extent.width, imageInfo.extent.height,
								viewInfo.subresourceRange.baseMipLevel + rwInfo.viewLevel);

	if (!((rwInfo.dstElementIndex <= rwInfo.imageInclusiveXYelement)
		&& (rwInfo.dstElementIndex < (mipExtent.width * mipExtent.height))))
	{
		std::cout << "[WARNING] Read binding=" << binding
			<< " (" << descriptorTypeToString(b.descriptorType) << "), No criteria to read\n";
		return 0u;
	}

	const auto beginOffset = makeOffset3D(
        static_cast<decltype(VkOffset3D::x)>(rwInfo.dstElementIndex % mipExtent.width),
        static_cast<decltype(VkOffset3D::y)>(rwInfo.dstElementIndex / mipExtent.width));

	const uint32_t copyWidth = std::min(
        (rwInfo.imageInclusiveXYelement % mipExtent.width) + 1u - uint32_t(beginOffset.x),
        mipExtent.width - uint32_t(beginOffset.x));
	const uint32_t copyHeight = std::min(
        (rwInfo.imageInclusiveXYelement / mipExtent.width) + 1u - uint32_t(beginOffset.y),
        mipExtent.height - uint32_t(beginOffset.y));
	if (copyWidth == 0 || copyHeight == 0)
	{
		std::cout << "[WARNING] Read binding=" << binding
			<< " (" << descriptorTypeToString(b.descriptorType) << "), No criteria to read\n";
		return 0u;
	}

	ASSERTMSG(cmdPool, "Command pool must have a handle, "
		"try DescriptorSetBindingManager(device, cmdPool) "
		"or DescriptorSetBindingManager(device, queue)");

	const uint32_t elemsToCopy = std::min((copyWidth * copyHeight), rwInfo.requestedElementCount);

	ZBuffer buffer = createBuffer(device, imageInfo.format, elemsToCopy,
		ZBufferUsageStorageFlags, ZMemoryPropertyHostFlags, ZBufferCreateFlags());
	bufferWriteData(buffer, data, rwInfo.srcElementIndex, 0u, elemSize, elemCount, rwInfo.requestedElementCount);

	ZBufferMemoryBarrier preBufferBarrier(buffer, VK_ACCESS_NONE, VK_ACCESS_TRANSFER_READ_BIT);
	ZBufferMemoryBarrier postBufferBarrier(buffer, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_NONE);
	ZImageMemoryBarrier  preImageBarrier(view, VK_ACCESS_NONE, VK_ACCESS_TRANSFER_WRITE_BIT,
												VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, viewInfo.subresourceRange);
	ZImageMemoryBarrier postImageBarrier(
		view, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_NONE,
		(rwInfo.imageFinalLayout == VK_IMAGE_LAYOUT_UNDEFINED) ? savedImageLayout : rwInfo.imageFinalLayout,
		viewInfo.subresourceRange);

	VkBufferImageCopy rgn{};
	rgn.bufferOffset = 0u;
	/*
	 * bufferRowLength and bufferImageHeight specify in texels a subregion
	 * of a larger two- or three-dimensional image in buffer memory,
	 * and control the addressing calculations. If either of these values is zero,
	 * that aspect of the buffer memory is considered to be tightly packed according to the imageExtent
	 */
	rgn.bufferRowLength		= 0u;
	rgn.bufferImageHeight	= 0u;
	rgn.imageOffset = { 0, 0, 0 };
	rgn.imageExtent = { copyWidth, copyHeight, 1u };
	rgn.imageSubresource.aspectMask = formatGetAspectMask(imageInfo.format);
	rgn.imageSubresource.mipLevel	= viewInfo.subresourceRange.baseMipLevel + rwInfo.viewLevel;
	rgn.imageSubresource.baseArrayLayer = viewInfo.subresourceRange.baseArrayLayer + rwInfo.viewLayer;
	rgn.imageSubresource.layerCount		= 1u;

	add_cref<ZDeviceInterface> di = device.getInterface();
	const auto stage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;

	add_cptr<StaggingBindingRW> pStInfo = dynamic_cast<add_cptr<StaggingBindingRW>>(&rwInfo);
	if (pStInfo && pStInfo->commandBuffer != VK_NULL_HANDLE && pStInfo->staggingBuffers)
	{
		pStInfo->staggingBuffers[pStInfo->bufferIndex] = buffer;
		ZCommandBuffer cmd = makeCommandBufferReference(pStInfo->commandBuffer, cmdPool);
		commandBufferPipelineBarriers(cmd, stage, VK_PIPELINE_STAGE_TRANSFER_BIT, preImageBarrier, preBufferBarrier);
		VTF_CALL_CHECK(di.vkCmdCopyBufferToImage, *cmd,
			*buffer, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &rgn);
		commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, stage, postImageBarrier, postBufferBarrier);
	}
	else
	{
		OneShotCommandBuffer cmd(cmdPool);
		commandBufferPipelineBarriers(cmd, stage, VK_PIPELINE_STAGE_TRANSFER_BIT, preImageBarrier, preBufferBarrier);
		VTF_CALL_CHECK(di.vkCmdCopyBufferToImage, **cmd,
			*buffer, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &rgn);
		commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, stage, postImageBarrier, postBufferBarrier);
	}

	return (elemsToCopy * elemSize);
}

VkDeviceSize DescriptorSetBindingManager::writeResource_ (
    uint32_t binding, ZBuffer buffer, std::type_index dataIndex, std::type_index /*resIndex*/,
    add_cptr<uint8_t> data, VkDeviceSize /*bytes*/, size_t count, size_t size,
    add_cref<BindingRW> rwInfo, VkDeviceSize offset, VkDeviceSize suggestedBufferSize) const
{
    if (const auto bufferIndex = buffer.getParamRef<type_index_with_default>();
        rwInfo.checkDataType && (bufferIndex != dataIndex)) {
        ASSERTFALSE("Buffer binding ", binding, " requires type '", bufferIndex.name(),
                    "' but '", dataIndex.name(), "' was provided");
    }

    return bufferWriteData(buffer, data,
                           rwInfo.srcElementIndex, rwInfo.dstElementIndex,
                           size, count, rwInfo.requestedElementCount, offset, suggestedBufferSize);
}

VkDeviceSize DescriptorSetBindingManager::fillBinding_ (
	std::type_index index, uint32_t binding,
    add_cptr<uint8_t> data, VkDeviceSize bytes,
    uint32_t arrayElement, VkImageLayout finalLayout) const
{
    MULTI_UNREF(index, binding, data, bytes, arrayElement, finalLayout);
    /*
	add_cref<ExtBinding> b = verifyGetExtBinding(binding);
	std::vector<uint8_t> v;
	VkDeviceSize vSize = 0u;

	if (descriptorTypeOnList(b.descriptorType,
		{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
			VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER }))
	{
        // TODO: Handle arrayElement for buffer array is missing.
        vSize = bufferGetSize(b.buffers[0]);
	}
	else if (descriptorTypeOnList(b.descriptorType,
		{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
			VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER }))
	{
		vSize = imageGetMipLevelsOffsetAndSize(imageViewGetImage(b.view)).second;
	}
	else
	{
        ASSERTFALSE("Unsupported descriptor type: ", descriptorTypeToString(b.descriptorType));
	}

	v.resize(vSize);
	const uint32_t count = uint32_t(vSize / bytes);
	for (uint32_t chunk = 0; chunk < count; ++chunk)
		std::memcpy(&v.data()[chunk * bytes], data, size_t(bytes));

	return writeBinding_(index, binding, v.data(), vSize, finalLayout);
    */
    return 0;
}

/*static*/ void LayoutManager::assertArrayElement (add_cref<ExtBinding> b, add_cref<BindingRW> rwInfo)
{
    ASSERTMSG(rwInfo.descriptorArrayElement < b.descriptorCount,
              "BindingRW::descriptorArrayElement ", rwInfo.descriptorArrayElement,
              " must be less than 'descriptorCount' ", b.descriptorCount,
              " for binding ", b.binding, ' ', descriptorTypeToString(b.descriptorType));
}

VkDeviceSize DescriptorSetBindingManager::writeBinding_ (
    std::type_index dataIndex, uint32_t binding,
    add_cptr<uint8_t> data, VkDeviceSize bytes, size_t count, size_t size,
    add_cref<BindingRW> rwInfo) const
{
    VkDeviceSize saved = 0u;
	if (nullptr == data || 0u == bytes)
		return saved;

	add_cref<ExtBinding> b = verifyGetExtBinding(binding);

	switch (b.descriptorType)
	{
	case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
	case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
        {
            if (b.descriptorCount == 1u)
                saved = writeResource_(binding, m_buffers[b.resourceIndex], dataIndex, b.index,
                                       data, bytes, count, size, rwInfo, 0u, bufferGetSize(m_buffers[b.resourceIndex]));
            else {
                assertArrayElement(b, rwInfo);
                if (b.resourceCount == 1u)
                    saved = writeResource_(binding, m_buffers[b.resourceIndex], dataIndex, b.index,
                                           data, bytes, count, size, rwInfo, (rwInfo.descriptorArrayElement * b.stride), b.stride);
                else {
                    ZBuffer buffer = m_buffers[b.resourceIndex + rwInfo.descriptorArrayElement];
                    saved = writeResource_(binding, buffer, dataIndex, b.index,
                                           data, bytes, count, size, rwInfo, 0u, bufferGetSize(buffer));
                }
            }
        }
		break;
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
        {
            if (b.descriptorCount == 1u) {
				ZBufferView view = m_bufferViews[b.resourceIndex];
				add_cref<VkBufferViewCreateInfo> ci = view.getParamRef<VkBufferViewCreateInfo>();
                ZBuffer buffer = view.getParam<ZBuffer>();
                saved = writeResource_(binding, buffer, dataIndex, b.index,
                                   data, bytes, count, size, rwInfo, ci.offset, ci.range);
            }
            else {
                assertArrayElement(b, rwInfo);
				ZBufferView view = m_bufferViews[b.resourceIndex + rwInfo.descriptorArrayElement];
				add_cref<VkBufferViewCreateInfo> ci = view.getParamRef<VkBufferViewCreateInfo>();
				ZBuffer buffer = view.getParam<ZBuffer>();
                saved = writeResource_(binding, buffer, dataIndex, b.index,
                                       data, bytes, count, size, rwInfo, ci.offset, ci.range);
            }
        }
        break;
	case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
	case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
	case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
	case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
	{
        assertArrayElement(b, rwInfo);
		saved = writeResource_(binding, m_imageViews[(b.resourceIndex & 0xFFFF) + rwInfo.descriptorArrayElement],
								dataIndex, b.index, data, count, size, rwInfo);
	}
	break;
	default:
		ASSERTFALSE("Unsupported descriptor type: ",
                    descriptorTypeToString(b.descriptorType));
	}

    return saved;
}

VkDeviceSize DescriptorSetBindingManager::readResource_ (
	uint32_t binding, ZImageView view,
	std::type_index /*dataIndex*/, std::type_index resIndex,
	add_ptr<uint8_t> data, size_t elemCount, size_t elemSize,
	add_cref<BindingRW> rwInfo, Resize resize) const
{
	auto indexI = std::type_index(typeid(typename add_extent<ZImageView>::type));
	auto indexS = std::type_index(typeid(typename add_extent<std::pair<ZImageView, ZSampler>>::type));
	ASSERTMSG(resIndex == indexI || resIndex == indexS,
		"Provided resource is not an image view nor combined image sampler");

	add_cref<ExtBinding> b = verifyGetExtBinding(binding);

	ASSERTMSG(cmdPool, "Command pool must have a handle, "
		"try DescriptorSetBindingManager(device, cmdPool) "
		"or DescriptorSetBindingManager(device, queue)");

	ZImage image = imageViewGetImage(view);
	add_cref<VkImageCreateInfo> imageInfo = image.getParamRef<VkImageCreateInfo>();
	add_cref<VkImageViewCreateInfo> viewInfo = view.getParamRef<VkImageViewCreateInfo>();
	ASSERTMSG(imageInfo.imageType == VK_IMAGE_TYPE_2D, "Only VK_IMAGE_TYPE_2D images are supported");
	ASSERTMSG(rwInfo.viewLevel < viewInfo.subresourceRange.levelCount, rwInfo.viewLevel, " < ", viewInfo.subresourceRange.levelCount);
	ASSERTMSG(rwInfo.viewLayer < viewInfo.subresourceRange.layerCount, rwInfo.viewLayer, " < ", viewInfo.subresourceRange.layerCount);

	const auto formatInfo = formatGetInfo(imageInfo.format);
	const uint32_t pixelSize = formatInfo.pixelByteSize;
	ASSERTMSG(pixelSize <= elemSize,
		"Incopatible type sizes: pixelSize = ", pixelSize, " and elemSize = ", elemSize);

	VkExtent2D mipExtent{};
	std::tie(mipExtent.width, mipExtent.height) = computeMipLevelWidthAndHeight(
		imageInfo.extent.width, imageInfo.extent.height,
		viewInfo.subresourceRange.baseMipLevel + rwInfo.viewLevel);

	if (!((rwInfo.srcElementIndex <= rwInfo.imageInclusiveXYelement)
		&& (rwInfo.srcElementIndex < (mipExtent.width * mipExtent.height))))
	{
		std::cout << "[WARNING] Read binding=" << binding
			<< " (" << descriptorTypeToString(b.descriptorType) << "), No criteria to write\n";
		return 0u;
	}

	const auto beginOffset = makeOffset3D(
        static_cast<decltype(VkOffset3D::x)>(rwInfo.srcElementIndex % mipExtent.width),
        static_cast<decltype(VkOffset3D::y)>(rwInfo.srcElementIndex / mipExtent.width));

	const uint32_t copyWidth = std::min(
        (rwInfo.imageInclusiveXYelement % mipExtent.width) + 1u - uint32_t(beginOffset.x),
        mipExtent.width - uint32_t(beginOffset.x));
	const uint32_t copyHeight = std::min(
        (rwInfo.imageInclusiveXYelement / mipExtent.width) + 1u - uint32_t(beginOffset.y),
        mipExtent.height - uint32_t(beginOffset.y));
	if (copyWidth == 0 || copyHeight == 0)
	{
		std::cout << "[WARNING] Read binding=" << binding
			<< " (" << descriptorTypeToString(b.descriptorType) << "), No criteria to write\n";
		return 0u;
	}

	const uint32_t elemsToCopy = std::min((copyWidth * copyHeight), rwInfo.requestedElementCount);
	if (nullptr == data || elemCount < (rwInfo.dstElementIndex + elemsToCopy))
	{
		std::tie(elemCount, data) = resize(rwInfo.dstElementIndex + elemsToCopy);
	}

	ZBuffer buffer = createBuffer(device, imageInfo.format, elemsToCopy,
									ZBufferUsageStorageFlags, ZMemoryPropertyHostFlags, ZBufferCreateFlags());

	ZImageMemoryBarrier preImageBarrier(view, VK_ACCESS_NONE, VK_ACCESS_TRANSFER_READ_BIT,
												VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, viewInfo.subresourceRange);
	ZImageMemoryBarrier postImageBarrier(view, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_NONE,
												rwInfo.imageFinalLayout, viewInfo.subresourceRange);
	ZBufferMemoryBarrier preBufferBarrier(buffer, VK_ACCESS_NONE, VK_ACCESS_TRANSFER_WRITE_BIT);
	ZBufferMemoryBarrier postBufferBarrier(buffer, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_NONE);

	VkBufferImageCopy rgn{};
	rgn.bufferOffset	= 0u;
	/*
	 * bufferRowLength and bufferImageHeight specify in texels a subregion
	 * of a larger two- or three-dimensional image in buffer memory,
	 * and control the addressing calculations. If either of these values is zero,
	 * that aspect of the buffer memory is considered to be tightly packed according to the imageExtent
	 */
	rgn.bufferRowLength		= 0u;
	rgn.bufferImageHeight	= 0u;
	rgn.imageOffset = { 0, 0, 0 };
	rgn.imageExtent	= { copyWidth, copyHeight, 1u };
	rgn.imageSubresource.aspectMask = viewInfo.subresourceRange.aspectMask;
	rgn.imageSubresource.mipLevel	= viewInfo.subresourceRange.baseMipLevel + rwInfo.viewLevel;
	rgn.imageSubresource.baseArrayLayer = viewInfo.subresourceRange.baseArrayLayer + rwInfo.viewLayer;
	rgn.imageSubresource.layerCount		= 1u;

	add_cref<ZDeviceInterface> di = device.getInterface();
	const auto stage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;

	add_cptr<StaggingBindingRW> pStInfo = dynamic_cast<add_cptr<StaggingBindingRW>>(&rwInfo);
	if (pStInfo && pStInfo->commandBuffer != VK_NULL_HANDLE && pStInfo->staggingBuffers)
	{
		pStInfo->staggingBuffers[pStInfo->bufferIndex] = buffer;
		ZCommandBuffer cmd = makeCommandBufferReference(pStInfo->commandBuffer, cmdPool);
		commandBufferPipelineBarriers(cmd, stage, VK_PIPELINE_STAGE_TRANSFER_BIT, preBufferBarrier, preImageBarrier);
		VTF_CALL_CHECK(di.vkCmdCopyImageToBuffer, *cmd,
			*image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, *buffer, 1u, &rgn);
		commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, stage, postImageBarrier, postBufferBarrier);
	}
	else
	{
		OneShotCommandBuffer cmd(cmdPool);
		commandBufferPipelineBarriers(cmd, stage, VK_PIPELINE_STAGE_TRANSFER_BIT, preBufferBarrier, preImageBarrier);
		VTF_CALL_CHECK(di.vkCmdCopyImageToBuffer, **cmd,
			*image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, *buffer, 1u, &rgn);
		commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, stage, postImageBarrier, postBufferBarrier);
	}

	const VkDeviceSize read = bufferReadData(buffer, data, rwInfo.dstElementIndex, 0u,
												elemSize, elemCount, elemsToCopy, 0u);
	return read;
}

VkDeviceSize DescriptorSetBindingManager::readResource_ (
    uint32_t binding, ZBuffer buffer,
    std::type_index dataIndex, std::type_index /*resIndex*/,
    add_ptr<uint8_t> data, size_t elemCount, size_t elemSize,
    add_cref<BindingRW> rwInfo, VkDeviceSize bufOffset, VkDeviceSize bufSize, Resize resize) const
{
    const auto bufferIndex = buffer.getParamRef<type_index_with_default>();
    if (rwInfo.checkDataType && (bufferIndex != dataIndex)) {
        ASSERTFALSE("Buffer binding ", binding, " requires type '", bufferIndex.name(),
                    "' but '", dataIndex.name(), "' was provided");
    }

    uint32_t stride = 0u;
    if (binding != INVALID_UINT32) {
        add_cref<ExtBinding> b = verifyGetExtBinding(binding);
        stride = b.stride;
    }

    if (bufSize == 0) {
        bufSize = bufferGetSize(buffer);
    }

    size_t elementstoCopy = 0u;
    if (rwInfo.shrinkElementCountToContainerSize)
        elementstoCopy = elemCount;
    else
    {
        if (rwInfo.requestedElementCount == INVALID_UINT32) {
            if (stride) {
                if (bufferIndex.typeSize() < 4u)
                    elementstoCopy = stride / elemSize;
                else
                    elementstoCopy = bufferIndex.typeSize() / elemSize;
            }
            else {

                elementstoCopy = size_t(bufSize / elemSize);
            }
        }
        else
            elementstoCopy = rwInfo.requestedElementCount;

        if (nullptr == data || (resize && (rwInfo.dstElementIndex + elementstoCopy) > elemCount))
            std::tie(elemCount, data) = resize(rwInfo.dstElementIndex + elementstoCopy);
    }

    return bufferReadData(buffer, data, rwInfo.dstElementIndex, rwInfo.srcElementIndex,
                          elemSize, elemCount, elementstoCopy, bufOffset);
}

VkDeviceSize DescriptorSetBindingManager::readBinding_ (
    std::type_index dataIndex, uint32_t binding,
    add_ptr<uint8_t> data, VkDeviceSize /*dataInBytes*/, size_t elemCount, size_t elemSize,
    add_cref<BindingRW> rwInfo, Resize resize) const
{
	add_cref<ExtBinding> b = verifyGetExtBinding(binding);

    VkDeviceSize readed = 0u;
    ASSERTMSG(nullptr != data || resize, "Data pointer and resize must not be null concurrently.");

	switch (b.descriptorType)
	{
	case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
	case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
    {
        VkDeviceSize bufOffset = 0;
        const VkDeviceSize bufSize = 0u;
        if (b.descriptorCount == 1u)
            readed = readResource_(binding, m_buffers[b.resourceIndex], dataIndex, b.index,
                                   data, elemCount, elemSize, rwInfo, bufOffset, bufSize, resize);
        else {
            assertArrayElement(b, rwInfo);
            if (b.resourceCount == 1u) {
                bufOffset = rwInfo.descriptorArrayElement * b.stride;
                readed = readResource_(binding, m_buffers[b.resourceIndex], dataIndex, b.index,
                                       data, elemCount, elemSize, rwInfo, bufOffset, bufSize, resize);
            }
            else {
                readed = readResource_(binding, m_buffers[b.resourceIndex + rwInfo.descriptorArrayElement],
                                       dataIndex, b.index, data, elemCount, elemSize, rwInfo, bufOffset, bufSize, resize);
            }
        }
    }
    break;
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
    {
        VkDeviceSize bufOffset = 0;
        VkDeviceSize bufSize = 0;
        if (b.descriptorCount == 1) {
            ZBufferView view = m_bufferViews[b.resourceIndex];
            ZBuffer buff = view.getParam<ZBuffer>();
            bufOffset = view.getParamRef<VkBufferViewCreateInfo>().offset;
            bufSize = view.getParamRef<VkBufferViewCreateInfo>().range;
			readed = readResource_(binding, buff, dataIndex, b.index,
				data, elemCount, elemSize, rwInfo, bufOffset, bufSize, resize);
        }
        else {
            assertArrayElement(b, rwInfo);
			ZBufferView view = m_bufferViews[b.resourceIndex + rwInfo.descriptorArrayElement];
			ZBuffer buff = view.getParam<ZBuffer>();
			bufOffset = view.getParamRef<VkBufferViewCreateInfo>().offset;
			bufSize = view.getParamRef<VkBufferViewCreateInfo>().range;
			readed = readResource_(binding, buff, dataIndex, b.index,
				data, elemCount, elemSize, rwInfo, bufOffset, bufSize, resize);
        }
    }
    break;
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
	case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
	case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
	case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
	{
        assertArrayElement(b, rwInfo);
		readed = readResource_(binding, m_imageViews[(b.resourceIndex & 0xFFFF) + rwInfo.descriptorArrayElement],
								dataIndex, b.index, data, elemCount, elemSize, rwInfo, resize);
	}
	break;
	default:
		ASSERTFALSE("Unsupported descriptor type: ",
                    descriptorTypeToString(b.descriptorType));
	}
    return readed;
}

void DescriptorSetBindingManager::getBindingResource_ (
    add_ref<ResourceVariant> var, std::type_index varIndex, uint32_t binding, uint32_t arrayElement) const
{
    // auto index = std::type_index(typeid(typename add_extent<ZBuffer>::type));
    add_cref<ExtBinding> b = verifyGetExtBinding(varIndex, binding);

    BindingRW rwTemp{};
    rwTemp.descriptorArrayElement = arrayElement;

    switch (b.descriptorType)
    {
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
    {
        if (b.descriptorCount == 1u)
            var.emplace<ZBuffer>(m_buffers[b.resourceIndex]);
        else {
            assertArrayElement(b, rwTemp);
            var.emplace<ZBuffer>(m_buffers[b.resourceIndex + arrayElement]);
        }
    }
    break;
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
    {
        if (b.descriptorCount == 1) {
            var.emplace<ZBufferView>(m_bufferViews[b.resourceIndex]);
        }
        else {
            assertArrayElement(b, rwTemp);
            var.emplace<ZBufferView>(m_bufferViews[b.resourceIndex + arrayElement]);
        }
    }
    break;
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
    case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
    {
        assertArrayElement(b, rwTemp);
        var.emplace<ZImageView>(m_imageViews[(b.resourceIndex & 0xFFFF) + arrayElement]);
    }
    break;
    default:
        ASSERTFALSE("Unsupported descriptor type: ",
                    descriptorTypeToString(b.descriptorType));
    }
}

std::string DescriptorSetBindingManager::descriptorTypeToString (VkDescriptorType descriptorType)
{
    return vk::to_string(static_cast<vk::DescriptorType>(descriptorType));
}

std::vector<VkDescriptorType> makeDescriptorTypeVector()
{
    constexpr VkDescriptorType types[] {
        VK_DESCRIPTOR_TYPE_SAMPLER,
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
        VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC,
        VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,
        VK_DESCRIPTOR_TYPE_INLINE_UNIFORM_BLOCK,
        VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,
        VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_NV,
        VK_DESCRIPTOR_TYPE_SAMPLE_WEIGHT_IMAGE_QCOM,
        VK_DESCRIPTOR_TYPE_BLOCK_MATCH_IMAGE_QCOM,
        VK_DESCRIPTOR_TYPE_TENSOR_ARM,
        VK_DESCRIPTOR_TYPE_MUTABLE_EXT,
        VK_DESCRIPTOR_TYPE_PARTITIONED_ACCELERATION_STRUCTURE_NV,
    };
    return std::vector<VkDescriptorType>(std::begin(types), std::end(types));
}

} // namespace vtf

