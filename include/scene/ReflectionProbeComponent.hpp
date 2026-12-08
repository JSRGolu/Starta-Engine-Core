#pragma once
namespace starta {
/// Opt-in local environment cubemap captured from the entity's world position (Milestone E).
/// Set dirty = true whenever surrounding static geometry or lighting changes significantly.
struct ReflectionProbeComponent {
    float radius = 14.f;
    float intensity = 1.f;
    bool dirty = true;
};
} // namespace starta
