# Copyright (c) 2026 MidnightHammer-code
# This source code is licensed under the MIT license
# LICENSE file in the root directory of this source tree.

cmake_minimum_required(VERSION 3.10)
project(voxel_Engine VERSION 2.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Vulkan validation layers are compiled in only when enabled.
# Enable with: cmake -DENABLE_VULKAN_VALIDATION_LAYERS=ON ..
option(ENABLE_VULKAN_VALIDATION_LAYERS "Enable Vulkan validation layers" OFF)

# Debug mode only for Hammer, this should only be used for the Hammer *.cpp, NO DEPENDENCIES
option(ENABLE_HAMMER_DEBUG "Enable Hammer debug mode" OFF)


if(ENABLE_VULKAN_VALIDATION_LAYERS)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DENABLE_VULKAN_VALIDATION_LAYERS")
endif()

if(ENABLE_HAMMER_DEBUG)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DENABLE_HAMMER_DEBUG")
endif()

set(SOURCE_FILES
    test.cpp
    ../../src/Engine.cpp
    ../../src/EngineInstance.cpp
    ../../src/EngineSwapchain.cpp
    ../../src/EngineDescriptors.cpp
    ../../src/EngineCommands.cpp
    ../../src/EngineImgui.cpp
    ../../src/ShadowPipeline.cpp
    ../../src/Images.cpp
    ../../src/Mesh.cpp
    ../../src/Model.cpp
    ../../src/Utility.cpp
    ../../src/Camera.cpp
    ../../src/Rect.cpp
    ../../src/Buffers.cpp
    ../../src/FrameRate.cpp
    ../../src/Pipeline.cpp
    ../../src/SSBO.cpp
    ../../src/AsyncLogger.cpp
    ../../src/FontTexture.cpp
    ../../src/Texture.cpp
    ../../src/FontHelper.cpp
    # Imgui source files
    ../../lib/imgui/imgui.cpp
    ../../lib/imgui/imgui_demo.cpp
    ../../lib/imgui/imgui_draw.cpp
    ../../lib/imgui/imgui_tables.cpp
    ../../lib/imgui/imgui_widgets.cpp
    ../../lib/imgui/imgui_impl_glfw.cpp
    ../../lib/imgui/imgui_impl_vulkan.cpp
)

find_package(Vulkan REQUIRED)
find_package(glm CONFIG REQUIRED) # Standard for most package managers
find_package(glfw3 REQUIRED)

add_executable(${PROJECT_NAME} ${SOURCE_FILES})

target_compile_definitions(voxel_Engine PUBLIC GLM_ENABLE_EXPERIMENTAL)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
    Vulkan::Vulkan
    glfw
    glm::glm
)

if(WIN32 AND NOT MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE -Wall)
    target_link_libraries(${PROJECT_NAME} PRIVATE -static-libgcc -static-libstdc++)
    
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

if(UNIX AND NOT APPLE)
    target_link_libraries(${PROJECT_NAME} PRIVATE pthread dl)
endif()