// Fractal Flight 2026 - WebAssembly interface.
//
// A thin C API over ff::Game. The browser page (web/index.html) reads the
// mesh and per-frame data straight out of wasm memory and draws it with WebGL2.
#include "core/game.hpp"

#include <memory>

#define FF_EXPORT(name) extern "C" __attribute__((export_name(#name)))

namespace {
std::unique_ptr<ff::Game> game;
}

FF_EXPORT(ff_init) void ff_init(unsigned seed) { game = std::make_unique<ff::Game>(seed); }

FF_EXPORT(ff_update) void ff_update(float dt, float steer, float throttle, int fire, float aspect) {
    game->update(dt, {steer, throttle, fire != 0}, aspect);
}

FF_EXPORT(ff_set_view) void ff_set_view(int mode) { game->setView(static_cast<ff::ViewMode>(mode)); }

// meshes
FF_EXPORT(ff_tube_vertices) const float* ff_tube_vertices() { return game->tube().vertices.data(); }
FF_EXPORT(ff_tube_vertex_floats) int ff_tube_vertex_floats() { return int(game->tube().vertices.size()); }
FF_EXPORT(ff_tube_triangles) const unsigned* ff_tube_triangles() { return game->tube().triangles.data(); }
FF_EXPORT(ff_tube_lines) const unsigned* ff_tube_lines() { return game->tube().lines.data(); }
FF_EXPORT(ff_tube_rings) int ff_tube_rings() { return game->tube().rings; }
FF_EXPORT(ff_tube_segments) int ff_tube_segments() { return game->tube().segments; }
FF_EXPORT(ff_sphere_vertices) const float* ff_sphere_vertices() { return game->sphere().vertices.data(); }
FF_EXPORT(ff_sphere_vertex_floats) int ff_sphere_vertex_floats() { return int(game->sphere().vertices.size()); }
FF_EXPORT(ff_sphere_indices) const unsigned* ff_sphere_indices() { return game->sphere().indices.data(); }
FF_EXPORT(ff_sphere_index_count) int ff_sphere_index_count() { return int(game->sphere().indices.size()); }

// per frame
FF_EXPORT(ff_frame) const float* ff_frame() { return &game->frame().view[0][0]; }
FF_EXPORT(ff_instances) const float* ff_instances() { return &game->instances().front().model[0][0]; }
FF_EXPORT(ff_instance_count) int ff_instance_count() { return int(game->instances().size()); }
FF_EXPORT(ff_player_ring) int ff_player_ring() { return game->playerRing(); }

// HUD
FF_EXPORT(ff_score) int ff_score() { return game->score(); }
FF_EXPORT(ff_bumps) int ff_bumps() { return game->bumps(); }
FF_EXPORT(ff_laps) int ff_laps() { return game->laps(); }
FF_EXPORT(ff_speed) float ff_speed() { return game->speed(); }
FF_EXPORT(ff_depth) int ff_depth() { return game->depth(); }
FF_EXPORT(ff_world_version) int ff_world_version() { return game->worldVersion(); }
FF_EXPORT(ff_grow) void ff_grow() { game->grow(); }
FF_EXPORT(ff_progress) float ff_progress() { return game->lapProgress(); }
