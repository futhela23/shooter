#pragma once

#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/VertexBuffer.h>
#include <math/mat3.h>
#include <math/norm.h>
#include <math/quat.h>
#include <math/vec3.h>
#include <math/vec4.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace shooter {

struct MeshData {
    filament::VertexBuffer* vertexBuffer = nullptr;
    filament::IndexBuffer* indexBuffer = nullptr;
    uint32_t indexCount = 0;

    void destroy(filament::Engine& engine) {
        if (vertexBuffer) {
            engine.destroy(vertexBuffer);
            vertexBuffer = nullptr;
        }
        if (indexBuffer) {
            engine.destroy(indexBuffer);
            indexBuffer = nullptr;
        }
    }
};

struct Vertex {
    filament::math::float3 position;
    filament::math::short4 tangent;
};

inline filament::math::short4 packTangentFrame(const filament::math::float3& normal,
                                               const filament::math::float3& tangent) {
    using namespace filament::math;
    float3 n = normalize(normal);
    float3 t = normalize(tangent - n * dot(n, tangent));
    float3 b = cross(n, t);
    mat3f tbn(t, b, n);
    quatf q = mat3f::packTangentFrame(tbn);
    return packSnorm16(q.xyzw);
}

// Creates a shared unit cube [-0.5, 0.5]^3 with per-face normals/tangents
inline MeshData createUnitCube(filament::Engine& engine) {
    using namespace filament;
    using namespace filament::math;

    struct FaceDef {
        float3 n;
        float3 t;
        float3 p[4];
    };

    const FaceDef faces[6] = {
        // +Z
        {{0, 0, 1}, {1, 0, 0}, {{-0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}}},
        // -Z
        {{0, 0, -1}, {-1, 0, 0}, {{0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}}},
        // +X
        {{1, 0, 0}, {0, 0, -1}, {{0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}}},
        // -X
        {{-1, 0, 0}, {0, 0, 1}, {{-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, -0.5f}}},
        // +Y
        {{0, 1, 0}, {1, 0, 0}, {{-0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f}}},
        // -Y
        {{0, -1, 0}, {1, 0, 0}, {{-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, 0.5f}, {-0.5f, -0.5f, 0.5f}}},
    };

    auto* vertices = new std::vector<Vertex>();
    vertices->reserve(24);
    auto* indices = new std::vector<uint16_t>();
    indices->reserve(36);

    for (uint16_t f = 0; f < 6; ++f) {
        short4 tf = packTangentFrame(faces[f].n, faces[f].t);
        uint16_t base = static_cast<uint16_t>(f * 4);
        for (int v = 0; v < 4; ++v) {
            vertices->push_back({faces[f].p[v], tf});
        }
        indices->push_back(base + 0);
        indices->push_back(base + 1);
        indices->push_back(base + 2);
        indices->push_back(base + 0);
        indices->push_back(base + 2);
        indices->push_back(base + 3);
    }

    VertexBuffer* vb = VertexBuffer::Builder()
        .vertexCount(static_cast<uint32_t>(vertices->size()))
        .bufferCount(1)
        .attribute(VertexAttribute::POSITION, 0, VertexBuffer::AttributeType::FLOAT3, 0, sizeof(Vertex))
        .attribute(VertexAttribute::TANGENTS, 0, VertexBuffer::AttributeType::SHORT4, offsetof(Vertex, tangent), sizeof(Vertex))
        .normalized(VertexAttribute::TANGENTS)
        .build(engine);

    vb->setBufferAt(
        engine, 0,
        VertexBuffer::BufferDescriptor(
            vertices->data(), vertices->size() * sizeof(Vertex),
            [](void*, size_t, void* user) { delete static_cast<std::vector<Vertex>*>(user); },
            vertices));

    IndexBuffer* ib = IndexBuffer::Builder()
        .indexCount(static_cast<uint32_t>(indices->size()))
        .bufferType(IndexBuffer::IndexType::USHORT)
        .build(engine);

    ib->setBuffer(
        engine,
        IndexBuffer::BufferDescriptor(
            indices->data(), indices->size() * sizeof(uint16_t),
            [](void*, size_t, void* user) { delete static_cast<std::vector<uint16_t>*>(user); },
            indices));

    MeshData mesh;
    mesh.vertexBuffer = vb;
    mesh.indexBuffer = ib;
    mesh.indexCount = 36;
    return mesh;
}

} // namespace shooter
