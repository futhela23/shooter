#include "game.hpp"

#include <filament/Color.h>
#include <filament/RenderableManager.h>
#include <filament/TransformManager.h>
#include <filament/Viewport.h>
#include <utils/EntityManager.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

using namespace filament;
using namespace filament::math;

namespace shooter {

namespace {

std::vector<uint8_t> readBinaryFile(const char* path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error(std::string("Failed to open material file: ") + path);
    }
    const auto size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> buffer(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) {
        throw std::runtime_error(std::string("Failed to read material file: ") + path);
    }
    return buffer;
}

mat4f composeTRS(const float3& t, const float3& eulerYXZ, const float3& s) {
    mat4f rotY = mat4f::rotation(eulerYXZ.y, float3{0.0f, 1.0f, 0.0f});
    mat4f rotX = mat4f::rotation(eulerYXZ.x, float3{1.0f, 0.0f, 0.0f});
    mat4f rotZ = mat4f::rotation(eulerYXZ.z, float3{0.0f, 0.0f, 1.0f});
    return mat4f::translation(t) * rotY * rotX * rotZ * mat4f::scaling(s);
}

} // namespace

Game::Game(Engine& engine, uint32_t width, uint32_t height) : engine_(engine) {
    scene_ = engine_.createScene();
    view_ = engine_.createView();

    cameraEntity_ = utils::EntityManager::get().create();
    camera_ = engine_.createCamera(cameraEntity_);

    view_->setScene(scene_);
    view_->setCamera(camera_);
    view_->setPostProcessingEnabled(true);
    view_->setAntiAliasing(View::AntiAliasing::FXAA);
    view_->setShadowingEnabled(true);
    resize(width, height);

    skybox_ = Skybox::Builder().color({0.03f, 0.05f, 0.09f, 1.0f}).build(engine_);
    scene_->setSkybox(skybox_);

    // Directional sun light
    sunEntity_ = utils::EntityManager::get().create();
    LightManager::Builder(LightManager::Type::DIRECTIONAL)
        .color(Color::toLinear<ACCURATE>(sRGBColor{0.95f, 0.96f, 1.0f}))
        .intensity(95000.0f)
        .direction({0.45f, -1.0f, -0.35f})
        .castShadows(true)
        .build(engine_, sunEntity_);
    scene_->addEntity(sunEntity_);

    // Muzzle flash point light (toggled on fire)
    muzzleLightEntity_ = utils::EntityManager::get().create();
    LightManager::Builder(LightManager::Type::POINT)
        .color(Color::toLinear<ACCURATE>(sRGBColor{0.25f, 0.85f, 1.0f}))
        .intensity(0.0f)
        .falloff(12.0f)
        .position({0.0f, 0.0f, 0.0f})
        .build(engine_, muzzleLightEntity_);
    scene_->addEntity(muzzleLightEntity_);

    // Load compiled PBR material
    auto matBytes = readBinaryFile(LIT_MATERIAL_PATH);
    baseMaterial_ = Material::Builder()
        .package(matBytes.data(), matBytes.size())
        .build(engine_);

    auto makeMat = [&](float4 base, float metallic, float roughness, float4 emissive) {
        MaterialInstance* mi = baseMaterial_->createInstance();
        mi->setParameter("baseColor", base);
        mi->setParameter("metallic", metallic);
        mi->setParameter("roughness", roughness);
        mi->setParameter("emissive", emissive);
        return mi;
    };

    floorMat_      = makeMat({0.10f, 0.12f, 0.16f, 1.0f}, 0.2f, 0.65f, {0.0f, 0.0f, 0.0f, 0.0f});
    wallMat_       = makeMat({0.16f, 0.19f, 0.25f, 1.0f}, 0.3f, 0.55f, {0.0f, 0.0f, 0.0f, 0.0f});
    pillarMat_     = makeMat({0.22f, 0.26f, 0.34f, 1.0f}, 0.6f, 0.35f, {0.0f, 0.02f, 0.04f, 0.0f});
    weaponMat_     = makeMat({0.12f, 0.14f, 0.18f, 1.0f}, 0.85f, 0.25f, {0.0f, 0.15f, 0.25f, 0.0f});
    boltMat_       = makeMat({0.20f, 0.90f, 1.00f, 1.0f}, 0.0f, 0.20f, {0.20f, 0.90f, 1.00f, 6.0f});
    enemyMat_      = makeMat({0.95f, 0.18f, 0.22f, 1.0f}, 0.4f, 0.30f, {0.85f, 0.10f, 0.15f, 2.2f});
    enemyFlashMat_ = makeMat({1.00f, 0.95f, 0.80f, 1.0f}, 0.0f, 0.20f, {1.00f, 0.95f, 0.80f, 8.0f});
    particleMat_   = makeMat({1.00f, 0.55f, 0.15f, 1.0f}, 0.0f, 0.30f, {1.00f, 0.50f, 0.10f, 5.0f});

    cubeMesh_ = createUnitCube(engine_);

    buildArena();
    initPools();
    spawnWave(4);
}

Game::~Game() {
    auto destroyEntity = [&](utils::Entity e) {
        scene_->remove(e);
        engine_.destroy(e);
        utils::EntityManager::get().destroy(e);
    };

    for (auto e : staticEntities_) destroyEntity(e);
    for (auto& p : projectiles_) destroyEntity(p.entity);
    for (auto& en : enemies_) destroyEntity(en.entity);
    for (auto& pt : particles_) destroyEntity(pt.entity);

    destroyEntity(weaponEntity_);
    destroyEntity(muzzleLightEntity_);
    destroyEntity(sunEntity_);

    engine_.destroyCameraComponent(cameraEntity_);
    utils::EntityManager::get().destroy(cameraEntity_);

    engine_.destroy(floorMat_);
    engine_.destroy(wallMat_);
    engine_.destroy(pillarMat_);
    engine_.destroy(weaponMat_);
    engine_.destroy(boltMat_);
    engine_.destroy(enemyMat_);
    engine_.destroy(enemyFlashMat_);
    engine_.destroy(particleMat_);
    engine_.destroy(baseMaterial_);
    cubeMesh_.destroy(engine_);

    engine_.destroy(skybox_);
    engine_.destroy(view_);
    engine_.destroy(scene_);
}

void Game::resize(uint32_t width, uint32_t height) {
    view_->setViewport({0, 0, width, height});
    const double aspect = static_cast<double>(width) / std::max(1u, height);
    camera_->setProjection(75.0, aspect, 0.1, 200.0, Camera::Fov::VERTICAL);
}

void Game::buildArena() {
    auto spawnBox = [&](const float3& pos, const float3& scale, MaterialInstance* mat, bool collider) {
        utils::Entity e = utils::EntityManager::get().create();
        RenderableManager::Builder(1)
            .boundingBox({{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}})
            .material(0, mat)
            .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                      cubeMesh_.vertexBuffer, cubeMesh_.indexBuffer, 0, cubeMesh_.indexCount)
            .castShadows(true)
            .receiveShadows(true)
            .build(engine_, e);
        setEntityTransform(e, composeTRS(pos, {0.0f, 0.0f, 0.0f}, scale));
        scene_->addEntity(e);
        staticEntities_.push_back(e);

        if (collider) {
            obstacles_.push_back({pos - scale * 0.5f, pos + scale * 0.5f});
        }
    };

    // Floor (40m x 40m)
    spawnBox({0.0f, -0.5f, 0.0f}, {40.0f, 1.0f, 40.0f}, floorMat_, false);

    // Arena perimeter walls
    spawnBox({0.0f, 2.5f, -20.0f}, {40.0f, 5.0f, 1.0f}, wallMat_, true);
    spawnBox({0.0f, 2.5f,  20.0f}, {40.0f, 5.0f, 1.0f}, wallMat_, true);
    spawnBox({-20.0f, 2.5f, 0.0f}, {1.0f, 5.0f, 40.0f}, wallMat_, true);
    spawnBox({ 20.0f, 2.5f, 0.0f}, {1.0f, 5.0f, 40.0f}, wallMat_, true);

    // Tactical cover pillars
    const float3 pillars[] = {
        {-8.0f, 1.75f, -6.0f},
        { 8.0f, 1.75f, -6.0f},
        {-8.0f, 1.75f,  6.0f},
        { 8.0f, 1.75f,  6.0f},
        { 0.0f, 1.25f,  0.0f},
    };
    for (const auto& p : pillars) {
        spawnBox(p, {2.4f, p.y * 2.0f, 2.4f}, pillarMat_, true);
    }

    // First-person weapon viewmodel
    weaponEntity_ = utils::EntityManager::get().create();
    RenderableManager::Builder(1)
        .boundingBox({{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}})
        .material(0, weaponMat_)
        .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                  cubeMesh_.vertexBuffer, cubeMesh_.indexBuffer, 0, cubeMesh_.indexCount)
        .castShadows(false)
        .receiveShadows(false)
        .build(engine_, weaponEntity_);
    scene_->addEntity(weaponEntity_);
}

void Game::initPools() {
    auto createPooledCube = [&](MaterialInstance* mat, bool shadows) {
        utils::Entity e = utils::EntityManager::get().create();
        RenderableManager::Builder(1)
            .boundingBox({{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}})
            .material(0, mat)
            .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                      cubeMesh_.vertexBuffer, cubeMesh_.indexBuffer, 0, cubeMesh_.indexCount)
            .castShadows(shadows)
            .receiveShadows(shadows)
            .build(engine_, e);
        hideEntity(e);
        scene_->addEntity(e);
        return e;
    };

    for (auto& p : projectiles_) p.entity = createPooledCube(boltMat_, false);
    for (auto& en : enemies_)    en.entity = createPooledCube(enemyMat_, true);
    for (auto& pt : particles_)  pt.entity = createPooledCube(particleMat_, false);
}

void Game::reset() {
    playerPos_ = {0.0f, 1.7f, 12.0f};
    playerVelY_ = 0.0f;
    grounded_ = true;
    yaw_ = 0.0f;
    pitch_ = 0.0f;
    score_ = 0;
    wave_ = 1;
    playerHp_ = 100;
    damageCooldown_ = 0.0f;

    for (auto& p : projectiles_) { p.active = false; hideEntity(p.entity); }
    for (auto& en : enemies_)    { en.active = false; hideEntity(en.entity); }
    for (auto& pt : particles_)  { pt.active = false; hideEntity(pt.entity); }

    spawnWave(4);
}

void Game::spawnWave(int count) {
    std::uniform_real_distribution<float> angleDist(0.0f, 6.283185f);
    std::uniform_real_distribution<float> radiusDist(11.0f, 17.5f);
    int spawned = 0;
    for (auto& en : enemies_) {
        if (!en.active && spawned < count) {
            float a = angleDist(rng_);
            float r = radiusDist(rng_);
            en.pos = {std::cos(a) * r, 1.6f, std::sin(a) * r};
            en.vel = {0.0f, 0.0f, 0.0f};
            en.hp = 60.0f + static_cast<float>(wave_ - 1) * 15.0f;
            en.hitFlash = 0.0f;
            en.bobPhase = a;
            en.active = true;
            ++spawned;
        }
    }
}

void Game::fireProjectile() {
    const float cosP = std::cos(pitch_);
    const float3 forward{
        -std::sin(yaw_) * cosP,
         std::sin(pitch_),
        -std::cos(yaw_) * cosP
    };
    const float3 right{std::cos(yaw_), 0.0f, -std::sin(yaw_)};
    const float3 muzzlePos = playerPos_ + forward * 0.7f + right * 0.22f - float3{0.0f, 0.14f, 0.0f};

    for (auto& p : projectiles_) {
        if (!p.active) {
            p.active = true;
            p.pos = muzzlePos;
            p.vel = forward * 58.0f;
            p.life = 1.6f;
            break;
        }
    }

    recoilOffset_ = 0.12f;
    muzzleFlashTimer_ = 0.05f;
    auto& lm = engine_.getLightManager();
    auto li = lm.getInstance(muzzleLightEntity_);
    lm.setPosition(li, muzzlePos);
    lm.setIntensity(li, 180000.0f);
}

void Game::spawnExplosion(const float3& pos, int count) {
    std::uniform_real_distribution<float> dirDist(-1.0f, 1.0f);
    std::uniform_real_distribution<float> speedDist(4.0f, 11.0f);
    int spawned = 0;
    for (auto& pt : particles_) {
        if (!pt.active && spawned < count) {
            float3 dir = normalize(float3{dirDist(rng_), std::abs(dirDist(rng_)) + 0.2f, dirDist(rng_)});
            pt.pos = pos;
            pt.vel = dir * speedDist(rng_);
            pt.life = 0.45f;
            pt.active = true;
            ++spawned;
        }
    }
}

void Game::setEntityTransform(utils::Entity e, const mat4f& m) {
    auto& tm = engine_.getTransformManager();
    tm.setTransform(tm.getInstance(e), m);
}

void Game::hideEntity(utils::Entity e) {
    setEntityTransform(e, composeTRS({0.0f, -1000.0f, 0.0f}, {0.0f}, {0.001f}));
}

bool Game::collidesWithObstacles(const float3& pos, float radius) const {
    for (const auto& box : obstacles_) {
        float cx = std::clamp(pos.x, box.min.x, box.max.x);
        float cy = std::clamp(pos.y, box.min.y, box.max.y);
        float cz = std::clamp(pos.z, box.min.z, box.max.z);
        float3 d = pos - float3{cx, cy, cz};
        if (dot(d, d) < radius * radius) {
            return true;
        }
    }
    return false;
}

void Game::step(const InputState& input, float dt) {
    if (isGameOver()) {
        return;
    }

    // Mouse look
    const float sensitivity = 0.0022f;
    yaw_ -= input.mouseDeltaX * sensitivity;
    pitch_ = std::clamp(pitch_ - input.mouseDeltaY * sensitivity, -1.45f, 1.45f);

    // Movement
    const float3 flatForward{-std::sin(yaw_), 0.0f, -std::cos(yaw_)};
    const float3 flatRight{std::cos(yaw_), 0.0f, -std::sin(yaw_)};
    float3 move{0.0f};
    if (input.forward)  move += flatForward;
    if (input.backward) move -= flatForward;
    if (input.right)    move += flatRight;
    if (input.left)     move -= flatRight;
    if (dot(move, move) > 0.0001f) {
        move = normalize(move) * 9.5f;
    }

    float3 nextX = playerPos_ + float3{move.x * dt, 0.0f, 0.0f};
    if (!collidesWithObstacles(nextX, 0.55f)) playerPos_.x = nextX.x;
    float3 nextZ = playerPos_ + float3{0.0f, 0.0f, move.z * dt};
    if (!collidesWithObstacles(nextZ, 0.55f)) playerPos_.z = nextZ.z;

    if (input.jump && grounded_) {
        playerVelY_ = 7.2f;
        grounded_ = false;
    }
    playerVelY_ -= 20.0f * dt;
    playerPos_.y += playerVelY_ * dt;
    if (playerPos_.y <= 1.7f) {
        playerPos_.y = 1.7f;
        playerVelY_ = 0.0f;
        grounded_ = true;
    }

    // Firing
    fireCooldown_ = std::max(0.0f, fireCooldown_ - dt);
    if (input.fire && fireCooldown_ <= 0.0f) {
        fireProjectile();
        fireCooldown_ = 0.11f; // ~9 rounds/sec
    }

    if (muzzleFlashTimer_ > 0.0f) {
        muzzleFlashTimer_ -= dt;
        if (muzzleFlashTimer_ <= 0.0f) {
            auto& lm = engine_.getLightManager();
            lm.setIntensity(lm.getInstance(muzzleLightEntity_), 0.0f);
        }
    }
    recoilOffset_ = std::max(0.0f, recoilOffset_ - dt * 0.9f);
    damageCooldown_ = std::max(0.0f, damageCooldown_ - dt);

    // Camera & weapon viewmodel
    const float cosP = std::cos(pitch_);
    const float3 lookDir{-std::sin(yaw_) * cosP, std::sin(pitch_), -std::cos(yaw_) * cosP};
    camera_->lookAt(playerPos_, playerPos_ + lookDir, {0.0f, 1.0f, 0.0f});

    const float3 rightVec{std::cos(yaw_), 0.0f, -std::sin(yaw_)};
    const float3 upVec = cross(rightVec, lookDir);
    const float3 weaponPos = playerPos_ + lookDir * (0.55f - recoilOffset_) + rightVec * 0.24f - upVec * 0.18f;
    setEntityTransform(weaponEntity_, composeTRS(weaponPos, {pitch_, yaw_, 0.0f}, {0.10f, 0.11f, 0.48f}));

    // Update projectiles & hit detection
    for (auto& p : projectiles_) {
        if (!p.active) continue;
        p.pos += p.vel * dt;
        p.life -= dt;

        if (p.life <= 0.0f || collidesWithObstacles(p.pos, 0.12f)) {
            p.active = false;
            hideEntity(p.entity);
            continue;
        }

        for (auto& en : enemies_) {
            if (!en.active) continue;
            float3 d = p.pos - en.pos;
            if (dot(d, d) < 0.75f * 0.75f) {
                en.hp -= 35.0f;
                en.hitFlash = 0.08f;
                p.active = false;
                hideEntity(p.entity);
                spawnExplosion(p.pos, 6);

                if (en.hp <= 0.0f) {
                    en.active = false;
                    hideEntity(en.entity);
                    spawnExplosion(en.pos, 18);
                    score_ += 100;
                }
                break;
            }
        }

        if (p.active) {
            setEntityTransform(p.entity, composeTRS(p.pos, {pitch_, yaw_, 0.0f}, {0.09f, 0.09f, 0.55f}));
        }
    }

    // Update enemies
    int aliveCount = 0;
    auto& rm = engine_.getRenderableManager();
    for (auto& en : enemies_) {
        if (!en.active) continue;
        ++aliveCount;

        en.bobPhase += dt * 4.0f;
        float3 toPlayer = playerPos_ - en.pos;
        toPlayer.y = 0.0f;
        float dist = length(toPlayer);
        if (dist > 0.01f) {
            float speed = 3.2f + static_cast<float>(wave_) * 0.35f;
            float3 stepVec = (toPlayer / dist) * speed * dt;
            float3 nextPos = en.pos + stepVec;
            if (!collidesWithObstacles(nextPos, 0.65f)) {
                en.pos.x = nextPos.x;
                en.pos.z = nextPos.z;
            }
        }
        en.pos.y = 1.55f + std::sin(en.bobPhase) * 0.25f;

        if (dist < 1.35f && damageCooldown_ <= 0.0f) {
            playerHp_ = std::max(0, playerHp_ - 15);
            damageCooldown_ = 0.65f;
        }

        if (en.hitFlash > 0.0f) {
            en.hitFlash -= dt;
            rm.setMaterialInstanceAt(rm.getInstance(en.entity), 0, enemyFlashMat_);
        } else {
            rm.setMaterialInstanceAt(rm.getInstance(en.entity), 0, enemyMat_);
        }

        float yawToPlayer = std::atan2(playerPos_.x - en.pos.x, playerPos_.z - en.pos.z);
        setEntityTransform(en.entity, composeTRS(en.pos, {0.0f, yawToPlayer, en.bobPhase * 0.2f}, {0.95f, 0.95f, 0.95f}));
    }

    if (aliveCount == 0) {
        ++wave_;
        spawnWave(std::min<int>(static_cast<int>(MAX_ENEMIES), 3 + wave_ * 2));
    }

    // Update particles
    for (auto& pt : particles_) {
        if (!pt.active) continue;
        pt.vel.y -= 18.0f * dt;
        pt.pos += pt.vel * dt;
        pt.life -= dt;
        if (pt.life <= 0.0f || pt.pos.y < 0.05f) {
            pt.active = false;
            hideEntity(pt.entity);
        } else {
            float s = std::max(0.04f, pt.life * 0.35f);
            setEntityTransform(pt.entity, composeTRS(pt.pos, {pt.life * 6.0f}, {s, s, s}));
        }
    }
}

void Game::render(Renderer& renderer) {
    renderer.render(view_);
}

} // namespace shooter
