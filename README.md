# Starta Engine Core

Starta is a reusable C++20 engine for desktop 3D projects. Copy this directory into your project, link a CMake target, and supply a scene and a `main()`. Your project owns its game rules, assets and executable. Starta supplies the scene lifecycle, physics, procedural terrain, cameras, lighting and windowed runtime.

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

This scene drops a rotating cube onto a floor. The sun casts its shadow, the camera follows the cube, and the HUD displays the scene name.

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
        floor.mesh = MeshComponent{PrimitiveFactory::createCube(), {0.34, 0.47, 0.40}};
        floor.collider = ColliderComponent{Shape::Box, floor.transform.scale};

        auto& cube = spawn("Cube", {0, 3, 0});
        cube.mesh = MeshComponent{PrimitiveFactory::createCube(), {0.90, 0.61, 0.23}};
        cube.collider = ColliderComponent{Shape::Box, {1, 1, 1}};
        cube.body.emplace();
        cube.attach<Spin>();

        lighting.sunDirection = {-1, 1, 0.3};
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
    bool smoke = argc == 2 && std::string_view(argv[1]) == "--smoke-test";
    return starta::GameHost{}.run(scenes, smoke);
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

Press **R** to recreate the scene. Register more factories with `scenes.add(...)` and the host can switch among the first nine using number keys. Run the example with `--smoke-test` for a 90-frame graphical check that reloads scenes and exits automatically.

**CLion:** Open the outer MyProject directory, select a CMake toolchain and profile, reload the project, and run the MyProject target. **VS Code:** Open the same outer directory, install C/C++ and CMake Tools, select your compiler kit, configure, build and select MyProject as the launch target.

## Engine API

| Task | Entry point and behavior |
| --- | --- |
| Create a scene | Override `Scene::build()`. Use `spawn(name, position)` to create entities. To reset game state, let `SceneManager` construct a fresh scene from its factory. [Scene](include/scene/Scene.hpp) |
| Add behavior | Use `entity.attach<T>()`. Implement `onStart()` once, `onUpdate(dt)` for frame input or animation, and `onFixedUpdate(dt)` for 60 Hz simulation. Use entity IDs and `scene.find(id)` for references that may outlive an entity. IDs belong to one scene. [Behavior](include/scene/Behavior.hpp) |
| Draw a mesh | Assign a shared mesh from `PrimitiveFactory` or your own mesh asset. Set tint, emission, visibility and shadow casting per entity. The built-in cube has half extents of one unit before scaling. [Primitive factory](include/mesh/PrimitiveFactory.hpp) |
| Simulate contact | Attach a box, sphere or upright capsule collider. A collider by itself is static. Add a body for dynamic motion or set `isTrigger` for overlap events. Set collider dimensions explicitly in world units. Use `onCollisionEnter` and `onTriggerEnter` for contact callbacks. [Collider](include/scene/ColliderComponent.hpp) |
| Aim or pick | Call `rig.screenToWorldRay(x, y, width, height)` (or pass a `FrameSize`) with top-left window coordinates, then `physics.raycast(scene, ray, maxDistance)`. Rendering and picking share one `Projection`, so picking stays accurate at any render scale or DPI. A terrain hit has a point and normal with a null entity pointer. [Projection](include/render/Projection.hpp) · [Physics engine](include/physics/PhysicsEngine.hpp) |
| Move a character | Read `scene.input` in your behavior. Forward jump presses to `CharacterMotor::requestJump()` and call `step` in fixed updates. Use `cameraTarget` and choose first-person, third-person or top-down mode for the rig. [Character motor](include/game/CharacterMotor.hpp) · [Camera rig](include/render/CameraRig.hpp) |
| Draw a HUD | Override `Scene::drawHud` and submit window-space text, rectangles, bars or a crosshair. The HUD always rasterizes at native drawable resolution even when the 3D scene uses a lower render scale. [HUD canvas](include/game/HudCanvas.hpp) |
| Configure graphics | Pass a `GraphicsSettings` struct to `GameHost(settings)` to set window size, windowed/fullscreen mode, high-DPI opt-in, scene render scale (`1.0`, `0.85`, `0.75`, `0.5`, or `AutomaticScale`), VSync or frame cap, and the F3 debug overlay. [Graphics settings](include/render/GraphicsSettings.hpp) · [Game host](include/game/GameHost.hpp) |

### Presentation and render scaling

`GameHost` separates **window units** (input and HUD layout), **drawable pixels** (physical framebuffer pixels, including macOS high-DPI opt-in via [WindowSurface](include/game/WindowSurface.hpp)), and **scene pixels** (drawable pixels multiplied by `renderScale`). [FrameSize](include/render/FrameSize.hpp) computes all three each frame and derives the projection aspect ratio from the drawable size so clicks remain pixel-accurate at every render scale.

When `renderScale` is below `1.0`, the host renders the 3D world into an owned off-screen [RenderTarget](include/render/RenderTarget.hpp), upscales it to the window framebuffer, and then draws the HUD at native drawable resolution. At `1.0` scale (with anti-aliasing off), the host draws straight into the window framebuffer with no off-screen allocation. `GraphicsSettings::AutomaticScale` picks `1.0` on 1× displays and `0.75` on high-DPI surfaces.

`GraphicsSettings` enforces one frame-pacing mode at a time (`vsync` on, or `frameCap` when VSync is off) while keeping the 60 Hz simulation clock independent. With `debugOverlay` enabled (on by default in Debug builds, off in Release), press **F3** to toggle live CPU percentiles and per-pass `GL_TIME_ELAPSED` GPU timings ([FrameStats](include/render/FrameStats.hpp)), and **Shift+F3** to cycle render scale (`100% → 85% → 75% → 50%`). See [docs/perf/baseline-A.md](docs/perf/baseline-A.md) for the recorded Apple M4 reference timings.

### Lighting

[Before](docs/lighting/before.png) and [after](docs/lighting/after.png) show the same camera, sun direction and geometry. Mesh colors and tints are authored in sRGB. The renderer decodes them, applies lighting and fog in linear space, and encodes the display color. The HUD uses its own display-space pipeline.

Set `lighting.ambient` for upward-facing sky fill and `lighting.groundFill` for downward-facing surfaces. `horizonColor` also supplies the distant fog color, `zenithColor` sets the upper sky, and `fogDistanceScale` scales its reach. These environment colors are linear RGB. The environment dims with sun elevation and intensity.

Set `lighting.sunDirection` to a world-space vector pointing **toward** the sun. Sun color, intensity and ambient skylight are scene settings. The renderer uses a camera-centered 1024 × 1024 depth map for sun shadows. The default shadow half-width is 48 world units. Tune `lighting.shadowRange` for the scale of your scene, or set `lighting.shadows = false` to skip the pass.

To create a local light inside a scene, use `spawn("Lamp", {2, 3, 1}).pointLight = starta::PointLightComponent{{1, .6, .3}, 2.f, 8.f};`. The fields are RGB color, intensity and range. Moving the entity moves the light. The renderer uses the eight nearest active point lights and computes cast shadows for the sun. [Scene lighting](include/scene/SceneLighting.hpp) · [Point light](include/scene/PointLightComponent.hpp)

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
| StartaScenes | Behavior lifecycle, collision and trigger callbacks, reset, raycasts, shared `Projection` round-trips, `FrameSize`/`GraphicsSettings` scaling, and streamed-scene disposal |

For libraries alone, configure with `-DSTARTA_BUILD_TESTS=OFF`. For a Visual Studio generator, build with `--config Release` and pass `-C Release` to CTest.

The optional GPU checks need a desktop with OpenGL support. With tests enabled, build `StartaGpuTests` explicitly and run it from the build directory. It verifies framebuffer pixels for shadows and moving lights, picking accuracy within one drawable pixel across `100/85/75/50%` scale and simulated 2× DPI, native-resolution HUD sharpness at 75% scale, 200-resize target churn, driver-level cleanup of all VAOs/VBOs/FBOs/RBOs/queries/textures/shaders/programs, and a 90-frame `GameHost` smoke test. macOS also provides the optional `StartaMouseTests` and `StartaWindowKeysTests` targets for native input.

## Source map

Public headers live under `include/` and their implementations under `src/`. The `scene/` and `game/` directories contain reusable scene and host APIs. The remaining modules are organized by responsibility: `render/`, `input/`, `physics/`, `player/`, `pcg/`, `mesh/`, `world/` and `core/`. The `tests/` directory contains engine verification fixtures.

## License

Starta Engine Core is distributed under the [MIT License](LICENSE). Retain the copyright and license notice when redistributing the engine. SFML carries its own license.
