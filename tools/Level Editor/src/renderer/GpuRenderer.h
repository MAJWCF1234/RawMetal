#pragma once
#include "SoftwareRenderer.h"
#include "DarkVision.h"
#include "GlassLight.h"
#include <functional>
#include <memory>
#include <utility>
#include <span>
namespace retro {
// Hardware rasterization; CPU scene/animation code and the deterministic
// software reference share the same triangle stream and authored materials.
class GpuRenderer {
public:
 explicit GpuRenderer(void* window=nullptr);
 ~GpuRenderer();
 void begin(int width,int height);
 void beginReuse();
 void setView(float eyeX,float eyeY,float eyeZ,float yaw,float pitch,float aspect,bool flashlight,float muzzleFlash,float elapsed=0.f);
 // The four nearest lamps for the analytic shafts (VR, or no post stage): world
 // x, y, top, bottom, their powers and their linear tones (WorldLight::tone).
 void setFogLights(const std::array<float,16>& lights,const std::array<float,4>& powers={1.f,1.f,1.f,1.f},const std::array<Point3,4>& tones={WorldLight{}.tone(),WorldLight{}.tone(),WorldLight{}.tone(),WorldLight{}.tone()});
 // Crisp keeps source texels square when magnified; smooth is plain bilinear.
 void setCrispTexels(bool crisp);
 void setEditorFloors(const std::vector<EditorFloorView>& floors,Vec2 origin);
 // Ambient occlusion, distance haze, wide bloom and grade (HDR, non-VR only).
 void setPostProcessing(bool enabled,bool occlusionView=false);
 // Mean room reflectance for material previews without a captured probe.
 // Negative restores the configured room average.
 void setRoomAlbedo(float reflectance);
 bool postProcessing()const;
 // Temporal anti-aliasing (windowed path only; headless frames stay exact).
 void setTemporalAA(bool enabled);
 // Cinematic lens in the window composite: depth of field with eased
 // autofocus, natural vignetting, chromatic aberration, film grain, halation.
 void setTiltShift(bool enabled);
 // Player lens settings: depth-of-field and lens-effect strength (1 = default look).
 void setLens(float depthOfField,float lensEffects);
 // Tests: copy exactly what the next present puts in the window (BGRA, surface size). Screenshots that skip
 // the window path never saw the settings bugs, which is why nobody's tests did either.
 void grabPresented(std::vector<std::uint32_t>* into);
 // Tests: headless readback uses the original analytic display curve.
 static void setReferenceDisplay(bool enabled);
 void setAtmosphere(const std::array<float,4>& atmosphere);
 bool beginStaticCache(int slot,std::uint64_t key);
 void endStaticCache(bool draw=true);
    // A capture set down part-built, out of sight of drawing and shadow passes; beginStaticCache with the same
    // slot and key takes it up again (cachePending says so beforehand).
    void pauseStaticCache();
    // The finished capture sorted on a worker; pollStaticCache uploads it once that is done (true then).
    // beginStaticCache for the same slot and key waits for it instead.
    void endStaticCacheLater();
    bool cacheFinishing(int slot,std::uint64_t key)const;
    bool pollStaticCache(int slot);
    bool cachePending(int slot,std::uint64_t key)const;
 void clearStaticCaches();
 // Tests run without a window, and a window is what asks for the blocks. True when geometry now goes through staging.
 bool useStagedStreams();
 bool streamsUnderway()const;std::size_t streamPagesUsed()const;
 void dumpStaticCaches(const std::string&path)const;
 void dropStaticCache(int slot);
 // Lamp shadow maps still queued: a changed lamp set redraws a bounded
 // number per frame, so a new view settles over several frames.
 bool shadowsPending()const;
 // The next frame draws every lamp shadow that is waiting, not its few a frame. For still pictures, which have no frame rate to spoil.
 void drawAllShadowsNext();
 // Static lamps (world x, y, z, range, intensity, kelvin, tint, shadows, fitting
 // half width, half depth, fitting top, clearance, yaw, gel r, g, b) lit per pixel
 // with cube shadow maps on static-cache geometry. Disabled: lamps stay in the CPU bake.
 void setLamps(const std::vector<std::array<float,16>>& lamps,bool enabled,int detail=1);
 // Whatever nobody drew comes out pink (lab void-*). Black passes for a dark corner; this passes for nothing at all.
 static inline bool nothingIsPink=false;
 // No window, but behave as if there were one: a profile of a game nobody plays is no use to anybody.
 static inline bool playPace=false;
 // Everything solid that is about to be drawn and stands still, as it goes to the card (lab flush-*). Called from more than one thread.
 struct StillFace {std::array<float,3> p[3];std::array<float,2> uv[3];std::array<float,3> normal;std::uint64_t material;bool model=false;};
 static inline std::function<void(int slot,const std::vector<StillFace>&)> onStillFaces;
 // Per-frame power (0..1) for the lamps last passed to setLamps, in the same
 // order: switching and flicker without a new key, grid or shadow redraw.
 void setLampPowers(const std::vector<float>& powers);
 // By the same index: whose shadows move. Everything drawn as an actor casts from it; castShadow is for what is not drawn
 // that way (the player's own body, which the player mostly cannot see but the wall can).
 void setLampCasts(const std::vector<std::uint8_t>& casts);
 bool shadowsNear(Point3 at,float radius)const;
 void castShadow(const MeshTriangle& face,Vec2 origin);
 // True darkness 0..1 (ambient fill and its floor, exposure ceiling, grade lift),
 // the muzzle flash falloff and the transient lights besides it (Game::weaponFlashes: NPC guns in
 // darkness, sparks and arcs; world xyz, strength, linear tone, reach). residue: the share of the ambient it may not
 // take (DarkVision.h darkResidue), 0 for none.
 void setDarkness(float darkness,float muzzleFalloff,const std::array<electric::Flash,4>& flashes,float residue=0);
 // The player's eyes (DarkVision.h): how much of the dark picture applies (0 none, and it costs nothing; below 0 the
 // capture stage meters its own frame), how adapted they are, how much they shimmer, and the clock the shimmer runs on.
 void setDarkVision(float amount,float adapted,float shimmer,float seconds);
 // The light of the last frame that finished. Not valid without the post pass (a headset, or effects off).
 DarkMeter darkMeter()const;
 // How much of the display grade lies over the view, 0 to 1 (World::displayGrade, eased by the caller).
 // Scales teal, contrast and saturation toward no grade at all, in the composite and in captures.
 void setGrade(float strength);
 // Sun: direction xyz + intensity, colour rgb + pad, then three cascades of
 // four vec4 (origin + texel size, right/up/forward with inverse extents).
 void setSun(const std::array<float,56>& sun);
 // The colour of the outdoor sky fill (World::skyAmbientTone); off keeps it white.
 // exposure: the ceiling on auto exposure under this sky (1 as by day).
 void setSkyAmbient(float r,float g,float b,bool on,float exposure=1.f);
 // Surfaces fade into the haze between start and end metres of depth (post.frag); end 0: no fade.
 void setViewFade(float start,float end,bool voidTone=false,float skyBall=0);   // skyBall: how far out a picture sky is painted, 0 none; voidTone: pixels with no surface take the haze colour
 // Would beginStaticCache(slot,key) rebuild (no cache there, or another key)? Reads nothing, changes nothing.
 // Boundaries of authored modules, before material sorting.
 void nextModule();
 // Between these, what goes into a cache is a model and not the building: where both are on one plane, the model is what you see.
 struct Models {GpuRenderer* card;bool was=false;Models(GpuRenderer* c):card(c){if(card)was=card->models(true);}~Models(){if(card)card->models(was);}Models(const Models&)=delete;};
 bool models(bool on);
 void addOpaqueWall(std::array<float,6> bounds);
 // Candidates are valid until the next addOpaqueWall or setView.
 std::uint64_t opaqueWallCandidates(const std::array<float,6>& bounds)const;
 bool behindOpaqueWall(const std::array<float,6>& bounds,std::uint64_t candidates=~0ull)const;
 bool hasStaticMesh(int slot)const;
 bool staticCacheCurrent(int slot,std::uint64_t key)const;
 // Draw an existing cache as it is (a stand-in while its replacement waits for a frame's bake budget); false if none.
 bool drawCached(int slot);
 // 0 the default sky; 1 the open zone (broken overcast, sun shafts, ground steam).
 void setSkyStyle(int style);
 // An ash storm's strength (0-1): the open-zone sky closes over brown (lampGrid.flags.w).
 void setStorm(float storm);
 // Painterly Horizon LOD: tags the static triangles submitted next. A real
 // mesh fades out past `lod` metres; an impostor quad (centre, half size,
 // yaw, atlas grid) fades in there and, for ground plants, out again at `farFade`.
 // The impostor's centre is the midpoint of its quad's opposite (uv -1/+1) corners.
 struct LodTag {float lod=0;bool impostor=false;float z=0,half=0,yaw=0,farFade=0;int columns=0,rows=0;};
 void setLodTag(const LodTag* tag);
 // Plant physbones (Foliage.h): the static triangles submitted next are plant `slot`'s (-1: none);
 // scene.vert bends them by the plant state set each frame (wind, then per slot), read after the lamp grid.
 void setPlantTag(int slot);
 void setPlants(const float* data,size_t floats);
 // The coloured glass near enough to matter, in the lamps' world, nearest first (GlassLight.h). After setLamps.
 void setColouredGlass(const std::vector<glasslight::Pane>& panes);
 // The basins of water near the eye, nearest first: box x1 y1 x2 y2 (world), surface, bed, waves, foam, then what a
 // metre of it takes from red, green and blue and how far you see, then the light it throws back and its murk.
 // over: the surface's height above the eye (below 0: dry); in: which basin the eye is in.
 static constexpr int MaxBasins=16,MaxDry=24,MaxSeaWindows=24;
 // The patch of waves (game/WaterField.h), n x n texels of `cell` metres from (x, y); null: the water lies flat.
 void setWaves(const std::int16_t* rgba,std::uint64_t serial,int n,float cell,float x,float y);
 void setWater(const std::vector<std::array<float,16>>& basins,float over,int in,const std::vector<std::array<float,8>>& dry={},const std::vector<std::array<float,8>>& windows={});
 // Light probes (LightProbes.h) of a map drawn this frame, at its world offset. Its irradiance
 // grid is uploaded when its key is new; its reflection probes are each captured once (six faces
 // through the scene pipeline, once the lamps' shadows are drawn), a few a frame in the window
 // and all at once headless, and again when the key changes.
 void useProbes(int level,const ProbeBake* bake,std::uint64_t key,Vec2 offset);
 bool reflectionsPending()const;
 std::uint64_t reflectionCaptures()const;
 // Paint that arrives while you watch (Wetness.h growToward). The Builder's picture only.
 void setLivePaint(bool on);
 void forgetLivePaint();   // another campaign: nothing on screen was painted by this hand
 bool livePaintMoving()const;
 void saveSunCascades(const char* prefix);
 std::uint64_t shadowFacesDrawn()const;
 std::uint64_t staticCacheHits()const;
 // The last finish()'s scene pass: draws, descriptor-set binds, pipeline binds, vertex-buffer binds,
 // triangles drawn from static caches, dynamic triangles drawn, actor triangles drawn, static caches
 // drawn, shadow-map draws (lamp faces + sun cascades), shadow triangles, dynamic vertex bytes and
 // actor bytes uploaded this frame.
 enum DrawStat {Draws,DescriptorBinds,PipelineBinds,BufferBinds,CachedTriangles,DynamicTriangles,ActorTriangles,CachesDrawn,ShadowDraws,ShadowTriangles,DynamicBytes,ActorBytes};
 std::array<std::uint64_t,12> drawStatistics()const;
 // The last headless finish(), in ms: CPU command recording, the wait for the GPU, the readback's
 // conversion to display pixels (the windowed path presents instead: zeros).
 std::array<double,3> finishTimes()const;
 void prepare(const SoftwareRenderer::Texture& texture);
 // Many at once, their pixels worked on every core (start-up, a map warmed).
 void prepare(const std::vector<const SoftwareRenderer::Texture*>& textures);
 // In order: a texture is made into a material, or (texture null) a place in the material
 // order is kept and written to reserveSlot, for a texture that comes later with it as sortSlot.
 struct PrepareItem {const SoftwareRenderer::Texture* texture=nullptr;std::uint32_t* reserveSlot=nullptr;};
 void prepare(const std::vector<PrepareItem>& items);
 // prepare/submit collect immutable atlases; finish flushes them before draw.
 void flushUploads();
 // Images, transfer submissions, staging allocations, uploaded bytes.
 std::array<std::uint64_t,4> uploadStatistics()const;
 void captureVrEye(std::vector<std::uint32_t>& pixels);
 // Windowed path: read back the post-processed scene (before the HUD
 // composite) of the last presented frame, tone mapped like headless frames.
 void captureScene(std::vector<std::uint32_t>& pixels,int& width,int& height,std::vector<float>* depth=nullptr);
 void updateDynamic(const SoftwareRenderer::Texture& texture);
 void clearDepth();
 // Vulkan 1.0 vertex-stage work. One six-sided light record per actor,
 // shared by every triangle; final attachment positions remain authoritative.
 int beginActor(const std::array<Point3,6>& normals,const std::array<float,6>& brightness,const std::array<SoftwareRenderer::NormalLighting,6>& lights,Vec2 origin,Vec2 eye,Point3 center,bool blended=false,bool filmPortrait=false);
 // Immutable for one draw: resolve texture ownership and surface constants
 // outside the per-triangle loop. Positions and UV arithmetic stay unchanged.
 struct ActorMaterial {std::uint64_t key=0;std::uint32_t sortKey=0;float emission=0,normal=-1,parallax=0,surface=0;};
 // light: the face's own scalar on the side brightness (lighting.x), as the CPU path's tri(light)
 // multiplies it: 1 for people; a creature's relief, pain flash, wing glow or dark lamp part.
 struct ActorTriangle {float position[3][4],uv[3][2],settings[4],actor,light;ActorTriangle()noexcept{}};
 struct ActorStream {std::span<ActorTriangle> triangles;std::uint32_t start=0;};
 ActorStream beginActorStream(size_t maximum);
 void actorStreamRun(std::uint32_t start,std::uint32_t count,const ActorMaterial&material);
 void endActorStream(const ActorStream&stream,std::uint32_t count);
 static void writeActorTriangle(ActorTriangle&out,const MeshTriangle&face,int actor,const ActorMaterial&material,float faceLight=1.f){
  out.settings[0]=material.emission;out.settings[1]=material.normal;out.settings[2]=material.parallax;out.settings[3]=material.surface;out.actor=float(actor);out.light=faceLight;
  for(size_t i=0;i<3;++i){const auto&v=face.v[i];auto&p=out.position[i];p[0]=v.p.x;p[1]=v.p.y;p[2]=v.p.z;p[3]=v.light;out.uv[i][0]=v.u;out.uv[i][1]=v.v;}
 }
 ActorMaterial prepareActorMaterial(const SoftwareRenderer::Texture& texture,float emissionScale=1.f);
 void submitActor(const MeshVertex& a,const MeshVertex& b,const MeshVertex& c,int actor,const ActorMaterial& material);
 // Cross-frame body/gun triangle reuse. Identity is exact float bits from the
 // caller; a hit resubmits retained world-space triangles with a fresh light slot.
 bool replayActorEmit(std::uint64_t slot,std::uint64_t identity,int actor);
 std::uint32_t actorEmitPosition()const;
 void commitActorEmit(std::uint64_t slot,std::uint64_t identity,std::uint32_t startTriangle);
 void clearActorEmitCache();
 void setActorEmitCaching(bool enabled);
 std::array<std::uint64_t,3> actorStatistics()const;
 // Whether this frame can hand its shaders the room behind a liquid (never in VR).
 bool seesThrough()const;
 void submit(MeshVertex a,MeshVertex b,MeshVertex c,const SoftwareRenderer::Texture& texture,float light,const std::array<Point3,2>& directions,const std::array<float,2>& weights,float flatResponse,bool normals,float emissionScale=1.f,float dissolve=0.f,const std::array<float,3>* bounceAir=nullptr,const SoftwareRenderer::CardLook* card=nullptr);
 void finish(std::vector<std::uint32_t>& pixels);
 bool hasSurface()const;
 bool vrActive()const;
 std::uint64_t mirrorFrames()const;
 void setVrEye(int eye,const std::array<float,16>& clip);
 // VR dynamic resolution: each eye is drawn into the top-left share `scale` (0.6-1, each axis) of its image and
 // SteamVR is told to stretch that part (VrRuntime::submit bounds). Set before the first eye of a frame.
 void setVrRenderScale(float scale);
 std::pair<int,int> surfaceExtent()const;
 void present(const std::uint32_t* overlay,int overlayWidth,int overlayHeight,bool underwater,float sceneDim,float damageFlash,float shotKick,float alarm=0,const std::uint8_t* rowsWithInk=nullptr);   // rows: one byte a row, 0 where the overlay is all clear
 const std::string& adapter()const;
 static bool testEmissionMips();
 static bool testDiffuseMips();
 static bool testGameDiffuseEncoding(const std::vector<const SoftwareRenderer::Texture*>& textures,std::array<uint64_t,4>& statistics,std::array<double,2>& milliseconds);
 static bool testNormalMips();
 // Lamp tones: white gels keep the blackbody, gels hold luminance under their cap,
 // and the packed half-float colour slots round-trip as normal finite floats.
 static bool testLampTones();
private:
 struct Impl;
 std::unique_ptr<Impl> m;
};
}
