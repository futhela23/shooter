#pragma once

#include "mesh_gen.hpp"

#include <filament/Camera.h>
#include <filament/Engine.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/View.h>
#include <math/mat4.h>
#include <math/vec3.h>
#include <utils/Entity.h>

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace shooter {

struct InputState {
    bool forward = false;
    bool backward = false;
    bool left = false;
    bool right = false;
    bool jump = false;
    bool fire = false;
    float mouseDeltaX = 0.0f;
    float mouseDeltaY = 0.0f;
};

struct AABB {
    filament::math::float3 min;
    filament::math::float3 max;
};

struct Projectile {
    utils::Entity entity;
    filament::math::float3 pos{0.0f};
    filament::math::float3 vel{0.0f};
    float life = 0.0f;
    bool active = false;
};

struct Enemy {
    utils::Entity entity;
    filament::math::float3 pos{0.0f};
    filament::math::float3 vel{0.0f};
    float hp = 100.0f;
    float hitFlash = 0.0f;
    float bobPhase = 0.0f;
    bool active = false;
};

struct Particle {
    utils::Entity entity;
    filament::math::float3 pos{0.0f};
    filament::math::float3 vel{0.0f};
    float life = 0.0f;
    bool active = false;
};

class Game {
public:
    static constexpr double TARGET_FPS = 90.0;
    static constexpr float FIXED_DT = static_cast<float>(1.0 / TARGET_FPS);

    Game(filament::Engine& engine, uint32_t width, uint32_t height);
    ~Game();

    void resize(uint32_t width, uint32_t height);
    void step(const InputState& input, float dt);
    void render(filament::Renderer& renderer);

    int score() const { return score_; }
    int wave() const { return wave_; }
    int playerHp() const { return playerHp_; }
    bool isGameOver() const { return playerHp_ <= 0; }
    void reset();

private:
    void buildArena();
    void initPools();
    void spawnWave(int count);
    void fireProjectile();
    void spawnExplosion(const filament::math::float3& pos, int count);
    void setEntityTransform(utils::Entity e, const filament::math::mat4f& m);
    void hideEntity(utils::Entity e);
    bool collidesWithObstacles(const filament::math::float3& pos, float radius) const;

    filament::Engine& engine_;
    filament::Scene* scene_ = nullptr;
    filament::View* view_ = nullptr;
    filament::Camera* camera_ = nullptr;
    utils::Entity cameraEntity_;
    utils::Entity sunEntity_;
    utils::Entity muzzleLightEntity_;
    utils::Entity weaponEntity_;
    filament::Skybox* skybox_ = nullptr;

    MeshData cubeMesh_;
    filament::Material* baseMaterial_ = nullptr;
    filament::MaterialInstance* floorMat_ = nullptr;
    filament::MaterialInstance* wallMat_ = nullptr;
    filament::MaterialInstance* pillarMat_ = nullptr;
    filament::MaterialInstance* weaponMat_ = nullptr;
    filament::MaterialInstance* boltMat_ = nullptr;
    filament::MaterialInstance* enemyMat_ = nullptr;
    filament::MaterialInstance* enemyFlashMat_ = nullptr;
    filament::MaterialInstance* particleMat_ = nullptr;

    std::vector<utils::Entity> staticEntities_;
    std::vector<AABB> obstacles_;

    static constexpr size_t MAX_PROJECTILES = 64;
    static constexpr size_t MAX_ENEMIES = 32;
    static constexpr size_t MAX_PARTICLES = 128;

    std::array<Projectile, MAX_PROJECTILES> projectiles_{};
    std::array<Enemy, MAX_ENEMIES> enemies_{};
    std::array<Particle, MAX_PARTICLES> particles_{};

    // Player state
    filament::math::float3 playerPos_{0.0f, 1.7f, 12.0f};
    float playerVelY_ = 0.0f;
    bool grounded_ = true;
    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
    float fireCooldown_ = 0.0f;
    float muzzleFlashTimer_ = 0.0f;
    float recoilOffset_ = 0.0f;

    int score_ = 0;
    int wave_ = 1;
    int playerHp_ = 100;
    float damageCooldown_ = 0.0f;
    std::mt19937 rng_{42};
};

} // namespace shooter
