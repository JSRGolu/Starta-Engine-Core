#include "pcg/CaveGenerator.hpp"
#include "pcg/Noise.hpp"
namespace starta {
void CaveGenerator::carve(Chunk &c, const Seeds &seeds, const StructureGenerator &structures) {
    auto base = origin(c.coord);
    Seed seed = SeedRouter::derive(seeds, Algorithm::Caves);
    Random local(SeedRouter::derive(seeds, Algorithm::Caves, 1, c.coord.x, c.coord.z, c.epoch > 0));
    double growth = c.epoch ? 1 + local.next() : 0, phase = double(seed % 1024) * .03;
    for (int z = 0; z < Width; ++z) {
        for (int x = 0; x < Width; ++x) {
            double lx = x * Step, lz = z * Step, wx = base.x + lx, wz = base.z + lz;
            double side = std::remainder(
                wz - 10 * std::sin(wx * .065 + phase) - 6 * std::sin(wx * .13 + phase), 36.);
            double level = 5 + 4 * std::sin(wx * .08 + phase) + 2 * std::sin(wz * .12);
            double edge = std::min({lx, lz, Side - lx, Side - lz});
            double radius = 3.3 + growth * smooth(0, 6, edge);
            double protect = 1 - smooth(1.5, 3.5, structures.roadDistance(wx, wz));
            protect = std::max(protect, 1 - smooth(4, 8, std::hypot(wx, wz)));
            for (const auto &box : c.structures) {
                double gap = std::max(std::abs(lx - box.center.x) - box.half.x,
                                      std::abs(lz - box.center.z) - box.half.z);
                protect = std::max(protect, 1 - smooth(1, 3, gap));
            }
            for (int y = 0; y <= Levels; ++y) {
                double wy = Bottom + y * Step, ground = wy - c.heights[z * Width + x];
                double tunnel = radius - std::hypot(side, (wy - level) * .92);
                if (std::abs(side) < 7 && std::abs(wy - level) < 7) {
                    tunnel += .65 * noise(seed, wx * .21, wy * .2, wz * .21);
                }
                // Positive is air: max subtracts the tunnel from solid rock. Foundations blend back
                // to solid.
                c.sample(x, y, z) = float(std::lerp(std::max(ground, tunnel), ground, protect));
            }
        }
    }
}
} // namespace starta
