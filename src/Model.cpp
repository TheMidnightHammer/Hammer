/*
 * Copyright (c) 2026 MidnightHammer-code
 * This source code is licensed under the MIT license
 * LICENSE file in the root directory of this source tree.
 */

#define TINYOBJLOADER_IMPLEMENTATION
#define CGLTF_IMPLEMENTATION
#include "EngineCommon.h"
#include "../lib/cgltf.h"

#include <functional>

namespace {

// Adds `vertex` to `vertexData` if it is not already present and returns its
// index. Shared by both loaders so a HammerModel always ends up as one
// deduplicated vertex/index buffer, regardless of the source format.
uint32_t addVertex(std::vector<Vertex>& vertexData,
                   std::unordered_map<Vertex, uint32_t>& uniqueVertices,
                   const Vertex& vertex) {
    auto it = uniqueVertices.find(vertex);
    if (it == uniqueVertices.end()) {
        uint32_t index = static_cast<uint32_t>(vertexData.size());
        uniqueVertices.emplace(vertex, index);
        vertexData.push_back(vertex);
        return index;
    }
    return it->second;
}

void loadObjModel(const std::string& path,
                  std::vector<Vertex>& vertexData,
                  std::vector<uint32_t>& indexData) {
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn, err;

    std::string warn_and_err;
#ifdef ENABLE_HAMMER_DEBUG
    auto tinyObjStart = std::chrono::high_resolution_clock::now();
#endif
    bool ret = tinyobj::LoadObj(
        &attrib,
        &shapes,
        &materials,
        &warn_and_err,
        path.c_str(),
        nullptr,
        true
    );
#ifdef ENABLE_HAMMER_DEBUG
    auto tinyObjEnd = std::chrono::high_resolution_clock::now();
    double tinyObjMs = std::chrono::duration<double, std::milli>(tinyObjEnd - tinyObjStart).count();
    std::cout << "Hammer: tinyobjloader took " << tinyObjMs << " ms to load '" << path << "'" << std::endl;
#endif

    if (!ret) {
        throw std::runtime_error("Hammer: Failed to load OBJ: " + warn_and_err);
    }

    std::unordered_map<Vertex, uint32_t> uniqueVertices{};

#ifdef ENABLE_HAMMER_DEBUG
    auto loopStart = std::chrono::high_resolution_clock::now();
#endif
    for (const auto& shape : shapes) {
        for (const auto& index : shape.mesh.indices) {
            Vertex vertex{};

            // Position
            vertex.pos = {
                attrib.vertices[3 * index.vertex_index + 0],
                attrib.vertices[3 * index.vertex_index + 1],
                attrib.vertices[3 * index.vertex_index + 2]
            };

            // UV Coordinates
            if (index.texcoord_index >= 0) {
                vertex.texCoord = {
                    attrib.texcoords[2 * index.texcoord_index + 0],
                    1.0f - attrib.texcoords[2 * index.texcoord_index + 1]
                };
            }

            // Normals
            if (index.normal_index >= 0) {
                vertex.normal = {
                    attrib.normals[3 * index.normal_index + 0],
                    attrib.normals[3 * index.normal_index + 1],
                    attrib.normals[3 * index.normal_index + 2]
                };
            } else {
                // Fallback if the OBJ file lacks normal data
                vertex.normal = {0.0f, 1.0f, 0.0f};
            }

            vertex.color = {1.0f, 1.0f, 1.0f};

            // Deduplication: only add vertex if it's new
            indexData.push_back(addVertex(vertexData, uniqueVertices, vertex));
        }
    }
    // tinyobjloader reports success for files containing no OBJ geometry at
    // all (e.g. a .glb passed with HammerModelFormat::OBJ), which would
    // otherwise silently produce an empty model.
    if (vertexData.empty() || indexData.empty()) {
        throw std::runtime_error("Hammer: No geometry found in OBJ '" + path + "'");
    }
#ifdef ENABLE_HAMMER_DEBUG
    auto loopEnd = std::chrono::high_resolution_clock::now();
    double loopMs = std::chrono::duration<double, std::milli>(loopEnd - loopStart).count();
    std::cout << "HammerModel Debug: vertex processing loop took " << loopMs << " ms for '" << path << "'" << std::endl;
#endif
}

// Reads every element of an accessor as floats (handling stride, normalized
// integer components and sparse accessors). Out-of-range components of an
// element are left as 0, so a VEC3_pos / VEC2 / VEC4_color accessor can all be
// read into the same shape of buffer.
std::vector<float> readAccessorFloats(const cgltf_accessor* accessor) {
    std::vector<float> floats;
    if (!accessor) {
        return floats;
    }
    cgltf_size componentsPerElement = cgltf_num_components(accessor->type);
    floats.assign(static_cast<size_t>(accessor->count * componentsPerElement), 0.0f);
    if (!floats.empty()) {
        cgltf_accessor_unpack_floats(accessor, floats.data(), floats.size());
    }
    return floats;
}

void loadGltfModel(const std::string& path,
                   std::vector<Vertex>& vertexData,
                   std::vector<uint32_t>& indexData) {
    // cgltf auto-detects the container from the file contents, so the same
    // code path handles both .gltf (JSON + external/data-URI buffers) and
    // .glb (binary). `type` stays invalid (= auto) for that reason.
    cgltf_options options{};
    cgltf_data* rawData = nullptr;

#ifdef ENABLE_HAMMER_DEBUG
    auto cgltfStart = std::chrono::high_resolution_clock::now();
#endif
    cgltf_result result = cgltf_parse_file(&options, path.c_str(), &rawData);
    if (result != cgltf_result_success) {
        throw std::runtime_error("Hammer: Failed to load glTF '" + path +
                                 "' (cgltf_result " + std::to_string(static_cast<int>(result)) + ")");
    }
    // From here on cgltf_free() owns cleanup (also on the throw paths below).
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(rawData, &cgltf_free);

    // Loads buffer contents: the BIN chunk of a .glb, a sibling .bin file for
    // a .gltf, or base64 data URIs. Without this every accessor reads empty.
    result = cgltf_load_buffers(&options, data.get(), path.c_str());
    if (result != cgltf_result_success) {
        throw std::runtime_error("Hammer: Failed to load glTF buffers for '" + path +
                                 "' (cgltf_result " + std::to_string(static_cast<int>(result)) + ")");
    }
#ifdef ENABLE_HAMMER_DEBUG
    auto cgltfEnd = std::chrono::high_resolution_clock::now();
    double cgltfMs = std::chrono::duration<double, std::milli>(cgltfEnd - cgltfStart).count();
    std::cout << "Hammer: cgltf took " << cgltfMs << " ms to load '" << path << "'" << std::endl;
#endif

    std::unordered_map<Vertex, uint32_t> uniqueVertices{};

    std::set<const cgltf_mesh*> emittedMeshes;

    auto processMesh = [&](const cgltf_mesh* mesh, const glm::mat4& world) {
        // Normals need the inverse-transpose of the upper 3x3, not `world`
        // itself, or non-uniform node scale would skew them.
        glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(world)));

        for (cgltf_size p = 0; p < mesh->primitives_count; ++p) {
            const cgltf_primitive& primitive = mesh->primitives[p];

            // Only triangle primitives become Hammer geometry; points/lines
            // in the same file are skipped rather than failing the load.
            if (primitive.type != cgltf_primitive_type_triangles &&
                primitive.type != cgltf_primitive_type_triangle_strip &&
                primitive.type != cgltf_primitive_type_triangle_fan) {
                continue;
            }

            const cgltf_accessor* positionAccessor =
                cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
            if (!positionAccessor) {
                continue;
            }

            std::vector<float> positions = readAccessorFloats(positionAccessor);
            std::vector<float> normals = readAccessorFloats(
                cgltf_find_accessor(&primitive, cgltf_attribute_type_normal, 0));
            std::vector<float> texCoords = readAccessorFloats(
                cgltf_find_accessor(&primitive, cgltf_attribute_type_texcoord, 0));
            const cgltf_accessor* colorAccessor =
                cgltf_find_accessor(&primitive, cgltf_attribute_type_color, 0);
            std::vector<float> colors = readAccessorFloats(colorAccessor);
            // COLOR_0 is VEC3 or VEC4 in the spec, so its stride varies.
            cgltf_size colorStride = colorAccessor ? cgltf_num_components(colorAccessor->type) : 0;

            cgltf_size positionCount = positionAccessor->count;
            if (positions.size() < static_cast<size_t>(positionCount * 3)) {
                continue;
            }

            // Build (but do not yet index) one Vertex per POSITION.
            std::vector<Vertex> primitiveVertices;
            primitiveVertices.reserve(static_cast<size_t>(positionCount));
            for (cgltf_size i = 0; i < positionCount; ++i) {
                Vertex vertex{};

                glm::vec3 pos(positions[i * 3 + 0], positions[i * 3 + 1], positions[i * 3 + 2]);
                vertex.pos = glm::vec3(world * glm::vec4(pos, 1.0f));

                // Same fallback as the OBJ loader when the file has no normals.
                if (normals.size() >= static_cast<size_t>(i * 3 + 3)) {
                    glm::vec3 normal(normals[i * 3 + 0], normals[i * 3 + 1], normals[i * 3 + 2]);
                    vertex.normal = glm::normalize(normalMatrix * normal);
                } else {
                    vertex.normal = {0.0f, 1.0f, 0.0f};
                }

                // glTF UV origin is the top-left of the texture, so unlike
                // OBJ (bottom-left) the V coordinate is used as-is.
                if (texCoords.size() >= static_cast<size_t>(i * 2 + 2)) {
                    vertex.texCoord = {texCoords[i * 2 + 0], texCoords[i * 2 + 1]};
                }

                // COLOR_0 may be VEC3 or VEC4 (alpha, if any, is dropped);
                // no COLOR_0 stays white, matching the OBJ loader
                // (materials/textures are the caller's business, exactly as
                // with .obj files).
                if (colorStride >= 3 && colors.size() >= static_cast<size_t>(i * colorStride + 3)) {
                    vertex.color = {colors[i * colorStride + 0],
                                    colors[i * colorStride + 1],
                                    colors[i * colorStride + 2]};
                } else {
                    vertex.color = {1.0f, 1.0f, 1.0f};
                }

                primitiveVertices.push_back(vertex);
            }

            // The index sequence the primitive draws with: its accessor if it
            // has one, otherwise positions in order (non-indexed geometry).
            std::vector<uint32_t> sequence;
            if (primitive.indices) {
                sequence.reserve(static_cast<size_t>(primitive.indices->count));
                for (cgltf_size i = 0; i < primitive.indices->count; ++i) {
                    sequence.push_back(static_cast<uint32_t>(cgltf_accessor_read_index(primitive.indices, i)));
                }
            } else {
                sequence.reserve(static_cast<size_t>(positionCount));
                for (cgltf_size i = 0; i < positionCount; ++i) {
                    sequence.push_back(static_cast<uint32_t>(i));
                }
            }

            auto emitIndex = [&](uint32_t sequenceIndex) {
                if (sequenceIndex >= primitiveVertices.size()) {
                    throw std::runtime_error("Hammer: glTF index out of range in '" + path + "'");
                }
                indexData.push_back(addVertex(vertexData, uniqueVertices, primitiveVertices[sequenceIndex]));
            };

            // Expand the primitive mode into plain triangles.
            if (primitive.type == cgltf_primitive_type_triangles) {
                for (size_t i = 0; i + 2 < sequence.size(); i += 3) {
                    emitIndex(sequence[i + 0]);
                    emitIndex(sequence[i + 1]);
                    emitIndex(sequence[i + 2]);
                }
            } else if (primitive.type == cgltf_primitive_type_triangle_strip) {
                for (size_t i = 0; i + 2 < sequence.size(); ++i) {
                    // Alternate winding so strip triangles keep one orientation.
                    if (i % 2 == 0) {
                        emitIndex(sequence[i + 0]); emitIndex(sequence[i + 1]); emitIndex(sequence[i + 2]);
                    } else {
                        emitIndex(sequence[i + 1]); emitIndex(sequence[i + 0]); emitIndex(sequence[i + 2]);
                    }
                }
            } else { // triangle_fan
                for (size_t i = 1; i + 1 < sequence.size(); ++i) {
                    emitIndex(sequence[0]); emitIndex(sequence[i]); emitIndex(sequence[i + 1]);
                }
            }
        }
        emittedMeshes.insert(mesh);
    };

    // Walk every scene's node tree, accumulating each node's world transform
    // (parents compose onto children, as in the glTF spec). cgltf's own
    // world-transform helper is not used: it drops parent scale/rotation
    // from the translation of nested nodes.
    std::function<void(const cgltf_node*, const glm::mat4&)> processNode =
        [&](const cgltf_node* node, const glm::mat4& parentWorld) {
            cgltf_float local[16];
            cgltf_node_transform_local(node, local);
            glm::mat4 localMatrix(1.0f);
            for (int col = 0; col < 4; ++col) {
                for (int row = 0; row < 4; ++row) {
                    localMatrix[col][row] = local[col * 4 + row];
                }
            }
            glm::mat4 world = parentWorld * localMatrix;

            if (node->mesh) {
                processMesh(node->mesh, world);
            }
            for (cgltf_size i = 0; i < node->children_count; ++i) {
                processNode(node->children[i], world);
            }
        };

#ifdef ENABLE_HAMMER_DEBUG
    auto loopStart = std::chrono::high_resolution_clock::now();
#endif
    for (cgltf_size s = 0; s < data->scenes_count; ++s) {
        for (cgltf_size n = 0; n < data->scenes[s].nodes_count; ++n) {
            processNode(data->scenes[s].nodes[n], glm::mat4(1.0f));
        }
    }
    for (cgltf_size m = 0; m < data->meshes_count; ++m) {
        if (!emittedMeshes.count(&data->meshes[m])) {
            processMesh(&data->meshes[m], glm::mat4(1.0f));
        }
    }

    if (vertexData.empty() || indexData.empty()) {
        throw std::runtime_error("Hammer: No triangle geometry found in glTF '" + path + "'");
    }
#ifdef ENABLE_HAMMER_DEBUG
    auto loopEnd = std::chrono::high_resolution_clock::now();
    double loopMs = std::chrono::duration<double, std::milli>(loopEnd - loopStart).count();
    std::cout << "HammerModel Debug: vertex processing loop took " << loopMs << " ms for '" << path << "'" << std::endl;
#endif
}

} // namespace

HammerModel::HammerModel(const std::string& path, HammerModelFormat format) {
    switch (format) {
        case HammerModelFormat::OBJ:
            loadObjModel(path, vertexData, indexData);
            break;
        case HammerModelFormat::GLTF:
            loadGltfModel(path, vertexData, indexData);
            break;
        default:
            throw std::runtime_error("Hammer: Unsupported HammerModelFormat for '" + path + "'");
    }
}
