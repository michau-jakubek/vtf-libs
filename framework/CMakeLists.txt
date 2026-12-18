if(DESCRIPTOR_HEAP_AVAILABLE)
    set(descriptor_heap_files
		vtfDescriptorHeap.cpp
		vtfDescriptorHeap.hpp
		vtfDSBMgrDescriptorHeap.cpp)
endif()

if (SELF_TESTS)
	add_definitions(-DSELF_TESTS=1)
	set(framework_self_tests_files
			vtfDSBMgrSelfTests.cpp
		)
endif()

set(framework_files
	vtf_libs_version.hpp
	${framework_self_tests_files}
	demangle.hpp
	demangle.cpp
	stb_image.cpp
	stb_image.hpp
    vtf_tiny_gltf.hpp
	vtfLocale.cpp
	vtfLocale.hpp
	vtfVulkan.hpp
	vtfFilesystem.hpp
	vtfZInstanceDeviceInterface.cpp
	vtfZInstanceDeviceInterface.hpp
	vtfZDeletable.cpp
	vtfZDeletable.hpp
	vtfBacktrace.cpp
	vtfBacktrace.hpp
	vtfCUtils.cpp
	vtfCUtils.hpp
    vtfIotaUtils.hpp
	vtfStrictTemplates.hpp
	vtfVkUtils.hpp
	vtfVkUtils.cpp
	vtfZUtils.cpp
	vtfZUtils.hpp
	vtfZSharedObjects.cpp
	vtfTemplateUtils.hpp
	vtfCopyUtils.hpp
	vtfFloat16.cpp
	vtfFloat16.hpp
	vtfFormatUtils.cpp
	vtfFormatUtils.hpp
	vtfStructUtils.cpp
	vtfStructUtils.hpp
	vtfExtensions.cpp
	vtfExtensions.hpp
	vtfTermColor.cpp
	vtfTermColor.hpp
	vtfCommandLine.hpp
	vtfCommandLine.cpp
	vtfPrettyPrinter.cpp
	vtfPrettyPrinter.hpp
	vtfVector.hpp
	vtfMatrix.cpp
	vtfMatrix.hpp
	vtfZDeviceMemory.cpp
	vtfZDeviceMemory.hpp
	vtfThreadSafeLogger.cpp
	vtfThreadSafeLogger.hpp
	vtfThreadPool.cpp
	vtfThreadPool.hpp
	vtfThreadPoolHelpers.hpp
	vtfProgressRecorder.cpp
	vtfProgressRecorder.hpp
	vtfZBarriers.cpp
	vtfZBarriers.hpp
	vtfZBarriers2.cpp
	vtfZBarriers2.hpp
	vtfZBuffer.cpp
	vtfZBuffer.hpp
	vtfZImage.cpp
	vtfZImage.hpp
	vtfZSharedDevice.cpp
	vtfZSharedDevice.hpp
	vtfTextImage.cpp
	vtfTextImage.hpp
	vtfZCommandBuffer.cpp
	vtfZCommandBuffer.hpp
	vtfZDeviceMemory.hpp
	vtfProgramCollection.cpp
	vtfProgramCollection.hpp
	vtfZShaderObject.hpp
	vtfShaderObjectCollection.cpp
	vtfShaderObjectCollection.hpp
	vtfDebugMessenger.cpp
	vtfDebugMessenger.hpp
	vtfDSBMgr.cpp
    vtfDSBMgrDescriptorBuffer.cpp
    ${descriptor_heap_files}
	vtfDSBMgr.hpp
    vtfZTexelBuffer.inl
	vtfZPipeline.cpp
	vtfZPipeline.hpp
	vtfVertexInput.cpp
	vtfVertexInput.hpp
	vtfObjectLoader.cpp
	vtfObjectLoader.hpp
	vtfGlfwEvents.cpp
	vtfGlfwEvents.hpp
	vtfContext.cpp
	vtfContext.hpp
	vtfCanvas.cpp
	vtfCanvas.hpp
	vtfZSpecializationInfo.cpp
	vtfZSpecializationInfo.hpp
	vtfZPushConstants.cpp
	vtfZPushConstants.hpp
	vtfCogwheelTools.cpp
	vtfCogwheelTools.hpp
    vtfZRenderPass.cpp
    vtfZRenderPass.hpp
    vtfZRenderPass2.cpp
    vtfZRenderPass2.hpp
    vtfStructGenerator.cpp
    vtfStructGenerator.hpp
    vtfCooperativeMatrixUtils.cpp
    vtfCooperativeMatrixUtils.hpp
)

set(framework_libs pdriver driver compiler frameworkrt)

if(WIN32)
list(APPEND framework_libs dbghelp)
endif()

add_library(framework STATIC ${framework_files})
target_include_directories(framework BEFORE PRIVATE ${GLFW3_INCLUDE_DIR})
target_include_directories(framework BEFORE PRIVATE ${VULKAN_INCLUDE_DIR})
target_include_directories(framework PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(framework ${framework_libs})
add_definitions(-DVULKAN_DRIVER="${VULKAN_DRIVER}")

