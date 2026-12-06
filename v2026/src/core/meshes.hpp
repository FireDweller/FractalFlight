// Fractal Flight 2026 - GPU-ready meshes (plain arrays, no GL calls).
//
// The 2016 code mixed geometry and OpenGL buffer code in the same classes.
// Here the core only produces vertex/index arrays; the renderer (WebGL2 in
// the browser, or any modern GL/Vulkan/Metal front end) uploads them.
#pragma once

#include "flight_path.hpp"

#include <cstdint>
#include <vector>

namespace ff {

// Interleaved vertex: position(3) normal(3) uv(2)
struct TubeMesh {
    static constexpr int kFloatsPerVertex = 8;
    std::vector<float> vertices;
    std::vector<std::uint32_t> triangles;  // segments * 6 indices per ring
    std::vector<std::uint32_t> lines;      // segments * 4 indices per ring
    int rings = 0;
    int segments = 0;

    static TubeMesh build(const FlightPath& path, float radius, int segments);
};

// Interleaved vertex: position(3) normal(3), unit sphere
struct SphereMesh {
    static constexpr int kFloatsPerVertex = 6;
    std::vector<float> vertices;
    std::vector<std::uint32_t> indices;

    static SphereMesh build(int slices, int stacks);
};

}  // namespace ff
