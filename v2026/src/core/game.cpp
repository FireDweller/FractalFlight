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
constexpr float kObstacleRadius = 18.0f;
constexpr float kMissileRadius = 6.0f;
constexpr float kPlayerRadius = 16.0f;
constexpr float kRespawn = 25.0f;

const glm::vec3 kObstacleColours[] = {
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

}  // namespace

namespace {
FlightPath makePath(const Settings& st, int depth) {
    const float edge = st.segmentLength * std::pow(3.0f, float(depth));
    return FlightPath(kochSnowflake(edge, depth), st.tubeRadius * 2.0f, st.ringSpacing);
}
}  // namespace

Game::Game(std::uint32_t seed, const Settings& settings)
    : settings_(settings),
      path_(makePath(settings, settings.startDepth)),
      sphere_(SphereMesh::build(18, 12)),
      rng_(seed),
      speed_(kCruise) {
    buildWorld(settings.startDepth);
    updateCamera(1.0f);
    buildInstances();
}

void Game::buildWorld(int depth) {
    const float progress = depth_ > 0 ? s_ / path_.length() : 0.0f;
    depth_ = depth;
    path_ = makePath(settings_, depth);
    tube_ = TubeMesh::build(path_, settings_.tubeRadius, settings_.ringSegments);
    s_ = path_.wrap(progress * path_.length());  // same place in the lap
    ++worldVersion_;

    // the old world's missiles and sparks have no place in the new one
    missiles_.clear();
    particles_.clear();

    std::uniform_real_distribution<float> angle(0.0f, 2.0f * kPi);
    std::uniform_real_distribution<float> spin(0.4f, 1.3f);  // 2016: 0.4 .. 1.3 per frame
    std::uniform_int_distribution<int> colour(0, 3);
    std::bernoulli_distribution flip(0.5);
    obstacles_.clear();
    for (float s = settings_.obstacleSpacing; s < path_.length() - 400.0f; s += settings_.obstacleSpacing) {
        const float ahead = path_.delta(s, s_);
        if (ahead > -200.0f && ahead < 1500.0f) continue;  // a moment of calm after growing
        const float sp = spin(rng_) * (flip(rng_) ? -1.0f : 1.0f);
        obstacles_.push_back({s, angle(rng_), sp, 0.0f, kObstacleColours[colour(rng_)]});
    }
}

void Game::grow() {
    if (depth_ < settings_.maxDepth) buildWorld(depth_ + 1);
}

int Game::obstaclesAlive() const {
    return int(std::count_if(obstacles_.begin(), obstacles_.end(), [](const Obstacle& o) { return o.respawn <= 0.0f; }));
}

glm::vec3 Game::radial(const PathFrame& f, float angle) const {
    // angle 0 = floor of the tube, as the player started in 2016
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
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        glm::vec3 v(u(rng_), u(rng_), u(rng_));
        if (glm::length(v) < 1e-3f) v = {0.0f, 1.0f, 0.0f};
        const float life = 0.45f + 0.35f * std::abs(u(rng_));
        particles_.push_back({at, glm::normalize(v) * (160.0f + 140.0f * std::abs(u(rng_))), colour, life, life});
    }
}

void Game::update(float dt, const Input& input, float aspect) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    time_ += dt;

    // --- player ---
    steer_ += (std::clamp(input.steer, -1.0f, 1.0f) - steer_) * std::min(1.0f, dt * 10.0f);
    roll_ = std::remainder(roll_ + steer_ * kRollSpeed * dt, 2.0f * kPi);

    const float throttle = std::clamp(input.throttle, -1.0f, 1.0f);
    const float target = kCruise + (throttle > 0.0f ? throttle * kBoost : throttle * kBrake);
    speed_ += (target - speed_) * std::min(1.0f, dt * 2.5f);

    const float sPrev = s_;
    if (s_ + speed_ * dt >= path_.length()) ++laps_;
    s_ = path_.wrap(s_ + speed_ * dt);

    // --- obstacles: spin around the tube axis, collide with the player ---
    bool crashed = false;
    for (auto& o : obstacles_) {
        o.angle = std::remainder(o.angle + o.spin * dt, 2.0f * kPi);
        if (o.respawn > 0.0f) { o.respawn -= dt; continue; }
        const float ahead = path_.delta(o.s, sPrev);
        if (ahead > -kPlayerRadius && ahead < speed_ * dt + kPlayerRadius &&
            chord(o.angle, roll_) < kObstacleRadius + kPlayerRadius) {
            ++bumps_;
            o.respawn = kRespawn;
            flash_ = 1.0f;
            speed_ *= 0.45f;
            crashed = true;
        }
    }
    if (crashed) {
        grow();  // the snowflake grows one fractal level on every collision
        explode(path_.frame(s_).pos + radial(path_.frame(s_), roll_) * (settings_.tubeRadius * kOrbit),
                glm::vec3(1.0f, 0.35f, 0.3f), 30);
    }

    // --- missiles: follow the tube (2016: straight line until the wall) ---
    cooldown_ -= dt;
    if (input.fire && cooldown_ <= 0.0f) {
        missiles_.push_back({path_.wrap(s_ + 20.0f), roll_, speed_ + kMissileSpeed, 0.0f});
        cooldown_ = kFireDelay;
    }
    for (auto& m : missiles_) {
        const float step = m.speed * dt;
        for (auto& o : obstacles_) {
            if (o.respawn > 0.0f) continue;
            const float ahead = path_.delta(o.s, m.s);
            if (ahead > -kObstacleRadius && ahead < step + kObstacleRadius &&
                chord(o.angle, m.angle) < kObstacleRadius + kMissileRadius) {
                ++score_;
                o.respawn = kRespawn;
                m.travelled = kMissileRange;
                explode(orbitPos(o.s, o.angle), o.color, 34);
                break;
            }
        }
        m.s = path_.wrap(m.s + step);
        m.travelled += step;
    }
    std::erase_if(missiles_, [](const Missile& m) { return m.travelled >= kMissileRange; });

    // --- particles ---
    for (auto& p : particles_) {
        p.pos += p.vel * dt;
        p.vel *= std::exp(-2.5f * dt);
        p.life -= dt;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.life <= 0.0f; });

    flash_ = std::max(0.0f, flash_ - dt * 2.0f);
    updateCamera(aspect);
    buildInstances();
}

void Game::updateCamera(float aspect) {
    aspect = std::max(aspect, 0.1f);
    const float R = settings_.tubeRadius;
    // keep at least a 60 degree horizontal view on portrait phones
    const float fovY = aspect >= 1.0f ? glm::radians(60.0f)
                                      : std::min(glm::radians(100.0f), 2.0f * std::atan(std::tan(glm::radians(30.0f)) / aspect));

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
    } else {
        // 2016 "View 2": straight down onto the whole snowflake
        const float half = std::min(fovY * 0.5f, std::atan(std::tan(fovY * 0.5f) * aspect));
        const float h = path_.extent() * 1.08f / std::tan(half);
        const glm::vec3 c = path_.centre();
        const glm::vec3 eye = c + glm::vec3(0.0f, h, 0.0f);
        frame_.view = glm::lookAt(eye, c, glm::vec3(0.0f, 0.0f, -1.0f));
        frame_.proj = glm::perspective(fovY, aspect, h * 0.05f, h * 2.0f);
        frame_.eye = glm::vec4(eye, 1.0f);
        frame_.light = glm::vec4(c + glm::vec3(0.0f, h, 0.0f), 1.0f);
        frame_.params = {1e9f, 2e9f, time_, flash_};
    }
}

void Game::buildInstances() {
    instances_.clear();
    const bool top = view_ == ViewMode::Top;
    const float R = settings_.tubeRadius;

    // --- player craft ---
    {
        const PathFrame f = path_.frame(s_);
        const glm::vec3 down = radial(f, roll_);
        glm::mat4 basis(1.0f);
        basis[0] = glm::vec4(glm::normalize(glm::cross(-down, -f.tangent)), 0.0f);
        basis[1] = glm::vec4(-down, 0.0f);
        basis[2] = glm::vec4(-f.tangent, 0.0f);
        glm::mat4 base = glm::translate(glm::mat4(1.0f), f.pos + down * (R * kOrbit)) * basis;
        base = glm::rotate(base, -steer_ * 0.45f, glm::vec3(0.0f, 0.0f, 1.0f));  // bank into the roll
        base = glm::translate(base, glm::vec3(0.0f, 1.5f * std::sin(time_ * 3.0f), 0.0f));
        if (top) base = glm::scale(base, glm::vec3(28.0f));

        for (const Part& p : kCraft) {
            glm::mat4 m = glm::translate(base, p.t);
            m = glm::rotate(m, p.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            push(glm::scale(m, p.s), p.c);
        }
        if (!top) {
            const float boost = std::clamp((speed_ - kCruise) / kBoost, -0.5f, 1.0f);
            for (int k = 1; k <= 6; ++k) {
                const float fade = 1.0f - float(k) / 7.0f;
                const glm::mat4 m = glm::translate(base, glm::vec3(0.0f, 0.0f, 19.0f + k * (9.0f + 6.0f * boost)));
                push(glm::scale(m, glm::vec3(2.4f * fade + 0.3f)),
                     glm::vec4(glm::vec3(0.35f, 0.9f, 1.0f) * fade, 1.0f));
            }
        }
    }

    // --- obstacles: a core with three spinning blades ---
    for (const auto& o : obstacles_) {
        if (o.respawn > 0.0f) continue;
        const float ahead = path_.delta(o.s, s_);
        if (!top && (ahead < -300.0f || ahead > 3400.0f)) continue;
        const glm::vec3 p = orbitPos(o.s, o.angle);
        if (top) {
            push(glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(160.0f)), glm::vec4(o.color, 0.8f));
            continue;
        }
        const glm::mat4 base = glm::translate(glm::mat4(1.0f), p);
        push(glm::scale(base, glm::vec3(kObstacleRadius * 0.62f)), glm::vec4(o.color * 0.85f, 0.15f));
        const float a = time_ * o.spin * 3.0f;
        const glm::vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (int k = 0; k < 3; ++k) {
            glm::mat4 m = glm::rotate(base, a + k * 2.1f, axes[(k + 1) % 3]);
            m = glm::rotate(m, a * 0.7f, axes[k]);
            push(glm::scale(m, glm::vec3(kObstacleRadius * 1.35f, 1.6f, 1.6f)), glm::vec4(o.color, 0.9f));
        }
    }

    // --- missiles ---
    for (const auto& m : missiles_) {
        const glm::vec3 p = orbitPos(m.s, m.angle);
        push(glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(top ? 80.0f : kMissileRadius)),
             glm::vec4(1.0f, 0.85f, 0.35f, 1.0f));
        if (!top) {
            const glm::vec3 q = orbitPos(m.s - 14.0f, m.angle);
            push(glm::scale(glm::translate(glm::mat4(1.0f), q), glm::vec3(3.5f)), glm::vec4(1.0f, 0.5f, 0.2f, 1.0f));
        }
    }

    // --- particles ---
    if (!top)
        for (const auto& p : particles_) {
            const float k = p.life / p.maxLife;
            push(glm::scale(glm::translate(glm::mat4(1.0f), p.pos), glm::vec3(1.0f + 4.0f * k)),
                 glm::vec4(glm::mix(glm::vec3(1.0f, 0.95f, 0.8f), p.color, 1.0f - k) * (0.4f + 0.6f * k), 1.0f));
        }
}

}  // namespace ff
