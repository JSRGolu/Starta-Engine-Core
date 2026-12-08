#pragma once
#include "scene/SceneManager.hpp"
namespace starta {
/// Runs registered scenes in one SFML window. Native resources remain on the calling thread.
class GameHost {
  public:
    int run(SceneManager &, bool smokeTest = false);
};
} // namespace starta
