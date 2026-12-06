#include "flight_path.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ff {
namespace {

// rotate v around the unit axis a (Rodrigues)
glm::vec3 rotate(glm::vec3 v, glm::vec3 a, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return v * c + glm::cross(a, v) * s + a * glm::dot(a, v) * (1.0f - c);
}

glm::vec3 anyPerpendicular(glm::vec3 t) {
    const glm::vec3 helper = std::abs(t.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    return glm::normalize(helper - t * glm::dot(helper, t));
}

// Rounds every corner with a circular arc (works in 3D: the arc lies in the
// plane of the two segments). outIndex[i] is the output point that stands for
// input point i (the arc's middle for a corner).
std::vector<glm::vec3> filletCorners(const std::vector<glm::vec3>& poly, bool closed, float r,
                                     std::vector<size_t>& outIndex) {
    std::vector<glm::vec3> out;
    const size_t n = poly.size();
    outIndex.assign(n, 0);
    for (size_t i = 0; i < n; ++i) {
        const bool end = !closed && (i == 0 || i + 1 == n);
        const glm::vec3 b = poly[i];
        float turn = 0.0f;
        glm::vec3 d1(0.0f), d2(0.0f);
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
        const glm::vec3 start = b - d1 * t;
        const glm::vec3 centre = b + glm::normalize(d2 - d1) * (r / std::cos(turn * 0.5f));
        const glm::vec3 axis = glm::normalize(glm::cross(d1, d2));
        const int steps = 2 * std::max(1, static_cast<int>(std::ceil(turn / glm::radians(8.0f))));
        outIndex[i] = out.size() + steps / 2;
        for (int k = 0; k <= steps; ++k)
            out.push_back(centre + rotate(start - centre, axis, turn * float(k) / float(steps)));
    }
    return out;
}

}  // namespace

glm::vec3 KochCurve::direction(std::int64_t k) const {
    const std::int64_t total = segments();
    k = ((k % total) + total) % total;
    const std::int64_t perSide = std::int64_t(1) << (2 * depth_);

    // one side of the base triangle: its direction and its outward normal
    const double a = double(k / perSide) * 2.0 * std::numbers::pi / 3.0;
    glm::dvec3 d(std::cos(a), 0.0, std::sin(a));
    glm::dvec3 o(d.z, 0.0, -d.x);

    // follow the segment number's base-4 digits down the levels: _/\_
    const double c60 = 0.5, s60 = std::numbers::sqrt3 * 0.5;
    const double tw = double(twist_) * std::numbers::pi / 180.0;
    const double ct = std::cos(tw), st = std::sin(tw);
    for (int level = depth_ - 1; level >= 0; --level) {
        const int digit = int((k % perSide) >> (2 * level)) & 3;
        if (digit == 1) { const glm::dvec3 nd = c60 * d + s60 * o; o = c60 * o - s60 * d; d = nd; }
        if (digit == 2) { const glm::dvec3 nd = c60 * d - s60 * o; o = c60 * o + s60 * d; d = nd; }
        // turn the next level's bumps around the segment, +twist and -twist on
        // alternate levels: turning the same way every level makes the tube
        // run into itself from n = 3 (tests/core_test.cpp checks this)
        const double sign = (depth_ - 1 - level) % 2 == 0 ? 1.0 : -1.0;
        o = ct * o + sign * st * glm::cross(d, o);
    }
    return glm::vec3(glm::normalize(d));
}

std::vector<glm::vec3> kochSnowflake(float segmentLength, int depth, float twistDegrees) {
    const KochCurve curve(depth, twistDegrees);
    std::vector<glm::vec3> p;
    p.reserve(size_t(curve.segments()));
    glm::vec3 at(0.0f);
    for (std::int64_t k = 0; k < curve.segments(); ++k) {
        p.push_back(at);
        at += curve.direction(k) * segmentLength;
    }
    return p;
}

FlightPath::FlightPath(const std::vector<glm::vec3>& input, bool closed, float filletRadius, float spacing,
                       float phase, glm::vec3 startUp)
    : closed_(closed) {
    std::vector<size_t> outIndex;
    const std::vector<glm::vec3> curve = filletCorners(input, closed, filletRadius, outIndex);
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
        points_.push_back(glm::mix(curve[seg], curve[(seg + 1) % n], t));
    }

    const int count = sampleCount();
    tangents_.resize(count);
    for (int j = 0; j < count; ++j) {
        int a = j - 1, b = j + 1;
        if (closed) { a = (a + count) % count; b %= count; }
        else { a = std::max(a, 0); b = std::min(b, count - 1); }
        tangents_[j] = glm::normalize(points_[b] - points_[a]);
    }

    // carry "up" along the curve without twisting it (parallel transport)
    ups_.resize(count);
    glm::vec3 up = startUp - tangents_[0] * glm::dot(startUp, tangents_[0]);
    ups_[0] = glm::length(up) > 1e-3f ? glm::normalize(up) : anyPerpendicular(tangents_[0]);
    for (int j = 1; j < count; ++j) {
        up = ups_[j - 1] - tangents_[j] * glm::dot(ups_[j - 1], tangents_[j]);
        ups_[j] = glm::length(up) > 1e-4f ? glm::normalize(up) : anyPerpendicular(tangents_[j]);
    }
    if (closed) {
        // a 3D loop comes back slightly turned: spread that turn over the loop
        glm::vec3 back = ups_[count - 1] - tangents_[0] * glm::dot(ups_[count - 1], tangents_[0]);
        back = glm::normalize(back);
        const float err = std::atan2(glm::dot(glm::cross(back, ups_[0]), tangents_[0]), glm::dot(back, ups_[0]));
        for (int j = 1; j < count; ++j)
            ups_[j] = glm::normalize(rotate(ups_[j], tangents_[j], err * float(j) / float(count)));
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
    const float tc = std::clamp(t, 0.0f, 1.0f);

    PathFrame fr;
    fr.pos = glm::mix(points_[i], points_[k], t);
    fr.tangent = glm::normalize(glm::mix(tangents_[i], tangents_[k], tc));
    const glm::vec3 up = glm::mix(ups_[i], ups_[k], tc);
    fr.side = glm::normalize(glm::cross(fr.tangent, up));
    fr.up = glm::cross(fr.side, fr.tangent);
    return fr;
}

}  // namespace ff
