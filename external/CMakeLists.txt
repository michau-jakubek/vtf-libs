set(external_repos stb stl_reader glm tinygltf magic_enum)

#message("SOURCE ${CMAKE_SOURCE_DIR}")
#message("CURRENT_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}")

add_custom_target(external ALL)

add_custom_command(TARGET external PRE_BUILD
				WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
				COMMAND ${Python_EXECUTABLE} "fetch_externals.py" ${external_repos})

#include(FetchContent)
#FetchContent_Declare(
#  magic_enum
#  GIT_REPOSITORY https://github.com/Neargye/magic_enum.git
#  GIT_TAG        master # or concrete version, e.g. v0.9.5
#)
#FetchContent_MakeAvailable(magic_enum)
## connect to the target:
#target_link_libraries(my_target PRIVATE magic_enum::magic_enum)
