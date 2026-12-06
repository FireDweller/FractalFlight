#include "meshes.hpp"

#include <cmath>
#include <numbers>

namespace ff {

TubeMesh TubeMesh::build(const FlightPath& path, float radius, int segments, double ringOffset) {
    TubeMesh m;
    m.rings = path.sampleCount();
    m.strips = path.closed() ? m.rings : m.rings - 1;
    m.segments = segments;
    m.vertices.reserve(size_t(m.rings) * segments * kFloatsPerVertex);
    m.triangles.reserve(size_t(m.rings) * segments * 6);
    m.lines.reserve(size_t(m.rings) * segments * 4);

    const float twoPi = 2.0f * std::numbers::pi_v<float>;
    for (int i = 0; i < m.rings; ++i) {
        const PathFrame f = path.frame(path.phase() + float(i) * path.spacing());
        const float v = float(std::fmod(ringOffset + double(i), 40000.0));
        for (int j = 0; j < segments; ++j) {
            const float a = twoPi * float(j) / float(segments);
            const glm::vec3 dir = std::cos(a) * f.side + std::sin(a) * f.up;
            const glm::vec3 p = f.pos + dir * radius;
            const glm::vec3 n = -dir;  // we fly inside the tube
            m.vertices.insert(m.vertices.end(),
                              {p.x, p.y, p.z, n.x, n.y, n.z, float(j) / float(segments), v});
        }
    }

    const auto S = std::uint32_t(segments);
    for (int i = 0; i < m.strips; ++i) {
        const std::uint32_t ring = std::uint32_t(i) * S;
        const std::uint32_t next = std::uint32_t((i + 1) % m.rings) * S;
        for (std::uint32_t j = 0; j < S; ++j) {
            const std::uint32_t a = ring + j, b = ring + (j + 1) % S;
            const std::uint32_t c = next + j, d = next + (j + 1) % S;
            m.triangles.insert(m.triangles.end(), {a, c, b, b, c, d});
            m.lines.insert(m.lines.end(), {a, b, a, c});
        }
    }
    return m;
}

SphereMesh SphereMesh::build(int slices, int stacks) {
    SphereMesh m;
    const float pi = std::numbers::pi_v<float>;
    for (int i = 0; i <= stacks; ++i) {
        const float v = pi * float(i) / float(stacks);
        for (int j = 0; j <= slices; ++j) {
            const float u = 2.0f * pi * float(j) / float(slices);
            const glm::vec3 p(std::sin(v) * std::cos(u), std::cos(v), std::sin(v) * std::sin(u));
            m.vertices.insert(m.vertices.end(), {p.x, p.y, p.z, p.x, p.y, p.z});
        }
    }
    const auto row = std::uint32_t(slices + 1);
    for (std::uint32_t i = 0; i < std::uint32_t(stacks); ++i)
        for (std::uint32_t j = 0; j < std::uint32_t(slices); ++j) {
            const std::uint32_t a = i * row + j, b = a + row;
            m.indices.insert(m.indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    return m;
}

}  // namespace ff
