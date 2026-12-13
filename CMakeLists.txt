cmake_minimum_required(VERSION 3.16)
project(Archipelago LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Every library is bundled in external/, so no internet connection is needed.
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)   # X11 (and XWayland) on Linux
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/glfw EXCLUDE_FROM_ALL)

file(GLOB IMGUI_SRC CONFIGURE_DEPENDS external/imgui/*.cpp)
add_library(thirdparty STATIC ${IMGUI_SRC} external/glad/src/gl.c)
target_include_directories(thirdparty SYSTEM PUBLIC
  external/glad/include external/imgui external/glm external/stb)
target_link_libraries(thirdparty PUBLIC glfw)

file(GLOB APP_SRC CONFIGURE_DEPENDS src/*.cpp src/*.h)
file(GLOB SHADER_SRC CONFIGURE_DEPENDS shaders/*)
add_executable(Archipelago ${APP_SRC})
target_compile_definitions(Archipelago PRIVATE
  ARCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}" GLFW_INCLUDE_NONE GLM_ENABLE_EXPERIMENTAL)
find_package(Threads REQUIRED)
target_link_libraries(Archipelago PRIVATE thirdparty Threads::Threads)

if(MSVC)
  target_compile_options(Archipelago PRIVATE /W3 /utf-8 /fp:fast)
  target_compile_definitions(Archipelago PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
  set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT Archipelago)
else()
  target_compile_options(Archipelago PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
  target_compile_options(Archipelago PRIVATE $<$<CONFIG:Release>:-O3 -ffast-math>)
endif()
if(MINGW)
  target_link_options(Archipelago PRIVATE -static)
endif()

# Put shaders/ and assets/ next to the executable.
add_custom_command(TARGET Archipelago POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:Archipelago>/shaders
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets  $<TARGET_FILE_DIR:Archipelago>/assets)
