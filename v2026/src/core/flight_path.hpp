// Fractal Flight 2026 - flight path along a Koch snowflake.
//
// The 2016 version built the snowflake with glm::rotate in degrees and patched
// its corners with fixed "pentada/triada" point sets. Here the corners are
// rounded with true circular fillets, and the closed curve is resampled at a
// uniform spacing so the tube, the player and the camera can all be addressed
// by one number: the distance travelled along the path (s).
#pragma once

#include <glm/glm.hpp>
#include <vector>

namespace ff {

// Closed Koch snowflake polygon in the XZ plane (returned as x,y = x,z),
// counter-clockwise and centred on the origin.
std::vector<glm::vec2> kochSnowflake(float edgeLength, int depth);

struct PathFrame {
    glm::vec3 pos;      // point on the path centre line
    glm::vec3 tangent;  // direction of travel
    glm::vec3 side;     // right-hand side
    glm::vec3 up;       // world up (the path is planar)
};

class FlightPath {
public:
    FlightPath(const std::vector<glm::vec2>& polygon, float filletRadius, float spacing);

    [[nodiscard]] float length() const { return length_; }
    [[nodiscard]] float spacing() const { return spacing_; }
    [[nodiscard]] int sampleCount() const { return static_cast<int>(points_.size()); }
    [[nodiscard]] const std::vector<glm::vec3>& points() const { return points_; }
    [[nodiscard]] const std::vector<glm::vec3>& tangents() const { return tangents_; }
    [[nodiscard]] glm::vec3 centre() const { return centre_; }
    [[nodiscard]] float extent() const { return extent_; }

    [[nodiscard]] float wrap(float s) const;       // s -> [0, length)
    [[nodiscard]] float delta(float a, float b) const; // shortest signed a-b
    [[nodiscard]] PathFrame frame(float s) const;

private:
    std::vector<glm::vec3> points_;
    std::vector<glm::vec3> tangents_;
    float length_ = 0.0f;
    float spacing_ = 1.0f;
    glm::vec3 centre_{0.0f};
    float extent_ = 0.0f;
};

}  // namespace ff
