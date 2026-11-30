#include "ShaderReflection.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace Vertex::RHI
{
    bool IsSamplerType(unsigned int type)
    {
        switch (static_cast<ShaderDataType>(type))
        {
        case ShaderDataType::Sampler2D:
        case ShaderDataType::SamplerCube:
        case ShaderDataType::Sampler2DShadow:
        case ShaderDataType::Sampler2DArray:
            return true;
        default:
            return false;
        }
    }

    namespace
    {
        // "uTexel: offset 0, type 8b50, size 1, index 0, binding -1, stages 16, arrayStride 16"
        struct Line
        {
            std::string name;
            int offset = -1;
            unsigned int type = 0;
            int size = 0;
            int index = -1;
            int binding = -1;
            unsigned int stages = 0;
            int arrayStride = 0;
        };

        bool ParseLine(const std::string& text, Line& out)
        {
            const size_t colon = text.find(": ");
            if (colon == std::string::npos || colon == 0) return false;

            out = Line();
            out.name = text.substr(0, colon);

            std::stringstream fields(text.substr(colon + 2));
            std::string field;

            while (std::getline(fields, field, ','))
            {
                while (!field.empty() && field.front() == ' ') field.erase(field.begin());
                const size_t space = field.find(' ');
                if (space == std::string::npos) continue;

                const std::string key = field.substr(0, space);
                const std::string value = field.substr(space + 1);

                if (key == "offset") out.offset = std::atoi(value.c_str());
                else if (key == "type") out.type = static_cast<unsigned int>(std::strtoul(value.c_str(), nullptr, 16));
                else if (key == "size") out.size = std::atoi(value.c_str());
                else if (key == "index") out.index = std::atoi(value.c_str());
                else if (key == "binding") out.binding = std::atoi(value.c_str());
                else if (key == "stages") out.stages = static_cast<unsigned int>(std::strtoul(value.c_str(), nullptr, 10));
                else if (key == "arrayStride") out.arrayStride = std::atoi(value.c_str());
            }

            return true;
        }
    }

    int ShaderReflection::TypeSize(unsigned int type)
    {
        switch (static_cast<ShaderDataType>(type))
        {
        case ShaderDataType::Int:
        case ShaderDataType::Float:
        case ShaderDataType::Bool: return 4;
        case ShaderDataType::Vec2: return 8;
        case ShaderDataType::Vec3: return 12;
        case ShaderDataType::Vec4: return 16;
        case ShaderDataType::Mat3: return 48;   // std140: 3 colunas de vec4
        case ShaderDataType::Mat4: return 64;
        default: return 0;
        }
    }

    bool ShaderReflection::Parse(const std::string& text, std::string& error)
    {
        *this = ShaderReflection();
        error.clear();

        enum class Section { None, Uniforms, Blocks, Other };
        Section section = Section::None;
        bool sawUniforms = false;
        bool sawBlocks = false;

        std::stringstream stream(text);
        std::string line;

        while (std::getline(stream, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;

            if (line == "Uniform reflection:") { section = Section::Uniforms; sawUniforms = true; continue; }
            if (line == "Uniform block reflection:") { section = Section::Blocks; sawBlocks = true; continue; }
            if (line.back() == ':' && line.find(' ') != std::string::npos && line.find(": ") == std::string::npos) { section = Section::Other; continue; }
            if (section == Section::None || section == Section::Other) continue;   // nomes dos arquivos, entradas e saidas

            Line item;
            if (!ParseLine(line, item))
            {
                error = "linha que nao entendi: " + line;
                return false;
            }

            if (section == Section::Uniforms)
            {
                if (IsSamplerType(item.type))
                {
                    if (item.binding < 0)
                    {
                        error = "textura sem binding: " + item.name;
                        return false;
                    }
                    samplers.push_back(Sampler{ item.name, item.type, item.binding, item.stages });
                }
                else
                {
                    if (item.offset < 0)
                    {
                        error = "uniform fora do bloco: " + item.name;
                        return false;
                    }
                    Uniform u;
                    u.name = item.name;
                    u.type = item.type;
                    u.offset = item.offset;
                    u.count = item.size > 0 ? item.size : 1;
                    u.arrayStride = item.arrayStride;
                    u.stages = item.stages;
                    uniforms.push_back(u);
                }
            }
            else if (item.name == "VertexUniforms" || item.name == "gl_DefaultUniformBlock")
            {
                blockBinding = item.binding;
                blockSize = item.size;
                blockStages = item.stages;
            }
        }

        if (!sawUniforms || !sawBlocks)
        {
            error = "nao parece a reflexao do glslang (-q)";
            return false;
        }

        if (!uniforms.empty() && blockBinding < 0)
        {
            error = "uniforms sem o bloco de uniforms (VertexUniforms)";
            return false;
        }

        // Tudo cabe no bloco e nenhuma textura usa o binding do bloco.
        for (const Uniform& u : uniforms)
        {
            const int last = u.offset + (u.count - 1) * u.arrayStride + TypeSize(u.type);
            if (last > blockSize)
            {
                error = "uniform passa do fim do bloco: " + u.name;
                return false;
            }
        }

        for (size_t i = 0; i < samplers.size(); ++i)
        {
            if (samplers[i].binding == blockBinding)
            {
                error = "textura no mesmo binding do bloco: " + samplers[i].name;
                return false;
            }
            for (size_t j = i + 1; j < samplers.size(); ++j)
            {
                if (samplers[i].binding == samplers[j].binding)
                {
                    error = "duas texturas no binding " + std::to_string(samplers[i].binding);
                    return false;
                }
            }
        }

        return true;
    }

    bool ShaderReflection::LoadFile(const std::string& path, std::string& error)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            error = "nao abriu " + path;
            return false;
        }

        std::stringstream text;
        text << file.rdbuf();
        return Parse(text.str(), error);
    }

    const ShaderReflection::Uniform* ShaderReflection::FindUniform(const std::string& name, int* offset) const
    {
        std::string base = name;
        int element = 0;

        const size_t bracket = name.find('[');
        if (bracket != std::string::npos && name.back() == ']')
        {
            base = name.substr(0, bracket);
            element = std::atoi(name.c_str() + bracket + 1);
        }

        for (const Uniform& u : uniforms)
        {
            if (u.name != base) continue;
            if (element < 0 || element >= u.count) return nullptr;
            if (offset) *offset = u.offset + element * u.arrayStride;
            return &u;
        }

        return nullptr;
    }

    const ShaderReflection::Sampler* ShaderReflection::FindSampler(const std::string& name) const
    {
        for (const Sampler& s : samplers)
        {
            if (s.name == name) return &s;
        }
        return nullptr;
    }
}
