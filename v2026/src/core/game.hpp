// Fractal Flight 2026 - game state and simulation.
//
// Same idea as the 2016 Game Lab project: fly through a tube that follows a
// Koch snowflake, roll around the tube wall, avoid the spinning obstacles and
// shoot them. The simulation is frame-rate independent (seconds, not frames)
// and fully separated from rendering: each update() fills a FrameData block
// (camera) and a list of Instances (model matrix + colour) for the renderer.
#pragma once

#include "flight_path.hpp"
#include "meshes.hpp"

#include <cstdint>
#include <random>
#include <vector>

namespace ff {

struct Settings {
    // Each crash into a mine grows the snowflake by one fractal level (n+1).
    // The edge is 3^n segments long, so the tube's straight pieces stay the
    // same length at every level: n = 3 gives 2016's edgeLength of 30000.
    float segmentLength = 30000.0f / 27.0f;
    int startDepth = 1;
    int maxDepth = 4;              // depth 5 would need ~100 MB: too much for phones
    float tubeRadius = 120.0f;     // as in 2016 ("radiusOfSegment")
    int ringSegments = 20;
    float ringSpacing = 50.0f;
    float obstacleSpacing = 1000.0f;  // 2016: edgeLength / edgePartition
};

struct Input {
    float steer = 0.0f;     // -1 left .. 1 right (roll around the tube)
    float throttle = 0.0f;  // -1 brake .. 1 boost
    bool fire = false;
};

// Rendered as an instanced unit sphere. color.a = glow (0 lit .. 1 emissive).
struct Instance {
    glm::mat4 model;
    glm::vec4 color;
};

struct FrameData {
    glm::mat4 view;
    glm::mat4 proj;
    glm::vec4 eye;     // xyz
    glm::vec4 light;   // xyz
    glm::vec4 params;  // fogNear, fogFar, time, hitFlash
};

enum class ViewMode : int { Chase = 0, Top = 1 };

class Game {
public:
    explicit Game(std::uint32_t seed, const Settings& settings = {});

    void update(float dt, const Input& input, float aspect);
    void setView(ViewMode mode) { view_ = mode; }
    void grow();  // next fractal level (called on collision)

    [[nodiscard]] ViewMode view() const { return view_; }
    [[nodiscard]] const Settings& settings() const { return settings_; }
    [[nodiscard]] const FlightPath& path() const { return path_; }
    [[nodiscard]] const TubeMesh& tube() const { return tube_; }
    [[nodiscard]] const SphereMesh& sphere() const { return sphere_; }
    [[nodiscard]] const FrameData& frame() const { return frame_; }
    [[nodiscard]] const std::vector<Instance>& instances() const { return instances_; }

    [[nodiscard]] int score() const { return score_; }
    [[nodiscard]] int bumps() const { return bumps_; }
    [[nodiscard]] int laps() const { return laps_; }
    [[nodiscard]] float speed() const { return speed_; }
    [[nodiscard]] float distance() const { return s_; }
    [[nodiscard]] float lapProgress() const { return s_ / path_.length(); }
    [[nodiscard]] int playerRing() const { return static_cast<int>(s_ / path_.spacing()); }
    [[nodiscard]] int obstaclesAlive() const;
    [[nodiscard]] int depth() const { return depth_; }
    [[nodiscard]] int worldVersion() const { return worldVersion_; }  // changes when the tube is rebuilt

private:
    struct Obstacle { float s, angle, spin, respawn; glm::vec3 color; };
    struct Missile { float s, angle, speed, travelled; };
    struct Particle { glm::vec3 pos, vel, color; float life, maxLife; };

    void buildWorld(int depth);
    [[nodiscard]] glm::vec3 radial(const PathFrame& f, float angle) const;
    [[nodiscard]] glm::vec3 orbitPos(float s, float angle) const;
    [[nodiscard]] float chord(float a, float b) const;
    void explode(glm::vec3 at, glm::vec3 color, int count);
    void updateCamera(float aspect);
    void buildInstances();
    void push(const glm::mat4& m, glm::vec4 c) { instances_.push_back({m, c}); }

    Settings settings_;
    FlightPath path_;
    TubeMesh tube_;
    SphereMesh sphere_;
    std::mt19937 rng_;

    float s_ = 0.0f, roll_ = 0.0f, speed_ = 0.0f, steer_ = 0.0f;
    float time_ = 0.0f, cooldown_ = 0.0f, flash_ = 0.0f;
    int score_ = 0, bumps_ = 0, laps_ = 0, depth_ = 0, worldVersion_ = 0;
    ViewMode view_ = ViewMode::Chase;

    std::vector<Obstacle> obstacles_;
    std::vector<Missile> missiles_;
    std::vector<Particle> particles_;
    std::vector<Instance> instances_;
    FrameData frame_{};
};

}  // namespace ff
