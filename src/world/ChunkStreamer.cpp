#include "world/ChunkStreamer.hpp"
#include "pcg/Compositor.hpp"
#include <chrono>
namespace starta {
static auto distance(Coord a, Coord b) {
    return std::max(std::abs(a.x - b.x), std::abs(a.z - b.z));
}
ChunkStreamer::ChunkStreamer(WorldState &w, TemporalEngine &t, int d, int n)
    : world(w), time(t), radius(std::clamp(d, 1, 16)), budget(std::clamp(n, 1, 8)) {
    connections.push_back(time.changed.observe([this](const OnEpochChanged &) { replan = true; }));
    connections.push_back(world.regenerated.observe([this](const OnSeedsRegenerated &) {
        ++generation;
        replan = true;
        requests.clear();
    }));
}
void ChunkStreamer::plan(Coord target) {
    center = target;
    plannedVersion = world.invalidationVersion();
    replan = false;
    requests.clear();
    std::vector<Coord> distant;
    for (auto &c : world.residents()) {
        if (distance(c.coord, target) > radius + 1) {
            distant.push_back(c.coord);
        }
    }
    for (auto coord : distant) {
        world.evict(coord);
    }
    std::vector<Coord> needed;
    for (int z = -radius; z <= radius; ++z) {
        for (int x = -radius; x <= radius; ++x) {
            Coord coord{target.x + x, target.z + z};
            auto c = world.find(coord);
            if (c && c->epoch == time.epoch() && !c->dirtyMesh && !c->dirtyPhysics) {
                continue;
            }
            if (std::none_of(jobs.begin(), jobs.end(),
                             [&](auto &job) { return job.coord == coord; })) {
                needed.push_back(coord);
            }
        }
    }
    auto squared = [&](Coord c) {
        auto x = c.x - target.x, z = c.z - target.z;
        return x * x + z * z;
    };
    std::stable_sort(needed.begin(), needed.end(),
                     [&](Coord a, Coord b) { return squared(a) < squared(b); });
    for (auto c : needed) {
        requests.post([this, c] { launch(c); });
    }
}
void ChunkStreamer::launch(Coord coord) {
    const auto *existing = world.find(coord);
    auto revision = existing ? existing->revision : 0;
    auto epoch = time.epoch();
    // Reuse at most one staging product per worker, including the mesh vertex allocation.
    Product scratch = spareBuffers.empty() ? Product{} : std::move(spareBuffers.back());
    if (!spareBuffers.empty()) {
        spareBuffers.pop_back();
    }
    if (existing) {
        scratch.chunk = *existing;
    }
    auto task = std::async(std::launch::async,
                           [coord, seeds = world.router.seeds(), epoch, fresh = existing == nullptr,
                            scratch = std::move(scratch)]() mutable {
                               auto &chunk = scratch.chunk;
                               if (fresh) {
                                   Compositor::buildInto(chunk, seeds, coord, epoch);
                               } else if (chunk.epoch != epoch) {
                                   Compositor::restage(chunk, seeds, epoch);
                                   chunk.dirtyMesh = true;
                                   chunk.dirtyPhysics = true;
                               }
                               if (chunk.dirtyMesh) {
                                   ChunkMesher::buildInto(scratch.mesh, chunk, seeds);
                               }
                               return std::move(scratch);
                           });
    jobs.push_back({coord, epoch, generation, revision, std::move(task)});
}
std::size_t ChunkStreamer::update(double) {
    auto target = locate(focus.x, focus.z);
    std::size_t published = 0;
    if (replan || center != target || plannedVersion != world.invalidationVersion()) {
        plan(target);
    }
    for (auto it = jobs.begin(); it != jobs.end();) {
        if (it->work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        auto result = it->work.get();
        auto current = world.find(it->coord);
        if (it->generation == generation && it->epoch == time.epoch() &&
            distance(it->coord, target) <= radius &&
            (!current || current->revision == it->revision)) {
            world.publish(result.chunk, result.chunk.dirtyMesh ? &result.mesh : nullptr);
            ++published;
        } else {
            replan = true;
        }
        spareBuffers.push_back(std::move(result));
        it = jobs.erase(it);
    }
    if (replan || center != target || plannedVersion != world.invalidationVersion()) {
        plan(target);
    }
    requests.dispatch(budget - jobs.size());
    return published;
}
} // namespace starta
