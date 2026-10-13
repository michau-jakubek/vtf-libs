#include "vtfRTShaderCollection.hpp"
#include "vtfBacktrace.hpp"
#include "vtfZUtils.hpp"
#include "vtfTemplateUtils.hpp"
#include "vulkan/vulkan_to_string.hpp"
#include "demangle.hpp"

#include <algorithm>
#include <array>
#include <numeric>

namespace vtf
{

#define COLLECTION_INDEX		0
#define SBT_SHADER_GROUP_INDEX	1
#define PIPELINE_GROUP_INDEX	2
#define PIPELINE_SHADER_INDEX	3
using tuple4 = std::tuple<uint32_t, uint32_t, uint32_t, uint32_t>;
using tuple3 = std::tuple<uint32_t, uint32_t, uint32_t>;

void checkGeneralStage(VkShaderStageFlagBits stage, bool fromFile)
{
	switch (stage)
	{
	case VK_SHADER_STAGE_RAYGEN_BIT_KHR:
	case VK_SHADER_STAGE_MISS_BIT_KHR:
	case VK_SHADER_STAGE_CALLABLE_BIT_KHR:
		break;
	default:
		ASSERTFALSE("Unsupported shader stage: ", vk::to_string(static_cast<vk::ShaderStageFlagBits>(stage)),
					" - try overloaded addFrom", (fromFile ? "File" : "Text"),
					"(SBTShaderGroup logicalGroup) method");
	}
}

void checkHitStage(VkShaderStageFlagBits stage, bool fromFile)
{
	switch (stage)
	{
	case VK_SHADER_STAGE_ANY_HIT_BIT_KHR:
	case VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR:
	case VK_SHADER_STAGE_INTERSECTION_BIT_KHR:
		break;
	default:
		ASSERTFALSE("Unsupported shader stage: ", vk::to_string(static_cast<vk::ShaderStageFlagBits>(stage)),
					" - try overloaded addFrom", (fromFile ? "File" : "Text"),
					"(SBTShaderGroup logicalGroup, SBTShaderGroup hitGroup) method");
	}
}

void checkStage (VkShaderStageFlagBits stage, bool hit, bool fromFile)
{
	(void)(hit ? checkHitStage(stage, fromFile) : checkGeneralStage(stage, fromFile));
}

RTShaderCollection::SBTShaderGroup combineGroups(
	add_cref<RTShaderCollection::SBTShaderGroup> logicalGroup,
	add_cref<RTShaderCollection::SBTShaderGroup> hitGroup)
{
	return RTShaderCollection::SBTShaderGroup(
		(logicalGroup.groupIndex() & 0xFFFF) | ((hitGroup.groupIndex() & 0xFFFF) << 16));
}

// { logicalGroup, hitGroup }
std::pair<RTShaderCollection::SBTShaderGroup, RTShaderCollection::SBTShaderGroup>
decombineGroup(add_cref<RTShaderCollection::SBTShaderGroup> combinedGroup)
{
	const uint32_t index = combinedGroup.groupIndex();
	return
	{
		RTShaderCollection::SBTShaderGroup(index & 0XFFFF),
		RTShaderCollection::SBTShaderGroup((index >> 16) & 0xFFFF)
	};
}

RTShaderCollection::SBTShaderGroup::SBTShaderGroup (uint32_t groupIndex)
	: _GlSpvProgramCollection::RTShaderGroup(groupIndex)
{
}
RTShaderCollection::SBTShaderGroup::SBTShaderGroup (add_cref<SBTShaderGroup> other)
	: _GlSpvProgramCollection::RTShaderGroup(other.groupIndex())
{
}

RTShaderCollection::SBTShaderGroup RTShaderCollection::SBTShaderGroup::SBTShaderGroup::next () const
{
	return SBTShaderGroup(m_groupIndex + 1u);
}

bool RTShaderCollection::SBTShaderGroup::Less::operator ()(
	add_cref<SBTShaderGroup> lhs, add_cref<SBTShaderGroup> rhs) const
{
	return decombineGroup(lhs).first.groupIndex() < decombineGroup(rhs).first.groupIndex();
}

bool RTShaderCollection::SBTShaderGroup::operator== (add_cref<SBTShaderGroup> other) const
{
	return decombineGroup(*this).first.groupIndex() == decombineGroup(other).first.groupIndex();
}

bool RTShaderCollection::SBTShaderGroup::operator!= (add_cref<SBTShaderGroup> other) const
{
	return !(*this == other);
}

bool RTShaderCollection::findShaderKey (
	add_cref<SBTShaderGroup>	logicalGroup,
	add_cref<SBTShaderGroup>	hitGroup,
	VkShaderStageFlagBits	stage,
	add_ref<StageAndIndex>	key) const
{
	key = { VK_SHADER_STAGE_ALL, INVALID_UINT32 };
	auto range = m_shaders.equal_range(logicalGroup);
	for (auto iShader = range.first; iShader != range.second; ++iShader)
	{
		if (stage == iShader->second.key().first
			&& hitGroup.groupIndex() == decombineGroup(iShader->first).second.groupIndex())
		{
			key = iShader->second.key();
			break;
		}
	}

	return VK_SHADER_STAGE_ALL != key.first;
}

void RTShaderCollection::addFromText(
	add_cref<SBTShaderGroup>	logicalGroup,
	VkShaderStageFlagBits	stage,
	add_cref<std::string>	code,
	add_cref<strings>		includePaths,
	add_cref<std::string>	entryName)
{
	checkStage(stage, false, false);

	StageAndIndex key;

	if (stage == VK_SHADER_STAGE_RAYGEN_BIT_KHR
		&& findShaderKey(logicalGroup, SBTShaderGroup(0), stage, key))
	{
		m_stageToCode[key].clear();
		_addFromText(stage, code, includePaths, entryName, &key);
	}
	else
	{
		key = _addFromText(stage, code, includePaths, entryName, nullptr);
		m_shaders.insert({ logicalGroup, makeLink(key) });
	}
}

void RTShaderCollection::addFromText(
	add_cref<SBTShaderGroup>	logicalGroup,
	add_cref<SBTShaderGroup>	hitGroup,
	VkShaderStageFlagBits	stage,
	add_cref<std::string>	code,
	add_cref<strings>		includePaths,
	add_cref<std::string>	entryName)
{
	checkStage(stage, true, true);

	StageAndIndex key;
	const SBTShaderGroup maskedHitGroup(hitGroup.groupIndex() + 1u);

	if (findShaderKey(logicalGroup, maskedHitGroup, stage, key))
	{
		m_stageToCode[key].clear();
		_addFromText(stage, code, includePaths, entryName, &key);
	}
	else
	{
		key = _addFromText(stage, code, includePaths, entryName, nullptr);
		m_shaders.insert({ combineGroups(logicalGroup, maskedHitGroup), makeLink(key) });
	}
}

bool RTShaderCollection::addFromFile(
	add_cref<SBTShaderGroup>	logicalGroup,
	VkShaderStageFlagBits	stage,
	add_cref<std::string>	fileName,
	add_cref<strings>		includePaths,
	add_cref<std::string>	preamble,
	add_cref<std::string>	entryName,
	bool					verbose)
{
	checkStage(stage, false, false);

	StageAndIndex key;

	if (VK_SHADER_STAGE_RAYGEN_BIT_KHR == stage
		&& findShaderKey(logicalGroup, SBTShaderGroup(0), stage, key))
	{
		const auto oldKey = key;
		m_stageToCode[key].clear();
		_addFromFile(stage, fileName, includePaths, preamble, entryName, verbose, &key);
		ASSERTION(oldKey == key);
	}
	else
	{
		key = _addFromFile(stage, fileName, includePaths, preamble, entryName, verbose, nullptr);
		m_shaders.insert({ logicalGroup, makeLink(key) });
	}

	return VK_SHADER_STAGE_ALL != key.first;
}

bool RTShaderCollection::addFromFile(
	add_cref<SBTShaderGroup>	logicalGroup,
	add_cref<SBTShaderGroup>	hitGroup,
	VkShaderStageFlagBits	stage,
	add_cref<std::string>	fileName,
	add_cref<strings>		includePaths,
	add_cref<std::string>	preamble,
	add_cref<std::string>	entryName,
	bool					verbose)
{
	checkStage(stage, true, true);

	StageAndIndex key;
	const SBTShaderGroup maskedHitGroup(hitGroup.groupIndex() + 1u);

	if (findShaderKey(logicalGroup, maskedHitGroup, stage, key))
	{
		const auto oldKey = key;
		m_stageToCode[key].clear();
		_addFromFile(stage, fileName, includePaths, preamble, entryName, verbose, &key);
		ASSERTION(oldKey == key);
	}
	else
	{
		key = _addFromFile(stage, fileName, includePaths, preamble, entryName, verbose, nullptr);
		m_shaders.insert({ combineGroups(logicalGroup, maskedHitGroup), makeLink(key) });
	}

	return VK_SHADER_STAGE_ALL != key.first;
}

void RTShaderCollection::buildAndVerify (add_cref<Version> vulkanVer, add_cref<Version> spirvVer,
										  bool enableValidation, bool genDisassembly, bool buildAlways,
										  add_cref<std::string> spirvValArgs, uint32_t threads)
{
	_buildAndVerify(vulkanVer, spirvVer, enableValidation, genDisassembly, buildAlways, spirvValArgs, threads);
}

void RTShaderCollection::buildAndVerify (bool buildAlways, uint32_t threads)
{
	add_cref<GlobalAppFlags>	gf = getGlobalAppFlags();
	_buildAndVerify(gf.vulkanVer, gf.spirvVer, gf.spirvValidate, gf.genSpirvDisassembly, buildAlways, {}, threads);
}

ZShaderModule RTShaderCollection::makeShader (add_cref<StageAndIndex> key) const
{
	const VkShaderStageFlagBits stage = key.first;
	auto bin = m_stageToBinary.find(key);
	ASSERTMSG(bin != m_stageToBinary.end(),
		"Unable to find shader stage: ", shaderStageToString(stage),
		", at index: ", key.second);
	add_cref<std::vector<char>> code = bin->second;
	const auto size = code.size();
	ASSERTMSG(size % 4u == 0u, "Shader raw code size (", size, ") must be aligned to four bytes");
	return createShaderModule(m_device, stage,
		reinterpret_cast<add_cptr<uint32_t>>(code.data()), size_t(size), m_stageToCode.at(key).at(entryName));
}

RTShaderCollection::ShaderLink RTShaderCollection::makeLink(add_cref<StageAndIndex> key) const
{
	ShaderLink link;
	link.stage = key.first;
	link.index = key.second;
	return link;
}

std::vector<ZShaderModule> RTShaderCollection::getAllShaders (std::initializer_list<SBTShaderGroup> groups) const
{
	using ShadersItem = std::remove_reference_t<decltype(m_shaders)>::value_type;

	std::set<uint32_t> myUniqueLogicalGroups;
	for (add_cref<ShadersItem> cg : m_shaders)
		myUniqueLogicalGroups.insert(decombineGroup(cg.first).first.groupIndex());

	std::set<uint32_t> tmpUniqueLogicalGroups, *pUniqueLogicalGroups = &tmpUniqueLogicalGroups;
	if (groups.size())
	{
		for (auto cg = groups.begin(); cg != groups.end(); ++cg)
			tmpUniqueLogicalGroups.insert(decombineGroup(*cg).first.groupIndex());
	}
	else
	{
		pUniqueLogicalGroups = &myUniqueLogicalGroups;
	}
	add_cref<std::set<uint32_t>> inUniqueLogicalGroups = *pUniqueLogicalGroups;

	uint32_t shaderCount = 0u;
	for (auto in = inUniqueLogicalGroups.begin(); in != inUniqueLogicalGroups.end(); ++in)
	{
		uint32_t lastShaderCount = shaderCount;
		shaderCount = std::accumulate(m_shaders.begin(), m_shaders.end(), shaderCount,
			[&](const uint32_t count, add_cref<ShadersItem> module) {
				return module.first == SBTShaderGroup(*in) ? (count + 1u) : count;
			});
		ASSERTMSG(lastShaderCount != shaderCount, "Unknown or empty group (", *in, ")");
		lastShaderCount = shaderCount;
	}

	uint32_t shaderIndex = 0u;
	std::vector<ZShaderModule> shaders(shaderCount);

	for (auto in = inUniqueLogicalGroups.begin(); in != inUniqueLogicalGroups.end(); ++in)
	{
		auto it = myUniqueLogicalGroups.find(*in);
		const auto normalizedGroupIndex = make_unsigned(std::distance(myUniqueLogicalGroups.begin(), it));

		auto shaderRange = m_shaders.equal_range(SBTShaderGroup(*in));
		for (auto sh = shaderRange.first; sh != shaderRange.second; ++sh)
		{
			const auto collAndNormalizedGroupIndex =
				combineGroups(SBTShaderGroup(collectionID()), SBTShaderGroup(uint32_t(normalizedGroupIndex)));

			ZShaderModule shaderModule = makeShader(sh->second.key());
			shaderModule.setParam<tuple4>({
				collAndNormalizedGroupIndex.groupIndex(),
				sh->first.groupIndex(), INVALID_UINT32, INVALID_UINT32 });
			shaders[shaderIndex++] = shaderModule;
		}
	}

	return shaders;
}

} // namespace vtf
