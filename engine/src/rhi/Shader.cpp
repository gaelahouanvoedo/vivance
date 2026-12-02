#include "afl/rhi/Shader.hpp"
#include "afl/core/Error.hpp"

#include <fstream>
#include <vector>

namespace afl {

ShaderModule::ShaderModule(VkDevice device, const std::filesystem::path& spirvFile) : device_(device) {
    std::ifstream file(spirvFile, std::ios::binary | std::ios::ate);
    if (!file) {
        fail("Shader introuvable : " + spirvFile.string());
    }
    const auto size = static_cast<size_t>(file.tellg());
    if (size == 0 || size % sizeof(uint32_t) != 0) {
        fail("Shader SPIR-V invalide : " + spirvFile.string());
    }
    std::vector<uint32_t> code(size / sizeof(uint32_t));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(code.data()), static_cast<std::streamsize>(size));

    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = size;
    info.pCode = code.data();
    AFL_VK(vkCreateShaderModule(device_, &info, nullptr, &module_));
}

ShaderModule::~ShaderModule() {
    if (module_) {
        vkDestroyShaderModule(device_, module_, nullptr);
    }
}

} // namespace afl
