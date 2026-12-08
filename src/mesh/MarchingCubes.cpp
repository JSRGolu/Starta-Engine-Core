#include "pcg/BiomeType.hpp"
#include "mesh/MarchingCubes.hpp"
#include "pcg/StructureGenerator.hpp"
namespace starta {
void triangle(Mesh &mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 color, Vec3 outward) {
    Vec3 n = cross(b - a, c - a);
    if (dot(n, n) < 1e-18) {
        return;
    }
    if (dot(n, outward) < 0) {
        std::swap(b, c);
        n = n * (-1);
    }
    n = unit(n);
    for (auto p : {a, b, c}) {
        mesh.push_back({float(p.x), float(p.y), float(p.z), float(n.x), float(n.y), float(n.z),
                        float(color.x), float(color.y), float(color.z)});
    }
}
Mesh MarchingCubes::extract(const Chunk &c, const Seeds &seeds) {
    Mesh result;
    extractInto(result, c, seeds);
    return result;
}
void MarchingCubes::extractInto(Mesh &mesh, const Chunk &c, const Seeds &seeds) {
    mesh.clear();
    mesh.reserve(9000);
    StructureGenerator roads(seeds);
    auto base = origin(c.coord);
    constexpr int tetra[][4] = {{0, 1, 3, 7}, {0, 1, 5, 7}, {0, 2, 3, 7},
                                {0, 2, 6, 7}, {0, 4, 5, 7}, {0, 4, 6, 7}};
    for (int z = 0; z < Cells; ++z) {
        for (int x = 0; x < Cells; ++x) {
            Climate weights{};
            for (int i = 0; i < 4; ++i) {
                for (int dz : {0, 1}) {
                    for (int dx : {0, 1}) {
                        weights[i] += .25f * c.climate[(z + dz) * Width + x + dx][i];
                    }
                }
            }
            double road =
                1 -
                smooth(.8, 2., roads.roadDistance(base.x + x * Step + 1, base.z + z * Step + 1));
            for (int y = 0; y < Levels; ++y) {
                std::array<double, 8> f;
                unsigned mask = 0;
                for (int v = 0; v < 8; ++v) {
                    f[v] = c.sample(x + (v & 1), y + ((v >> 1) & 1), z + (v >> 2));
                    if (f[v] < 0) {
                        mask |= 1u << v;
                    }
                }
                if (mask == 0 || mask == 255) {
                    continue;
                }
                std::array<Vec3, 8> p;
                for (int v = 0; v < 8; ++v) {
                    p[v] = {double((x + (v & 1)) * Step),
                            double(Bottom + (y + ((v >> 1) & 1)) * Step),
                            double((z + (v >> 2)) * Step)};
                }
                auto cut = [&](int a, int b) {
                    // Always interpolate in positive lattice-index order, including on shared
                    // faces.
                    if (a > b) {
                        std::swap(a, b);
                    }
                    return p[a] + (p[b] - p[a]) * (f[a] / (f[a] - f[b]));
                };
                auto emit = [&](Vec3 a, Vec3 b, Vec3 d, Vec3 air) {
                    Vec3 n = unit(cross(b - a, d - a));
                    if (dot(n, air) < 0) {
                        n = n * (-1);
                    }
                    double snow = smooth(12, 27, (a.y + b.y + d.y) / 3) * smooth(.3, .9, n.y);
                    Vec3 color{};
                    for (unsigned i = 0; i < weights.size(); ++i) {
                        color += biomeTypes()[i].surface(snow) * weights[i];
                    }
                    double cliff = .45 * (1 - smooth(.35, .8, n.y));
                    color = color * (1 - cliff) + Vec3{.32, .34, .32} * cliff;
                    double track = road * smooth(.5, .85, n.y);
                    color = color * (1 - track) + Vec3{.6, .49, .33} * track;
                    triangle(mesh, a, b, d, color, air);
                };
                for (auto &t : tetra) {
                    int solid[4], air[4], ns = 0, na = 0;
                    for (int v : t) {
                        if (f[v] < 0) {
                            solid[ns++] = v;
                        } else {
                            air[na++] = v;
                        }
                    }
                    if (!ns || !na) {
                        continue;
                    }
                    Vec3 outward = p[air[0]] - p[solid[0]];
                    if (ns == 2) {
                        auto a = cut(solid[0], air[0]), b = cut(solid[0], air[1]),
                             d = cut(solid[1], air[0]), e = cut(solid[1], air[1]);
                        emit(a, b, d, outward);
                        emit(b, e, d, outward);
                    } else {
                        int lone = ns == 1 ? solid[0] : air[0];
                        int *other = ns == 1 ? air : solid;
                        emit(cut(lone, other[0]), cut(lone, other[1]), cut(lone, other[2]),
                             outward);
                    }
                }
            }
        }
    }
}
} // namespace starta
