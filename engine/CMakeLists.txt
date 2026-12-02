add_library(afl_engine STATIC
    src/audio/AudioSystem.cpp
    src/core/Log.cpp
    src/core/Paths.cpp
    src/data/StbImpl.cpp
    src/data/Theme.cpp
    src/platform/Window.cpp
    src/rhi/Device.cpp
    src/rhi/Gpu.cpp
    src/rhi/PipelineBuilder.cpp
    src/rhi/VmaImpl.cpp
    src/rhi/Swapchain.cpp
    src/rhi/Shader.cpp
    src/renderer/Renderer.cpp
    src/renderer/BackdropPass.cpp
    src/renderer/SkyPass.cpp
    src/renderer/PostPass.cpp
    src/renderer/DynamicResolution.cpp
    src/renderer/MosaicPass.cpp
    src/renderer/SceneRenderer.cpp
    src/renderer/OffscreenTarget.cpp
    src/scene/CgltfImpl.cpp
    src/scene/ColorMesh.cpp
    src/scene/SkinnedModel.cpp
    src/scene/HandGrip.cpp
    src/ui/UiRenderer.cpp
    src/ui/UiSystem.cpp
)
# Code tiers compilé dans le moteur : on ne lui applique pas nos avertissements stricts.
set_source_files_properties(src/rhi/VmaImpl.cpp src/data/StbImpl.cpp src/scene/CgltfImpl.cpp PROPERTIES COMPILE_OPTIONS "-w")
target_include_directories(afl_engine PUBLIC include)
target_link_libraries(afl_engine PUBLIC volk vma stb cgltf SDL3::SDL3-static glm::glm spdlog::spdlog pugixml::pugixml
    RmlUi::RmlUi rmlui_platform_sdl)
target_compile_definitions(afl_engine PUBLIC
    $<$<CONFIG:Debug>:AFL_DEBUG=1>
    GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_FORCE_RADIANS)
target_compile_options(afl_engine PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
    -Wno-missing-field-initializers)  # idiome Vulkan : VkXxx info{VK_STRUCTURE_TYPE_...}
