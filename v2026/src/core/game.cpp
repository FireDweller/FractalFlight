#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <glm/gtc/matrix_transform.hpp>

namespace ff {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kOrbit = 0.7f;            // 2016: -radiusOfSegment * 0.7
constexpr float kCruise = 1100.0f;        // units per second
constexpr float kBoost = 1900.0f;
constexpr float kBrake = 700.0f;
constexpr float kRollSpeed = 2.6f;        // rad/s
constexpr float kMissileSpeed = 2800.0f;  // on top of the player's speed
constexpr float kMissileRange = 5200.0f;
constexpr float kFireDelay = 0.16f;
constexpr float kMineRadius = 18.0f;
constexpr float kMissileRadius = 6.0f;
constexpr float kPlayerRadius = 16.0f;
constexpr float kRespawn = 25.0f;
constexpr float kLeaveDuration = 4.5f;

const glm::vec3 kMineColours[] = {
    {1.00f, 0.32f, 0.38f}, {1.00f, 0.78f, 0.25f}, {0.35f, 1.00f, 0.60f}, {0.35f, 0.62f, 1.00f}};

// The craft: an original delta-wing glider built from scaled spheres.
// Local axes: x = right, y = towards the tube centre, -z = forward.
struct Part { glm::vec3 t, s; float yaw; glm::vec4 c; };
const Part kCraft[] = {
    {{0.0f, 0.0f, 0.0f}, {4.5f, 2.6f, 19.0f}, 0.0f, {0.70f, 0.78f, 0.88f, 0.0f}},    // hull
    {{-9.0f, -0.4f, 5.0f}, {11.0f, 0.8f, 5.0f}, 0.45f, {0.22f, 0.30f, 0.42f, 0.0f}}, // left wing
    {{9.0f, -0.4f, 5.0f}, {11.0f, 0.8f, 5.0f}, -0.45f, {0.22f, 0.30f, 0.42f, 0.0f}}, // right wing
    {{-17.0f, 0.2f, 9.0f}, {1.2f, 1.0f, 3.5f}, 0.0f, {0.30f, 0.95f, 1.00f, 1.0f}},   // left wing tip light
    {{17.0f, 0.2f, 9.0f}, {1.2f, 1.0f, 3.5f}, 0.0f, {1.00f, 0.35f, 0.55f, 1.0f}},    // right wing tip light
    {{0.0f, 2.3f, -4.0f}, {2.4f, 1.9f, 6.0f}, 0.0f, {1.00f, 0.72f, 0.30f, 0.55f}},   // canopy
    {{0.0f, 2.2f, 10.0f}, {0.6f, 4.0f, 4.0f}, 0.0f, {0.55f, 0.62f, 0.72f, 0.0f}},    // fin
    {{0.0f, 0.0f, 18.5f}, {3.0f, 2.0f, 2.0f}, 0.0f, {0.45f, 0.95f, 1.00f, 1.0f}},    // engine
};

std::int64_t mod(std::int64_t a, std::int64_t n) { return ((a % n) + n) % n; }

std::uint64_t mix64(std::uint64_t x) {  // splitmix64
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

Game::Game(std::uint32_t seed, Mode mode, const Settings& settings)
    : settings_(settings),
      mode_(mode),
      seed_(mix64(seed)),
      rng_(seed),
      path_({glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f)}, false, 1.0f, 1.0f),
      sphere_(SphereMesh::build(18, 12)),
      speed_(kCruise) {
    build(settings.startDepth, 0, 0.5f);
    clearMinesAround(0);
    updateCamera(1.0f);
    buildInstances();
}

// ---------------------------------------------------------------- world

void Game::build(int depth, std::int64_t segment, float fraction) {
    depth_ = std::clamp(depth, 0, settings_.maxDepth);
    const std::int64_t n = curve().segments();
    segment = mod(segment, n);
    const bool loop = n <= settings_.loopLimit;
    firstSegment_ = loop ? 0 : mod(segment - settings_.windowSegments / 4, n);
    windowStartS_ = double(firstSegment_) * settings_.segmentLength;
    makeWindow({0.0f, 1.0f, 0.0f});

    const int unit = int(mod(segment - firstSegment_, n));
    s_ = path_.wrap(unitS_[unit] + std::clamp(fraction, 0.0f, 1.0f) * unitLength(unit));
    missiles_.clear();
    particles_.clear();
    flashes_.clear();
}

void Game::makeWindow(glm::vec3 startUp) {
    const KochCurve curve = this->curve();
    const std::int64_t n = curve.segments();
    const bool loop = n <= settings_.loopLimit;
    const int w = loop ? int(n) : settings_.windowSegments;
    const float L = settings_.segmentLength;

    // walk the snowflake from the window's first segment
    segStart_.assign(1, glm::vec3(0.0f));
    std::vector<glm::vec3> pts;
    for (int i = 0; i < w; ++i) {
        const glm::vec3 d = curve.direction(firstSegment_ + i) * L;
        const glm::vec3 a = segStart_.back();
        segStart_.push_back(a + d);
        pts.push_back(a + d * 0.5f);                  // segment middle: a mine lives here
        if (loop || i + 1 < w) pts.push_back(a + d);  // corner
    }

    float phase = 0.0f;
    if (!loop) {  // samples on the same absolute spots in every window: no popping
        phase = float(std::fmod(windowStartS_, double(settings_.ringSpacing)));
        phase = phase > 0.0f ? settings_.ringSpacing - phase : 0.0f;
    }
    path_ = FlightPath(pts, loop, settings_.tubeRadius * 2.0f, settings_.ringSpacing, phase, startUp);
    tube_ = TubeMesh::build(path_, settings_.tubeRadius, settings_.ringSegments,
                            (windowStartS_ + phase) / settings_.ringSpacing);
    unitS_.resize(w);
    for (int i = 0; i < w; ++i) unitS_[i] = path_.vertexS()[size_t(i) * 2];
    ++worldVersion_;
}

// Move the window forward: only the segments near the player exist.
void Game::shiftWindow(int segments) {
    const glm::vec3 offset = segStart_[segments];
    const float ds = unitS_[segments];
    const glm::vec3 up = path_.frame(ds).up;  // keep the tube's "up" continuous
    firstSegment_ = mod(firstSegment_ + segments, curve().segments());
    windowStartS_ += ds;
    makeWindow(up);

    s_ -= ds;
    for (auto& m : missiles_) m.s -= ds;
    std::erase_if(missiles_, [](const Missile& m) { return m.s < 0.0f; });
    for (auto& p : particles_) p.pos -= offset;
    for (auto& f : flashes_) f.pos -= offset;
    lastEye_ -= offset;
    lastTarget_ -= offset;
}

int Game::unitAt(float s) const {
    s = path_.wrap(s);
    const auto it = std::upper_bound(unitS_.begin(), unitS_.end(), s);
    if (it == unitS_.begin()) return path_.closed() ? int(unitS_.size()) - 1 : 0;
    return int(it - unitS_.begin()) - 1;
}

std::int64_t Game::globalSegment(int unit) const {
    return mod(firstSegment_ + unit, curve().segments());
}

float Game::unitLength(int unit) const {
    const int w = int(unitS_.size());
    if (unit + 1 < w) return unitS_[unit + 1] - unitS_[unit];
    if (path_.closed()) return path_.length() - unitS_[unit] + unitS_[0];
    return unitS_[w - 1] - unitS_[w - 2];
}

bool Game::mineAt(int unit, Mine& out) const {
    const int w = int(unitS_.size());
    if (path_.closed()) unit = int(mod(unit, w));
    else if (unit < 0 || unit >= w) return false;

    const std::int64_t id = globalSegment(unit);
    if (const auto it = cleared_.find(id); it != cleared_.end() && it->second > time_) return false;

    // every segment has one mine; its look comes from a hash of the segment number
    const std::uint64_t h = mix64(seed_ ^ (std::uint64_t(id) * 0x9E3779B97F4A7C15ull) ^ (std::uint64_t(depth_) << 58));
    const float a0 = float(h & 0xFFFF) / 65536.0f * 2.0f * kPi;
    float spin = 0.4f + 0.9f * float((h >> 16) & 0xFFFF) / 65536.0f;  // 2016: 0.4 .. 1.3
    if ((h >> 32) & 1) spin = -spin;
    out = {unitS_[unit], std::remainder(a0 + spin * time_, 2.0f * kPi), kMineColours[(h >> 33) & 3], id};
    return true;
}

void Game::clearMinesAround(std::int64_t segment) {
    cleared_.clear();
    const std::int64_t n = curve().segments();
    for (int d = 0; d <= 2; ++d) cleared_[mod(segment + d, n)] = time_ + kRespawn;
}

int Game::minesInWorld() const {
    int count = 0;
    Mine m;
    for (int u = 0; u < int(unitS_.size()); ++u) count += mineAt(u, m) ? 1 : 0;
    return count;
}

double Game::lapProgress() const {
    const int u = unitAt(s_);
    const float f = std::clamp(path_.delta(s_, unitS_[u]) / unitLength(u), 0.0f, 1.0f);
    return (double(globalSegment(u)) + f) / double(curve().segments());
}

void Game::setDepth(int depth) {
    while (depth_ > depth && depth_ > 0) shrinkOrGrow(-1);
    while (depth_ < depth && depth_ < settings_.maxDepth) shrinkOrGrow(1);
}

// ---------------------------------------------------------------- events

// n -> n-1: four segments become one. n -> n+1: one becomes four.
void Game::shrinkOrGrow(int step) {
    const int target = std::clamp(depth_ + step, 0, settings_.maxDepth);
    if (target == depth_) return;
    const int u = unitAt(s_);
    std::int64_t seg = globalSegment(u);
    float f = std::clamp(path_.delta(s_, unitS_[u]) / unitLength(u), 0.0f, 0.999f);
    if (target < depth_) {
        f = (float(seg % 4) + f) / 4.0f;
        seg /= 4;
    } else {
        const int part = std::min(3, int(f * 4.0f));
        seg = seg * 4 + part;
        f = f * 4.0f - float(part);
    }
    build(target, seg, f);
    clearMinesAround(seg);
    flash_ = 1.0f;
}

void Game::leave(bool escaped) {
    state_ = State::Leaving;
    escaped_ = escaped;
    leaveT_ = 0.0f;
    const PathFrame f = path_.frame(s_);
    leaveP_ = f.pos + radial(f, roll_) * (settings_.tubeRadius * kOrbit);
    leaveT0_ = f.tangent;
    leaveSide_ = f.side;
    leaveSpeed_ = std::max(speed_, kCruise);
    leaveRoll_ = roll_;
    view_ = ViewMode::Chase;
    missiles_.clear();
    explode(leaveP_, escaped ? glm::vec3(0.5f, 0.95f, 1.0f) : glm::vec3(1.0f, 0.4f, 0.3f), 60);
}

// ---------------------------------------------------------------- helpers

glm::vec3 Game::radial(const PathFrame& f, float angle) const {
    // angle 0 = floor of the tube, where the player started in 2016
    return -std::cos(angle) * f.up + std::sin(angle) * f.side;
}

glm::vec3 Game::orbitPos(float s, float angle) const {
    const PathFrame f = path_.frame(s);
    return f.pos + radial(f, angle) * (settings_.tubeRadius * kOrbit);
}

float Game::chord(float a, float b) const {
    const float d = std::remainder(a - b, 2.0f * kPi);
    return 2.0f * settings_.tubeRadius * kOrbit * std::abs(std::sin(d * 0.5f));
}

void Game::explode(glm::vec3 at, glm::vec3 colour, int count) {
    flashes_.push_back({at, glm::mix(colour, glm::vec3(1.0f, 0.8f, 0.55f), 0.5f), 0.7f, 0.7f});
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        glm::vec3 v(u(rng_), u(rng_), u(rng_));
        if (glm::length(v) < 1e-3f) v = {0.0f, 1.0f, 0.0f};
        const float life = 0.45f + 0.35f * std::abs(u(rng_));
        particles_.push_back({at, glm::normalize(v) * (160.0f + 140.0f * std::abs(u(rng_))), colour, life, life});
    }
}

// ---------------------------------------------------------------- update

void Game::update(float dt, const Input& input, float aspect) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    time_ += dt;

    if (state_ == State::Flying) {
        flightTime_ += dt;

        // --- player ---
        steer_ += (std::clamp(input.steer, -1.0f, 1.0f) - steer_) * std::min(1.0f, dt * 10.0f);
        roll_ = std::remainder(roll_ + steer_ * kRollSpeed * dt, 2.0f * kPi);
        const float throttle = std::clamp(input.throttle, -1.0f, 1.0f);
        const float target = kCruise + (throttle > 0.0f ? throttle * kBoost : throttle * kBrake);
        speed_ += (target - speed_) * std::min(1.0f, dt * 2.5f);

        const float sPrev = s_;
        s_ = path_.wrap(s_ + speed_ * dt);

        // --- crash into a mine (swept test, no tunnelling) ---
        bool crashed = false;
        const int u0 = unitAt(sPrev);
        for (int du = -1; du <= 2 && !crashed; ++du) {
            Mine m;
            if (!mineAt(u0 + du, m)) continue;
            const float ahead = path_.delta(m.s, sPrev);
            if (ahead > -kPlayerRadius && ahead < speed_ * dt + kPlayerRadius &&
                chord(m.angle, roll_) < kMineRadius + kPlayerRadius) {
                crashed = true;
                ++bumps_;
                cleared_[m.id] = time_ + kRespawn;
                flash_ = 1.0f;
                speed_ *= 0.45f;
                explode(orbitPos(m.s, m.angle), glm::vec3(1.0f, 0.35f, 0.3f), 30);
            }
        }

        // --- missiles follow the tube (2016: straight line until the wall) ---
        cooldown_ -= dt;
        if (input.fire && cooldown_ <= 0.0f) {
            missiles_.push_back({path_.wrap(s_ + 20.0f), roll_, speed_ + kMissileSpeed, 0.0f});
            cooldown_ = kFireDelay;
        }
        bool hit = false;
        for (auto& ms : missiles_) {
            const float step = ms.speed * dt;
            const int mu = unitAt(ms.s);
            for (int du = -1; du <= 2; ++du) {
                Mine m;
                if (!mineAt(mu + du, m)) continue;
                const float ahead = path_.delta(m.s, ms.s);
                if (ahead > -kMineRadius && ahead < step + kMineRadius &&
                    chord(m.angle, ms.angle) < kMineRadius + kMissileRadius) {
                    hit = true;
                    ++score_;
                    cleared_[m.id] = time_ + kRespawn;
                    ms.travelled = kMissileRange;
                    explode(orbitPos(m.s, m.angle), m.color, 34);
                    break;
                }
            }
            ms.s = path_.wrap(ms.s + step);
            ms.travelled += step;
        }
        const float end = path_.closed() ? 1e30f : path_.length() - 20.0f;
        std::erase_if(missiles_, [end](const Missile& m) { return m.travelled >= kMissileRange || m.s > end; });

        // --- what a crash or a hit does to the snowflake ---
        if (mode_ == Mode::Survive && crashed) {
            if (depth_ == 0) leave(false);  // nowhere smaller to go: game over
            else shrinkOrGrow(-1);
        } else if (mode_ == Mode::Escape) {
            if (hit) {
                if (depth_ == 0) leave(true);  // the way out
                else shrinkOrGrow(-1);
            } else if (crashed) {
                shrinkOrGrow(1);
            }
        }

        // --- keep the player in the middle of the window ---
        if (state_ == State::Flying && !path_.closed() &&
            s_ > unitS_[size_t(settings_.windowSegments) * 3 / 4])
            shiftWindow(settings_.windowSegments / 2);
    } else {
        leaveT_ += dt;
        if (state_ == State::Leaving && leaveT_ > kLeaveDuration) state_ = State::Ended;
    }

    // --- particles ---
    for (auto& p : particles_) {
        p.pos += p.vel * dt;
        p.vel *= std::exp(-2.5f * dt);
        p.life -= dt;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.life <= 0.0f; });
    for (auto& f : flashes_) f.life -= dt;
    std::erase_if(flashes_, [](const Flash& f) { return f.life <= 0.0f; });

    flash_ = std::max(0.0f, flash_ - dt * 2.0f);
    updateCamera(aspect);
    updateLights();
    buildInstances();
}

// ---------------------------------------------------------------- camera

void Game::updateCamera(float aspect) {
    aspect = std::max(aspect, 0.1f);
    const float R = settings_.tubeRadius;
    // keep at least a 60 degree horizontal view on portrait phones
    const float fovY = aspect >= 1.0f ? glm::radians(60.0f)
                                      : std::min(glm::radians(100.0f), 2.0f * std::atan(std::tan(glm::radians(30.0f)) / aspect));
    frame_.space = {0.0f, float(int(state_)), 0.0f, 0.0f};

    if (state_ != State::Flying) {
        // breaking out of the tube and climbing away from the snowflake
        const float t = leaveT_;
        const glm::vec3 Y(0.0f, 1.0f, 0.0f);
        const glm::vec3 craft = leaveP_ + leaveT0_ * (leaveSpeed_ * t) + Y * (320.0f * t * t);
        const glm::vec3 dir = glm::normalize(leaveT0_ * leaveSpeed_ + Y * (640.0f * t));
        const float r = leaveRoll_ * (1.0f - smooth(0.0f, 1.2f, t));
        const glm::vec3 up0 = glm::normalize(glm::cross(leaveSide_, dir));
        const glm::vec3 up = std::cos(r) * up0 - std::sin(r) * leaveSide_;
        const glm::vec3 eyeOut = craft - dir * (170.0f + 260.0f * t) + up * (45.0f + 60.0f * t);
        const float blend = smooth(0.0f, 0.9f, t);
        const glm::vec3 eye = glm::mix(lastEye_, eyeOut, blend);
        const glm::vec3 target = glm::mix(lastTarget_, craft, blend);
        const glm::vec3 camUp = glm::normalize(glm::mix(lastUp_, up, blend));
        frame_.view = glm::lookAt(eye, target, camUp);
        frame_.proj = glm::perspective(fovY, aspect, 2.0f, 4000.0f + 6000.0f * t);
        frame_.eye = glm::vec4(eye, 1.0f);
        frame_.light = glm::vec4(craft + up * 60.0f, 1.0f);
        frame_.params = {600.0f + 1500.0f * t, 3200.0f + 5500.0f * t, time_, flash_};
        frame_.space.x = smooth(0.2f, 2.5f, t);
        return;
    }

    if (view_ == ViewMode::Chase) {
        const PathFrame fp = path_.frame(s_);
        const PathFrame fe = path_.frame(s_ - R * 1.6f);
        const PathFrame ft = path_.frame(s_ + R * 2.2f);
        const glm::vec3 head = -radial(fp, roll_);  // 2016: cameraNorm follows the roll
        const glm::vec3 eye = fe.pos + (-radial(fe, roll_)) * (R * 0.12f);
        frame_.view = glm::lookAt(eye, ft.pos, head);
        frame_.proj = glm::perspective(fovY, aspect, 2.0f, 3400.0f);
        frame_.eye = glm::vec4(eye, 1.0f);
        frame_.light = glm::vec4(fp.pos + head * (R * 0.2f), 1.0f);
        frame_.params = {600.0f, 3200.0f, time_, flash_};
        lastEye_ = eye;
        lastTarget_ = ft.pos;
        lastUp_ = head;
    } else {
        // 2016 "View 2": straight down onto the snowflake (or the window of it)
        const float half = std::min(fovY * 0.5f, std::atan(std::tan(fovY * 0.5f) * aspect));
        const float h = path_.extent() * 1.15f / std::tan(half);
        const glm::vec3 c = path_.centre();
        // tilted 30 degrees, so the up/down bumps of the 3D snowflake show
        const glm::vec3 eye = c + glm::vec3(0.0f, h * 0.866f, h * 0.5f);
        frame_.view = glm::lookAt(eye, c, glm::vec3(0.0f, 0.0f, -1.0f));
        frame_.proj = glm::perspective(fovY, aspect, h * 0.05f, h * 2.0f);
        frame_.eye = glm::vec4(eye, 1.0f);
        frame_.light = glm::vec4(c + glm::vec3(0.0f, h, 0.0f), 1.0f);
        frame_.params = {1e9f, 2e9f, time_, flash_};
    }
}

// ---------------------------------------------------------------- lights

// The tube is dark: what you see is lit by the craft (headlight + engine),
// the missiles and the explosions. All of them also glow in the fog.
void Game::updateLights() {
    int n = 0;
    auto add = [&](glm::vec3 p, float reach, glm::vec3 c, float strength) {
        if (n < FrameData::kMaxLights) frame_.lights[n++] = {glm::vec4(p, reach), glm::vec4(c, strength)};
    };

    glm::vec3 craft, forward;
    if (state_ == State::Flying) {
        const PathFrame f = path_.frame(s_);
        craft = f.pos + radial(f, roll_) * (settings_.tubeRadius * kOrbit);
        const glm::vec3 ahead = path_.frame(s_ + 260.0f).pos;  // aim down the tube
        forward = glm::normalize(ahead - craft);
    } else {
        const float t = leaveT_;
        const glm::vec3 Y(0.0f, 1.0f, 0.0f);
        craft = leaveP_ + leaveT0_ * (leaveSpeed_ * t) + Y * (320.0f * t * t);
        forward = glm::normalize(leaveT0_ * leaveSpeed_ + Y * (640.0f * t));
    }
    const bool top = view_ == ViewMode::Top;
    const float boost = std::clamp((speed_ - kCruise) / kBoost, 0.0f, 1.0f);
    frame_.spotPos = glm::vec4(craft + forward * 20.0f, std::cos(glm::radians(24.0f)));
    frame_.spotDir = glm::vec4(forward, top ? 0.0f : 1.0f);

    add(craft - forward * 26.0f, 230.0f + 120.0f * boost, {0.35f, 0.85f, 1.0f}, 1.1f + 0.8f * boost);  // engine
    for (const auto& f : flashes_) {
        const float k = f.life / f.maxLife;
        add(f.pos, 520.0f, f.color, 3.2f * k * k);
    }
    for (const auto& m : missiles_) add(orbitPos(m.s, m.angle), 170.0f, {1.0f, 0.72f, 0.32f}, 1.3f);

    frame_.space.z = float(n);
    frame_.space.w = state_ == State::Flying ? (top ? 0.0f : 0.00085f) : 0.00085f * (1.0f - smooth(0.5f, 3.0f, leaveT_));
}

// ---------------------------------------------------------------- instances

void Game::pushCraft(const glm::mat4& base, float trail) {
    for (const Part& p : kCraft) {
        glm::mat4 m = glm::translate(base, p.t);
        m = glm::rotate(m, p.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        push(glm::scale(m, p.s), p.c);
    }
    for (int k = 1; k <= 6 && trail > 0.0f; ++k) {
        const float fade = 1.0f - float(k) / 7.0f;
        const glm::mat4 m = glm::translate(base, glm::vec3(0.0f, 0.0f, 19.0f + k * trail));
        push(glm::scale(m, glm::vec3(2.4f * fade + 0.3f)), glm::vec4(glm::vec3(0.35f, 0.9f, 1.0f) * fade, 1.0f));
    }
}

void Game::buildInstances() {
    instances_.clear();
    const bool top = view_ == ViewMode::Top;
    const float R = settings_.tubeRadius;

    // --- the craft ---
    if (state_ == State::Flying) {
        const PathFrame f = path_.frame(s_);
        const glm::vec3 down = radial(f, roll_);
        glm::mat4 basis(1.0f);
        basis[0] = glm::vec4(glm::normalize(glm::cross(-down, -f.tangent)), 0.0f);
        basis[1] = glm::vec4(-down, 0.0f);
        basis[2] = glm::vec4(-f.tangent, 0.0f);
        glm::mat4 base = glm::translate(glm::mat4(1.0f), f.pos + down * (R * kOrbit)) * basis;
        base = glm::rotate(base, -steer_ * 0.45f, glm::vec3(0.0f, 0.0f, 1.0f));  // bank into the roll
        base = glm::translate(base, glm::vec3(0.0f, 1.5f * std::sin(time_ * 3.0f), 0.0f));
        if (top) base = glm::scale(base, glm::vec3(path_.extent() / 600.0f));
        const float boost = std::clamp((speed_ - kCruise) / kBoost, -0.5f, 1.0f);
        pushCraft(base, top ? 0.0f : 9.0f + 6.0f * boost);
    } else {
        const float t = leaveT_;
        const glm::vec3 Y(0.0f, 1.0f, 0.0f);
        const glm::vec3 craft = leaveP_ + leaveT0_ * (leaveSpeed_ * t) + Y * (320.0f * t * t);
        const glm::vec3 dir = glm::normalize(leaveT0_ * leaveSpeed_ + Y * (640.0f * t));
        const glm::vec3 up = glm::normalize(glm::cross(leaveSide_, dir));
        glm::mat4 basis(1.0f);
        basis[0] = glm::vec4(glm::normalize(glm::cross(up, -dir)), 0.0f);
        basis[1] = glm::vec4(up, 0.0f);
        basis[2] = glm::vec4(-dir, 0.0f);
        glm::mat4 base = glm::translate(glm::mat4(1.0f), craft) * basis;
        base = glm::rotate(base, leaveRoll_ * (1.0f - smooth(0.0f, 1.2f, t)), glm::vec3(0.0f, 0.0f, 1.0f));
        pushCraft(base, 14.0f + 10.0f * std::min(t, 3.0f));
    }

    // --- mines: a core with three spinning blades ---
    const int w = int(unitS_.size());
    const int u0 = unitAt(s_);
    const int from = top ? 0 : u0 - 1, to = top ? w - 1 : u0 + 4;
    for (int u = from; u <= to; ++u) {
        Mine m;
        if (!mineAt(u, m)) continue;
        const float ahead = path_.delta(m.s, s_);
        if (!top && state_ == State::Flying && (ahead < -300.0f || ahead > 3400.0f)) continue;
        const glm::vec3 p = orbitPos(m.s, m.angle);
        if (top) {
            push(glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(path_.extent() / 110.0f)), glm::vec4(m.color, 0.8f));
            continue;
        }
        const glm::mat4 base = glm::translate(glm::mat4(1.0f), p);
        push(glm::scale(base, glm::vec3(kMineRadius * 0.62f)), glm::vec4(m.color * 0.85f, 0.15f));
        const float a = m.angle * 3.0f;
        const glm::vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (int k = 0; k < 3; ++k) {
            glm::mat4 r = glm::rotate(base, a + k * 2.1f, axes[(k + 1) % 3]);
            r = glm::rotate(r, a * 0.7f, axes[k]);
            push(glm::scale(r, glm::vec3(kMineRadius * 1.35f, 1.6f, 1.6f)), glm::vec4(m.color, 0.9f));
        }
    }

    // --- missiles ---
    for (const auto& m : missiles_) {
        const glm::vec3 p = orbitPos(m.s, m.angle);
        push(glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(top ? path_.extent() / 220.0f : kMissileRadius)),
             glm::vec4(1.0f, 0.85f, 0.35f, 1.0f));
        if (!top) {
            const glm::vec3 q = orbitPos(m.s - 14.0f, m.angle);
            push(glm::scale(glm::translate(glm::mat4(1.0f), q), glm::vec3(3.5f)), glm::vec4(1.0f, 0.5f, 0.2f, 1.0f));
        }
    }

    // --- sparks ---
    if (!top)
        for (const auto& p : particles_) {
            const float k = p.life / p.maxLife;
            push(glm::scale(glm::translate(glm::mat4(1.0f), p.pos), glm::vec3(1.0f + 4.0f * k)),
                 glm::vec4(glm::mix(glm::vec3(1.0f, 0.95f, 0.8f), p.color, 1.0f - k) * (0.4f + 0.6f * k), 1.0f));
        }
}

}  // namespace ff
