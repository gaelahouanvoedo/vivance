#pragma once

#include <filesystem>

#include <volk.h>

namespace afl {

// Module de shader SPIR-V (compilé au build par glslang), détruit automatiquement.
class ShaderModule {
public:
    ShaderModule(VkDevice device, const std::filesystem::path& spirvFile);
    ~ShaderModule();
    ShaderModule(const ShaderModule&) = delete;
    ShaderModule& operator=(const ShaderModule&) = delete;

    VkShaderModule handle() const { return module_; }

private:
    VkDevice device_;
    VkShaderModule module_ = VK_NULL_HANDLE;
};

} // namespace afl
