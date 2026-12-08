#pragma once
#include "pcg/BiomeGenerator.hpp"
namespace starta {
/// Builds the biome-weighted global height lattice, including an erosion halo.
class TerrainGenerator {
    Seed seed;
    BiomeGenerator climate;
    double raw(double x, double z, const Climate &) const;

  public:
    explicit TerrainGenerator(const Seeds &);
    void generate(Chunk &) const;
};
} // namespace starta
