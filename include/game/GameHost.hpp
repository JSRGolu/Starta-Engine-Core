#pragma once
#include "render/GraphicsSettings.hpp"
#include "scene/SceneManager.hpp"
namespace starta {
/// Runs registered scenes in one SFML window. Native resources remain on the calling thread.
class GameHost {
    GraphicsSettings settings;

  public:
    GameHost() = default;
    explicit GameHost(GraphicsSettings graphics) : settings(graphics) {}
    const GraphicsSettings &graphics() const { return settings; }
    int run(SceneManager &, bool smokeTest = false);
};
} // namespace starta
