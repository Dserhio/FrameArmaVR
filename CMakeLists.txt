cmake_minimum_required(VERSION 3.24)
project(FrameArmaVR VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenXR REQUIRED)

add_executable(framearma_probe WIN32 src/main.cpp)
target_link_libraries(framearma_probe PRIVATE OpenXR::openxr_loader)
target_compile_definitions(framearma_probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
if(MSVC)
  target_compile_options(framearma_probe PRIVATE /W4 /permissive-)
endif()
