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

// Rounds every corner with a circular arc. outIndex[i] is the output point
// that stands for input point i (the arc's middle for a corner).
std::vector<glm::vec2> filletCorners(const std::vector<glm::vec2>& poly, bool closed, float r,
                                     std::vector<size_t>& outIndex) {
    std::vector<glm::vec2> out;
    const size_t n = poly.size();
    outIndex.assign(n, 0);
    for (size_t i = 0; i < n; ++i) {
        const bool end = !closed && (i == 0 || i + 1 == n);
        const glm::vec2 b = poly[i];
        float turn = 0.0f;
        glm::vec2 d1(0.0f), d2(0.0f);
        if (!end) {
            d1 = glm::normalize(b - poly[(i + n - 1) % n]);
            d2 = glm::normalize(poly[(i + 1) % n] - b);
            turn = std::acos(std::clamp(glm::dot(d1, d2), -1.0f, 1.0f));
        }
        if (end || turn < 1e-3f) {
            outIndex[i] = out.size();
            out.push_back(b);
            continue;
        }
        const float t = r * std::tan(turn * 0.5f);
        const glm::vec2 start = b - d1 * t;
        const glm::vec2 centre = b + glm::normalize(d2 - d1) * (r / std::cos(turn * 0.5f));
        const float dir = cross2(d1, d2) > 0.0f ? 1.0f : -1.0f;
        const int steps = 2 * std::max(1, static_cast<int>(std::ceil(turn / glm::radians(8.0f))));
        outIndex[i] = out.size() + steps / 2;
        for (int k = 0; k <= steps; ++k)
            out.push_back(centre + rotate2(start - centre, dir * turn * float(k) / float(steps)));
    }
    return out;
}

}  // namespace

int KochCurve::heading(std::int64_t k) const {
    const std::int64_t perSide = std::int64_t(1) << (2 * depth_);
    k %= segments();
    if (k < 0) k += segments();
    int h = 2 * int(k / perSide);  // the three sides: 0, 120, 240 degrees
    std::int64_t i = k % perSide;
    // each base-4 digit of the segment number: _/\_ = 0, -60, +60, 0 degrees
    static constexpr int kDigit[4] = {0, -1, 1, 0};
    for (int d = 0; d < depth_; ++d, i >>= 2) h += kDigit[i & 3];
    return ((h % 6) + 6) % 6;
}

glm::vec2 headingVector(int heading) {
    static const float h = std::numbers::sqrt3_v<float> * 0.5f;
    static const glm::vec2 kDir[6] = {{1, 0}, {0.5f, h}, {-0.5f, h}, {-1, 0}, {-0.5f, -h}, {0.5f, -h}};
    return kDir[((heading % 6) + 6) % 6];
}

std::vector<glm::vec2> kochSnowflake(float segmentLength, int depth) {
    const KochCurve curve(depth);
    std::vector<glm::vec2> p;
    p.reserve(size_t(curve.segments()));
    glm::vec2 at(0.0f);
    for (std::int64_t k = 0; k < curve.segments(); ++k) {
        p.push_back(at);
        at += headingVector(curve.heading(k)) * segmentLength;
    }
    return p;
}

FlightPath::FlightPath(const std::vector<glm::vec2>& input, bool closed, float filletRadius, float spacing, float phase)
    : closed_(closed) {
    std::vector<size_t> outIndex;
    const std::vector<glm::vec2> curve = filletCorners(input, closed, filletRadius, outIndex);
    const size_t n = curve.size();
    const size_t segs = closed ? n : n - 1;

    std::vector<float> cum(segs + 1, 0.0f);
    for (size_t i = 1; i <= segs; ++i) cum[i] = cum[i - 1] + glm::distance(curve[i - 1], curve[i % n]);
    length_ = cum[segs];
    vertexS_.resize(input.size());
    for (size_t i = 0; i < input.size(); ++i) vertexS_[i] = cum[outIndex[i]];

    // sample positions along the curve
    std::vector<float> at;
    if (closed) {
        const int count = std::max(8, static_cast<int>(std::lround(length_ / spacing)));
        spacing_ = length_ / float(count);
        for (int j = 0; j < count; ++j) at.push_back(float(j) * spacing_);
    } else {
        spacing_ = spacing;
        phase_ = phase;
        for (float s = phase; s <= length_; s += spacing) at.push_back(s);
    }

    size_t seg = 0;
    for (float s : at) {
        while (seg + 1 < segs && cum[seg + 1] < s) ++seg;
        const float segLen = cum[seg + 1] - cum[seg];
        const float t = segLen > 0.0f ? (s - cum[seg]) / segLen : 0.0f;
        points_.push_back(to3(glm::mix(curve[seg], curve[(seg + 1) % n], t)));
    }

    const int count = sampleCount();
    tangents_.resize(count);
    for (int j = 0; j < count; ++j) {
        int a = j - 1, b = j + 1;
        if (closed) { a = (a + count) % count; b %= count; }
        else { a = std::max(a, 0); b = std::min(b, count - 1); }
        tangents_[j] = glm::normalize(points_[b] - points_[a]);
    }

    for (const auto& p : points_) centre_ += p;
    centre_ /= float(count);
    for (const auto& p : points_) extent_ = std::max(extent_, glm::distance(p, centre_));
}

float FlightPath::wrap(float s) const {
    if (!closed_) return s;
    s = std::fmod(s, length_);
    return s < 0.0f ? s + length_ : s;
}

float FlightPath::delta(float a, float b) const {
    if (!closed_) return a - b;
    float d = std::fmod(a - b + length_ * 0.5f, length_);
    if (d < 0.0f) d += length_;
    return d - length_ * 0.5f;
}

int FlightPath::sampleIndex(float s) const {
    const int count = sampleCount();
    const int i = static_cast<int>(std::floor((wrap(s) - phase_) / spacing_));
    return closed_ ? ((i % count) + count) % count : std::clamp(i, 0, count - 2);
}

PathFrame FlightPath::frame(float s) const {
    const int count = sampleCount();
    const float f = (wrap(s) - phase_) / spacing_;
    const int i = sampleIndex(s);
    const int k = closed_ ? (i + 1) % count : i + 1;
    const float t = f - float(closed_ ? static_cast<int>(std::floor(f)) : i);  // open ends extrapolate

    PathFrame fr;
    fr.pos = glm::mix(points_[i], points_[k], t);
    fr.tangent = glm::normalize(glm::mix(tangents_[i], tangents_[k], std::clamp(t, 0.0f, 1.0f)));
    fr.up = {0.0f, 1.0f, 0.0f};
    fr.side = glm::normalize(glm::cross(fr.tangent, fr.up));
    return fr;
}

}  // namespace ff
