cmake_minimum_required(VERSION 3.7)

project(entt_dino LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_INSTALL_PREFIX ${PROJECT_SOURCE_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/bin)

if(MSVC)
  add_compile_options(/FS)
endif()

set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set_source_files_properties(*.cc LANGUAGE CXX)
set_source_files_properties(*.h LANGUAGE CXX)

set(CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)

find_package(SDL2 CONFIG QUIET)
if(SDL2_FOUND)
  find_package(SDL2_image CONFIG REQUIRED)
  find_package(SDL2_ttf CONFIG REQUIRED)
  find_package(SDL2_mixer CONFIG REQUIRED)
  set(SDL_LIBRARIES 
    $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main> 
    $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
    $<IF:$<TARGET_EXISTS:SDL2_image::SDL2_image>,SDL2_image::SDL2_image,SDL2_image::SDL2_image-static>
    $<IF:$<TARGET_EXISTS:SDL2_ttf::SDL2_ttf>,SDL2_ttf::SDL2_ttf,SDL2_ttf::SDL2_ttf-static>
    $<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer>,SDL2_mixer::SDL2_mixer,SDL2_mixer::SDL2_mixer-static>
  )
else()
  find_package(SDL2 REQUIRED COMPONENTS main)
  find_package(SDL2_image REQUIRED)
  find_package(SDL2_ttf REQUIRED)
  find_package(SDL2_mixer REQUIRED)
  set(SDL_LIBRARIES ${SDL2_LIBS} ${SDL2_IMAGE_LIBRARIES} ${SDL2_TTF_LIBRARIES} ${SDL2_MIXER_LIBRARIES})
endif()

set(ENTT_INCLUDE_NATVIS ON CACHE BOOL "" FORCE)

add_subdirectory(ext EXCLUDE_FROM_ALL)

file(GLOB_RECURSE ALL_SOURCE_FILES
  "${PROJECT_SOURCE_DIR}/src/*.cc"
  "${PROJECT_SOURCE_DIR}/src/*.h"
)

source_group(TREE "${PROJECT_SOURCE_DIR}/src" PREFIX "Source Files" FILES ${ALL_SOURCE_FILES})

include_directories(${SDL2_INCLUDE_DIRS} ${SDL2main_INCLUDE_DIRS} ${SDL2_IMAGE_INCLUDE_DIRS} ${SDL2_TTF_INCLUDE_DIRS} ${SDL2_MIXER_INCLUDE_DIRS} "${CMAKE_SOURCE_DIR}/src")

# Common sources shared between targets (excluding entry points)
set(COMMON_SOURCES ${ALL_SOURCE_FILES})
list(FILTER COMMON_SOURCES EXCLUDE REGEX ".*/main\\.cc$")
list(FILTER COMMON_SOURCES EXCLUDE REGEX ".*/entt_visualizer_main\\.cc$")

# Windows socket libraries (WinSock2) and networking dependencies
if(WIN32)
  set(SOCKET_LIBRARIES ws2_32 wsock32 iphlpapi)
else()
  set(SOCKET_LIBRARIES)
endif()

# Primary application: entt_dino
add_executable(${PROJECT_NAME} ${COMMON_SOURCES} "${PROJECT_SOURCE_DIR}/src/main.cc")
target_link_libraries(${PROJECT_NAME} ${SDL_LIBRARIES} EnTT spdlog nlohmann_json::nlohmann_json imgui ${SOCKET_LIBRARIES})
target_compile_definitions(${PROJECT_NAME} PRIVATE $<$<CONFIG:Debug>:SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_DEBUG _DEBUG>)

# Standalone visualizer application: entt_visualizer
add_executable(entt_visualizer ${COMMON_SOURCES} "${PROJECT_SOURCE_DIR}/src/entt_visualizer_main.cc")
target_link_libraries(entt_visualizer ${SDL_LIBRARIES} EnTT spdlog nlohmann_json::nlohmann_json imgui ${SOCKET_LIBRARIES})
target_compile_definitions(entt_visualizer PRIVATE $<$<CONFIG:Debug>:SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_DEBUG _DEBUG>)


