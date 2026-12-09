cmake_minimum_required(VERSION 3.24)
project(StartaEngineCore VERSION 1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(APPLE)
    enable_language(OBJCXX)
endif()
find_package(Threads REQUIRED)
find_package(OpenGL REQUIRED)
find_package(SFML 2.6 COMPONENTS window system QUIET)
if(NOT SFML_FOUND)
    include(FetchContent)
    set(SFML_BUILD_GRAPHICS OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_AUDIO OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_NETWORK OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_DOC OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF)
    FetchContent_Declare(sfml
        URL https://codeload.github.com/SFML/SFML/tar.gz/refs/tags/2.6.2
        URL_HASH SHA256=15ff4d608a018f287c6a885db0a2da86ea389e516d2323629e4d4407a7ce047f
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(sfml)
endif()
add_library(StartaCore STATIC
    src/core/EventQueue.cpp src/core/SeedRouter.cpp src/core/WorldState.cpp
    src/pcg/BiomeType.cpp src/pcg/Noise.cpp src/pcg/BiomeGenerator.cpp src/pcg/TerrainGenerator.cpp
    src/pcg/CaveGenerator.cpp src/pcg/StructureGenerator.cpp src/pcg/FloraScatter.cpp
    src/pcg/Compositor.cpp src/pcg/TemporalEngine.cpp src/world/ChunkStreamer.cpp
    src/mesh/MarchingCubes.cpp src/mesh/ChunkMesher.cpp src/physics/RigidBody.cpp
    src/physics/CollisionWorld.cpp src/physics/BodyPartition.cpp src/physics/Solver.cpp src/physics/PhysicsEngine.cpp
    src/player/PlayerState.cpp src/player/FirstPersonController.cpp src/render/Camera.cpp)
target_sources(StartaCore PRIVATE
    src/scene/Scene.cpp src/scene/ScenePhysics.cpp src/scene/SceneManager.cpp src/scene/Entity.cpp
    src/scene/TransformComponent.cpp src/scene/ProceduralWorld.cpp src/scene/AnimationPlayer.cpp
    src/scene/SceneAudio.cpp src/scene/ParticleSystem.cpp src/scene/TimeOfDay.cpp
    src/scene/SceneSerializer.cpp
    src/ai/NavGrid.cpp src/ai/NavAgent.cpp
    src/assets/TextureLoader.cpp src/assets/ModelAsset.cpp src/assets/ObjLoader.cpp src/assets/GltfLoader.cpp
    src/audio/AudioLoader.cpp src/audio/SoundSynth.cpp src/audio/AudioMixer.cpp
    src/mesh/PrimitiveFactory.cpp
    src/render/CameraRig.cpp src/game/HudCanvas.cpp src/game/UiContext.cpp
    src/game/SettingsMenu.cpp src/game/SettingsCodec.cpp src/input/InputMap.cpp
    src/game/CharacterMotor.cpp src/physics/Raycast.cpp src/physics/Sweep.cpp)
target_compile_features(StartaCore PUBLIC cxx_std_20)
target_include_directories(StartaCore PUBLIC include PRIVATE third_party)
target_link_libraries(StartaCore PUBLIC Threads::Threads)
add_library(StartaEngineLib STATIC src/game/GameHost.cpp src/input/GameWindowInput.cpp src/input/InputHandler.cpp
    src/render/GpuMesh.cpp src/render/ShadowMap.cpp src/render/SkyProbe.cpp src/render/TextureCache.cpp
    src/render/RenderTarget.cpp src/render/PresentPass.cpp src/render/FrameStats.cpp
    src/render/ShaderProgram.cpp src/render/Renderer.cpp src/render/HudOverlay.cpp src/render/SeedEditor.cpp)
target_link_libraries(StartaEngineLib PUBLIC StartaCore sfml-window sfml-system OpenGL::GL)
if(WIN32)
    target_compile_definitions(StartaEngineLib PRIVATE NOMINMAX)
    target_sources(StartaEngineLib PRIVATE src/audio/AudioDeviceWin.cpp)
    target_link_libraries(StartaEngineLib PUBLIC ole32)
endif()
if(APPLE)
    set_target_properties(StartaEngineLib PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
    target_sources(StartaEngineLib PRIVATE src/input/RelativeMouseMac.mm src/game/WindowSurfaceMac.mm
        src/audio/AudioDeviceMac.mm)
    target_link_libraries(StartaEngineLib PUBLIC "-framework AppKit" "-framework AudioToolbox")
    target_compile_definitions(StartaEngineLib PRIVATE GL_SILENCE_DEPRECATION)
else()
    target_sources(StartaEngineLib PRIVATE src/input/RelativeMouse.cpp src/game/WindowSurface.cpp)
    if(NOT WIN32)
        target_sources(StartaEngineLib PRIVATE src/audio/AudioDeviceLinux.cpp)
        target_link_libraries(StartaEngineLib PUBLIC ${CMAKE_DL_LIBS})
    endif()
endif()

option(STARTA_BUILD_TESTS "Build regression suites" ${PROJECT_IS_TOP_LEVEL})
if(STARTA_BUILD_TESTS)
    enable_testing()
    add_executable(StartaTests tests/DeterminismTests.cpp)
    target_link_libraries(StartaTests PRIVATE StartaCore)
    add_test(NAME StartaDeterminism COMMAND StartaTests)
    add_executable(StartaSimulationTests tests/SimulationTests.cpp)
    target_link_libraries(StartaSimulationTests PRIVATE StartaCore sfml-window)
    add_test(NAME StartaSimulation COMMAND StartaSimulationTests)
    add_executable(StartaSceneTests tests/SceneTests.cpp)
    target_link_libraries(StartaSceneTests PRIVATE StartaCore)
    add_test(NAME StartaScenes COMMAND StartaSceneTests)
    add_executable(StartaAudioTests tests/AudioTests.cpp)
    target_link_libraries(StartaAudioTests PRIVATE StartaCore)
    add_test(NAME StartaAudio COMMAND StartaAudioTests)
    add_executable(StartaGpuTests EXCLUDE_FROM_ALL tests/GpuLifetimeTests.cpp)
    target_link_libraries(StartaGpuTests PRIVATE StartaEngineLib)
    if(APPLE)
        target_compile_definitions(StartaGpuTests PRIVATE GL_SILENCE_DEPRECATION)
        add_executable(StartaMouseTests EXCLUDE_FROM_ALL tests/RelativeMouseMacTests.mm)
        add_executable(StartaWindowKeysTests EXCLUDE_FROM_ALL tests/WindowKeysMacTests.mm)
        foreach(target StartaMouseTests StartaWindowKeysTests)
            set_target_properties(${target} PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
            target_link_libraries(${target} PRIVATE StartaEngineLib "-framework CoreGraphics")
        endforeach()
    endif()
endif()
