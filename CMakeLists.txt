cmake_minimum_required(VERSION 3.16)
project(Ourverse CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SDL2 REQUIRED)
find_package(OpenGL REQUIRED)
find_package(GLEW REQUIRED)
find_package(Threads REQUIRED)
find_path(GLM_INCLUDE_DIR glm/glm.hpp REQUIRED)

add_executable(ourverse
  src/main.cpp src/app.cpp src/common.cpp src/cosmology.cpp src/stellar.cpp src/orbit.cpp
  src/galaxymodel.cpp src/universe.cpp src/gl_util.cpp src/renderer.cpp src/ui.cpp src/texture.cpp)

target_include_directories(ourverse PRIVATE ${GLM_INCLUDE_DIR} ${SDL2_INCLUDE_DIRS})
if(TARGET SDL2::SDL2)
  target_link_libraries(ourverse PRIVATE SDL2::SDL2)
else()
  target_link_libraries(ourverse PRIVATE ${SDL2_LIBRARIES})
endif()
target_link_libraries(ourverse PRIVATE OpenGL::GL GLEW::GLEW Threads::Threads)
target_compile_definitions(ourverse PRIVATE OURVERSE_DATA_DIR="${CMAKE_SOURCE_DIR}/data")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(ourverse PRIVATE -Wall -Wno-unused-parameter)
endif()
