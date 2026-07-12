set(rt_headers
	vtfRTTypes.hpp
	vtfRTLayoutManager.hpp
	vtfRTShaderCollection.hpp
	vtfRTPipeline.hpp
)

set(rt_sources
	vtfRTTypes.cpp
	vtfRTLayoutManager.cpp
	vtfRTShaderCollection.cpp
	vtfRTPipeline.cpp
	vtfRTUnitTests.cpp
)

set(rt_libs console framework driver)

add_library(rejtrejsing STATIC ${rt_headers} ${rt_sources})

target_include_directories(rejtrejsing
                           BEFORE PRIVATE ${GLFW3_INCLUDE_DIR}
                           BEFORE PRIVATE ${VULKAN_INCLUDE_DIR}
                           AFTER PRIVATE  ${console_headers}
                           AFTER PRIVATE  ${CMAKE_CURRENT_SOURCE_DIR}
                           )
target_link_libraries(rejtrejsing pdriver driver ${rt_libs})

