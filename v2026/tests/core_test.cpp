// Fractal Flight 2026 - headless checks of the core (no GPU needed).
#include "core/game.hpp"

#include <algorithm>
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
bool frameOk(const ff::Game& g) {
    if (!finite(g.frame().view) || !finite(g.frame().proj)) return false;
    return std::all_of(g.instances().begin(), g.instances().end(), [](const ff::Instance& i) { return finite(i.model); });
}
}  // namespace

int main() {
    // --- the snowflake rule, flat and 3D ---
    for (float twist : {0.0f, 90.0f}) {
        bool closes = true, flat = true;
        for (int n = 0; n <= 5; ++n) {
            const ff::KochCurve c(n, twist);
            glm::vec3 end(0.0f);
            for (std::int64_t k = 0; k < c.segments(); ++k) {
                end += c.direction(k);
                if (std::abs(c.direction(k).y) > 1e-4f) flat = false;
            }
            if (glm::length(end) > 1e-2f) closes = false;
        }
        check(closes, twist == 0.0f ? "flat snowflake n = 0..5 closes on itself" : "3D snowflake n = 0..5 closes on itself");
        check(twist == 0.0f ? flat : !flat, twist == 0.0f ? "flat snowflake stays in the plane" : "3D snowflake leaves the plane");
    }
    // the tube must never touch itself: segments that are not neighbours stay
    // further apart than the tube's diameter (plus a margin)
    for (float twist : {0.0f, 90.0f})
        for (int n = 1; n <= 5; ++n) {
            const auto p = ff::kochSnowflake(1111.11f, n, twist);
            const size_t m = p.size();
            float closest = 1e30f;
            auto segDist = [](glm::vec3 a0, glm::vec3 a1, glm::vec3 b0, glm::vec3 b1) {
                float best = 1e30f;  // sampled: good enough at 1/16 of a segment
                for (int i = 0; i <= 16; ++i)
                    for (int j = 0; j <= 16; ++j)
                        best = std::min(best, glm::distance(glm::mix(a0, a1, i / 16.0f), glm::mix(b0, b1, j / 16.0f)));
                return best;
            };
            for (size_t i = 0; i < m; ++i)
                for (size_t j = i + 3; j < m; ++j) {
                    if (m - (j - i) < 3) continue;  // neighbours across the seam
                    const glm::vec3 a0 = p[i], a1 = p[(i + 1) % m], b0 = p[j], b1 = p[(j + 1) % m];
                    const float mid = glm::distance((a0 + a1) * 0.5f, (b0 + b1) * 0.5f);
                    if (mid > 2.0f * 1111.11f + closest) continue;
                    closest = std::min(closest, segDist(a0, a1, b0, b1));
                }
            std::printf("      %s n = %d: closest non-neighbour segments %.0f units apart\n", twist == 0.0f ? "flat" : "3D  ", n, closest);
            if (n == 5) check(closest > 2.0f * 120.0f + 60.0f, twist == 0.0f ? "flat tube never touches itself" : "3D tube never touches itself");
        }
    check(ff::KochCurve(5).segments() == 3072 && ff::KochCurve(10).segments() == 3145728, "3 * 4^n segments");

    // --- a whole loop (n <= 4) ---
    {
        ff::Settings st;
        st.startDepth = 3;
        ff::Game g(1u, ff::Mode::Survive, st);
        const auto& path = g.path();
        std::printf("      n = 3 loop: length %.0f, %d rings\n", path.length(), path.sampleCount());
        check(g.wholeLoop(), "n = 3 builds the whole loop");
        check(path.length() > 180000.0f && path.length() < 213334.0f, "n = 3 is the 2016 world (edge 30000)");
        bool even = true;
        for (int i = 0; i < path.sampleCount(); ++i) {
            const float d = glm::distance(path.points()[i], path.points()[(i + 1) % path.sampleCount()]);
            if (d > path.spacing() * 1.001f || d < path.spacing() * 0.97f) even = false;
        }
        check(even, "loop is closed and evenly sampled");
        check(g.tube().triangles.size() == size_t(g.tube().strips) * g.tube().segments * 6, "tube triangle count");
    }

    // --- a moving window (n = 5) ---
    ff::Game game(2016u, ff::Mode::Survive);
    check(game.depth() == 5 && !game.wholeLoop(), "starts at n = 5 with a moving window");
    {
        const auto& t = game.tube();
        bool radius = true;
        for (int i = 0; i < t.rings; i += 13)
            for (int j = 0; j < t.segments; ++j) {
                const float* v = &t.vertices[(size_t(i) * t.segments + j) * 8];
                if (std::abs(glm::distance(glm::vec3(v[0], v[1], v[2]), game.path().points()[i]) - 120.0f) > 0.01f) radius = false;
            }
        check(radius, "every tube vertex sits 120 units from the path");
    }
    {
        ff::Settings st;
        st.maxDepth = 5;
        ff::Game g(3u, ff::Mode::Escape, st);  // Escape: crashes cannot shrink it
        const int v0 = g.worldVersion();
        float worstSpeed = 0.0f;
        for (int f = 0; f < 60 * 300; ++f) {
            const int before = g.worldVersion();
            const glm::vec3 a = g.path().frame(g.distance()).pos;
            g.update(1.0f / 60.0f, {0.0f, 1.0f, false}, 1.0f);
            if (g.worldVersion() != before) continue;  // the world was moved to a new origin
            worstSpeed = std::max(worstSpeed, glm::distance(g.path().frame(g.distance()).pos, a) * 60.0f);
        }
        std::printf("      window rebuilt %d times in 300 s, fastest %.0f units/s\n", g.worldVersion() - v0, worstSpeed);
        check(g.worldVersion() - v0 >= 3 && worstSpeed < 3100.0f, "window moves along without jumps");
    }

    // --- Survive: crashes shrink, a crash at n = 0 ends the game ---
    {
        ff::Game g(11u, ff::Mode::Survive);
        int lastDepth = g.depth();
        bool ok = true;
        for (int f = 0; f < 60 * 900 && g.state() == ff::State::Flying; ++f) {
            g.update(1.0f / 60.0f, {0.0f, 1.0f, false}, 0.6f);  // never steer, never shoot
            if (g.depth() > lastDepth) ok = false;
            lastDepth = g.depth();
            if (!frameOk(g)) ok = false;
        }
        std::printf("      survive: %d crashes, state %d, n = %d, %.0f s\n", g.bumps(), int(g.state()), g.depth(), g.time());
        check(ok && g.depth() == 0 && g.state() == ff::State::Leaving && g.bumps() == 6 && !g.escaped(),
              "Survive: 5 crashes take n from 5 to 0, the 6th is game over");
        for (int f = 0; f < 60 * 6; ++f) g.update(1.0f / 60.0f, {}, 0.6f);
        check(g.state() == ff::State::Ended && frameOk(g), "the craft flies off into space and the game ends");
    }

    // --- Escape: hits shrink, a hit at n = 0 wins ---
    {
        ff::Game g(12u, ff::Mode::Escape);
        bool ok = true;
        float t = 0.0f;
        for (int f = 0; f < 60 * 900 && g.state() == ff::State::Flying; ++f, t += 1.0f / 60.0f) {
            g.update(1.0f / 60.0f, {std::sin(t * 0.7f), 0.0f, true}, 0.6f);
            if (!frameOk(g)) ok = false;
        }
        std::printf("      escape: %d hits, %d crashes, state %d, %.0f s\n", g.score(), g.bumps(), int(g.state()), g.time());
        check(ok && g.state() == ff::State::Leaving && g.escaped(), "Escape: shooting mines down to n = 0 and once more wins");
    }

    // --- levels map onto each other ---
    {
        ff::Game g(5u, ff::Mode::Escape);
        for (int f = 0; f < 600; ++f) g.update(1.0f / 60.0f, {}, 1.0f);
        const double before = g.lapProgress();
        g.setDepth(2);
        const double after = g.lapProgress();
        std::printf("      lap position %.5f at n = 5 -> %.5f at n = 2\n", before, after);
        check(g.depth() == 2 && std::abs(before - after) < 0.02, "changing level keeps the place in the lap");
        g.setView(ff::ViewMode::Top);
        g.update(1.0f / 60.0f, {}, 1.6f);
        check(frameOk(g), "top view camera is valid");
    }

    std::printf(failures ? "\n%d check(s) failed\n" : "\nall checks passed\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
