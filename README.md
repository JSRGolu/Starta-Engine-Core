# Starta Engine Core

Starta is a reusable C++20 engine for desktop 3D projects. Copy this directory into your project, link a CMake target, and supply a scene and a `main()`. Your project owns its game rules, assets and executable. Starta supplies the scene lifecycle, physics, procedural terrain, cameras, PBR materials and textures, cascaded shadows, reflections, linear HDR post-processing, and a high-DPI windowed runtime with a native-resolution HUD.

| Link this target | When to use it |
| --- | --- |
| **StartaEngineLib** | For a windowed application. Includes StartaCore, SFML input, the OpenGL 3.3 Core renderer and a HUD. |
| **StartaCore** | For a simulation, generation tool or headless test. Call `Scene::tick` yourself to advance time and supply input. |

## Start a new project

Arrange your files as follows. Keep your own source alongside the copied engine directory so you can replace the engine independently.

```text
MyProject/
├── CMakeLists.txt
├── main.cpp
└── Starta Engine Core/
    ├── CMakeLists.txt
    ├── include/
    ├── src/
    ├── tests/
    ├── docs/
    ├── README.md
    └── LICENSE
```

### 1. Install the build prerequisites

Use CMake **3.24 or newer**, a C++20 compiler, and a build tool. The default configuration locates OpenGL, threads and SFML 2.6 window/system development files. If CMake cannot find SFML, it downloads the checksum-pinned SFML 2.6.2 source archive. This build uses SFML for windowing and input. Audio is a project-level choice. Running a window requires a graphical session and a desktop OpenGL 3.3 Core driver.

- **macOS:** Install Apple Command Line Tools with `xcode-select --install`, then install CMake and put its command-line tools on your PATH. The build uses the macOS SDK for OpenGL and native mouse input.
- **Windows:** Install Visual Studio 2022 with Desktop development with C++, a Windows SDK and CMake. Match your SFML package architecture to your compiler target. With shared SFML, put its runtime DLLs next to your executable or on PATH.
- **Ubuntu/Debian:** For an X11 source build, install `build-essential cmake libgl1-mesa-dev libx11-dev libxrandr-dev libxcursor-dev libudev-dev`. Check `cmake --version` against the minimum above.

For an offline configure with SFML 2.6.2 already extracted, append `-DFETCHCONTENT_SOURCE_DIR_SFML=/absolute/path/to/SFML-2.6.2` to your first CMake configure command.

### 2. Create the application's CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.24)
project(MyProject LANGUAGES CXX)

add_subdirectory("Starta Engine Core" starta)
add_executable(MyProject main.cpp)
target_link_libraries(MyProject PRIVATE StartaEngineLib)
```

The library target supplies its public include directories, C++20 requirement and link dependencies. Engine tests default to off when the engine is included as a subdirectory.

### 3. Create main.cpp

This scene drops a rotating metallic cube onto a stone floor. The sun casts its shadow, the camera follows the cube, MSAA 4× and neutral HDR tone mapping are active, and the HUD displays the scene name at native resolution.

```cpp
#include "game/GameHost.hpp"
#include "mesh/PrimitiveFactory.hpp"
#include <string_view>

class Spin final : public starta::Behavior {
    void onUpdate(double dt) override {
        entity().transform.rotation.y += dt;
    }
};

class Workshop final : public starta::Scene {
    void build() override {
        using namespace starta;
        auto& floor = spawn("Floor", {0, -0.5, 0});
        floor.transform.scale = {7, 0.5, 7};
        floor.mesh = MeshComponent{PrimitiveFactory::createCube()};
        floor.mesh->material = MaterialAsset::stone({0.58, 0.66, 0.58});
        floor.collider = ColliderComponent{Shape::Box, floor.transform.scale};

        auto& cube = spawn("Cube", {0, 3, 0});
        cube.mesh = MeshComponent{PrimitiveFactory::createCube()};
        cube.mesh->material = MaterialAsset::metal({0.92, 0.68, 0.34}, 0.22f);
        cube.collider = ColliderComponent{Shape::Box, {1, 1, 1}};
        cube.body.emplace();
        cube.attach<Spin>();

        lighting.sunDirection = {-1, 1, 0.3};
        lighting.post.bloom = true;
        cameraTarget = cube.id;
        rig.mode = CameraMode::ThirdPerson;
        rig.follow(cube.transform.position, 0);
    }

    void drawHud(starta::HudCanvas& hud) const override {
        hud.text(24, 24, "WORKSHOP", 2);
    }
};

int main(int argc, char** argv) {
    starta::SceneManager scenes;
    scenes.add("Workshop", [] { return std::make_unique<Workshop>(); });
    starta::GraphicsSettings graphics;
    graphics.antialiasing = starta::Antialiasing::Msaa4;
    bool smoke = argc == 2 && std::string_view(argv[1]) == "--smoke-test";
    return starta::GameHost{graphics}.run(scenes, smoke);
}
```

### 4. Build and launch

From **MyProject**, using a single-configuration generator on macOS or Linux:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target MyProject --parallel
./build/MyProject
```

With Visual Studio on Windows:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --target MyProject --config Release --parallel
.\build\Release\MyProject.exe
```

Press **R** to recreate the scene. Register more factories with `scenes.add(...)` and the host can switch among the first nine using number keys. With `graphics.debugOverlay = true`, press **F3** for live CPU/GPU timings, **Shift+F3** to cycle render scale (`100/85/75/50%`), and **F4** to cycle anti-aliasing (`OFF/MSAA 2X/MSAA 4X/FXAA`). Run the example with `--smoke-test` for a 90-frame graphical check that exercises scales, AA modes, and scene reloads, then exits automatically.

**CLion:** Open the outer MyProject directory, select a CMake toolchain and profile, reload the project, and run the MyProject target. **VS Code:** Open the same outer directory, install C/C++ and CMake Tools, select your compiler kit, configure, build and select MyProject as the launch target.

## Engine API

| Task | Entry point and behavior |
| --- | --- |
| Create a scene | Override `Scene::build()`. Use `spawn(name, position)` to create entities, `find(id)` for `O(1)` lookups, and `child.setParent(parent.id)` / `clearParent()` to build dirty-flagged parent-child transform hierarchies (destroying a parent cascade-destroys its subtree). [Scene](include/scene/Scene.hpp) · [Entity](include/scene/Entity.hpp) |
| Add behavior & animate | Use `entity.attach<T>()` (multiple behaviors per entity are supported; query with `getBehavior<T>()`). Implement `onStart()`, `onUpdate(dt)`, and `onFixedUpdate(dt)`. For procedural spin/bob/sway or eased keyframe clips on hierarchies, attach `Animator`. [Behavior](include/scene/Behavior.hpp) · [Animator](include/scene/Animator.hpp) |
| Draw a mesh or scatter | Assign a shared mesh from `PrimitiveFactory` or your own mesh asset to `MeshComponent` (with optional `lods`, `maxDrawDistance`, `shadowMaxDistance`, `doubleSided`, tint, emission, and shadow casting). Identical `(mesh, material)` entities auto-instance automatically; for 10,000+ static props, attach an `InstancedMeshComponent`. [Mesh component](include/scene/MeshComponent.hpp) · [Instanced mesh](include/scene/InstancedMeshComponent.hpp) |
| Simulate contact | Attach a box, sphere or upright capsule collider. A collider by itself is static. Add a body for dynamic motion or set `isTrigger` for overlap events. Set collider dimensions explicitly in world units. Use `onCollisionEnter` and `onTriggerEnter` for contact callbacks. [Collider](include/scene/ColliderComponent.hpp) |
| Aim or pick | Call `rig.screenToWorldRay(x, y, width, height)` (or pass a `FrameSize`) with top-left window coordinates, then `physics.raycast(scene, ray, maxDistance)`. Rendering and picking share one `Projection`, so picking stays accurate at any render scale or DPI. A terrain hit has a point and normal with a null entity pointer. [Projection](include/render/Projection.hpp) · [Physics engine](include/physics/PhysicsEngine.hpp) |
| Move a character | Read `scene.input` in your behavior. Forward jump presses to `CharacterMotor::requestJump()` and call `step` in fixed updates. Use `cameraTarget` and choose first-person, third-person or top-down mode for the rig. [Character motor](include/game/CharacterMotor.hpp) · [Camera rig](include/render/CameraRig.hpp) |
| Draw a HUD | Override `Scene::drawHud` and submit window-space text, rectangles, bars or a crosshair. The HUD always rasterizes at native drawable resolution even when the 3D scene uses a lower render scale. [HUD canvas](include/game/HudCanvas.hpp) |
| Configure graphics | Pass a `GraphicsSettings` struct to `GameHost(settings)` to set window size, windowed/fullscreen mode, high-DPI opt-in, scene render scale (`1.0`, `0.85`, `0.75`, `0.5`, or `AutomaticScale`), anti-aliasing (`Off`, `Msaa2`, `Msaa4`, `Fxaa`), VSync or frame cap, optional GPU-timed `dynamicResolution`, and the F3/F4 debug overlay. [Graphics settings](include/render/GraphicsSettings.hpp) · [Game host](include/game/GameHost.hpp) |
| Author materials | Attach a shared `MaterialAsset` to `MeshComponent::material` for base color, roughness, metallic response, emission, built-in seed-driven procedural textures (`Stone`, `DirtRoad`, `Grass`, `CliffRock`, `Brick`, `Metal`, `Checker`), custom `TextureImage` payloads, world-space triplanar projection, or opt-in planar water reflections. [Material asset](include/render/MaterialAsset.hpp) · [Texture cache](include/render/TextureCache.hpp) |

### Presentation, anti-aliasing and post-processing

`GameHost` separates **window units** (input and HUD layout), **drawable pixels** (physical framebuffer pixels, including macOS high-DPI opt-in via [WindowSurface](include/game/WindowSurface.hpp)), and **scene pixels** (drawable pixels multiplied by `renderScale`). [FrameSize](include/render/FrameSize.hpp) computes all three each frame and derives the projection aspect ratio from the drawable size so clicks remain pixel-accurate at every render scale.

`GameHost` renders the world in linear HDR (`RGBA16F`) into an owned [RenderTarget](include/render/RenderTarget.hpp) with optional hardware **2× or 4× MSAA** (clamped to `GL_MAX_SAMPLES` and resolved before presentation). [PresentPass](include/render/PresentPass.hpp) then runs optional half-resolution depth **SSAO**, optional half-resolution **bloom**, manual **exposure**, **tone mapping** (`Neutral` Khronos PBR Neutral, `Aces`, or `None`), optional color grading, single-point sRGB display encoding, optional **FXAA**, and upscaling to drawable size—followed by the native-resolution HUD.

`GraphicsSettings` enforces one frame-pacing mode at a time (`vsync` on, or `frameCap` when VSync is off) while keeping the 60 Hz simulation clock independent. `FixedClock::alpha()` interpolates moving physics bodies (and their attached child hierarchies) between 60 Hz ticks for smooth high-refresh motion. Optional `dynamicResolution` adjusts render scale from GPU pass timings using [DynamicScaler](include/render/DynamicScaler.hpp), and optional `depthPrePass` eliminates PBR overdraw in dense scenes. With `debugOverlay` enabled (on by default in Debug builds, off in Release), press **F3** to toggle live CPU percentiles, per-pass `GL_TIME_ELAPSED` GPU timings, draw/shadow/batch/instance/triangle/cull counters ([FrameStats](include/render/FrameStats.hpp)), **Shift+F3** to cycle render scale (`100% → 85% → 75% → 50%`), and **F4** to cycle anti-aliasing (`OFF → MSAA 2X → MSAA 4X → FXAA`).

### Rendering performance and scene hierarchy

- **Culling & LOD:** [Frustum](include/render/Frustum.hpp) extracts exact 6-plane camera frustums from `Projection` and culls terrain chunks (AABB), regular entities (tight mesh bounding spheres), and 64-instance `InstancedMeshComponent` clusters across main, planar-reflection, and local-probe passes. `GL_CULL_FACE` (`GL_BACK`, `GL_CCW`) culls back faces by default (respecting `doubleSided` and negative-scale winding flips), and `MeshComponent` supports distance culling and ascending distance `lods`.
- **Batching, indexed meshes & UBOs:** `Renderer` performs single-pass frame extraction, automatically batches entities sharing `(mesh, material)` into GPU instanced draws (`glDrawElementsInstanced` / `glDrawArraysInstanced`) via an orphaned streaming instance VBO, welds duplicate vertices into element index buffers (`GpuMesh::uploadWelded`), uploads all per-pass camera/sun/cascade/light globals in one `std140` Uniform Buffer Object with pre-resolved uniform locations, sorts opaque batches front-to-back, and draws the sky last at `z = 1.0` (`GL_LEQUAL`) for Early-Z sky rejection.
- **Performance baselines:** See [docs/perf/baseline-A.md](docs/perf/baseline-A.md), [docs/perf/baseline-BE.md](docs/perf/baseline-BE.md), and [docs/perf/baseline-v0.3-M1.md](docs/perf/baseline-v0.3-M1.md) (Apple M4: 5,000 regular PBR entities in 7 draw calls at `3.13–3.32 ms`, 20,000 instanced forest props in 9 draw calls at `4.19 ms`, and 200 animated 7-part hierarchical rigs in 8 draw calls at `2.75 ms`).

### Materials, textures and reflections

- **Surface shading:** `LightingShaders` evaluates Cook-Torrance GGX specular + metallic response alongside linear diffuse lighting. Existing scenes without a `MaterialAsset` keep rendering via `MeshComponent::tint` and `emission`.
- **Textures & terrain:** [TextureCache](include/render/TextureCache.hpp) uploads albedo maps as `GL_SRGB8_ALPHA8` and linear data maps as `GL_RGBA8`, generates mipmaps, enables anisotropic filtering when supported, and automatically prunes unreferenced custom `TextureImage` payloads. Streamed procedural terrain uses double-precision modulo world-space triplanar blending across grass, dirt, and steep cliff strata without changing `Vertex` or breaking mesh determinism hashes. Authored meshes can also supply an optional attribute-3 UV buffer on [GpuMesh](include/render/GpuMesh.hpp).
- **Reflections:** [SkyProbe](include/render/SkyProbe.hpp) renders a `64×64` mipmapped HDR cubemap from the procedural sky shader for roughness-filtered environment reflections (`lighting.environmentReflections`). Scenes can opt into **local reflection probes** by attaching [ReflectionProbeComponent](include/scene/ReflectionProbeComponent.hpp) (captured on demand when `dirty = true`), and **planar water reflections** by assigning `MaterialAsset::water()` (`planarReflection = true`, half-resolution reflected pass with `GL_CLIP_DISTANCE0` and configurable `lighting.planarReflectionInterval`).

### Lighting and shadows

[Before](docs/lighting/before.png) and [after](docs/lighting/after.png) show the same camera, sun direction and geometry. Mesh colors and tints are authored in sRGB; the renderer decodes them, shades in linear HDR, and encodes once for display.

Set `lighting.ambient` for upward-facing sky fill and `lighting.groundFill` for downward-facing surfaces. `horizonColor` also supplies the distant fog color, `zenithColor` sets the upper sky, and `fogDistanceScale` scales its reach. Set `lighting.sunDirection` pointing **toward** the sun. Configure `lighting.shadowResolution` (default `1024`), `lighting.shadowRange` (default `48`), and `lighting.shadowCascades` (`1` for compact top-down scenes, or `2` stabilized cascades with `shadowNearRange` for first-person scenes). Casters outside each cascade's light volume are culled automatically.

Attach [PointLightComponent](include/scene/PointLightComponent.hpp) for omnidirectional lights or `PointLightComponent::spot(...)` for directional spotlights. The renderer ranks local lights by view influence (intensity, falloff, and visibility in front of the camera) and binds the top eight active lights. Configure `lighting.post` ([PostSettings](include/render/PostSettings.hpp)) for exposure, tone mapping, bloom, SSAO, and color grading. [Scene lighting](include/scene/SceneLighting.hpp)

### Procedural worlds

Call `enableWorld(seeds, radius, budget)` from `build()` to attach a streamed world. The radius is measured in chunks and the budget controls generation work. The generator blends biomes, shapes terrain, carves caves, places structures and scatters flora. Seed routing keeps layer randomness independent. Advance time with `procedural->nextEpoch()`. For an authored level, build the environment with scene entities. [Procedural world](include/scene/ProceduralWorld.hpp) · [World streamer](include/world/ChunkStreamer.hpp)

## Build and test the engine itself

From **Starta Engine Core**, use a separate build directory. As a top-level project, it builds the two static libraries and enables the headless suites.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

| CTest suite | What it checks |
| --- | --- |
| StartaDeterminism | Seed isolation, repeatable generation, chunk seams, engine patterns and physics |
| StartaSimulation | Movement, streaming and repeated simulation stress runs |
| StartaScenes | Behavior lifecycle, multi-behavior entities, `O(1)` lookup, parent-child hierarchy (dirty-flag caching, cycle rejection, cascade destroy), `Animator`/`KeyframeTrack`, 6-plane `Frustum` culling, collision/trigger callbacks, raycasts, shared `Projection` round-trips, `FrameSize`/`GraphicsSettings` scaling, `FixedClock::alpha()` interpolation, `DynamicScaler` hysteresis, and streamed-scene disposal |

For libraries alone, configure with `-DSTARTA_BUILD_TESTS=OFF`. For a Visual Studio generator, build with `--config Release` and pass `-C Release` to CTest.

The optional GPU checks need a desktop with OpenGL support. With tests enabled, build `StartaGpuTests` explicitly and run it from the build directory. It verifies framebuffer pixels for shadows and moving lights, picking accuracy across `100/85/75/50%` scale and simulated 2× DPI, native HUD sharpness at 75% scale, 200-resize target churn, linear HDR grayscale sRGB ramp (1× and 4× MSAA), neutral tone mapping, MSAA/FXAA edge smoothing, deterministic procedural textures and PBR specular response, influence-ranked local lights and spotlights, half-resolution bloom, two-cascade flat-floor shadow stability, local reflection probes, planar water reflections, optional SSAO, frustum culling telemetry, auto-instancing & `InstancedMeshComponent`, back-face/double-sided/negative-scale culling, hierarchical child rendering, depth pre-pass parity, driver-level cleanup of all GL objects, and a 90-frame `GameHost` smoke test. macOS also provides the optional `StartaMouseTests` and `StartaWindowKeysTests` targets for native input.

## Source map

Public headers live under `include/` and their implementations under `src/`. The `scene/` and `game/` directories contain reusable scene and host APIs. The remaining modules are organized by responsibility: `render/`, `input/`, `physics/`, `player/`, `pcg/`, `mesh/`, `world/` and `core/`. The `tests/` directory contains engine verification fixtures, and `docs/` holds visual lighting references (`docs/lighting/`) and Apple M4 performance baselines (`docs/perf/`).

## License

Starta Engine Core is distributed under the [MIT License](LICENSE). Retain the copyright and license notice when redistributing the engine. SFML carries its own license.
