#include "Game/Photo/PhotoFallingPetals.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "Engine/Graphics/Terrain/TerrainHeightField.h"
#include "Engine/Graphics/Vegetation/VegetationInstances.h"
#include "Engine/Scene/Components/VegetationComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"

namespace {
    /// @brief 花びらの最大の数。
    constexpr std::uint32_t kMaxPetals = 2000;
    /// @brief 描く型の番号（この Component の GameObject の VegetationComponent に、最初に足す型）。
    constexpr std::uint32_t kPetalType = 0;
    /// @brief 1 回の更新で進める時間の上限（秒。止まった後に飛ばないように）。
    constexpr float kMaxStep = 0.1f;
    /// @brief 最初の絵までに進めておく時間（秒）と、その刻み（秒）。
    constexpr float kPrewarmSeconds = 14.0f;
    constexpr float kPrewarmStep = 0.1f;
    /// @brief 傾きの最大（ラジアン。約 70 度）。
    constexpr float kMaxTilt = 1.22f;
    /// @brief 地面から浮かせる高さ（m。地面とちらつかないように）。
    constexpr float kGroundOffset = 0.025f;
    /// @brief 出るときと消えるときに大きさを変える秒数。
    constexpr float kScaleInSeconds = 0.4f;
    constexpr float kScaleOutSeconds = 1.0f;
    /// @brief 地面に着いた後、地面の向きへ寝る速さ（1/秒）。
    constexpr float kSettleRate = 10.0f;
} // namespace

void PhotoFallingPetals::Configure(std::shared_ptr<const Engine::TerrainHeightField> field, std::vector<Engine::Vector3> spawnPoints, float spawnRadius) {
    m_field = std::move(field);
    m_spawnPoints = std::move(spawnPoints);
    m_spawnRadius = spawnRadius;
    m_petals.assign(kMaxPetals, Petal{});
    GetGameObject().GetComponent<Engine::VegetationComponent>().SetInstanceCount(kPetalType, kMaxPetals);
}

void PhotoFallingPetals::OnStart() {
    if (m_petals.empty()) {
        return;
    }
    for (float elapsed = 0.0f; elapsed < kPrewarmSeconds; elapsed += kPrewarmStep) {
        Step(kPrewarmStep);
    }
    WriteInstances();
}

void PhotoFallingPetals::Update(float deltaTime) {
    if (m_petals.empty()) {
        return;
    }
    Step(std::min(deltaTime, kMaxStep));
    WriteInstances();
}

void PhotoFallingPetals::Step(float deltaTime) {
    m_time += deltaTime;
    m_spawnBudget += m_emissionRate * deltaTime;
    for (Petal& petal : m_petals) {
        if (!petal.m_isActive) {
            if (m_spawnBudget >= 1.0f) {
                m_spawnBudget -= 1.0f;
                Spawn(petal);
            }
            continue;
        }
        petal.m_age += deltaTime;
        if (petal.m_isResting) {
            petal.m_restTime -= deltaTime;
            petal.m_isActive = petal.m_restTime > 0.0f;
            continue;
        }
        // 揺れ: 左右へ振れながら傾き、板が水平に近いときはゆっくり、立つと速く落ちる
        petal.m_flutter += petal.m_flutterSpeed * deltaTime;
        const float sway = std::sin(petal.m_flutter);
        const float tilt = kMaxTilt * sway;
        const float edgeOn = std::sin(tilt) * std::sin(tilt);
        // 風のむら（ゆっくりした強弱に、花びらごとのずれを足す）
        const float gust = 0.75f + 0.3f * std::sin(m_time * 0.37f) + 0.2f * std::sin(m_time * 1.13f + petal.m_color * 3.0f);
        petal.m_position += petal.m_swayDirection * (petal.m_swaySpeed * std::cos(petal.m_flutter) * deltaTime);
        petal.m_position += m_wind * (gust * deltaTime);
        petal.m_position.y -= petal.m_fallSpeed * (0.7f + 0.7f * edgeOn) * deltaTime;
        petal.m_yaw += petal.m_spin * deltaTime;
        petal.m_up = petal.m_swayDirection * std::sin(tilt) + Engine::Vector3(0.0f, std::cos(tilt), 0.0f);

        float ground = 0.0f;
        Engine::Vector3 normal = Engine::Vector3::Up();
        if (!TryGetGround(petal.m_position.x, petal.m_position.z, ground, normal)) {
            petal.m_isActive = false; // 地形の外へ流れた
            continue;
        }
        if (petal.m_position.y <= ground + kGroundOffset) {
            petal.m_position.y = ground + kGroundOffset;
            petal.m_isResting = true;
            petal.m_restTime = std::uniform_real_distribution<float>(2.5f, 6.0f)(m_random);
            petal.m_swayDirection = normal; // 寝るときは、地面の法線へ向ける（下の WriteInstances が使う）
        }
    }
    m_spawnBudget = std::min(m_spawnBudget, 1.0f);

    // 着いた花びらを、地面の向きへなめらかに寝かせる
    const float settle = std::min(1.0f, kSettleRate * deltaTime);
    for (Petal& petal : m_petals) {
        if (petal.m_isActive && petal.m_isResting) {
            petal.m_up = (petal.m_up + (petal.m_swayDirection - petal.m_up) * settle).Normalized();
        }
    }
}

void PhotoFallingPetals::Spawn(Petal& petal) {
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const float turn = Engine::Math::kPi * 2.0f;
    const auto pointIndex = static_cast<std::size_t>(unit(m_random) * static_cast<float>(m_spawnPoints.size())) % m_spawnPoints.size();

    // 球の中の点（半径は 3 乗根で一様にする）
    const float azimuth = unit(m_random) * turn;
    const float cosPolar = unit(m_random) * 2.0f - 1.0f;
    const float sinPolar = std::sqrt(std::max(0.0f, 1.0f - cosPolar * cosPolar));
    const float radius = m_spawnRadius * std::cbrt(unit(m_random));

    const float swayAngle = unit(m_random) * turn;
    petal = Petal{};
    petal.m_position = m_spawnPoints[pointIndex] + Engine::Vector3(std::cos(azimuth) * sinPolar, cosPolar, std::sin(azimuth) * sinPolar) * radius;
    petal.m_swayDirection = Engine::Vector3(std::cos(swayAngle), 0.0f, std::sin(swayAngle));
    petal.m_yaw = unit(m_random) * turn;
    petal.m_spin = (unit(m_random) * 2.0f - 1.0f) * 2.2f;
    petal.m_flutter = unit(m_random) * turn;
    petal.m_flutterSpeed = 1.8f + unit(m_random) * 2.2f;
    petal.m_swaySpeed = 0.18f + unit(m_random) * 0.3f;
    petal.m_fallSpeed = 0.45f + unit(m_random) * 0.4f;
    petal.m_scale = 0.08f + unit(m_random) * 0.04f;
    petal.m_color = unit(m_random) * 2.0f - 1.0f;
    petal.m_isActive = true;
}

bool PhotoFallingPetals::TryGetGround(float x, float z, float& outHeight, Engine::Vector3& outNormal) const {
    if (m_field == nullptr) {
        outHeight = 0.0f;
        outNormal = Engine::Vector3::Up();
        return true;
    }
    const std::optional<float> height = m_field->TryGetHeight(x, z);
    const std::optional<Engine::Vector3> normal = m_field->TryGetNormal(x, z);
    if (!height || !normal) {
        return false;
    }
    outHeight = *height;
    outNormal = *normal;
    return true;
}

void PhotoFallingPetals::WriteInstances() {
    std::vector<Engine::VegetationInstance> instances(m_petals.size());
    for (std::size_t i = 0; i < m_petals.size(); ++i) {
        const Petal& petal = m_petals[i];
        Engine::VegetationInstance& instance = instances[i];
        instance.m_scale = 0.0f; // 使っていない花びらは描かない
        if (!petal.m_isActive) {
            continue;
        }
        const float grow = std::min(1.0f, petal.m_age / kScaleInSeconds);
        const float shrink = petal.m_isResting ? std::min(1.0f, petal.m_restTime / kScaleOutSeconds) : 1.0f;
        instance.m_position = petal.m_position;
        instance.m_yaw = petal.m_yaw;
        instance.m_scale = petal.m_scale * grow * shrink;
        instance.m_burnAndTilt = Engine::PackVegetationInstanceBurnAndTilt({ 0.0f, petal.m_up });
        instance.m_packed = Engine::PackVegetationInstanceExtras({ 0, petal.m_color, 0.0f, 0 });
    }
    GetGameObject().GetComponent<Engine::VegetationComponent>().WriteInstances(kPetalType, 0, instances);
}
