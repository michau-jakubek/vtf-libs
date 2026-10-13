#include "vtfZPipeline.hpp"
#include "vtfStructUtils.hpp"
#include "vtfBacktrace.hpp"
#include "vtfZImage.hpp"
#include "demangle.hpp"
#include "vtfZRenderPass2.hpp"

#include <array>
#include <iostream>
#include <numeric>

namespace vtf
{

VkPipelineInputAssemblyStateCreateInfo  makeInputAssemblyStateCreateInfo ()
{
	VkPipelineInputAssemblyStateCreateInfo assemblyState = makeVkStruct();
	assemblyState.topology	= VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	assemblyState.primitiveRestartEnable = VK_FALSE;
	return assemblyState;
}

VkPipelineVertexInputStateCreateInfo makeVertexInputStateCreateInfo ()
{
	VkPipelineVertexInputStateCreateInfo vertexInputState = makeVkStruct();
	return vertexInputState;
}

VkPipelineTessellationStateCreateInfo makeTessellationStateCreateInfo ()
{
	VkPipelineTessellationStateCreateInfo tessellationState = makeVkStruct();
	tessellationState.flags = 0;
	tessellationState.patchControlPoints = 0;
	return tessellationState;
}

VkPipelineViewportStateCreateInfo makeViewportStateCreateInfo ()
{
	VkPipelineViewportStateCreateInfo	viewportState = makeVkStruct();
	viewportState.viewportCount	= 1u;
	viewportState.scissorCount	= 1u;
	return viewportState;
}

VkPipelineRasterizationStateCreateInfo makeRasterizationCreateInfo ()
{
	VkPipelineRasterizationStateCreateInfo rasterizationState = makeVkStruct();
	rasterizationState.depthClampEnable			= VK_FALSE;
	rasterizationState.rasterizerDiscardEnable	= VK_FALSE;
	rasterizationState.polygonMode				= VK_POLYGON_MODE_FILL;
	rasterizationState.lineWidth				= 1.0f;
	rasterizationState.rasterizerDiscardEnable	= VK_FALSE;
	rasterizationState.cullMode					= VK_CULL_MODE_BACK_BIT;
	rasterizationState.frontFace				= VK_FRONT_FACE_CLOCKWISE;
	rasterizationState.depthBiasEnable			= VK_FALSE;
	return rasterizationState;
}

VkPipelineMultisampleStateCreateInfo makeMultisampleStateCreateInfo ()
{
	VkPipelineMultisampleStateCreateInfo multisampleState = makeVkStruct();
	multisampleState.sampleShadingEnable	= VK_FALSE;
	multisampleState.rasterizationSamples	= VK_SAMPLE_COUNT_1_BIT;
	return multisampleState;
}

VkPipelineDepthStencilStateCreateInfo makeDepthStencilStateCreateInfo ()
{
	VkPipelineDepthStencilStateCreateInfo	depthStencilState = makeVkStruct();
	depthStencilState.depthTestEnable		= VK_FALSE;
	depthStencilState.depthWriteEnable		= VK_FALSE;
	depthStencilState.depthCompareOp		= VK_COMPARE_OP_LESS;
	depthStencilState.depthBoundsTestEnable	= VK_FALSE;
	depthStencilState.minDepthBounds		= 0.0f;
	depthStencilState.maxDepthBounds		= 1.0f;
	depthStencilState.stencilTestEnable		= VK_FALSE;
	return depthStencilState;
}

VkPipelineColorBlendStateCreateInfo makeBlendStateCreateInfo ()
{
	VkPipelineColorBlendStateCreateInfo colorBlending = makeVkStruct();
	colorBlending.logicOpEnable		= VK_FALSE;
	colorBlending.logicOp			= VK_LOGIC_OP_COPY;
	colorBlending.attachmentCount	= 0u;
	colorBlending.pAttachments		= nullptr;
	colorBlending.blendConstants[0]	= 0.0f;
	colorBlending.blendConstants[1] = 0.0f;
	colorBlending.blendConstants[2] = 0.0f;
	colorBlending.blendConstants[3] = 0.0f;
	return colorBlending;
}

VkPipelineDynamicStateCreateInfo makeDynamicStateCreateInfo ()
{
	return makeVkStructT<VkPipelineDynamicStateCreateInfo>();
}

VkGraphicsPipelineCreateInfo makePipelineCreateInfo ()
{
	return makeVkStructT<VkGraphicsPipelineCreateInfo>();
}

typedef std::map<VkShaderStageFlagBits, add_ptr<ZSpecializationInfo>> SpecializationInfoPerStageMap;

struct GraphicPipelineSettings
{
	ZPipelineLayout		m_layout;
	ZRenderPass			m_renderPass;
	ZPipelineCache		m_pipelineCache;

	SpecializationInfoPerStageMap						m_shaderPerStageSpecs;
	std::vector<VkPipelineShaderStageCreateInfo>		m_shaderStages;
	std::vector<VkSpecializationInfo>					m_shaderSpecs;
	VkPipelineInputAssemblyStateCreateInfo				m_assemblyState;
	ZPipelineVertexInputStateCreateInfo					m_zVertexInputState;
	VkPipelineVertexInputStateCreateInfo				m_vertexInputState;
	VkPipelineTessellationStateCreateInfo				m_tessellationState;

	VkViewport											m_viewport;
	VkRect2D											m_scissor;
	VkPipelineViewportStateCreateInfo					m_viewportState;

	VkPipelineRasterizationStateCreateInfo				m_rasterizationState;
	VkPipelineMultisampleStateCreateInfo				m_multisampleState;
	VkPipelineDepthStencilStateCreateInfo				m_depthStencilState;

	std::vector<VkPipelineColorBlendAttachmentState>	m_blendAttachments;
	VkPipelineColorBlendStateCreateInfo					m_blendState;

	std::array<VkDynamicState, 55>						m_dynamicStates;
	VkPipelineDynamicStateCreateInfo					m_dynamicState;

	VkGraphicsPipelineCreateInfo						m_createInfo;

	std::vector<gpp::Attachment>						m_drAttachments;
	std::vector<uint32_t>								m_drAttachmentLocations;
	std::vector<uint32_t>								m_drInputAttachmentIndices;
	uint32_t											m_drViewMask;

	GraphicPipelineSettings (ZPipelineLayout layout);
	auto findShader (VkShaderStageFlagBits stage) -> std::vector<VkPipelineShaderStageCreateInfo>::iterator;
	uint32_t containsDynamicState (VkDynamicState dynamicState) const;
	void updateShaderSpecs ();
};

GraphicPipelineSettings::GraphicPipelineSettings (ZPipelineLayout layout)
	: m_layout				(layout)
	, m_renderPass			()
	, m_pipelineCache		()
	, m_shaderPerStageSpecs	()
	, m_shaderStages		()
	, m_shaderSpecs			()
	, m_assemblyState		(makeInputAssemblyStateCreateInfo())
	, m_zVertexInputState	()
	, m_vertexInputState	(makeVertexInputStateCreateInfo())
	, m_tessellationState	(makeTessellationStateCreateInfo())
	, m_viewport			(makeViewport(0, 0))
	, m_scissor				(makeRect2D(0, 0))
	, m_viewportState		(makeViewportStateCreateInfo())
	, m_rasterizationState	(makeRasterizationCreateInfo())
	, m_multisampleState	(makeMultisampleStateCreateInfo())
	, m_depthStencilState	(makeDepthStencilStateCreateInfo())
	, m_blendAttachments	()
	, m_blendState			(makeBlendStateCreateInfo())
	, m_dynamicStates		()
	, m_dynamicState		(makeDynamicStateCreateInfo())
	, m_createInfo			(makePipelineCreateInfo())
	, m_drAttachments				()
	, m_drAttachmentLocations		()
	, m_drInputAttachmentIndices	()
	, m_drViewMask					(0u)
{
}

auto GraphicPipelineSettings::findShader (VkShaderStageFlagBits stage)
	-> std::vector<VkPipelineShaderStageCreateInfo>::iterator
{
	return std::find_if(m_shaderStages.begin(), m_shaderStages.end(),
						[&](const VkPipelineShaderStageCreateInfo& info){ return info.stage == stage; });
}

uint32_t GraphicPipelineSettings::containsDynamicState (VkDynamicState dynamicState) const
{
	uint32_t i = 0u;
	while (i < m_dynamicState.dynamicStateCount && m_dynamicStates[i] != dynamicState) { i = i + 1u; }
	return (i < m_dynamicState.dynamicStateCount)
			? (m_dynamicState.dynamicStateCount)
			  ? (i)
			  : INVALID_UINT32
			: INVALID_UINT32;
}

void GraphicPipelineSettings::updateShaderSpecs ()
{
	uint32_t stageIndex = 0u;
	m_shaderSpecs.resize(m_shaderStages.size());
	for (add_ref<VkPipelineShaderStageCreateInfo> stage : m_shaderStages)
	{
		auto spec = m_shaderPerStageSpecs.find(stage.stage);
		if (spec != m_shaderPerStageSpecs.end() && spec->second != nullptr && !spec->second->empty())
		{
			m_shaderSpecs.at(stageIndex) = spec->second->operator()();
			stage.pSpecializationInfo = &m_shaderSpecs.data()[stageIndex];
			stageIndex = stageIndex + 1u;
		}
		else
		{
			stage.pSpecializationInfo = nullptr;
		}
	}
}
std::shared_ptr<GraphicPipelineSettings> makeGraphicsPipelineSettings (ZPipelineLayout layout)
{
	return std::make_shared<GraphicPipelineSettings>(layout);
}

static void dumpVkRenderingInputAttachmentIndexInfo (
	add_cptr<VkRenderingInputAttachmentIndexInfo> p,
	add_ref<std::ostream> str, uint32_t indent)
{
	const std::string spaces(indent, ' ');
	str << spaces << "VkRenderingInputAttachmentIndexInfo" << std::endl;
	str << spaces << "   colorAttachmentCount: " << p->colorAttachmentCount << std::endl;
	str << spaces << "   pColorAttachmentInputIndices: ";
	if (p->pColorAttachmentInputIndices)
	{
		str << '[';
		for (uint32_t i = 0; i < p->colorAttachmentCount; ++i)
		{
			if (i) str << ", ";
			str << p->pColorAttachmentInputIndices[i];
		}
		str << ']' << std::endl;
	}
	else str << "null" << std::endl;
	str << spaces << "   pNext: " << p->pNext << std::endl;
}
static void dumpVkRenderingAttachmentLocationInfo (
	add_cptr<VkRenderingAttachmentLocationInfo> p,
	add_ref<std::ostream> str, uint32_t indent)
{
	const std::string spaces(indent, ' ');
	str << spaces << "VkRenderingAttachmentLocationInfo" << std::endl;
	str << spaces << "   colorAttachmentCount: " << p->colorAttachmentCount << std::endl;
	str << spaces << "   pColorAttachmentInputIndices: ";
	if (p->pColorAttachmentLocations)
	{
		str << '[';
		for (uint32_t i = 0; i < p->colorAttachmentCount; ++i)
		{
			if (i) str << ", ";
			str << p->pColorAttachmentLocations[i];
		}
		str << ']' << std::endl;
	}
	else str << "null" << std::endl;
	str << spaces << "   pNext: " << p->pNext << std::endl;
}
static void dumpVkPipelineRenderingCreateInfo(
	add_cptr<VkPipelineRenderingCreateInfo> p,
	add_ref<std::ostream> str, uint32_t indent)
{
	const std::string spaces(indent, ' ');
	auto writeFormat = [&](VkFormat f) -> add_ref<std::ostream> {
		if (VK_FORMAT_UNDEFINED == f)
			str << "VK_FORMAT_UNDEFINED";
		else str << formatGetInfo(f).name;
		return str;
	};
	str << spaces << "VkPipelineRenderingCreateInfo" << std::endl;
	str << spaces << "   colorAttachmentCount: " << p->colorAttachmentCount << std::endl;
	str << spaces << "   pColorAttachmentFormats: ";
	if (p->pColorAttachmentFormats)
	{
		str << '[';
		for (uint32_t i = 0; i < p->colorAttachmentCount; ++i)
		{
			if (i) str << ", ";
			writeFormat(p->pColorAttachmentFormats[i]);
		}
		str << ']';
	}
	else str << "null";
	str << std::endl;

	str << spaces << "   depthAttachmentFormat: "; writeFormat(p->depthAttachmentFormat); str << std::endl;
	str << spaces << "   stencilAttachmentFormat: "; writeFormat(p->stencilAttachmentFormat); str << std::endl;
	str << spaces << "   viewMask: " << p->viewMask << std::endl;
	str << spaces << "   pNext: " << p->pNext << std::endl;
}

static void dumpPipelineCreateInfoPNext(void_cptr p, VkStructureType sType, add_ref<std::ostream> str, uint32_t indent)
{
	if (VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO == sType)
		dumpVkPipelineRenderingCreateInfo(static_cast<add_cptr<VkPipelineRenderingCreateInfo>>(p), str, indent);
	if (VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_LOCATION_INFO == sType)
		dumpVkRenderingAttachmentLocationInfo(static_cast<add_cptr<VkRenderingAttachmentLocationInfo>>(p), str, indent);
	if (VK_STRUCTURE_TYPE_RENDERING_INPUT_ATTACHMENT_INDEX_INFO == sType)
		dumpVkRenderingInputAttachmentIndexInfo(static_cast<add_cptr<VkRenderingInputAttachmentIndexInfo>>(p), str, indent);
}

static void dumpPipeline (VkPipeline pipeline, add_cref<VkGraphicsPipelineCreateInfo> info, add_ref<std::ostream> str)
{
	if (0 == getGlobalAppFlags().verbose)
		return;

	std::cout << "[INFO] created pipeline " << pipeline << ", pNext: " << info.pNext << std::endl;
	if (info.pNext)
	{
		void_cptr pNext = info.pNext;
		while (pNext)
		{
			add_cptr<VkBaseInStructure> p = static_cast<add_cptr<VkBaseInStructure>>(pNext);
			dumpPipelineCreateInfoPNext(pNext, p->sType, str, 4u);
			pNext = p->pNext;
		}
	}
}

ZPipeline createGraphicsPipeline (GraphicPipelineSettings& settings)
{
	VkGraphicsPipelineCreateInfo& info = settings.m_createInfo;

	settings.m_vertexInputState	= settings.m_zVertexInputState();

	settings.updateShaderSpecs();
	info.stageCount				= static_cast<uint32_t>(settings.m_shaderStages.size());
	info.pStages				= settings.m_shaderStages.data();

	info.pVertexInputState		= &settings.m_vertexInputState;
	info.pInputAssemblyState	= &settings.m_assemblyState;

	if ((settings.findShader(VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT) != settings.m_shaderStages.end())
		|| (settings.findShader(VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT) != settings.m_shaderStages.end()))
	{
		info.pTessellationState = &settings.m_tessellationState;
	}

	if (settings.containsDynamicState(VK_DYNAMIC_STATE_VIEWPORT) == INVALID_UINT32)
	{
		settings.m_viewportState.pViewports		= &settings.m_viewport;
	}
	if (settings.containsDynamicState(VK_DYNAMIC_STATE_SCISSOR) == INVALID_UINT32)
	{
		settings.m_viewportState.pScissors		= &settings.m_scissor;
		clampScissorToViewport(settings.m_viewport, settings.m_scissor);
	}
	info.pViewportState			= &settings.m_viewportState;

	info.pRasterizationState	= &settings.m_rasterizationState;
	info.pMultisampleState		= &settings.m_multisampleState;
	info.pDepthStencilState		= &settings.m_depthStencilState;

	const uint32_t colorAttachmentCount =
		settings.m_renderPass
			? renderPassSubpassGetColorAttachmentCount(settings.m_renderPass, settings.m_createInfo.subpass)
			: uint32_t(std::count_if(settings.m_drAttachments.begin(), settings.m_drAttachments.end(),
				[](add_cref<gpp::Attachment> a) { return a.desc == gpp::AttachmentDesc::Color; }));

	if (settings.m_blendAttachments.size() < colorAttachmentCount)
	{
		settings.m_blendAttachments.resize(colorAttachmentCount, gpp::defaultBlendAttachmentState);
	}
	settings.m_blendState.attachmentCount	= data_count(settings.m_blendAttachments);
	settings.m_blendState.pAttachments		= data_or_null(settings.m_blendAttachments);
	info.pColorBlendState					= &settings.m_blendState;

	if (settings.m_dynamicState.dynamicStateCount)
	{
		settings.m_dynamicState.pDynamicStates	= settings.m_dynamicStates.data();
		info.pDynamicState						= &settings.m_dynamicState;
	}

	if (settings.m_layout.getParam<bool>(/*enableDescriptorBuffer*/))
	{
		info.flags |= VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT;
	}

	PNextChain chain, drChain;
	std::vector<VkFormat> drFormats;
	VkRenderingAttachmentLocationInfo	rali = makeVkStruct();
	VkRenderingInputAttachmentIndexInfo riai = makeVkStruct();
	VkPipelineRenderingCreateInfo		drInfo = makeVkStruct();
	
	if (false == settings.m_renderPass.has_handle())
	{
		drFormats.resize(colorAttachmentCount, VK_FORMAT_UNDEFINED);
		for (uint32_t i = 0u, color = 0u; i < data_count(settings.m_drAttachments); ++i)
		{
			add_cref<gpp::Attachment> l(settings.m_drAttachments[i]);
			//const uint32_t index = l.index == INVALID_UINT32 ? i : l.index;
			if (l.desc == gpp::AttachmentDesc::Color)
			{
				if (l.view.has_handle())
				{
					drFormats[color] = imageGetFormat(imageViewGetImage(l.view));
				}
				color = color + 1u;
			}
			else
			{
				ASSERTFALSE(demangledName<gpp::AttachmentDesc>(), " of ", l.desc, " not supported yet");
			}
		}

		drInfo.viewMask					= settings.m_drViewMask;
		drInfo.colorAttachmentCount		= colorAttachmentCount;
		drInfo.pColorAttachmentFormats	= drFormats.data();
		drInfo.depthAttachmentFormat	= VK_FORMAT_UNDEFINED;
		drInfo.stencilAttachmentFormat	= VK_FORMAT_UNDEFINED;
		chain.append(&drInfo);
	}

	if (settings.m_drAttachmentLocations.size())
	{
		rali.colorAttachmentCount = data_count(settings.m_drAttachmentLocations);
		rali.pColorAttachmentLocations = settings.m_drAttachmentLocations.data();
		drChain.append(&rali);
		chain.append(&rali);
	}
	if (settings.m_drInputAttachmentIndices.size())
	{
		riai.colorAttachmentCount = data_count(settings.m_drInputAttachmentIndices);
		riai.pColorAttachmentInputIndices = settings.m_drInputAttachmentIndices.data();
		drChain.append(&riai);
		chain.append(&riai);
	}
	if (settings.m_drAttachmentLocations.size() || settings.m_drInputAttachmentIndices.size())
	{
		drInfo.pNext = drChain.release();
	}


	info.pNext				= chain.release();
	info.layout				= *settings.m_layout;
	info.renderPass			= settings.m_renderPass ? *settings.m_renderPass : VK_NULL_HANDLE;
	info.basePipelineHandle	= VK_NULL_HANDLE;
	info.basePipelineIndex	= -1;

	VkPipeline					pipelineHandle	= VK_NULL_HANDLE;
	VkPipelineCache				pipelineCache	= settings.m_pipelineCache.has_handle()
													? *settings.m_pipelineCache
													: VkPipelineCache(VK_NULL_HANDLE);
	ZDevice						device			= settings.m_layout.getParam<ZDevice>();
	add_cref<ZDeviceInterface>	di				= device.getInterface();
	auto						callbacks		= settings.m_layout.getParam<VkAllocationCallbacksPtr>();
	const VkResult				createStatus	=
		VTF_CALL_CHECK(di.vkCreateGraphicsPipelines,
							*device,
							pipelineCache,
							1u, &info,
							callbacks,
							&pipelineHandle);
	dumpPipeline(pipelineHandle, info, std::cout);

	VKASSERT(createStatus);

	return ZPipeline::create(pipelineHandle, device, callbacks, settings.m_layout,
							 settings.m_renderPass, VK_PIPELINE_BIND_POINT_GRAPHICS, info.flags,
							 {/*ray-tracing shaders*/}, {/*uint32_t:ray-tracing pipeline shader group order*/},
							 {/*uint32_t:rau-tracing pipeline shader group count*/});
}

void updateSettings (add_ref<GraphicPipelineSettings>) { /* end of template recursion */ }

void updateKnownSettings (add_ref<GraphicPipelineSettings>, gpp::Nope)
{
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, ZPipelineCreateFlags createFlags)
{
	settings.m_createInfo.flags = createFlags();
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, ZShaderModule shaderModule)
{
	if (false == shaderModule.has_handle()) return;
	const VkShaderStageFlagBits stage = shaderModule.getParam<VkShaderStageFlagBits>();
	auto i = settings.findShader(stage);
	if (i != settings.m_shaderStages.end())
	{
		i->module	= *shaderModule;
		i->pName	= shaderModule.getParamRef<std::string>().c_str();
	}
	else
	{
		VkPipelineShaderStageCreateInfo shaderStageInfo{};
		shaderStageInfo.sType	= VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		shaderStageInfo.stage	= stage;
		shaderStageInfo.module	= *shaderModule;
		shaderStageInfo.pName	= shaderModule.getParamRef<std::string>().c_str();
		settings.m_shaderStages.emplace_back(shaderStageInfo);
	}
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings,
							add_cref<gpp::BlendAttachmentState> blendAttachmentState)
{
	const uint32_t attachment = blendAttachmentState.get().first;
	settings.m_blendAttachments.resize((attachment + 1u), gpp::defaultBlendAttachmentState);
	settings.m_blendAttachments.at(attachment) = blendAttachmentState.get().second;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings,
							add_cref<std::vector<gpp::BlendAttachmentState>> blendAttachmentStates)
{
	const auto itMax = std::max_element(blendAttachmentStates.begin(), blendAttachmentStates.end(),
		[](add_cref<gpp::BlendAttachmentState> lhs, add_cref<gpp::BlendAttachmentState> rhs) {
			return lhs.get().first < rhs.get().first; });
	const uint32_t maxAttachment = itMax->get().first;
	settings.m_blendAttachments.resize(
		std::max((maxAttachment + 1u), data_count(settings.m_blendAttachments)), gpp::defaultBlendAttachmentState);
	for (add_cref<gpp::BlendAttachmentState> state : blendAttachmentStates)
		settings.m_blendAttachments[state.get().first] = state.get().second;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::BlendConstants> blendConstants)
{
	settings.m_blendState.blendConstants[0] = blendConstants.get()[0];
	settings.m_blendState.blendConstants[1] = blendConstants.get()[1];
	settings.m_blendState.blendConstants[2] = blendConstants.get()[2];
	settings.m_blendState.blendConstants[3] = blendConstants.get()[3];
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::SpecConstants> specConstants)
{
	settings.m_shaderPerStageSpecs[specConstants.get().first] = &specConstants.get().second;
}

void updateKnownSettings(add_ref<GraphicPipelineSettings> settings, add_cref<gpp::PrimitiveRestart> primitiveRestartEnable)
{
	settings.m_assemblyState.primitiveRestartEnable = primitiveRestartEnable ? VK_TRUE : VK_FALSE;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, ZRenderPass renderPass)
{
	settings.m_renderPass = renderPass;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, ZPipelineCache pipelineCache)
{
	settings.m_pipelineCache = pipelineCache;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::Attachment> drAttachment)
{
	settings.m_drAttachments.push_back(drAttachment);
}

void updateKnownSettings(add_ref<GraphicPipelineSettings> settings, add_cref<gpp::RenderingAttachmentLocations> locations)
{
	if (locations)
		settings.m_drAttachmentLocations = *locations;
	else settings.m_drAttachmentLocations.clear();
}

void updateKnownSettings(add_ref<GraphicPipelineSettings> settings, add_cref<gpp::RenderingInpuAttachmentIndices> indices)
{
	if (indices)
		settings.m_drInputAttachmentIndices = *indices;
	else settings.m_drInputAttachmentIndices.clear();
}

void updateKnownSettings(add_ref<GraphicPipelineSettings> settings, add_cref<gpp::RasterizerDiscardEnable> enable)
{
	settings.m_rasterizationState.rasterizerDiscardEnable = enable ? VK_TRUE : VK_FALSE;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<std::vector<gpp::Attachment>>	drAttachments)
{
	settings.m_drAttachments.insert(
		settings.m_drAttachments.end(), drAttachments.begin(), drAttachments.end());
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::ViewMask> drViewMask)
{
	settings.m_drViewMask = drViewMask;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<VertexBinding> vertexBinding)
{
	settings.m_zVertexInputState.swap(ZPipelineVertexInputStateCreateInfo(vertexBinding));
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<VertexInput> vertexInput)
{
	settings.m_zVertexInputState.swap(ZPipelineVertexInputStateCreateInfo(vertexInput));
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, VkPrimitiveTopology topology)
{
	settings.m_assemblyState.topology = topology;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::PatchControlPoints> patchControlPoints)
{
	settings.m_tessellationState.patchControlPoints = patchControlPoints;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, VkDynamicState dynamicState)
{
	if (settings.containsDynamicState(dynamicState) == INVALID_UINT32)
	{
		settings.m_dynamicStates[settings.m_dynamicState.dynamicStateCount++] = dynamicState;
	}
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::ViewportCount> viewportCount)
{
	settings.m_viewportState.viewportCount = viewportCount;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::ScissorCount> scissorCount)
{
	settings.m_viewportState.scissorCount = scissorCount;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, VkPolygonMode polygonMode)
{
	settings.m_rasterizationState.polygonMode = polygonMode;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::LineWidth> lineWidth)
{
	settings.m_rasterizationState.lineWidth = lineWidth;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, VkCullModeFlagBits cullMode)
{
	settings.m_rasterizationState.cullMode = cullMode;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, VkFrontFace frontFace)
{
	settings.m_rasterizationState.frontFace = frontFace;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, VkSampleCountFlagBits sampleCount)
{
	settings.m_multisampleState.rasterizationSamples = sampleCount;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<VkExtent2D> extent)
{
	settings.m_viewport = makeViewport(extent.width, extent.height);
	settings.m_scissor	= makeRect2D(extent.width, extent.height);
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<VkRect2D> scissor)
{
	settings.m_scissor = scissor;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<VkViewport> vieport)
{
	settings.m_viewport = vieport;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::DepthTestEnable> enableDepthTest)
{
	settings.m_depthStencilState.depthTestEnable = enableDepthTest ? VK_TRUE : VK_FALSE;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::DepthWriteEnable> enableDepthWrite)
{
	settings.m_depthStencilState.depthWriteEnable = enableDepthWrite ? VK_TRUE : VK_FALSE;
}

void updateKnownSettings(add_ref<GraphicPipelineSettings> settings, add_cref<gpp::DepthMinBounds> depthMinBounds)
{
	settings.m_depthStencilState.minDepthBounds = depthMinBounds;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::DepthMaxBounds> depthMaxBounds)
{
	settings.m_depthStencilState.maxDepthBounds = depthMaxBounds;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, VkCompareOp depthCompareOp)
{
	settings.m_depthStencilState.depthCompareOp = depthCompareOp;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::StencilTestEnable> enableStencilTest)
{
	settings.m_depthStencilState.stencilTestEnable = enableStencilTest ? VK_TRUE : VK_FALSE;
}

void updateKnownSettings (add_ref<GraphicPipelineSettings> settings, add_cref<gpp::SubpassIndex> subpassIndex)
{
	settings.m_createInfo.subpass = subpassIndex;
}

struct ComputePipelineSettings
{
    ZPipelineCache      pipelineCache;
    ZPipelineLayout     pipelineLayout;

#if VK_VERSION_1_4_AVAILABLE
	VkPipelineCreateFlags2	createFlags2;
#endif
	ZPipelineCreateFlags	createFlags;

#if DESCRIPTOR_HEAP_AVAILABLE
	ZDescriptorHeapMappings	mappings;
#endif

    UVec3				localSizeValues;
    IVec3				localSizeIndices;
    bool                enableFullSubgroups;

    ComputePipelineSettings()
        : pipelineCache()
        , pipelineLayout()
#if VK_VERSION_1_4_AVAILABLE
		, createFlags2{}
#endif
		, createFlags{}
#if DESCRIPTOR_HEAP_AVAILABLE
        , mappings(VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT, 0u, 0u)
#endif
        , localSizeValues(UVec3(INVALID_UINT32))
        , localSizeIndices(IVec3(-1))
        , enableFullSubgroups(false)
    {
    }
};
std::shared_ptr<ComputePipelineSettings> makeComputePipelineSettings()
{
    return std::make_shared<ComputePipelineSettings>();
}
void updateKnownSettings (add_ref<ComputePipelineSettings> s, add_ref<ZSpecializationInfo>, ZPipelineLayout layout)
{
    s.pipelineLayout = layout;
}
void updateKnownSettings (add_ref<ComputePipelineSettings> s, add_ref<ZSpecializationInfo>, ZPipelineCache cache)
{
    s.pipelineCache = cache;
}
void updateKnownSettings (add_ref<ComputePipelineSettings> s, add_ref<ZSpecializationInfo>, add_cref<IVec3> localSizeIndices)
{
    s.localSizeIndices = localSizeIndices;
}
void updateKnownSettings (add_ref<ComputePipelineSettings> s, add_ref<ZSpecializationInfo>, add_cref<UVec3> localSizeValues)
{
    s.localSizeValues = localSizeValues;
}
void updateKnownSettings(add_ref<ComputePipelineSettings> s, add_ref<ZSpecializationInfo>, ZDistType<FullSubgroups, bool> enable)
{
	s.enableFullSubgroups = enable;
}
void updateKnownSettings (add_ref<ComputePipelineSettings> s, add_ref<ZSpecializationInfo>, add_cref<ZPipelineCreateFlags> flags)
{
	s.createFlags = flags;
}
#if VK_VERSION_1_4_AVAILABLE
void updateKnownSettings (add_ref<ComputePipelineSettings> s, add_ref<ZSpecializationInfo>,
						  ZDistType<Flags2, VkPipelineCreateFlags2> flags2)
{
	s.createFlags2 = flags2;
}
#endif
void updateKnownSettings (
    add_ref<ComputePipelineSettings>,
    add_ref<ZSpecializationInfo> specInfo,
    add_cref<ZSpecializationInfo> update)
{
    specInfo.addEntries(update);
}
#if DESCRIPTOR_HEAP_AVAILABLE
void updateKnownSettings (add_ref<ComputePipelineSettings> s, add_ref<ZSpecializationInfo>, ZDescriptorHeapMappings mappings)
{
	s.mappings = mappings;
}
#endif // DESCRIPTOR_HEAP_AVAILABLE

bool computePipelineVerifyLimits (ZDevice device, add_cref<UVec3> wgSizes, bool raise)
{
	bool result = true;
	uint64_t product = 1u;
	add_cref<VkPhysicalDeviceLimits> limits = deviceGetPhysicalLimits(device);

	for (uint32_t i = 0; result && i < 4; ++i)
	{
		if (i < 3)
		{
			product *= make_unsigned(wgSizes[i]);
			if (make_unsigned(wgSizes[i]) > limits.maxComputeWorkGroupSize[i])
			{
				result = false;
				if (raise)
				{
					ASSERTFALSE("workGroupSize[", i, "] of ", wgSizes[i],
						" is greater than available ", limits.maxComputeWorkGroupSize[i]);
				}
			}
			/*
			 * Validation Error: [ VUID-RuntimeSpirv-x-06432 ] type = VK_OBJECT_TYPE_SHADER_MODULE;
			 * local_size (32, 32, 32) exceeds device limit maxComputeWorkGroupInvocations (1536).
			 * The Vulkan spec states: The product of x size, y size, and z size in LocalSize or LocalSizeId
			 * must be less than or equal to VkPhysicalDeviceLimits::maxComputeWorkGroupInvocations
			 * (https://vulkan.lunarg.com/doc/view/1.3.243.0/linux/1.3-extensions/vkspec.html#VUID-RuntimeSpirv-x-06432)
			 */
			 /*
			  * uint32_t maxComputeWorkGroupCount[3];	is the maximum number of local workgroups that can be dispatched by a single dispatching command
			  * uint32_t maxComputeWorkGroupInvocations;	is the maximum total number of compute shader invocations in a single local workgroup. The product of the X, Y, and Z sizes.
			  * uint32_t maxComputeWorkGroupSize[3];		is the maximum size of a local compute workgroup, per dimension.
			  */
			if (i == 3 && product > limits.maxComputeWorkGroupInvocations)
			{
				result = false;
				if (raise)
				{
					ASSERTFALSE("localSize product of ", product, " is grater than available ", limits.maxComputeWorkGroupInvocations);
				}
			}
		}
	}

	return result;
}

ZPipeline createComputePipelineImpl (
    ZShaderModule                    shaderModule,
    add_ref<ComputePipelineSettings> settings,
    add_ref<ZSpecializationInfo>     zSpecInfo)
{
    ZDevice                         device		= shaderModule.getParam<ZDevice>();
    add_cref<ZDeviceInterface>      di			= device.getInterface();
    const VkAllocationCallbacksPtr  callbacks	= device.getParam<VkAllocationCallbacksPtr>();
    ZPhysicalDevice                 aPhysDevice	= device.getParam<ZPhysicalDevice>();

	/*
	VkPhysicalDeviceSubgroupSizeControlFeatures			sizeCtrlFeatures = makeVkStruct();
	deviceGetPhysicalFeatures2(aPhysDevice, &sizeCtrlFeatures);

	VkPhysicalDeviceSubgroupProperties					subgroupProperties = makeVkStruct();

	VkPipelineShaderStageRequiredSubgroupSizeCreateInfo	subgroupCreateInfo = makeVkStruct();
	*/

    const uint32_t localSizes_x = settings.localSizeValues.x();
    const uint32_t localSizes_y = settings.localSizeValues.y();
    const uint32_t localSizes_z = settings.localSizeValues.z();
    const bool autoLocalSizesIDs = (localSizes_x != INVALID_UINT32 && localSizes_x != 0u)
                                   || (localSizes_y != INVALID_UINT32 && localSizes_y != 0u)
                                   || (localSizes_z != INVALID_UINT32 && localSizes_z != 0u);
    if (localSizes_x != INVALID_UINT32 && localSizes_x != 0u)
        zSpecInfo.addEntry(make_signed(localSizes_x), make_unsigned(settings.localSizeIndices.x()));
    if (localSizes_y != INVALID_UINT32 && localSizes_y != 0u)
		zSpecInfo.addEntry(make_signed(localSizes_y), make_unsigned(settings.localSizeIndices.y()));
    if (localSizes_z != INVALID_UINT32 && localSizes_z != 0u)
		zSpecInfo.addEntry(make_signed(localSizes_z), make_unsigned(settings.localSizeIndices.z()));
    if (autoLocalSizesIDs) computePipelineVerifyLimits(device, settings.localSizeValues, true);

    void_ptr pipeCIpNext = nullptr;
    void_ptr stageCIpNext = nullptr;
#if VK_VERSION_1_4_AVAILABLE
    VkPipelineCreateFlags2CreateInfo ciFlags = makeVkStruct();
	ciFlags.flags = settings.createFlags2;
    pipeCIpNext = &ciFlags;
#else
    VkPipelineCreateFlags ciFlags = VkPipelineCreateFlags(0);
#endif

    const VkPipelineLayout layout  = settings.pipelineLayout.has_handle() ? *settings.pipelineLayout : VK_NULL_HANDLE;
    const VkPipelineCache  cache   = settings.pipelineCache.has_handle() ? *settings.pipelineCache : VK_NULL_HANDLE;
	const bool enableDescriptorBuffer = settings.pipelineLayout.getParam<bool>(/*enableDescriptorBuffer*/);
    if (layout != VK_NULL_HANDLE && enableDescriptorBuffer)
    {
#if VK_VERSION_1_4_AVAILABLE
        ciFlags.flags |= VK_PIPELINE_CREATE_2_DESCRIPTOR_BUFFER_BIT_EXT;
#else
        ciFlags |= VkPipelineCreateFlags(VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT);
#endif
    }

#if DESCRIPTOR_HEAP_AVAILABLE
    VkShaderDescriptorSetAndBindingMappingInfoEXT mappingInfo;
    if (settings.mappings.has_handle() && settings.mappings.getMappingCount())
    {
        ASSERTMSG(layout == VK_NULL_HANDLE, "VkPipelineLayout must be null when using ", VK_EXT_DESCRIPTOR_HEAP_EXTENSION_NAME);
        mappingInfo = makeVkStruct();
		mappingInfo.mappingCount = static_cast<uint32_t>(settings.mappings.getMappingCount());
		mappingInfo.pMappings = settings.mappings.getMappings();
        ciFlags.flags |= VK_PIPELINE_CREATE_2_DESCRIPTOR_HEAP_BIT_EXT;
        stageCIpNext = &mappingInfo;
    }
#endif

    const VkSpecializationInfo specInfo = zSpecInfo();

	VkPipelineShaderStageCreateFlags pipelineShaderStageFlags{};
	if (settings.enableFullSubgroups)
		pipelineShaderStageFlags |= VK_PIPELINE_SHADER_STAGE_CREATE_REQUIRE_FULL_SUBGROUPS_BIT;

    VkPipelineShaderStageCreateInfo	sci = makeVkStruct(stageCIpNext);
	sci.flags	= pipelineShaderStageFlags;
	sci.stage	= VK_SHADER_STAGE_COMPUTE_BIT;
    sci.module	= *shaderModule;
    sci.pName	= shaderModule.getParamRef<std::string>().c_str();
	sci.pSpecializationInfo	= zSpecInfo.empty() ? nullptr : &specInfo;


    VkComputePipelineCreateInfo	ci = makeVkStruct(
		settings.createFlags2 || enableDescriptorBuffer ? pipeCIpNext : nullptr);
	ci.flags	= settings.createFlags();
	ci.stage	= sci;
    ci.layout	= layout;
	ci.basePipelineHandle	= VK_NULL_HANDLE;
	ci.basePipelineIndex	= 0;


    ZPipeline	computePipeline (VK_NULL_HANDLE, device, callbacks, settings.pipelineLayout, ZRenderPass(),
                                 VK_PIPELINE_BIND_POINT_COMPUTE, ciFlags.flags,
								 {/*ray-tracing shaders*/}, {/*uint32_t:ray-tracing pipeline shader group order*/},
								 {/*uint32_t:ray-tracing pipeline shader group count*/});
    VKASSERTMSG(VTF_CALL_CHECK(di.vkCreateComputePipelines, *device, cache, 1u, &ci, callbacks,
				computePipeline.setter("vkCreateComputePipelines")), "Unable to create compute pipeline");

	return computePipeline;
}

ZPipelineLayout	pipelineGetLayout (ZPipeline pipeline)
{
	return pipeline.getParam<ZPipelineLayout>();
}

ZPipelineCache createPipelineCache (
	ZDevice device,
	add_cref<std::string> cacheFileName,
	bool createEmpty, bool saveOnDestroy,
	VkPipelineCacheCreateFlags flags)
{
	VkPipelineCacheCreateInfo pcci{};
	pcci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
	pcci.flags = flags;

	if (createEmpty)
	{
		pcci.initialDataSize = 0u;
		pcci.pInitialData = nullptr;
	}
	else
	{
		std::vector<char> data;
		add_cref<GlobalAppFlags> gf = getGlobalAppFlags();
		const fs::path tmpPath = std::strlen(gf.tmpDir) ? fs::path(gf.tmpDir) : fs::temp_directory_path();
		const fs::path cachePath = tmpPath / cacheFileName;
		if (const uint32_t size = readFile(cachePath, data); size != INVALID_UINT32)
		{
			pcci.initialDataSize = size_t(size);
			pcci.pInitialData = data.data();
		}
		else
		{
			pcci.initialDataSize = 0u;
			pcci.pInitialData = nullptr;
		}
	}

	auto callbacks = device.getParam<VkAllocationCallbacksPtr>();
	add_cref<ZDeviceInterface> di = device.getInterface();
	ZPipelineCache	cache(VK_NULL_HANDLE, device, callbacks, cacheFileName, saveOnDestroy);
	VKASSERT(VTF_CALL_CHECK(di.vkCreatePipelineCache, *device, &pcci, callbacks, cache.setter()));

	return cache;
}

} // namespace vtf
