cmake_minimum_required(VERSION 3.20)
project(RawMetal LANGUAGES C CXX)
enable_language(RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Pinned, vendored lossless texture codec. Only the decoder enters the game;
# the encoder remains a build-time tool. No new runtime DLL is required.
set(BUILD_SHARED_LIBS OFF)
foreach(OPTION ANIM_UTILS CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO LIBWEBPMUX WEBPMUX EXTRAS WEBP_JS FUZZTEST)
    set(WEBP_BUILD_${OPTION} OFF CACHE BOOL "Unused WebP tool" FORCE)
endforeach()
set(WEBP_NEAR_LOSSLESS OFF CACHE BOOL "Never permit lossy texture preprocessing" FORCE)
add_subdirectory(ThirdParty/libwebp EXCLUDE_FROM_ALL)
add_executable(RawMetalAssetPacker tools/pack_assets.cpp)
add_library(RawMetalNeuralTextures STATIC core/NeuralTexture.cpp)
target_link_libraries(RawMetalNeuralTextures PUBLIC webpdecoder)
target_link_libraries(RawMetalAssetPacker PRIVATE RawMetalNeuralTextures)
add_executable(RawMetalNeuralTextureTest EXCLUDE_FROM_ALL tools/test_neural_texture.cpp)
target_link_libraries(RawMetalNeuralTextureTest PRIVATE RawMetalNeuralTextures webp)
target_compile_definitions(RawMetalNeuralTextureTest PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_definitions(RawMetalAssetPacker PRIVATE NOMINMAX)
target_link_libraries(RawMetalAssetPacker PRIVATE cabinet bcrypt webp)
set_target_properties(RawMetalAssetPacker PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools/$<0:>")
# Compact character geometry shares the existing first-person animation scenes.
add_executable(RawMetalKitSharedActionsTest EXCLUDE_FROM_ALL tools/test_kit_shared_actions.cpp renderer/Mesh.cpp ThirdParty/ufbx/ufbx.c)
target_include_directories(RawMetalKitSharedActionsTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(RawMetalKitSharedActionsTest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(RawMetalKitSharedActionsTest PRIVATE RawMetalNeuralTextures cabinet webp)
add_executable(RawMetalAnimationCodecTest EXCLUDE_FROM_ALL tools/test_animation_predictor.cpp)
target_compile_definitions(RawMetalAnimationCodecTest PRIVATE RAWMETAL_SOURCE_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}")
set_target_properties(RawMetalAnimationCodecTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools/$<0:>")
add_executable(RawMetalClutterImport EXCLUDE_FROM_ALL tools/import_clutter.cpp ThirdParty/ufbx/ufbx.c)
add_executable(RawMetalCreatureBake EXCLUDE_FROM_ALL tools/bake_creature.cpp ThirdParty/ufbx/ufbx.c)
add_executable(RawMetalSkeletalFit EXCLUDE_FROM_ALL tools/fit_skeletal_bank.cpp ThirdParty/ufbx/ufbx.c)
set_target_properties(RawMetalSkeletalFit PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools/$<0:>")
add_executable(RawMetalAuthoredCreatureBake EXCLUDE_FROM_ALL tools/bake_authored_creature.cpp ThirdParty/ufbx/ufbx.c)
set_target_properties(RawMetalAuthoredCreatureBake PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools/$<0:>")
add_executable(RawMetalHazmatImport EXCLUDE_FROM_ALL tools/import_hazmat.cpp ThirdParty/ufbx/ufbx.c)
set_target_properties(RawMetalHazmatImport PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools/$<0:>")
set_target_properties(RawMetalCreatureBake PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools/$<0:>")
set_target_properties(RawMetalClutterImport PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools/$<0:>")
# The packer's inputs and outputs come from the manifest itself: every file
# assets.rc names (wherever it lives, junctioned library folders included) and
# the .rmz it becomes. A glob cannot see through the worktrees' junctions, so
# an edited library asset was never repacked, and a deleted .rmz was never
# rebuilt; both now rerun the packer.
set(RAWMETAL_ASSETS)
set(RAWMETAL_RMZ)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/assets.rc" RAWMETAL_MANIFEST_LINES REGEX "^[0-9]+[ 	]+[A-Za-z]+[ 	]+\"")
foreach(RAWMETAL_LINE IN LISTS RAWMETAL_MANIFEST_LINES)
    string(REGEX MATCH "^([0-9]+)[ 	]+[A-Za-z]+[ 	]+\"([^\"]+)\"" RAWMETAL_MATCH "${RAWMETAL_LINE}")
    list(APPEND RAWMETAL_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/${CMAKE_MATCH_2}")
    list(APPEND RAWMETAL_RMZ "${CMAKE_BINARY_DIR}/packed/${CMAKE_MATCH_1}.rmz")
endforeach()
get_filename_component(RAWMETAL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/packed")
# Mirror the manifest into the build tree. configure_file tracks assets.rc by
# content and refreshes this dependency when Git adds/removes resource IDs,
# preventing a stale generated RC from surviving an incremental checkout.
set(RAWMETAL_ASSET_MANIFEST_DEP "${CMAKE_BINARY_DIR}/packed/assets-manifest.rc")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/assets.rc" "${RAWMETAL_ASSET_MANIFEST_DEP}" COPYONLY)
set(RAWMETAL_PACKED_RC "${CMAKE_BINARY_DIR}/packed/assets-packed.rc")
add_custom_command(OUTPUT "${RAWMETAL_PACKED_RC}" ${RAWMETAL_RMZ}
    COMMAND $<TARGET_FILE:RawMetalAssetPacker> "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/packed" "${CMAKE_BINARY_DIR}/packed/unused-bundle.bin"
    DEPENDS RawMetalAssetPacker "${RAWMETAL_ASSET_MANIFEST_DEP}" ${RAWMETAL_ASSETS}
    COMMENT "Losslessly packing embedded assets" VERBATIM)
# Campaign map overrides: campaign-overrides/NN.rmc (or "NN name.rmc") replaces
# campaign chunk NN's C++ map (world/CampaignExport.cpp). Each file is embedded
# as raw resource 6000+NN; none exist by default, and the generated .rc is then empty.
file(GLOB RAWMETAL_OVERRIDE_FILES CONFIGURE_DEPENDS "${RAWMETAL_ROOT}/campaign-overrides/*.rmc")
set(RAWMETAL_OVERRIDE_RC_TEXT "// Generated from campaign-overrides/ by CMakeLists.txt.\n")
foreach(RAWMETAL_OVERRIDE IN LISTS RAWMETAL_OVERRIDE_FILES)
    get_filename_component(RAWMETAL_OVERRIDE_NAME "${RAWMETAL_OVERRIDE}" NAME)
    if(RAWMETAL_OVERRIDE_NAME MATCHES "^0*([0-9]+)([^0-9].*)?$")
        math(EXPR RAWMETAL_OVERRIDE_ID "6000 + ${CMAKE_MATCH_1}")
        if(CMAKE_MATCH_1 LESS 180)
            string(APPEND RAWMETAL_OVERRIDE_RC_TEXT "${RAWMETAL_OVERRIDE_ID} RCDATA \"${RAWMETAL_OVERRIDE}\"\n")
        endif()
    endif()
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/campaign-overrides.rc" CONTENT "${RAWMETAL_OVERRIDE_RC_TEXT}")
set_source_files_properties("${CMAKE_BINARY_DIR}/campaign-overrides.rc" PROPERTIES OBJECT_DEPENDS "${RAWMETAL_OVERRIDE_FILES}")
add_executable(RawMetal WIN32
    main.cpp
    "${CMAKE_BINARY_DIR}/campaign-overrides.rc"
    vr/VrRuntime.cpp
    app.rc
    "${RAWMETAL_PACKED_RC}"
    game/Game.cpp
    game/RigidClutter.cpp
    game/PropJoints.cpp
    game/Cloth.cpp
    game/Physgloves.cpp
    game/TwoHand.cpp
    game/Avatar.cpp
    game/Casings.cpp
    net/Loopback.cpp
    net/EosSession.cpp
    net/Match.cpp
    net/MatchPlay.cpp
    net/MatchCoop.cpp
    net/MatchChat.cpp
    net/MatchBots.cpp
    net/MatchProps.cpp
    net/MatchWorld.cpp
    net/MatchKeep.cpp
    net/MatchTest.cpp
    game/MultiplayerMenu.cpp
    renderer/RemotePlayers.cpp
    renderer/FrontEnd.cpp
    renderer/UiKit.cpp
    renderer/UiStudy.cpp
    game/VrHands.cpp
    game/VrGuns.cpp
    game/Liquids.cpp
    game/Heat.cpp
    game/Smoke.cpp
    game/Flame.cpp
    game/Shield.cpp
    game/Balance.cpp
    game/Stride.cpp
    game/GetUp.cpp
    game/Climb.cpp
    game/Vault.cpp
    game/Photo.cpp
    game/Dents.cpp
    platform/Picture.cpp
    game/physics/Vectra.cpp
    game/physics/Joints.cpp
    game/physics/PropBodies.cpp
    game/physics/Queries.cpp
    game/physics/PropQueries.cpp
    game/Script.cpp
    game/AiAgents.cpp
    game/Habits.cpp
    game/Lean.cpp
    game/Nerves.cpp
    game/Animations.cpp
    game/Settings.cpp
    game/SettingsMenu.cpp
    game/Saves.cpp
    game/Inventory.cpp
    game/Handgun.cpp
    game/Movement.cpp
    game/Controller.cpp
    game/DoorAxisTest.cpp
    game/WalkInTest.cpp
    game/AiDirectorTest.cpp
    game/SniperTest.cpp
    game/DoorPlay.cpp
    game/DoorBreak.cpp
    game/GantryTest.cpp
    game/EngineRegressionTest.cpp
    game/GameplayRegressionTest.cpp
    game/Lift.cpp
    game/Reactor.cpp
    game/Console.cpp
    game/Summon.cpp
    game/Followers.cpp
    game/InfoLines.cpp
    game/Streaming.cpp
    game/ForeignChunks.cpp
    game/Elevators.cpp
    game/ElevatorTest.cpp
    game/Mechanisms.cpp
    game/Electricity.cpp
    game/ActorTimeline.cpp
    game/ai/Hearing.cpp
    game/ai/Nodes.cpp
    game/ai/Ponder.cpp
    game/ai/PonderTest.cpp
    game/ai/NavGraph.cpp
    game/ai/RouteCache.cpp
    game/ai/enemy/EnemyAI.cpp
    game/ai/enemy/Pointer.cpp
    game/ai/enemy/PropUse.cpp
    game/ai/enemy/TransformedBodies.cpp
    game/ai/enemy/Schedule.cpp
    game/ai/enemy/ScheduleTest.cpp
    game/ai/enemy/Hunter.cpp
    game/ai/enemy/Machine.cpp
    game/ai/enemy/Chase.cpp
    game/ai/friendly/FriendlyAI.cpp
    game/ai/friendly/Voices.cpp
    game/ai/friendly/Dialogue.cpp
    game/ai/friendly/DialogueTest.cpp
    game/Storm.cpp
    game/ZonePeopleTest.cpp
    game/ai/friendly/Streaming.cpp
    game/ai/friendly/CivilianEscort.cpp
    game/ai/friendly/Schedule.cpp
    game/ai/friendly/ScheduleTest.cpp
    game/ai/friendly/Mind.cpp
    game/ai/guard/GuardCtx.cpp
    game/ai/guard/Mind.cpp
    game/ai/guard/Lockers.cpp
    game/ai/guard/Combat.cpp
    game/ai/guard/Tactics.cpp
    game/ai/guard/Targets.cpp
    game/ai/guard/Squads.cpp
    game/ai/guard/Danger.cpp
    game/ai/guard/Schedule.cpp
    game/ai/guard/Support.cpp
    game/ai/guard/Casualties.cpp
    game/ai/guard/Plans.cpp
    game/ai/guard/Conditions.cpp
    game/ai/guard/tests/GuardTest.cpp
    game/ai/guard/tests/CombatTest.cpp
    game/ai/guard/tests/TacticsTest.cpp
    game/ai/guard/tests/PolicyTest.cpp
    game/ai/guard/tests/DefenseTest.cpp
    game/ai/guard/tests/PursuitTest.cpp
    game/ai/guard/tests/ActionTest.cpp
    game/ai/guard/tests/RoleTest.cpp
    game/ai/guard/tests/DangerTest.cpp
    game/ai/guard/tests/ScheduleTest.cpp
    game/ai/guard/tests/PatientTest.cpp
    game/ai/guard/tests/CoverTest.cpp
    game/ai/guard/tests/TableTest.cpp
    game/ai/guard/tests/NavGraphTest.cpp
    game/ai/guard/tests/DecisionTest.cpp
    game/ai/guard/tests/CautionTest.cpp
    game/ai/guard/tests/AlarmTest.cpp
    game/ai/engineer/Drones.cpp
    game/ai/engineer/Support.cpp
    game/ai/engineer/DronesTest.cpp
    game/ai/grenades/TacticalGrenades.cpp
    game/ai/grenades/TacticalGrenadeTest.cpp
    game/ai/debug/TacticsInspection.cpp
    game/ai/debug/PolicyInspection.cpp
    game/ai/debug/DangerInspection.cpp
    game/ai/debug/EngineerInspection.cpp
    game/ai/debug/KillSquadInspection.cpp
    game/ai/debug/SquadSupportInspection.cpp
    game/Hitscan.cpp
    game/PerfProfile.cpp
    game/Radar.cpp
    world/Ballistics.cpp
    game/CampaignMapTest.cpp
    game/WorldIsolationTest.cpp
    game/ExclusionTest.cpp
    game/ExclusionAuthoringTest.cpp
    game/PrologueTest.cpp
    game/MapAudit.cpp
    game/MapHealth.cpp
    game/Stealth.cpp
    game/BodyGrab.cpp
    renderer/BodyGrabView.cpp
    renderer/Minimap.cpp
    game/LockerDoors.cpp
    game/LockerCapture.cpp
    game/Operations.cpp
    game/CrewRun.cpp
    game/Machinery.cpp
    game/MachineryTest.cpp
    game/Signals.cpp
    game/Store.cpp
    game/OperationsTest.cpp
    game/SignalsTest.cpp
    game/Ambience.cpp
    game/Crates.cpp
    game/ServiceMapTest.cpp
    game/Clutter.cpp
    game/Attached.cpp
    game/ShiftWork.cpp
    game/EntityProperties.cpp
    game/MapFormatTest.cpp
    game/GlassPanes.cpp
    game/Containers.cpp
    game/SoftBodies.cpp
    game/Buoyancy.cpp
    game/WaterFx.cpp
    game/WaterField.cpp
    game/Ragdoll.cpp
    audio/AudioEngine.cpp
    audio/MicMonitor.cpp
    audio/DecodeMusic.cpp
    world/World.cpp
    world/CampaignMaps.cpp
    world/CustomCampaign.cpp
    world/EntityTraits.cpp
    world/Elevator.cpp
    world/Openings.cpp
    world/GlassLooksTest.cpp
    world/Decisions.cpp
    world/Gait.cpp
    world/Chases.cpp
    world/CampaignExport.cpp
    world/Machinery.cpp
    world/Primitives.cpp
    renderer/SoftwareRenderer.cpp
    renderer/SurfaceSetTest.cpp
    renderer/NormalMapping.cpp
    renderer/Materials.cpp
    renderer/Wetness.cpp
    renderer/Mesh.cpp
    renderer/Scene3D.cpp
    renderer/VrGunDraw.cpp
    renderer/SoftMesh.cpp
    renderer/Growths.cpp
    renderer/ClaireOutside.cpp
    renderer/Handholds.cpp
    renderer/ThirdPersonTest.cpp
    renderer/ElectricFx.cpp
    renderer/Carcass.cpp
    renderer/Foliage.cpp
    renderer/Humanoid.cpp
    renderer/Limber.cpp
    renderer/Feet.cpp
    renderer/GoreFx.cpp
    renderer/Particles.cpp
    renderer/WaterRipples.cpp
    renderer/ParticlesTest.cpp
    renderer/SkyboxTest.cpp
    renderer/Impostors.cpp
    renderer/Performance.cpp
    renderer/GpuRenderer.cpp
    renderer/LightProbes.cpp
    ThirdParty/ufbx/ufbx.c
    platform/Win32Window.cpp
    platform/TitleFilm.cpp
    platform/EditorPreview.cpp)
# One published game executable for every build configuration.
get_filename_component(RAWMETAL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(RAWMETAL_RUNTIME_DIRECTORY "${RAWMETAL_ROOT}" CACHE PATH "Game output directory (override for testing while the game is running)")
set_target_properties(RawMetal PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${RAWMETAL_RUNTIME_DIRECTORY}/$<0:>"
    INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE
    PDB_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/symbols/$<CONFIG>")
# The compiler's link-time code generator crashes (C1001) in this neighbourhood once the chunk table grew; compile these normally.
set_source_files_properties(
    game/ai/engineer/support.cpp
    game/ai/guard/GuardCtx.cpp game/ai/guard/Mind.cpp game/ai/guard/Lockers.cpp game/ai/guard/Combat.cpp
    game/ai/guard/Tactics.cpp game/ai/guard/Targets.cpp game/ai/guard/Squads.cpp game/ai/guard/Danger.cpp
    game/ai/guard/Schedule.cpp game/ai/guard/Support.cpp game/ai/guard/Casualties.cpp game/ai/guard/Plans.cpp
    game/ai/guard/Conditions.cpp
    game/ai/guard/tests/GuardTest.cpp game/ai/guard/tests/CombatTest.cpp game/ai/guard/tests/TacticsTest.cpp
    game/ai/guard/tests/PolicyTest.cpp game/ai/guard/tests/DefenseTest.cpp game/ai/guard/tests/PursuitTest.cpp
    game/ai/guard/tests/ActionTest.cpp game/ai/guard/tests/RoleTest.cpp game/ai/guard/tests/DangerTest.cpp
    game/ai/guard/tests/ScheduleTest.cpp game/ai/guard/tests/PatientTest.cpp game/ai/guard/tests/CoverTest.cpp
    game/ai/guard/tests/TableTest.cpp game/ai/guard/tests/NavGraphTest.cpp game/ai/guard/tests/DecisionTest.cpp
    game/ai/guard/tests/CautionTest.cpp game/ai/guard/tests/AlarmTest.cpp
    PROPERTIES COMPILE_OPTIONS "/GL-")
target_include_directories(RawMetal PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(RawMetal PRIVATE NOMINMAX UNICODE _UNICODE WINVER=0x0A00 _WIN32_WINNT=0x0A00)
file(GLOB RAWMETAL_VULKAN_SDKS "C:/VulkanSDK/*")
list(APPEND CMAKE_PREFIX_PATH ${RAWMETAL_VULKAN_SDKS})
find_package(Vulkan REQUIRED COMPONENTS glslc)
set(RAWMETAL_SHADERS "${CMAKE_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${RAWMETAL_SHADERS}")
foreach(SHADER scene.vert scene.frag composite.vert composite.frag post.frag occlusion.frag shadow.frag lampshadow.vert lampshadow.frag taa.frag sunshadow.vert sunshadow.frag exposure.frag bloom.frag darkvision.frag)
  add_custom_command(OUTPUT "${RAWMETAL_SHADERS}/${SHADER}.inc"
    COMMAND Vulkan::glslc --target-env=vulkan1.0 -O -mfmt=c "${CMAKE_CURRENT_SOURCE_DIR}/renderer/shaders/${SHADER}" -o "${RAWMETAL_SHADERS}/${SHADER}.inc"
    DEPENDS "renderer/shaders/${SHADER}" "renderer/shaders/darkvision.glsl" "renderer/shaders/glass.glsl" "renderer/shaders/glassthrough.glsl" VERBATIM)
  target_sources(RawMetal PRIVATE "${RAWMETAL_SHADERS}/${SHADER}.inc")
endforeach()
add_custom_command(OUTPUT "${RAWMETAL_SHADERS}/actor.vert.inc"
  COMMAND Vulkan::glslc --target-env=vulkan1.0 -O -DRAWMETAL_ACTOR_INSTANCES -mfmt=c "${CMAKE_CURRENT_SOURCE_DIR}/renderer/shaders/scene.vert" -o "${RAWMETAL_SHADERS}/actor.vert.inc"
  DEPENDS "renderer/shaders/scene.vert" VERBATIM)
target_sources(RawMetal PRIVATE "${RAWMETAL_SHADERS}/actor.vert.inc")
target_include_directories(RawMetal PRIVATE "${RAWMETAL_SHADERS}")
target_link_libraries(RawMetal PRIVATE user32 gdi32 winmm cabinet bcrypt advapi32 comctl32 ole32 mfuuid Vulkan::Vulkan webpdecoder)
target_link_libraries(RawMetal PRIVATE RawMetalNeuralTextures)

if(MSVC)
  target_link_libraries(RawMetal PRIVATE delayimp)
  target_link_options(RawMetal PRIVATE /DELAYLOAD:vulkan-1.dll "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/app.manifest")
  # 8 MB of main-thread stack: the campaign and cable test passes hold dozens of whole Game
  # objects on one frame, and the default 1 MB overflowed under them.
  target_link_options(RawMetal PRIVATE /STACK:8388608)
  set_property(TARGET RawMetal APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/app.manifest")
endif()
add_custom_command(TARGET RawMetal POST_BUILD
    COMMAND $<TARGET_FILE:RawMetalAssetPacker> --verify-exe "${CMAKE_CURRENT_SOURCE_DIR}" "$<TARGET_FILE:RawMetal>"
    COMMAND ${CMAKE_COMMAND} "-DRAWMetalExecutable=$<TARGET_FILE:RawMetal>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_size.cmake"
    COMMENT "Verifying embedded assets are lossless and release-size safe"
    VERBATIM)
if(MSVC)
  target_compile_options(RawMetal PRIVATE /W4 /permissive- /EHsc)
  # Fold unused/identical native code without changing assets or FP semantics.
  # Cold import sources below retain their size-oriented /O1 optimizations.
  target_compile_options(RawMetal PRIVATE "$<$<CONFIG:Release>:/Gy>" "$<$<CONFIG:Release>:/Gw>")
  # Spend native-code headroom on inlining, retaining precise floating point
  # and the existing baseline ISA. The executable size verifier still applies.
  target_compile_options(RawMetal PRIVATE "$<$<CONFIG:Release>:/Ob3>")
  target_link_options(RawMetal PRIVATE "$<$<CONFIG:Release>:/OPT:REF>" "$<$<CONFIG:Release>:/OPT:ICF>" "/MAP:${CMAKE_BINARY_DIR}/../RawMetal.map")
  # Optional native PGO: train the instrumented executable on representative
  # gameplay, then relink the same sources with USE. No ISA or FP changes.
  set(RAWMETAL_PGO_PHASE "OFF" CACHE STRING "Native PGO phase: OFF, GENERATE or USE")
  set_property(CACHE RAWMETAL_PGO_PHASE PROPERTY STRINGS OFF GENERATE USE)
  set(RAWMETAL_PGO_DATABASE "${CMAKE_BINARY_DIR}/RawMetal.pgd" CACHE FILEPATH "Native PGO training database")
  option(RAWMETAL_PGO_AGGRESSIVE "Compete speed-first PGO against ordinary PGO (size verifier still applies)" OFF)
  if(RAWMETAL_PGO_PHASE STREQUAL "GENERATE")
    target_link_options(RawMetal PRIVATE "$<$<CONFIG:Release>:/FASTGENPROFILE:PGD=${RAWMETAL_PGO_DATABASE}>")
  elseif(RAWMETAL_PGO_PHASE STREQUAL "USE")
    if(NOT EXISTS "${RAWMETAL_PGO_DATABASE}")
      message(FATAL_ERROR "PGO database is missing; build GENERATE and train that executable first")
    endif()
    if(RAWMETAL_PGO_AGGRESSIVE)
      target_link_options(RawMetal PRIVATE "$<$<CONFIG:Release>:/USEPROFILE:AGGRESSIVE>" "$<$<CONFIG:Release>:/USEPROFILE:PGD=${RAWMETAL_PGO_DATABASE}>")
    else()
      target_link_options(RawMetal PRIVATE "$<$<CONFIG:Release>:/USEPROFILE:PGD=${RAWMETAL_PGO_DATABASE}>")
    endif()
    set_property(TARGET RawMetal APPEND PROPERTY LINK_DEPENDS "${RAWMETAL_PGO_DATABASE}")
  elseif(NOT RAWMETAL_PGO_PHASE STREQUAL "OFF")
    message(FATAL_ERROR "RAWMETAL_PGO_PHASE must be OFF, GENERATE or USE")
  endif()
  set_source_files_properties(vr/VrRuntime.cpp ThirdParty/ufbx/ufbx.c PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Release>:/O1>")
  # The built-in tests (--each-test, --net-test, ...) never run in play: built for size, they keep the exe under its cap.
  set_source_files_properties(game/CampaignMapTest.cpp net/MatchTest.cpp game/MapFormatTest.cpp renderer/ParticlesTest.cpp game/ServiceMapTest.cpp game/WorldIsolationTest.cpp game/EngineRegressionTest.cpp game/DoorAxisTest.cpp game/WalkInTest.cpp game/SniperTest.cpp game/GameplayRegressionTest.cpp game/ExclusionTest.cpp renderer/ThirdPersonTest.cpp game/ExclusionAuthoringTest.cpp game/PrologueTest.cpp game/GantryTest.cpp renderer/SkyboxTest.cpp renderer/SurfaceSetTest.cpp game/ZonePeopleTest.cpp PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Release>:/O1>")
else()
  target_compile_options(RawMetal PRIVATE -Wall -Wextra -Wpedantic)
endif()
# The feature lab (src/lab/Lab.cmake): RawMetalLab, never part of ALL; see lab/README.md.
include("${CMAKE_CURRENT_SOURCE_DIR}/lab/Lab.cmake" OPTIONAL)

# Multiplayer over Epic Online Services (src/net/EosSession.cpp, docs/Systems/multiplayer.md).
# ThirdParty/EOS/eos_config.json is gitignored (the repository is public). When it is present with real
# values, its keys go into a generated header in the build tree, the import library is delay-loaded, and
# the SDK DLL is packed into the exe (resource 5990, the asset packer's LZMS record); on first use it is
# unpacked to %LOCALAPPDATA%\RawMetal\eos\<hash>\. Without the file the session is Offline and says why.
set(RAWMETAL_EOS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/EOS")
set(RAWMETAL_EOS_CONFIG "${RAWMETAL_EOS_DIR}/eos_config.json")
set(RAWMETAL_EOS_KEYS OFF)
set(RAWMETAL_GENERATED "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${RAWMETAL_GENERATED}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/app.rc")
if(EXISTS "${RAWMETAL_EOS_CONFIG}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${RAWMETAL_EOS_CONFIG}")
  file(READ "${RAWMETAL_EOS_CONFIG}" RAWMETAL_EOS_JSON)
  set(RAWMETAL_EOS_KEYS ON)
  foreach(FIELD product_name product_version product_id sandbox_id deployment_id client_id client_secret)
    string(JSON RAWMETAL_EOS_${FIELD} ERROR_VARIABLE RAWMETAL_EOS_ERROR GET "${RAWMETAL_EOS_JSON}" ${FIELD})
    if(RAWMETAL_EOS_ERROR OR RAWMETAL_EOS_${FIELD} STREQUAL "" OR RAWMETAL_EOS_${FIELD} MATCHES "^YOUR_")
      set(RAWMETAL_EOS_KEYS OFF)
    endif()
    string(REPLACE "\\" "\\\\" RAWMETAL_EOS_${FIELD} "${RAWMETAL_EOS_${FIELD}}")
    string(REPLACE "\"" "\\\"" RAWMETAL_EOS_${FIELD} "${RAWMETAL_EOS_${FIELD}}")
  endforeach()
  if(NOT RAWMETAL_EOS_KEYS)
    message(STATUS "EOS: ${RAWMETAL_EOS_CONFIG} lacks real values; multiplayer stays offline")
  endif()
endif()
if(RAWMETAL_EOS_KEYS AND NOT EXISTS "${RAWMETAL_EOS_DIR}/SDK/Lib/EOSSDK-Win64-Shipping.lib")
  message(STATUS "EOS: the SDK is missing; multiplayer stays offline")
  set(RAWMETAL_EOS_KEYS OFF)
endif()
if(RAWMETAL_EOS_KEYS)
  # The EOS product version follows the game's (app.rc ProductVersion).
  file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/app.rc" RAWMETAL_VERSION_LINE REGEX "VALUE \"ProductVersion\"")
  if(RAWMETAL_VERSION_LINE MATCHES "\"ProductVersion\", \"([0-9.]+)")
    set(RAWMETAL_EOS_product_version "${CMAKE_MATCH_1}")
  endif()
  # The secret is stored XORed so it is no plain string in the exe. It is not a real secret (anyone with
  # the exe can recover it); Epic's client policy limits what it can do.
  string(HEX "${RAWMETAL_EOS_client_secret}" RAWMETAL_EOS_SECRET_HEX)
  string(LENGTH "${RAWMETAL_EOS_SECRET_HEX}" RAWMETAL_EOS_SECRET_LENGTH)
  math(EXPR RAWMETAL_EOS_SECRET_LAST "${RAWMETAL_EOS_SECRET_LENGTH} - 2")
  set(RAWMETAL_EOS_SECRET_BYTES "")
  foreach(I RANGE 0 ${RAWMETAL_EOS_SECRET_LAST} 2)
    string(SUBSTRING "${RAWMETAL_EOS_SECRET_HEX}" ${I} 2 RAWMETAL_EOS_BYTE)
    math(EXPR RAWMETAL_EOS_BYTE "0x${RAWMETAL_EOS_BYTE} ^ 0x5A" OUTPUT_FORMAT HEXADECIMAL)
    string(APPEND RAWMETAL_EOS_SECRET_BYTES "${RAWMETAL_EOS_BYTE},")
  endforeach()
  file(CONFIGURE OUTPUT "${RAWMETAL_GENERATED}/EosConfig.h" CONTENT "#pragma once
// Generated by src/CMakeLists.txt from src/ThirdParty/EOS/eos_config.json. Never commit or share.
#define RAWMETAL_EOS_PRODUCT_NAME \"${RAWMETAL_EOS_product_name}\"
#define RAWMETAL_EOS_PRODUCT_VERSION \"${RAWMETAL_EOS_product_version}\"
#define RAWMETAL_EOS_PRODUCT_ID \"${RAWMETAL_EOS_product_id}\"
#define RAWMETAL_EOS_SANDBOX_ID \"${RAWMETAL_EOS_sandbox_id}\"
#define RAWMETAL_EOS_DEPLOYMENT_ID \"${RAWMETAL_EOS_deployment_id}\"
#define RAWMETAL_EOS_CLIENT_ID \"${RAWMETAL_EOS_client_id}\"
#define RAWMETAL_EOS_CLIENT_SECRET_XOR {${RAWMETAL_EOS_SECRET_BYTES}0x00}
#define RAWMETAL_EOS_DLL_RESOURCE 5990
#define RAWMETAL_EOS_XAUDIO_RESOURCE 5991
" @ONLY)
  set(RAWMETAL_EOS_RMZ "${CMAKE_BINARY_DIR}/packed/eos-sdk.rmz")
  add_custom_command(OUTPUT "${RAWMETAL_EOS_RMZ}"
    COMMAND $<TARGET_FILE:RawMetalAssetPacker> --pack-file "${RAWMETAL_EOS_DIR}/SDK/Bin/EOSSDK-Win64-Shipping.dll" "${RAWMETAL_EOS_RMZ}"
    DEPENDS RawMetalAssetPacker "${RAWMETAL_EOS_DIR}/SDK/Bin/EOSSDK-Win64-Shipping.dll"
    COMMENT "Packing the EOS SDK DLL into the exe" VERBATIM)
  # Voice (EOS RTC) needs XAudio 2.9 under the redistributable's own name: the SDK delay-loads XAudio2_9Redist.dll,
  # so Windows' own System32\xaudio2_9.dll is not taken. Resource 5991, unpacked beside the SDK DLL's folder.
  set(RAWMETAL_XAUDIO_RMZ "${CMAKE_BINARY_DIR}/packed/eos-xaudio.rmz")
  add_custom_command(OUTPUT "${RAWMETAL_XAUDIO_RMZ}"
    COMMAND $<TARGET_FILE:RawMetalAssetPacker> --pack-file "${RAWMETAL_EOS_DIR}/SDK/Bin/x64/xaudio2_9redist.dll" "${RAWMETAL_XAUDIO_RMZ}"
    DEPENDS RawMetalAssetPacker "${RAWMETAL_EOS_DIR}/SDK/Bin/x64/xaudio2_9redist.dll"
    COMMENT "Packing XAudio 2.9 (for EOS voice) into the exe" VERBATIM)
  file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/eos-sdk.rc" CONTENT "5990 RCDATA \"${RAWMETAL_EOS_RMZ}\"\n5991 RCDATA \"${RAWMETAL_XAUDIO_RMZ}\"\n")
  set_source_files_properties("${CMAKE_BINARY_DIR}/eos-sdk.rc" PROPERTIES OBJECT_DEPENDS "${RAWMETAL_EOS_RMZ};${RAWMETAL_XAUDIO_RMZ}")
  message(STATUS "EOS: multiplayer keys found; product version ${RAWMETAL_EOS_product_version}")
else()
  file(REMOVE "${RAWMETAL_GENERATED}/EosConfig.h")
endif()
foreach(RAWMETAL_EOS_TARGET RawMetal RawMetalLab)
  if(TARGET ${RAWMETAL_EOS_TARGET})
    target_include_directories(${RAWMETAL_EOS_TARGET} PRIVATE "${RAWMETAL_EOS_DIR}/SDK/Include" "${RAWMETAL_GENERATED}")
    if(RAWMETAL_EOS_KEYS)
      target_compile_definitions(${RAWMETAL_EOS_TARGET} PRIVATE RAWMETAL_EOS=1)
      target_sources(${RAWMETAL_EOS_TARGET} PRIVATE "${CMAKE_BINARY_DIR}/eos-sdk.rc")
      target_link_libraries(${RAWMETAL_EOS_TARGET} PRIVATE "${RAWMETAL_EOS_DIR}/SDK/Lib/EOSSDK-Win64-Shipping.lib" delayimp)
      target_link_options(${RAWMETAL_EOS_TARGET} PRIVATE /DELAYLOAD:EOSSDK-Win64-Shipping.dll)
    endif()
  endif()
endforeach()

