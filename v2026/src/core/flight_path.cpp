#include "flight_path.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ff {
namespace {

float cross2(glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; }

glm::vec2 rotate2(glm::vec2 v, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

glm::vec3 to3(glm::vec2 p) { return {p.x, 0.0f, p.y}; }

// Replaces every corner of the polygon with a circular arc of radius r.
std::vector<glm::vec2> filletCorners(const std::vector<glm::vec2>& poly, float r) {
    std::vector<glm::vec2> out;
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 a = poly[(i + n - 1) % n], b = poly[i], c = poly[(i + 1) % n];
        const glm::vec2 d1 = glm::normalize(b - a), d2 = glm::normalize(c - b);
        const float turn = std::acos(std::clamp(glm::dot(d1, d2), -1.0f, 1.0f));
        if (turn < 1e-3f) { out.push_back(b); continue; }

        const float t = r * std::tan(turn * 0.5f);              // tangent length
        const glm::vec2 start = b - d1 * t;
        const glm::vec2 centre = b + glm::normalize(d2 - d1) * (r / std::cos(turn * 0.5f));
        const float dir = cross2(d1, d2) > 0.0f ? 1.0f : -1.0f;
        const int steps = std::max(2, static_cast<int>(std::ceil(turn / glm::radians(4.0f))));
        for (int k = 0; k <= steps; ++k)
            out.push_back(centre + rotate2(start - centre, dir * turn * float(k) / float(steps)));
    }
    return out;
}

}  // namespace

std::vector<glm::vec2> kochSnowflake(float edgeLength, int depth) {
    const float h = std::numbers::sqrt3_v<float> * 0.5f;
    std::vector<glm::vec2> p{{0.0f, 0.0f}, {edgeLength, 0.0f}, {edgeLength * 0.5f, edgeLength * h}};

    for (int d = 0; d < depth; ++d) {
        std::vector<glm::vec2> next;
        next.reserve(p.size() * 4);
        for (size_t i = 0; i < p.size(); ++i) {
            const glm::vec2 a = p[i], e = p[(i + 1) % p.size()] - a;
            const float len = glm::length(e);
            const glm::vec2 outward = glm::vec2(e.y, -e.x) / len;  // CCW polygon
            next.push_back(a);
            next.push_back(a + e / 3.0f);
            next.push_back(a + e * 0.5f + outward * (len / 3.0f * h));
            next.push_back(a + e * (2.0f / 3.0f));
        }
        p = std::move(next);
    }

    glm::vec2 c(0.0f);
    for (const auto& v : p) c += v;
    c /= float(p.size());
    for (auto& v : p) v -= c;
    return p;
}

FlightPath::FlightPath(const std::vector<glm::vec2>& polygon, float filletRadius, float spacing) {
    const std::vector<glm::vec2> curve = filletCorners(polygon, filletRadius);
    const size_t n = curve.size();

    std::vector<float> cum(n + 1, 0.0f);
    for (size_t i = 1; i <= n; ++i) cum[i] = cum[i - 1] + glm::distance(curve[i - 1], curve[i % n]);
    length_ = cum[n];

    const int count = std::max(8, static_cast<int>(std::lround(length_ / spacing)));
    spacing_ = length_ / float(count);
    points_.reserve(count);

    size_t seg = 0;
    for (int j = 0; j < count; ++j) {
        const float s = float(j) * spacing_;
        while (seg + 1 < n && cum[seg + 1] < s) ++seg;
        const float segLen = cum[seg + 1] - cum[seg];
        const float t = segLen > 0.0f ? (s - cum[seg]) / segLen : 0.0f;
        points_.push_back(to3(glm::mix(curve[seg], curve[(seg + 1) % n], t)));
    }

    tangents_.resize(count);
    for (int j = 0; j < count; ++j)
        tangents_[j] = glm::normalize(points_[(j + 1) % count] - points_[(j + count - 1) % count]);

    for (const auto& p : points_) centre_ += p;
    centre_ /= float(count);
    for (const auto& p : points_) extent_ = std::max(extent_, glm::distance(p, centre_));
}

float FlightPath::wrap(float s) const {
    s = std::fmod(s, length_);
    return s < 0.0f ? s + length_ : s;
}

float FlightPath::delta(float a, float b) const {
    float d = std::fmod(a - b + length_ * 0.5f, length_);
    if (d < 0.0f) d += length_;
    return d - length_ * 0.5f;
}

PathFrame FlightPath::frame(float s) const {
    const int count = sampleCount();
    const float f = wrap(s) / spacing_;
    const int i = static_cast<int>(f) % count;
    const int k = (i + 1) % count;
    const float t = f - std::floor(f);

    PathFrame fr;
    fr.pos = glm::mix(points_[i], points_[k], t);
    fr.tangent = glm::normalize(glm::mix(tangents_[i], tangents_[k], t));
    fr.up = {0.0f, 1.0f, 0.0f};
    fr.side = glm::normalize(glm::cross(fr.tangent, fr.up));
    return fr;
}

}  // namespace ff
