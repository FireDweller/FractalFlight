// Fractal Flight 2026 - Koch snowflake and the flight path through it.
//
// The 2016 version built the whole snowflake as a vertex list with
// glm::rotate (degrees) and patched the corners with fixed point sets.
// Here the snowflake is described by a rule: the direction of any of its
// 3 * 4^n segments is computed from the segment's number, by following its
// base-4 digits down the levels. That lets the game fly through levels up to
// n = 10 (3.1 million corners) while building only the segments near the
// player.
//
// 3D: at every level the plane of the bumps is turned by `twist` degrees
// around the segment (+ and - on alternate levels), so with 90 degrees the
// bumps alternate between sideways and up/down. With 0 it is the flat
// snowflake of 2016.
//
// FlightPath turns a polyline into a smooth curve (circular fillets at the
// corners) sampled at a fixed spacing, with a twist-free frame carried along
// it. Everything that moves is addressed by s, the distance along the curve.
#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

namespace ff {

class KochCurve {
public:
    explicit KochCurve(int depth, float twistDegrees = 0.0f) : depth_(depth), twist_(twistDegrees) {}
    [[nodiscard]] int depth() const { return depth_; }
    [[nodiscard]] std::int64_t segments() const { return std::int64_t(3) << (2 * depth_); }  // 3 * 4^n
    // Unit direction of segment k. The base triangle lies in the XZ plane,
    // counter-clockwise seen from above, bumps pointing outwards.
    [[nodiscard]] glm::vec3 direction(std::int64_t k) const;

private:
    int depth_;
    float twist_;
};

// Whole snowflake as corner points (only sensible for small depths).
std::vector<glm::vec3> kochSnowflake(float segmentLength, int depth, float twistDegrees = 0.0f);

struct PathFrame {
    glm::vec3 pos;      // point on the path centre line
    glm::vec3 tangent;  // direction of travel
    glm::vec3 side;     // right-hand side
    glm::vec3 up;       // the tube's "up", carried along without twisting
};

class FlightPath {
public:
    // points: polyline. Corners are rounded with filletRadius; points that
    // are not corners stay where they are.
    // closed: the polyline is a loop. Open paths keep their end points.
    // phase: arc length of the first sample (open paths), so that samples of
    // overlapping windows land on exactly the same spots.
    // startUp: the frame's "up" at the start (carried over between windows).
    FlightPath(const std::vector<glm::vec3>& points, bool closed, float filletRadius, float spacing,
               float phase = 0.0f, glm::vec3 startUp = {0.0f, 1.0f, 0.0f});

    [[nodiscard]] bool closed() const { return closed_; }
    [[nodiscard]] float length() const { return length_; }
    [[nodiscard]] float spacing() const { return spacing_; }
    [[nodiscard]] float phase() const { return phase_; }
    [[nodiscard]] int sampleCount() const { return static_cast<int>(points_.size()); }
    [[nodiscard]] const std::vector<glm::vec3>& points() const { return points_; }
    [[nodiscard]] const std::vector<glm::vec3>& tangents() const { return tangents_; }
    [[nodiscard]] glm::vec3 centre() const { return centre_; }
    [[nodiscard]] float extent() const { return extent_; }
    // arc length at each input point (for a corner: the middle of its arc)
    [[nodiscard]] const std::vector<float>& vertexS() const { return vertexS_; }

    [[nodiscard]] float wrap(float s) const;            // closed: s -> [0, length)
    [[nodiscard]] float delta(float a, float b) const;  // a - b, shortest way round on loops
    [[nodiscard]] int sampleIndex(float s) const;       // sample at or before s
    [[nodiscard]] PathFrame frame(float s) const;

private:
    std::vector<glm::vec3> points_;
    std::vector<glm::vec3> tangents_;
    std::vector<glm::vec3> ups_;
    std::vector<float> vertexS_;
    bool closed_ = true;
    float length_ = 0.0f;
    float spacing_ = 1.0f;
    float phase_ = 0.0f;
    glm::vec3 centre_{0.0f};
    float extent_ = 0.0f;
};

}  // namespace ff
