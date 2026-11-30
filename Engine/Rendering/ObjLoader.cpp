#include "ObjLoader.h"

#include "../Core/FileSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <unordered_map>

namespace Vertex
{
    namespace
    {
        // ------------------------------------------------------------
        // Leitura de texto
        // ------------------------------------------------------------

        const char* SkipSpaces(const char* p)
        {
            while (*p == ' ' || *p == '\t')
            {
                ++p;
            }

            return p;
        }

        bool IsDigit(char c)
        {
            return c >= '0' && c <= '9';
        }

        /*
            Leitor de numero proprio em vez de strtof/atof: essas funcoes
            dependem do "locale" do sistema. Num Windows em portugues,
            se algo ativar o locale, "1.5" passaria a ser lido como 1
            (o separador vira virgula) e o modelo sairia deformado.
        */
        bool ParseFloat(const char*& p, float& out)
        {
            p = SkipSpaces(p);

            const char* start = p;
            double sign = 1.0;

            if (*p == '-' || *p == '+')
            {
                sign = (*p == '-') ? -1.0 : 1.0;
                ++p;
            }

            double value = 0.0;
            bool hasDigits = false;

            while (IsDigit(*p))
            {
                value = value * 10.0 + (*p - '0');
                hasDigits = true;
                ++p;
            }

            if (*p == '.')
            {
                ++p;
                double scale = 0.1;

                while (IsDigit(*p))
                {
                    value += (*p - '0') * scale;
                    scale *= 0.1;
                    hasDigits = true;
                    ++p;
                }
            }

            if (!hasDigits)
            {
                p = start;
                return false;
            }

            if (*p == 'e' || *p == 'E')
            {
                const char* exponentStart = p;
                ++p;

                int exponentSign = 1;

                if (*p == '-' || *p == '+')
                {
                    exponentSign = (*p == '-') ? -1 : 1;
                    ++p;
                }

                if (IsDigit(*p))
                {
                    int exponent = 0;

                    while (IsDigit(*p))
                    {
                        exponent = std::min(exponent * 10 + (*p - '0'), 400);
                        ++p;
                    }

                    value *= std::pow(10.0, exponentSign * exponent);
                }
                else
                {
                    p = exponentStart; // "e" nao era expoente
                }
            }

            out = static_cast<float>(sign * value);

            return true;
        }

        bool ParseInt(const char*& p, int& out)
        {
            char* end = nullptr;
            const long value = std::strtol(p, &end, 10);

            if (end == p)
            {
                return false;
            }

            out = static_cast<int>(value);
            p = end;

            return true;
        }

        // Verifica se a linha comeca com a palavra-chave seguida de espaco.
        bool Keyword(const char*& p, const char* keyword)
        {
            const size_t length = std::strlen(keyword);

            if (std::strncmp(p, keyword, length) != 0)
            {
                return false;
            }

            const char next = p[length];

            if (next != ' ' && next != '\t' && next != '\0')
            {
                return false;
            }

            p = SkipSpaces(p + length);

            return true;
        }

        std::string Trimmed(const char* p)
        {
            std::string text = SkipSpaces(p);

            while (!text.empty() && (text.back() == ' ' || text.back() == '\t'))
            {
                text.pop_back();
            }

            return text;
        }

        // Chama 'callback(linha)' para cada linha nao vazia e sem comentario.
        template <typename Callback>
        void ForEachLine(std::string& content, Callback callback)
        {
            size_t start = 0;

            while (start < content.size())
            {
                size_t end = content.find('\n', start);

                if (end == std::string::npos)
                {
                    end = content.size();
                }

                // Termina a linha no proprio buffer (tambem remove '\r').
                size_t lineEnd = end;

                if (lineEnd > start && content[lineEnd - 1] == '\r')
                {
                    --lineEnd;
                }

                const char saved = (lineEnd < content.size()) ? content[lineEnd] : '\0';

                if (lineEnd < content.size())
                {
                    content[lineEnd] = '\0';
                }

                const char* line = SkipSpaces(content.c_str() + start);

                if (*line != '\0' && *line != '#')
                {
                    callback(line);
                }

                if (lineEnd < content.size())
                {
                    content[lineEnd] = saved;
                }

                start = end + 1;
            }
        }

        std::string DirectoryOf(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");

            return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
        }

        // "Assets/Models/../Textures/a.png" -> "Assets/Textures/a.png"
        // Assim a mesma textura tem sempre o mesmo caminho (e o cache
        // de texturas do Engine nao a carrega duas vezes).
        std::string NormalizePath(const std::string& path)
        {
            std::vector<std::string> pieces;
            size_t start = 0;

            while (start <= path.size())
            {
                size_t end = path.find('/', start);

                if (end == std::string::npos)
                {
                    end = path.size();
                }

                const std::string piece = path.substr(start, end - start);

                if (piece == ".." && !pieces.empty() && pieces.back() != ".." && !pieces.back().empty())
                {
                    pieces.pop_back();
                }
                else if (piece != "." && !(piece.empty() && start != 0))
                {
                    pieces.push_back(piece);
                }

                start = end + 1;
            }

            std::string result;

            for (size_t i = 0; i < pieces.size(); ++i)
            {
                if (i > 0)
                {
                    result += '/';
                }

                result += pieces[i];
            }

            return result;
        }

        // ------------------------------------------------------------
        // Materiais (.mtl)
        // ------------------------------------------------------------

        struct MtlMaterial
        {
            Vector3 baseColor = Vector3(1.0f, 1.0f, 1.0f);
            float metallic = 0.0f;
            float roughness = 0.6f;
            std::string texturePath;
            std::string normalPath;      // map_Bump / bump / norm
            std::string emissivePath;    // map_Ke
            Vector3 emissive = Vector3(0.0f, 0.0f, 0.0f); // Ke
            float opacity = 1.0f;        // d (ou 1 - Tr)
        };

        using MtlTable = std::unordered_map<std::string, MtlMaterial>;

        // textureDirectory: pasta usada para montar o caminho das texturas.
        void LoadMtl(const std::string& path, const std::string& textureDirectory, MtlTable& materials)
        {
            std::string content;

            if (!FileSystem::ReadTextFile(path, content))
            {
                std::cerr << "ObjLoader: aviso: arquivo de materiais nao encontrado: "
                          << path << " (usando cores padrao)\n";
                return;
            }

            MtlMaterial* current = nullptr;

            // "map_Kd -s 1 1 1 pasta\arquivo.png" -> caminho limpo, relativo ao .mtl.
            auto mapPath = [&textureDirectory](const char* text)
            {
                std::string name = Trimmed(text);

                if (!name.empty() && name[0] == '-')
                {
                    const size_t space = name.find_last_of(" \t");

                    if (space != std::string::npos)
                    {
                        name = name.substr(space + 1);
                    }
                }

                std::replace(name.begin(), name.end(), '\\', '/');

                if (name.empty())
                {
                    return name;
                }

                const bool absolute = name[0] == '/' || (name.size() > 1 && name[1] == ':');
                return absolute ? name : NormalizePath(textureDirectory + name);
            };

            ForEachLine(content, [&](const char* line)
            {
                const char* p = line;

                if (Keyword(p, "newmtl"))
                {
                    current = &materials[Trimmed(p)];
                    return;
                }

                if (!current)
                {
                    return;
                }

                if (Keyword(p, "Kd"))
                {
                    Vector3 color(1.0f, 1.0f, 1.0f);

                    if (ParseFloat(p, color.x))
                    {
                        // "Kd 0.5" (um valor so) = cinza.
                        if (!ParseFloat(p, color.y)) color.y = color.x;
                        if (!ParseFloat(p, color.z)) color.z = color.y;

                        current->baseColor = color;
                    }
                }
                else if (Keyword(p, "Ns"))
                {
                    // Brilho Phong (0..1000) -> roughness, com a mesma
                    // conversao que o Blender usa ao exportar.
                    float shininess = 0.0f;

                    if (ParseFloat(p, shininess))
                    {
                        shininess = std::clamp(shininess, 0.0f, 1000.0f);
                        current->roughness = std::clamp(1.0f - std::sqrt(shininess / 1000.0f), 0.05f, 1.0f);
                    }
                }
                else if (Keyword(p, "Pr"))
                {
                    float value = 0.0f;

                    if (ParseFloat(p, value))
                    {
                        current->roughness = std::clamp(value, 0.05f, 1.0f);
                    }
                }
                else if (Keyword(p, "Pm"))
                {
                    float value = 0.0f;

                    if (ParseFloat(p, value))
                    {
                        current->metallic = std::clamp(value, 0.0f, 1.0f);
                    }
                }
                else if (Keyword(p, "Ke"))
                {
                    Vector3 color(0.0f, 0.0f, 0.0f);

                    if (ParseFloat(p, color.x))
                    {
                        if (!ParseFloat(p, color.y)) color.y = color.x;
                        if (!ParseFloat(p, color.z)) color.z = color.y;
                        current->emissive = color;
                    }
                }
                else if (Keyword(p, "d"))
                {
                    float value = 1.0f;

                    if (ParseFloat(p, value))
                    {
                        current->opacity = std::clamp(value, 0.0f, 1.0f);
                    }
                }
                else if (Keyword(p, "Tr"))
                {
                    float value = 0.0f;

                    if (ParseFloat(p, value))
                    {
                        current->opacity = std::clamp(1.0f - value, 0.0f, 1.0f);
                    }
                }
                else if (Keyword(p, "map_Bump") || Keyword(p, "map_bump") || Keyword(p, "bump") || Keyword(p, "norm"))
                {
                    current->normalPath = mapPath(p);
                }
                else if (Keyword(p, "map_Ke"))
                {
                    current->emissivePath = mapPath(p);
                }
                else if (Keyword(p, "map_Kd"))
                {
                    std::string name = Trimmed(p);

                    // Opcoes como "-s 1 1 1 arquivo.png": fica o ultimo item.
                    if (!name.empty() && name[0] == '-')
                    {
                        const size_t space = name.find_last_of(" \t");

                        if (space != std::string::npos)
                        {
                            name = name.substr(space + 1);
                        }
                    }

                    std::replace(name.begin(), name.end(), '\\', '/');

                    if (!name.empty())
                    {
                        // Caminho relativo a pasta do .mtl
                        // (a menos que ja seja absoluto).
                        const bool absolute =
                            name[0] == '/' || (name.size() > 1 && name[1] == ':');

                        current->texturePath = absolute ? name : NormalizePath(textureDirectory + name);
                    }
                }
            });
        }

        // ------------------------------------------------------------
        // Montagem das malhas
        // ------------------------------------------------------------

        // No OBJ cada canto de face aponta para posicao, UV e normal
        // SEPARADAMENTE. A GPU quer um vertice unico com tudo junto,
        // entao cada combinacao diferente vira um vertice.
        struct CornerKey
        {
            int position;
            int texCoord;
            int normal;

            bool operator==(const CornerKey& other) const
            {
                return position == other.position &&
                       texCoord == other.texCoord &&
                       normal == other.normal;
            }
        };

        struct CornerKeyHash
        {
            size_t operator()(const CornerKey& key) const
            {
                std::uint64_t hash = 1469598103934665603ull;

                for (int value : { key.position, key.texCoord, key.normal })
                {
                    hash ^= static_cast<std::uint32_t>(value);
                    hash *= 1099511628211ull;
                }

                return static_cast<size_t>(hash);
            }
        };

        // Valores especiais para CornerKey::normal.
        constexpr int SmoothNormal = -1;     // calculada depois (media das faces)
        constexpr int FirstFlatNormal = -2;  // -2, -3, ...: uma por face

        struct PartBuilder
        {
            std::string name;

            std::vector<Vertex> vertices;
            std::vector<unsigned int> indices;

            // Para cada vertice: indice da posicao original e se a
            // normal ainda precisa ser calculada.
            std::vector<int> positionIndex;
            std::vector<bool> needsSmoothNormal;

            std::unordered_map<CornerKey, unsigned int, CornerKeyHash> lookup;
        };

        // Indice do OBJ (comeca em 1; negativo = contando do fim)
        // para indice de vetor. -1 se invalido.
        int ResolveIndex(int index, size_t count)
        {
            const int size = static_cast<int>(count);

            if (index > 0 && index <= size)
            {
                return index - 1;
            }

            if (index < 0 && -index <= size)
            {
                return size + index;
            }

            return -1;
        }
    }

    bool ObjLoader::Load(const std::string& path, Model& outModel)
    {
        outModel = Model();

        const std::string resolvedPath = FileSystem::ResolvePath(path);

        std::string content;

        if (!FileSystem::ReadTextFile(resolvedPath, content))
        {
            std::cerr << "ObjLoader: nao foi possivel abrir " << path << "\n";
            return false;
        }

        // 'directory' e onde o arquivo realmente esta; 'assetDirectory' e a
        // pasta como o jogo a escreve (ex.: "Assets/Models/").
        const std::string directory = DirectoryOf(resolvedPath);

        std::string assetDirectory = DirectoryOf(path);
        std::replace(assetDirectory.begin(), assetDirectory.end(), '\\', '/');

        std::vector<Vector3> positions;
        std::vector<Vector3> normals;
        std::vector<float> texCoords; // pares u, v

        // Soma das normais das faces em volta de cada posicao.
        std::vector<Vector3> smoothNormals;

        MtlTable materials;

        std::vector<PartBuilder> parts;
        std::unordered_map<std::string, size_t> partByName;
        size_t currentPart = SIZE_MAX;

        bool smoothShading = true;
        int flatNormalCounter = 0;
        int invalidFaces = 0;

        auto selectPart = [&](const std::string& name)
        {
            auto it = partByName.find(name);

            if (it == partByName.end())
            {
                it = partByName.emplace(name, parts.size()).first;
                parts.emplace_back();
                parts.back().name = name;
            }

            currentPart = it->second;
        };

        struct Corner
        {
            int position;
            int texCoord;
            int normal;
        };

        std::vector<Corner> corners;
        std::vector<unsigned int> faceIndices;

        ForEachLine(content, [&](const char* line)
        {
            const char* p = line;

            if (Keyword(p, "v"))
            {
                Vector3 position;

                if (ParseFloat(p, position.x) && ParseFloat(p, position.y) && ParseFloat(p, position.z))
                {
                    positions.push_back(position);
                    smoothNormals.emplace_back(0.0f, 0.0f, 0.0f);
                }
                else
                {
                    // Mantem a numeracao dos indices mesmo com linha ruim.
                    positions.emplace_back(0.0f, 0.0f, 0.0f);
                    smoothNormals.emplace_back(0.0f, 0.0f, 0.0f);
                }
            }
            else if (Keyword(p, "vt"))
            {
                float u = 0.0f;
                float v = 0.0f;

                ParseFloat(p, u);
                ParseFloat(p, v);

                texCoords.push_back(u);
                texCoords.push_back(v);
            }
            else if (Keyword(p, "vn"))
            {
                Vector3 normal(0.0f, 1.0f, 0.0f);

                ParseFloat(p, normal.x);
                ParseFloat(p, normal.y);
                ParseFloat(p, normal.z);

                normals.push_back(normal);
            }
            else if (Keyword(p, "f"))
            {
                corners.clear();

                bool valid = true;

                while (true)
                {
                    p = SkipSpaces(p);

                    if (*p == '\0')
                    {
                        break;
                    }

                    // Formatos: "v", "v/vt", "v//vn", "v/vt/vn"
                    int positionRaw = 0;
                    int texCoordRaw = 0;
                    int normalRaw = 0;

                    if (!ParseInt(p, positionRaw))
                    {
                        valid = false;
                        break;
                    }

                    if (*p == '/')
                    {
                        ++p;

                        if (*p != '/')
                        {
                            ParseInt(p, texCoordRaw);
                        }

                        if (*p == '/')
                        {
                            ++p;
                            ParseInt(p, normalRaw);
                        }
                    }

                    Corner corner;
                    corner.position = ResolveIndex(positionRaw, positions.size());
                    corner.texCoord = texCoordRaw != 0 ? ResolveIndex(texCoordRaw, texCoords.size() / 2) : -1;
                    corner.normal = normalRaw != 0 ? ResolveIndex(normalRaw, normals.size()) : -1;

                    if (corner.position < 0)
                    {
                        valid = false;
                        break;
                    }

                    corners.push_back(corner);
                }

                if (!valid || corners.size() < 3)
                {
                    ++invalidFaces;
                    return;
                }

                if (currentPart == SIZE_MAX)
                {
                    selectPart("default");
                }

                PartBuilder& part = parts[currentPart];

                // Normal da face inteira (soma dos triangulos; o tamanho
                // do vetor e proporcional a area, o que da mais peso a
                // faces grandes na media das normais suaves).
                const Vector3& origin = positions[static_cast<size_t>(corners[0].position)];
                Vector3 faceNormal(0.0f, 0.0f, 0.0f);

                for (size_t i = 1; i + 1 < corners.size(); ++i)
                {
                    const Vector3& a = positions[static_cast<size_t>(corners[i].position)];
                    const Vector3& b = positions[static_cast<size_t>(corners[i + 1].position)];

                    faceNormal += (a - origin).Cross(b - origin);
                }

                Vector3 flatNormal = faceNormal.Normalized();

                if (flatNormal.LengthSquared() == 0.0f)
                {
                    flatNormal = Vector3(0.0f, 1.0f, 0.0f); // face degenerada
                }

                const int flatNormalId = FirstFlatNormal - flatNormalCounter;
                bool usedFlatNormal = false;

                // Cria (ou reaproveita) o vertice de cada canto.
                faceIndices.clear();

                for (const Corner& corner : corners)
                {
                    CornerKey key;
                    key.position = corner.position;
                    key.texCoord = corner.texCoord;
                    key.normal = corner.normal;

                    if (corner.normal < 0)
                    {
                        if (smoothShading)
                        {
                            key.normal = SmoothNormal;
                            smoothNormals[static_cast<size_t>(corner.position)] += faceNormal;
                        }
                        else
                        {
                            key.normal = flatNormalId;
                            usedFlatNormal = true;
                        }
                    }

                    auto it = part.lookup.find(key);

                    if (it == part.lookup.end())
                    {
                        Vertex vertex;
                        vertex.position = positions[static_cast<size_t>(corner.position)];

                        if (corner.normal >= 0)
                        {
                            vertex.normal = normals[static_cast<size_t>(corner.normal)].Normalized();
                        }
                        else
                        {
                            vertex.normal = flatNormal;
                        }

                        if (corner.texCoord >= 0)
                        {
                            // O (0,0) do OBJ e o canto de BAIXO da imagem,
                            // igual ao OpenGL: nao precisa inverter o V.
                            vertex.texCoordU = texCoords[static_cast<size_t>(corner.texCoord) * 2];
                            vertex.texCoordV = texCoords[static_cast<size_t>(corner.texCoord) * 2 + 1];
                        }

                        const unsigned int newIndex = static_cast<unsigned int>(part.vertices.size());

                        part.vertices.push_back(vertex);
                        part.positionIndex.push_back(corner.position);
                        part.needsSmoothNormal.push_back(key.normal == SmoothNormal);

                        it = part.lookup.emplace(key, newIndex).first;
                    }

                    faceIndices.push_back(it->second);
                }

                if (usedFlatNormal)
                {
                    ++flatNormalCounter;
                }

                // Divide o poligono em triangulos ("leque" a partir do
                // primeiro canto). Funciona para poligonos convexos.
                for (size_t i = 1; i + 1 < faceIndices.size(); ++i)
                {
                    part.indices.push_back(faceIndices[0]);
                    part.indices.push_back(faceIndices[i]);
                    part.indices.push_back(faceIndices[i + 1]);
                }
            }
            else if (Keyword(p, "usemtl"))
            {
                selectPart(Trimmed(p));
            }
            else if (Keyword(p, "mtllib"))
            {
                std::string name = Trimmed(p);
                std::replace(name.begin(), name.end(), '\\', '/');

                if (!name.empty())
                {
                    LoadMtl(directory + name, assetDirectory + DirectoryOf(name), materials);
                }
            }
            else if (Keyword(p, "s"))
            {
                // "s off" / "s 0" = faces retas; "s 1", "s 2"... = suave.
                const std::string value = Trimmed(p);
                smoothShading = !(value == "off" || value == "0");
            }
            // o, g, l, p e outros comandos sao ignorados.
        });

        // ---- Finaliza as partes ----
        bool hasBounds = false;

        for (PartBuilder& builder : parts)
        {
            if (builder.indices.empty())
            {
                continue;
            }

            for (size_t i = 0; i < builder.vertices.size(); ++i)
            {
                Vertex& vertex = builder.vertices[i];

                if (builder.needsSmoothNormal[i])
                {
                    const Vector3 smooth =
                        smoothNormals[static_cast<size_t>(builder.positionIndex[i])].Normalized();

                    if (smooth.LengthSquared() > 0.0f)
                    {
                        vertex.normal = smooth;
                    }
                }

                const Vector3& position = vertex.position;

                if (!hasBounds)
                {
                    outModel.boundsMin = position;
                    outModel.boundsMax = position;
                    hasBounds = true;
                }
                else
                {
                    outModel.boundsMin.x = std::min(outModel.boundsMin.x, position.x);
                    outModel.boundsMin.y = std::min(outModel.boundsMin.y, position.y);
                    outModel.boundsMin.z = std::min(outModel.boundsMin.z, position.z);

                    outModel.boundsMax.x = std::max(outModel.boundsMax.x, position.x);
                    outModel.boundsMax.y = std::max(outModel.boundsMax.y, position.y);
                    outModel.boundsMax.z = std::max(outModel.boundsMax.z, position.z);
                }
            }

            ModelPart part;
            part.name = builder.name;
            part.mesh.SetVertices(builder.vertices);
            part.mesh.SetIndices(builder.indices);

            auto material = materials.find(builder.name);

            if (material != materials.end())
            {
                part.baseColor = material->second.baseColor;
                part.metallic = material->second.metallic;
                part.roughness = material->second.roughness;
                part.texturePath = material->second.texturePath;
                part.normalTexturePath = material->second.normalPath;
                part.emissiveTexturePath = material->second.emissivePath;
                part.emissive = material->second.emissive;

                // Com textura de brilho e sem cor "Ke", a textura manda.
                if (!part.emissiveTexturePath.empty() && part.emissive.LengthSquared() == 0.0f)
                {
                    part.emissive = Vector3(1.0f, 1.0f, 1.0f);
                }

                part.alpha = material->second.opacity;

                if (part.alpha < 0.999f)
                {
                    part.alphaMode = AlphaMode::Blend;
                }
            }

            outModel.parts.push_back(std::move(part));
        }

        if (invalidFaces > 0)
        {
            std::cerr << "ObjLoader: aviso: " << invalidFaces
                      << " face(s) invalida(s) ignorada(s) em " << path << "\n";
        }

        if (outModel.parts.empty())
        {
            std::cerr << "ObjLoader: " << path << " nao contem nenhuma face.\n";
            return false;
        }

        return true;
    }
}
