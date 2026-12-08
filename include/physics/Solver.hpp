#pragma once
#include "physics/RigidBody.hpp"
namespace starta {
/// Resolves one penetration with mass-weighted correction and frictional impulses.
class Solver {
  public:
    static void resolve(RigidBody &, RigidBody *other, Contact);
};
} // namespace starta
