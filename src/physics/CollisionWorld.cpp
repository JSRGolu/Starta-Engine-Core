#include "physics/CollisionWorld.hpp"
namespace starta {
CollisionWorld::CollisionWorld(WorldState &w) : world(w) {
    for (auto &c : w.residents()) {
        rebuild(c);
    }
    connections.push_back(w.loaded.observe([this](const OnChunkLoaded &e) {
        if (e.chunk.dirtyPhysics) {
            rebuild(e.chunk);
        }
    }));
    connections.push_back(
        w.unloaded.observe([this](const OnChunkUnloaded &e) { statics.erase(e.coord); }));
}
void CollisionWorld::rebuild(const ChunkData &chunk) {
    auto &boxes = statics[chunk.coord];
    boxes = chunk.structures;
    for (auto plant : chunk.plants) {
        boxes.push_back(
            {plant.base + Vec3{0, plant.height * .3, 0}, {.13, plant.height * .3, .13}});
    }
}
bool CollisionWorld::resident(Vec3 p) const {
    return world.find(locate(p.x, p.z)) != nullptr;
}
std::optional<double> CollisionWorld::field(Vec3 p) const {
    if (!std::isfinite(p.y)) return {};
    Coord coord = locate(p.x, p.z);
    auto c = world.find(coord);
    if (!c) {
        return {};
    }
    p = p - origin(coord);
    double x = p.x / Step, z = p.z / Step, y = (p.y - Bottom) / Step;
    // Sort the fractional coordinates to select the same tetrahedron as MarchingCubes.
    // Its four barycentric weights interpolate a plane whose zero set is the rendered triangle.
    const double level = std::clamp(y, 0., double(Levels));
    const int i = std::min(int(x), Cells - 1), j = std::min(int(level), Levels - 1),
              k = std::min(int(z), Cells - 1);
    const std::array<double, 3> fraction{x - i, level - j, z - k};
    std::array<int, 3> axes{0, 1, 2};
    std::sort(axes.begin(), axes.end(), [&](int a, int b) { return fraction[a] > fraction[b]; });
    const int first = 1 << axes[0], second = first | (1 << axes[1]);
    auto corner = [&](int bits) {
        return c->sample(i + (bits & 1), j + ((bits >> 1) & 1), k + ((bits >> 2) & 1));
    };
    const double high = fraction[axes[0]], middle = fraction[axes[1]], low = fraction[axes[2]];
    return (1 - high) * corner(0) + (high - middle) * corner(first) +
           (middle - low) * corner(second) + low * corner(7) + (y - level) * Step;
}
static std::optional<Contact> boxContact(Vec3 delta, Vec3 ext, double radius) {
    Vec3 offset =
        delta - Vec3{std::clamp(delta.x, -ext.x, ext.x), std::clamp(delta.y, -ext.y, ext.y),
                     std::clamp(delta.z, -ext.z, ext.z)};
    double d = length(offset);
    if (d > 0) {
        if (d >= radius) {
            return {};
        }
        return Contact{offset * (1 / d), radius - d};
    }
    Vec3 gap{ext.x - std::abs(delta.x), ext.y - std::abs(delta.y), ext.z - std::abs(delta.z)};
    if (gap.y <= gap.x && gap.y <= gap.z) {
        return Contact{{0, std::copysign(1., delta.y), 0}, gap.y + radius};
    }
    if (gap.x <= gap.z) {
        return Contact{{std::copysign(1., delta.x), 0, 0}, gap.x + radius};
    }
    return Contact{{0, 0, std::copysign(1., delta.z)}, gap.z + radius};
}
std::optional<Contact> CollisionWorld::pair(const RigidBody &a, const RigidBody &b) {
    Vec3 delta = a.position - b.position;
    if (b.shape == Shape::Box) {
        if (a.shape == Shape::Box) {
            return boxContact(delta, a.half + b.half, 0);
        }
        return boxContact(delta, b.half + Vec3{0, a.segment, 0}, a.radius);
    }
    if (a.shape == Shape::Box) {
        auto hit = pair(b, a);
        if (hit) {
            hit->normal = hit->normal * (-1);
        }
        return hit;
    }
    double span = a.segment + b.segment;
    delta.y -= std::clamp(delta.y, -span, span);
    double depth = a.radius + b.radius - length(delta);
    if (depth <= 0) {
        return {};
    }
    return Contact{unit(delta, {1, 0, 0}), depth};
}
std::optional<Contact> CollisionWorld::deepest(const RigidBody &b) const {
    std::optional<Contact> best;
    auto consider = [&](std::optional<Contact> hit) {
        if (hit && (!best || hit->depth > best->depth)) {
            best = hit;
        }
    };
    auto probe = [&](Vec3 p, double r) {
        auto f = field(p);
        if (!f || *f > r * 5 + .1) {
            return;
        }
        constexpr double e = .035;
        auto derivative = [&](Vec3 axis) {
            auto plus = field(p + axis), minus = field(p - axis);
            if (plus && minus) {
                return (*plus - *minus) / (2 * e);
            }
            return plus ? (*plus - *f) / e : minus ? (*f - *minus) / e : 0.;
        };
        Vec3 grad{derivative({e, 0, 0}), derivative({0, e, 0}), derivative({0, 0, e})};
        double depth = r - *f / std::max(.25, length(grad));
        if (depth > 0) {
            consider(Contact{unit(grad), depth});
        }
    };
    if (b.shape == Shape::Box) {
        for (int x = -1; x <= 1; ++x) {
            for (int z = -1; z <= 1; ++z) {
                for (int y = -1; y <= 1; ++y) {
                    if (x || y || z) {
                        probe(b.position + Vec3{x * b.half.x, y * b.half.y, z * b.half.z}, 0);
                    }
                }
            }
        }
    } else {
        probe(b.position, b.radius);
        if (b.segment) {
            probe(b.position + Vec3{0, b.segment, 0}, b.radius);
            probe(b.position - Vec3{0, b.segment, 0}, b.radius);
        }
    }
    Vec3 e = b.extent();
    Coord low = locate(b.position.x - e.x, b.position.z - e.z),
          high = locate(b.position.x + e.x, b.position.z + e.z);
    for (auto z = low.z; z <= high.z; ++z) {
        for (auto x = low.x; x <= high.x; ++x) {
            Coord coord{x, z};
            auto tile = statics.find(coord);
            if (tile == statics.end()) {
                continue;
            }
            auto check = [&](Box box) {
                RigidBody fixed;
                fixed.shape = Shape::Box;
                fixed.half = box.half;
                fixed.position = origin(coord) + box.center;
                if (std::abs(fixed.position.x - b.position.x) <= e.x + box.half.x &&
                    std::abs(fixed.position.z - b.position.z) <= e.z + box.half.z) {
                    consider(pair(b, fixed));
                }
            };
            for (const auto &box : tile->second) {
                check(box);
            }
        }
    }
    return best;
}
} // namespace starta
