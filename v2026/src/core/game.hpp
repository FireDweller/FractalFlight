// Fractal Flight 2026 - game state and simulation.
//
// Fly through a tube that follows a Koch snowflake of level n, roll around the
// tube wall, shoot the spinning mines. Two versions:
//
//   Survive  starts at n = 5. Every crash shrinks the snowflake: n - 1.
//            A crash at n = 0 is game over: the craft breaks out into space.
//   Escape   starts at n = 5. Every mine you shoot shrinks it: n - 1.
//            A crash grows it back: n + 1 (up to 5). Shoot a mine at n = 0 and you
//            break out into space: you win.
//
// The simulation is in seconds, not frames, and knows nothing about the GPU:
// each update() fills a FrameData block (camera) and a list of Instances
// (model matrix + colour) for the renderer.
#pragma once

#include "flight_path.hpp"
#include "meshes.hpp"

#include <cstdint>
#include <random>
#include <unordered_map>
#include <vector>

namespace ff {

enum class Mode : int { Survive = 0, Escape = 1 };
enum class State : int { Flying = 0, Leaving = 1, Ended = 2 };
enum class ViewMode : int { Chase = 0, Top = 1 };

struct Settings {
    float segmentLength = 30000.0f / 27.0f;  // n = 3 gives 2016's edgeLength of 30000
    float tubeRadius = 120.0f;               // as in 2016 ("radiusOfSegment")
    int ringSegments = 20;
    float ringSpacing = 50.0f;
    float twistDegrees = 90.0f;    // 3D: bumps turn 90 degrees per level; 0 = the flat 2016 snowflake
    int startDepth = 5;            // 3072 corners; the code handles up to n = 10 (3.1 million)
    int maxDepth = 5;
    std::int64_t loopLimit = 768;  // up to this many segments the whole loop is built (n <= 4)
    int windowSegments = 160;      // above it: a window of segments around the player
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

// A light that also glows in the fog: the engine, missiles, explosions.
struct PointLight {
    glm::vec4 posRadius;       // xyz, reach
    glm::vec4 colorIntensity;  // rgb, strength
};

struct FrameData {
    static constexpr int kMaxLights = 8;
    glm::mat4 view;
    glm::mat4 proj;
    glm::vec4 eye;      // xyz
    glm::vec4 light;    // xyz: soft fill light
    glm::vec4 params;   // fogNear, fogFar, time, hitFlash
    glm::vec4 space;    // stars 0..1, state, light count, fog density
    glm::vec4 spotPos;  // the craft's headlight: xyz, cos(cone)
    glm::vec4 spotDir;  // xyz, strength
    PointLight lights[kMaxLights];
};

class Game {
public:
    Game(std::uint32_t seed, Mode mode, const Settings& settings = {});

    void update(float dt, const Input& input, float aspect);
    void setView(ViewMode mode) { view_ = mode; }
    void setDepth(int depth);  // jump to another level, keeping the place in the lap

    [[nodiscard]] Mode mode() const { return mode_; }
    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] bool escaped() const { return escaped_; }  // true: won, false: game over
    [[nodiscard]] ViewMode view() const { return view_; }
    [[nodiscard]] const Settings& settings() const { return settings_; }
    [[nodiscard]] const FlightPath& path() const { return path_; }
    [[nodiscard]] const TubeMesh& tube() const { return tube_; }
    [[nodiscard]] const SphereMesh& sphere() const { return sphere_; }
    [[nodiscard]] const FrameData& frame() const { return frame_; }
    [[nodiscard]] const std::vector<Instance>& instances() const { return instances_; }

    [[nodiscard]] int depth() const { return depth_; }
    [[nodiscard]] int worldVersion() const { return worldVersion_; }  // changes when the tube is rebuilt
    [[nodiscard]] bool wholeLoop() const { return path_.closed(); }
    [[nodiscard]] int score() const { return score_; }
    [[nodiscard]] int bumps() const { return bumps_; }
    [[nodiscard]] float time() const { return flightTime_; }
    [[nodiscard]] float speed() const { return speed_; }
    [[nodiscard]] float distance() const { return s_; }
    [[nodiscard]] double lapProgress() const;
    [[nodiscard]] int playerRing() const { return path_.sampleIndex(s_); }
    [[nodiscard]] int minesInWorld() const;

private:
    struct Mine { float s, angle; glm::vec3 color; std::int64_t id; };
    struct Missile { float s, angle, speed, travelled; };
    struct Particle { glm::vec3 pos, vel, color; float life, maxLife; };
    struct Flash { glm::vec3 pos, color; float life, maxLife; };

    // world
    void build(int depth, std::int64_t segment, float fraction);
    void makeWindow(glm::vec3 startUp);
    [[nodiscard]] KochCurve curve() const { return KochCurve(depth_, settings_.twistDegrees); }
    void shiftWindow(int segments);
    [[nodiscard]] int unitAt(float s) const;
    [[nodiscard]] std::int64_t globalSegment(int unit) const;
    [[nodiscard]] float unitLength(int unit) const;
    [[nodiscard]] bool mineAt(int unit, Mine& out) const;
    void clearMinesAround(std::int64_t segment);

    // events
    void shrinkOrGrow(int step);
    void leave(bool escaped);

    [[nodiscard]] glm::vec3 radial(const PathFrame& f, float angle) const;
    [[nodiscard]] glm::vec3 orbitPos(float s, float angle) const;
    [[nodiscard]] float chord(float a, float b) const;
    void explode(glm::vec3 at, glm::vec3 color, int count);
    void updateCamera(float aspect);
    void updateLights();
    void buildInstances();
    void pushCraft(const glm::mat4& base, float trail);
    void push(const glm::mat4& m, glm::vec4 c) { instances_.push_back({m, c}); }

    Settings settings_;
    Mode mode_;
    std::uint64_t seed_;
    std::mt19937 rng_;

    // the part of the snowflake that exists right now
    int depth_ = 0;
    std::int64_t firstSegment_ = 0;   // global number of the window's first segment
    double windowStartS_ = 0.0;       // absolute distance of the window start in this lap
    std::vector<glm::vec3> segStart_; // start point of each window segment
    std::vector<float> unitS_;        // s of each segment's midpoint (where its mine sits)
    FlightPath path_;
    TubeMesh tube_;
    SphereMesh sphere_;
    int worldVersion_ = 0;
    std::unordered_map<std::int64_t, float> cleared_;  // segment -> time its mine returns

    State state_ = State::Flying;
    bool escaped_ = false;
    float s_ = 0.0f, roll_ = 0.0f, speed_ = 0.0f, steer_ = 0.0f;
    float time_ = 0.0f, flightTime_ = 0.0f, cooldown_ = 0.0f, flash_ = 0.0f, leaveT_ = 0.0f;
    glm::vec3 leaveP_{0.0f}, leaveT0_{0.0f}, leaveSide_{0.0f};
    float leaveSpeed_ = 0.0f, leaveRoll_ = 0.0f;
    glm::vec3 lastEye_{0.0f}, lastTarget_{0.0f}, lastUp_{0.0f, 1.0f, 0.0f};
    int score_ = 0, bumps_ = 0;
    ViewMode view_ = ViewMode::Chase;

    std::vector<Missile> missiles_;
    std::vector<Particle> particles_;
    std::vector<Flash> flashes_;
    std::vector<Instance> instances_;
    FrameData frame_{};
};

}  // namespace ff
