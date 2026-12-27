#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"

#include "arena_dressing.hpp"

#include "arena_greybox.hpp"
#include "procgen.hpp"
#include "props.hpp"
#include "ui/menus.hpp"
#include "ui/theme.hpp"

#include "nu/assets/texture_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <imgui_internal.h> // ImGui::GetHoveredID (menu hover sound)

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>

namespace nine {

GameApp::GameApp() : nu::Application(nu::ApplicationDesc{"Nine Under", 1600, 900, false}) {}

void GameApp::configureCharacter(nu::CharacterDesc& desc) {
    desc.radius = kPlayerCapsuleRadius;
    desc.halfHeight = kPlayerCapsuleHalfHeight;
    desc.moveSpeed = kPlayerRunSpeed;
}

void GameApp::onInit() {
    NU_GAME_INFO("Game init - Arena I (The Grey Threshold) v{}.{}.{}", NU_VERSION_MAJOR, NU_VERSION_MINOR,
                 NU_VERSION_PATCH);
    if (deterministic()) {
        rng_.seed(1u);
    }
    loadTuningFile(false);
    loadSkillTreeFile(false);
    loadCurseFile(false);
    if (const auto id = argValue("--test-enemy")) {
        for (size_t i = 0; i < tuning_.enemies.size(); ++i) {
            if (*id == tuning_.enemies[i].id && static_cast<EnemyType>(i) != EnemyType::Velmora) { // she needs her wall: --start velmora
                testEnemy_ = static_cast<EnemyType>(i);
                break;
            }
        }
        if (*id == "wardens") {
            testEnemy_ = EnemyType::Warden;
            testBoth_ = true;
        }
        if (!testEnemy_) {
            throw std::invalid_argument("--test-enemy expects imp, hellhound, brute, warden, wardens, swarmer, nest or sludge");
        }
    }
    character().setFoothold(isFoothold);
    character().setVelocityFilter([this](const nu::Vec3& velocity, float dt) { 
        const nu::Vec3 dragged = isSimulating() && !dashActive() && !helpless() ? queenWind_ : nu::Vec3{0.0f};
        return walkAmongEnemies(velocity, dt) + dragged;
    });
    buildArenaOne();
    loadEnvModels();
    playerAnim_.load(renderer(), nu::Paths::resolveData("models/character/chr_scoriath.glb"));
    loadBonds();
    enemyAnim_.load(renderer(), tuning_.enemies);
    setupHotReload();
    motes_.init({-46.0f, -4.0f, -46.0f}, {46.0f, 11.0f, 46.0f}, 460);
    loadUiArt();
    camera().setFovY(kCameraFov);
    camera().setDistance(kCameraDistance);
    camera().setPivot(kPlayerShoulderAboveCenter + 0.25f, kCameraShoulder, 0.15f);
    loadSettings(settings_);
    if (const auto scale = argValue("--gui")) {
        devGui_ = std::strtof(scale->c_str(), nullptr);
    }
    ui::initTheme(imgui(), gui());
    applySettings();
    rescanSounds();
    restartWorldLoops();
    if (testEnemy_) {
        startPlay();
    } else {
        resetEncounter();
        enterMainMenu();
    }

    if (!testEnemy_) {
        comb_.prepare();
    }

    // Dev/automation: `--start <state>` skips the main menu (used for screenshots).
    if (const auto start = argValue("--start"); start && !testEnemy_) {
        if (*start == "play") {
            startPlay();
        } else if (*start == "intro") {
            startIntro();
        } else if (*start == "editor") {
            enterMapEditor();
        } else if (*start == "settings") {
            openSettings(AppScreen::MainMenu);
        } else if (*start == "controls") {
            openSettings(AppScreen::MainMenu);
            settingsTab_ = SettingsTab::Controls;
        } else if (*start == "credits") {
            openSettings(AppScreen::MainMenu);
            settingsTab_ = SettingsTab::Credits;
        } else if (*start == "pause") {
            startPlay();
            pauseGame();
        } else if (*start == "death") {
            startPlay();
            killPlayer();
        } else if (*start == "skills") {
            startPlay();
            toggleSkillTree();
        } else if (*start == "cleared") { // the gate goes down at once, without its scene
            startPlay();
            devOpenGate(false);
        } else if (*start == "gate") { // the last enemy has just fallen
            startPlay();
            devClearArena();
        } else if (*start == "vale") { // he walks through the open gate
            startPlay();
            devOpenGate(true);
            const nu::Vec3 at{0.0f, 0.0f, arena_.gateCenter.z + 5.0f};
            character().setPosition({at.x, terrain_.surfaceHeight(at) + kPlayerFootOffset + 0.05f, at.z});
            devAbilityPlan_.push_back({"exitwalk", 0.1f});
        } else if (*start == "comb") { // Arena II, on his feet
            startPlay();
            enterComb();
            finishIntro();
        } else if (*start == "velmora") { // Arena II, before her chamber: her nests are destroyed
            startPlay();
            enterComb();
            finishIntro();
            encounter_.comb = {3, 3, false};
            std::erase_if(enemies_, [](const Enemy& e) { return e.type != EnemyType::Velmora; });
            openWayToQueen();
            const nu::Vec3 at = comb_.queen() + nu::Vec3{0.5f, 0.0f, 31.0f};
            character().setPosition({at.x, terrain_.surfaceHeight(at) + kPlayerFootOffset + 0.05f, at.z});
        } else if (*start == "combwake") { // Arena II, as the ink fall leaves him there
            startPlay();
            enterComb();
        }
    }
    // Dev/automation: `--at x,z[,yaw[,pitch]]` puts Scoriath there (on the surface); `--cam
    // x,y,z,yaw,pitch` places the editor camera (in play: the picture is taken from there, without the HUD); `--nav 1` shows the nav grid in the editor;
    // `--autofire secs` holds Fire that long in play (scripted impact checks); `--aidebug 1`
    // draws enemy paths and AI states and logs where shots land; `--wave N` starts at wave N; `--autoability
    // q@1.5,dash@3,dashleft@5` uses abilities at those seconds into play (dashleft / dashright
    // steer the dash as if A / D were held; also barrier, ult, reload; bite60 deals 60 damage the barrier can take; walk / walkturn walk 1.6 s straight
    // or curving, hug8 presses against the nearest enemy for 8 s and orbit8 circles it, next is F6 on the testing ground, exitwalk through the gate; skip skips a cutscene; vale0.6 leaves that much of the vale; shot takes a screenshot at that play time next to `--screenshot`, which itself
    // fires later and quits; slay kills one targetable enemy; imp2.6 puts a badly hurt Imp 2.6 m in front of him, nest12 a nest 12 m, finish finishes it; wound0.4 leaves enemies that much of their HP);
    // `--level N` starts at level N; `--shotview file.ppm` paints what shots hit
    // from the camera, to hold against a screenshot: scenery that is missing there lets shots through;
    // `--orbit yaw,pitch,distance[,height]` looks at him from there while he keeps aiming where he was;
    // `--autoaim 1` keeps turning him to the nearest enemy (with --autofire: a fight that plays itself; 2: aims up and down too;
    // 3: first at a Warden behind his lantern);
    // `--camlog file.csv` writes what each drawn frame did to the picture;
    // `--place N` starts with the places before N (from 0) cleared, at the landing: `goto7` takes him there, `sweep` kills everyone in
    // the place he is in, `tolls` breaks both chains (all in `--autoability`).
    // `--windowed 1` stays in a window whatever the settings say, `--fullscreen 1` fills the screen (to time what the owner sees); `--nofog 1` clears the mist (to look at the map from above).
    // `--skills id,id` owns those skill tree nodes. `--wardens secs` starts at the den after a delay.
    const auto floats = [](const std::string& text) {
        std::vector<float> v;
        size_t at = 0;
        while (at < text.size()) {
            const size_t comma = text.find(',', at);
            v.push_back(std::strtof(text.substr(at, comma - at).c_str(), nullptr));
            at = comma == std::string::npos ? text.size() : comma + 1;
        }
        return v;
    };
    if (const auto at = argValue("--at"); at && screen_ == AppScreen::Playing) {
        if (const auto v = floats(*at); v.size() >= 2) {
            const nu::Vec3 p{v[0], 0.0f, v[1]};
            character().setPosition({p.x, terrain_.surfaceHeight(p) + kPlayerFootOffset + 0.05f, p.z});
            camera().yaw = v.size() >= 3 ? v[2] : camera().yaw;
            camera().pitch = v.size() >= 4 ? v[3] : camera().pitch;
            camera().setTarget(character().position());
            camera().update();
            if (!inComb() && p.z < arena_.gateCenter.z) {
                encounter_.valeLeft = 0.0f; // he has been through it
            }
        }
    }
    if (const auto cam = argValue("--cam"); cam && screen_ == AppScreen::MapEditor) {
        if (const auto v = floats(*cam); v.size() >= 5) {
            camera().setPosition({v[0], v[1], v[2]});
            camera().yaw = v[3];
            camera().pitch = v[4];
            camera().update();
        }
    }
    if (const auto cam = argValue("--cam"); cam && screen_ == AppScreen::Playing) {
        for (size_t from = 0; from < cam->size();) { // several, set apart by semicolons: view2@4 goes to the third
            const size_t to = std::min(cam->find(';', from), cam->size());
            devViews_.push_back(floats(cam->substr(from, to - from)));
            from = to + 1;
        }
        devView_ = devViews_.front();
    }
    if (const auto walk = argValue("--walk"); walk && screen_ == AppScreen::Playing) {
        for (size_t from = 0; from < walk->size();) {
            const size_t to = std::min(walk->find(';', from), walk->size());
            devTrail_.push_back(floats(walk->substr(from, to - from)));
            from = to + 1;
        }
    }
    devNoFog_ = argValue("--nofog").has_value();
    if (const auto left = argValue("--vale")) { // 1 whole .. 0 dissolved
        devVale_ = std::strtof(left->c_str(), nullptr);
    }
    if (const auto orbit = argValue("--orbit")) {
        devOrbit_ = floats(*orbit);
    }
    if (argValue("--probe")) {
        probeGround();
        probeChains();
        probeTraps();
    }
    if (const auto path = argValue("--shotview")) {
        writeShotView(*path);
    }
    // `--smash hits,secs[,again]` strikes every breakable prop that many times after `secs` of play, then every `again`.
    if (const auto smash = argValue("--smash")) {
        devSmashHits_ = std::atoi(smash->c_str());
        const size_t comma = smash->find(',');
        devSmashTimer_ = comma == std::string::npos ? 1.0f : std::strtof(smash->c_str() + comma + 1, nullptr);
        const size_t again = comma == std::string::npos ? comma : smash->find(',', comma + 1);
        devSmashAgain_ = again == std::string::npos ? 0.0f : std::strtof(smash->c_str() + again + 1, nullptr);
    }
    if (const auto fire = argValue("--autofire")) {
        devAutoFire_ = std::strtof(fire->c_str(), nullptr);
    }
    if (const auto aim = argValue("--autoaim")) {
        devAutoAim_ = std::max(1, std::atoi(aim->c_str()));
    }
    devUnhurt_ = argValue("--unhurt").has_value();
    if (argValue("--aidebug")) {
        aiDebug_ = true;
    }
    if (const auto plan = argValue("--autoability")) {
        size_t at = 0;
        while (at < plan->size()) {
            const size_t comma = plan->find(',', at);
            const std::string item = plan->substr(at, comma - at);
            at = comma == std::string::npos ? plan->size() : comma + 1;
            const size_t sep = item.find('@');
            if (sep != std::string::npos) {
                devAbilityPlan_.push_back({item.substr(0, sep), std::strtof(item.c_str() + sep + 1, nullptr)});
            }
        }
    }
    if (const auto wave = argValue("--wave"); wave && screen_ == AppScreen::Playing && arenaMap_.places.empty()) {
        // Skip to wave N (1-based): the placed enemies are gone and wave N rises from the ink.
        const int n = std::clamp(std::atoi(wave->c_str()), 1, waveCount());
        if (n > 1) {
            for (Enemy& enemy : enemies_) {
                enemy.alive = false;
                enemy.deathTime = -1.0f;
            }
            run_.wave = n - 2;
            encounter_.phase = EncounterPhase::Fighting;
        }
    }
    if (const auto place = argValue("--place"); place && screen_ == AppScreen::Playing) { // the places before this one (from 0) are behind him
        finishPlaces(std::atoi(place->c_str()));
    }
    if (const auto at = argValue("--wardens"); at && screen_ == AppScreen::Playing && arenaMap_.arena == 1) {
        devClearArena();
        encounter_.phase = EncounterPhase::Den;
        encounter_.phaseTimer = std::strtof(at->c_str(), nullptr);
        encounter_.bannerTimer = 0.0f;
    }
    if (const auto level = argValue("--level"); level && screen_ == AppScreen::Playing) {
        // Start at level N with the Nox and Pure Nox those levels pay (scripted checks).
        const int n = std::clamp(std::atoi(level->c_str()), 1, 99);
        const ProgressionGain gain = addXp(run_, totalXpForLevel(n, tuning_.economy), tuning_.economy);
        if (gain.levels > 0) {
            onLevelUp(gain); // shows the toast, as a real level-up would
        }
    }
    if (const auto skills = argValue("--skills"); skills && screen_ == AppScreen::Playing) {
        // Own these nodes from the start, free (scripted checks of the majors).
        size_t at = 0;
        while (at < skills->size()) {
            const size_t comma = skills->find(',', at);
            const std::string id = skills->substr(at, comma - at);
            at = comma == std::string::npos ? skills->size() : comma + 1;
            if (skillTree_.find(id) >= 0 && !ownsSkill(run_.skills, id)) {
                run_.skills.owned.push_back(id);
            } else {
                NU_LOG_WARN("--skills: no node \"{}\"", id);
            }
        }
        refreshSkills(false);
        NU_GAME_INFO("Dev: {} skills owned", run_.skills.owned.size());
    }
    if (const auto view = argValue("--skillview")) {
        // zoom,panX,panY[,nodeId]: frame the tree and pin a tooltip (scripted screenshots).
        float zoom = 1.0f;
        float panX = 0.0f;
        float panY = 0.0f;
        char node[64] = {};
        const int got = std::sscanf(view->c_str(), "%f,%f,%f,%63s", &zoom, &panX, &panY, node);
        if (got >= 1) {
            skillZoom_ = std::clamp(zoom, 0.6f, 1.8f);
            skillPan_ = {panX, panY};
        }
        if (got == 4) {
            skillForceHover_ = skillTree_.find(node);
        }
    }
    if (const auto view = argValue("--curseview")) {
        curseForceHover_ = std::atoi(view->c_str());
    }
    if (const auto path = argValue("--camlog")) {
        camLog_.open(*path);
        camLog_ << "time,aimPitch,pitch,yaw,roll,eyeY,distance,himX,himY,ult,moved,fov\n";
    }
    if (argValue("--nav") && screen_ == AppScreen::MapEditor) {
        editorShowNav_ = true;
        rebuildNavOverlay();
    }
}

void GameApp::onShutdown() {
    audio().stopAllLoops();
    destroyUiArt();
    enemyAnim_.destroy(renderer());
    playerAnim_.destroy(renderer());
    for (std::optional<nu::ModelAsset>& model : envModels_) {
        if (model) {
            model->destroy(renderer());
            model.reset();
        }
    }
    if (!meshesReady_) {
        return;
    }
    arenaMeshes_.destroy(renderer().meshes());
    vale_.destroy(renderer().meshes());
    comb_.destroy(renderer());
    terrainMeshes_.destroy(renderer().meshes());
    curbMeshes_.destroy(renderer().meshes());
    envArt_.destroy(renderer());
    if (navOverlayMesh_.indexCount > 0) {
        renderer().meshes().destroy(navOverlayMesh_);
    }
    abilityFx_.destroy(renderer().meshes());
    sludge_.destroy(renderer().meshes());
    hiveFx_.destroy(renderer().meshes());
    bile_.destroy(renderer().meshes());
    inkFx_.destroy(renderer().meshes());
    renderer().meshes().destroy(basaltMesh_);
    renderer().meshes().destroy(cubeMesh_);
    renderer().meshes().destroy(cylinderMesh_);
    renderer().meshes().destroy(playerMesh_);
    renderer().meshes().destroy(impMesh_);
    renderer().meshes().destroy(projectileMesh_);
    meshesReady_ = false;
}

std::filesystem::path GameApp::arenaMapPath() const {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    // Dev builds: the staged data/ folder is overwritten on every build, so the
    // map editor must save to the source assets/ tree.
    const std::filesystem::path sourceMapDir = std::filesystem::path(NU_GAME_ASSET_SOURCE_DIR) / "maps";
    if (std::filesystem::exists(sourceMapDir)) {
        return sourceMapDir / "arena_i.json";
    }
#endif
    return nu::Paths::resolveData("maps/arena_i.json");
}

void GameApp::buildArenaOne() {
    auto& factory = renderer().meshes();
    cubeMesh_ = factory.createCube(1.0f);
    cylinderMesh_ = factory.createCylinder(0.5f, 0.5f, 1.0f, 16);
    createLavaMeshes(factory);
    abilityFx_.create(factory);
    sludge_.create(factory);
    hiveFx_.create(factory);
    bile_.create(factory);
    inkFx_.create(factory);
    playerMesh_ = factory.createCapsule(0.4f, 0.5f, 10);
    impMesh_ = factory.createCapsule(0.35f, 0.45f, 10);
    projectileMesh_ = factory.createCube(1.0f);
    meshesReady_ = true;

    envArt_.load(renderer());
    if (testEnemy_) {
        buildTestingGround();
    } else {
        loadArenaOne();
    }
}

void GameApp::buildTestingGround() {
    arenaMap_.arena = 0;
    arenaMap_.waves.clear();
    arenaMap_.spawnPoint = {0.0f, 0.0f, 5.0f};
    constexpr int extent = 20;
    GroundShape square;
    square.size = {2.0f * extent, 0.0f, 2.0f * extent};
    square.round = 0.0f;
    square.rough = 0.0f;
    arena_.island.field = buildGroundField(std::span(&square, 1), false);
    terrain_.build(arenaMap_);
    // Something for the Scavenger Brute to find, out of the way of a fight.
    const auto put = [this](MapObjectKind kind, nu::Vec3 at) {
        MapObject prop;
        prop.kind = kind;
        prop.position = at;
        arenaMap_.objects.push_back(prop);
    };
    put(MapObjectKind::Urn, {-9.0f, 0.0f, -9.0f});
    put(MapObjectKind::Husk, {10.0f, 0.0f, -11.0f});
    put(MapObjectKind::Bones, {-12.0f, 0.0f, 8.0f});
    put(MapObjectKind::Coffin, {13.0f, 0.0f, 6.0f});
    put(MapObjectKind::Urn, {2.0f, 0.0f, -15.0f});
    if (testEnemy_ == EnemyType::Sludge) { // it hangs in the dark under its ceiling
        for (const nu::Vec3 at : {nu::Vec3{-3.5f, 0.0f, -1.5f}, nu::Vec3{5.5f, 0.0f, -7.5f}, nu::Vec3{-4.0f, 0.0f, -11.0f}}) {
            put(MapObjectKind::Brazier, at);
        }
    }
    rebuildMapCollisions();
    bakeNavGrid();

    // Two-metre squares make distances readable. One continuous collider keeps feet off seams.
    MeshBuilder mesh;
    for (int i = -extent; i < extent; i += 2) {
        for (int j = -extent; j < extent; j += 2) {
            const float x = static_cast<float>(i);
            const float z = static_cast<float>(j);
            mesh.quad({x, 0, z}, {x, 0, z + 2}, {x + 2, 0, z + 2}, {x + 2, 0, z},
                      nu::Vec3{(i + j) % 4 == 0 ? 0.85f : 0.65f});
        }
    }
    const auto solid = [&](nu::Vec3 center, nu::Vec3 half, bool wall) {
        if (wall) {
            mesh.box(glm::scale(glm::translate(nu::Mat4{1.0f}, center), half * 2.0f), nu::Vec3{0.45f});
        }
        terrainBodies_.push_back(physics().addBox(half, center, true));
        physics().setUserData(terrainBodies_.back(), surfaceUserData(Surface::Stone));
    };
    solid({0, -1, 0}, {extent, 1, extent}, false);
    for (float side : {-1.0f, 1.0f}) {
        const float edge = side * (extent + 0.5f);
        solid({edge, 2, 0}, {0.5f, 2, extent}, true);
        solid({0, 2, edge}, {extent + 1, 2, 0.5f}, true);
    }
    if (testEnemy_ == EnemyType::Sludge) { // something to hang from: a ceiling with ribs and a step in it, two walls, a pillar
        solid({0, 8.5f, -9}, {11, 0.5f, 10}, true);
        solid({5, 7.6f, -9}, {0.6f, 0.4f, 10}, true);
        solid({-7, 7.4f, -9}, {4, 0.6f, 10}, true);
        solid({0, 4, -19.4f}, {11, 4, 0.6f}, true);
        solid({-11.6f, 4, -9}, {0.6f, 4, 10}, true);
        solid({3.5f, 4, -4}, {0.7f, 4, 0.7f}, true);
    }
    nu::DrawItem floor;
    floor.mesh = terrainMeshes_.add(renderer().meshes(), mesh);
    envArt_.dress(floor, EnvMat::Limestone);
    ground_.draws.push_back(floor);
}

void GameApp::loadArenaOne() {
    arenaMap_ = makeDefaultArenaMap();
    const auto mapPath = arenaMapPath();
    if (std::filesystem::exists(mapPath)) {
        loadArenaMap(mapPath, arenaMap_);
    } else {
        saveArenaMap(mapPath, arenaMap_);
    }
    auto& factory = renderer().meshes();
    physics().setDebrisFilter(blocksShots); // loose pieces land on what you see
    arena_ = buildArenaOneGreybox(factory, physics(), arenaMeshes_, envArt_, arenaMap_);
    vale_.build(factory, arena_);
    rebuildWorld();
    std::error_code none;
    builtMap_ = std::filesystem::last_write_time(mapPath, none);
    NU_GAME_INFO("Arena I ready ({} static draw items)", arena_.draws.size());
}

void GameApp::snapMapToTerrain() {
    for (MapObject& obj : arenaMap_.objects) {
        if (!isTerrainKind(obj.kind) && !hangs(obj)) {
            obj.position.y = terrain_.surfaceHeight(obj.position);
        }
    }
}

void GameApp::rebuildTerrainVisuals() {
    terrain_.build(arenaMap_, arena_.island.field);
    snapMapToTerrain();
    const auto started = std::chrono::steady_clock::now();
    terrainMeshes_.destroy(renderer().meshes());
    ground_ = buildArenaGround(renderer().meshes(), terrainMeshes_, envArt_, arena_.island, terrain_,
                               nu::Vec2{arenaMap_.spawnPoint.x, arenaMap_.spawnPoint.z}, arenaMap_.objects);
    NU_GAME_INFO("Ground rebuilt in {} ms", std::chrono::duration_cast<std::chrono::milliseconds>(
                                                std::chrono::steady_clock::now() - started).count());
}

void GameApp::rebuildWorld() {
    chainFloors_.clear();
    rebuildTerrainVisuals();
    for (nu::PhysicsBodyId& id : terrainBodies_) {
        physics().removeBody(id);
    }
    terrainBodies_.clear();
    const nu::PhysicsBodyId groundBody = physics().addMesh(ground_.collisionVertices, ground_.collisionIndices);
    physics().setUserData(groundBody, surfaceUserData(Surface::Stone));
    terrainBodies_.push_back(groundBody);
    for (const TerrainBox& box : ground_.colliders) {
        terrainBodies_.push_back(physics().addBox(box.halfExtents, box.center, box.rotation, true));
        physics().setUserData(terrainBodies_.back(), surfaceUserData(Surface::Stone));
    }
    addShotBodies(ground_.pieces, 1.0f, physics(), &terrainBodies_);
    addShotBodies(ground_.litter, 1.0f, physics(), &terrainBodies_);
    ground_.pieces = SceneBuilder{};
    ground_.litter = SceneBuilder{};
    ground_.collisionVertices.clear();
    ground_.collisionIndices.clear();
    rebuildMapCollisions();
    bakeNavGrid();
}

void GameApp::rebuildMapCollisions() {
    // Rebuilt after editor changes and on play entry. Everything that was broken stands again.
    for (std::vector<nu::PhysicsBodyId>& bodies : mapBodies_) {
        for (nu::PhysicsBodyId& id : bodies) {
            physics().removeBody(id);
        }
    }
    clearShards();
    mapBodies_.assign(arenaMap_.objects.size(), {});
    breakables_.assign(arenaMap_.objects.size(), {});
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        breakables_[i].hangs = hangs(arenaMap_.objects[i]);
        addPropBodies(i);
    }
    rebuildObstacles();
}

void GameApp::bakeNavGrid() {
    nu::Vec2 lo;
    nu::Vec2 hi;
    arena_.island.bounds(lo, hi);
    lo = glm::floor(lo); // whole metres, as the terrain pieces are placed
    IslandShape island = arena_.island;
    island.bars.clear(); // the drawbridge holds enemies back itself while it is up (clampInside)
    nav_ = nine::bakeNavGrid(terrain_, navObstacles_, lo, hi,
                             [&island](nu::Vec2 p) { return island.walkable(p, 0.8f, false); });
    NU_GAME_INFO("Nav grid baked: {} x {} cells, {} walkable", nav_.width, nav_.depth, nav_.walkableCount());
}

void GameApp::probeGround() {
    constexpr float kStep = 0.25f;
    constexpr float kFromAbove = 14.0f;
    constexpr float kTolerance = 0.12f; // ramps and stairs collide along the nosings, not the treads
    nu::Vec2 lo;
    nu::Vec2 hi;
    arena_.island.bounds(lo, hi);
    lo.y = std::min(lo.y, arena_.island.pathMin.y);
    int samples = 0;
    int holes = 0;
    int low = 0;
    for (float z = lo.y; z <= hi.y; z += kStep) {
        for (float x = lo.x; x <= hi.x; x += kStep) {
            const nu::Vec2 p{x, z};
            if (!arena_.island.walkable(p, 0.05f, true)) {
                continue;
            }
            ++samples;
            const float expected = terrain_.surfaceHeight(p);
            // Start just above the surface, so a wall top or a lintel overhead is not the "ground".
            auto hit = physics().raycast({x, expected + 0.6f, z}, {0.0f, -1.0f, 0.0f}, kFromAbove, blocksCamera);
            if (!hit) { // a basin rim slopes across the 0.4 m band: the ray began under it
                hit = physics().raycast({x, expected + 2.5f, z}, {0.0f, -1.0f, 0.0f}, kFromAbove, blocksCamera);
            }
            if (!hit) {
                if (++holes <= 12) {
                    NU_LOG_WARN("probe: hole at ({:.2f}, {:.2f})", x, z);
                }
            } else if (hit->position.y < expected - kTolerance) {
                if (++low <= 12) {
                    NU_LOG_WARN("probe: ground at ({:.2f}, {:.2f}) is {:.2f}, expected {:.2f}", x, z, hit->position.y,
                                expected);
                }
            }
        }
    }
    NU_GAME_INFO("probe: {} samples, {} holes, {} lower than the surface height", samples, holes, low);

    // Containment: from just inside the edge, something must stop him within 3 m of it, at his
    // waist and from a terrace beside it. The path behind the gate is checked the same way.
    int leaks = 0;
    const auto outward = [&](const nu::Vec2& from, const nu::Vec2& dir, float floor = 0.0f, bool terraces = false) {
        for (const float up : {1.0f, terraces ? 6.0f : 1.8f}) {
            const float y = floor + up;
            if (!physics().raycast({from.x, y, from.y}, {dir.x, 0.0f, dir.y}, 4.0f, blocksMovement) && ++leaks <= 12) {
                NU_LOG_WARN("probe: nothing holds him in at ({:.2f}, {:.2f}), height {:.1f}", from.x, from.y, y);
            }
        }
    };
    const IslandShape& island = arena_.island;
    for (const GroundEdge& e : island.walkEdges()) {
        const nu::Vec2 mid = (e.a + e.b) * 0.5f;
        if (std::abs(mid.x) > island.pathMax.x + 0.5f || mid.y > 0.0f) {
            outward(mid - e.out, e.out, island.height(mid), !inComb());
        }
    }
    if (inComb()) { // no path, no den and no husks here
        NU_GAME_INFO("probe: {} leaks around the edge", leaks);
        return;
    }
    for (float z = island.pathMin.y + 0.3f; z < island.wallZ - 1.5f; z += 0.5f) {
        outward({0.0f, z}, {1.0f, 0.0f});
        outward({0.0f, z}, {-1.0f, 0.0f});
    }
    outward({0.0f, island.pathMin.y + 1.0f}, {0.0f, -1.0f});
    NU_GAME_INFO("probe: {} leaks around the edge", leaks);

    // The Wardens' den: whoever runs, jumps or falls at its front is stopped before the dark.
    int open = 0;
    const nu::Quat denTurn = glm::angleAxis(arena_.den.yaw, nu::Vec3{0.0f, 1.0f, 0.0f});
    for (float y = 0.3f; y < 11.0f; y += 0.5f) {
        for (float x = -5.0f; x <= 5.0f; x += 0.5f) {
            const nu::Vec3 from = arena_.den.mouth + denTurn * nu::Vec3{x, y, 3.0f};
            if (!physics().raycast(from, -arena_.den.facing, 3.6f, blocksMovement) && ++open <= 12) {
                NU_LOG_WARN("probe: the den is open at x {:.1f}, height {:.1f}", x, y);
            }
        }
    }
    NU_GAME_INFO("probe: {} ways into the den", open);

    // Ways: from every husk and crevice, and from all over a place, to all over it (no enemy hunts from place to place).
    std::vector<nu::Vec2> ends;
    size_t ways = 0;
    for (const MapObject& obj : arenaMap_.objects) {
        if ((obj.kind == MapObjectKind::Husk && obj.variant == kHuskFull) || obj.kind == MapObjectKind::Crevice) {
            const float out = obj.kind == MapObjectKind::Crevice ? kCreviceOut * obj.scale : 0.0f;
            const float yaw = glm::radians(obj.yaw);
            ends.emplace_back(obj.position.x + std::sin(yaw) * out, obj.position.z + std::cos(yaw) * out);
            ++ways;
        }
    }
    for (float z = lo.y; z <= hi.y; z += 13.0f) {
        for (float x = lo.x; x <= hi.x; x += 13.0f) {
            if (nav_.isWalkable({x, z})) {
                ends.emplace_back(x, z);
            }
        }
    }
    int lost = 0;
    int asked = 0;
    double worst = 0.0;
    double worstDrop = 0.0; // with ledges to jump down from
    int drops = 0;
    for (size_t i = 0; i < ends.size(); ++i) {
        for (size_t j = 0; j < ends.size(); ++j) {
            if (i == j || placeAt(arenaMap_, {ends[i].x, 0.0f, ends[i].y}) != placeAt(arenaMap_, {ends[j].x, 0.0f, ends[j].y})) {
                continue;
            }
            ++asked;
            const auto began = std::chrono::steady_clock::now();
            const bool reached = pathfinder_.find(nav_, ends[i], ends[j]).reached;
            worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
            const auto again = std::chrono::steady_clock::now();
            const NavPath path = pathfinder_.find(nav_, ends[i], ends[j], EnemyArchetype{}.dropHeight);
            worstDrop = std::max(worstDrop, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - again).count());
            drops += std::find(path.leaps.begin(), path.leaps.end(), 1) != path.leaps.end() ? 1 : 0;
            if (!reached && ++lost <= 12) {
                NU_LOG_WARN("probe: no way from ({:.1f}, {:.1f}) to ({:.1f}, {:.1f})", ends[i].x, ends[i].y, ends[j].x, ends[j].y);
            }
        }
    }
    NU_GAME_INFO("probe: {} of {} ways not found ({} husks and crevices), slowest search {:.2f} ms; {} jump down a ledge, slowest {:.2f} ms", lost, asked, ways, worst, drops, worstDrop);
}

void GameApp::writeShotView(const std::filesystem::path& path) {
    constexpr int kWidth = 800;
    constexpr int kHeight = 450;
    const nu::Vec3 forward = camera().forward();
    const nu::Vec3 right = camera().right();
    const nu::Vec3 up = glm::cross(right, forward);
    const float tall = std::tan(glm::radians(kCameraFov) * 0.5f);
    constexpr nu::Vec3 kColors[] = {{0.8f, 0.8f, 0.8f}, {0.9f, 0.55f, 0.2f}, {0.4f, 0.6f, 1.0f}, {1.0f, 0.95f, 0.6f}, {0.7f, 0.3f, 0.9f}, {0.8f, 0.4f, 0.25f}, {0.15f, 0.15f, 0.15f}}; // by Surface
    std::ofstream file(path, std::ios::binary);
    file << "P6\n" << kWidth << " " << kHeight << "\n255\n";
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const float u = (2.0f * (static_cast<float>(x) + 0.5f) - kWidth) / kHeight;
            const float v = 1.0f - 2.0f * (static_cast<float>(y) + 0.5f) / kHeight;
            const nu::Vec3 dir = glm::normalize(forward + right * (u * tall) + up * (v * tall));
            nu::Vec3 color{0.0f};
            if (const auto hit = physics().raycast(camera().position(), dir, 300.0f, blocksShots)) {
                const float light = 0.25f + 0.75f * std::max(0.0f, glm::dot(hit->normal, glm::normalize(nu::Vec3{0.4f, 0.8f, 0.5f})));
                color = kColors[static_cast<size_t>(surfaceFromUserData(hit->userData))] * light;
            }
            for (int c = 0; c < 3; ++c) {
                file.put(static_cast<char>(static_cast<unsigned char>(color[c] * 255.0f)));
            }
        }
    }
    NU_GAME_INFO("Shot view written to {}", path.string());
}

SceneryModels GameApp::sceneryModels() const {
    SceneryModels m;
    m.art = &envArt_;
    for (size_t k = 0; k < envModels_.size(); ++k) {
        if (envModels_[k]) {
            m.overrides[k] = &*envModels_[k];
        }
    }
    return m;
}

void GameApp::loadEnvModels() {
    for (size_t k = 0; k < envModels_.size(); ++k) {
        const auto kind = static_cast<MapObjectKind>(k);
        if (envModels_[k]) {
            envModels_[k]->destroy(renderer());
            envModels_[k].reset();
        }
        if (!isPropKind(kind)) {
            continue;
        }
        const auto path = nu::Paths::resolveData(std::string("models/env/") + mapObjectKindName(kind) + ".glb");
        if (!std::filesystem::exists(path)) {
            continue;
        }
        if (auto model = nu::ModelAsset::load(renderer(), path)) {
            envModels_[k] = std::move(*model);
            NU_GAME_INFO("Loaded env model {}", path.string());
        }
    }
}

std::filesystem::path GameApp::tuningPath() const {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    // Dev builds read the source file, so a save while playing reaches the game without a build.
    const std::filesystem::path source = std::filesystem::path(NU_GAME_ASSET_SOURCE_DIR) / "data" / "tuning.json";
    if (std::filesystem::exists(source)) {
        return source;
    }
#endif
    return nu::Paths::resolveData("data/tuning.json");
}

void GameApp::loadTuningFile(bool reload) {
    const auto path = tuningPath();
    std::vector<std::string> warnings;
    std::string error;
    if (!loadTuning(path, tuningBase_, warnings, error)) {
        NU_LOG_WARN("Tuning not loaded ({}); keeping the {} values", error, reload ? "previous" : "built-in");
        return;
    }
    for (const std::string& w : warnings) {
        NU_LOG_WARN("tuning.json: {}", w);
    }
    NU_GAME_INFO("Tuning {} from {}", reload ? "reloaded" : "loaded", path.string());
    // Live values (damage, speeds, cooldowns, ranges) are read from tuning_ every use. Only the
    // values copied into running state need applying: max HP (keeping the HP fraction, so a full
    // bar stays full) and the clip (refreshSkills), and enemy HP.
    refreshSkills(true);
    if (!reload) {
        return;
    }
    for (Enemy& enemy : enemies_) {
        const float newMax = archetype(enemy).maxHp;
        if (newMax > 0.0f && enemy.maxHp > 0.0f && newMax != enemy.maxHp) {
            enemy.hp = std::min(newMax, enemy.hp * newMax / enemy.maxHp);
            enemy.maxHp = newMax;
        }
    }
}

std::filesystem::path GameApp::skillTreePath() const {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    const std::filesystem::path source = std::filesystem::path(NU_GAME_ASSET_SOURCE_DIR) / "data" / "skill_tree.json";
    if (std::filesystem::exists(source)) {
        return source;
    }
#endif
    return nu::Paths::resolveData("data/skill_tree.json");
}

void GameApp::loadSkillTreeFile(bool reload) {
    const auto path = skillTreePath();
    std::vector<std::string> warnings;
    std::string error;
    if (!loadSkillTree(path, skillTree_, warnings, error)) {
        NU_LOG_WARN("Skill tree not loaded ({}); keeping the {} tree", error, reload ? "previous" : "empty");
        return;
    }
    for (const std::string& w : warnings) {
        NU_LOG_WARN("skill_tree.json: {}", w);
    }
    NU_GAME_INFO("Skill tree {} from {} ({} nodes)", reload ? "reloaded" : "loaded", path.string(),
                 skillTree_.nodes.size());
    refreshSkills(true);
}

void GameApp::refreshSkills(bool keepHpFraction) {
    const SkillFlags before = skillFlags_;
    tuning_ = applySkillEffects(tuningBase_, skillTree_, run_.skills);
    skillFlags_ = skillFlags(skillTree_, run_.skills);

    const float newMax = tuning_.player.maxHp;
    if (newMax > 0.0f && run_.maxHp > 0.0f && newMax != run_.maxHp) {
        if (keepHpFraction) {
            run_.hp = std::min(newMax, run_.hp * newMax / run_.maxHp);
        } else { // a skill: the extra rock comes with its HP
            run_.hp = std::clamp(run_.hp + (newMax - run_.maxHp), 0.0f, newMax);
        }
        run_.maxHp = newMax;
    }
    player_.shotsInClip = std::clamp(player_.shotsInClip, 0, std::max(0, tuning_.player.clipSize - 1));
    if (hasSkill(SkillFlag::TwinFlow) && !before[static_cast<size_t>(SkillFlag::TwinFlow)]) {
        player_.waveCharges = waveMaxCharges(); // the new charge is ready at once
    }
    player_.waveCharges = std::min(player_.waveCharges, waveMaxCharges());
}

void GameApp::setupHotReload() {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    hotReload_.watch(tuningPath(), [this](const std::filesystem::path&) { loadTuningFile(true); });
    hotReload_.watch(skillTreePath(), [this](const std::filesystem::path&) { loadSkillTreeFile(true); });
    hotReload_.watch(cursePath(), [this](const std::filesystem::path&) { loadCurseFile(true); });
#endif
    const auto modelsDir = nu::Paths::resolveData("models");
    hotReload_.watchDirectory(modelsDir, ".glb", [this](const std::filesystem::path& path) {
        if (path.parent_path().filename() == "env") {
            renderer().waitIdle();
            loadEnvModels();
        }
    });
}

void GameApp::loadUiArt() {
    destroyUiArt();
    ui::HudArt art{};
    for (size_t i = 0; i < uiArt_.size(); ++i) {
        const auto path = nu::Paths::resolveData(ui::artFile(static_cast<ui::Art>(i)));
        auto cpu = nu::loadTextureCpu(path);
        if (!cpu) {
            NU_GAME_INFO("Missing HUD image {}", path.string());
            continue;
        }
        // UNORM, not sRGB: ImGui draws straight to the UNORM swapchain without re-encoding, so an
        // sRGB view would linearize the image and show it gamma-darkened.
        uiArt_[i].image = nu::uploadTexture(renderer().device(), *cpu, false);
        uiArt_[i].descriptor = ImGui_ImplVulkan_AddTexture(uiArt_[i].image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        art[i] = texRef(uiArt_[i].descriptor);
    }
    hud_.setArt(art);
}

void GameApp::destroyUiArt() {
    for (UiIcon& icon : uiArt_) {
        if (icon.descriptor) {
            ImGui_ImplVulkan_RemoveTexture(icon.descriptor);
            icon.descriptor = VK_NULL_HANDLE;
        }
        renderer().device().destroyImage(icon.image);
    }
}

void GameApp::applySettings() {
    window().setFullscreen((settings_.fullscreen || argValue("--fullscreen")) && !argValue("--windowed"));
    input().setLookSensitivity(settings_.mouseSensitivity);
    applyVolumes();
    applyControls();
    ui::applyStyle(gui());
}

void GameApp::applyControls() {
    const InputBindings& b = settings_.controls;
    input().setMoveBindings(b[Action::MoveForward], b[Action::MoveBack], b[Action::MoveLeft], b[Action::MoveRight]);
    for (size_t i = 0; i < kActionCount; ++i) {
        std::string label = nu::inputBindingLabel(b.bind[i]);
        for (char& c : label) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        actionKeyLabels_[i] = std::move(label);
    }
}

bool GameApp::actionDown(Action action) {
    return input().bindingDown(settings_.controls[action]);
}

bool GameApp::actionPressed(Action action) {
    return input().bindingPressed(settings_.controls[action]);
}

bool GameApp::consumeActionPressed(Action action) {
    return input().consumeBindingPressed(settings_.controls[action]);
}

bool GameApp::isSimulating() const {
    return screen_ == AppScreen::Playing && !skillTreeOpen_;
}

nu::Vec3 GameApp::playerFlatForward() {
    nu::Vec3 f = camera().forward();
    f.y = 0.0f;
    const float len = glm::length(f);
    if (len < 1.0e-4f) {
        return {0.0f, 0.0f, 1.0f};
    }
    return f / len;
}

nu::Vec3 GameApp::playerFlatMoveDir() {
    const nu::Vec2 move = input().moveAxis();
    if (glm::length(move) < 0.15f) {
        return playerFlatForward();
    }
    const nu::Vec3 forward = playerFlatForward();
    const nu::Vec3 right = glm::normalize(glm::cross(forward, nu::Vec3{0.0f, 1.0f, 0.0f}));
    nu::Vec3 dir = right * move.x + forward * move.y;
    const float len = glm::length(dir);
    if (len < 1.0e-4f) {
        return forward;
    }
    return dir / len;
}

void GameApp::enterMainMenu() {
    if (inComb()) {
        leaveComb();
        restartWorldLoops();
        clearBoard(-90.0f);
        resetEncounterState();
    }
    if (testEnemy_) {
        testEnemy_.reset();
        testBoth_ = false;
        loadArenaOne();
        restartWorldLoops();
        resetEncounter();
    }
    closeSkillTree();
    screen_ = AppScreen::MainMenu;
    encounter_.valeLeft = 1.0f; // the menu never gives it away
    gameplayActive_ = false;
    freeCameraMode_ = false;
    camera().setMode(nu::CameraMode::ThirdPerson);
    input().setRelativeMouse(false);
}

void GameApp::openSettings(AppScreen returnScreen) {
    closeSkillTree();
    settingsReturn_ = returnScreen;
    settingsTab_ = SettingsTab::General;
    screen_ = AppScreen::Settings;
    gameplayActive_ = false;
    input().setRelativeMouse(false);
}

void GameApp::closeSettings() {
    playUiBack();
    applySettings();
    saveSettings(settings_);
    if (settingsReturn_ == AppScreen::Paused) {
        screen_ = AppScreen::Paused;
        return;
    }
    enterMainMenu();
}

void GameApp::nextTestEnemy() {
    testBoth_ = testEnemy_ == EnemyType::Warden && !testBoth_;
    if (!testBoth_) {
        testEnemy_ = static_cast<EnemyType>((static_cast<size_t>(*testEnemy_) + 1) % static_cast<size_t>(EnemyType::Velmora)); // all but her
    }
}

void GameApp::startPlay() {
    leaveComb();
    if (!testEnemy_) {
        // The ground takes seconds to build: only for a map that has changed since.
        std::error_code none;
        const auto saved = std::filesystem::last_write_time(arenaMapPath(), none);
        if (!none && saved != builtMap_) {
            loadArenaMap(arenaMapPath(), arenaMap_);
            rebuildWorld();
            builtMap_ = saved;
        } else {
            rebuildMapCollisions(); // everything he broke stands again
        }
    }
    rescanSounds(); // dev: pick up sound files dropped in since the last run
    restartWorldLoops();
    resetEncounter();
    screen_ = AppScreen::Playing;
    gameplayActive_ = true;
    freeCameraMode_ = false;
    camera().setMode(nu::CameraMode::ThirdPerson);
    camera().yaw = -90.0f;
    camera().pitch = kCameraPitch;
    skillTreeOpen_ = false;
    input().setRelativeMouse(true);
}

// ---- Intro: Scoriath wakes on the shore of Inkin (PLAYTEST point 4) ----------------------------
// The camera starts low over the water in the mist, drifts in to his shoulder while his cracks
// reignite, then hands over control and the arena banner. Any key skips it.

void GameApp::startIntro() {
    startPlay();
    beginWake(-90.0f);
}

void GameApp::beginWake(float yaw) {
    wakeYaw_ = yaw;
    screen_ = AppScreen::Intro;
    gameplayActive_ = false;
    introTime_ = 0.0f;
    playerAnim_.trigger(PlayerAction::Wake, nu::Vec3{0.0f}, kIntroLieTime);
    playerAnim_.update(0.0f, playerAnimInput()); // down already: no frame of him standing
    playerAnim_.holdPose();
    updateIntro(0.0f);
}

void GameApp::updateIntro(float dt) {
    if (screen_ != AppScreen::Intro) {
        return;
    }
    introTime_ += dt;
    // Keys are skipped from the fixed step (pollIntroSkip), where press latches live; the mouse
    // edge is per frame, so it is read here.
    const bool skip = introTime_ > kIntroSkipDelay && input().mousePressed(nu::MouseButton::Left);
    if (skip || introTime_ >= kIntroDuration) {
        finishIntro();
        return;
    }
    const float t = std::clamp(introTime_ / kIntroCameraTime, 0.0f, 1.0f);
    const float s = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); // smootherstep
    camera().setMode(nu::CameraMode::ThirdPerson);
    camera().yaw = wakeYaw_ + 32.0f * (1.0f - s);
    camera().pitch = kIntroStartPitch + (kCameraPitch - kIntroStartPitch) * s;
    camera().setDistance(kIntroStartDistance + (kCameraDistance - kIntroStartDistance) * s);
    camera().setTarget(character().position());
    camera().update();
}

void GameApp::pollIntroSkip() {
    // Consume the press either way, so a key hit during the first moment can't carry over.
    // Enter, or the Ultimate / Barrier keys (Space / E by default).
    bool pressed = input().consumeKeyPressed(nu::Key::Enter);
    pressed |= consumeActionPressed(Action::Ultimate);
    pressed |= consumeActionPressed(Action::Barrier);
    if (pressed && introTime_ > kIntroSkipDelay) {
        finishIntro();
    }
}

void GameApp::finishIntro() {
    if (screen_ != AppScreen::Intro) {
        return;
    }
    screen_ = AppScreen::Playing;
    gameplayActive_ = true;
    camera().yaw = wakeYaw_;
    camera().pitch = kCameraPitch;
    camera().setDistance(kCameraDistance);
    if (introTime_ < kIntroDuration) { // skipped: on his feet at once. Seen to the end, robe and fire just carry on
        playerAnim_.reset(playerAnimInput());
        bodyFire_.reset();
    }
    // The key or click that skipped must not also cast: drop every latched press, ignore
    // abilities for a moment, and don't fire until the mouse button has been let go.
    input().clearPressedLatches();
    abilityInputLockout_ = kIntroAbilityLockout;
    requireFireRelease_ = true;
    NU_GAME_INFO("Intro finished after {:.1f}s", introTime_);
}

void GameApp::pauseGame() {
    if (screen_ != AppScreen::Playing) {
        return;
    }
    closeSkillTree();
    screen_ = AppScreen::Paused;
    gameplayActive_ = false;
    input().setRelativeMouse(false);
}

void GameApp::resumeGame() {
    if (screen_ != AppScreen::Paused) {
        return;
    }
    screen_ = AppScreen::Playing;
    gameplayActive_ = true;
    input().setRelativeMouse(true);
}

void GameApp::resetEncounter() {
    // A new run (New Run or Rise Again): nothing carries over from the last one.
    run_ = newRunState(tuningBase_.player.maxHp);
    player_ = PlayerCombat{};
    skillFlags_ = {};
    refreshSkills(false); // no skills: tuning_ = tuningBase_
    skillPan_ = {0.0f, 0.0f};
    skillZoom_ = 1.0f;
    skillBurstNode_ = -1;
    skillSeen_ = {};
    clearBoard(-90.0f); // face the gate from the shore spawn
    resetEncounterState();
    resetCurses();
}

void GameApp::clearBoard(float yaw) {
    moveOverride_.reset();
    projectiles_.clear();
    snares_.clear();
    chainBits_.clear();
    scorchZones_.clear();
    abilityFx_.reset();
    sludge_.reset();
    bile_.reset();
    inkFx_.reset();
    impactFx_.reset();
    xpTrails_.reset();
    xpSources_.clear();
    trailParticles_.clear();
    impactParticles_.clear();
    impactDecals_.clear();
    impactFlashes_.clear();
    lavaWaves_.clear();
    damageNumbers_.clear();
    drainEmbers_.clear();
    finisherView_ = heldFinisherView_ = 0.0f;
    tollView_ = heldTollView_ = 0.0f;
    hitstopTimer_ = 0.0f;
    cameraFeel_.reset();
    hitPacer_ = HitPacer{};
    cameraRise_ = CameraRise{};
    footing_.reset();
    fury_ = blast_ = 0.0f;
    levelToastTimer_ = 0.0f;
    skillTreeOpen_ = false;
    character().setPosition(spawnPosition());
    camera().yaw = yaw;
    camera().pitch = kCameraPitch;
    cameraReach_ = CameraReach{};
    camera().setMaxDistance(cameraReach_.reach());
    camera().setTarget(character().position());
    camera().update();
    playerAnim_.reset(playerAnimInput());
    bodyFire_.reset();
    syncEnemiesFromMap();
    restoreProps();
}

nu::Vec3 GameApp::spawnPosition() const {
    // The map's spawn y is an editor marker height, not the ground: stand the capsule on the
    // surface (on the landing slab, if there is one) so he wakes on stone instead of dropping onto it.
    const float feet = terrain_.surfaceHeight(arenaMap_.spawnPoint) + ground_.landingTop + 0.005f;
    return {arenaMap_.spawnPoint.x, feet + kPlayerFootOffset, arenaMap_.spawnPoint.z};
}

void GameApp::killPlayer() {
    if (screen_ != AppScreen::Playing && screen_ != AppScreen::Paused) {
        return;
    }
    closeSkillTree();
    run_.hp = 0.0f;
    player_.windups.clear();
    player_.braceTimer = 0.0f;
    player_.knock = {};
    player_.caughtBy = -1;
    dropBonds();
    moveOverride_.reset(); // struck dead while he slides
    player_.ultTimer = player_.ultWindup = player_.ultHold = 0.0f; // the fury goes out with him
    player_.barrierTimer = player_.barrierHp = 0.0f;
    abilityFx_.dropBarrier(false, false); // and his barrier burns away over him
    player_.regen = {};
    abortFinisher("he died");
    player_.toll = {};
    player_.tollPrompt = -1;
    sounds_.play(Sfx::PlayerDeath);
    playerAnim_.trigger(PlayerAction::Death);
    beginDeath();
    screen_ = AppScreen::Death;
    gameplayActive_ = false;
    input().setRelativeMouse(false);
    projectiles_.clear();
    NU_GAME_INFO("Player died");
}

void GameApp::onEscapePressed() {
    if (skillTreeOpen_) {
        playUiBack();
        closeSkillTree();
        return;
    }
    if (screen_ == AppScreen::MapEditor) {
        leaveMapEditor(true);
        return;
    }
    if (screen_ == AppScreen::Settings) {
        if (capturingAction_ >= 0) { // Esc cancels a rebind, it does not close Settings
            cancelControlCapture();
            return;
        }
        closeSettings();
        return;
    }
    if (screen_ == AppScreen::Playing) {
        pauseGame();
        return;
    }
    if (screen_ == AppScreen::Intro) {
        finishIntro();
        return;
    }
    if (screen_ == AppScreen::Cutscene) {
        skipCutscene();
        return;
    }
    if (screen_ == AppScreen::Paused) {
        playUiBack();
        resumeGame();
        return;
    }
    if (screen_ == AppScreen::Death) {
        if (!deathMenuUp()) {
            skipDeath();
            return;
        }
        enterMainMenu();
        return;
    }
    requestQuit();
}

void GameApp::updateNextLevelTrigger() {
    if (inComb()) {
        updateDrop();
        return;
    }
    if (character().position().y < -6.0f) {
        // Safety net: never strand the player under the island.
        character().setPosition(spawnPosition());
    }
    // The marker, or anywhere past it on the path: hugging the side must not miss the exit.
    const nu::Vec3 at = character().position();
    const IslandShape& island = arena_.island;
    const bool pastMarker = at.z <= arenaMap_.nextLevelPoint.z && at.z < island.wallZ &&
                            std::abs(at.x) <= island.pathMax.x + 1.0f;
    if (fallTime_ < 0.0f && exitOpen() && (pastMarker || flatDistance(at, arenaMap_.nextLevelPoint) <= kNextLevelRadius)) {
        NU_GAME_INFO("Reached the ink fall");
        fallTime_ = 0.0f;
    }
}

void GameApp::updateCameraCollision(float dt) {
    if (camera().mode() != nu::CameraMode::ThirdPerson) {
        return;
    }
    cameraRise_.step(character().position().y, dt);
    camera().setTarget(character().position() + nu::Vec3{0.0f, cameraRise_.lag(), 0.0f});
    // Cast from the orbit pivot back to where the camera wants to be; stop short of a hit.
    constexpr float kClearance = 0.35f;
    const float wanted = camera().distance();
    const auto clearBehind = [&](const nu::Camera& cam) {
        const auto hit = physics().raycast(cam.pivot(), -cam.forward(), wanted + kClearance, blocksCamera);
        return hit ? std::max(0.6f, hit->distance - kClearance) : 1.0e6f;
    };
    const float free = clearBehind(camera());
    float coming = 1.0e6f;
    // And from where he and the view are heading, to come in before a column is in the way.
    constexpr int kLooks = 10;
    constexpr float kMaxTurn = 360.0f;
    const float turned = std::remainder(camera().yaw - cameraYaw_, 360.0f) / dt;
    cameraTurn_ += (std::clamp(turned, -kMaxTurn, kMaxTurn) - cameraTurn_) * 0.35f;
    cameraYaw_ = camera().yaw;
    const nu::Vec3 at = character().position();
    const nu::Vec3 moved = jumped(heldPlayerPos_, at) ? nu::Vec3{0.0f} : (at - heldPlayerPos_) / dt;
    const nu::Vec3 speed{moved.x, 0.0f, moved.z};
    for (int i = 1; i <= kLooks; ++i) {
        const float t = CameraReach::kLookAhead * static_cast<float>(i) / kLooks;
        const float way = glm::length(speed) * t;
        if (way > 0.01f && physics().raycast(camera().pivot(), glm::normalize(speed), way, blocksCamera)) {
            break; // he will not get there
        }
        nu::Camera ahead = camera();
        ahead.yaw += cameraTurn_ * t;
        ahead.setTarget(at + speed * t + nu::Vec3{0.0f, cameraRise_.lag(), 0.0f});
        coming = std::min(coming, CameraReach::early(clearBehind(ahead), wanted, t));
    }
    cameraReach_.step(free, wanted, dt, coming);
    camera().setMaxDistance(cameraReach_.reach());
    camera().update();
}

void GameApp::holdTick() {
    heldPlayerPos_ = character().position();
    cameraReach_.hold();
    cameraRise_.hold();
    cameraFeel_.hold();
    worldMoved_ = false;
    playerAnim_.holdPose();
    enemyAnim_.holdPoses();
    bodyFire_.hold();
}

nu::Vec3 GameApp::playerRenderPosition() {
    const nu::Vec3 now = character().position();
    return jumped(heldPlayerPos_, now) ? now : glm::mix(heldPlayerPos_, now, renderAlpha_);
}

nu::Vec3 GameApp::cameraTarget() {
    return playerRenderPosition() + nu::Vec3{0.0f, cameraRise_.lag(renderAlpha_), 0.0f};
}

void GameApp::beginInterpolatedView(float alpha) {
    renderAlpha_ = alpha;
    renderBack_ = worldMoved_ ? (1.0f - alpha) * nu::kFixedDt : 0.0f;
    playerAnim_.setRenderAlpha(alpha);
    enemyAnim_.setRenderAlpha(alpha);
    const bool followsPlayer = screen_ == AppScreen::Playing || screen_ == AppScreen::Paused || screen_ == AppScreen::Death ||
                               screen_ == AppScreen::Cutscene || (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::Paused) ||
                               (screen_ == AppScreen::Intro && devOrbit_.size() >= 3); // --orbit works there too
    if (!followsPlayer || camera().mode() != nu::CameraMode::ThirdPerson) {
        return; // the other cameras already move every frame
    }
    camera().setTarget(cameraTarget());
    if (devView_.size() >= 5) {
        camera().setMode(nu::CameraMode::Free);
        camera().setPosition({devView_[0], devView_[1], devView_[2]});
        camera().yaw = devView_[3];
        camera().pitch = devView_[4];
        camera().update();
        return;
    }
    if (devOrbit_.size() >= 3) {
        camera().setPivot(devOrbit_.size() >= 4 ? devOrbit_[3] : 0.3f, 0.0f, 0.0f);
        camera().yaw += devOrbit_[0];
        camera().pitch = devOrbit_[1];
        camera().setDistance(devOrbit_[2]);
        camera().setMaxDistance(1.0e6f);
        camera().update();
        return;
    }
    if (screen_ == AppScreen::Cutscene) {
        applyCutsceneView(renderBack_);
        return;
    }
    // What nothing announced (a jump in one tick) is taken at once, never through a wall.
    const float now = std::min(cameraReach_.reach(), camera().distance());
    const float before = std::min(cameraReach_.held(), camera().distance());
    camera().setMaxDistance(now < before - 0.5f ? now : glm::mix(before, now, alpha));
    applyFinisherView(alpha);
    applyTollView(alpha);
    if (screen_ == AppScreen::Death) {
        applyDeathView(alpha);
    }
    applyCameraFeel(alpha);
    camera().update();
}

void GameApp::onFixedUpdate(float dt) {
    holdTick();
    // Falling pieces stand still with the rest of the world: in a pause, and while a hit lands.
    physics().setDebrisMoving(screen_ == AppScreen::Cutscene || screen_ == AppScreen::Death || (isSimulating() && hitstopTimer_ <= 0.0f));
    updateHitFeel(dt);
    updateFinisherView(dt);
    updateTollView(dt);

    if (testEnemy_ && (screen_ == AppScreen::Playing || screen_ == AppScreen::Death)) {
        const bool next = input().consumeKeyPressed(nu::Key::F6);
        if (next || input().consumeKeyPressed(nu::Key::F5)) {
            if (next) {
                nextTestEnemy();
            }
            startPlay();
            holdTick();
            return;
        }
    }
    if (input().consumeKeyPressed(nu::Key::F11)) {
        settings_.fullscreen = !settings_.fullscreen;
        window().setFullscreen(settings_.fullscreen);
        saveSettings(settings_);
    }
    if (screen_ == AppScreen::Playing && consumeActionPressed(Action::SkillTree)) {
        toggleSkillTree();
    }

    if (screen_ == AppScreen::MapEditor) {
        gameplayActive_ = true;
        freeCameraMode_ = true;
        Application::onFixedUpdate(dt);
        updateMapEditor(dt);
        return;
    }

    if (screen_ == AppScreen::Cutscene) {
        gameplayActive_ = false;
        Application::onFixedUpdate(dt);
        updateCutscene(dt);
        updateXpTrails(dt); // what is still under way gets to him
        return;
    }

    if (!isSimulating()) {
        gameplayActive_ = false;
        Application::onFixedUpdate(dt);
        if (screen_ == AppScreen::Intro) {
            character().update(dt, nu::Vec3{0.0f}, false); // settle onto the shore (no input)
            pollIntroSkip();
        }
        if (skillTreeOpen_ || screen_ == AppScreen::MainMenu) {
            runDevAbilityPlan(dt); // scripted clicks on it, and what comes after a run
        }
        if (screen_ == AppScreen::Intro) {
            updatePlayerAnimation(dt); // the wake-up
        }
        if (screen_ == AppScreen::Death) {
            updateDeath(dt);
        }
        return;
    }

    gameplayActive_ = true;
    updateDash(dt);
    driveFinisher();
    driveTollBreak();
    updateKnockdown(dt);
    updateBonds(dt);
    updatePlayerMoveSpeed();

    if (hitstopTimer_ > 0.0f) {
        Application::onFixedUpdate(dt);
        updateCameraCollision(dt);
        if (!player_.finisher.active() && !player_.toll.working()) {
            updatePlayerAnimation(dt, true); // he and the camera move on: only the world he struck stands still
        }
        return;
    }

    Application::onFixedUpdate(dt);
    updatePlayerFooting(dt);
    updateCameraCollision(dt);
    updateCombat(dt);
    updateFinisher(dt);
    updateTollBreak(dt);
    updateFootsteps();
    updateEnemyAi(dt);
    updateSwarm(dt);
    updateEncounter(dt);
    updateProjectiles(dt);
    updateSnares(dt);
    updateLavaWaves(dt);
    updateZonesAndBurns(dt);
    updateCurses(dt);
    updateVfx(dt);
    updateBreakables(dt);
    updateDamageNumbers(dt);
    updateNextLevelTrigger();
    updateFall(dt);
    if (screen_ != AppScreen::Playing) {
        return; // he woke in Arena II, or there is none
    }
    updatePlayerAnimation(dt);
    enemyAnim_.update(dt, enemies_, tuning_);
    updateDenChains(dt);
    updateBridgeChains(dt);
    pinFinisherTarget();
    droolSludge(dt);
    worldMoved_ = true;
}

void GameApp::onVariableUpdate(float dt) {
    Application::onVariableUpdate(dt);
    hotReload_.poll();
    menuTime_ += dt;
    runOver_ += runOver_ >= 0.0f ? dt : 0.0f;
    screenTime_ += dt;
    screenFade_ = std::max(0.0f, screenFade_ - dt / 0.35f);
    if (screen_ == AppScreen::Death) {
        advanceDeathScreen(dt);
    }
    hitMarker_ = std::max(0.0f, hitMarker_ - dt * 5.0f);
    if (isSimulating()) {
        levelToastTimer_ = std::max(0.0f, levelToastTimer_ - dt);
    }
    updateMenuCamera(dt);
    updateIntro(dt);
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        if (arenaMap_.objects[i].kind == MapObjectKind::Brazier) {
            if (const PropPose pose = propPose(i); pose.stage != PropStage::Broken) {
                motes_.emitEmbers(brazierFirePosition(pose.at), 6.0f, dt);
            }
        }
    }
    if (inComb()) {
        comb_.update(dt, character().position());
    } else {
        motes_.update(dt, camera().position());
    }
    updateAudio(dt);
}

} // namespace nine
