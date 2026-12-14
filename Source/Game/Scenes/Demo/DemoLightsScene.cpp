#include "Game/Scenes/Demo/DemoLightsScene.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Components/ManyLightsSample.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 広間の床の半分の幅と、天井の高さ（m）。
    constexpr float kHallHalf = 18.0f;
    constexpr float kHallHeight = 8.0f;
    /// @brief 柱の並び（1 辺の数と間隔（m））と太さ（直径 m）。
    constexpr std::size_t kColumnSide = 6;
    constexpr float kColumnSpacing = 5.6f;
    constexpr float kColumnDiameter = 0.8f;
    /// @brief 光を置く箱（床の近くに多く置く。ManyLightsSample の決まり）と、光 1 個の届く範囲（m）と強さ。
    const Engine::Vector3 kLightAreaMin(-17.0f, 0.12f, -17.0f);
    const Engine::Vector3 kLightAreaMax(17.0f, 3.2f, 17.0f);
    constexpr float kLightRange = 0.9f;
    constexpr float kLightIntensity = 1.0f;
    /// @brief キー 1 の光の数（0 は ManyLightsSample の物を止める）。
    constexpr std::array<std::uint32_t, 4> kLightCounts = { 0, 256, 1024, ManyLightsSample::kMaxLightCount };
    /// @brief 広間の明かり（月明かりほどの弱い平行光源と、暗い環境光。光の数 0 でも形が分かる程度）。
    constexpr float kMoonIntensity = 0.06f;
    const Engine::Vector3 kAmbientColor(0.012f, 0.013f, 0.018f);
} // namespace

DemoLightsScene::DemoLightsScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Lights, context, L"たくさんの光（光のクラスター）", L"1: 光の数（0 → 256 → 1,024 → 4,096）、2: 光を回す ⇄ 止める") {}

void DemoLightsScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& moon = CreateSun(Engine::Vector3(0.3f, -1.0f, 0.2f), kMoonIntensity);
    moon.SetAmbientColor(kAmbientColor);

    // 床（暗く、少しつやがある。光の照り返しが点で映る）、壁、天井、柱
    CreateMeshObject("Floor", meshes.m_plane, MakePbr(Engine::Vector4(0.10f, 0.10f, 0.11f, 1.0f), 0.0f, 0.28f), Engine::Vector3::Zero(),
        Engine::Vector3(kHallHalf * 2.0f, 1.0f, kHallHalf * 2.0f));
    const auto wallMaterial = MakePbr(Engine::Vector4(0.42f, 0.40f, 0.37f, 1.0f), 0.0f, 0.85f);
    // 壁と天井は薄い箱（平面は片面で、外から見えない向きでは空が透ける）
    constexpr float kWallThickness = 0.3f;
    CreateMeshObject("Ceiling", meshes.m_cube, wallMaterial, Engine::Vector3(0.0f, kHallHeight + kWallThickness * 0.5f, 0.0f),
        Engine::Vector3(kHallHalf * 2.0f + kWallThickness * 2.0f, kWallThickness, kHallHalf * 2.0f + kWallThickness * 2.0f));
    for (int side = 0; side < 4; ++side) {
        const bool isX = side % 2 == 1;
        const float sign = side < 2 ? 1.0f : -1.0f;
        const float offset = sign * (kHallHalf + kWallThickness * 0.5f);
        const Engine::Vector3 position = isX ? Engine::Vector3(offset, kHallHeight * 0.5f, 0.0f) : Engine::Vector3(0.0f, kHallHeight * 0.5f, offset);
        const Engine::Vector3 scale = isX ? Engine::Vector3(kWallThickness, kHallHeight, kHallHalf * 2.0f) : Engine::Vector3(kHallHalf * 2.0f, kHallHeight, kWallThickness);
        CreateMeshObject(std::format("Wall{}", side), meshes.m_cube, wallMaterial, position, scale);
    }
    const auto columnMaterial = MakePbr(Engine::Vector4(0.62f, 0.60f, 0.56f, 1.0f), 0.0f, 0.55f);
    const float columnHalf = (static_cast<float>(kColumnSide) - 1.0f) * 0.5f;
    for (std::size_t z = 0; z < kColumnSide; ++z) {
        for (std::size_t x = 0; x < kColumnSide; ++x) {
            const Engine::Vector3 position((static_cast<float>(x) - columnHalf) * kColumnSpacing, kHallHeight * 0.5f, (static_cast<float>(z) - columnHalf) * kColumnSpacing);
            CreateMeshObject(std::format("Column{}_{}", x, z), meshes.m_cylinder, columnMaterial, position, Engine::Vector3(kColumnDiameter, kHallHeight, kColumnDiameter));
        }
    }

    // 光（ManyLightsSample が子の GameObject として作る）
    Engine::GameObject& lights = CreateObject("ManyLights");
    ManyLightsSample& sample = lights.AddComponent<ManyLightsSample>(kLightAreaMin, kLightAreaMax, kLightCounts[m_countIndex]);
    sample.SetLightRange(kLightRange);
    sample.SetLightIntensity(kLightIntensity);
    m_lights = lights.GetHandle();

    // カメラの置き場所: 1 は低く広間を見渡す、2 は柱の間を床すれすれ、3 は高い所から見下ろす
    SetCameraPoses({
        { Engine::Vector3(-14.0f, 2.4f, -15.0f), Engine::Vector3(4.0f, 0.6f, 6.0f), 60.0f },
        { Engine::Vector3(-1.4f, 0.5f, -12.0f), Engine::Vector3(-1.4f, 0.4f, 8.0f), 55.0f },
        { Engine::Vector3(12.0f, 7.2f, -14.0f), Engine::Vector3(-2.0f, 0.0f, 3.0f), 60.0f },
    });
    ApplyState();
}

void DemoLightsScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_countIndex = (m_countIndex + 1) % kLightCounts.size();
        break;
    case 1:
        m_isMoving = !m_isMoving;
        break;
    default:
        return;
    }
    ApplyState();
}

void DemoLightsScene::ApplyState() {
    const std::uint32_t count = kLightCounts[m_countIndex];
    if (Engine::GameObject* lights = Resolve(m_lights)) {
        // 0 個は物を止める（ManyLightsSample の数の下限は 1）
        lights->SetActive(count > 0);
        ManyLightsSample& sample = lights->GetComponent<ManyLightsSample>();
        if (count > 0) {
            sample.SetLightCount(count);
        }
        sample.SetMoving(m_isMoving);
    }
    ShowStatus(std::format(L"光の数: {}　動き: {}", count, m_isMoving ? L"回す" : L"止める"));
}
