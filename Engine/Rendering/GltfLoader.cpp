#include "GltfLoader.h"

#include "../Core/FileSystem.h"
#include "../Math/Matrix4.h"

#include <cgltf.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <unordered_map>
#include <map>
#include <set>
#include <cstdint>

namespace Vertex
{
    namespace
    {
        std::string DirectoryOf(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");

            return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
        }

        const char* ErrorText(cgltf_result result)
        {
            switch (result)
            {
            case cgltf_result_file_not_found:  return "arquivo nao encontrado";
            case cgltf_result_io_error:        return "erro de leitura";
            case cgltf_result_invalid_json:    return "JSON invalido";
            case cgltf_result_invalid_gltf:    return "glTF invalido";
            case cgltf_result_unknown_format:  return "formato desconhecido (nao e .gltf/.glb)";
            case cgltf_result_data_too_short:  return "arquivo incompleto";
            case cgltf_result_out_of_memory:   return "sem memoria";
            case cgltf_result_legacy_gltf:     return "glTF 1.0 nao e suportado (exporte como glTF 2.0)";
            default:                           return "erro desconhecido";
            }
        }

        struct PartBuilder
        {
            std::vector<Vertex> vertices;
            std::vector<unsigned int> indices;
        };

        struct Builder
        {
            const cgltf_data* data = nullptr;

            std::string modelPath;      // como o jogo escreveu (chave de cache)
            std::string assetDirectory; // pasta para montar caminhos de textura

            Model* model = nullptr;

            // Uma parte por material (nullptr = sem material).
            std::unordered_map<const cgltf_material*, size_t> partByMaterial;
            std::vector<PartBuilder> builders;

            // Modelo parado (sem esqueleto) com poucas pecas: um material usado
            // por varios nos (as 4 rodas com o mesmo "pneu") vira uma parte por
            // no, para cada peca poder ser mexida sozinha (Smart Setup monta o
            // veiculo com elas). A versao juntada fica em model->mergedParts so
            // para cenas antigas que apontam para ela.
            bool splitShared = false;
            std::unordered_map<const cgltf_material*, int> nodesUsing;
            std::map<std::pair<const cgltf_material*, const cgltf_node*>, size_t> partByNode;
            std::unordered_map<const cgltf_material*, size_t> mergedByMaterial;
            std::vector<PartBuilder> mergedBuilders;

            void CountSharedMaterials()
            {
                int meshNodes = 0;

                for (cgltf_size i = 0; i < data->nodes_count; ++i)
                {
                    const cgltf_node& node = data->nodes[i];
                    if (!node.mesh) continue;
                    ++meshNodes;
                    std::set<const cgltf_material*> seen;
                    for (cgltf_size k = 0; k < node.mesh->primitives_count; ++k) seen.insert(node.mesh->primitives[k].material);
                    for (const cgltf_material* material : seen) ++nodesUsing[material];
                }

                splitShared = !skin && meshNodes > 1 && meshNodes <= 128;
            }

            size_t PartForNode(const cgltf_material* material, const cgltf_node& node)
            {
                const auto key = std::make_pair(material, &node);
                auto it = partByNode.find(key);
                if (it != partByNode.end()) return it->second;

                const size_t saved = partByMaterial.count(material) ? partByMaterial[material] : SIZE_MAX;
                partByMaterial.erase(material);
                const size_t index = PartFor(material);
                partByMaterial.erase(material);
                if (saved != SIZE_MAX) partByMaterial[material] = saved;

                ModelPart& part = model->parts[index];
                const std::string materialName = part.name;
                part.name = (node.name && node.name[0]) ? node.name
                          : (node.mesh && node.mesh->name && node.mesh->name[0]) ? node.mesh->name
                          : materialName + " " + std::to_string(partByNode.size() + 1);
                partByNode.emplace(key, index);

                // Versao juntada (uma por material) para cenas antigas.
                if (!mergedByMaterial.count(material))
                {
                    partByMaterial.erase(material);
                    const size_t mergedIndex = PartFor(material);
                    partByMaterial.erase(material);
                    if (saved != SIZE_MAX) partByMaterial[material] = saved;
                    model->mergedParts.push_back(std::move(model->parts[mergedIndex]));
                    mergedBuilders.push_back(std::move(builders[mergedIndex]));
                    model->parts.pop_back();
                    builders.pop_back();
                    mergedByMaterial[material] = model->mergedParts.size() - 1;
                }

                return index;
            }

            int skippedPrimitives = 0;

            // ---- Esqueleto ----
            const cgltf_skin* skin = nullptr;                          // o skin usado
            std::shared_ptr<AnimationSet> animation;                   // nullptr = sem esqueleto
            std::unordered_map<const cgltf_node*, int> jointOfNode;    // no -> osso
            std::vector<int> skinToJoint;                              // indice no skin -> osso
            std::vector<Matrix4> restSkin;                             // vertice original -> pose de descanso
            int ignoredSkins = 0;

            static Matrix4 NodeWorld(const cgltf_node& node)
            {
                Matrix4 world;
                cgltf_node_transform_world(&node, world.m);
                return world;
            }

            // Posicao/rotacao/escala do no em relacao ao pai.
            static JointPose NodeLocalPose(const cgltf_node& node)
            {
                JointPose pose;

                if (node.has_matrix)
                {
                    const float* m = node.matrix;
                    Vector3 x(m[0], m[1], m[2]);
                    Vector3 y(m[4], m[5], m[6]);
                    Vector3 z(m[8], m[9], m[10]);

                    pose.translation = Vector3(m[12], m[13], m[14]);
                    pose.scale = Vector3(x.Length(), y.Length(), z.Length());

                    if (pose.scale.x > 0.0f) x = x / pose.scale.x;
                    if (pose.scale.y > 0.0f) y = y / pose.scale.y;
                    if (pose.scale.z > 0.0f) z = z / pose.scale.z;

                    // Matriz de rotacao -> quaternion.
                    const float trace = x.x + y.y + z.z;
                    Quaternion q;

                    if (trace > 0.0f)
                    {
                        const float s = std::sqrt(trace + 1.0f) * 2.0f;
                        q = Quaternion{ (y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s };
                    }
                    else if (x.x > y.y && x.x > z.z)
                    {
                        const float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
                        q = Quaternion{ 0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s };
                    }
                    else if (y.y > z.z)
                    {
                        const float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
                        q = Quaternion{ (y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s };
                    }
                    else
                    {
                        const float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
                        q = Quaternion{ (z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s };
                    }

                    pose.rotation = q.Normalized();
                    return pose;
                }

                if (node.has_translation)
                {
                    pose.translation = Vector3(node.translation[0], node.translation[1], node.translation[2]);
                }

                if (node.has_rotation)
                {
                    pose.rotation = Quaternion{ node.rotation[0], node.rotation[1], node.rotation[2], node.rotation[3] }.Normalized();
                }

                if (node.has_scale)
                {
                    pose.scale = Vector3(node.scale[0], node.scale[1], node.scale[2]);
                }

                return pose;
            }

            // Osso mais proximo subindo a hierarquia (o proprio no conta). -1 = nenhum.
            int NearestJoint(const cgltf_node* node) const
            {
                for (int depth = 0; node && depth < 256; ++depth, node = node->parent)
                {
                    auto it = jointOfNode.find(node);

                    if (it != jointOfNode.end())
                    {
                        return it->second;
                    }
                }

                return -1;
            }

            void BuildSkeleton()
            {
                if (data->skins_count == 0)
                {
                    return;
                }

                skin = &data->skins[0];
                ignoredSkins = static_cast<int>(data->skins_count) - 1;

                const size_t count = skin->joints_count;

                if (count == 0 || count > static_cast<size_t>(MaxBones))
                {
                    std::cerr << "GltfLoader: aviso: esqueleto com " << count << " ossos (maximo "
                              << MaxBones << "); o modelo vai aparecer parado.\n";
                    skin = nullptr;
                    return;
                }

                // Ordem: pais antes dos filhos (pela profundidade na hierarquia).
                std::vector<std::pair<int, size_t>> order;

                for (size_t i = 0; i < count; ++i)
                {
                    int depth = 0;

                    for (const cgltf_node* n = skin->joints[i]; n && n->parent && depth < 256; n = n->parent)
                    {
                        ++depth;
                    }

                    order.emplace_back(depth, i);
                }

                std::stable_sort(order.begin(), order.end(),
                    [](const auto& a, const auto& b) { return a.first < b.first; });

                auto set = std::make_shared<AnimationSet>();
                skinToJoint.assign(count, 0);
                restSkin.assign(count, Matrix4::Identity());

                for (const auto& entry : order)
                {
                    const size_t skinIndex = entry.second;
                    const cgltf_node* node = skin->joints[skinIndex];

                    if (!node)
                    {
                        continue;
                    }

                    Skeleton::Joint joint;
                    joint.name = node->name && node->name[0] ? node->name : "bone_" + std::to_string(skinIndex);
                    joint.parent = NearestJoint(node->parent);
                    joint.rest = NodeLocalPose(*node);

                    if (joint.parent < 0 && node->parent)
                    {
                        joint.base = NodeWorld(*node->parent);
                    }

                    const Matrix4 world = NodeWorld(*node);
                    joint.inverseRest = world.Inverse();

                    Matrix4 inverseBind = Matrix4::Identity();

                    if (skin->inverse_bind_matrices)
                    {
                        cgltf_accessor_read_float(skin->inverse_bind_matrices, skinIndex, inverseBind.m, 16);
                    }

                    restSkin[skinIndex] = world * inverseBind;

                    const int index = static_cast<int>(set->skeleton.joints.size());
                    jointOfNode.emplace(node, index);
                    skinToJoint[skinIndex] = index;
                    set->skeleton.joints.push_back(std::move(joint));
                }

                animation = set;
            }

            void BuildAnimations()
            {
                if (!animation)
                {
                    return;
                }

                for (cgltf_size a = 0; a < data->animations_count; ++a)
                {
                    const cgltf_animation& source = data->animations[a];

                    AnimationClip clip;
                    clip.name = source.name && source.name[0] ? source.name : "anim_" + std::to_string(a);

                    for (cgltf_size c = 0; c < source.channels_count; ++c)
                    {
                        const cgltf_animation_channel& channel = source.channels[c];

                        auto it = jointOfNode.find(channel.target_node);

                        if (it == jointOfNode.end() || !channel.sampler ||
                            !channel.sampler->input || !channel.sampler->output)
                        {
                            continue;
                        }

                        AnimationClip::Channel out;
                        out.joint = it->second;

                        switch (channel.target_path)
                        {
                        case cgltf_animation_path_type_translation: out.path = AnimationClip::Path::Translation; break;
                        case cgltf_animation_path_type_rotation:    out.path = AnimationClip::Path::Rotation; break;
                        case cgltf_animation_path_type_scale:       out.path = AnimationClip::Path::Scale; break;
                        default: continue; // morph targets (weights)
                        }

                        const cgltf_animation_sampler& sampler = *channel.sampler;
                        const bool cubic = sampler.interpolation == cgltf_interpolation_type_cubic_spline;
                        out.step = sampler.interpolation == cgltf_interpolation_type_step;

                        const size_t keys = sampler.input->count;
                        const size_t stride = out.path == AnimationClip::Path::Rotation ? 4 : 3;

                        if (keys == 0 || sampler.output->count < keys * (cubic ? 3 : 1))
                        {
                            continue;
                        }

                        out.times.resize(keys);
                        out.values.resize(keys * stride);

                        for (size_t k = 0; k < keys; ++k)
                        {
                            cgltf_accessor_read_float(sampler.input, k, &out.times[k], 1);

                            // Curva "cubic spline": cada quadro tem tangente de
                            // entrada, valor e tangente de saida; usamos o valor.
                            const size_t index = cubic ? k * 3 + 1 : k;
                            cgltf_accessor_read_float(sampler.output, index, &out.values[k * stride], stride);
                        }

                        clip.duration = std::max(clip.duration, out.times.back());
                        clip.channels.push_back(std::move(out));
                    }

                    if (!clip.channels.empty())
                    {
                        animation->clips.push_back(std::move(clip));
                    }
                }
            }

            size_t PartFor(const cgltf_material* material)
            {
                auto it = partByMaterial.find(material);

                if (it != partByMaterial.end())
                {
                    return it->second;
                }

                const size_t index = model->parts.size();
                partByMaterial.emplace(material, index);

                model->parts.emplace_back();
                builders.emplace_back();

                ModelPart& part = model->parts.back();

                if (!material)
                {
                    part.name = "default";
                    return index;
                }

                part.name = (material->name && material->name[0])
                    ? material->name
                    : "material_" + std::to_string(material - data->materials);

                if (material->normal_texture.texture && material->normal_texture.texture->image)
                {
                    part.normalTexturePath = ImagePath(*material->normal_texture.texture->image);
                    part.normalScale = material->normal_texture.scale > 0.0f ? material->normal_texture.scale : 1.0f;
                }

                if (material->emissive_texture.texture && material->emissive_texture.texture->image)
                {
                    part.emissiveTexturePath = ImagePath(*material->emissive_texture.texture->image);
                }

                part.emissive = Vector3(material->emissive_factor[0], material->emissive_factor[1], material->emissive_factor[2]);

                if (material->has_emissive_strength)
                {
                    part.emissiveStrength = material->emissive_strength.emissive_strength;
                }

                switch (material->alpha_mode)
                {
                case cgltf_alpha_mode_mask:  part.alphaMode = AlphaMode::Cutout; break;
                case cgltf_alpha_mode_blend: part.alphaMode = AlphaMode::Blend; break;
                default:                     part.alphaMode = AlphaMode::Opaque; break;
                }

                part.alphaCutoff = material->alpha_cutoff;
                part.doubleSided = material->double_sided;

                if (material->has_pbr_metallic_roughness)
                {
                    const cgltf_pbr_metallic_roughness& pbr = material->pbr_metallic_roughness;

                    part.baseColor = Vector3(
                        pbr.base_color_factor[0],
                        pbr.base_color_factor[1],
                        pbr.base_color_factor[2]
                    );

                    part.metallic = std::clamp(pbr.metallic_factor, 0.0f, 1.0f);
                    part.roughness = std::clamp(pbr.roughness_factor, 0.05f, 1.0f);
                    part.alpha = std::clamp(pbr.base_color_factor[3], 0.0f, 1.0f);

                    if (pbr.metallic_roughness_texture.texture && pbr.metallic_roughness_texture.texture->image)
                    {
                        part.metalRoughTexturePath = ImagePath(*pbr.metallic_roughness_texture.texture->image);
                    }

                    const cgltf_texture* texture = pbr.base_color_texture.texture;

                    if (texture && texture->image)
                    {
                        SetTexture(part, *texture->image);
                    }
                }

                return index;
            }

            // Caminho de uma imagem: arquivo ao lado ou "modelo.glb#imageN"
            // (os bytes ficam em model->embeddedImages). "" = nao da para usar.
            std::string ImagePath(const cgltf_image& image)
            {
                const std::string imageId = "#image" + std::to_string(&image - data->images);

                if (image.buffer_view)
                {
                    const uint8_t* bytes = cgltf_buffer_view_data(image.buffer_view);

                    if (!bytes || image.buffer_view->size == 0)
                    {
                        return std::string();
                    }

                    const std::string key = modelPath + imageId;

                    if (model->embeddedImages.find(key) == model->embeddedImages.end())
                    {
                        model->embeddedImages[key] = std::make_shared<std::vector<unsigned char>>(
                            bytes, bytes + image.buffer_view->size);
                    }

                    return key;
                }

                if (!image.uri || std::strncmp(image.uri, "data:", 5) == 0)
                {
                    return std::string();
                }

                std::string uri = image.uri;
                uri.resize(cgltf_decode_uri(&uri[0]));
                std::replace(uri.begin(), uri.end(), '\\', '/');

                return FileSystem::NormalizePath(assetDirectory + uri);
            }

            void SetTexture(ModelPart& part, const cgltf_image& image)
            {
                const std::string imageId = "#image" + std::to_string(&image - data->images);

                if (image.buffer_view)
                {
                    // Imagem embutida (GLB): guarda os bytes do PNG/JPG.
                    const uint8_t* bytes = cgltf_buffer_view_data(image.buffer_view);

                    if (bytes && image.buffer_view->size > 0)
                    {
                        part.textureData = std::make_shared<std::vector<unsigned char>>(
                            bytes, bytes + image.buffer_view->size
                        );
                        part.texturePath = modelPath + imageId;
                    }

                    return;
                }

                if (!image.uri)
                {
                    return;
                }

                if (std::strncmp(image.uri, "data:", 5) == 0)
                {
                    std::cerr << "GltfLoader: aviso: imagem embutida como texto (data URI) "
                              << "nao e suportada; exporte como .glb ou com imagens separadas.\n";
                    return;
                }

                // Nomes com espaco vem como "minha%20textura.png".
                std::string uri = image.uri;
                uri.resize(cgltf_decode_uri(&uri[0]));
                std::replace(uri.begin(), uri.end(), '\\', '/');

                part.texturePath = FileSystem::NormalizePath(assetDirectory + uri);
            }

            void AddPrimitive(const cgltf_primitive& primitive, const Matrix4& world, const cgltf_node& node)
            {
                if (primitive.type != cgltf_primitive_type_triangles)
                {
                    ++skippedPrimitives; // linhas, pontos, strips...
                    return;
                }

                const cgltf_accessor* positions = nullptr;
                const cgltf_accessor* normals = nullptr;
                const cgltf_accessor* texCoords = nullptr;
                const cgltf_accessor* colors = nullptr;
                const cgltf_accessor* jointIds = nullptr;
                const cgltf_accessor* jointWeights = nullptr;

                for (cgltf_size i = 0; i < primitive.attributes_count; ++i)
                {
                    const cgltf_attribute& attribute = primitive.attributes[i];

                    if (attribute.index != 0)
                    {
                        continue; // so o primeiro conjunto (TEXCOORD_0, COLOR_0)
                    }

                    switch (attribute.type)
                    {
                    case cgltf_attribute_type_position: positions = attribute.data; break;
                    case cgltf_attribute_type_normal:   normals = attribute.data; break;
                    case cgltf_attribute_type_texcoord: texCoords = attribute.data; break;
                    case cgltf_attribute_type_color:    colors = attribute.data; break;
                    case cgltf_attribute_type_joints:   jointIds = attribute.data; break;
                    case cgltf_attribute_type_weights:  jointWeights = attribute.data; break;
                    default: break;
                    }
                }

                if (!positions || positions->count == 0)
                {
                    ++skippedPrimitives;
                    return;
                }

                // Matriz para as normais = cofatores da parte 3x3
                // (equivale a inversa-transposta, sem precisar inverter).
                const float* m = world.m;

                const Vector3 column0(m[0], m[1], m[2]);
                const Vector3 column1(m[4], m[5], m[6]);
                const Vector3 column2(m[8], m[9], m[10]);

                const Vector3 cofactor0 = column1.Cross(column2);
                const Vector3 cofactor1 = column2.Cross(column0);
                const Vector3 cofactor2 = column0.Cross(column1);

                // Malha presa ao esqueleto: os vertices vem "crus" e os
                // ossos (em descanso) dizem onde eles ficam.
                const bool skinned = skin && node.skin == skin && jointIds && jointWeights;

                // Peca comum dentro de um osso (espada na mao): segue esse osso.
                const int rigidJoint = (!skinned && skin) ? NearestJoint(&node) : -1;

                if (node.skin && node.skin != skin)
                {
                    ++ignoredSkins;
                }

                // Escala negativa (espelhamento) inverte o lado das faces.
                const float determinant = column0.Dot(cofactor0);
                const bool mirrored = !skinned && determinant < 0.0f;
                const float normalSign = mirrored ? -1.0f : 1.0f;

                const bool ownPart = splitShared && nodesUsing[primitive.material] > 1;
                PartBuilder& builder = builders[ownPart ? PartForNode(primitive.material, node) : PartFor(primitive.material)];

                const size_t vertexCount = positions->count;
                const unsigned int baseVertex = static_cast<unsigned int>(builder.vertices.size());

                builder.vertices.reserve(builder.vertices.size() + vertexCount);

                for (cgltf_size i = 0; i < vertexCount; ++i)
                {
                    Vertex vertex;

                    float p[3] = { 0.0f, 0.0f, 0.0f };
                    cgltf_accessor_read_float(positions, i, p, 3);
                    vertex.position = world.TransformPoint(Vector3(p[0], p[1], p[2]));

                    float n[3] = { 0.0f, 1.0f, 0.0f };

                    if (normals && i < normals->count)
                    {
                        cgltf_accessor_read_float(normals, i, n, 3);

                        vertex.normal =
                            ((cofactor0 * n[0] + cofactor1 * n[1] + cofactor2 * n[2]) * normalSign).Normalized();
                    }
                    else
                    {
                        vertex.normal = Vector3(0.0f, 0.0f, 0.0f); // calculada abaixo
                    }

                    if (skinned && i < jointIds->count && i < jointWeights->count)
                    {
                        cgltf_uint ids[4] = { 0, 0, 0, 0 };
                        float w[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
                        cgltf_accessor_read_uint(jointIds, i, ids, 4);
                        cgltf_accessor_read_float(jointWeights, i, w, 4);

                        float total = 0.0f;

                        for (int k = 0; k < 4; ++k)
                        {
                            if (ids[k] >= skinToJoint.size() || w[k] < 0.0f)
                            {
                                w[k] = 0.0f;
                            }

                            total += w[k];
                        }

                        if (total > 0.0f)
                        {
                            Vector3 position(0.0f, 0.0f, 0.0f);
                            Vector3 normal(0.0f, 0.0f, 0.0f);
                            const Vector3 raw(p[0], p[1], p[2]);
                            const Vector3 rawNormal(n[0], n[1], n[2]);

                            for (int k = 0; k < 4; ++k)
                            {
                                const float weight = w[k] / total;
                                vertex.weights[k] = weight;
                                vertex.joints[k] = 0.0f;

                                if (weight <= 0.0f)
                                {
                                    continue;
                                }

                                const Matrix4& rest = restSkin[ids[k]];
                                position += rest.TransformPoint(raw) * weight;
                                normal += rest.TransformDirection(rawNormal) * weight;
                                vertex.joints[k] = static_cast<float>(skinToJoint[ids[k]]);
                            }

                            vertex.position = position;

                            if (normals && normal.LengthSquared() > 0.0f)
                            {
                                vertex.normal = normal.Normalized();
                            }
                        }
                    }
                    else if (rigidJoint >= 0)
                    {
                        vertex.joints[0] = static_cast<float>(rigidJoint);
                        vertex.weights[0] = 1.0f;
                    }

                    if (texCoords && i < texCoords->count)
                    {
                        float uv[2] = { 0.0f, 0.0f };
                        cgltf_accessor_read_float(texCoords, i, uv, 2);

                        // No glTF o V = 0 e o TOPO da imagem; no OpenGL e a base.
                        vertex.texCoordU = uv[0];
                        vertex.texCoordV = 1.0f - uv[1];
                    }

                    if (colors && i < colors->count)
                    {
                        float c[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
                        cgltf_accessor_read_float(colors, i, c, 4);
                        vertex.color = Vector3(c[0], c[1], c[2]);
                    }

                    builder.vertices.push_back(vertex);
                }

                // Indices (se nao houver, os vertices ja estao em ordem).
                const size_t indexCount = primitive.indices ? primitive.indices->count : vertexCount;
                const size_t firstIndex = builder.indices.size();

                for (size_t i = 0; i + 2 < indexCount; i += 3)
                {
                    unsigned int triangle[3];
                    bool valid = true;

                    for (size_t k = 0; k < 3; ++k)
                    {
                        const size_t index = primitive.indices
                            ? cgltf_accessor_read_index(primitive.indices, i + k)
                            : i + k;

                        if (index >= vertexCount)
                        {
                            valid = false;
                            break;
                        }

                        triangle[k] = baseVertex + static_cast<unsigned int>(index);
                    }

                    if (!valid)
                    {
                        continue;
                    }

                    if (mirrored)
                    {
                        std::swap(triangle[1], triangle[2]);
                    }

                    builder.indices.insert(builder.indices.end(), triangle, triangle + 3);
                }

                // Sem normais no arquivo: media das faces em volta de cada vertice.
                if (!normals)
                {
                    for (size_t i = firstIndex; i + 2 < builder.indices.size(); i += 3)
                    {
                        Vertex& a = builder.vertices[builder.indices[i]];
                        Vertex& b = builder.vertices[builder.indices[i + 1]];
                        Vertex& c = builder.vertices[builder.indices[i + 2]];

                        const Vector3 faceNormal = (b.position - a.position).Cross(c.position - a.position);

                        a.normal += faceNormal;
                        b.normal += faceNormal;
                        c.normal += faceNormal;
                    }

                    for (size_t i = baseVertex; i < builder.vertices.size(); ++i)
                    {
                        Vector3& normal = builder.vertices[i].normal;

                        normal = normal.LengthSquared() > 0.0f
                            ? normal.Normalized()
                            : Vector3(0.0f, 1.0f, 0.0f);
                    }
                }

                if (ownPart)
                {
                    PartBuilder& merged = mergedBuilders[mergedByMaterial[primitive.material]];
                    const unsigned int offset = static_cast<unsigned int>(merged.vertices.size()) - baseVertex;
                    merged.vertices.insert(merged.vertices.end(), builder.vertices.begin() + baseVertex, builder.vertices.end());
                    for (size_t i = firstIndex; i < builder.indices.size(); ++i) merged.indices.push_back(builder.indices[i] + offset);
                }
            }

            void AddNode(const cgltf_node& node, int depth)
            {
                if (depth > 256)
                {
                    return; // arquivo malformado (ciclo na hierarquia)
                }

                if (node.mesh)
                {
                    // Posicao final do no, ja combinada com todos os pais.
                    Matrix4 world;
                    cgltf_node_transform_world(&node, world.m);

                    for (cgltf_size i = 0; i < node.mesh->primitives_count; ++i)
                    {
                        AddPrimitive(node.mesh->primitives[i], world, node);
                    }
                }

                for (cgltf_size i = 0; i < node.children_count; ++i)
                {
                    if (node.children[i])
                    {
                        AddNode(*node.children[i], depth + 1);
                    }
                }
            }
        };
    }

    bool GltfLoader::Load(const std::string& path, Model& outModel)
    {
        outModel = Model();

        const std::string resolvedPath = FileSystem::ResolvePath(path);

        cgltf_options options;
        std::memset(&options, 0, sizeof(options));

        cgltf_data* data = nullptr;

        cgltf_result result = cgltf_parse_file(&options, resolvedPath.c_str(), &data);

        if (result != cgltf_result_success)
        {
            std::cerr << "GltfLoader: " << path << ": " << ErrorText(result) << "\n";
            return false;
        }

        // Carrega os dados binarios (.bin ao lado, ou embutidos).
        result = cgltf_load_buffers(&options, data, resolvedPath.c_str());

        if (result == cgltf_result_success)
        {
            result = cgltf_validate(data);
        }

        if (result != cgltf_result_success)
        {
            std::cerr << "GltfLoader: " << path << ": " << ErrorText(result)
                      << " (o arquivo .bin esta na mesma pasta?)\n";
            cgltf_free(data);
            return false;
        }

        Builder builder;
        builder.data = data;
        builder.model = &outModel;
        builder.modelPath = path;
        builder.assetDirectory = DirectoryOf(path);
        std::replace(builder.assetDirectory.begin(), builder.assetDirectory.end(), '\\', '/');

        builder.BuildSkeleton();
        builder.CountSharedMaterials();

        // Cena padrao do arquivo; sem cena, todos os nos "raiz".
        const cgltf_scene* scene = data->scene ? data->scene : (data->scenes_count > 0 ? &data->scenes[0] : nullptr);

        if (scene)
        {
            for (cgltf_size i = 0; i < scene->nodes_count; ++i)
            {
                if (scene->nodes[i])
                {
                    builder.AddNode(*scene->nodes[i], 0);
                }
            }
        }
        else
        {
            for (cgltf_size i = 0; i < data->nodes_count; ++i)
            {
                if (!data->nodes[i].parent)
                {
                    builder.AddNode(data->nodes[i], 0);
                }
            }
        }

        builder.BuildAnimations();

        const bool unsupportedAnimation = !builder.animation && data->animations_count > 0;
        const int ignoredSkins = builder.ignoredSkins;

        if (builder.animation)
        {
            outModel.animation = builder.animation;
        }

        cgltf_free(data);
        builder.data = nullptr;

        // ---- Finaliza: malhas, limites, remove partes vazias ----
        bool hasBounds = false;
        std::vector<ModelPart> finalParts;

        for (size_t i = 0; i < outModel.parts.size(); ++i)
        {
            PartBuilder& part = builder.builders[i];

            if (part.indices.empty())
            {
                continue;
            }

            for (const Vertex& vertex : part.vertices)
            {
                const Vector3& p = vertex.position;

                if (!hasBounds)
                {
                    outModel.boundsMin = p;
                    outModel.boundsMax = p;
                    hasBounds = true;
                    continue;
                }

                outModel.boundsMin = Vector3(
                    std::min(outModel.boundsMin.x, p.x),
                    std::min(outModel.boundsMin.y, p.y),
                    std::min(outModel.boundsMin.z, p.z));

                outModel.boundsMax = Vector3(
                    std::max(outModel.boundsMax.x, p.x),
                    std::max(outModel.boundsMax.y, p.y),
                    std::max(outModel.boundsMax.z, p.z));
            }

            outModel.parts[i].mesh.SetVertices(part.vertices);
            outModel.parts[i].mesh.SetIndices(part.indices);

            finalParts.push_back(std::move(outModel.parts[i]));
        }

        outModel.parts = std::move(finalParts);

        // Nomes unicos (dois nos com o mesmo nome; ou um no com o nome de um material juntado).
        {
            std::set<std::string> used;
            for (const ModelPart& merged : outModel.mergedParts) used.insert(merged.name);
            for (ModelPart& part : outModel.parts)
            {
                if (!used.count(part.name)) { used.insert(part.name); continue; }
                for (int n = 2;; ++n)
                {
                    const std::string candidate = part.name + " (" + std::to_string(n) + ")";
                    if (!used.count(candidate)) { part.name = candidate; used.insert(candidate); break; }
                }
            }
        }

        for (size_t i = 0; i < outModel.mergedParts.size(); ++i)
        {
            outModel.mergedParts[i].mesh.SetVertices(builder.mergedBuilders[i].vertices);
            outModel.mergedParts[i].mesh.SetIndices(builder.mergedBuilders[i].indices);
        }

        if (builder.skippedPrimitives > 0)
        {
            std::cerr << "GltfLoader: aviso: " << builder.skippedPrimitives
                      << " parte(s) ignorada(s) em " << path << " (linhas/pontos nao sao suportados)\n";
        }

        if (outModel.animation)
        {
            std::cout << "GltfLoader: " << path << ": esqueleto com "
                      << outModel.animation->skeleton.joints.size() << " ossos, "
                      << outModel.animation->clips.size() << " animacao(oes)\n";
        }

        if (unsupportedAnimation)
        {
            std::cout << "GltfLoader: " << path
                      << " tem animacao sem esqueleto (ainda nao suportado); o modelo aparece parado.\n";
        }

        if (ignoredSkins > 0)
        {
            std::cout << "GltfLoader: aviso: " << path
                      << " tem mais de um esqueleto; so o primeiro anima.\n";
        }

        if (outModel.parts.empty())
        {
            std::cerr << "GltfLoader: " << path << " nao contem malhas de triangulos.\n";
            return false;
        }

        return true;
    }
}
