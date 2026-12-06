// Fractal Flight 2026 - headless checks of the core (no GPU needed).
#include "core/game.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}
bool finite(const glm::mat4& m) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!std::isfinite(m[c][r])) return false;
    return true;
}
}  // namespace

int main() {
    const auto flake = ff::kochSnowflake(30000.0f, 3);
    check(flake.size() == 3 * 64, "Koch snowflake depth 3 has 192 corners");

    ff::Game game(2016u);
    const auto& path = game.path();
    std::printf("      path length %.0f, %d rings, spacing %.2f\n", path.length(), path.sampleCount(), path.spacing());
    // sharp perimeter is 3 * 30000 * (4/3)^3 = 213333; the 192 rounded corners cut ~12%
    check(path.length() > 180000.0f && path.length() < 213334.0f, "path length matches the snowflake perimeter");

    bool even = true, unit = true;
    for (int i = 0; i < path.sampleCount(); ++i) {
        const float d = glm::distance(path.points()[i], path.points()[(i + 1) % path.sampleCount()]);
        if (d > path.spacing() * 1.001f || d < path.spacing() * 0.97f) even = false;
        if (std::abs(glm::length(path.tangents()[i]) - 1.0f) > 1e-3f) unit = false;
    }
    check(even, "path is closed and evenly sampled (also across the seam)");
    check(unit, "tangents are unit length");

    const auto& tube = game.tube();
    check(tube.vertices.size() == size_t(tube.rings) * tube.segments * ff::TubeMesh::kFloatsPerVertex, "tube vertex count");
    check(tube.triangles.size() == size_t(tube.rings) * tube.segments * 6, "tube triangle count");
    bool radius = true;
    for (int i = 0; i < tube.rings; i += 7)
        for (int j = 0; j < tube.segments; ++j) {
            const float* v = &tube.vertices[(size_t(i) * tube.segments + j) * 8];
            if (std::abs(glm::distance(glm::vec3(v[0], v[1], v[2]), path.points()[i]) - 120.0f) > 0.01f) radius = false;
        }
    check(radius, "every tube vertex sits 120 units from the path");

    // fly for two simulated minutes: hold fire, sweep the roll, vary the throttle
    bool ok = true;
    for (int f = 0; f < 60 * 120; ++f) {
        const float t = f / 60.0f;
        game.update(1.0f / 60.0f, {std::sin(t * 0.7f), std::sin(t * 0.23f), true}, 0.5f);
        if (!finite(game.frame().view) || !finite(game.frame().proj)) ok = false;
        for (const auto& inst : game.instances())
            if (!finite(inst.model)) ok = false;
    }
    check(ok, "120 s of flight without NaN/inf in camera or instances");
    std::printf("      after 120 s: distance %.0f, laps %d, score %d, bumps %d, speed %.0f, obstacles alive %d\n",
                game.distance(), game.laps(), game.score(), game.bumps(), game.speed(), game.obstaclesAlive());
    check(game.score() > 0, "missiles hit obstacles");

    game.setView(ff::ViewMode::Top);
    game.update(1.0f / 60.0f, {}, 1.6f);
    check(finite(game.frame().view), "top view camera is valid");

    std::printf(failures ? "\n%d check(s) failed\n" : "\nall checks passed\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
