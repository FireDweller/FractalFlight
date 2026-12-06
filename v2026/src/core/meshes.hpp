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
// uv.u = angle around the tube 0..1, uv.v = ring number along the path
struct TubeMesh {
    static constexpr int kFloatsPerVertex = 8;
    std::vector<float> vertices;
    std::vector<std::uint32_t> triangles;  // segments * 6 indices per strip
    std::vector<std::uint32_t> lines;      // segments * 4 indices per strip
    int rings = 0;
    int strips = 0;     // ring-to-ring connections: rings on a loop, rings - 1 on an open window
    int segments = 0;

    // ringOffset: absolute ring number of the first ring (keeps colours
    // continuous when the window moves); stored as uv.v modulo 40000.
    static TubeMesh build(const FlightPath& path, float radius, int segments, double ringOffset = 0.0);
};

// Interleaved vertex: position(3) normal(3), unit sphere
struct SphereMesh {
    static constexpr int kFloatsPerVertex = 6;
    std::vector<float> vertices;
    std::vector<std::uint32_t> indices;

    static SphereMesh build(int slices, int stacks);
};

}  // namespace ff
