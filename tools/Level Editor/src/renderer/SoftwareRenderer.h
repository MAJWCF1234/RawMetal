#pragma once
#include <array>
#include <chrono>
#include "Shares.h"
#include "../core/FrameProfile.h"
#include "../game/Game.h"
#include "../game/Avatar.h"
#include "../game/MapHealth.h"
#include <cstdint>
#include <vector>
#include <unordered_map>
#include <memory>
#include <atomic>
#include "Mesh.h"
#include "Feet.h"
#include "ClaireOutside.h"
#include "Handholds.h"
#include "LightProbes.h"
#include <future>
#include <thread>
#include <functional>
namespace retro::signart{struct Design;}
namespace retro::cull{struct CullIndex;}
namespace retro::humanoid{struct Labels;}
#include "Carcass.h"
#include "DarkVision.h"
#include <map>
#include "Foliage.h"
#include "../core/EditorView.h"
#include "../core/CleanupBodies.h"

namespace retro {
class GpuRenderer;
class FrameWorker;
struct ElectricFx;
struct GoreFx;
struct ParticleMemory;
struct Particles;
// A light shaft's light (STRUCT material 53, Scene3D.cpp), worked out once per world and shaft: a grid of
// `columns` x `rows` points over the face its light comes in by (row 0 at the box's bottom); for each,
// where it starts (`from`), where its ray lands (`to`: the floor or the first solid in its way), how
// strongly it is drawn (`fade`: 0 where no light comes through, easing in from the opening's edges) and
// whether it lands on a floor or a top (`lands`). The cards and the floor patch are laid over it.
struct LightShaftShape {int columns=0,rows=0;std::vector<Point3> from,to;std::vector<float> fade;std::vector<std::uint8_t> lands;};
const LightShaftShape& lightShaftShape(const World& w,size_t structure);
struct SeaWindow;
class SoftwareRenderer {
    // Sparks and arcs draw with the scene's own textures (ElectricFx.cpp).
    friend struct ElectricFx;
    // Blood and debris draw with the scene's own textures too (GoreFx.cpp).
    friend struct GoreFx;
    friend struct Particles;
public:
    // What runs out of a creature, by kind (CreatureVisual::fluid): blood, a bug's goo, the resonance
    // creatures' ichor, a machine's oil. Each fluid tints the stumps, the mist, the drops and the decals.
    enum class Fluid:int {Blood,Goo,Ichor,Oil,Count};
    // The blood decals (resources 2435-2440, tools/library/build_blood_decals.py), one set a job: pools
    // under bodies, splats where a gout lands, a round's burst on a wall, thrown streaks, wall drips,
    // drop scatter. Each cell's grey is how wet it is; tinted per fluid at load.
    enum class BloodJob:int {Pool,Splat,Burst,Streak,Drip,Drops,Count};
    SoftwareRenderer(int width, int height);
    ~SoftwareRenderer();
    bool enableHardware(void* window=nullptr);
    void grabPresented(std::vector<std::uint32_t>* into);   // tests: see GpuRenderer
    bool hardwareActive()const{return bool(m_gpu);}
    const std::vector<int>& renderedChunks()const{return m_renderedChunks;}
    std::vector<int> m_renderedChunks;
    // Windowed path: the post-processed scene of the last frame as a PPM.
    bool saveSceneCapture(const char* path);
    void saveSunCascades(const char* prefix);
    // Painterly Horizon LOD: write each captured atlas; switch impostors off for A/B views.
    void saveImpostors(const std::string& prefix)const;
    void dumpBakes(const std::string& path)const;
    static inline bool s_impostors=true;
    bool hardwarePresentsWindow()const;
    std::uint64_t vrMirrorFrames()const;
    std::array<std::uint64_t,4> atlasUploadStatistics()const;
    const std::string& hardwareName()const{return m_gpuName;}
    void render(const Game& game);
    void saveVrEye(const char* path);
    void renderVrEye(const Game& game,int eye);
    // Photo mode in a headset: what is inside the held frame, out of the eye just drawn (false: it was not in view).
    bool photographEye(const Game& game,int eye,std::vector<std::uint32_t>& out,int width,int height);
    void setFilmPortrait(bool enabled){m_filmPortrait=enabled;}
    void setEnvironmentInspection(bool enabled){m_environmentInspection=enabled;}
    // Paint and plants arrive while you watch, and the light catches up afterwards instead of being waited for. The Builder's
    // own picture turns this on; the map only ever keeps how it ends.
    void setLivePainting(bool on);
    bool livePaintingMoving()const;
    void setEditorView(std::vector<EditorFloorView> floors,std::vector<EditorGuide> guides){m_editorFloors=std::move(floors);m_editorGuides=std::move(guides);}
    void drawEditorGuides(const Game& game);
    void setEditorControllerAim(bool visible){m_editorControllerAim=visible;}
    std::vector<EditorFloorView> m_editorFloors;
    std::vector<EditorGuide> m_editorGuides;
    float m_editorAspect=9.f/16.f;
    bool m_editorControllerAim=false;
    void setEditorMapDiagnostics(bool enabled){m_editorMapDiagnostics=enabled;}
    void prepareMapDiagnostics(const Game& game);
    const std::uint32_t* pixels() const { return m_pixels.data(); }
    // --ui-inspection: draw the overlay on a 1600 x 900 canvas over the scene and keep it for uiCanvas().
    void captureUi(bool on){m_uiCapture=on;}
    const std::uint32_t* uiCanvas()const{return m_hud.data();}
    int uiCanvasWidth()const{return m_hudW;}
    int uiCanvasHeight()const{return m_hudH;}
    int width() const { return m_width; }
    int height() const { return m_height; }
    std::string modelReport()const{auto report=m_weaponMesh.description+m_armsMesh.description+m_enemyMesh.description+m_waspMesh.description+m_bruteMesh.description+m_wardenMesh.description+m_mutantMesh.description+m_snatcherMesh.description+m_chimeraMesh.description+m_cursedMesh.description+m_minerMesh.description+m_pointerMesh.description+m_transformedMesh.description+m_barrelMesh.description+m_crateMesh.description+m_medkitMesh.description+m_shellsMesh.description+m_nineMesh.description+m_pumpMesh.description+m_compressorMesh.description+m_pipeMesh.description+m_gateMesh.description;for(auto&mesh:m_facilityMeshes)report+=mesh.description;return report;}
    void previewModel(int model,float angle);
    bool validate3D();
    static bool testPerformance();
    static bool testVisibility();
    static bool testGpuActors();
    void setGpuActorPreparation(bool enabled){m_gpuActorPreparation=enabled;}
    // Creatures through the actor stream (one light record a body, faces lit on the GPU), or each
    // face transformed, lit and uploaded on the CPU as before. Also the tune knob creature_stream.
    void setCreatureStream(bool enabled){m_creatureStream=enabled;}
    void setPanelCaching(bool enabled){m_panelCaching=enabled;}
    void setActorEmitCaching(bool enabled){m_actorEmitCaching=enabled;}
    static bool testCablePerformance();
    // Every Surface value and structure finish resolves to decodable textures.
    static bool testSurfaceSets(std::string* report=nullptr);
    static bool testHardware(bool glazingOnly=false);
    static bool testGameplayRendering();
    static bool testSceneReuse(std::ostream& report); // --each-test=scene-reuse: a game built where the last one was draws only its own content
    // Sparks and arcs (ElectricFx.cpp): an arc lights the wall beside it and lets it go, frames repeat, budgets hold.
    static bool testElectricRendering(std::ostream& report);
    // Every kind falls, comes apart and fades; squibs and debris draw on both back ends.
    static bool testGore(std::ostream& report);
    // The air's own stuff (Particles.cpp): what it remembers between frames, the last frame's count, and
    // the events a test or an inspection adds to the game's.
    ParticleMemory& particleMemory();
    static bool testHumanRagdoll(); // --each-test=human-ragdoll
    static bool testStarterCorpseHitch(); // --each-test=starter-corpse-hitch
    static bool testCorpseHitch(); // --each-test=corpse-hitch: approach a dense Chapter 2 corpse room and measure frame spikes
    static bool testSigns(std::ostream& report); // --sign-render-test
    static bool testPresentationResize();
    static bool testCreatureAnimation();
    static bool testProjection();
    // Store-low / run-high: Vulkan presents bilinear-upsampled atlases (1/2/4).
    static void setTexturePresentScale(int scale);
    static int texturePresentScale();
    static void setCrispTexels(bool crisp);
    static bool crispTexels();
    static void setPostProcessing(bool enabled,bool occlusionView=false);
    static bool postProcessing();
    // Per-pixel lamps with cube shadow maps on the static world (Vulkan only).
    static void setPixelLighting(bool enabled);
    static bool pixelLighting();
    // Light probes (LightProbes.h): baked indirect fill, crystal glow and reflection probes.
    // Off (--no-probes) both renderers fall back to the lamps' flat room bounce.
    static void setLightProbes(bool enabled);
    // Coloured glass colours the light through it (GlassLight.h). Off is for finding out what it costs.
    static void setGlassLight(bool enabled);
    static bool lightProbes();
    // Every map's probes bake again from the map as it stands (the builder's Rebake);
    // the probes in use stay until the new bake lands.
    static void rebakeLightProbes();
    // Probe bakes landed since the program started, and how long the last one took (ms).
    static unsigned lightProbeBakes();
    static double lastLightProbeBakeMs();
    // Close-up procedural detail layer on per-pixel-lit surfaces.
    // 0 off, 1 on, 2 debug: raw field, 3 debug: detail normal.
    static void setDetailLayer(int mode);
    static int detailLayer();
    // Temporal anti-aliasing in the window (headless captures stay exact).
    static void setTemporalAA(bool enabled);
    static bool temporalAA();
    static void setTiltShift(bool enabled);
    // Whose eyes see the dark (DarkVision.h). Auto: the player's in a window or a headset, a camera's in a capture.
    // Fresh and Adapted pin the player's (just in from the light; been here a while), Live lets a capture's run on game time.
    enum class DarkView {Auto,Off,Live,Fresh,Adapted};
    static void setDarkView(DarkView view);
    const DarkEyes& darkEyes()const{return m_eyes;}
    // Forced third person: the camera over Claire's right shoulder.
    static void setThirdPerson(bool enabled);
    static bool thirdPerson();
    static bool tiltShift();
    float gripError()const{return m_gripError;}
    Mesh::GripReport armsGripReport(int side)const{return m_armsMesh.gripReport(side);}
    // The pistol's fingers from the trigger and grip, metres (0 for any other hold).
    float pistolContact()const{return m_pistolContact;}
    // Shotgun hands on the gun (metres): mean of the left fingers' tip joints
    // from the pump's axis, of the right fingers' from the stock wrist's axis,
    // and the right index's tip joint from the trigger blade.
    struct ShotgunContact {float leftWrap=0,rightWrap=0,trigger=0;};
    ShotgunContact shotgunContact()const{return m_shotgunContact;}
    bool fpShotgunPosed()const{return m_fpShotgunPosed;}   // the last frame drew the pack's authored shotgun rig
    // The first-person torch's bracket (or, empty-handed, its wrist saddle) from
    // the nearest drawn face of what carries it, metres; -1 with no torch.
    float torchGap()const{return m_torchGap;}
    std::array<float,4> cleanupAttachmentErrors()const{return {m_cleanupReachError,m_cleanupFingerError,m_cleanupBarrelError,m_cleanupEdgeStretch};}
    // Inspection only: 1 = donor bake, 2 = composed layers, 3 = bind mesh,
    // 0 = final attachment (ordinary gameplay).
    void setCleanupInspectionStage(int stage){m_cleanupInspectionStage=stage;}
    std::uint64_t staticGeometryBuilds()const{return m_staticGeometryBuilds;}
    // Milliseconds a frame may spend baking a far chunk's fixture cells (the nearest 20 m always bake at once); 0 no limit.
    void setBuildBudget(double ms){m_buildBudgetMs=ms;}
    // The longest single bake since the last call: a near chunk's main cache, a far chunk, a fixture cell (ms).
    std::array<double,3> takeBakeWorst(){auto w=m_bakeWorst;m_bakeWorst={};return w;}
    // Faces buried where solids overlap (ShapeCulling.h) are left out when the map's geometry is
    // built; off draws every face, as builds before it did (the lab compares the two).
    void setFaceCulling(bool on){m_faceCulling=on;}
    bool faceCulling()const{return m_faceCulling;}
    // A world's last architecture pass: its solids, the time to index them and to clip faces,
    // faces cut or buried, and the triangles it drew (structures and map tiles).
    struct CullStats {double indexMs=0,clipMs=0,passMs=0;int pieces=0,facesCut=0,facesBuried=0;long long triangles=0;};
    CullStats cullStats(const void* world)const{auto it=m_cullStats.find(world);return it==m_cullStats.end()?CullStats{}:it->second;}
    // Every world drawn so far (a map and its neighbours), added up.
    CullStats cullStatsTotal()const{CullStats t;for(const auto& [w,s]:m_cullStats){t.indexMs+=s.indexMs;t.clipMs+=s.clipMs;t.passMs+=s.passMs;t.pieces+=s.pieces;t.facesCut+=s.facesCut;t.facesBuried+=s.facesBuried;t.triangles+=s.triangles;}return t;}
    // The next frame rebuilds every bake: a new scene may sit at the address the
    // last one had, with the same epoch, and must not inherit its buffers.
    // The culling stats are kept per world drawn, by address: a new scene starts them afresh, so an old
    // scene's worlds (or one reused at the same address) are not counted into its totals.
    void forgetScene();
    // Lamp shadow faces drawn so far (Vulkan); 0 on the software path.
    std::uint64_t shadowFacesDrawn()const;
    std::array<double,3> frameStages()const{return {m_sceneMs,m_submitMs,m_presentMs};}
    // The view model turned about center (view space) and seen from distance:
    // the defaults frame the shotgun and its arms; the pistol passes its grip, closer.
    void inspectRig(const Game& game,float yaw,float pitch,Point3 center={.12f,-.20f,.83f},float distance=1.3f);
private:
    friend class GpuRenderer;
    friend struct LabAccess; // the feature lab (src/lab) stages and measures scenes from inside
    std::unique_ptr<GpuRenderer> m_gpu;
    std::array<double,perf::Count> m_finishCosts{};
    double m_finishMs=0;   // the frame's assembly, timed on the worker
    std::unique_ptr<FrameWorker> m_animationWorker;std::unique_ptr<FrameWorker> m_discWorkers[2];   // the second pair draws the minimap's ends
    std::string m_gpuName;
    bool m_gpuFrame=false;
    bool m_gpuActorPreparation=true;
    bool m_creatureStream=true;
    bool m_panelCaching=true;
    bool m_actorEmitCaching=true;
    bool m_actorStreamWriting=true;
    struct PanelRaster {
        std::array<int,6> key{};
        std::uint64_t textureGeneration=0;
        std::vector<std::uint32_t> pixels;
    };
    // Bounded retained decoration only; live text, meters and prompts draw over it.
    std::array<PanelRaster,16> m_panelRasters;
    size_t m_nextPanelRaster=0;
    bool m_vrRendering=false;
    // This frame's camera (Game::view): the player, or a locker's path in or out.
    Player m_view;
    // The grade the view has now (World::displayGrade eased), where and when it was last set; below zero: not yet.
    // The player's eyes, the strength they have here (eased from zone to zone), and the light on them where nothing meters.
    DarkEyes m_eyes;float m_eyeStrength=-1,m_eyesAt=0,m_eyeLight=0,m_eyeLightAt=-1;
    float m_residue=0; // the ambient true darkness leaves this frame (DarkVision.h darkResidue); 0 without a graphics card
    // The room's darkness as laid on here. The vertex shader takes the ambient away too, and twice would leave a prop
    // blacker than its wall; with eyes to see it, that is left to the shader.
    float ownDarkness(const Game& game)const{return m_residue>0&&m_pixelLighting?0.f:std::min(game.darkness(),1.f-m_residue);}
    float m_grade=-1,m_gradeX=0,m_gradeY=0;std::chrono::steady_clock::time_point m_gradeAt{};
    bool m_vrReuseScene=false; // second eye: replay the first eye's geometry
    // The VR avatar (game/Avatar.h, docs/Systems/avatar.md): her body from the first-person body pass (legs and
    // torso, leaned and turned by the solve), her arms (the viewmodel's, resource 111) bent by two-bone IK onto
    // the tracked hands with the tracked finger curls, the gun in her hand and the holstered guns on her back and
    // hip. The pose and its solve are made once a frame (the first eye) and drawn from there.
    void drawTrackedHands(const Game& game);
    AvatarPose m_vrPose;AvatarSolve m_vrSolve;bool m_vrPoseReady=false;
    Point3 m_vrCardAnchor{};double m_vrCardClock=-1;float m_vrStatusTime=0;int m_vrStatusKey=-1;bool m_vrForeEndMeasured=false;
    // m_vrScripted: renderVrScripted's frame (the VR drawing through the desktop camera). m_vrGunMeasured: the
    // guns' working points have been measured from the meshes and handed to the game (VrGunDraw.cpp).
    bool m_vrScripted=false,m_vrGunMeasured=false,m_vrViewSet=false;Player m_vrView;
 public:
    // The VR drawing (her body, arms, the gun in the hand, a magazine or shell in the other) from the active
    // VrRuntime, a scripted pose (VrRuntime::script) without a headset, drawn through the desktop camera, which
    // the game has put at the scripted head: the lab's VR captures.
    // view: another camera to look from (an onlooker beside her), the body still posed from the scripted head.
    void renderVrScripted(const Game& game,const Player* view=nullptr);
    // The Remington model point in the VR gun frame (right, up, back; the grip in the fist, the muzzle at -z).
    static Point3 vrShotgunPoint(const Mesh& mesh,Point3 model);
    // A gun mesh's working points in the VR gun frame (Game::VrGunGeometry), measured from its parts.
    static Game::VrGunGeometry measureVrGun(const Mesh& mesh,bool pistol);
    // The MAC-11's (mac11.fbx, resource 3353): the muzzle, the receiver's sights, the right-side port, the long
    // magazine's well and line, the cocking knob (slideRear).
    static Game::VrGunGeometry measureVrMac(const Mesh& mesh);
    // --vr-test: the game's gun points agree with the meshes as the VR hands draw them; the sights over the bore.
    static bool testVrGunGeometry(std::ostream& report);
    // The arm rig posed on a solve (shared by the drawing and --vr-test): its shoulders' middle in rig space and
    // the game metres per rig unit, for rigToWorld.
    struct VrRig {Point3 mid{};float scale=1;};
    static VrRig poseVrArms(Mesh& arms,const AvatarSolve& solve);
    static Point3 rigToWorld(const VrRig& rig,const AvatarSolve& solve,Point3 q){const Point3 d=q-rig.mid;return solve.shoulders+(solve.torsoLeft*d.x+solve.torsoUp*d.y+solve.torsoForward*d.z)*rig.scale;}
    // --vr-test: the avatar's arms on scripted poses reach the hands, turn to their frames, bend the elbows out
    // and down, close the fingers as tracked; writes vr-avatar-arms.obj (the arms and body points) beside it.
    static bool testVrAvatar(std::ostream& report);
    // The lab's engine.vr-bench (no headset): one eye of the Quest (1596 x 1708) drawn headless by Vulkan at
    // render scales 1, 0.9, 0.8 and 0.7, ms a frame (the scene built, drawn and read back), into the report.
    static bool benchVrEye(std::ostream& report);
 private:
    bool m_environmentInspection=false,m_livePainting=false,m_filmPortrait=false;
    bool m_editorMapDiagnostics=false;
    std::uint64_t m_diagnosticsGame=0;
    unsigned m_diagnosticsRevision=0;
    int m_diagnosticsLevel=-1;
    bool m_diagnosticsAudited=false;
    ai::NodeGraph m_debugNavigation;
    std::vector<MapHealthIssue> m_mapIssues;
    bool m_staticGeometryBuild=false;
    std::vector<char> m_chunkFar;
    std::vector<Structure> m_roomOccluders;   // the camera room's big solids, in world space: what stands between you and next door
    struct LampMounts{std::uint64_t key=0;std::vector<float> height;};std::array<LampMounts,Game::MaxChunks> m_lampMounts;
    struct MapKey{std::uint64_t stamp=0,key=0;int age=0;};std::array<std::array<MapKey,2>,Game::MaxChunks> m_mapKeys;   // each map's bake key, near and far (Scene3D drawScene)
    struct LampRoofs{std::uint64_t stamp=0;int age=0;std::vector<float> height;};std::array<LampRoofs,Game::MaxChunks> m_lampRoofs;
    struct LampRest{float power=-1,since=0,hold=.75f;};std::array<std::vector<LampRest>,Game::MaxChunks> m_lampRests;
    int m_buildWarm=12;std::array<double,3> m_bakeWorst{};
    double m_buildSpentMs=0,m_buildBudgetMs=8; // static-cache bake time this frame / what a frame may spend on cells far from the player (0: no limit)
    bool m_farChunk=false; // drawScene is drawing a chunk beyond Game::fullDetailRange(): its far LOD, no per-frame extras
    // Static caches bake ambient only; Vulkan adds lamps per pixel.
    bool m_pixelLighting=false;
    // Per vertex of the next triangle3D in a per-pixel static bake: the height of
    // the open-air point that joins the face to its lamps' rooms (bounce light,
    // scene.frag). NoBounceAir: the shader takes the point in front of the face.
    static constexpr float NoBounceAir=-1.e9f;
    std::array<float,3> m_triangleAir{NoBounceAir,NoBounceAir,NoBounceAir};
    // The CPU rasteriser's wetness for the next triangle (Wetness.h, the map's mask at its corners; 0 dry).
    float m_triangleWet=0;
    std::uint64_t m_staticGeometryBuilds=0,m_propGeometryBuilds=0,m_breakableGeometryBuilds=0;
    bool m_faceCulling=true;std::unordered_map<const void*,CullStats> m_cullStats;std::uint64_t m_trianglesSubmitted=0;
    // Per world drawn (a map and its neighbours each have theirs): the key it was built for, and it.
    std::unordered_map<const void*,std::pair<std::uint64_t,std::shared_ptr<cull::CullIndex>>> m_cullIndexes;
    float m_emissionScale=1.f;
    double m_sceneMs=0,m_submitMs=0,m_presentMs=0;
    bool m_poseReady=false;
    struct TextureGeneration {
        static std::uint64_t next(){static std::atomic<std::uint64_t> counter{1};return counter.fetch_add(1,std::memory_order_relaxed);}
        std::uint64_t value=next();
        TextureGeneration()=default;
        TextureGeneration(const TextureGeneration&):value(next()){}
        TextureGeneration& operator=(const TextureGeneration& other){if(this!=&other)value=next();return *this;}
        TextureGeneration(TextureGeneration&& other)noexcept:value(other.value){other.value=next();}
        TextureGeneration& operator=(TextureGeneration&& other)noexcept{if(this!=&other){value=other.value;other.value=next();}return *this;}
    };
    // GPU atlases are immutable after prepare/first submit; updateDynamic is
    // the explicit exception for dynamic colour pixels. Copies own a fresh
    // generation, while moves transfer it with the uploaded pixel allocation.
    struct Texture { int width=0, height=0; std::vector<std::uint32_t> pixels; bool clampEdges=false; std::vector<std::vector<std::uint32_t>> mips; bool additive=false; std::vector<std::vector<Point3>> normalLevels; std::vector<std::uint8_t> relief; float parallaxScale=0; float glossStrength=0; std::vector<std::uint32_t> emission; bool transparent=false; TextureGeneration generation;
        // A dado band: drawn once over its first `band` metres above the floor, `above` over the rest of the face.
        float band=0; const Texture* above=nullptr; bool liquid=false;
        // sortSlot: the place in the GPU's material order kept for a texture decoded later than
        // start-up (a library texture), so batches draw in the order they did when all were eager.
        std::uint32_t sortSlot=0;
        // polish (0..1): how sharply the surface mirrors the room (reflection probes and SSR), apart
        // from its lamp highlight (glossStrength). Metal (0..1): reflects strongly face-on, tinted by
        // its own colour (post.frag). crystal: a resonance crystal's glowing body, shaded as lit
        // mineral with the glow in its cores (scene.frag).
        float polish=0,metalness=0; bool crystal=false;
        // The physically based material (Materials.h): its class and the surface map derived from the
        // albedo, one 0xAABBGGRR texel per albedo texel (R roughness, G metalness, B cavity). Both
        // renderers shade from it; empty: the finish above (glossStrength, metalness) stands in.
        std::uint8_t material=0; std::vector<std::uint32_t> surfaceMap;
        // soft: a particle atlas (Particles.cpp). Its cards take their opacity, the depth over which they
        // fade into what lies behind them and their flipbook blend from m_card, not from the texels alone.
        // soft and additive together: a soft light card (a light shaft's, Scene3D.cpp): added to what lies
        // behind it, its texels' alpha times m_card's opacity times its corners' light (their fade).
        bool soft=false;
        // A made material that wants the world's coordinates (1) or no stretching on slopes (2).
        std::uint8_t mapping=0; };
    // How the next particle card is drawn (with a soft texture): opacity times its texels' alpha, faded
    // over `soft` metres where it nears what lies behind it, and blended `blend` of the way toward the
    // flipbook's next frame, `step` across the atlas. grazing (a soft light card): faded out as it turns
    // edge-on to the eye, so a flat card never reads as a plane.
    struct VesselLook {Point3 centre{},axis{0,0,1},normal{0,0,1};float height=0,radius=0,plane=0;int shape=0,liquid=0;float stir=0,froth=0,coat=0;};
    struct CardLook {float opacity=1,soft=0,blend=0,step=0,grazing=0;
        // Liquid the graphics card traces for itself (scene.frag, surface codes 7 and 8), in camera space. vessel: what a
        // bottle holds. radius: a run of liquid across u (bead: a drop), this many metres thick from its middle.
        const VesselLook* vessel=nullptr;float radius=0;bool bead=false;int liquid=0;
        bool tint=false;};   // clear glass that brings its colour and nothing else
    struct NormalLighting {std::array<Point3,2> directions{};std::array<float,2> weights{};Point3 surfaceNormal{};};
    // A wall made of some rows of another (its clean part), which stacks on itself for as high as the hall goes.
    static Texture wallRows(const Texture& from,int first,int last,bool mirror);
    static void attachNormal(Texture& texture,int resource,bool greenUp=true,float reliefScale=.012f);
    // A lamp fitting's glowing texture with its emission in the lamp's tone
    // (cached per texture and tone, so each stays one GPU material).
    std::unordered_map<std::uint64_t,Texture> m_lampFaces;
    const Texture& lampFace(const Texture& base,Point3 tone);
    // Map format 2 looks (EntityTraits: tint=, emissive=): `base` multiplied by the tint (mips
    // too) and, with a glow, lit by its own colour. Cached by base and look, like lampFace.
    std::unordered_map<std::uint64_t,Texture> m_lookFaces;
    // Out of memory for a moment, or the driver went away and came back: the card is asked again, three times, a little later
    // each time. Until then it is the slow picture. It used to be the slow picture for the rest of the evening.
    void* m_gpuWindow=nullptr;int m_gpuLosses=0;std::chrono::steady_clock::time_point m_gpuAsk{};
    void loseHardware(const char* why,const Game& game),askHardwareAgain();
  public:
    static inline bool dropHardware=false;   // the lab's: the next frame fails
  private:
    const Texture& lookFace(const Texture& base,const EntityTraits& look);const Texture& glowFace(const Texture& base,int rgb);
    // The sheet a part of `model` is drawn with under `look`: texture= swaps in another
    // model's sheet, then the tint and glow apply. No look: facilityTexture itself.
    const Texture& lookedTexture(int model,int part,const EntityTraits* look);
    static void deriveSurfaceNormal(Texture& texture,float strength);
    // Give a texture its material class: a micro-normal from its luminance if it has no normal map,
    // its surface map, and its albedo brought to the class's physical range (Materials.h).
    static void applyMaterial(Texture& texture,int material,const char* name);
    // The same for many textures at once, on every core (each texture is independent).
    struct MaterialJob {Texture* texture;int material;std::string name;};
    static void applyMaterials(std::vector<MaterialJob>& jobs);
    static Point3 sampleNormal(const Texture& texture,float u,float v,float lod);
    bool testNormalMapping();
    Texture m_vrWristTexture;
    // Alyx-style VR displays: health on the back of the left hand, the load on
    // the gun, and area titles and subtitles floating ahead (additive glass).
    Texture m_vrHealthTexture,m_vrAmmoTexture,m_vrTitleTexture,m_vrCaptionTexture,m_vrRateTexture,m_vrFrameTexture;std::string m_vrRateShown;int m_vrRateFrames=0;
    int m_vrHealthShown=-1,m_vrAmmoShown=-1;float m_vrTitleShown=-1;std::string m_vrCaptionShown;
    Texture m_muzzleFlash;
    Texture m_water,m_coastWater;
    // Standing water (WaterVolume::murk): the coolant greyed and darkened, nearly opaque.
    Texture m_murkWater;
    Texture m_terrainDirt,m_terrainRock,m_coastSand,m_coastRock;
    Texture m_ashfallSky,m_coastSky;
    // Selected MAP sky from SkyboxCatalog (paid panoramas lazy-loaded by resource).
    Texture m_mapSky;int m_mapSkyResource=0;
    Mesh m_consoleMesh{240};
    Texture m_consoleTexture;
    std::array<Texture,3> m_hazmatTextures;
    std::vector<RagPoint> m_hazmatPose,m_suitPose;
    std::array<RagPoint,Ragdoll::Count> m_hazmatPoseJoints{};
    bool m_hazmatPoseValid=false;
    Texture m_blood;
    // What a creature leaves: its body where it fell (Carcass), the wounds on it, and the blood its
    // stumps throw. Kept by level and slot, rebuilt from the creature's own death clock when asked.
    // `published`: the clock of the pose last put in the game's book (Game::corpsePoses) for the save.
    struct Remains {std::uint64_t signature=0;float seen=0,rayClock=0,published=-1;int serial=-1,woundsSeen=0;Vec2 at{};Point3 pool{};bool pooled=false,publishedAsleep=false;
     // A wound: the face it is on and where on it, which side shows, and the faces round it that carry its mark.
     struct Wound {int face=0;float side=1,size=.06f,b1=.33f,b2=.33f;std::vector<int> patch;};std::vector<Wound> wounds;Carcass carcass;};
    std::unordered_map<std::uint64_t,Remains> m_remains;float m_remainsClock=0;
    // A dead man: his mesh as a body (Carcass) that falls from where he died, rolls off what it lies
    // over and comes to rest, and the face of the posed mesh each of its faces is. Kept by actor emit
    // slot; `base` is the session time he died at, for a fall that is still being watched.
    // `rayClock`: the newest round already put into him (the killing round lands on the part it hit).
    // `published`: the clock of the pose last put in the game's book (Game::corpsePoses) for the save.
    // `laid`: where he was laid into the world when his body was made (x, y, z, yaw), kept with his pose for the save.
    struct Corpse {std::uint64_t signature=0,warmFrame=0;float seen=0,base=0,rayClock=-1e30f,lastSeen=0,published=-1;bool live=false,publishedAsleep=false;std::array<float,4> laid{};std::vector<int> faces;Carcass carcass;
     // Its map; moved: taken hold of (here or by another player), so it is never made again from where he now is
     // reckoned to lie; owed: the clock a body running with the frame has been asked up to.
     int level=-1;bool moved=false;float owed=0;int downs=0;};
    // Getting up (game/GetUp.cpp): the last a ragdoll was seen of, which the clip starts from.
    struct Rising {std::vector<std::array<Point3,3>> from;float seen=0;};std::unordered_map<std::uint64_t,Rising> m_risings;void retireRisen(const Game& game);
    // A body's pose into the game's book (what a save keeps), when it has moved since; and back out of it after a load.
    static void publishPose(const Game& game,bool creature,int level,std::uint64_t slot,std::uint64_t signature,const Carcass& carcass,float& published,bool& publishedAsleep,const std::array<float,4>& laid={});
    static bool restoreSaved(const Game& game,bool creature,int level,std::uint64_t slot,std::uint64_t signature,Carcass& carcass);
    std::unordered_map<std::uint64_t,Corpse> m_corpses;float m_corpseClock=0;size_t m_corpseWarmCursor=0;
    // The hand on a body (BodyGrabView.cpp): the press answered, what is held (or was, while it settles and is still
    // sent to the match), and the newest pose of another player's drag put on each body.
    struct GrabView {std::uint32_t serial=0;bool holding=false,creature=false;int level=0,section=-1;std::uint64_t slot=0;Point3 local{},was{};float clock=0,owed=0,snagged=0,sent=0,tail=0;};
    GrabView m_grabView;std::map<std::pair<bool,std::uint64_t>,std::uint32_t> m_followed;
    void updateBodyGrab(const Game& game);
public:
    static bool testBodyDrag();
private:
    Carcass* findBody(bool creature,std::uint64_t slot);
    // One shared render-frame budget, not a separate allowance per body, chunk or draw call.
    bool m_corpseBudgetActive=false;
    double m_corpseWorkMs=0;
    int m_corpseBuilds=0,m_corpseSteps=0;
    std::uint64_t m_corpseFrame=0;
    static constexpr double CorpseBudgetMs=3.;
    static constexpr int CorpseBuildLimit=1,CorpseStepLimit=24,CorpseWatchedLimit=12;
    int m_corpseWatched=0; // ticks paid this frame to falls being watched, apart from the shared budget
    bool corpseBuildAllowed()const{return !m_corpseBudgetActive||(m_corpseBuilds<CorpseBuildLimit&&m_corpseWorkMs<CorpseBudgetMs);}
    void advanceCorpse(Carcass& carcass,const World& world,float target,bool watched=false);
    Corpse* humanCorpse(const Game& game,const World& w,int level,const ActorTrack& track,const ActorPose& pose,int actor,std::uint64_t slot,bool eager=true);
    // What a body on `level` near `centre` can lie on or be shoved by that the world does not hold: the
    // level's props, and the player, creatures and men moving about (not `selfActor`, the man himself).
    void corpseLands(const Game& game,int level,Point3 centre,float radius,Carcass& body);
    void corpseSolids(const Game& game,int level,Point3 centre,float radius,int selfActor,std::vector<Carcass::Solid>& out);
    // Where each mover was last seen (player 0, creatures 1<<32|i, men 2<<32|i), for its velocity.
    struct Mover {Point3 at{},velocity{};float time=-1;};std::unordered_map<std::uint64_t,Mover> m_movers;
    // Plant physbones (Foliage.h): every cutout plant baked into a static cache has a slot; the springs
    // near the eye are stepped each GPU frame and handed to scene.vert with the wind.
    PlantBones m_plants;std::unordered_map<int,bool> m_plantModels;
    bool plantModel(int model);
    static bool hangingPlant(int model);
    void updatePlants(const Game& game);
    void sendWater(const Game& game);std::uint64_t m_waveSerial=0;std::map<int,std::pair<std::uint64_t,std::vector<SeaWindow>>> m_seaWindows;
    // A man's body model cut into the parts he bends at (Humanoid.h), once per model; civilians by their arm joints.
    static const humanoid::Labels& humanParts(const Mesh& mesh,int civilianBody);
    std::vector<HitBurst> m_goreBursts;
    std::shared_ptr<ParticleMemory> m_particleMemory;
    // A headless man's neck (where the stump is, and the way the neck runs), by actor emit slot, kept for frames
    // whose body replays a cached emit; and how many of its stump's pumps have been thrown.
    std::unordered_map<std::uint64_t,std::array<Point3,2>> m_neckStumps;std::unordered_map<std::uint64_t,int> m_neckPulses;
    // 0..1: how far the geometry being drawn has dissolved (a corpse on its way out).
    float m_dissolve=0;
    CardLook m_card;
    // The inside of a cut: red, and the green of the things that bleed it.
    static constexpr std::array<std::array<int,3>,size_t(Fluid::Count)> fluidTint{{{118,14,18},{190,204,78},{52,126,138},{66,56,44}}};
    std::array<Texture,size_t(Fluid::Count)> m_stump;
    std::array<std::array<std::vector<Texture>,size_t(BloodJob::Count)>,size_t(Fluid::Count)> m_bloodDecals;
    const Texture& bloodDecal(Fluid fluid,BloodJob job,unsigned pick)const{const auto&set=m_bloodDecals[size_t(fluid)][size_t(job)];return set[pick%set.size()];}
    std::vector<MeshTriangle> m_creaturePose;
    struct CreatureStance {Point3 range{};float scale=1;};
    // A creature's mesh in level space as it stands now, or (corpse) as it stood when it died.
    const World* m_poseWorld=nullptr;std::array<handholds::Hold,4> m_crawlHolds{};   // the ground under a crawler while it is posed, and where that put its hands
    const struct AnimPose* m_heldPose=nullptr;   // an authored animation's joints, while its creature or person is posed
    CreatureStance poseCreatureMesh(const Enemy& e,float elapsed,bool corpse,std::vector<MeshTriangle>& out);
    std::array<Texture,size_t(CreatureKindCount)> m_bloodVariants;
    Mesh m_pumpMesh{140},m_compressorMesh{142},m_pipeMesh{144},m_gateMesh{146};
    Texture m_pumpTexture,m_compressorTexture,m_pipeTexture,m_gateTexture,m_pressureWall,m_pressureFloor,m_pressureMetal;
    Texture m_transferSign,m_pumpSign,m_controlSign,m_surfaceSign,m_liftSign,m_liftDispatch;
    Texture m_feedSign,m_returnSign;
    // The two door notices (freight suspended, utilities permit): Door.sign-CampaignChunkCount.
    std::array<Texture,3> m_noticeSigns;
    std::array<Texture,3> m_paperProps; // Readable::Letter, Note, Sticky
    // Door header plates of authored maps, one per HUD zone name (lazy).
    std::array<Texture,3> m_serviceAreaSigns;
    Texture m_wall, m_floor, m_metal, m_serviceFloor, m_serviceCeiling, m_arms,m_officeCarpet,m_framePaint;
    // The default concrete as a floor (sealed: satin), apart from m_concrete on walls and blocks (raw).
    Texture m_concreteFloor;
    Texture m_yellowSteel,m_redSteel,m_paleSteel,m_panelSteel;
    std::array<Mesh,6> m_clutterMeshes{Mesh{151},Mesh{153},Mesh{155},Mesh{157},Mesh{159},Mesh{161}};
    std::array<Texture,6> m_clutterTextures;
    Texture m_weaponTexture,m_enemyTexture;
    Mesh m_weaponMesh{109},m_armsMesh{111},m_enemyMesh{110};
    // Claire's arms on the RetroWeaponPack's animated shotgun rig, baked by
    // tools/player/build_claire_fp_shotgun.py: clips posed by name, the gun
    // carried by its baked reference points. m_fpShotgunPosed: this frame used it.
    Mesh m_fpShotgun{2313};bool m_fpShotgunPosed=false;float m_fpPush=0,m_fpDrop=0;
    // The MAC-11 the same way on the pack's pistol rig (tools/player/build_claire_fp_mac11.py):
    // gun_*, mag_* and knob_* points carry its frame, its magazine and its cocking knob.
    Mesh m_fpMac{3359};bool m_fpMacPosed=false;
    Mesh m_fpRifle{3393},m_sniperFpMesh{3392};mutable bool m_fpRifleActive=false;mutable float m_fpAimPrev=0;   // the sniper rifle: the pack's rifle rig and the rifle in the MAC-11's frame (the MAC-11 paths carry both)
    bool m_kitView=false;
    std::unique_ptr<Mesh> m_kitArms,m_kitShotgun,m_kitMac,m_kitRifle;
    Mesh& armsMesh(){return m_kitView&&m_kitArms?*m_kitArms:m_armsMesh;}
    const Mesh& armsMesh()const{return m_kitView&&m_kitArms?*m_kitArms:m_armsMesh;}
    Mesh& shotgunRig(){return m_kitView&&m_kitShotgun?*m_kitShotgun:m_fpShotgun;}
    const Mesh& shotgunRig()const{return m_kitView&&m_kitShotgun?*m_kitShotgun:m_fpShotgun;}
    Mesh& macRig(){return m_kitView&&m_kitMac?*m_kitMac:m_fpMac;}
    const Mesh& macRig()const{return m_kitView&&m_kitMac?*m_kitMac:m_fpMac;}
    Mesh& rifleRigMesh(){return m_kitView&&m_kitRifle?*m_kitRifle:m_fpRifle;}
    const Mesh& rifleRigMesh()const{return m_kitView&&m_kitRifle?*m_kitRifle:m_fpRifle;}
    const Mesh& fpRig()const{return m_fpRifleActive?rifleRigMesh():macRig();}
    float m_tpBack=0,m_tpTime=-1;
    // Third person, standing still: her body trails the look and steps round
    // with a 90-degree turn clip once it falls more than ~60 degrees behind.
    struct Sag {float down=0,at=-1;};std::unordered_map<std::uint64_t,Sag> m_sags;   // whose hips are down, how far, and when (drawActor)
    PlayerFeet m_bodyFeet;   // the local player's (Feet.h)
    float m_tpBodyYaw=-1e9f,m_tpYawTime=-1,m_tpTurnStart=0,m_tpTurnLength=1;int m_tpTurnClip=-1,m_tpTurnSign=0;
    std::array<float,4> m_turnYaw{};bool m_turnYawReady=false;   // world yaw each turn clip (28-31) turns her, measured once   // third-person camera distance, eased out after a wall pulls it in
    // The world's light where she stands (six world directions and their
    // brightness, the probe her body and every prop is lit by): the arms and gun
    // take it, so they light like the world they are in.
    std::array<Point3,6> m_handNormals{};std::array<float,6> m_handLight{};bool m_handLightReady=false;
    struct FpClip{const char*name;float phase;};FpClip fpShotgunClip(const Game&game)const;
    Point3 fpShotgunPoint(Point3 remington,bool pump)const;
    // The MAC-11's clip for this moment (the reload's frames mapped from the game's
    // progress, tactical or from empty), and a point of the MAC-11 (its model metres)
    // carried by the frame (0), the magazine (1) or the knob (2) into view space.
    FpClip fpMacClip(const Game& game)const;FpClip fpRifleClip(const Game& game)const;
    Point3 fpMacPoint(Point3 mac,int part)const;
public:
    // What the first-person MAC-11 drew last frame (view space, metres): the
    // magazine's centre and the gun's, the knob's travel back and the hands'
    // distance from the grip and the magazine. --feature=mac11 reads it.
    struct MacReport {bool drawn=false;Point3 magazine{},grip{},muzzle{};float knobBack=0,rightGrip=0,leftMagazine=0;const char* clip="";float phase=0;};
    const MacReport& macReport()const{return m_macReport;}
private:
    MacReport m_macReport;
    Mesh m_waspMesh{114},m_bruteMesh{116},m_wardenMesh{242},m_mutantMesh{272,"",274},m_snatcherMesh{2126,"",2128},m_chimeraMesh{2129,"",2131},m_cursedMesh{2441,"",2443},m_minerMesh{3430,"",3432},m_pointerMesh{3510,"",3512};
    std::map<unsigned,Texture> m_eyeShine; // a glint per colour (Scene3D.cpp shineEyes)
    // The Transformed's other bodies, in TransformedBody order.
    std::array<Mesh,3> m_transformedBodies{Mesh{3513,"",3515},Mesh{3516,"",3518},Mesh{3519,"",3521}};std::array<Texture,3> m_transformedSheets;
    Mesh& creatureMesh(const Enemy& e){return e.model()>=0?m_transformedBodies[size_t(e.model())]:this->*creatureVisuals[size_t(e.kind)].mesh;}
    const Texture& creatureSheet(const Enemy& e)const{return e.model()>=0?m_transformedSheets[size_t(e.model())]:this->*creatureVisuals[size_t(e.kind)].texture;}
    // The transformed: the Worker's body (277) on its own six baked clips.
    Mesh m_transformedMesh{277,"",2185};
    Mesh m_workerMesh{277,"",278};
    std::array<Texture,3> m_workerTextures;
    // Claire, the player's body (2300 on its fourteen clips 2301) and her ten
    // materials, by FBX material order: skin (SOCKS.png), belts, shorts, boots,
    // vest, skirt, jacket, mask, eyes, hair.
    Mesh m_claireMesh{2300,"",2301,2312};
    std::array<Texture,10> m_claireTextures;
public:
    // A player body (docs/Systems/player-body.md): 0 Claire, 1 the Limitator, 2 Leon, as
    // Settings::character and RemotePlayer::character choose. Its mesh is posed
    // by clips in ClaireOutside::Clip order (Mesh::poseCreature, or a ClaireOutside
    // of the caller's own: prepare, compose, publish) and drawn face by face with
    // faceTexture, mirrored as the local body is (+X is the body's left). The
    // viewmodel's and the VR avatar's arms take armTextures, by claireMaterial.
    // A Leon whose files are missing or do not load is the Limitator, and a Limitator's is Claire (character 0).
    struct PlayerBody {
     int character=0;
     Mesh* mesh=nullptr;
     std::vector<const Texture*> faceTexture;                  // per face of mesh->triangles
     std::vector<unsigned char> faceHidden,headFace,eyeFace;   // first person leaves it out (head, hair, arms); above the neck; the eyes or the mask's front (its facing)
     float headHeight=.93f;                                    // the head's centre as a share of the bind height
     const std::array<Texture,10>* armTextures=nullptr;        // the arms' textures, in Claire's material order
    };
    PlayerBody& playerBody(int character);
private:
    // The Limitator (Settings::character 1): his FBX (2290) on his 40 clips
    // (2291, kept as bones and skinned on load: SkeletalBank.h) and his two
    // materials (2293 body, 2294 head). His mesh loads the first time he is
    // asked for; his arm textures dress the viewmodel's and the VR avatar's arms.
    std::unique_ptr<Mesh> m_limitatorMesh;bool m_limitatorFailed=false,m_limitatorTexturesReady=false;
    std::array<Texture,2> m_limitatorTextures;std::array<Texture,10> m_limitatorArmTextures;
    // Leon (Settings::character 2): his FBX (2270) on his 40 clips (2271, anchors 2272) and his four flat
    // materials (2273-2276: fur, inner ear and pads, black, metal). The viewmodel's and the VR avatar's arms are
    // Claire's arms in his fur.
    std::unique_ptr<Mesh> m_leonMesh;bool m_leonFailed=false,m_leonTexturesReady=false;
    std::array<Texture,4> m_leonTextures;std::array<Texture,10> m_leonArmTextures;
    std::unique_ptr<Mesh> m_kitMesh;
    bool m_kitFailed=false,m_kitTexturesReady=false;
    std::array<Texture,2> m_kitFpTextures;std::array<Texture,4> m_kitTextures;
    std::array<Texture,10> m_kitArmTextures;
    std::array<PlayerBody,4> m_playerBodies;
    void classifyPlayerBody(PlayerBody& body);
    // The body the local player wore last frame: a change re-makes its outside
    // poser, turn measures and blends.
    int m_localCharacter=-1;
    // The lab's view of the body: when collecting, each face drawn this frame (its index, world corners).
    struct DrawnBodyFace{size_t face;std::array<Point3,3> p;};bool m_collectBodyFaces=false;std::vector<DrawnBodyFace> m_drawnBodyFaces;
    int m_bodyStance=-1,m_bodyTransitionClip=-1;float m_bodyTransitionStart=0,m_bodyTransitionLength=1,m_bodyTransitionRange=1;
    // The clip it last showed and the one it is blending from (.2 s).
    int m_bodyClip=-1,m_bodyFromClip=-1;float m_bodyFromPhase=0,m_bodyBlendStart=-1,m_bodyLastElapsed=-1;
    std::vector<MeshTriangle> m_bodyFrom;
    // Claire from outside (ClaireOutside.h): her layered, aimed pose, the hold it
    // blends from, the last hit and landing it reacts to, and what it measured.
    ClaireOutside m_claireOutside;int m_outsideKey=-1;float m_outsideBlendStart=-1,m_outsideHitStart=-1e9f,m_outsideDamage=0,m_outsideAir=0,m_outsideLandStart=-1e9f,m_outsideAimPitch=0,m_outsideAimYaw=0,m_outsideYaw=0;
    ClaireOutside::Report m_outsideReport;
public:
    const ClaireOutside::Report& claireOutsideReport()const{return m_outsideReport;}
    static bool testThirdPerson();
    static int thirdPersonInspection();   // --third-person-inspection: frames of her from outside into tp-frames/
private:
    // Inspection: film the player's body from outside, the camera this far
    // away at this bearing from her facing (0 off). Her head and arms show.
    float m_bodyOrbit=0,m_bodyOrbitYaw=0;
    // This frame films her from outside (orbit or third person): whole body, gun in hand.
    bool m_bodyOutside=false;float m_bodyDeathStart=-1;
public:
    void setBodyOrbit(float distance,float yaw){m_bodyOrbit=distance;m_bodyOrbitYaw=yaw;}
private:
    // Research staff (ActorVisual::Scientist..LabTech), each baked with the
    // Worker's six clips and its own hand anchors. A lab coat is one material;
    // the light suit wears the Worker's gloves and boots (the pack ships the
    // same two textures for both suits) with its own body and respirator.
    std::array<Mesh,5> m_staffMeshes{Mesh{693,"",694,695},Mesh{697,"",698,699},Mesh{701,"",702,703},Mesh{705,"",706,707},Mesh{709,"",710,711}};
    std::array<Texture,6> m_staffTextures; // four lab coats, light suit body, respirator
    // civilianActorBody: 0 the Worker, 1-5 the staff.
    Mesh& civilianMesh(int body){return body>0?m_staffMeshes[size_t(body-1)]:m_workerMesh;}
    const Texture& civilianTexture(int body,int material)const;
    Mesh m_cleanupMesh{303,"",304};
    Mesh m_cleanupEngineer{308,"",309},m_cleanupSharpshooter{313,"",314};
    Mesh m_cleanupHeavy{318,"",319},m_cleanupMedic{323,"",324},m_cleanupRusher{328,"",329};
    Mesh m_cleanupInvestigator{cleanupBodyResources(6).mesh,"",cleanupBodyResources(6).animation};
    Mesh m_cleanupIncinerator{cleanupBodyResources(7).mesh,"",cleanupBodyResources(7).animation};
    Mesh m_cleanupRiot{cleanupBodyResources(8).mesh,"",cleanupBodyResources(8).animation};
    // Indexed by cleanupActorBody.
    std::array<Mesh*,kCleanupBodies> cleanupMeshes(){return {&m_cleanupMesh,&m_cleanupEngineer,&m_cleanupSharpshooter,&m_cleanupHeavy,&m_cleanupMedic,&m_cleanupRusher,&m_cleanupInvestigator,&m_cleanupIncinerator,&m_cleanupRiot};}
    Mesh m_engineerDrone{333,"",334};
    Texture m_droneTexture,m_handgunTexture,m_flamerTexture;
    Mesh m_handgunMesh{337},m_flamerMesh{7327};   // the flamethrower: metres, the grip at the origin, +z the muzzle
    // The MAC-11 (its model: metres, the grip's top at the origin, +z the muzzle,
    // +x its left; MacMagazine part 8, MacBolt the knob part 9), its .380 box and
    // the brass both pistols throw (tools/player/import_mac11.py).
    Mesh m_macMesh{3353},m_macAmmoMesh{3355},m_brassMesh{3357},m_rifleAmmoMesh{3394},m_rifleCaseMesh{3396},m_rifleRoundMesh{3397};   // the .308 case and round share brass.png
    Mesh m_sniperMesh{3390};Texture m_sniperTexture;   // the rifle (tools/player/import_sniper.py), in the Remington's frame so the shotgun clips carry it
    Texture m_macTexture,m_macAmmoTexture,m_brassTexture,m_rifleAmmoTexture;
    std::array<std::array<Texture,2>,kCleanupBodies> m_cleanupTextures;
    std::array<std::array<std::array<Point3,3>,2>,kCleanupBodies> m_cleanupArms{};
 std::array<std::array<Point3,2>,kCleanupBodies> m_cleanupPalms{};
 std::array<std::vector<std::array<std::uint8_t,4>>,kCleanupBodies> m_cleanupWeights;
    Texture m_glassTexture;
    // Chain-link mesh (STRUCT material 52, ChainLinkMaterial): an alpha cutout, the wire only.
    Texture m_chainLink;
    // Leaded glass and glass block, one sheet for every kind and colour somebody has asked for (LeadedGlass.h).
    std::map<std::pair<int,int>,Texture> m_leaded;const Texture& leadedGlass(Glaze kind,int colour);const Texture& leadOf(Glaze kind){return leadedGlass(kind,-2);}   // -2: the lead alone
    // The lab's view of the marks drawn on breaking glass (cracks, stars, rims, edge bands), each piece in its
    // pane's plane, recorded only while m_recordGlassDecals is set (each level's list remade when it is rebuilt).
    struct GlassDecal {int level=0,pane=0;std::vector<Vec2> piece;};
    bool m_recordGlassDecals=false;std::vector<GlassDecal> m_glassDecals;
    // Pink/black checker for any surface whose texture is missing; see
    // assets/materials/PROP-SURFACES-SOURCE.md for the purchased replacements.
    Texture m_officeWallTop,m_pressureWallTop; // the clean wall over their dado: `above` of the two below
    Texture m_officeWall,m_dropCeiling,m_securityCarpet,m_officeTile;
    // Campaign maps 0-2: Foundry brick/cast plate, Pressure Works riveted panel/concrete,
    // Turbine Gantry green steel/concrete.
    std::array<Texture,3> m_areaWalls,m_areaFloors;
    // Surface sets (World.h Surface): a map's wall, floor and ceiling finish and
    // its repeat in metres. Pressure and office plaster point at the materials
    // maps already use; the rest are the pack finishes below.
    struct SurfaceSet {const Texture* wall=nullptr;const Texture* floor=nullptr;const Texture* ceiling=nullptr;Vec2 wallRepeat{2,3};float floorRepeat=.5f,ceilingRepeat=.5f;const Texture* plate=nullptr;float ceilingLight=.6f;}; // plate: the grating on metal tiles
    std::array<SurfaceSet,SurfaceCount> m_surfaceSets;
    // Pack finishes (tools/library/surfaces.py, resources 2100-2124 and 2150-2154):
    // structure materials 34 resonance growth and 35 crystal, then the clinic
    // paint, its three dado bands (materials 36-38) and ward curtain fabric (39).
    std::array<Texture,42+DebugMaterials> m_surfaceTextures;
    static Texture loadSurfaceFinish(int index);
    const SurfaceSet* surfaceSet(int surface)const{return surface>=0&&surface<SurfaceCount?&m_surfaceSets[size_t(surface)]:nullptr;}
    // Structure materials 26-29 and 31-39, or nullptr for every other material.
    const Texture* finishMaterial(int material)const;
    // MATERIAL records, built once and kept for the renderer's life (the GPU holds on to them).
    struct Made {std::uint64_t key=0;std::unique_ptr<Texture> texture;float repeat=2,tall=1;bool own=false;};
    std::vector<Made> m_made;
    const Texture& madeTexture(const MadeMaterial& made,const Texture& base);
    // Metres per repeat of a pack finish; {0,0} for any other texture.
    Vec2 finishRepeat(const Texture& texture)const;
    Texture m_missingTexture,m_ironTexture,m_darkMetalTexture,m_rubberTexture,m_leatherTexture,m_idFabricTexture,m_medkitCaseTexture,m_medkitLabelTexture;
    Texture m_waspTexture,m_bruteTexture,m_wingTexture,m_wardenTexture,m_mutantTexture,m_snatcherTexture,m_chimeraTexture;
    // The cursed equipment's sheet, and the same with its lamp's bright texels lit (its *_glow material only).
    Texture m_cursedTexture,m_cursedGlow,m_minerTexture,m_minerGlow,m_pointerTexture;
    // The Worker's body, gloves and boots, scorched and drained by the zone.
    Texture m_transformedTexture,m_transformedGloves,m_transformedBoots;
    Mesh m_barrelMesh{121},m_crateMesh{123};
    LazyMeshes<FacilityModelCount> m_facilityMeshes{Mesh::Deferred{},Mesh{163},Mesh{164},Mesh{165},Mesh{166},Mesh{167},Mesh{168,"doorway_wide_1"},Mesh{169},Mesh{170},Mesh{171},Mesh{168,"door_wide_1_bottom"},Mesh{168,"door_wide_1_top"},Mesh{191},Mesh{142},Mesh{258},Mesh{259},Mesh{263},Mesh{265},Mesh{275},Mesh{284},Mesh{285},Mesh{286},Mesh{288},Mesh{290},Mesh{294},
        Mesh{359},Mesh{360},Mesh{361},Mesh{362},Mesh{363},Mesh{364},Mesh{365},Mesh{366},Mesh{367},Mesh{368},Mesh{369},Mesh{370},Mesh{371},Mesh{372},Mesh{373},
        Mesh{399},Mesh{400},Mesh{401},Mesh{402},Mesh{403},Mesh{404},Mesh{405},Mesh{406},
        Mesh{427},Mesh{428},Mesh{429},Mesh{430},Mesh{431},Mesh{432},Mesh{433},Mesh{434},Mesh{435},
        Mesh{443},Mesh{444},Mesh{445},Mesh{446},Mesh{447},Mesh{448},Mesh{464},
        Mesh{467},Mesh{469},Mesh{471},Mesh{474},Mesh{477},Mesh{482},Mesh{484},Mesh{486},Mesh{488},Mesh{490},Mesh{496},Mesh{498},Mesh{500},Mesh{502},Mesh{504},Mesh{506},Mesh{508},Mesh{510},Mesh{514},Mesh{516},Mesh{530},Mesh{532},Mesh{534},Mesh{536},Mesh{538},Mesh{540},Mesh{542},Mesh{544},Mesh{546},Mesh{548},Mesh{550},Mesh{552},Mesh{554},Mesh{556},Mesh{558},Mesh{560},Mesh{562},Mesh{564},Mesh{566},Mesh{568},Mesh{570},Mesh{572},Mesh{574},Mesh{576},Mesh{578},Mesh{580},Mesh{582},Mesh{584},Mesh{586},Mesh{588},Mesh{590},Mesh{593},Mesh{596},Mesh{598},Mesh{603},Mesh{605},Mesh{608},Mesh{611},Mesh{614},Mesh{617},Mesh{620},Mesh{622},Mesh{624},Mesh{626},Mesh{628},Mesh{630},Mesh{633},Mesh{635},Mesh{637},
        Mesh{647},Mesh{649},Mesh{651},Mesh{653},Mesh{655},Mesh{657},Mesh{659},Mesh{661},Mesh{663},Mesh{665},Mesh{667},Mesh{669},Mesh{671},Mesh{673},Mesh{675},Mesh{677},Mesh{679},Mesh{682},Mesh{685},Mesh{687},Mesh{689},Mesh{691},
        Mesh{745},Mesh{747},Mesh{749},Mesh{751},Mesh{753},Mesh{755},Mesh{757},Mesh{759},Mesh{761},Mesh{763},Mesh{765},Mesh{767},Mesh{769},Mesh{771},Mesh{773},Mesh{775},Mesh{777},Mesh{779},Mesh{781},Mesh{783},Mesh{785},Mesh{787},Mesh{789},Mesh{791},Mesh{793},Mesh{795},Mesh{797},Mesh{799},Mesh{801},Mesh{803},Mesh{805},Mesh{807},Mesh{809},Mesh{811},Mesh{815},Mesh{817},Mesh{820},Mesh{822},Mesh{824},Mesh{827},Mesh{829},Mesh{833},Mesh{835},Mesh{837},Mesh{839},Mesh{841},Mesh{843},Mesh{845},Mesh{848},Mesh{852},Mesh{854},Mesh{858},Mesh{860},Mesh{862},Mesh{866},Mesh{868},Mesh{870},Mesh{872},Mesh{874},Mesh{876},Mesh{878},Mesh{880},Mesh{882},Mesh{884},Mesh{886},Mesh{888},Mesh{890},Mesh{892},Mesh{895},Mesh{898},Mesh{900},Mesh{902},Mesh{904},Mesh{906},Mesh{908},Mesh{910},Mesh{912},Mesh{914},Mesh{916},Mesh{918},Mesh{920},Mesh{922},Mesh{924},Mesh{926},Mesh{928},Mesh{930},Mesh{932},Mesh{934},Mesh{936},Mesh{938},Mesh{941},Mesh{943},Mesh{946},Mesh{948},Mesh{957},Mesh{959},Mesh{961},Mesh{963},Mesh{965},Mesh{968},Mesh{971},Mesh{973},Mesh{975},Mesh{977},Mesh{979},Mesh{981},Mesh{984},Mesh{987},Mesh{990},Mesh{992},Mesh{994},Mesh{996},Mesh{998},Mesh{1000},Mesh{1002},Mesh{1004},Mesh{1007},Mesh{1010},Mesh{1012},Mesh{1014},Mesh{1016},Mesh{1018},Mesh{1021},Mesh{1026},Mesh{1028},Mesh{1031},Mesh{1033},Mesh{1035},Mesh{1037},Mesh{1039},Mesh{1041},Mesh{1043},Mesh{1045},Mesh{1047},Mesh{1049},Mesh{1051},Mesh{1056},Mesh{1058},Mesh{1060},Mesh{1062},Mesh{1064},Mesh{1066},Mesh{1068},Mesh{1070},Mesh{1072},Mesh{1074},Mesh{1076},Mesh{1078},Mesh{1080},Mesh{1082},Mesh{1086},Mesh{1088},Mesh{1090},Mesh{1092},Mesh{1094},Mesh{1096},Mesh{1098},Mesh{1100},Mesh{1102},Mesh{1104},Mesh{1107},Mesh{1109},Mesh{1111},Mesh{1113},Mesh{1115},Mesh{1117},Mesh{1119},Mesh{1121},Mesh{1124},Mesh{1126},Mesh{1129},Mesh{1131},Mesh{1134},Mesh{1137},Mesh{1139},Mesh{1141},Mesh{1150},Mesh{1153},
        Mesh{2132},Mesh{2134},Mesh{2136},
        Mesh{2204},Mesh{2209},
        Mesh{2214},Mesh{2216},Mesh{2218},Mesh{2220},Mesh{2222},Mesh{2224},Mesh{2226},Mesh{2228},Mesh{2230},Mesh{2232},Mesh{2234},Mesh{2236},Mesh{2238},Mesh{2240},Mesh{2242},
        Mesh{2244},Mesh{2246},Mesh{2248},Mesh{2250},
        Mesh{2265},Mesh{2267},
        Mesh{2314},Mesh{2322},Mesh{2330},Mesh{2336},
        Mesh{2343},Mesh{2345},
        Mesh{2350},Mesh{2352},Mesh{2354},
        Mesh{2356},Mesh{2358},Mesh{2360},Mesh{2362},Mesh{2364},Mesh{2366},Mesh{2368},
        Mesh{2414},Mesh{2418},Mesh{2422},Mesh{2426},
        Mesh{2429},Mesh{2431},Mesh{2433},
        Mesh{2847},Mesh{2849},Mesh{2851},Mesh{2853},
        Mesh{2856},Mesh{2858},Mesh{2860},Mesh{2862},
        Mesh{2865},
        Mesh{2868},Mesh{2870},
        Mesh{2910},Mesh{2911},Mesh{2912},Mesh{2913},Mesh{2914},Mesh{2916},Mesh{2917},Mesh{2918},Mesh{2919},Mesh{2920},Mesh{2921},Mesh{2922},Mesh{2923},Mesh{2924},Mesh{2926},Mesh{2927},Mesh{2928},Mesh{2930},Mesh{2931},Mesh{2932},Mesh{2933},Mesh{2935},Mesh{2936},Mesh{2937},Mesh{2938},Mesh{2939},Mesh{2940},Mesh{2941},Mesh{2942},Mesh{2944},Mesh{2945},Mesh{2946},Mesh{2947},
        Mesh{2948},Mesh{2951},Mesh{2954},Mesh{2957},Mesh{2960},Mesh{2964},Mesh{2969},Mesh{2973},Mesh{2978},Mesh{2983},Mesh{2986},Mesh{2989},Mesh{2992},Mesh{2995},Mesh{2997},Mesh{2999},Mesh{3003},Mesh{3005},Mesh{3007},Mesh{3009},Mesh{3011},Mesh{3013},Mesh{3017},Mesh{3019},Mesh{3022},Mesh{3025},Mesh{3028},Mesh{3032},Mesh{3036},Mesh{3039},Mesh{3041},Mesh{3043},Mesh{3046},Mesh{3048},Mesh{3052},Mesh{3056},Mesh{3058},Mesh{3061},Mesh{3063},Mesh{3065},Mesh{3067},Mesh{3072},Mesh{3074},Mesh{3076},Mesh{3078},Mesh{3080},Mesh{3082},Mesh{3084},Mesh{3086},Mesh{3088},Mesh{3090},Mesh{3092},Mesh{3096},Mesh{3099},Mesh{3104},Mesh{3106},Mesh{3108},Mesh{3110},Mesh{3112},Mesh{3114},Mesh{3116},Mesh{3118},Mesh{3120},Mesh{3122},Mesh{3124},Mesh{3126},Mesh{3128},Mesh{3130},Mesh{3132},Mesh{3134},Mesh{3136},Mesh{3138},Mesh{3140},Mesh{3142},Mesh{3144},Mesh{3146},
        Mesh{3148},Mesh{3150},Mesh{3152},Mesh{3153},Mesh{3155},Mesh{3158},Mesh{3159},Mesh{3162},Mesh{3164},Mesh{3165},Mesh{3166},Mesh{3167},Mesh{3170},Mesh{3172},Mesh{3174},Mesh{3176},Mesh{3180},Mesh{3181},Mesh{3183},Mesh{3185},Mesh{3187},Mesh{3189},Mesh{3191},Mesh{3193},Mesh{3195},Mesh{3197},Mesh{3198},Mesh{3200},Mesh{3202},Mesh{3205},Mesh{3207},Mesh{3209},Mesh{3211},Mesh{3213},Mesh{3215},Mesh{3216},Mesh{3217},Mesh{3218},Mesh{3219},Mesh{3221},Mesh{3223},Mesh{3225},Mesh{3228},Mesh{3230},Mesh{3232},Mesh{3235},Mesh{3237},Mesh{3240},Mesh{3243},Mesh{3246},Mesh{3248},Mesh{3250},Mesh{3252},Mesh{3254},Mesh{3255},Mesh{3256},Mesh{3257},Mesh{3258},Mesh{3260},Mesh{3263},Mesh{3265},Mesh{3266},Mesh{3268},Mesh{3270},Mesh{3274},Mesh{3280},Mesh{3281},Mesh{3282},Mesh{3284},Mesh{3285},Mesh{3286},Mesh{3287},Mesh{3288},Mesh{3290},Mesh{3292},Mesh{3294},Mesh{3296},Mesh{3298},Mesh{3299},Mesh{3301},Mesh{3303},Mesh{3304},Mesh{3305},Mesh{3307},Mesh{3308},Mesh{3311},Mesh{3313},Mesh{3315},Mesh{3317},Mesh{3318},Mesh{3319},Mesh{3321},Mesh{3323},Mesh{3325},Mesh{3327},Mesh{3329},Mesh{3331},Mesh{3333},Mesh{3335},Mesh{3337},Mesh{3338},Mesh{3340},Mesh{3342},Mesh{3344},
        Mesh{3360},
        Mesh{3361},Mesh{3362},Mesh{3363},Mesh{3364},Mesh{3367},Mesh{3368},Mesh{3369},Mesh{3375},Mesh{3377},Mesh{3379},Mesh{3381},Mesh{3383},Mesh{3385},Mesh{3387},Mesh{3388},
        Mesh{3389},
        Mesh{3399},
        Mesh{3423},Mesh{3427},Mesh{3428},
        Mesh{7320},Mesh{7206},Mesh{7207},Mesh{7208},Mesh{7210},
        Mesh{7212},Mesh{7214},Mesh{7215},
        Mesh{7216},Mesh{7218},Mesh{7220},
        Mesh{7222},
        Mesh{7225},
        Mesh{7293},Mesh{7295},
        Mesh{7297},Mesh{7299},Mesh{7300},Mesh{7301},Mesh{7302},Mesh{7303},Mesh{7304},Mesh{7305},Mesh{7307},
        Mesh{7308},Mesh{7310},Mesh{7311},Mesh{7312},Mesh{7313},Mesh{7314},Mesh{7315},Mesh{7316},
        Mesh{7317},Mesh{7318},Mesh{7319},
        Mesh{7321},
        Mesh{7334},Mesh{7336},Mesh{7338},Mesh{7340},Mesh{7342},Mesh{7344},
        Mesh{7348},Mesh{7350},Mesh{7352},Mesh{7354},Mesh{7356},Mesh{7358},Mesh{7360},Mesh{7362},Mesh{7364}};
    std::unordered_map<std::string,Texture> m_authoredSigns;
    static std::string signKey(const AuthoredSign& sign);
    std::future<std::vector<std::pair<std::string,Texture>>> m_signJob;
    std::unordered_map<std::string,Texture> m_facilityTextures;
    const Texture& facilityTexture(int mesh,int part)const;
    // What a shard (clutter kind 6, ShardOf) is drawn from: the mesh it is an eighth of (null: a
    // splinter or slab outline) and the sheet (a model's part 0; each face takes its own part's).
    struct ShardLook {const Mesh* mesh=nullptr;const Texture* sheet=nullptr;bool barrel=false;};
    ShardLook shardLook(const Clutter& c)const;
    // Painterly Horizon LOD (Impostors.cpp): a shared multi-view atlas per
    // repeated cutout model, captured on first use; null for other models.
    struct Impostor {Texture atlas;Point3 center{};float radius=0;};
    static constexpr int FarChunkCaches=50,FixtureCellCaches=60,LampCaches=300,FirstLibraryModel=63,ImpostorColumns=8,ImpostorRows=3,ImpostorCell=96;
    const Impostor* impostorFor(int model);
    std::unordered_map<int,std::unique_ptr<Impostor>> m_impostors;
    Mesh m_medkitMesh{133},m_shellsMesh{135},m_nineMesh{104};
    Texture m_medkitTexture,m_shellsTexture,m_nineTexture;
    Texture m_barrelTexture,m_crateTexture,m_concrete,m_bulkhead;
    Texture m_hazard,m_chemicalSign,m_signRust,m_panelMetal,m_routePaint,m_redPaint;
    Texture m_terminalTexture,m_cautionSign;
    Texture m_logo;
    Texture makeSign(const char* title,const char* subtitle,std::uint32_t accent);
    static Texture makeSign(const signart::Design& design,float aspect);
    static Texture makeSign(const AuthoredSign& sign);
    // The sheet as seen lying in the world (letter, note, sticky), and the
    // same paper read in the hand.
    Texture makePaperProp(Readable kind);
    void drawPaper(const Game& game,int index);
    Texture makePaint(std::uint32_t color);
    static Texture loadEmbeddedPng(int id);
    static void prepareDecal(Texture& texture,bool clampEdges=true);
    const Texture* mapSky(int resource);
    void drawSky(const Game& game);
    float m_skyBall=0;   // how far out the picture sky was painted this frame, 0 none
    void drawScene(const Game& game,bool clearDepth=true,int level=-1);
    // Loading ahead: the map next door to a resident one has its static geometry built before play reaches it,
    // a few milliseconds a frame, from a World of the renderer's own (the Game is never touched).
    void prepareAhead(const Game& game);
    struct AheadBuild {const World* world=nullptr;double sliceMs=0;bool done=false;std::uint64_t key=0;};
    struct AheadDone {std::uint64_t stamp=0,key=0;};
    std::future<std::shared_ptr<cull::CullIndex>> m_indexJob;
    std::uint64_t m_indexKey=0;
    AheadBuild* m_ahead=nullptr; // set while drawScene builds a map ahead: it bakes a slice and draws nothing
    std::unique_ptr<World> m_aheadWorld;int m_aheadLevel=-1;std::uint64_t m_aheadStamp=0;
    std::map<int,AheadDone> m_aheadDone;
    std::map<int,int> m_stageCells;   // and how far into that unit it had got, when it stopped half way through one
    std::map<int,std::pair<std::uint64_t,int>> m_stages; // part-built cache slot: its key and the next unit to bake
    void drawViewModel(const Game& game);
    void prepareViewModel(const Game& game);
    // The player's pistol in hand (Scene3D.cpp), one source for the arm pose
    // (on the animation worker: it reads only the game) and the draw: the
    // model-to-view map before assembly(), the moving parts, and the wrist
    // targets and hand frames the arm IK reaches for.
    struct PistolHold {
     Point3 origin{};std::array<Point3,3> axis{};     // model metres to view; the model's +x is the gun's left
     float slide=0,hammer=0,trigger=0;               // slide and trigger travel back (model metres), hammer turned back (radians)
     int magazine=0;float magazineDrop=0;Point3 magazineShift{}; // 0 seated, 1 drawn out down the well (by magazineDrop, model metres), 2 off the gun (out by magazineDrop, moved by magazineShift in view), 3 gone
     std::array<Point3,2> wrist{},forward{},palm{};   // the trigger hand, then the support hand; view space
     bool support=true;                               // the support hand holds the gun (its grip error counts)
     Point3 point(Point3 p)const{return origin+axis[0]*p.x+axis[1]*p.y+axis[2]*p.z;}
    };
    PistolHold pistolHold(const Game& game)const;
public:
    // VR (drawTrackedHands, --vr-hand-dump): a pistol model point in the right
    // hand's gun frame (VrHand::gunBasis: right, up, back; the skeletal frame,
    // or the controller's when handFrame is false), and that hand's curls
    // (thumb, index, middle, ring, pinky) closed on its grip, the index still
    // the player's own trigger finger.
    static Point3 vrPistolPoint(Point3 model,bool handFrame);
    // The same for the MAC-11 (its origin is the grip's top: lifted MacLift into the fist).
    static constexpr float MacLift=.02f;
    static Point3 vrMacPoint(Point3 model,bool handFrame);
    // Where the pistol's grip is in view space (rig inspection centres on it).
    Point3 pistolGripView(const Game& game)const{return pistolHold(game).origin;}
    static std::array<float,5> pistolCurls(const std::array<float,5>& tracked){return {std::clamp(tracked[0],.30f,.50f),std::clamp(tracked[1],.25f,.60f),std::max(tracked[2],.85f),std::max(tracked[3],.85f),std::max(tracked[4],.85f)};}
private:
    void triangle3D(MeshVertex a,MeshVertex b,MeshVertex c,const Texture& texture,float light,const NormalLighting* normalLighting=nullptr);
    Point3 cameraPoint(Point3 p,const Game& game)const;
    Point3 cameraPoint(Point3 p,const Player& player)const;
    static Texture loadTexture(int id);
    // The library's textures (resource 466: "material resource" per line), each decoded and
    // finished the first time a model, the ground or a warm asks for it by name.
    struct LibraryTexture {int resource=0;std::once_flag once;Texture texture;std::atomic<bool> ready{false};std::uint32_t sortSlot=0;};
    // Every facility material name as start-up once put them in one map, in that map's order:
    // the GPU's materials are made (or their slots kept) in this order.
    std::unordered_map<std::string,char> m_facilityOrder;
    void emplaceFacility(const std::string& name,Texture texture){m_facilityOrder.emplace(name,0);m_facilityTextures.emplace(name,std::move(texture));}
    std::unordered_map<std::string,std::unique_ptr<LibraryTexture>> m_libraryTextures;
    const Texture* findFacilityTexture(const std::string& name)const;
    static Texture libraryTexture(const std::string& material,int resource);
    static void finishFacilityTexture(const std::string& name,Texture& texture);
    static int facilityMaterial(const std::string& name,const Texture& texture);
    // Loading ahead (warmChunks): the library models, and their textures, that each map in
    // reach places; the map in play before its first frame, a streamed neighbour behind it.
    void warmChunks(const Game& game);
    void warmModel(int model,std::vector<const Texture*>* textures=nullptr)const;
    std::mutex m_warmLock;std::vector<const Texture*> m_gpuPending;
    std::vector<std::uint64_t> m_warmKeys;
    std::vector<std::shared_future<void>> m_warmJobs;
    std::shared_future<void> m_aheadModels;
public:
    // Every library model and texture decoded now (the lab's material audit, model checks).
    void loadWholeLibrary();
    // How many library models and textures are decoded so far, of how many.
    std::array<size_t,4> libraryResidency()const;
private:
    static std::uint32_t sample(const Texture& texture,float u,float v,float lod=0);
    void clear(std::uint32_t color);
    void put(int x,int y,std::uint32_t c);
    void rect(int x,int y,int w,int h,std::uint32_t c);
    void drawVrStatus(const Game& game);
    void drawTerminal(const Game& game);
    void drawOperations(const Game& game);
    void prepareVrDisplays(const Game& game);
    void drawComputer(const Game& game,int terminal);
    void drawHud(const Game& game);
    // Same exposure in the swapchain presentation and the offline UI canvas.
    static float titleExposure(const Game& game){
        return game.titlePage()==Game::TitlePage::Main&&!game.customMapsOpen()?.93f:.25f;
    }
    void drawTitle(const Game& game);
    // The title's multiplayer pages and a match's HUD: scoreboard, kill feed, status, respawn (FrontEnd.cpp).
    void drawTitleItems(const Game& game);
    void drawMatchHud(const Game& game);
    void drawChat(const Game& game);           // FrontEnd.cpp: the match's chat box, lower left
    void drawPauseMenu(const Game& game);      // FrontEnd.cpp: PAUSE in the title's language
    void drawSettingsMenu(const Game& game);   // FrontEnd.cpp: SETTINGS, its pages and rows
    void drawMenuFooter(bool change);          // FrontEnd.cpp: the keys a menu takes, along the bottom
    // The other players in a match, posed full bodies (RemotePlayers.cpp): drawn inside drawScene through its own
    // lit triangle (both renderers take it), and their name tags over the frame.
    struct RemoteDrawHooks{
     std::function<void(MeshVertex,MeshVertex,MeshVertex,const Texture&,float)> tri;          // a lit, moving triangle
     std::function<void(Point3 centre,float width,float depth,float height,float yaw)> light; // the world's light at a body
     std::function<void(Point3 normal,Point3 outward)> face;                                  // a face picks its side of it
    };
    void drawRemotePlayers(const Game& game,const RemoteDrawHooks& hooks);
    void drawNameTags(const Game& game);
    struct RemoteBodies;struct RemoteBodiesFree{void operator()(RemoteBodies*)const;};
    std::unique_ptr<RemoteBodies,RemoteBodiesFree> m_remote;
    RemoteBodies& remoteBodies();
public:
    // What drawing the other players measured this frame, one per remote player (the multiplayer-ui lab tube).
    struct RemoteBodyReport{int slot=-1;bool drawn=false,vr=false,tag=false;int lower=-1,layer=-1,character=0,held=0;Point3 feet{},head{},low{},high{};float tagX=-1,tagY=-1;};
    const std::vector<RemoteBodyReport>& remoteBodyReports()const;
    // A player's body by Settings::character: 0 Claire, 1 the Limitator, 2 Leon (the one before stands in while a body cannot load).
    bool characterBuilt(int character)const;
private:
    void drawLoading(const Game& game);
    void drawConsole(const Game& game);
    float m_frameMs=0;
    void drawSettings(const Game& game);
    // The weapon meshes and materials are fixed for the renderer lifetime. Keep the
    // prelit cutouts in study pixels so dragging only composites a small image.
    struct InventoryIcon {WeaponId id;int width,height;std::vector<std::uint32_t> pixels;};
    std::vector<InventoryIcon> m_inventoryIcons;
    void drawInventory(const Game& game);
    void drawDialogue(const Game& game);
    void text(int x,int y,const char* s,std::uint32_t c,int scale=1);
    // Anti-aliased UI type (faces: 0 condensed semibold, 1 condensed light, 2 display, 3 mono) and alpha-blended fills.
    int uiText(int x,int y,const char* s,std::uint32_t c,int face,int size,float alpha=1,int tracking=0);
    int uiTextWidth(const char* s,int face,int size,int tracking=0)const;
    void label(int x,int y,const char* s,std::uint32_t c,int scale=1);
    void blend(int x,int y,std::uint32_t c,float alpha);
    void fill(int x,int y,int w,int h,std::uint32_t c,float alpha);
    void drawCameraCard(const Game& game);
    void gradient(int x,int y,int w,int h,std::uint32_t c,float from,float to,bool horizontal);
    void frame(int x,int y,int w,int h,std::uint32_t c,float alpha);
    void uiPanel(int x,int y,int w,int h);
    // The interface kit (UiKit.cpp): the interface study's language drawn on this canvas. Amber paint marks what is
    // chosen, Impact sets titles, Bahnschrift labels, face 6 (bold Consolas) the small capitals.
    void uiMark(int x,int y,int h,float alpha=1);
    void uiBrand(int x,int y,const char* sub);
    void uiCrumbs(int right,int y,const char* a,const char* b,bool dot=false);
    void uiHeadline(int x,int y,const char* s,int size,std::uint32_t c=0xffece9deu,float alpha=1);
    int uiEyebrow(int x,int y,const char* s,std::uint32_t c=0xffffad39u,bool rule=false,float alpha=1);
    void uiChoice(int x,int y,int w,int h,const char* index,const char* label,bool selected,float alpha=1,const char* value=nullptr,int size=15);
    void uiSolid(int x,int y,int w,int h,const char* label,bool selected,bool arrow=true);
    void uiPlate(int x,int y,int w,int h,float alpha=.93f);
    int uiKeycap(int x,int y,const char* key,const char* what,float alpha=1);
    void uiFooter(const std::vector<std::pair<std::string,std::string>>& keys,const char* build);
    void uiShell(const char* sub,const char* crumbA,const char* crumbB,const char* title,const char* line=nullptr);
    void uiArrow(int x,int y,std::uint32_t c,float alpha=1);
    void uiEkg(int x,int y,int w,int h,std::uint32_t c,float alpha,float seconds,float health);
    int uiHolo(int x,int y,const char* s,std::uint32_t c,int face,int size,float alpha=1,int tracking=0);
    void drawHologramTitle(const Game& game,unsigned tick);
    // The title hologram's live parts (UiStudy.cpp): the projector model, its light and its glass.
    void drawStudyEmitter(float time,float glow);
    void bakeHxFrame(int frame);
    // The emitter's sprites: a frame of its collar's turn each, baked the first time it is shown, at this canvas scale.
    struct HxSprite {int x=0,y=0,w=0,h=0;bool ready=false;std::vector<std::uint32_t> px;};
    std::vector<HxSprite> m_hxFrames;float m_hxScale=0,m_hxLampX=0,m_hxLampY=0,m_hxLabelX=0,m_hxLabelY=0;
    void drawHoloAir(float ms,float flick,float lx,float ly);
    void drawHoloLens(float lx,float ly,float flick);
    // The last CCTV picture, a quarter size, for the ghost a feed change leaves on the phosphor.
    std::vector<std::uint32_t> m_holoLast,m_holoGhost;int m_holoLastW=0,m_holoLastH=0,m_holoGhostW=0,m_holoGhostH=0,m_holoSeenCamera=-1;float m_holoGhostAt=-10;
    // The study's own pieces (UiStudy.cpp), baked from it by tools/ui/bake_study.js; drawn in study space.
    enum UiBake{
#define UI_BAKE(n,id,x,y,w,h) Bake_##n,
#include "UiBakes.inc"
#undef UI_BAKE
     BakeCount};
    std::array<Texture,BakeCount> m_bakes;std::array<bool,BakeCount> m_bakeTried{};
    const Texture& bake(int which);
    static const char* titleBuild();
    void uiBake(int which,int dx=0,int dy=0,float alpha=1,bool light=false);            // where the study had it
    void uiBakeAt(int which,int x,int y,float alpha=1,int w=-1,int h=-1,bool light=false); // its picture at x,y; light adds
    void uiNine(int which,int x,int y,int w,int h,int border,float alpha=1);
    int uiKbd(int x,int y,const char* key,bool projected=false,float alpha=1);   // a study keycap; returns its width
    int uiKeylink(int x,int y,const char* key,const char* what,int size=16,float alpha=1);
    int uiTextIn(int x,int y,int h,const char* s,std::uint32_t c,int face,int size,float alpha=1,int tracking=0);
    int uiTextRight(int right,int y,int h,const char* s,std::uint32_t c,int face,int size,float alpha=1,int tracking=0);
    void drawStudyHudCard(const Game& game,float hud);
    void drawStudyBelt(const Game& game,float hud);
    void drawStudyVitals(const Game& game,float hud);
    void drawStudyAmmo(const Game& game,float hud);
    void drawStudyPrompt(int bottom,const char* message,std::uint32_t accent);
    void drawInfoLines(const Game& game);std::vector<std::array<int,4>> m_promptBoxes;   // what the prompts covered this frame, in study units
    // The plate pages' kit (UiStudy.cpp), in study pixels. Worn: the study's paper-wear mask over what is drawn
    // while it is on, tiled from (m_wearX, m_wearY) the way CSS tiles a mask from its element's corner.
    int m_bakeClip=1<<30,m_bakeClipL=0;   // canvas columns a bake is kept between (a slider's parts)
    bool m_wearOn=false,m_scanOn=false;int m_wearX=0,m_wearY=0;   // scan: the hologram's lines, every third at half
    float wearAt(int x,int y);
    int uiWorn(int x,int y,int h,const char* s,std::uint32_t c,int face,int size,int tracking=1,float shadow=.68f);
    void studyPlate(const char* sub,const char* crumbA,const char* crumbB,const char* heading,const std::vector<std::pair<std::string,std::string>>& keys);
    void studyChoice(int x,int y,int w,const char* index,const char* label,bool selected,const char* value=nullptr);
    void studyArrow(int x,int y,std::uint32_t c,float alpha=1);
    void studyBracket(int x,int y,int w);
    void studySpread(int x,int y,int w,const char* key,const char* value,std::uint32_t tone);
    int studyKey(int x,int y,const char* key,const char* label,bool lit=false);
    void studyEnd(const char* where,const char* headline,bool red,const char* line,const char* button,float dim);
    void drawStudyTerminal(const Game& game,int index,const char* header,const char* status);
    void drawStudyPaper(const Game& game,int index);
    std::vector<std::string> studyWrap(const std::string& text,int face,int size,int width,size_t lines);
    void drawStudySaves(const Game& game);
    void drawMinimap(const Game& game); // Minimap.cpp
    static int minimapSize(const Game& game); // its width on the HUD canvas, 0 when it is off
    std::uint32_t shade(std::uint32_t c,float s) const;
    int m_width, m_height;
    std::vector<std::uint32_t> m_pixels;
    // The HUD canvas. Layouts keep their 640 x 360 numbers (m_width, m_height); where a GPU presents the frame the
    // overlay is drawn onto a canvas the size of the window (m_pw x m_ph, up to 1920 wide) at m_ui canvas pixels per
    // layout pixel, so type is set at the screen's own size instead of being blown up from 640. 1 means no canvas.
    float m_ui=1;int m_pw=0,m_ph=0;std::vector<std::uint32_t> m_hud;std::vector<std::uint8_t> m_hudInk;bool m_uiCapture=false;int m_hudW=0,m_hudH=0;
    int canvasW()const{return m_ui==1.f?m_width:m_pw;}
    int canvasH()const{return m_ui==1.f?m_height:m_ph;}
    int cx(int x)const{return m_ui==1.f?x:int(std::floor(float(x)*m_ui+.5f));}   // layout x to canvas x
    int cy(int y)const{return m_ui==1.f?y:int(std::floor(float(y)*m_ui+.5f));}
    void blendCanvas(int x,int y,std::uint32_t c,float alpha);   // one canvas pixel
    void blitLayout(const std::uint32_t* src,int srcW,int srcH,int srcStride,int x,int y,int w,int h,bool opaque);
    // The interface study's own space: 1600 x 900, the size the study was drawn at. Screens ported from it give
    // its numbers straight; the canvas scales them. Pointer layouts stay in 640 x 360 (study / 2.5).
    struct StudySaved{int w,h,pw,ph;float ui;};
    StudySaved beginStudy();
    void endStudy(const StudySaved& saved);
    std::vector<float> m_depth;
    std::vector<float> m_zbuffer;
    std::vector<std::uint32_t> m_scenePixels;
    std::vector<float> m_sceneZ;
    bool m_visibilityCulling=true;
    bool m_cacheFixedServices=true;
    std::shared_ptr<class LightVisibility> m_lampVisibility;
    int m_shadowBudgetLimit=2200;
    std::array<Shares<float>,Game::MaxChunks> m_chunkLighting;
    std::array<Shares<NormalLighting>,Game::MaxChunks> m_chunkNormalLighting;
    // What can see what. The walls don't move, so we only need to ask once. We used to ask 35,000 times a frame.
    std::array<Shares<bool>,Game::MaxChunks> m_chunkSight;
    std::vector<std::future<void>> m_rubbish;   // old caches on their way out (dropLighting)
    std::jthread m_fontWarmer;float m_fontsAt=0;   // the interface's lettering, drawn before anybody has to read it (warmFonts)
    void warmFonts();
    void dropLighting(int level,bool lightOnly=false);   // lightOnly: what a lamp can see has not changed, only how bright it is
    std::array<std::vector<std::vector<size_t>>,Game::MaxChunks> m_chunkLightCells;
    std::array<size_t,Game::MaxChunks> m_chunkLightCounts{};
    std::array<std::uint64_t,Game::MaxChunks> m_chunkLightSourceKeys{};
    std::array<unsigned,Game::MaxChunks> m_chunkStaticSeen{}; // each map's Game::staticRevision when its bakes were made
    WorldId m_lightingWorld=WorldId::Campaign;
    unsigned m_lightingSession=0;
    std::uint64_t m_lightingGame=0; // the game the bakes are for (Game::renderSerial: never its address)
    // Each resident map's light probes, baked on a worker from a copy of the map and swapped in
    // when done (LightProbes.h). key: the lamps, the powers they were baked at, the crystals and
    // the geometry; a map is never left without probes while its next bake runs.
    struct ChunkProbes {std::shared_ptr<const ProbeBake> bake;std::uint64_t key=0,pendingKey=0;std::shared_future<std::shared_ptr<const ProbeBake>> pending;
     // The floor's own marks, baked apart: they are quick and the light is not (chunkProbes).
     std::shared_ptr<const GroundMasks> ground;std::uint64_t groundKey=0,groundPendingKey=0;std::shared_future<std::shared_ptr<const GroundMasks>> groundPending;
     // Which was asked for first: the two bakes race.
     unsigned asked=0,pendingAsked=0,lightAsked=0,groundPendingAsked=0,groundAsked=0;};
    std::array<ChunkProbes,Game::MaxChunks> m_chunkProbes;
    // Bakes taken in (each one changes the light), and whether render is already settling an
    // inspection frame (render, SoftwareRenderer.cpp).
    std::uint64_t m_probeBakesTaken=0;bool m_settlingFrame=false;
    // The map's probes for this frame (null until its first bake lands): starts its bake when the
    // key changes and collects a finished one. The map in play waits for its first bake (it loads
    // behind the loading card); maps streaming in bake in the background.
    const ProbeBake* chunkProbes(const Game& game,int level,const World& w,std::uint64_t lightKey,bool wait);
    float m_gripError=0,m_pistolContact=0,m_torchGap=-1;ShotgunContact m_shotgunContact{};std::array<Point3,2> m_shotgunTarget{};
    int m_cleanupInspectionStage=0;
    float m_cleanupReachError=0,m_cleanupFingerError=0,m_cleanupBarrelError=0,m_cleanupEdgeStretch=1;
    bool m_inspectRig=false;
    float m_inspectYaw=0,m_inspectPitch=0,m_inspectDistance=1.3f;Point3 m_inspectCenter{.12f,-.20f,.83f};
    Point3 inspectionPoint(Point3 p)const;
    void wornPanel(int x,int y,int width,int height,bool recess=false,bool materialPanel=false);
    // glow: the sheet its *_glow material draws with, lit by its own bright texels (none: no material glows).
    struct CreatureVisual {Mesh SoftwareRenderer::*mesh;Texture SoftwareRenderer::*texture;Fluid fluid;float bloodLight;Texture SoftwareRenderer::*glow=nullptr;};
    static constexpr std::array creatureVisuals{
     CreatureVisual{&SoftwareRenderer::m_enemyMesh,&SoftwareRenderer::m_enemyTexture,Fluid::Goo,1.f},
     CreatureVisual{&SoftwareRenderer::m_waspMesh,&SoftwareRenderer::m_waspTexture,Fluid::Goo,1.f},
     CreatureVisual{&SoftwareRenderer::m_bruteMesh,&SoftwareRenderer::m_bruteTexture,Fluid::Ichor,.9f},
     CreatureVisual{&SoftwareRenderer::m_wardenMesh,&SoftwareRenderer::m_wardenTexture,Fluid::Ichor,.9f},
     CreatureVisual{&SoftwareRenderer::m_mutantMesh,&SoftwareRenderer::m_mutantTexture,Fluid::Blood,.9f},
     CreatureVisual{&SoftwareRenderer::m_snatcherMesh,&SoftwareRenderer::m_snatcherTexture,Fluid::Blood,.9f},
     CreatureVisual{&SoftwareRenderer::m_chimeraMesh,&SoftwareRenderer::m_chimeraTexture,Fluid::Ichor,.9f},
     CreatureVisual{&SoftwareRenderer::m_transformedMesh,&SoftwareRenderer::m_transformedTexture,Fluid::Blood,.9f},
     CreatureVisual{&SoftwareRenderer::m_cursedMesh,&SoftwareRenderer::m_cursedTexture,Fluid::Oil,.75f,&SoftwareRenderer::m_cursedGlow},
     CreatureVisual{&SoftwareRenderer::m_minerMesh,&SoftwareRenderer::m_minerTexture,Fluid::Oil,.75f,&SoftwareRenderer::m_minerGlow},
     CreatureVisual{&SoftwareRenderer::m_pointerMesh,&SoftwareRenderer::m_pointerTexture,Fluid::Ichor,.9f}};
    static_assert(creatureVisuals.size()==size_t(CreatureKindCount));
    static_assert(creatureVisuals[size_t(CreatureKind::Machine)].fluid==Fluid::Oil,"the cursed equipment bleeds oil");
};
}

