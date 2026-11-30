// Backend Vulkan: programas (SPIR-V + reflexao), uniforms, descriptor sets e
// pipelines (um por combinacao de estado).

#include "VulkanDevice.h"

#include "../../Core/FileSystem.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unordered_map>

namespace Vertex::RHI::Vulkan
{
    namespace
    {
        // Uniform comum: location = byte no bloco. Textura: SamplerBase + indice.
        constexpr int SamplerBase = 1 << 24;

        std::string WithoutCarriageReturns(const char* text)
        {
            std::string out;
            if (!text) return out;
            for (const char* p = text; *p; ++p)
            {
                if (*p != '\r') out.push_back(*p);
            }
            return out;
        }

        bool ReadBinary(const std::string& path, std::vector<std::uint32_t>& words)
        {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file) return false;
            const std::streamsize size = file.tellg();
            if (size <= 0 || size % 4 != 0) return false;
            words.resize(static_cast<std::size_t>(size / 4));
            file.seekg(0);
            return static_cast<bool>(file.read(reinterpret_cast<char*>(words.data()), size));
        }

        // Locations de entrada do vertex shader, lidas direto do SPIR-V.
        // (O OpenGL ignora atributo que o shader nao usa; o Vulkan reclama.)
        std::vector<std::uint32_t> InputLocations(const std::vector<std::uint32_t>& words)
        {
            constexpr std::uint32_t OpTypeMatrix = 24, OpTypePointer = 32, OpVariable = 59, OpDecorate = 71;
            constexpr std::uint32_t DecorationLocation = 30, StorageInput = 1;

            std::unordered_map<std::uint32_t, std::uint32_t> location, matrixColumns, pointee;
            std::vector<std::pair<std::uint32_t, std::uint32_t>> inputs;   // (variavel, tipo ponteiro)

            for (std::size_t i = 5; i < words.size();)
            {
                const std::uint32_t count = words[i] >> 16;
                const std::uint32_t op = words[i] & 0xFFFFu;
                if (count == 0 || i + count > words.size()) break;

                if (op == OpDecorate && count >= 4 && words[i + 2] == DecorationLocation) location[words[i + 1]] = words[i + 3];
                else if (op == OpTypeMatrix && count >= 4) matrixColumns[words[i + 1]] = words[i + 3];
                else if (op == OpTypePointer && count >= 4) pointee[words[i + 1]] = words[i + 3];
                else if (op == OpVariable && count >= 4 && words[i + 3] == StorageInput) inputs.emplace_back(words[i + 2], words[i + 1]);

                i += count;
            }

            std::vector<std::uint32_t> result;
            for (const auto& [variable, pointer] : inputs)
            {
                auto loc = location.find(variable);
                if (loc == location.end()) continue;   // gl_VertexIndex e outros embutidos
                std::uint32_t slots = 1;
                auto type = pointee.find(pointer);
                if (type != pointee.end())
                {
                    auto columns = matrixColumns.find(type->second);
                    if (columns != matrixColumns.end()) slots = columns->second;   // mat4 = 4 locations
                }
                for (std::uint32_t s = 0; s < slots; ++s) result.push_back(loc->second + s);
            }
            return result;
        }

        VkFormat AttributeFormat(const VertexAttribute& a)
        {
            const int n = std::clamp(a.components, 1, 4);
            switch (a.type)
            {
            case AttributeType::UInt8:
            {
                static const VkFormat unorm[] = { VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8_UNORM, VK_FORMAT_R8G8B8A8_UNORM };
                static const VkFormat scaled[] = { VK_FORMAT_R8_USCALED, VK_FORMAT_R8G8_USCALED, VK_FORMAT_R8G8B8_USCALED, VK_FORMAT_R8G8B8A8_USCALED };
                return a.normalized ? unorm[n - 1] : scaled[n - 1];
            }
            case AttributeType::UInt16:
            {
                static const VkFormat unorm[] = { VK_FORMAT_R16_UNORM, VK_FORMAT_R16G16_UNORM, VK_FORMAT_R16G16B16_UNORM, VK_FORMAT_R16G16B16A16_UNORM };
                static const VkFormat scaled[] = { VK_FORMAT_R16_USCALED, VK_FORMAT_R16G16_USCALED, VK_FORMAT_R16G16B16_USCALED, VK_FORMAT_R16G16B16A16_USCALED };
                return a.normalized ? unorm[n - 1] : scaled[n - 1];
            }
            default:
            {
                static const VkFormat floats[] = { VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT };
                return floats[n - 1];
            }
            }
        }

        VkBlendFactor Factor(std::uint8_t f)
        {
            switch (static_cast<BlendFactor>(f))
            {
            case BlendFactor::Zero: return VK_BLEND_FACTOR_ZERO;
            case BlendFactor::One: return VK_BLEND_FACTOR_ONE;
            case BlendFactor::OneMinusSrcAlpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            default: return VK_BLEND_FACTOR_SRC_ALPHA;
            }
        }
    }

    std::size_t VulkanDevice::PipelineKeyHash::operator()(const PipelineKey& key) const
    {
        // FNV-1a sobre os bytes (a chave e zerada antes de preencher).
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(&key);
        std::uint64_t hash = 1469598103934665603ull;
        for (std::size_t i = 0; i < sizeof(PipelineKey); ++i)
        {
            hash ^= bytes[i];
            hash *= 1099511628211ull;
        }
        return static_cast<std::size_t>(hash);
    }

    bool VulkanDevice::PipelineKeyEqual::operator()(const PipelineKey& a, const PipelineKey& b) const
    {
        return std::memcmp(&a, &b, sizeof(PipelineKey)) == 0;
    }

    // =====================================================================
    // Programas
    // =====================================================================

    // O Shader entrega o texto GLSL (igual ao OpenGL). O build guardou, ao lado
    // de cada SPIR-V, as fontes que o geraram (source.vert/source.frag): o
    // programa certo e o que tem exatamente as mesmas fontes.
    bool VulkanDevice::FindProgramFiles(const char* vertexSource, const char* fragmentSource, std::string& folder)
    {
        if (!programFoldersLoaded)
        {
            programFoldersLoaded = true;
            // Caminho absoluto: o editor muda a pasta atual ao abrir um projeto.
            std::error_code ec;
            const std::string root = std::filesystem::absolute(FileSystem::ResolvePath("Shaders/spirv"), ec).string();

            for (const auto& entry : std::filesystem::directory_iterator(root, ec))
            {
                if (!entry.is_directory()) continue;
                const std::string dir = entry.path().string();
                std::string vert, frag;
                if (FileSystem::ReadTextFile(dir + "/source.vert", vert) && FileSystem::ReadTextFile(dir + "/source.frag", frag))
                {
                    programFolders[WithoutCarriageReturns(vert.c_str()) + '\x01' + WithoutCarriageReturns(frag.c_str())] = dir;
                }
            }
        }

        auto it = programFolders.find(WithoutCarriageReturns(vertexSource) + '\x01' + WithoutCarriageReturns(fragmentSource));
        if (it == programFolders.end()) return false;
        folder = it->second;
        return true;
    }

    ProgramHandle VulkanDevice::CreateProgram(const char* vertexSource, const char* fragmentSource, const char* label, std::string& log)
    {
        log.clear();
        const std::string name = label && label[0] ? label : "programa";

        std::string folder;
        if (!FindProgramFiles(vertexSource, fragmentSource, folder))
        {
            log = "sem SPIR-V para " + name + ". Todo programa precisa estar em cmake/VertexShaders.cmake "
                  "(e o build precisa ter rodado depois da ultima mudanca no shader).";
            return {};
        }

        auto program = std::make_unique<Program>();
        program->label = name;

        std::string error;
        if (!program->reflection.LoadFile(folder + "/reflection.txt", error))
        {
            log = name + ": reflexao invalida: " + error;
            return {};
        }

        VkDevice device = context.GetDevice();

        for (int stage = 0; stage < 2; ++stage)
        {
            std::vector<std::uint32_t> words;
            // Com depth clip control: o vertex shader original (z do OpenGL).
            const bool glDepth = stage == 0 && context.GetInfo().depthClipControl;
            const std::string path = folder + (stage == 0 ? (glDepth ? "/gl/vert.spv" : "/vert.spv") : "/frag.spv");
            if (!ReadBinary(path, words))
            {
                log = name + ": nao leu " + path;
                DestroyProgramNow(*program);
                return {};
            }

            if (stage == 0) program->vertexInputs = InputLocations(words);

            auto moduleInfo = MakeVk<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
            moduleInfo.codeSize = words.size() * 4;
            moduleInfo.pCode = words.data();
            VkShaderModule& module = stage == 0 ? program->vertex : program->fragment;
            if (vkCreateShaderModule(device, &moduleInfo, nullptr, &module) != VK_SUCCESS)
            {
                log = name + ": SPIR-V recusado pelo driver (" + path + ")";
                DestroyProgramNow(*program);
                return {};
            }
        }

        // Set 0: bloco de uniforms + uma textura por sampler.
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        const ShaderReflection& reflection = program->reflection;
        const VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

        if (reflection.blockBinding >= 0 && reflection.blockSize > 0)
        {
            VkDescriptorSetLayoutBinding b{};
            b.binding = static_cast<std::uint32_t>(reflection.blockBinding);
            b.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            b.descriptorCount = 1;
            b.stageFlags = stages;
            bindings.push_back(b);
        }

        for (const ShaderReflection::Sampler& s : reflection.samplers)
        {
            VkDescriptorSetLayoutBinding b{};
            b.binding = static_cast<std::uint32_t>(s.binding);
            b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b.descriptorCount = 1;
            b.stageFlags = stages;
            bindings.push_back(b);
        }

        auto setInfo = MakeVk<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
        setInfo.bindingCount = static_cast<std::uint32_t>(bindings.size());
        setInfo.pBindings = bindings.data();

        auto layoutInfo = MakeVk<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &program->setLayout;

        if (vkCreateDescriptorSetLayout(device, &setInfo, nullptr, &program->setLayout) != VK_SUCCESS ||
            vkCreatePipelineLayout(device, &layoutInfo, nullptr, &program->layout) != VK_SUCCESS)
        {
            log = name + ": nao criou o layout do programa";
            DestroyProgramNow(*program);
            return {};
        }

        program->block.assign(static_cast<std::size_t>(std::max(reflection.blockSize, 0)), 0);
        program->samplerUnits.assign(reflection.samplers.size(), 0);   // como no OpenGL: unidade 0

        const std::uint32_t id = nextId++;
        programs[id] = std::move(program);
        ++stats.programs;
        return ProgramHandle{ id };
    }

    void VulkanDevice::DestroyProgramNow(Program& program)
    {
        VkDevice device = context.GetDevice();
        if (program.layout) vkDestroyPipelineLayout(device, program.layout, nullptr);
        if (program.setLayout) vkDestroyDescriptorSetLayout(device, program.setLayout, nullptr);
        if (program.vertex) vkDestroyShaderModule(device, program.vertex, nullptr);
        if (program.fragment) vkDestroyShaderModule(device, program.fragment, nullptr);
        program.layout = VK_NULL_HANDLE;
        program.setLayout = VK_NULL_HANDLE;
        program.vertex = VK_NULL_HANDLE;
        program.fragment = VK_NULL_HANDLE;
    }

    void VulkanDevice::DestroyProgram(ProgramHandle& handle)
    {
        auto it = programs.find(handle.id);
        if (it != programs.end())
        {
            // Pipelines desse programa saem do cache (e sao apagados depois do quadro).
            std::vector<VkPipeline> dead;
            for (auto p = pipelines.begin(); p != pipelines.end();)
            {
                if (p->first.program == handle.id)
                {
                    dead.push_back(p->second);
                    p = pipelines.erase(p);
                }
                else
                {
                    ++p;
                }
            }

            std::shared_ptr<Program> program(std::move(it->second));
            programs.erase(it);
            --stats.programs;
            if (boundPipeline && std::find(dead.begin(), dead.end(), boundPipeline) != dead.end()) boundPipeline = VK_NULL_HANDLE;

            VkDevice device = context.GetDevice();
            Defer([this, device, program, dead]
            {
                for (VkPipeline p : dead) vkDestroyPipeline(device, p, nullptr);
                DestroyProgramNow(*program);
            });

            if (currentProgram == handle) currentProgram = {};
        }
        handle = {};
    }

    void VulkanDevice::UseProgram(ProgramHandle program)
    {
        currentProgram = program;
    }

    int VulkanDevice::GetUniformLocation(ProgramHandle handle, const char* name)
    {
        auto it = programs.find(handle.id);
        if (it == programs.end() || !name) return -1;
        const ShaderReflection& reflection = it->second->reflection;

        int offset = 0;
        if (reflection.FindUniform(name, &offset)) return offset;

        for (std::size_t i = 0; i < reflection.samplers.size(); ++i)
        {
            if (reflection.samplers[i].name == name) return SamplerBase + static_cast<int>(i);
        }

        return -1;
    }

    namespace
    {
        template <typename T>
        void WriteBlock(std::vector<std::uint8_t>& block, int offset, const T* values, std::size_t bytes)
        {
            if (offset < 0 || static_cast<std::size_t>(offset) + bytes > block.size()) return;
            std::memcpy(block.data() + offset, values, bytes);
        }
    }

    void VulkanDevice::SetUniformInt(int location, int value)
    {
        auto it = programs.find(currentProgram.id);
        if (it == programs.end() || location < 0) return;
        Program& program = *it->second;

        if (location >= SamplerBase)
        {
            const std::size_t index = static_cast<std::size_t>(location - SamplerBase);
            if (index < program.samplerUnits.size()) program.samplerUnits[index] = value;
            return;
        }

        WriteBlock(program.block, location, &value, sizeof(value));
    }

    void VulkanDevice::SetUniformFloat(int location, float value)
    {
        auto it = programs.find(currentProgram.id);
        if (it == programs.end() || location < 0 || location >= SamplerBase) return;
        WriteBlock(it->second->block, location, &value, sizeof(value));
    }

    void VulkanDevice::SetUniformVec2(int location, float x, float y)
    {
        auto it = programs.find(currentProgram.id);
        if (it == programs.end() || location < 0 || location >= SamplerBase) return;
        const float v[2] = { x, y };
        WriteBlock(it->second->block, location, v, sizeof(v));
    }

    void VulkanDevice::SetUniformVec3(int location, float x, float y, float z)
    {
        auto it = programs.find(currentProgram.id);
        if (it == programs.end() || location < 0 || location >= SamplerBase) return;
        const float v[3] = { x, y, z };
        WriteBlock(it->second->block, location, v, sizeof(v));
    }

    void VulkanDevice::SetUniformVec4(int location, float x, float y, float z, float w)
    {
        auto it = programs.find(currentProgram.id);
        if (it == programs.end() || location < 0 || location >= SamplerBase) return;
        const float v[4] = { x, y, z, w };
        WriteBlock(it->second->block, location, v, sizeof(v));
    }

    void VulkanDevice::SetUniformMat4(int location, const float* matrices, int count)
    {
        auto it = programs.find(currentProgram.id);
        if (it == programs.end() || location < 0 || location >= SamplerBase || !matrices || count <= 0) return;
        // mat4 no std140: 64 bytes por matriz, seguidas (mesma ordem de colunas do OpenGL).
        Program& program = *it->second;
        const std::size_t room = program.block.size() > static_cast<std::size_t>(location) ? (program.block.size() - static_cast<std::size_t>(location)) / 64 : 0;
        const std::size_t n = std::min(static_cast<std::size_t>(count), room);
        WriteBlock(program.block, location, matrices, n * 64);
    }

    // =====================================================================
    // Descriptor sets (um por desenho, de um pool do quadro)
    // =====================================================================

    VkDescriptorSet VulkanDevice::AllocateDescriptorSet(VkDescriptorSetLayout layout)
    {
        Frame& frame = frames[frameIndex];
        VkDevice device = context.GetDevice();

        for (;;)
        {
            if (frame.descriptorPool >= frame.descriptorPools.size())
            {
                const VkDescriptorPoolSize sizes[] = {
                    { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1024 },
                    { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8192 },
                };
                auto poolInfo = MakeVk<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
                poolInfo.maxSets = 1024;
                poolInfo.poolSizeCount = 2;
                poolInfo.pPoolSizes = sizes;

                VkDescriptorPool pool = VK_NULL_HANDLE;
                const VkResult r = vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool);
                if (r != VK_SUCCESS)
                {
                    Fail("nao criou o pool de descriptors", r);
                    return VK_NULL_HANDLE;
                }
                frame.descriptorPools.push_back(pool);
            }

            auto allocInfo = MakeVk<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
            allocInfo.descriptorPool = frame.descriptorPools[frame.descriptorPool];
            allocInfo.descriptorSetCount = 1;
            allocInfo.pSetLayouts = &layout;

            VkDescriptorSet set = VK_NULL_HANDLE;
            const VkResult r = vkAllocateDescriptorSets(device, &allocInfo, &set);
            if (r == VK_SUCCESS) return set;

            if (r != VK_ERROR_OUT_OF_POOL_MEMORY && r != VK_ERROR_FRAGMENTED_POOL)
            {
                Fail("nao alocou descriptor set", r);
                return VK_NULL_HANDLE;
            }

            ++frame.descriptorPool;   // pool cheio: o proximo
        }
    }

    bool VulkanDevice::BindProgramResources(Program& program)
    {
        const ShaderReflection& reflection = program.reflection;
        if (program.setLayout == VK_NULL_HANDLE) return false;
        if (reflection.samplers.empty() && (reflection.blockBinding < 0 || program.block.empty())) return true;

        VkDescriptorSet set = AllocateDescriptorSet(program.setLayout);
        if (!set) return false;

        std::vector<VkWriteDescriptorSet> writes;
        writes.reserve(reflection.samplers.size() + 1);
        std::vector<VkDescriptorImageInfo> imageInfos(reflection.samplers.size());
        VkDescriptorBufferInfo bufferInfo{};

        if (reflection.blockBinding >= 0 && !program.block.empty())
        {
            const std::size_t alignment = static_cast<std::size_t>(properties.limits.minUniformBufferOffsetAlignment);
            UploadSpace space = Upload(program.block.size(), alignment);
            if (!space.data) return false;
            std::memcpy(space.data, program.block.data(), program.block.size());

            bufferInfo.buffer = space.buffer;
            bufferInfo.offset = space.offset;
            bufferInfo.range = program.block.size();

            auto write = MakeVk<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
            write.dstSet = set;
            write.dstBinding = static_cast<std::uint32_t>(reflection.blockBinding);
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            write.pBufferInfo = &bufferInfo;
            writes.push_back(write);
        }

        for (std::size_t i = 0; i < reflection.samplers.size(); ++i)
        {
            const ShaderReflection::Sampler& s = reflection.samplers[i];
            TextureType wanted = TextureType::Texture2D;
            if (s.type == static_cast<unsigned int>(ShaderDataType::SamplerCube)) wanted = TextureType::Cube;
            else if (s.type == static_cast<unsigned int>(ShaderDataType::Sampler2DArray)) wanted = TextureType::Texture2DArray;

            const int unit = program.samplerUnits[i];
            const Image* image = (unit >= 0 && unit < TextureUnits) ? FindImage(units[static_cast<std::size_t>(unit)][static_cast<std::size_t>(wanted)].id) : nullptr;

            // Sem textura (ou do tipo errado): a preta, como o OpenGL le de unidade vazia.
            if (!image || image->type != wanted || !image->view)
            {
                image = FindImage(wanted == TextureType::Cube ? dummyCube : wanted == TextureType::Texture2DArray ? dummyArray : dummy2D);
            }
            if (!image) return false;

            imageInfos[i].sampler = image->sampler;
            imageInfos[i].imageView = image->view;
            imageInfos[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;

            auto write = MakeVk<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
            write.dstSet = set;
            write.dstBinding = static_cast<std::uint32_t>(s.binding);
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo = &imageInfos[i];
            writes.push_back(write);
        }

        vkUpdateDescriptorSets(context.GetDevice(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
        vkCmdBindDescriptorSets(Cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, program.layout, 0, 1, &set, 0, nullptr);
        return true;
    }

    // =====================================================================
    // Pipelines
    // =====================================================================

    VkPipeline VulkanDevice::GetPipeline(const PipelineKey& key)
    {
        auto found = pipelines.find(key);
        if (found != pipelines.end()) return found->second;

        auto programIt = programs.find(key.program);
        if (programIt == programs.end()) return VK_NULL_HANDLE;
        const Program& program = *programIt->second;
        const VertexLayout& layout = layouts[key.layout];

        VkPipelineShaderStageCreateInfo stages[2];
        for (int i = 0; i < 2; ++i)
        {
            stages[i] = MakeVk<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
            stages[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
            stages[i].module = i == 0 ? program.vertex : program.fragment;
            stages[i].pName = "main";
        }

        // Vertices: binding 0 = por vertice, binding 1 = por instancia. So os
        // atributos que o shader le (o resto o OpenGL tambem ignora).
        std::vector<VkVertexInputBindingDescription> bindings;
        std::vector<VkVertexInputAttributeDescription> attributes;
        bool vertexUsed = false, instanceUsed = false;
        for (const VertexAttribute& a : layout.attributes)
        {
            if (std::find(program.vertexInputs.begin(), program.vertexInputs.end(), a.location) == program.vertexInputs.end()) continue;
            attributes.push_back({ a.location, a.perInstance ? 1u : 0u, AttributeFormat(a), static_cast<std::uint32_t>(a.offset) });
            (a.perInstance ? instanceUsed : vertexUsed) = true;
        }
        if (vertexUsed) bindings.push_back({ 0, layout.vertexStride, VK_VERTEX_INPUT_RATE_VERTEX });
        if (instanceUsed) bindings.push_back({ 1, layout.instanceStride, VK_VERTEX_INPUT_RATE_INSTANCE });

        // O que o shader le e a malha nao tem vem do binding 2: (0, 0, 0, 1) para todos os vertices.
        bool defaultsUsed = false;
        for (std::uint32_t location : program.vertexInputs)
        {
            const bool given = std::any_of(layout.attributes.begin(), layout.attributes.end(), [&](const VertexAttribute& a) { return a.location == location; });
            if (!given)
            {
                attributes.push_back({ location, 2u, VK_FORMAT_R32G32B32A32_SFLOAT, 0u });
                defaultsUsed = true;
            }
        }
        if (defaultsUsed) bindings.push_back({ 2, 0, VK_VERTEX_INPUT_RATE_VERTEX });

        auto vertexInput = MakeVk<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);
        vertexInput.vertexBindingDescriptionCount = static_cast<std::uint32_t>(bindings.size());
        vertexInput.pVertexBindingDescriptions = bindings.data();
        vertexInput.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attributes.size());
        vertexInput.pVertexAttributeDescriptions = attributes.data();

        auto assembly = MakeVk<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);
        assembly.topology = static_cast<Primitive>(key.primitive) == Primitive::Lines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        auto viewportState = MakeVk<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;
        auto clipControl = MakeVk<VkPipelineViewportDepthClipControlCreateInfoEXT>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_DEPTH_CLIP_CONTROL_CREATE_INFO_EXT);
        clipControl.negativeOneToOne = VK_TRUE;
        if (context.GetInfo().depthClipControl) viewportState.pNext = &clipControl;

        // Faces: o OpenGL conta anti-horario com y para cima. Numa imagem
        // guardada como a do OpenGL (y para baixo no Vulkan) isso vira horario;
        // na tela (virada) volta a ser anti-horario.
        auto raster = MakeVk<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);
        raster.polygonMode = key.wireframe ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
        raster.cullMode = static_cast<CullMode>(key.cull) == CullMode::Back ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
        raster.frontFace = key.flipped ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
        raster.lineWidth = 1.0f;

        auto multisample = MakeVk<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);
        multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        auto depth = MakeVk<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);
        depth.depthTestEnable = key.depthTest;
        depth.depthWriteEnable = key.depthWrite;
        switch (static_cast<CompareFunc>(key.depthFunc))
        {
        case CompareFunc::LessEqual: depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL; break;
        case CompareFunc::Always: depth.depthCompareOp = VK_COMPARE_OP_ALWAYS; break;
        default: depth.depthCompareOp = VK_COMPARE_OP_LESS; break;
        }

        VkPipelineColorBlendAttachmentState blends[8]{};
        for (int i = 0; i < key.colorCount; ++i)
        {
            blends[i].blendEnable = key.blend[0];
            blends[i].srcColorBlendFactor = Factor(key.blend[1]);
            blends[i].dstColorBlendFactor = Factor(key.blend[2]);
            blends[i].colorBlendOp = VK_BLEND_OP_ADD;
            blends[i].srcAlphaBlendFactor = Factor(key.blend[3]);
            blends[i].dstAlphaBlendFactor = Factor(key.blend[4]);
            blends[i].alphaBlendOp = VK_BLEND_OP_ADD;
            blends[i].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        }

        auto blend = MakeVk<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);
        blend.attachmentCount = key.colorCount;
        blend.pAttachments = blends;

        const VkDynamicState dynamics[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        auto dynamic = MakeVk<VkPipelineDynamicStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO);
        dynamic.dynamicStateCount = 2;
        dynamic.pDynamicStates = dynamics;

        auto renderingInfo = MakeVk<VkPipelineRenderingCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO);
        renderingInfo.colorAttachmentCount = key.colorCount;
        renderingInfo.pColorAttachmentFormats = key.colors;
        renderingInfo.depthAttachmentFormat = key.depth;
        renderingInfo.stencilAttachmentFormat = key.stencil;

        auto info = MakeVk<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);
        info.pNext = &renderingInfo;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &vertexInput;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewportState;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &multisample;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &blend;
        info.pDynamicState = &dynamic;
        info.layout = program.layout;

        VkPipeline pipeline = VK_NULL_HANDLE;
        const VkResult r = vkCreateGraphicsPipelines(context.GetDevice(), pipelineCache, 1, &info, nullptr, &pipeline);
        if (r != VK_SUCCESS)
        {
            Fail(("nao criou o pipeline de " + program.label).c_str(), r);
            return VK_NULL_HANDLE;
        }

        pipelines[key] = pipeline;
        ++stats.pipelines;
        return pipeline;
    }
}
