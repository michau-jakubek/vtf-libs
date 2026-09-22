#ifndef __VTF_PIPELINE_LAYOUT_HPP_INCLUDED__
#define __VTF_PIPELINE_LAYOUT_HPP_INCLUDED__

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <typeindex>
#include <type_traits>
#include <variant>
#include "vtfZDeletable.hpp"
#include "vtfContext.hpp"
#include "vtfZPushConstants.hpp"
#include "vtfTemplateUtils.hpp"
#include "vtfFormatUtils.hpp"

namespace vtf
{
#include "vtfZTexelBuffer.inl"
}

/*
 * +===========================================+=====================+==============================+
 * | Descriptor Type                           | shader access       | GLSL functions example       |
 * +===========================================+=====================+==============================+
 * | VK_DESCRIPTOR_TYPE_STORAGE_IMAGE          | uniform image2D u   | imageLoad|Store(u, ...)      |
 * +-------------------------------------------+---------------------+------------------------------+
 * | VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE          | uniform texture2D t |                              |
 * |                                           | uniform sampler   s | texture(sampler2D(t,s), ...) |
 * +-------------------------------------------+---------------------+------------------------------+
 * | VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER | uniform sampler2D s | texture(s, ...)              |
 * +-------------------------------------------+---------------------+------------------------------+
 */
namespace vtf
{

class DescriptorSetBindingManager
{
	friend class RTLayoutManager;
public:
				ZDevice			device;
				ZQueue			queue;
				ZCommandPool	cmdPool;
				DescriptorSetBindingManager	(ZDevice device_);
				DescriptorSetBindingManager	(ZDevice device_, ZQueue queue_);
				DescriptorSetBindingManager	(ZDevice device_, ZCommandPool cmdPool_);
				DescriptorSetBindingManager	(add_cref<DescriptorSetBindingManager>) = delete;
				DescriptorSetBindingManager	(add_rref<DescriptorSetBindingManager>) = delete;

	inline static uint32_t maxBindingCount = 64u;

	/// <summary>
	/// Adds descriptors such as STORAGE_BUFFER or UNIFORM_BUFFER
	/// </summary>
    uint32_t	addBinding	(ZBuffer, VkDescriptorType,
							VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
	uint32_t	addBinding	(uint32_t suggestedBinding, ZBuffer, VkDescriptorType,
							VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
    uint32_t	addBinding	(ZBufferView, VkDescriptorType,
                            VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
    uint32_t	addBinding	(uint32_t suggestedBinding, ZBufferView, VkDescriptorType,
                            VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
    template<VkFormat TexelFormat>
    uint32_t    addBinding  (ZTexelBuffer<TexelFormat>,
                            VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
    template<VkFormat TexelFormat>
    uint32_t    addBinding  (uint32_t suggestedBinding, ZTexelBuffer<TexelFormat>,
                            VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
	/// <summary>
	/// Adds descriptors such as STORAGE_IMAGE, SAMPLED_IMAGE, INPUT_ATTACHMENT
	/// </summary>
    uint32_t	addBinding	(ZImageView, VkDescriptorType,
							VkImageLayout = VK_IMAGE_LAYOUT_GENERAL, VkShaderStageFlags = VK_SHADER_STAGE_ALL,
							VkDescriptorBindingFlags = 0);
	uint32_t	addBinding	(uint32_t suggestedBinding, ZImageView, VkDescriptorType,
							VkImageLayout = VK_IMAGE_LAYOUT_GENERAL, VkShaderStageFlags = VK_SHADER_STAGE_ALL,
							VkDescriptorBindingFlags = 0);
		
	uint32_t	addBinding	(ZImageView, ZSampler, VkImageLayout = VK_IMAGE_LAYOUT_GENERAL,
							VkShaderStageFlags= VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
	uint32_t	addBinding	(uint32_t suggestedBinding, ZImageView, ZSampler,
							VkImageLayout = VK_IMAGE_LAYOUT_GENERAL, VkShaderStageFlags= VK_SHADER_STAGE_ALL,
							VkDescriptorBindingFlags = 0);

	uint32_t	addBinding	(ZSampler, VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
	uint32_t	addBinding	(uint32_t suggestedBinding, ZSampler, VkShaderStageFlags = VK_SHADER_STAGE_ALL,
							VkDescriptorBindingFlags = 0);

	/// <summary>
	/// Special version to create null-descriptors
	/// </summary>
    uint32_t	addBinding	(std::nullptr_t, VkDescriptorType,
							VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
	uint32_t	addBinding	(uint32_t suggestedBinding, std::nullptr_t, VkDescriptorType,
							VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);

	/// <summary>
	/// Adds any kind of descriptor includeing MUTABLE_EXT.
	/// It must updated manually via DescriptorSetBindingManager::updateDescriptorSet(...) method.
	/// </summary>
	uint32_t	addBinding	(VkDescriptorType, VkImageLayout = VK_IMAGE_LAYOUT_GENERAL,
							VkShaderStageFlags = VK_SHADER_STAGE_ALL,
							std::initializer_list<VkDescriptorType> mutableTypes = {},
							VkDescriptorBindingFlags = 0u);
	uint32_t	addBinding	(uint32_t suggestedBinding,
							VkDescriptorType, VkImageLayout = VK_IMAGE_LAYOUT_GENERAL,
							VkShaderStageFlags = VK_SHADER_STAGE_ALL,
							std::initializer_list<VkDescriptorType> mutableTypes = {},
							VkDescriptorBindingFlags = 0u);

    template<class ArrayElem>
    ZBuffer     createArrayBuffer(uint32_t elements = 1u,
                              VkDescriptorType type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                              ZBufferUsageFlags usage = ZBufferUsageFlags(VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),
                              ZMemoryPropertyFlags properties = ZMemoryPropertyHostFlags,
                              ZBufferCreateFlags flags = ZBufferCreateFlags()) const;
    /**
     * @brief addArrayBinding Adds an array descriptor in a single buffer to the container.
     * @param buffer Previously created buffer intended for array elements in the descriptor.
     * @param type Type of descriptor from the Storage/Uniform family.
     * @param elemCount Number of array elements.
     * @param stride Width of the type defined on the array element, aligned to
     *               min(Storage|Buffer)OffsetAlignment.
     * @note        A descriptor created with the createArrayBuffer(...) method contains all
     *              required information. When using such a buffer, there is no need to manually
     *              calculate the @stride size; 0 can be passed.
     * @param stages Shader types in which the descriptor will be available.
     * @param flags Additional flags used during descriptor creation.
     * @return
     */
    uint32_t	addArrayBinding	(ZBuffer buffer, VkDescriptorType type, uint32_t elemCount, uint32_t stride,
                            VkShaderStageFlags stages = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags flags= 0);
    uint32_t	addArrayBinding	(add_cref<std::vector<ZBuffer>>, VkDescriptorType,
                             VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
    uint32_t	addArrayBinding	(add_cref<std::vector<ZBufferView>>, VkDescriptorType,
                             VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);
    template<VkFormat TexelFormat>
    uint32_t    addArrayBinding	(const std::vector<ZTexelBuffer<TexelFormat>>& texelBuffers,
                             VkShaderStageFlags = VK_SHADER_STAGE_ALL, VkDescriptorBindingFlags = 0);

    struct BindingRW : BufferRW
    {
        uint32_t      descriptorArrayElement = 0u;
        VkImageLayout imageFinalLayout = VK_IMAGE_LAYOUT_GENERAL;
        bool          checkDataType = false;
        static const  BindingRW Default;
    };

	/**
	 * Allows to write data directly to an associated data buffer.
	 * A type of Data_ is veryfied before read, if doesn't match then throws an exception.
	 * This method is available after createDescriptorSetLayout() is called.
	 * :( This interface should be more flexible :(
	 */
    template<class Data__> VkDeviceSize		writeBinding    (uint32_t binding, Data__ const&,
                                                            BindingRW const& = BindingRW::Default) const;

	template<class Data__> VkDeviceSize		fillBinding					(uint32_t binding, Data__ const& data,
																		VkImageLayout finalLayout = VK_IMAGE_LAYOUT_GENERAL) const;
	/**
	 * Allows to direct read from associated buffer. A type of Data_ is veryfied before read.
	 * If data is a vector then it must be resized to desired size but only declared elements
	 * will be read, remaining part of the vector will contain undefined values.
	 * This method is available after createDescriptorSetLayout() is called.
	 */
	template<class Data__> VkDeviceSize		readBinding					(uint32_t binding, Data__& data,
                                                                         BindingRW const& = BindingRW::Default) const;

    uint32_t                                getBindingArrayElementCount (uint32_t binding) const;
    uint32_t								getBindingElementCount		(uint32_t binding, uint32_t arrayElement = 0u) const;
	bool									containsSamplers			() const;
	/**
	 * Creates descriptor set layout object based on bindings collected
	 * via addBinding*(...) methods. Automatically creates descriptor set
	 * object and bind it to newly created descriptor set layout.
	 * Additionaly performs an update on demand with newly created descriptor set.
	 * Any time you can this descriptor with getDescriptorSet(...) and update it manually.
	 * Each of descritor set has unique identifier of this DescriptorSetBindingManager.
	 */
	uint32_t								getIdentifier				() const { return m_identifier; }
	void									assertDoubledBindings		() const;
	ZDescriptorSetLayout					createDescriptorSetLayout	(bool performUpdateDescriptorSets = true,
																		 VkDescriptorSetLayoutCreateFlags = VkDescriptorSetLayoutCreateFlags(0),
																		 VkDescriptorPoolCreateFlags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT);
	static ZDescriptorSetLayout				getDescriptorSetLayout		(ZPipelineLayout layout, uint32_t index = 0u);
	static ZDescriptorSet					getDescriptorSet			(ZDescriptorSetLayout dsLayout);
	/**
	 * Updates descriptor set bindings. Descriptor set must match a descriptor
	 * set achieved from this class along with the bindings being updated.
	 */
    void	updateDescriptorSet	(ZDescriptorSet ds, uint32_t binding, ZBuffer,
                                std::optional<VkDescriptorType> mutableVariant = {});
    void	updateDescriptorSet	(ZDescriptorSet ds, uint32_t binding,
                                const span::span<ZBuffer>,
								std::optional<VkDescriptorType> mutableVariant = {});
    void	updateDescriptorSet	(ZDescriptorSet ds, uint32_t binding,
                                const span::span<ZBufferView>,
                                std::optional<VkDescriptorType> mutableVariant = {});
	void	updateDescriptorSet	(ZDescriptorSet ds, uint32_t binding, ZSampler sampler);
	// If layout is UNDEFINED then it will be taken from addBinding(imageLayout),
	// if MAX_ENUM then from layout built-in in ZImage, otherwise value of given layout will be used.
	void	updateDescriptorSet	(ZDescriptorSet ds, uint32_t binding, ZImageView view,
								VkImageLayout layout = VK_IMAGE_LAYOUT_MAX_ENUM,
								std::optional<VkDescriptorType> mutableVariant = {});
	void	updateDescriptorSet (ZDescriptorSet ds, uint32_t binding, ZImageView view,
								ZSampler sampler, VkImageLayout layout = VK_IMAGE_LAYOUT_MAX_ENUM);
	virtual void updateDescriptorSet (ZDescriptorSet descriptorSet);
	virtual bool isDescryptorTypeSupported (VkDescriptorType type) const;

	ZPipelineLayout				 createPipelineLayout ();
	ZPipelineLayout				 createPipelineLayout (add_cref<ZPushConstants> pushConstants);
	ZPipelineLayout				 createPipelineLayout (std::initializer_list<ZDescriptorSetLayout>, add_cref<ZPushConstants>);
	template<class... PC__>	auto createPipelineLayout (const ZPushRange<PC__>&...) -> ZPipelineLayout;
	template<class... PC__>	auto createPipelineLayout (std::initializer_list<ZDescriptorSetLayout>, const ZPushRange<PC__>&...) -> ZPipelineLayout;

	ZBuffer						 createDescriptorBuffer (ZDescriptorSetLayout dsLayout);
#if DESCRIPTOR_HEAP_AVAILABLE
	// Computes one VkDescriptorSetAndBindingMappingEXT per binding (in addBinding order). Each binding's
	// resourceMask is derived from its descriptor type (uniform/storage buffer, sampled/storage image,
	// combined-image-sampler, sampler, acceleration structure); slots are laid out with the per-type
	// descriptor size/alignment from VkPhysicalDeviceDescriptorHeapPropertiesEXT.
	// 'source' selects how the shader resolves each binding to a heap slot:
	//   HEAP_WITH_CONSTANT_OFFSET - fixed slot at the binding's computed heap offset;
	//   HEAP_WITH_PUSH_INDEX      - slot = baseOffset + pushData[binding*4] * slotStride, i.e. the
	//                               slot index is supplied at record time via commandBufferPushData().
	//                               Buffer bindings only (uniform-stride array assumption).
	// In both cases createDescriptorHeap() physically stores binding i at heap index i (identity), so
	// for push-index push the binding-ordered indices {0,1,...}. The result also drives the shader
	// stage of the descriptor-heap createComputePipeline() overload.
    // Implementation in framework/vtfDSBMgrDescriptorHeap.cpp
    static constexpr VkDescriptorMappingSourceEXT DefHeapMapping =
                                        VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    ZDescriptorHeapMappings     getDescriptorHeapMappings (
                                        VkDescriptorType resourceType = VK_DESCRIPTOR_TYPE_MAX_ENUM,
                                        add_cref<std::vector<VkDescriptorType>> otherResourceTypes = {},
                                        bool includeORexpect = true,
                                        uint32_t descriptorSet = 0u,
                                        VkDescriptorMappingSourceEXT source = DefHeapMapping,
                                        VkDeviceSize baseOffset = 0) const;
    struct HeapOffset           {
                                    VkDescriptorType type;
                                    uint32_t binding, offset;
                                    friend add_ref<std::ostream> operator<<(add_ref<std::ostream>, add_cref<HeapOffset>);
                                };
    std::vector<HeapOffset>     getDescriptorHeapOffsets ();
    ZBuffer                     createDescriptorHeap ();
#endif // DESCRIPTOR_HEAP_AVAILABLE

    static std::string           descriptorTypeToString(VkDescriptorType);
protected:	
	typedef struct VkDescriptorSetLayoutBindingAndType : VkDescriptorSetLayoutBinding
	{
		VkDescriptorSetLayoutBindingAndType ()
			: index			(typeid(void))
			, isNull		(false)
            , isArray       (false)
			, imageLayout	(VK_IMAGE_LAYOUT_UNDEFINED)
			, bindingFlags	(0)
			, mutableTypes	()
			, mutableIndex	(INVALID_UINT32)
			, stride		(0)
            , resourceIndex (INVALID_UINT32)
            , resourceCount (INVALID_UINT32)
		{}
		std::type_index					index;
		bool							isNull;
        bool                            isArray;
		VkImageLayout					imageLayout;
		VkDescriptorBindingFlags		bindingFlags;
		std::vector<VkDescriptorType>	mutableTypes;
		uint32_t						mutableIndex;
		uint32_t						stride; // TODO: reuse this field for other types than buffer
        uint32_t                        resourceIndex;
        uint32_t                        resourceCount;
		ZImageView						view;
		ZSampler						sampler;
	} ExtBinding;
	typedef std::vector<ExtBinding>	ExtBindings;

    uint32_t	addBinding_	(uint32_t, std::type_index,
                            add_cref<std::vector<ZBuffer>>,
                            add_cref<std::vector<ZBufferView>>,
                            ZImageView, ZSampler,
							VkDescriptorType, bool, VkShaderStageFlags, VkDescriptorBindingFlags,
							VkImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
							std::initializer_list<VkDescriptorType> mutableTypes = {},
                            uint32_t descriptorCount = 1u, uint32_t stride = 0, bool isArray = false);
		  ExtBinding&	verifyGetExtBinding		(uint32_t binding);
	const ExtBinding&	verifyGetExtBinding		(uint32_t binding) const;
	const ExtBinding&	verifyGetExtBinding		(std::type_index index, uint32_t binding) const;

	struct VectorWrapper
	{
		virtual void resize (uint32_t size) const = 0;
		virtual add_ptr<uint8_t> data () const = 0;
	};
	template<class ResizeLambda, class DataLambda>
	struct VectorWrapperImpl : VectorWrapper
	{
		DataLambda m_dataLambda;
		ResizeLambda m_resizeLambda;
		VectorWrapperImpl (ResizeLambda resizeLambda, DataLambda dataLambda)
			: m_dataLambda(dataLambda), m_resizeLambda(resizeLambda) {}
		virtual void resize (uint32_t size) const override {
			m_resizeLambda(size);
		}
		virtual add_ptr<uint8_t> data() const override {
			return reinterpret_cast<add_ptr<uint8_t>>(m_dataLambda());
		}
	};

    using Resize = std::function<std::pair<std::size_t, add_ptr<uint8_t>>(size_t)>;

	VkDeviceSize		writeResource_			(ZImageView view, std::type_index dataIndex, std::type_index resIndex,
												add_cptr<uint8_t> data, VkDeviceSize bytes, VkImageLayout finalLayout) const;
    VkDeviceSize		writeResource_			(uint32_t binding, ZBuffer buffer,
                                                std::type_index dataIndex, std::type_index resIndex,
                                                add_cptr<uint8_t> data, VkDeviceSize bytes, size_t count, size_t size,
                                                add_cref<BindingRW> rwInfo, VkDeviceSize offset, VkDeviceSize suggestedBufferSize) const;
    VkDeviceSize		writeBinding_			(std::type_index dataIndex, uint32_t binding,
                                                add_cptr<uint8_t> data, VkDeviceSize bytes, size_t count, size_t size,
                                                add_cref<BindingRW> rwInfo) const;
	VkDeviceSize		fillBinding_			(std::type_index index, uint32_t binding,
                                                add_cptr<uint8_t> data, VkDeviceSize bytes,
                                                uint32_t arrayElement, VkImageLayout finalLayout) const;
    VkDeviceSize		readResource_			(uint32_t binding, ZBuffer buffer,
                                                std::type_index dataIndex, std::type_index resIndex,
                                                add_ptr<uint8_t> data, size_t elemCount, size_t elemSize,
                                                add_cref<BindingRW>, VkDeviceSize bufOffset, VkDeviceSize bufSize, Resize resize) const;
	VkDeviceSize		readResource_			(ZImageView view, std::type_index dataIndex, std::type_index resIndex,
												 add_ptr<uint8_t> data, uint32_t elementSize, bool isVector, VkImageLayout finalLayout,
												 add_cptr<VectorWrapper> pww) const;
    VkDeviceSize		readBinding_			(std::type_index dataIndex, uint32_t binding,
                                                add_ptr<uint8_t> data, VkDeviceSize bytes, size_t count, size_t size,
                                                add_cref<BindingRW> rwInfo, Resize resize) const;


	ZPipelineLayout		createPipelineLayout_	(add_cref<ZPushConstants> pushConstants,
												 std::initializer_list<ZDescriptorSetLayout> dsLayouts);
private:
    ExtBindings                 m_extbindings;
    std::vector<ZBuffer>        m_buffers;
    std::vector<ZBufferView>    m_bufferViews;
    std::vector<std::any>       m_tlases;
    uint32_t                    m_identifier;
    static uint32_t             m_counter;
};
// just most friendly name and shorter :)
using LayoutManager = DescriptorSetBindingManager;
namespace hidden
{
template<class X> struct BoundType
{
	static constexpr bool isVector () { return false; }
    static constexpr uint32_t elementCount (X const&) { return 1u; }
    static constexpr uint32_t elementSize () { return uint32_t(sizeof(X)); }
    static constexpr uint32_t length (X const&) { return uint32_t(sizeof(X)); }
	static add_ptr<uint8_t> data (X& x) { return reinterpret_cast<add_ptr<uint8_t>>(&x); }
	static add_cptr<uint8_t> data (X const& x) { return reinterpret_cast<add_cptr<uint8_t>>(&x); }
};
template<class X> struct BoundType<std::vector<X>>
{
	static constexpr bool isVector () { return true; }
    static constexpr uint32_t elementSize () { return uint32_t(sizeof(X)); }
    static uint32_t elementCount (std::vector<X> const& x) { return (uint32_t)x.size(); }
	static uint32_t length (std::vector<X> const& x) { return uint32_t(x.size() * sizeof(X)); }
	static add_ptr<uint8_t> data (std::vector<X>& x) { return reinterpret_cast<add_ptr<uint8_t>>(x.data()); }
	static add_cptr<uint8_t> data (std::vector<X> const& x) { return reinterpret_cast<add_cptr<uint8_t>>(x.data()); }
};
} // namespace hidden

bool descriptorTypeOnList (const VkDescriptorType type, std::initializer_list<VkDescriptorType> list);

template<class ArrayElem>
ZBuffer DescriptorSetBindingManager::createArrayBuffer ( uint32_t elements,
    VkDescriptorType type, ZBufferUsageFlags usage, ZMemoryPropertyFlags props, ZBufferCreateFlags flags) const
{
    ASSERTMSG(descriptorTypeOnList(type, { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER }),
              descriptorTypeToString(type), " not supported in ", __func__, "()");
    const auto minBufferOffsetAlignment =
        type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
            ? deviceGetPhysicalLimits(device).minStorageBufferOffsetAlignment
            : deviceGetPhysicalLimits(device).minUniformBufferOffsetAlignment;
    const std::size_t arrayElemSize = ROUNDUP(sizeof(ArrayElem), minBufferOffsetAlignment);
    const std::size_t arrayElemPad = arrayElemSize - sizeof(ArrayElem);
    const std::size_t arrayBuffSize = elements * arrayElemSize;
    ZBuffer buffer = createBuffer(device, arrayBuffSize, usage, props, flags);
    const auto tiwd = type_index_with_default::make<ArrayElem>(arrayElemPad);
    buffer.setParam<type_index_with_default>(tiwd);
    return buffer;
}

template<class Data__> VkDeviceSize DescriptorSetBindingManager::writeBinding (
    uint32_t binding, Data__ const& data, BindingRW const& rwInfo) const
{
    auto dataIndex = std::type_index(typeid(typename add_extent<Data__>::type));
    return writeBinding_(dataIndex, binding, hidden::BoundType<Data__>::data(data),
                         hidden::BoundType<Data__>::length(data),
                         hidden::BoundType<Data__>::elementCount(data),
                         hidden::BoundType<Data__>::elementSize(),
                         rwInfo);
}
template<class Data__> VkDeviceSize DescriptorSetBindingManager::readBinding (
    uint32_t binding, Data__& data, BindingRW const& rwInfo) const
{
    auto dataIndex = std::type_index(typeid(typename add_extent<Data__>::type));
    Resize resize; UNREF(resize);
    constexpr bool isVector = hidden::BoundType<Data__>::isVector();
    if constexpr (isVector)	{
        resize = [&](size_t size) -> std::pair<size_t, add_ptr<uint8_t>> {
            data.resize(size);
            return { data.size(), reinterpret_cast<add_ptr<uint8_t>>(data.data()) };
        };
    }
    return readBinding_(dataIndex, binding, hidden::BoundType<Data__>::data(data),
                        hidden::BoundType<Data__>::length(data),
                        hidden::BoundType<Data__>::elementCount(data),
                        hidden::BoundType<Data__>::elementSize(),
                        rwInfo, resize);
}
template<class Data__> VkDeviceSize DescriptorSetBindingManager::fillBinding (
    uint32_t binding, Data__ const& data, VkImageLayout finalLayout) const
{
    auto index = std::type_index(typeid(typename add_extent<Data__>::type));
    // TODO: arrayElement unimplemented, default 0
    return fillBinding_(index, binding, hidden::BoundType<Data__>::data(data), hidden::BoundType<Data__>::length(data), 0u, finalLayout);
}
template<class... PC__> ZPipelineLayout
DescriptorSetBindingManager::createPipelineLayout (const ZPushRange<PC__>&... ranges)
{
	return createPipelineLayout_(ZPushConstants(ranges...), {});
}

template<class... PC__> ZPipelineLayout
DescriptorSetBindingManager::createPipelineLayout (std::initializer_list<ZDescriptorSetLayout> dsLayouts, const ZPushRange<PC__>&... ranges)
{
	return createPipelineLayout_(ZPushConstants(ranges...), dsLayouts);
}

inline VkDescriptorType assertIfNotTexel(const VkBufferUsageFlags& usage)
{
    if ((usage & VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT) ^ (usage & VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT))
    {
        if (usage & VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT)
            return VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
        return VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    }
    ASSERTFALSE("Texel must have VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT "
                " or VK_BUFFER_USAGE_2_UNIFORM_TEXEL_BUFFER_BIT");
    return {};
}
template<VkFormat TexelFormat>
uint32_t DescriptorSetBindingManager::addBinding (
    ZTexelBuffer<TexelFormat>   texelBuffer,
    VkShaderStageFlags          stageFlags,
    VkDescriptorBindingFlags    bindingFlags)
{
    const VkDescriptorType descriptorType = assertIfNotTexel(
        texelBuffer.buffer.template getParamRef<VkBufferCreateInfo>().usage);
    return addBinding(texelBuffer.createView(), descriptorType, stageFlags, bindingFlags);
}

template<VkFormat TexelFormat>
uint32_t DescriptorSetBindingManager::addBinding (
    uint32_t                    suggestedBinding,
    ZTexelBuffer<TexelFormat>   texelBuffer,
    VkShaderStageFlags          stageFlags,
    VkDescriptorBindingFlags    bindingFlags)
{
    const VkDescriptorType descriptorType = assertIfNotTexel(
        texelBuffer.buffer.template getParamRef<VkBufferCreateInfo>().usage);
    return addBinding(suggestedBinding, texelBuffer.createView(), descriptorType, stageFlags, bindingFlags);
}

template<VkFormat TexelFormat>
uint32_t DescriptorSetBindingManager::addArrayBinding(
    const std::vector<ZTexelBuffer<TexelFormat>>& texelBuffers,
    VkShaderStageFlags stageFlags, VkDescriptorBindingFlags bindingFlags)
{
    uint32_t elements = 0;
    ASSERTMSG(texelBuffers.size(), "Array must not be empty");
    for (uint32_t i = 0; i < texelBuffers.size(); ++i)
    {
        add_cref<ZTexelBuffer<TexelFormat>> buffer = texelBuffers[i];
        for (uint32_t j = i + 1; j < texelBuffers.size(); ++j) {
            UNREF(buffer); UNREF(j);
        }
        elements = elements + buffer.elements;
    }
    add_cref<ZTexelBuffer<TexelFormat>> texel = texelBuffers[0];
    const ZBufferUsageFlags usage = texel.bufferUsageFlags +
        (texel.storageORuniform ? VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT : VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT);
    ZBuffer buffer = createBuffer(device, texel.format, elements, usage, texel.memoryProps, texel.bufferCreateFlags);
    std::vector<ZBufferView> bufferViews(texelBuffers.size());
    const uint32_t pixelByteSize = formatGetInfo(texel.format).pixelByteSize;
    VkDeviceSize offset = 0;
    for (uint32_t i = 0; i < texelBuffers.size(); ++i) {
        const VkDeviceSize range = texelBuffers[i].elements * pixelByteSize;
        bufferViews[i] = createBufferView(buffer, offset, range, (VkBufferCreateFlags)0, TexelFormat);
        offset = offset + range;
    }
    return addArrayBinding(bufferViews, texel.storageORuniform
                                        ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER
                                        : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, stageFlags, bindingFlags);}

std::vector<VkDescriptorType> makeDescriptorTypeVector();

} // namespace vtf

#endif // __VTF_PIPELINE_LAYOUT_HPP_INCLUDED__
