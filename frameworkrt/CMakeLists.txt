set(frameworkrt_files
	vtfFrameworkRT.cpp
	vtfFrameworkRT.hpp

	../rejtrejsing/vtfRTTypes.cpp
)

add_library(frameworkrt STATIC ${frameworkrt_files})
target_include_directories(frameworkrt PRIVATE ../framework)
target_include_directories(frameworkrt PRIVATE ../rejtrejsing)

