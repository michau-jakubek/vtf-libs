#include "vtfCUtils.hpp"
#include "vtfZUtils.hpp"
#include "vtfVertexInput.hpp"
#include "vtfZCommandBuffer.hpp"
#include "vtfZImage.hpp"
#include "vtfStructUtils.hpp"
#include "vtfTemplateUtils.hpp"
#include "vtfZPipeline.hpp"
#include "vtfPlatformDriver.hpp"
#include <memory>

namespace vtf
{

ZCommandPool createCommandPool (ZDevice device, ZQueue queue, VkCommandPoolCreateFlags flags)
{
	ASSERTMSG(queue.has_handle(), "Queue must have handle");
	VkCommandPoolCreateInfo poolInfo{};
	poolInfo.sType				= VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	poolInfo.queueFamilyIndex	= queueGetFamilyIndex(queue);
	poolInfo.flags				= flags;

	VkAllocationCallbacksPtr	callbacks = device.getParam<VkAllocationCallbacksPtr>();
	ZCommandPool				commandPool(VK_NULL_HANDLE, device, callbacks, queue);
	add_cref<ZDeviceInterface>	di = device.getInterface();
	VKASSERT(VTF_CALL_CHECK(di.vkCreateCommandPool, *device, &poolInfo, callbacks, commandPool.setter()));

	return commandPool;
}

ZCommandBuffer allocateCommandBuffer (ZCommandPool commandPool, bool primary, const void* pNext)
{
	return createCommandBuffer(commandPool, primary, pNext);
}

void onZCommandBufferDestroying(void_ptr pZCommandBuffer)
{
	UNREF(pZCommandBuffer);
}

ZCommandBuffer createCommandBuffer (ZCommandPool commandPool, bool primary, const void* pNext)
{
	VkCommandBuffer	commandBuffer	= VK_NULL_HANDLE;
	auto			device			= commandPool.getParam<ZDevice>();
	auto&			di				= device.getInterface();

	VkCommandBufferAllocateInfo allocInfo{};
	allocInfo.sType					= VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocInfo.pNext					= pNext;
	allocInfo.commandPool			= *commandPool;
	allocInfo.level					= primary ? VK_COMMAND_BUFFER_LEVEL_PRIMARY : VK_COMMAND_BUFFER_LEVEL_SECONDARY;
	allocInfo.commandBufferCount	= 1;

	VKASSERT(VTF_CALL_CHECK(di.vkAllocateCommandBuffers, *device, &allocInfo, &commandBuffer));

	const VkBool32 undeletable = VK_FALSE;
	return ZCommandBuffer::create(commandBuffer, device, commandPool, undeletable, primary, onZCommandBufferDestroying);
}

ZCommandBuffer makeCommandBufferReference(VkCommandBuffer commandBuffer, ZCommandPool commandPool, bool primary)
{
	const VkBool32 undeletable = VK_TRUE;
	auto device = commandPool.getParam<ZDevice>();
	return ZCommandBuffer::create(commandBuffer, device, commandPool, undeletable, primary, onZCommandBufferDestroying);
}

ZCommandPool commandBufferGetCommandPool (ZCommandBuffer commandBuffer)
{
	return commandBuffer.getParam<ZCommandPool>();
}

void commandBufferReset (ZCommandBuffer commandBuffer)
{
	add_cref<ZDeviceInterface> di = commandBuffer.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkResetCommandBuffer, *commandBuffer, VkCommandBufferResetFlagBits(0));
}

void commandBufferEnd (ZCommandBuffer commandBuffer)
{
	add_cref<ZDeviceInterface> di = commandBuffer.getParam<ZDevice>().getInterface();
	VKASSERT(VTF_CALL_CHECK(di.vkEndCommandBuffer, *commandBuffer));
}

void commandBufferBegin (ZCommandBuffer commandBuffer, VkCommandBufferUsageFlags usage, add_ptr<void> pNext)
{
	commandBufferBegin(commandBuffer, {}, {}, 0u, usage, pNext);
}

void commandBufferBegin (ZCommandBuffer commandBuffer, ZFramebuffer fb, ZRenderPass rp, uint32_t subpass,
						 VkCommandBufferUsageFlags usage, add_ptr<void> pNext, add_ptr<void> pInhNext)
{
	VkCommandBufferInheritanceInfo	inheritInfo = makeVkStruct();
	inheritInfo.renderPass				= rp.has_handle()
											? *rp
											: fb.has_handle()
												? *framebufferGetRenderPass(fb)
												: VK_NULL_HANDLE;
	inheritInfo.subpass					= subpass;
	inheritInfo.framebuffer				= fb.has_handle() ? *fb : VK_NULL_HANDLE;
	inheritInfo.occlusionQueryEnable	= VK_FALSE;
	inheritInfo.pNext					= pInhNext;
	inheritInfo.queryFlags				= 0;
	inheritInfo.pipelineStatistics		= 0;

	VkCommandBufferBeginInfo	beginInfo = makeVkStruct();
	beginInfo.flags	= usage; // by default VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
	beginInfo.pNext = pNext;
	if (false == commandBuffer.getParam<bool>())
	{
		beginInfo.flags |= VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
	}
	beginInfo.pInheritanceInfo	= commandBuffer.getParam<bool>() ? nullptr : &inheritInfo;

	add_cref<ZDeviceInterface> di = commandBuffer.getParam<ZDevice>().getInterface();
	VKASSERT(VTF_CALL_CHECK(di.vkBeginCommandBuffer, *commandBuffer, &beginInfo));
}

void commandBufferExecuteCommands (ZCommandBuffer primary, std::initializer_list<ZCommandBuffer> secondaryCommands)
{
	ASSERTMSG((secondaryCommands.size() > 0u && secondaryCommands.size() <= 256u),
			"\"secondaryCommands\" must not be empty and not bigger than 256");
	ASSERTMSG(primary.getParam<bool>(), "The first \"primary\" param must be primary command buffer");
	VkCommandBuffer commands[256];
	for (auto begin = secondaryCommands.begin(), i = begin; i != secondaryCommands.end(); ++i)
	{
		commands[std::distance(begin, i)] = **i;
		ASSERTMSG((false == i->getParam<bool>()),
			"\"secondaryCommands\" elements must be secondary command buffers");
	}

	add_cref<ZDeviceInterface> di = primary.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdExecuteCommands, *primary, static_cast<uint32_t>(secondaryCommands.size()), commands);
}

VkResult commandBufferSubmitAndWait (ZCommandBuffer commandBuffer, ZFence hintFence, uint64_t timeout, bool assertWaitResult)
{
	ZDevice			device		= commandBuffer.getParam<ZDevice>();
	ZQueue			queue		= commandBuffer.getParam<ZCommandPool>().getParam<ZQueue>();
	ZFence			fence		= hintFence.has_handle() ? hintFence : createFence(device);

	VkSubmitInfo	submitInfo	= makeVkStruct();
	submitInfo.commandBufferCount	= 1u;
	submitInfo.pCommandBuffers		= commandBuffer.ptr();

	add_cref<ZDeviceInterface> di = commandBuffer.getParam<ZDevice>().getInterface();
	VKASSERT(VTF_CALL_CHECK(di.vkQueueSubmit, *queue, 1u, &submitInfo, *fence));
	const VkResult waitResult = VTF_CALL_CHECK(di.vkWaitForFences, *device, 1u, fence.ptr(), VK_TRUE, timeout);
	if (assertWaitResult) VKASSERT(waitResult);
	if (hintFence.has_handle() == false)
	{
		resetFence(fence);
	}

	return waitResult;
}

void commandBufferBindDescriptorSets (ZCommandBuffer cmd, ZPipelineLayout layout,
									 VkPipelineBindPoint bindingPoint)
{
	add_ref<std::vector<ZDescriptorSetLayout>> descriptorLayouts
		= layout.getParamRef<std::vector<ZDescriptorSetLayout>>();

    std::vector<VkDescriptorSet> sets;
    sets.reserve(descriptorLayouts.size());
    for (auto dsl : descriptorLayouts) {
        constexpr auto flag = VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT;
        const auto flags = dsl.getParam<VkDescriptorSetLayoutCreateFlags>();
        if ((flags & flag) == 0)
            sets.push_back(*dsl.getParam<ZDescriptorSet>());
    }

    if (const uint32_t setCount = data_count(sets); setCount != 0u) {
		add_cref<ZDeviceInterface> di = cmd.getParamRef<ZDevice>().getInterface();
		VTF_CALL_CHECK(di.vkCmdBindDescriptorSets,
			*cmd,
			bindingPoint,
			*layout,
			0u,			//firstSet
			setCount,
			sets.data(),
			0u,			//dynamicOffsetCount
			nullptr);	//pDynamicOffsets
	}
}

void commandBufferBindPipeline (ZCommandBuffer cmd, ZPipeline pipeline, bool bindDescriptorSets)
{
	auto bindingPoint		= pipeline.getParam<VkPipelineBindPoint>();
	auto pipelineLayout		= pipeline.getParam<ZPipelineLayout>();

	cmd.getParamRef<ZDevice>().getInterface().vkCmdBindPipeline(*cmd, bindingPoint, *pipeline);

    if (bindDescriptorSets)
	{
		commandBufferBindDescriptorSets(cmd, pipelineLayout, bindingPoint);
	}
}

void commandBufferBindVertexBuffers (ZCommandBuffer cmd, add_cref<VertexInput> input,
									std::initializer_list<ZBuffer> externalBuffers,
									std::initializer_list<VkDeviceSize> offsets)
{
	const std::vector<VkBuffer>				vertexBuffers	= input.getVertexBuffers(externalBuffers);
	const std::vector<VkBuffer>::size_type	count			= vertexBuffers.size();
	std::vector<VkDeviceSize>				vertexOffsets	(count, 0u);
	for (auto k = offsets.begin(), i = k; i != offsets.end(); ++i)
	{
		auto j = make_unsigned(std::distance(k, i));
		if (j < count)
			vertexOffsets[j] = *i;
		else break;
	}
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
    VTF_CALL_CHECK(di.vkCmdBindVertexBuffers, *cmd, 0u, static_cast<uint32_t>(count), vertexBuffers.data(), vertexOffsets.data());
}

void commandBufferSetVertexInputEXT (ZCommandBuffer cmd, add_cref<VertexInput> input)
{
	add_cref<ZDeviceInterface> di = cmd.getParamRef<ZDevice>().getInterface();

	if (di.vkCmdSetVertexInputEXT)
	{
		ZVertexInput2EXT ext(input);
		VTF_CALL_CHECK(di.vkCmdSetVertexInputEXT,
			*cmd,
			data_count(ext.bindingDescriptions),
			data_or_null(ext.bindingDescriptions),
			data_count(ext.attributeDescriptions),
			data_or_null(ext.attributeDescriptions));
	}
}

void commandBufferBindIndexBuffer (ZCommandBuffer cmd, ZBuffer buffer, VkDeviceSize offset)
{
	ASSERTMSG((buffer.getParamRef<VkBufferCreateInfo>().usage & VK_BUFFER_USAGE_INDEX_BUFFER_BIT),
		"Buffer must be created with VK_BUFFER_USAGE_INDEX_BUFFER_BIT");
	const type_index_with_default type = buffer.getParam<type_index_with_default>();
	VkIndexType indexType = VK_INDEX_TYPE_MAX_ENUM;
	if (type == type_index_with_default::make<uint32_t>())
		indexType = VK_INDEX_TYPE_UINT32;
	else if (type == type_index_with_default::make<uint16_t>())
		indexType = VK_INDEX_TYPE_UINT16;
	else { ASSERTFALSE("Unknown index type"); }
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdBindIndexBuffer, *cmd, *buffer, offset, indexType);
}

void commandBufferBindDescriptorBuffers (
	ZCommandBuffer					cmd,
	ZPipeline						pipeline,
	std::initializer_list<ZBuffer>	buffers)
{
	add_cref<ZDeviceInterface>			di = cmd.getParamRef<ZDevice>().getInterface();
	ZPipelineLayout						layout = pipeline.getParam<ZPipelineLayout>();
	const VkPipelineBindPoint			bindPoint = pipeline.getParam<VkPipelineBindPoint>();
	std::vector<VkDescriptorBufferBindingInfoEXT> infos(
							buffers.size(), makeVkStructT<VkDescriptorBufferBindingInfoEXT>());
	const std::vector<VkDeviceSize> offsets(buffers.size(), 0u);
	std::vector<uint32_t> indices(buffers.size());
	for (auto begin = buffers.begin(), b = begin; b != buffers.end(); ++b)
	{
		const uint32_t idx = uint32_t(std::distance(begin, b));
		infos[idx].address = bufferGetAddress(*b);
		infos[idx].usage = b->getParamRef<VkBufferCreateInfo>().usage;
		indices[idx] = idx;
	}
	VTF_CALL_CHECK(di.vkCmdBindPipeline, *cmd, bindPoint, *pipeline);
	VTF_CALL_CHECK(di.vkCmdBindDescriptorBuffersEXT, *cmd, uint32_t(buffers.size()), infos.data());
	VTF_CALL_CHECK(di.vkCmdSetDescriptorBufferOffsetsEXT, *cmd, bindPoint, *layout, 0u, uint32_t(buffers.size()),
															indices.data(), offsets.data());
}

#if DESCRIPTOR_HEAP_AVAILABLE
void commandBufferBindResourceHeap (
	ZCommandBuffer	cmd,
	ZBuffer			heapBuffer)
{
	ZDevice						device	= cmd.getParamRef<ZDevice>();
	add_cref<ZDeviceInterface>	di		= device.getInterface();
	//ASSERTMSG(di.vkCmdBindResourceHeapEXT, "vkCmdBindResourceHeapEXT() must not be null");
	ASSERTMSG(heapBuffer.getParam<type_index_with_default>().is_same<VkBindHeapInfoEXT>(),
		"Cannot bind non-heap buffer as heap-buffer");

	/*
	VkPhysicalDeviceDescriptorHeapPropertiesEXT dhp = makeVkStruct();
	deviceGetPhysicalProperties2(device.getParam<ZPhysicalDevice>(), &dhp);
	const VkDeviceSize alignment	= dhp.resourceHeapAlignment ? dhp.resourceHeapAlignment : VkDeviceSize(1);
	const VkDeviceSize reservedRange = ROUNDUP(dhp.minResourceHeapReservedRange, alignment);
	*/

	VkBindHeapInfoEXT bindInfo		= makeVkStruct();
	bindInfo.heapRange.address		= bufferGetAddress(heapBuffer);
	bindInfo.heapRange.size			= bufferGetSize(heapBuffer);
	bindInfo.reservedRangeOffset	= heapBuffer.getParam<ZDistType<SizeSecond, VkDeviceSize>>();
	bindInfo.reservedRangeSize		= heapBuffer.getParam<ZDistType<SizeThird, VkDeviceSize>>();

	VTF_CALL_CHECK(di.vkCmdBindResourceHeapEXT, *cmd, &bindInfo);
}

void commandBufferPushData (
	ZCommandBuffer	cmd,
	uint32_t		offset,
	add_cptr<void>	data,
	std::size_t		size)
{
	add_cref<ZDeviceInterface>	di = cmd.getParamRef<ZDevice>().getInterface();

	VkPushDataInfoEXT info	= makeVkStruct();
	info.offset				= offset;
	info.data.address		= data;
	info.data.size			= size;

	VTF_CALL_CHECK(di.vkCmdPushDataEXT, *cmd, &info);
}
#endif // DESCRIPTOR_HEAP_AVAILABLE

static bool verifyPushConstants (
	std::size_t										count,
	add_cptr<std::size_t>							sizes,
	add_cptr<type_index_with_default>				types,
	add_cref<std::vector<VkPushConstantRange>>		ranges,
	add_cref<std::vector<type_index_with_default>>	pcTypes)
{
	if (ranges.size() == count)
	{
		uint32_t offset = 0u;

		for (std::size_t i = 0u; i < count; ++i)
		{
			add_cref<VkPushConstantRange> r(ranges.at(i));
			if (r.offset != offset || r.size != sizes[i] || pcTypes.at(i) != types[i])
				return false;
			offset = ROUNDUP(offset + r.size, 4u);
		}
		return true;
	}
	return false;
}

bool verifyPushConstants (
	ZPipelineLayout						layout,
	std::size_t							count,
	add_cptr<std::size_t>				sizes,
	add_cptr<type_index_with_default>	types)
{
	add_cref<std::vector<VkPushConstantRange>> ranges =
		layout.getParamRef<std::vector<VkPushConstantRange>>();
	add_cref<std::vector<type_index_with_default>> pcTypes =
		layout.getParamRef<std::vector<type_index_with_default>>();
	return verifyPushConstants(count, sizes, types, ranges, pcTypes);
}

bool verifyPushConstants (
	std::initializer_list<ZShaderObject>	shaders,
	std::size_t								count,
	add_cptr<std::size_t>					sizes,
	add_cptr<type_index_with_default>		types)
{
	if (shaders.size() == 0u && 0u != count)
	{
		// there is nothing to verify
		return false;
	}

	auto byOffset = [](add_cref<VkPushConstantRange> lhs, add_cref<VkPushConstantRange> rhs) -> bool
	{
		return (lhs.offset < rhs.offset);
	};
	auto equals = [](add_cref<VkPushConstantRange> lhs, add_cref<VkPushConstantRange> rhs) -> bool
	{
		return (std::memcmp(&lhs, &rhs, sizeof(VkPushConstantRange)) == 0);
	};

	for (auto beg = shaders.begin(), i = beg; i != shaders.end(); ++i)
	{
		for (auto j = std::next(i); j != shaders.end(); ++j)
		{
			std::vector<VkPushConstantRange> lhs(i->getParamRef<std::vector<VkPushConstantRange>>());
			std::vector<VkPushConstantRange> rhs(j->getParamRef<std::vector<VkPushConstantRange>>());

			if (lhs.size() != rhs.size() || rhs.size() != count)
				return false;
			else
			{
				std::sort(lhs.begin(), lhs.end(), byOffset);
				std::sort(rhs.begin(), rhs.end(), byOffset);

				if (!std::equal(lhs.begin(), lhs.end(), rhs.begin(), equals)) return false;
			}
		}
	}

	for (auto i = shaders.begin(); i != shaders.end(); ++i)
	{
		if (false == verifyPushConstants(count, sizes, types,
							i->getParamRef<std::vector<VkPushConstantRange>>(),
							i->getParamRef<std::vector<type_index_with_default>>()))
		{
			return false;
		}
	}

	return true;
}

static void commandBufferPushConstants (
	ZPipelineLayout		layout,
	ZCommandBuffer		cmd,
	std::size_t			count,
	add_cptr<add_cptr<void>>	pValues,
	add_cref<std::vector<VkPushConstantRange>>	ranges)
{
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	if (ranges.size() == count)
	{
		for (uint32_t i = 0u; i < data_count(ranges); ++i)
		{
			add_cref<VkPushConstantRange> r(ranges.at(i));
#if 0
			uint32_t	v{};
			UVec2		v2;
			UVec3		v3;
			UVec4		v4;
			switch (r.size / 4)
			{
			case 1:
				std::memcpy(&v, pValues[i], r.size);
				break;
			case 2:
				std::memcpy(&v2, pValues[i], r.size);
				break;
			case 3:
				std::memcpy(&v3, pValues[i], r.size);
				break;
			case 4:
				std::memcpy(&v4, pValues[i], r.size);
				break;
			}
#endif
			VTF_CALL_CHECK(di.vkCmdPushConstants, *cmd, *layout, r.stageFlags, r.offset, r.size, pValues[i]);
		}
	}
}

void commandBufferPushConstants (
	ZCommandBuffer				cmd,
	ZPipelineLayout				layout,
	std::size_t					count,
	add_cptr<add_cptr<void>>	pValues)
{
	commandBufferPushConstants(layout, cmd, count, pValues,
								layout.getParamRef<std::vector<VkPushConstantRange>>());
}

void commandBufferPushConstants (
	ZCommandBuffer							cmd,
	ZPipelineLayout							layout,
	std::initializer_list<ZShaderObject>	shaders,
	std::size_t								count,
	add_cptr<add_cptr<void>>				pValues)
{
	if (auto shader = shaders.begin(); shader != shaders.end())
	{
		commandBufferPushConstants(layout, cmd, count, pValues,
			shader->getParamRef<std::vector<VkPushConstantRange>>());
	}
}

void commandBufferDispatch (ZCommandBuffer cmd, const UVec3& workGroupCount)
{
	ZDevice								device	= cmd.getParam<ZDevice>();
	ZPhysicalDevice						phys	= device.getParam<ZPhysicalDevice>();
	add_ref<VkPhysicalDeviceProperties>	props	= phys.getParamRef<VkPhysicalDeviceProperties>();
	ASSERTMSG( (workGroupCount.x() <= props.limits.maxComputeWorkGroupCount[0])
			&& (workGroupCount.y() <= props.limits.maxComputeWorkGroupCount[1])
			&& (workGroupCount.z() <= props.limits.maxComputeWorkGroupCount[2]),
			"Too much worgroup count passed to dispatch function");
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdDispatch, *cmd, workGroupCount.x(), workGroupCount.y(), workGroupCount.z());
}

void commandBufferDraw (ZCommandBuffer cmd, add_cref<VertexInput> vi, uint32_t vertexBinding,
						uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance)
{
	ZDevice						device	= cmd.getParam<ZDevice>();
	add_cref<ZDeviceInterface>	di		= cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdDraw, *cmd,
					vi.getVertexCount(vertexBinding), instanceCount, firstVertex, firstInstance);
}

extern uint32_t frameBufferTransitAttachments (ZRenderPass, ZFramebuffer, uint32_t subpass, std::optional<bool> initialLayout = {});

ZRenderPassBeginInfo commandBufferBeginRenderPass (ZCommandBuffer cmd, ZRenderPass renderPass,
												   ZFramebuffer framebuffer,VkSubpassContents contents)
{
	ZDevice device = cmd.getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();
	const int version = renderPass.getParam<int>();
	const uint32_t subpassCount = renderPass.getParam<ZDistType<SubpassCount, uint32_t>>();
	ASSERTMSG(subpassCount, "There is no subpasses to process");
	ZRenderPassBeginInfo	renderPassBegin(cmd, renderPass, framebuffer, 0u, contents);
	VkRenderPassBeginInfo	info = renderPassBegin();
	if (version == 1)
	{
		VTF_CALL_CHECK(di.vkCmdBeginRenderPass, *cmd, &info, contents);
	}
	else
	{
		const VkSubpassBeginInfo beginInfo { VK_STRUCTURE_TYPE_SUBPASS_BEGIN_INFO, nullptr, contents };
		VTF_CALL_CHECK(di.vkCmdBeginRenderPass2, *cmd, &info, &beginInfo);
	}

	frameBufferTransitAttachments(renderPass, framebuffer, INVALID_UINT32, true);
	return renderPassBegin;
}

ZRenderPassBeginInfo commandBufferBeginRenderPass (ZCommandBuffer cmd, ZFramebuffer framebuffer,
												   VkSubpassContents contents)
{
	return commandBufferBeginRenderPass(cmd, framebuffer.getParam<ZRenderPass>(), framebuffer, contents);
}

bool commandBufferNextSubpass (add_ref<ZRenderPassBeginInfo> beginInfo)
{
	ZCommandBuffer cmd = beginInfo.getCommandBuffer();
	ZDevice device = cmd.getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();
	ZRenderPass rp = beginInfo.getRenderPass();
	const int version = rp.getParam<int>();
	const uint32_t subpassCount = rp.getParam<ZDistType<SubpassCount, uint32_t>>();
	if (uint32_t subpass = beginInfo.getSubpass(); subpass < subpassCount)
	{
		if (version == 1)
			VTF_CALL_CHECK(di.vkCmdNextSubpass, *cmd, beginInfo.getContents());
		else
		{
			const VkSubpassBeginInfo startInfo{ VK_STRUCTURE_TYPE_SUBPASS_BEGIN_INFO, nullptr, beginInfo.getContents() };
			const VkSubpassEndInfo endInfo{ VK_STRUCTURE_TYPE_SUBPASS_END_INFO, nullptr };
			VTF_CALL_CHECK(di.vkCmdNextSubpass2, *cmd, &startInfo, &endInfo);
		}
		frameBufferTransitAttachments(rp, beginInfo.getFramebuffer(), subpass);
		beginInfo.consumeSubpass();
		return true;
	}
	return false;
}

void commandBufferEndRenderPass (add_cref<ZRenderPassBeginInfo> beginInfo)
{
	const VkSubpassBeginInfo startInfo{ VK_STRUCTURE_TYPE_SUBPASS_BEGIN_INFO, nullptr, beginInfo.getContents() };
	const VkSubpassEndInfo endInfo{ VK_STRUCTURE_TYPE_SUBPASS_END_INFO, nullptr };

	ZCommandBuffer cmdBuffer = beginInfo.getCommandBuffer();
	ZDevice device = cmdBuffer.getParam<ZDevice>();
	add_cref<ZDeviceInterface> di = device.getInterface();
	ZRenderPass rp = beginInfo.getRenderPass();
	const int version = rp.getParam<int>();
	const uint32_t subpassCount = rp.getParam<ZDistType<SubpassCount, uint32_t>>();
	for (uint32_t i = (beginInfo.getSubpass() + 1u); i < subpassCount; ++i)
	{
		if (version == 1)
			VTF_CALL_CHECK(di.vkCmdNextSubpass, *cmdBuffer, beginInfo.getContents());
		else VTF_CALL_CHECK(di.vkCmdNextSubpass2, *cmdBuffer, &startInfo, &endInfo);
	}
	if (version == 1)
		VTF_CALL_CHECK(di.vkCmdEndRenderPass, *cmdBuffer);
	else VTF_CALL_CHECK(di.vkCmdEndRenderPass2, *cmdBuffer, &endInfo);
	frameBufferTransitAttachments(rp, beginInfo.getFramebuffer(), INVALID_UINT32, false);
}

void commandBufferBeginRendering(
	ZCommandBuffer cmd, uint32_t width, uint32_t height,
	std::initializer_list<add_cptr<std::vector<gpp::Attachment>>> attachments,
	std::optional<std::vector<VkClearValue>> clearColors,
	uint32_t viewMask, ZRenderingFlags renderingFlags)
{
	std::vector<gpp::Attachment> a;
	for (add_cptr<std::vector<gpp::Attachment>> x : attachments)
		a.insert(a.end(), x->begin(), x->end());
	commandBufferBeginRendering(cmd, width, height,
								a, clearColors, viewMask, renderingFlags);
}

void commandBufferBeginRendering (
	ZCommandBuffer cmd, uint32_t width, uint32_t height,
	add_cref<std::vector<gpp::Attachment>> attachments,
	std::optional<std::vector<VkClearValue>> clearColors,
	uint32_t viewMask, ZRenderingFlags renderingFlags)
{
	ASSERTMSG(attachments.size(), "There must be at least one attachment to perform rendering");
	const uint32_t			clearColorCount = clearColors.has_value() ? data_count(*clearColors) : 0u;
	add_cptr<VkClearValue>	clearColorsPtr	= clearColorCount ? data_or_null(*clearColors) : nullptr;

	const uint32_t colorAttachmentCount =
		uint32_t(std::count_if(attachments.begin(), attachments.end(),
				[](add_cref<gpp::Attachment> a) { return a.desc == gpp::AttachmentDesc::Color; }));

	std::vector<VkRenderingAttachmentInfo>
		colorInfos(colorAttachmentCount, VkRenderingAttachmentInfo(makeVkStruct()));

	for (uint32_t i = 0u, color = 0u; i < data_count(attachments); ++i)
	{
		add_cref<gpp::Attachment> a = attachments[i];
		const gpp::AttachmentDesc desc = a.desc;
		if (desc == gpp::AttachmentDesc::Color)
		{
			add_ref<VkRenderingAttachmentInfo> rai = colorInfos.at(color++);

			rai.imageView = a.view.handle();
			if (a.view.has_handle())
			{
				rai.imageLayout = imageGetLayout(imageViewGetImage(a.view));
				rai.loadOp		= a.loadOp;
				rai.storeOp		= a.storeOp;
			}
			else
			{
				rai.imageLayout	= VK_IMAGE_LAYOUT_UNDEFINED;
				rai.loadOp		= VK_ATTACHMENT_LOAD_OP_DONT_CARE;
				rai.storeOp		= VK_ATTACHMENT_STORE_OP_DONT_CARE;
			}
			rai.resolveMode				= VK_RESOLVE_MODE_NONE;
			rai.resolveImageView		= VK_NULL_HANDLE;
			rai.resolveImageLayout		= VK_IMAGE_LAYOUT_UNDEFINED;
			if (i < clearColorCount)	rai.clearValue = clearColorsPtr[i];
		}
		else
		{
			ASSERTFALSE(demangledName<gpp::AttachmentDesc>(), " of ", desc, " not supported yet");
		}
	}

	VkRenderingInfo rInfo = makeVkStruct();
	rInfo.flags					= renderingFlags();
	rInfo.renderArea			= makeRect2D(makeExtent2D(width, height));
	rInfo.layerCount			= 1u;
	rInfo.viewMask				= viewMask;
	rInfo.colorAttachmentCount	= colorAttachmentCount;
	rInfo.pColorAttachments		= data_or_null(colorInfos);
	rInfo.pDepthAttachment		= nullptr;
	rInfo.pStencilAttachment	= nullptr;

	add_cref<ZDeviceInterface> di = cmd.getParamRef<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdBeginRendering, *cmd, &rInfo);
}

void commandBufferEndRendering (ZCommandBuffer cmd)
{
	cmd.getParamRef<ZDevice>().getInterface().vkCmdEndRendering(*cmd);
}

void commandBufferSetRenderingInputAttachmentIndices (
	ZCommandBuffer cmd,
	add_cref<std::vector<uint32_t>> indices,
	add_cptr<std::vector<uint32_t>> pDepthInputAttachmentIndex,
	add_cptr<std::vector<uint32_t>> pStencilInputAttachmentIndex,
	std::optional<bool> useKHRversion)
{
	VkRenderingInputAttachmentIndexInfo riai = makeVkStruct();
	riai.colorAttachmentCount			= data_count(indices);
	riai.pColorAttachmentInputIndices	= indices.data();
	riai.pDepthInputAttachmentIndex		= pDepthInputAttachmentIndex ? pDepthInputAttachmentIndex->data() : nullptr;
	riai.pStencilInputAttachmentIndex	= pStencilInputAttachmentIndex ? pStencilInputAttachmentIndex->data() : nullptr;

	ZDevice device = cmd.getParam<ZDevice>();
	ZPhysicalDevice physDevice = device.getParam<ZPhysicalDevice>();

	if (useKHRversion.has_value())
	{
		if (*useKHRversion)
		{
			const auto pfn = DriverInitializer::getPlatformDeviceProc(
				PFN_vkCmdSetRenderingInputAttachmentIndicesKHR(), PFN_vkGetDeviceProcAddr(),
					*device, "vkCmdSetRenderingInputAttachmentIndicesKHR");
			ASSERTMSG(pfn != nullptr, "vkCmdSetRenderingInputAttachmentIndicesKHR must not be nullptr");
			(*pfn)(*cmd, &riai);
		}
		else
		{
			const auto pfn = DriverInitializer::getPlatformDeviceProc(
				PFN_vkCmdSetRenderingInputAttachmentIndices(), PFN_vkGetDeviceProcAddr(),
				*device, "vkCmdSetRenderingInputAttachmentIndices");
			ASSERTMSG(pfn != nullptr, "vkCmdSetRenderingInputAttachmentIndices must not be nullptr");
			(*pfn)(*cmd, &riai);
		}
	}
	else
	{
		add_cref<VkPhysicalDeviceProperties> props = deviceGetPhysicalProperties(physDevice);
		const uint32_t major = VK_VERSION_MAJOR(props.apiVersion);
		const uint32_t minor = VK_VERSION_MINOR(props.apiVersion);
		const bool KHR = major == 1u && minor < 4u;
		commandBufferSetRenderingInputAttachmentIndices(cmd, indices, pDepthInputAttachmentIndex, pStencilInputAttachmentIndex, KHR);
	}
}

void commandBufferSetRenderingAttachmentLocations (
	ZCommandBuffer cmd,	add_cref<std::vector<uint32_t>> locations,
	std::optional<bool> useKHRversion)
{
	VkRenderingAttachmentLocationInfo rali = makeVkStruct();
	rali.colorAttachmentCount = data_count(locations);
	rali.pColorAttachmentLocations = locations.data();

	ZDevice device = cmd.getParam<ZDevice>();
	ZPhysicalDevice physDevice = device.getParam<ZPhysicalDevice>();

	if (useKHRversion.has_value())
	{
		if (*useKHRversion)
		{
			const auto pfn = DriverInitializer::getPlatformDeviceProc(
				PFN_vkCmdSetRenderingAttachmentLocationsKHR(), PFN_vkGetDeviceProcAddr(),
				*device, "vkCmdSetRenderingAttachmentLocationsKHR");
			ASSERTMSG(pfn != nullptr, "vkCmdSetRenderingAttachmentLocationsKHR must not be nullptr");
			(*pfn)(*cmd, &rali);
		}
		else
		{
			const auto pfn = DriverInitializer::getPlatformDeviceProc(
				PFN_vkCmdSetRenderingAttachmentLocations(), PFN_vkGetDeviceProcAddr(),
				*device, "vkCmdSetRenderingAttachmentLocations");
			ASSERTMSG(pfn != nullptr, "vkCmdSetRenderingAttachmentLocations must not be nullptr");
			(*pfn)(*cmd, &rali);
		}
	}
	else
	{
		add_cref<VkPhysicalDeviceProperties> props = deviceGetPhysicalProperties(physDevice);
		const uint32_t major = VK_VERSION_MAJOR(props.apiVersion);
		const uint32_t minor = VK_VERSION_MINOR(props.apiVersion);
		const bool KHR = major == 1u && minor < 4u;
		commandBufferSetRenderingAttachmentLocations(cmd, locations, KHR);
	}
}

void commandBufferSetViewportAndScissor (ZCommandBuffer cmd, add_cref<Canvas::Swapchain> swapchain)
{
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdSetViewport, *cmd, 0u, 1u, &swapchain.viewport);
	VTF_CALL_CHECK(di.vkCmdSetScissor, *cmd, 0u, 1u, &swapchain.scissor);
}

void commandBufferSetDefaultDynamicStates (
	ZCommandBuffer			cmdBuffer,
	add_cref<VertexInput>	vertexInput,
	add_cref<VkViewport>	viewport,
	uint32_t				attachmentCount,
	add_cptr<VkRect2D>		pScissor)
{
	/*
	* VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE		vkCmdSetPrimitiveRestartEnable	1.4
	* VK_DYNAMIC_STATE_RASTERIZER_DISCARD_ENABLE	vkCmdSetRasterizerDiscardEnable	1.3
	* VK_DYNAMIC_STATE_CULL_MODE					vkCmdSetCullMode				1.3
	* VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE			vkCmdSetDepthTestEnable			1.3
	* VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE			vkCmdSetStencilTestEnable		1.3
	* VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE			vkCmdSetDepthBiasEnable			1.3
	* VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT			vkCmdSetViewportWithCount		1.3
	* VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT			vkCmdSetScissorWithCount		1.3
	* VK_DYNAMIC_STATE_POLYGON_MODE_EXT				vkCmdSetPolygonModeEXT			--
	* VK_DYNAMIC_STATE_RASTERIZATION_SAMPLES_EXT	vkCmdSetRasterizationSamplesEXT
	* VK_DYNAMIC_STATE_SAMPLE_MASK_EXT				vkCmdSetSampleMaskEXT
	* VK_DYNAMIC_STATE_ALPHA_TO_COVERAGE_ENABLE_EXT	vkCmdSetAlphaToCoverageEnableEXT
	* VK_DYNAMIC_STATE_COLOR_BLEND_ENABLE_EXT		vkCmdSetColorBlendEnableEXT
	* VK_DYNAMIC_STATE_COLOR_WRITE_MASK_EXT			vkCmdSetColorWriteMaskEXT
	* VK_DYNAMIC_STATE_VERTEX_INPUT_EXT				vkCmdSetVertexInputEXT
	*/
	ZDevice device = cmdBuffer.getParamRef<ZDevice>();

	const bool ext = [&] {
		add_cref<VkPhysicalDeviceProperties> props = deviceGetPhysicalProperties(device);
		const uint32_t major = VK_VERSION_MAJOR(props.apiVersion);
		const uint32_t minor = VK_VERSION_MINOR(props.apiVersion);
		return major == 1u && minor < 3u;
	}(); UNREF(ext);

	add_cref<ZDeviceInterface> di = device.getInterface();

	// VkPipelineVertexInputStateCreateInfo
	commandBufferBindVertexBuffers(cmdBuffer, vertexInput);
	commandBufferSetVertexInputEXT(cmdBuffer, vertexInput);

	// VkPipelineInputAssemblyStateCreateInfo
	if (di.vkCmdSetPrimitiveTopologyEXT)
		di.vkCmdSetPrimitiveTopologyEXT(*cmdBuffer, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);

	if (di.vkCmdSetPrimitiveRestartEnableEXT)
		di.vkCmdSetPrimitiveRestartEnableEXT(*cmdBuffer, VK_FALSE);

	// VkPipelineViewportStateCreateInfo
	if (di.vkCmdSetViewportWithCountEXT)
		di.vkCmdSetViewportWithCountEXT(*cmdBuffer, 1u, &viewport);
	if (di.vkCmdSetScissorWithCountEXT)
	{
		const VkRect2D scissor = pScissor
			? *pScissor
			: makeRect2D(uint32_t(viewport.width), uint32_t(viewport.height), int32_t(viewport.x), int32_t(viewport.y));
		di.vkCmdSetScissorWithCountEXT(*cmdBuffer, 1u, &scissor);
	}

	// VkPipelineRasterizationStateCreateInfo
	if (di.vkCmdSetDepthClampEnableEXT)
		di.vkCmdSetDepthClampEnableEXT(*cmdBuffer, VK_FALSE);
	if (di.vkCmdSetRasterizerDiscardEnableEXT)
		di.vkCmdSetRasterizerDiscardEnableEXT(*cmdBuffer, VK_FALSE);
	if (di.vkCmdSetPolygonModeEXT)
		di.vkCmdSetPolygonModeEXT(*cmdBuffer, VK_POLYGON_MODE_FILL);
	if (di.vkCmdSetCullModeEXT)
		di.vkCmdSetCullModeEXT(*cmdBuffer, VK_CULL_MODE_BACK_BIT);
	if (di.vkCmdSetFrontFaceEXT)
		di.vkCmdSetFrontFaceEXT(*cmdBuffer, VK_FRONT_FACE_CLOCKWISE);
	if (di.vkCmdSetDepthBiasEnableEXT)
		di.vkCmdSetDepthBiasEnableEXT(*cmdBuffer, VK_FALSE);

	// VkPipelineDepthStencilStateCreateInfo
	if (di.vkCmdSetDepthTestEnableEXT)
		di.vkCmdSetDepthTestEnableEXT(*cmdBuffer, VK_FALSE);
	if (di.vkCmdSetDepthWriteEnableEXT)
		di.vkCmdSetDepthWriteEnableEXT(*cmdBuffer, VK_FALSE);
	if (di.vkCmdSetStencilTestEnableEXT)
		di.vkCmdSetStencilTestEnableEXT(*cmdBuffer, VK_FALSE);

	// VkPipelineMultisampleStateCreateInfo
	if (di.vkCmdSetRasterizationSamplesEXT)
		di.vkCmdSetRasterizationSamplesEXT(*cmdBuffer, VK_SAMPLE_COUNT_1_BIT);
	if (di.vkCmdSetSampleMaskEXT)
		di.vkCmdSetSampleMaskEXT(*cmdBuffer, VK_SAMPLE_COUNT_1_BIT, makeQuickPtr(~0u));
	if (di.vkCmdSetAlphaToCoverageEnableEXT)
		di.vkCmdSetAlphaToCoverageEnableEXT(*cmdBuffer, VK_FALSE);

	// VkPipelineColorBlendAttachmentState
	{
		std::vector<VkBool32> blendEnables(attachmentCount, gpp::defaultBlendAttachmentState.blendEnable);
		std::vector<VkColorBlendEquationEXT> blendEqs(attachmentCount, makeColorBlendEquationExt(gpp::defaultBlendAttachmentState));
		std::vector<VkColorComponentFlags> blendWriteMasks(attachmentCount, gpp::defaultBlendAttachmentColorWriteMask);
		if (di.vkCmdSetColorBlendEnableEXT)
			di.vkCmdSetColorBlendEnableEXT(*cmdBuffer, 0u, attachmentCount, blendEnables.data());
		if (di.vkCmdSetColorBlendEquationEXT)
			di.vkCmdSetColorBlendEquationEXT(*cmdBuffer, 0u, attachmentCount, blendEqs.data());
		if (di.vkCmdSetColorWriteMaskEXT)
			di.vkCmdSetColorWriteMaskEXT(*cmdBuffer, 0u, attachmentCount, blendWriteMasks.data());
	}

	if (di.vkCmdSetConservativeRasterizationModeEXT)
		di.vkCmdSetConservativeRasterizationModeEXT(*cmdBuffer, VK_CONSERVATIVE_RASTERIZATION_MODE_DISABLED_EXT);
	if (di.vkCmdSetSampleLocationsEnableEXT)
		di.vkCmdSetSampleLocationsEnableEXT(*cmdBuffer, VK_FALSE);
	if (di.vkCmdSetProvokingVertexModeEXT)
		di.vkCmdSetProvokingVertexModeEXT(*cmdBuffer, VK_PROVOKING_VERTEX_MODE_FIRST_VERTEX_EXT);

	if (di.vkCmdSetTessellationDomainOriginEXT)
		di.vkCmdSetTessellationDomainOriginEXT(*cmdBuffer, VK_TESSELLATION_DOMAIN_ORIGIN_UPPER_LEFT);
}

void commandBufferDrawIndirect (ZCommandBuffer cmd, ZBuffer buffer)
{
	const type_index_with_default type = buffer.getParam<type_index_with_default>();
	ASSERTMSG((type == type_index_with_default::make<VkDrawIndirectCommand>()
               || type == type_index_with_default::make<VkDrawIndirectCommand[1]>()),
			  "Buffer must be of type VkDrawIndirectCommand or VkDrawIndirectCommand[]");
	ASSERTMSG((buffer.getParamRef<VkBufferCreateInfo>().usage & VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT),
			  "Buffer must created with usage bit VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT set");
	const VkDeviceSize size = bufferGetSize(buffer);
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdDrawIndirect, *cmd, *buffer, 0u, uint32_t(size / sizeof(VkDrawIndirectCommand)),
										uint32_t(sizeof(VkDrawIndirectCommand)));
}

void commandBufferDrawIndexedIndirect (ZCommandBuffer cmd, ZBuffer buffer)
{
	const type_index_with_default type = buffer.getParam<type_index_with_default>();
	ASSERTMSG((type == type_index_with_default::make<VkDrawIndexedIndirectCommand>()
               || type == type_index_with_default::make<VkDrawIndexedIndirectCommand[1]>()),
			  "Buffer must be of type VkDrawIndexedIndirectCommand or VkDrawIndexedIndirectCommand[]");
	ASSERTMSG((buffer.getParamRef<VkBufferCreateInfo>().usage & VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT),
			  "Buffer must created with usage bit VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT set");
	const VkDeviceSize size = bufferGetSize(buffer);
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdDrawIndexedIndirect, *cmd, *buffer, 0u, uint32_t(size / sizeof(VkDrawIndexedIndirectCommand)),
												uint32_t(sizeof(VkDrawIndexedIndirectCommand)));
}

void commandBufferResetQueryPool (ZCommandBuffer cmd, ZQueryPool queryPool)
{
	const uint32_t queryCount = queryPool.getParam<uint32_t>();
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdResetQueryPool, *cmd, *queryPool, 0u, queryCount);
}

ZQueryPoolBeginInfo commandBufferBeginQuery (ZCommandBuffer cmd, ZQueryPool pool, uint32_t query, VkQueryControlFlags flags)
{
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdBeginQuery, *cmd, *pool, query, flags);
	return { cmd, pool, query };
}

void commandBufferEndQuery (add_cref<ZQueryPoolBeginInfo> queryPoolBeginInfo)
{
	add_cref<ZDeviceInterface> di = queryPoolBeginInfo.cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdEndQuery, *queryPoolBeginInfo.cmd, *queryPoolBeginInfo.pool, queryPoolBeginInfo.query);
}

void commandBufferClearColorImage (ZCommandBuffer cmd, ZImage image, add_cref<VkClearColorValue> clearValue, VkImageLayout finalLayout)
{
	commandBufferClearColorImage(cmd, image, clearValue, imageMakeSubresourceRange(image), finalLayout);
}

void commandBufferClearColorImage (ZCommandBuffer cmd, ZImage image,
								   add_cref<VkClearColorValue> clearValue,
								   add_cref<VkImageSubresourceRange> range,
								   VkImageLayout finalLayout)
{
	ZImageMemoryBarrier prepare(image, VK_ACCESS_NONE, VK_ACCESS_TRANSFER_WRITE_BIT,
								VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, range);
	ZImageMemoryBarrier verify(image, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_NONE,
								finalLayout, range);
	commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, prepare);
	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdClearColorImage, *cmd, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearValue, 1u, &range);
	commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, verify);
}

void commandBufferBlitImageWithBarriers(ZCommandBuffer cmd, ZImage srcImage, ZImage dstImage,
	VkAccessFlags srcImgSrcAccess, VkAccessFlags dstImgDstAccess, VkPipelineStageFlags srcStage,
	VkPipelineStageFlags dstStage, VkImageLayout dstLayout, VkFilter filter)
{
	const VkImageLayout srcLayout = imageGetLayout(srcImage);

	ZImageMemoryBarrier	srcPreBlit(srcImage, srcImgSrcAccess, VK_ACCESS_TRANSFER_READ_BIT,
									VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	ZImageMemoryBarrier	dstPreBlit(dstImage, VK_ACCESS_NONE, VK_ACCESS_TRANSFER_WRITE_BIT,
									VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

	ZImageMemoryBarrier	srcPostBlit(srcImage, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_NONE, srcLayout);
	ZImageMemoryBarrier	dstPostBlit(dstImage, VK_ACCESS_TRANSFER_WRITE_BIT, dstImgDstAccess,  dstLayout);

	commandBufferPipelineBarriers(cmd, srcStage, VK_PIPELINE_STAGE_TRANSFER_BIT, srcPreBlit, dstPreBlit);
	commandBufferBlitImage(cmd, srcImage, dstImage, filter);
	commandBufferPipelineBarriers(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, dstStage, srcPostBlit, dstPostBlit);
}

void commandBufferBlitImage (ZCommandBuffer cmd, ZImage srcImage, ZImage dstImage, VkFilter filter)
{
	commandBufferBlitImage(cmd, srcImage, dstImage,
						   imageMakeSubresourceLayers(srcImage), imageMakeSubresourceLayers(dstImage),
						   filter);
}

void commandBufferBlitImage (ZCommandBuffer cmd, ZImage srcImage, ZImage dstImage,
							 VkImageSubresourceLayers srcSubresource, VkImageSubresourceLayers dstSubresource, VkFilter filter)
{
	VkImageBlit				blitRegion{};
	add_cref<VkExtent3D>	srcImageExtent = srcImage.getParamRef<VkImageCreateInfo>().extent;
	add_cref<VkExtent3D>	dstImageExtent = dstImage.getParamRef<VkImageCreateInfo>().extent;

	blitRegion.srcSubresource	= srcSubresource;
	blitRegion.dstSubresource	= dstSubresource;
	// blitRegion.srcOffsets[0] = blitRegion.dstOffsets[0] = 0 default zero initialized
	blitRegion.srcOffsets[1].z = blitRegion.dstOffsets[1].z = 1;
	blitRegion.srcOffsets[1].x = make_signed(srcImageExtent.width);
	blitRegion.srcOffsets[1].y = make_signed(srcImageExtent.height);
	blitRegion.dstOffsets[1].x = make_signed(dstImageExtent.width);
	blitRegion.dstOffsets[1].y = make_signed(dstImageExtent.height);

	add_cref<ZDeviceInterface> di = cmd.getParam<ZDevice>().getInterface();
	VTF_CALL_CHECK(di.vkCmdBlitImage, *cmd,
				   *srcImage, imageGetLayout(srcImage),
				   *dstImage, imageGetLayout(dstImage),
                   1u, &blitRegion,
				   filter);
}

void commandBufferMakeImagePresentationReady (ZCommandBuffer cmdBuffer, ZImage image,
											  VkAccessFlags srcAccess, VkAccessFlags dstAccess,
											  VkPipelineStageFlags srcStageMask, VkPipelineStageFlags dstStageMask)
{
	ZImageMemoryBarrier			preparePresent	(image, srcAccess, dstAccess, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
	commandBufferPipelineBarriers(cmdBuffer, srcStageMask, dstStageMask, preparePresent);
}

OneShotCommandBuffer::OneShotCommandBuffer (ZCommandPool pool)
	: m_submitted		(false)
	, m_commandBuffer	(createCommandBuffer(pool))
	, submitted			(m_submitted)
	, commandBuffer		(m_commandBuffer)
	, commandPool		(m_commandBuffer.getParamRef<ZCommandPool>())
{
	commandBufferBegin(m_commandBuffer);
}

OneShotCommandBuffer::OneShotCommandBuffer (ZDevice device, ZQueue queue)
	: OneShotCommandBuffer(createCommandPool(device, queue))
{
}

VkResult OneShotCommandBuffer::endRecordingAndSubmit (bool enableException, ZFence hintFence, uint64_t timeout)
{
	VkResult res = VK_SUCCESS;

	if (m_submitted) {
		return res;
	}

	try {
		m_submitted = true;
		commandBufferEnd(m_commandBuffer);
		commandBufferSubmitAndWait(m_commandBuffer, hintFence, timeout);
	}
	catch (add_cref<ZVulkanResultException> e)
	{
		std::cout << e.what() << std::endl;
		res = e.getResult();
		if (enableException)
			throw;
	}
	catch (add_cref<std::exception> e)
	{
		std::cout << e.what() << std::endl;
		if (enableException)
			throw;
	}
	return res;
}

std::unique_ptr<OneShotCommandBuffer> createOneShotCommandBuffer (ZCommandPool commandPool)
{
	std::unique_ptr<OneShotCommandBuffer> u(new OneShotCommandBuffer(commandPool));
	return u;
}

} // namespace vtf
