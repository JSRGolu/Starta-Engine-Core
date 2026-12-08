#pragma once
#include "pcg/StructureGenerator.hpp"
namespace starta {
/// Carves continuous tunnels and reserves solid support beneath roads and masonry.
class CaveGenerator {
  public:
    static void carve(Chunk &, const Seeds &, const StructureGenerator &);
};
} // namespace starta
